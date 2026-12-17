#ifndef CHATSERVER_H
#define CHATSERVER_H

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QPair>
#include <QQueue>
#include <QString>
#include <QTcpServer>
#include <QThreadPool>

#include "clienttask.h"
#include "sessionregistry.h"

class QTcpSocket;

// 聊天室服务器：监听、会话管理、广播、私聊中转。
// 所有 QTcpSocket 都属于运行本对象的线程（主线程），
// 耗时的 JSON 解析放到 QThreadPool 中执行，结果通过队列连接回主线程处理。
class ChatServer : public QTcpServer
{
    Q_OBJECT

public:
    explicit ChatServer(QObject *parent = nullptr);
    ~ChatServer() override;

    bool startListen(quint16 port);
    void stopListen();
    int onlineCount() const;

signals:
    void logMessage(const QString &text);
    void userListChanged(const QList<QPair<QString, int>> &users);

protected:
    void incomingConnection(qintptr socketDescriptor) override;

private slots:
    void onReadyRead();
    void onDisconnected();
    void onMessageParsed(const ParsedMessage &message);
    void onParseFailed(int connectionId, const QString &error);

private:
    struct ClientInfo
    {
        int id = 0;
        QString name;
        QTcpSocket *socket = nullptr;
        QByteArray buffer;
        QQueue<QByteArray> pendingLines;
        bool parseInFlight = false;
        bool loggedIn = false;
    };

    void dispatchNext(ClientInfo *client);
    void handleLogin(ClientInfo *client, const ParsedMessage &message);
    void handleChat(ClientInfo *client, const ParsedMessage &message);
    void handlePrivate(ClientInfo *client, const ParsedMessage &message);
    void handleLogout(ClientInfo *client);

    void removeClient(ClientInfo *client, const QString &reason);
    void broadcastJson(const QJsonObject &obj, QTcpSocket *except = nullptr);
    void sendJson(QTcpSocket *socket, const QJsonObject &obj);
    void sendError(QTcpSocket *socket, const QString &text);
    void publishUserList();

    ClientInfo *clientById(int id) const;
    ClientInfo *clientByName(const QString &name) const;
    QString timestamp() const;

    QHash<QTcpSocket *, ClientInfo *> m_clients;
    int m_nextId = 1;
    QThreadPool m_pool;
    SessionRegistry m_registry;
};

#endif // CHATSERVER_H