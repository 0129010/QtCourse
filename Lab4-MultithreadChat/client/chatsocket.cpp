#include "chatsocket.h"

#include <QJsonDocument>
#include <QJsonParseError>
#include <QTcpSocket>

ChatSocket::ChatSocket(QObject *parent)
    : QObject(parent)
    , m_socket(new QTcpSocket(this))
{
    connect(m_socket, &QTcpSocket::connected, this, &ChatSocket::connected);
    connect(m_socket, &QTcpSocket::disconnected, this, &ChatSocket::disconnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &ChatSocket::onReadyRead);
    connect(m_socket, QOverload<QAbstractSocket::SocketError>::of(&QTcpSocket::error),
            this, &ChatSocket::onSocketError);
}

void ChatSocket::connectToServer(const QString &host, quint16 port)
{
    m_buffer.clear();
    m_socket->abort();
    m_socket->connectToHost(host, port);
}

void ChatSocket::disconnectFromServer()
{
    if (m_socket->state() == QAbstractSocket::ConnectedState) {
        sendLogout();
        m_socket->flush();
        m_socket->disconnectFromHost();
    } else {
        m_socket->abort();
    }
}

void ChatSocket::abortConnection()
{
    m_buffer.clear();
    m_socket->abort();
}

bool ChatSocket::isConnected() const
{
    return m_socket->state() == QAbstractSocket::ConnectedState;
}

void ChatSocket::sendLogin(const QString &name)
{
    sendJson(QJsonObject{{QStringLiteral("type"), QStringLiteral("login")},
                         {QStringLiteral("name"), name}});
}

void ChatSocket::sendChat(const QString &text)
{
    sendJson(QJsonObject{{QStringLiteral("type"), QStringLiteral("chat")},
                         {QStringLiteral("text"), text}});
}

void ChatSocket::sendPrivate(const QString &to, const QString &text)
{
    sendJson(QJsonObject{{QStringLiteral("type"), QStringLiteral("private")},
                         {QStringLiteral("to"), to},
                         {QStringLiteral("text"), text}});
}

void ChatSocket::sendLogout()
{
    sendJson(QJsonObject{{QStringLiteral("type"), QStringLiteral("logout")}});
}

void ChatSocket::onReadyRead()
{
    m_buffer.append(m_socket->readAll());
    if (m_buffer.size() > 512 * 1024) {
        emit socketError(QStringLiteral("收到异常数据，连接已重置"));
        m_socket->abort();
        m_buffer.clear();
        return;
    }

    int index = -1;
    while ((index = m_buffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_buffer.left(index).trimmed();
        m_buffer.remove(0, index + 1);
        if (line.isEmpty())
            continue;

        QJsonParseError error{};
        const QJsonDocument doc = QJsonDocument::fromJson(line, &error);
        if (error.error != QJsonParseError::NoError || !doc.isObject()) {
            emit socketError(QStringLiteral("服务器报文格式错误：%1").arg(error.errorString()));
            continue;
        }

        const QJsonObject obj = doc.object();
        const QString type = obj.value(QStringLiteral("type")).toString();
        if (type == QStringLiteral("login_ok")) {
            emit loginAccepted(obj.value(QStringLiteral("id")).toInt(),
                               obj.value(QStringLiteral("name")).toString());
        } else if (type == QStringLiteral("error")) {
            emit loginRejected(obj.value(QStringLiteral("text")).toString());
        } else {
            emit messageReceived(obj);
        }
    }
}

void ChatSocket::onSocketError()
{
    // 主动断开连接时也会触发该信号，此时对用户给出更准确的提示
    if (m_socket->state() == QAbstractSocket::UnconnectedState)
        emit socketError(QStringLiteral("与服务器的连接已断开"));
    else
        emit socketError(m_socket->errorString());
}

void ChatSocket::sendJson(const QJsonObject &obj)
{
    if (m_socket->state() != QAbstractSocket::ConnectedState)
        return;
    m_socket->write(QJsonDocument(obj).toJson(QJsonDocument::Compact) + '\n');
}