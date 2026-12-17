#ifndef SERVERWINDOW_H
#define SERVERWINDOW_H

#include <QList>
#include <QMainWindow>
#include <QPair>

class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;

class ChatServer;

class ServerWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit ServerWindow(QWidget *parent = nullptr);

    // 演示用：启动后自动在指定端口开始监听，无需点击按钮
    void autoStart(quint16 port);

private slots:
    void toggleServer();
    void appendLog(const QString &text);
    void refreshUserList(const QList<QPair<QString, int>> &users);

private:
    void buildUi();
    void updateStatus();

    ChatServer *m_server = nullptr;
    QSpinBox *m_portSpin = nullptr;
    QPushButton *m_startButton = nullptr;
    QLabel *m_statusLabel = nullptr;
    QListWidget *m_userList = nullptr;
    QPlainTextEdit *m_logView = nullptr;
};

#endif // SERVERWINDOW_H