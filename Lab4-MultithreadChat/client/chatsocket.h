#ifndef CHATSOCKET_H
#define CHATSOCKET_H

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QString>

class QTcpSocket;

// 客户端通信封装：负责 TCP 连接、按行分帧、JSON 编解码。
// 只做通信，不涉及界面，界面通过信号得知结果。
class ChatSocket : public QObject
{
    Q_OBJECT

public:
    explicit ChatSocket(QObject *parent = nullptr);

    void connectToServer(const QString &host, quint16 port);
    void disconnectFromServer();
    // 直接断开底层套接字，不发送 logout，用于模拟网络异常断线
    void abortConnection();
    bool isConnected() const;

    void sendLogin(const QString &name);
    void sendChat(const QString &text);
    void sendPrivate(const QString &to, const QString &text);
    void sendLogout();

signals:
    void connected();
    void disconnected();
    void socketError(const QString &text);
    void loginAccepted(int id, const QString &name);
    void loginRejected(const QString &text);
    void messageReceived(const QJsonObject &message);

private slots:
    void onReadyRead();
    void onSocketError();

private:
    void sendJson(const QJsonObject &obj);

    QTcpSocket *m_socket = nullptr;
    QByteArray m_buffer;
};

#endif // CHATSOCKET_H