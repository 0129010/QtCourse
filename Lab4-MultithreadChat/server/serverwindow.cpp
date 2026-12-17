#include "serverwindow.h"

#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTime>
#include <QTimer>
#include <QVBoxLayout>

#include "chatserver.h"

ServerWindow::ServerWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_server(new ChatServer(this))
{
    setWindowTitle(QStringLiteral("聊天室服务器"));
    resize(760, 560);
    buildUi();

    connect(m_server, &ChatServer::logMessage, this, &ServerWindow::appendLog);
    connect(m_server, &ChatServer::userListChanged, this, &ServerWindow::refreshUserList);

    appendLog(QStringLiteral("[提示] 请先点击“启动服务器”，再启动多个客户端连接"));
}

void ServerWindow::buildUi()
{
    QWidget *central = new QWidget(this);
    auto *rootLayout = new QVBoxLayout(central);

    auto *toolLayout = new QHBoxLayout;
    toolLayout->addWidget(new QLabel(QStringLiteral("监听端口：")));

    m_portSpin = new QSpinBox;
    m_portSpin->setRange(1024, 65535);
    m_portSpin->setValue(8888);
    toolLayout->addWidget(m_portSpin);

    m_startButton = new QPushButton(QStringLiteral("启动服务器"));
    m_startButton->setMinimumWidth(110);
    toolLayout->addWidget(m_startButton);

    toolLayout->addStretch(1);

    m_statusLabel = new QLabel(QStringLiteral("未启动"));
    m_statusLabel->setStyleSheet(QStringLiteral("color:#8a8a8a;font-weight:bold;"));
    toolLayout->addWidget(m_statusLabel);

    rootLayout->addLayout(toolLayout);

    auto *bodyLayout = new QHBoxLayout;

    auto *userBox = new QGroupBox(QStringLiteral("在线用户"));
    auto *userLayout = new QVBoxLayout(userBox);
    m_userList = new QListWidget;
    m_userList->setFixedWidth(210);
    userLayout->addWidget(m_userList);
    bodyLayout->addWidget(userBox);

    auto *logBox = new QGroupBox(QStringLiteral("服务器日志"));
    auto *logLayout = new QVBoxLayout(logBox);
    m_logView = new QPlainTextEdit;
    m_logView->setReadOnly(true);
    m_logView->setStyleSheet(QStringLiteral("font-family:Consolas,'Microsoft YaHei';font-size:12px;"));
    logLayout->addWidget(m_logView);
    bodyLayout->addWidget(logBox, 1);

    rootLayout->addLayout(bodyLayout, 1);

    auto *tipLabel = new QLabel(QStringLiteral("说明：端口需与客户端一致；关闭服务器会断开全部客户端。"));
    tipLabel->setStyleSheet(QStringLiteral("color:#8a8a8a;"));
    rootLayout->addWidget(tipLabel);

    setCentralWidget(central);

    connect(m_startButton, &QPushButton::clicked, this, &ServerWindow::toggleServer);
}

void ServerWindow::autoStart(quint16 port)
{
    if (port >= 1024)
        m_portSpin->setValue(port);
    QTimer::singleShot(300, this, [this] {
        if (!m_server->isListening())
            toggleServer();
    });
}

void ServerWindow::setLogFile(const QString &path)
{
    if (m_logFile.isOpen())
        m_logFile.close();
    if (path.isEmpty())
        return;

    m_logFile.setFileName(path);
    if (!m_logFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        appendLog(QStringLiteral("[提示] 无法打开日志文件：%1").arg(path));
}

void ServerWindow::toggleServer()
{
    if (m_server->isListening()) {
        m_server->stopListen();
        m_startButton->setText(QStringLiteral("启动服务器"));
        m_portSpin->setEnabled(true);
        updateStatus();
        return;
    }

    if (m_server->startListen(static_cast<quint16>(m_portSpin->value()))) {
        m_hasStarted = true;
        m_startButton->setText(QStringLiteral("停止服务器"));
        m_portSpin->setEnabled(false);
    }
    updateStatus();
}

void ServerWindow::updateStatus()
{
    if (m_server->isListening()) {
        m_statusLabel->setText(QStringLiteral("运行中 · 端口 %1 · 在线 %2 人")
                               .arg(m_server->serverPort())
                               .arg(m_server->onlineCount()));
        m_statusLabel->setStyleSheet(QStringLiteral("color:#2e7d32;font-weight:bold;"));
    } else if (m_hasStarted) {
        m_statusLabel->setText(QStringLiteral("已停止 · 端口 %1").arg(m_portSpin->value()));
        m_statusLabel->setStyleSheet(QStringLiteral("color:#b26a00;font-weight:bold;"));
    } else {
        m_statusLabel->setText(QStringLiteral("未启动"));
        m_statusLabel->setStyleSheet(QStringLiteral("color:#8a8a8a;font-weight:bold;"));
    }
}

void ServerWindow::appendLog(const QString &text)
{
    const QString line = QStringLiteral("[%1] %2")
            .arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss")), text);
    m_logView->appendPlainText(line);
    if (m_logFile.isOpen()) {
        m_logFile.write(line.toUtf8());
        m_logFile.write("\n");
        m_logFile.flush();
    }
    updateStatus();
}

void ServerWindow::refreshUserList(const QList<QPair<QString, int>> &users)
{
    m_userList->clear();
    for (const auto &user : users) {
        m_userList->addItem(QStringLiteral("%1（%2 条）").arg(user.first).arg(user.second));
    }
    updateStatus();
}