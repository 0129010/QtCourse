#ifndef CHATSOCKET_H
#define CHATSOCKET_H

#include <QAbstractSocket>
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
    // 连接中、已连接等非空闲状态，用于按钮在“连接/断开”之间切换
    bool isActive() const;

    void sendLogin(const QString &name);
    void sendChat(const QString &text);
    void sendPrivate(const QString &to, const QString &text);
    void sendLogout();

signals:
    void connected();
    void disconnected();
    void socketError(const QString &text);
    void loginAccepted(int id, const QString &name);
    // 服务器发来的 error 报文，既可能是登录失败，也可能是私聊对象不在线等
    void serverError(const QString &text);
    void messageReceived(const QJsonObject &message);

private slots:
    void onReadyRead();
    void onSocketError(QAbstractSocket::SocketError error);

private:
    void sendJson(const QJsonObject &obj);

    QTcpSocket *m_socket = nullptr;
    QByteArray m_buffer;
    bool m_manualClose = false;
};

#endif // CHATSOCKET_H