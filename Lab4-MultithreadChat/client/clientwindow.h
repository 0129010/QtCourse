#ifndef CLIENTWINDOW_H
#define CLIENTWINDOW_H

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QMainWindow>
#include <QString>
#include <QStringList>

class QEvent;
class QTimer;
class QCheckBox;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QTextBrowser;
class QLabel;

class ChatSocket;

class ClientWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit ClientWindow(QWidget *parent = nullptr);

    // 演示脚本：自动登录并按时间轴执行一串操作，便于屏幕录制时无人值守演示
    void applyDemo(const QString &nick, const QString &host, int port,
                   const QStringList &steps);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void toggleConnection();
    void sendMessage();
    void onConnected();
    void onDisconnected();
    void onLoginAccepted(int id, const QString &name);
    void onServerError(const QString &text);
    void onSocketError(const QString &text);
    void onMessageReceived(const QJsonObject &message);

private:
    void buildUi();
    void appendSystem(const QString &text, const QString &color = QStringLiteral("#8a8a8a"));
    void appendChat(const QString &who, const QString &text,
                    const QString &color, const QString &time);
    void setStatus(const QString &text, const QString &color);
    void updateSendEnabled();
    void rebuildUserList(const QJsonArray &users);
    void runNextPlanStep();

    ChatSocket *m_socket = nullptr;
    QLineEdit *m_hostEdit = nullptr;
    QSpinBox *m_portSpin = nullptr;
    QLineEdit *m_nameEdit = nullptr;
    QPushButton *m_connectButton = nullptr;
    QLabel *m_statusLabel = nullptr;
    QListWidget *m_userList = nullptr;
    QTextBrowser *m_chatView = nullptr;
    QLineEdit *m_inputEdit = nullptr;
    QCheckBox *m_privateCheck = nullptr;
    QPushButton *m_sendButton = nullptr;

    QString m_myName;
    bool m_loggedIn = false;
    bool m_userDisconnect = false;
    bool m_loginFailed = false;

    QStringList m_planSteps;
    int m_planIndex = 0;
    QElapsedTimer m_planClock;
    QTimer *m_planTimer = nullptr;
};

#endif // CLIENTWINDOW_H