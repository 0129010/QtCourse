#include "chatserver.h"

#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>
#include <QThread>
#include <QTime>
#include <QTcpSocket>

ChatServer::ChatServer(QObject *parent)
    : QTcpServer(parent)
{
    qRegisterMetaType<ParsedMessage>("ParsedMessage");
    // 线程池规模：至少 4 个线程，避免只有单核时并发能力退化为串行
    m_pool.setMaxThreadCount(qMax(4, QThread::idealThreadCount() * 2));
}

ChatServer::~ChatServer()
{
    // 先切断信号并关闭连接，避免析构过程中再次进入回调
    const QList<QTcpSocket *> sockets = m_clients.keys();
    for (QTcpSocket *socket : sockets) {
        socket->disconnect(this);
        socket->abort();
    }
    m_pool.waitForDone();
    qDeleteAll(m_clients);
    m_clients.clear();
}

bool ChatServer::startListen(quint16 port)
{
    if (isListening())
        return true;

    if (!listen(QHostAddress::AnyIPv4, port)) {
        emit logMessage(QStringLiteral("[服务器] 启动失败：%1").arg(errorString()));
        return false;
    }
    emit logMessage(QStringLiteral("[服务器] 启动成功，监听端口 %1，线程池 %2 个线程")
                    .arg(serverPort())
                    .arg(m_pool.maxThreadCount()));
    return true;
}

void ChatServer::stopListen()
{
    const QList<QTcpSocket *> sockets = m_clients.keys();
    for (QTcpSocket *socket : sockets) {
        ClientInfo *client = m_clients.value(socket);
        sendJson(socket,
                 QJsonObject{{QStringLiteral("type"), QStringLiteral("system")},
                             {QStringLiteral("text"), QStringLiteral("服务器已关闭，连接中断")}});
        socket->flush();
        socket->disconnect(this);
        socket->abort();
        socket->deleteLater();
        if (client) {
            m_registry.remove(client->id);
            delete client;
        }
    }
    m_clients.clear();

    close();
    m_registry.clear();

    emit userListChanged(QList<QPair<QString, int>>());
    emit logMessage(QStringLiteral("[服务器] 已停止监听，全部连接已断开"));
}

int ChatServer::onlineCount() const
{
    int count = 0;
    for (ClientInfo *client : m_clients) {
        if (client->loggedIn)
            ++count;
    }
    return count;
}

void ChatServer::incomingConnection(qintptr socketDescriptor)
{
    QTcpSocket *socket = new QTcpSocket(this);
    if (!socket->setSocketDescriptor(socketDescriptor)) {
        emit logMessage(QStringLiteral("[服务器] 接受连接失败：%1").arg(socket->errorString()));
        socket->deleteLater();
        return;
    }

    ClientInfo *client = new ClientInfo;
    client->id = m_nextId++;
    client->socket = socket;
    m_clients.insert(socket, client);

    connect(socket, &QTcpSocket::readyRead, this, &ChatServer::onReadyRead);
    connect(socket, &QTcpSocket::disconnected, this, &ChatServer::onDisconnected);

    emit logMessage(QStringLiteral("[连接] #%1 来自 %2:%3，等待登录")
                    .arg(client->id)
                    .arg(socket->peerAddress().toString())
                    .arg(socket->peerPort()));
}

void ChatServer::onReadyRead()
{
    QTcpSocket *socket = qobject_cast<QTcpSocket *>(sender());
    if (!socket)
        return;

    ClientInfo *client = m_clients.value(socket);
    if (!client)
        return;

    client->buffer.append(socket->readAll());
    // 防御：异常客户端持续发送不带换行的数据，避免缓冲区无限增长
    if (client->buffer.size() > 256 * 1024) {
        removeClient(client, QStringLiteral("单次数据超过 256KB，判定为异常连接"));
        return;
    }

    int index = -1;
    while ((index = client->buffer.indexOf('\n')) >= 0) {
        const QByteArray line = client->buffer.left(index).trimmed();
        client->buffer.remove(0, index + 1);
        if (line.isEmpty())
            continue;

        // 同一连接内按顺序排队。线程池可以并行处理不同客户端，但同一客户端的
        // 报文必须一条处理完再取下一条，否则连发消息或登录后立刻发言可能乱序。
        client->pendingLines.enqueue(line);
    }

    dispatchNext(client);
}

void ChatServer::dispatchNext(ClientInfo *client)
{
    if (!client || client->parseInFlight || client->pendingLines.isEmpty())
        return;

    const QByteArray line = client->pendingLines.dequeue();
    client->parseInFlight = true;

    // 解析放到线程池，服务器线程只负责收发与路由，保证界面不被阻塞
    ParseTask *task = new ParseTask(client->id, line, &m_registry);
    task->setAutoDelete(false);
    connect(task, &ParseTask::parsed, this,
            [this, task](const ParsedMessage &message) {
                task->deleteLater();
                onMessageParsed(message);
            },
            Qt::QueuedConnection);
    connect(task, &ParseTask::failed, this,
            [this, task](int id, const QString &error) {
                task->deleteLater();
                onParseFailed(id, error);
            },
            Qt::QueuedConnection);
    m_pool.start(task);
}

void ChatServer::onDisconnected()
{
    QTcpSocket *socket = qobject_cast<QTcpSocket *>(sender());
    if (!socket)
        return;

    ClientInfo *client = m_clients.value(socket);
    if (!client) {
        socket->deleteLater();
        return;
    }
    removeClient(client, QStringLiteral("连接断开"));
}

void ChatServer::onMessageParsed(const ParsedMessage &message)
{
    ClientInfo *client = clientById(message.connectionId);
    if (!client)
        return;

    const int id = client->id;
    if (message.type == QStringLiteral("login"))
        handleLogin(client, message);
    else if (message.type == QStringLiteral("chat"))
        handleChat(client, message);
    else if (message.type == QStringLiteral("private"))
        handlePrivate(client, message);
    else if (message.type == QStringLiteral("logout"))
        handleLogout(client);
    else {
        sendError(client->socket, QStringLiteral("未知报文类型：%1").arg(message.type));
        emit logMessage(QStringLiteral("[错误] #%1 未知报文类型：%2")
                        .arg(id)
                        .arg(message.type));
    }

    // logout 或异常清理可能已经删除该会话，重新查一次再继续下一条
    ClientInfo *stillAlive = clientById(id);
    if (stillAlive) {
        stillAlive->parseInFlight = false;
        dispatchNext(stillAlive);
    }
}

void ChatServer::onParseFailed(int connectionId, const QString &error)
{
    ClientInfo *client = clientById(connectionId);
    if (!client)
        return;

    sendError(client->socket, error);
    emit logMessage(QStringLiteral("[错误] #%1 %2").arg(connectionId).arg(error));
    client->parseInFlight = false;
    dispatchNext(client);
}

void ChatServer::handleLogin(ClientInfo *client, const ParsedMessage &message)
{
    const QString name = message.name.trimmed();
    if (client->loggedIn) {
        sendError(client->socket, QStringLiteral("该连接已登录，请勿重复登录"));
        emit logMessage(QStringLiteral("[错误] #%1 重复登录被拒绝").arg(client->id));
        return;
    }
    if (name.isEmpty() || name.size() > 16) {
        sendError(client->socket, QStringLiteral("昵称长度必须为 1~16 个字符"));
        emit logMessage(QStringLiteral("[错误] #%1 昵称长度非法").arg(client->id));
        return;
    }
    if (clientByName(name)) {
        sendError(client->socket, QStringLiteral("昵称“%1”已被占用").arg(name));
        emit logMessage(QStringLiteral("[错误] #%1 登录失败：昵称“%2”已被占用")
                        .arg(client->id)
                        .arg(name));
        return;
    }

    client->name = name;
    client->loggedIn = true;
    m_registry.update(client->id, name, 0);

    sendJson(client->socket,
             QJsonObject{{QStringLiteral("type"), QStringLiteral("login_ok")},
                         {QStringLiteral("id"), client->id},
                         {QStringLiteral("name"), name}});

    emit logMessage(QStringLiteral("[登录] #%1 %2 上线，当前在线 %3 人")
                    .arg(client->id)
                    .arg(name)
                    .arg(onlineCount()));

    broadcastJson(QJsonObject{{QStringLiteral("type"), QStringLiteral("system")},
                              {QStringLiteral("text"), QStringLiteral("%1 加入了聊天室").arg(name)}},
                  client->socket);
    publishUserList();
}

void ChatServer::handleChat(ClientInfo *client, const ParsedMessage &message)
{
    if (!client->loggedIn) {
        sendError(client->socket, QStringLiteral("请先登录再发送消息"));
        emit logMessage(QStringLiteral("[错误] #%1 未登录发言被拒绝").arg(client->id));
        return;
    }

    QString text = message.text.trimmed();
    if (text.isEmpty()) {
        sendError(client->socket, QStringLiteral("消息内容不能为空"));
        return;
    }
    if (text.size() > 1000)
        text = text.left(1000);

    m_registry.update(client->id, client->name, 1);

    // 广播：包括发送者本人在内的全部已登录客户端，每条消息只写一次，避免界面重复显示
    broadcastJson(QJsonObject{{QStringLiteral("type"), QStringLiteral("chat")},
                              {QStringLiteral("from"), client->name},
                              {QStringLiteral("text"), text},
                              {QStringLiteral("time"), timestamp()}});
    emit logMessage(QStringLiteral("[广播] %1：%2").arg(client->name, text));
    // 消息计数变化后刷新在线列表，保证各端列表中的条数一致
    publishUserList();
}

void ChatServer::handlePrivate(ClientInfo *client, const ParsedMessage &message)
{
    if (!client->loggedIn) {
        sendError(client->socket, QStringLiteral("请先登录再发送消息"));
        emit logMessage(QStringLiteral("[错误] #%1 未登录发言被拒绝").arg(client->id));
        return;
    }

    const QString targetName = message.to.trimmed();
    ClientInfo *target = clientByName(targetName);
    if (!target) {
        sendError(client->socket, QStringLiteral("私聊失败：用户“%1”不在线").arg(targetName));
        emit logMessage(QStringLiteral("[错误] #%1 私聊失败：用户“%2”不在线")
                        .arg(client->id)
                        .arg(targetName));
        return;
    }

    QString text = message.text.trimmed();
    if (text.isEmpty()) {
        sendError(client->socket, QStringLiteral("消息内容不能为空"));
        return;
    }
    if (text.size() > 1000)
        text = text.left(1000);

    m_registry.update(client->id, client->name, 1);
    if (target != client)
        m_registry.update(target->id, target->name, 1);

    const QJsonObject packet{{QStringLiteral("type"), QStringLiteral("private")},
                             {QStringLiteral("from"), client->name},
                             {QStringLiteral("to"), target->name},
                             {QStringLiteral("text"), text},
                             {QStringLiteral("time"), timestamp()}};
    sendJson(target->socket, packet);
    if (target != client)
        sendJson(client->socket, packet);   // 回显给发送者，便于确认已送达

    emit logMessage(QStringLiteral("[私聊] %1 → %2：%3").arg(client->name, target->name, text));
    publishUserList();
}

void ChatServer::handleLogout(ClientInfo *client)
{
    removeClient(client, QStringLiteral("客户端主动退出"));
}

void ChatServer::removeClient(ClientInfo *client, const QString &reason)
{
    if (!client)
        return;

    QTcpSocket *socket = client->socket;
    const int id = client->id;
    const QString name = client->name;
    const bool wasLoggedIn = client->loggedIn;

    // 先从会话表移除，再释放对象：保证后续 readyRead/disconnected 回调拿到空指针而直接返回
    m_clients.remove(socket);
    m_registry.remove(id);
    if (socket) {
        socket->disconnect(this);
        socket->abort();
        socket->deleteLater();
    }
    delete client;

    if (wasLoggedIn) {
        emit logMessage(QStringLiteral("[退出] #%1 %2 离线（%3），当前在线 %4 人")
                        .arg(id)
                        .arg(name, reason)
                        .arg(onlineCount()));
        broadcastJson(QJsonObject{{QStringLiteral("type"), QStringLiteral("system")},
                                  {QStringLiteral("text"), QStringLiteral("%1 离开了聊天室").arg(name)}});
        publishUserList();
    } else {
        emit logMessage(QStringLiteral("[退出] #%1 未登录连接关闭（%2）").arg(id).arg(reason));
    }
}

void ChatServer::broadcastJson(const QJsonObject &obj, QTcpSocket *except)
{
    const QByteArray packet = QJsonDocument(obj).toJson(QJsonDocument::Compact) + '\n';
    for (ClientInfo *client : m_clients) {
        if (!client->loggedIn || client->socket == except)
            continue;
        if (client->socket->state() != QAbstractSocket::ConnectedState)
            continue;
        client->socket->write(packet);
    }
}

void ChatServer::sendJson(QTcpSocket *socket, const QJsonObject &obj)
{
    if (!socket || socket->state() != QAbstractSocket::ConnectedState)
        return;
    socket->write(QJsonDocument(obj).toJson(QJsonDocument::Compact) + '\n');
}

void ChatServer::sendError(QTcpSocket *socket, const QString &text)
{
    sendJson(socket, QJsonObject{{QStringLiteral("type"), QStringLiteral("error")},
                                 {QStringLiteral("text"), text}});
}

void ChatServer::publishUserList()
{
    QJsonArray users;
    QList<QPair<QString, int>> sorted;
    for (ClientInfo *client : m_clients) {
        if (!client->loggedIn)
            continue;
        const int messages = m_registry.messageCount(client->id);
        users.append(QJsonObject{{QStringLiteral("id"), client->id},
                                 {QStringLiteral("name"), client->name},
                                 {QStringLiteral("messages"), messages}});
        sorted.append(qMakePair(client->name, messages));
    }
    std::sort(sorted.begin(), sorted.end());

    broadcastJson(QJsonObject{{QStringLiteral("type"), QStringLiteral("userlist")},
                              {QStringLiteral("users"), users}});
    emit userListChanged(sorted);
}

ChatServer::ClientInfo *ChatServer::clientById(int id) const
{
    for (ClientInfo *client : m_clients) {
        if (client->id == id)
            return client;
    }
    return nullptr;
}

ChatServer::ClientInfo *ChatServer::clientByName(const QString &name) const
{
    for (ClientInfo *client : m_clients) {
        if (client->loggedIn && client->name == name)
            return client;
    }
    return nullptr;
}

QString ChatServer::timestamp() const
{
    return QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));
}