#include "clientwindow.h"

#include <QCheckBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QTextBrowser>
#include <QTime>
#include <QTimer>
#include <QVBoxLayout>

#include "chatsocket.h"

ClientWindow::ClientWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_socket(new ChatSocket(this))
{
    setWindowTitle(QStringLiteral("聊天室客户端"));
    resize(880, 600);
    buildUi();

    connect(m_socket, &ChatSocket::connected, this, &ClientWindow::onConnected);
    connect(m_socket, &ChatSocket::disconnected, this, &ClientWindow::onDisconnected);
    connect(m_socket, &ChatSocket::socketError, this, &ClientWindow::onSocketError);
    connect(m_socket, &ChatSocket::loginAccepted, this, &ClientWindow::onLoginAccepted);
    connect(m_socket, &ChatSocket::serverError, this, &ClientWindow::onServerError);
    connect(m_socket, &ChatSocket::messageReceived, this, &ClientWindow::onMessageReceived);

    appendSystem(QStringLiteral("欢迎使用聊天室。填写昵称后点击“连接”即可加入。"));
    updateSendEnabled();
}

void ClientWindow::buildUi()
{
    QWidget *central = new QWidget(this);
    auto *rootLayout = new QVBoxLayout(central);

    auto *toolLayout = new QHBoxLayout;
    toolLayout->addWidget(new QLabel(QStringLiteral("服务器：")));
    m_hostEdit = new QLineEdit(QStringLiteral("127.0.0.1"));
    m_hostEdit->setFixedWidth(120);
    toolLayout->addWidget(m_hostEdit);

    toolLayout->addWidget(new QLabel(QStringLiteral("端口：")));
    m_portSpin = new QSpinBox;
    m_portSpin->setRange(1024, 65535);
    m_portSpin->setValue(8888);
    toolLayout->addWidget(m_portSpin);

    toolLayout->addWidget(new QLabel(QStringLiteral("昵称：")));
    m_nameEdit = new QLineEdit;
    m_nameEdit->setPlaceholderText(QStringLiteral("1~16 个字符"));
    m_nameEdit->setMaxLength(16);
    m_nameEdit->setFixedWidth(120);
    toolLayout->addWidget(m_nameEdit);

    m_connectButton = new QPushButton(QStringLiteral("连接"));
    m_connectButton->setMinimumWidth(90);
    toolLayout->addWidget(m_connectButton);
    toolLayout->addStretch(1);

    m_statusLabel = new QLabel(QStringLiteral("未连接"));
    m_statusLabel->setStyleSheet(QStringLiteral("color:#8a8a8a;font-weight:bold;"));
    toolLayout->addWidget(m_statusLabel);
    rootLayout->addLayout(toolLayout);

    auto *bodyLayout = new QHBoxLayout;

    auto *userBox = new QGroupBox(QStringLiteral("在线用户"));
    auto *userLayout = new QVBoxLayout(userBox);
    m_userList = new QListWidget;
    m_userList->setFixedWidth(200);
    userLayout->addWidget(m_userList);
    bodyLayout->addWidget(userBox);

    auto *chatBox = new QGroupBox(QStringLiteral("聊天记录"));
    auto *chatLayout = new QVBoxLayout(chatBox);
    m_chatView = new QTextBrowser;
    m_chatView->setOpenExternalLinks(false);
    m_chatView->setStyleSheet(QStringLiteral("background:#ffffff;"));
    chatLayout->addWidget(m_chatView);
    bodyLayout->addWidget(chatBox, 1);

    rootLayout->addLayout(bodyLayout, 1);

    auto *inputLayout = new QHBoxLayout;
    m_inputEdit = new QLineEdit;
    m_inputEdit->setPlaceholderText(QStringLiteral("输入消息，回车发送"));
    inputLayout->addWidget(m_inputEdit, 1);

    m_privateCheck = new QCheckBox(QStringLiteral("私聊选中用户"));
    inputLayout->addWidget(m_privateCheck);

    m_sendButton = new QPushButton(QStringLiteral("发送"));
    m_sendButton->setMinimumWidth(80);
    inputLayout->addWidget(m_sendButton);
    rootLayout->addLayout(inputLayout);

    setCentralWidget(central);

    connect(m_connectButton, &QPushButton::clicked, this, &ClientWindow::toggleConnection);
    connect(m_sendButton, &QPushButton::clicked, this, &ClientWindow::sendMessage);
    connect(m_inputEdit, &QLineEdit::returnPressed, this, &ClientWindow::sendMessage);
    m_inputEdit->installEventFilter(this);
}

bool ClientWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_inputEdit && event->type() == QEvent::KeyPress) {
        auto *keyEvent = static_cast<QKeyEvent *>(event);
        if (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter) {
            sendMessage();
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void ClientWindow::toggleConnection()
{
    if (m_socket->isActive()) {
        m_userDisconnect = true;
        const bool wasConnected = m_socket->isConnected();
        m_socket->disconnectFromServer();
        if (!wasConnected) {
            // 连接尚未建立时点击“断开”：没有 disconnected 信号，需要立即恢复界面
            m_connectButton->setText(QStringLiteral("连接"));
            setStatus(QStringLiteral("未连接"), QStringLiteral("#8a8a8a"));
            appendSystem(QStringLiteral("已取消连接"));
            m_userDisconnect = false;
            updateSendEnabled();
        }
        return;
    }

    const QString name = m_nameEdit->text().trimmed();
    if (name.isEmpty()) {
        setStatus(QStringLiteral("请先填写昵称"), QStringLiteral("#c62828"));
        m_nameEdit->setFocus();
        return;
    }

    m_userDisconnect = false;
    m_loginFailed = false;
    setStatus(QStringLiteral("正在连接…"), QStringLiteral("#1565c0"));
    m_connectButton->setText(QStringLiteral("断开"));
    m_socket->connectToServer(m_hostEdit->text().trimmed(),
                              static_cast<quint16>(m_portSpin->value()));
}

void ClientWindow::applyDemo(const QString &nick, const QString &host, int port,
                             const QStringList &steps)
{
    m_hostEdit->setText(host);
    m_portSpin->setValue(port);
    if (!nick.isEmpty())
        m_nameEdit->setText(nick);

    m_planSteps = steps;
    m_planIndex = 0;
    if (!m_planTimer) {
        m_planTimer = new QTimer(this);
        m_planTimer->setInterval(150);
        connect(m_planTimer, &QTimer::timeout, this, &ClientWindow::runNextPlanStep);
    }

    QTimer::singleShot(250, this, [this] { toggleConnection(); });
}

void ClientWindow::runNextPlanStep()
{
    if (m_planIndex >= m_planSteps.size()) {
        m_planTimer->stop();
        return;
    }

    const qint64 elapsedMs = m_planClock.elapsed();
    while (m_planIndex < m_planSteps.size()) {
        const QStringList parts = m_planSteps.at(m_planIndex).split(QLatin1Char('|'));
        const int dueSeconds = parts.value(0).toInt();
        if (elapsedMs < qint64(dueSeconds) * 1000)
            break;

        const QString op = parts.value(1);
        if (op == QStringLiteral("chat")) {
            m_privateCheck->setChecked(false);
            m_inputEdit->setText(parts.value(2));
            sendMessage();
        } else if (op == QStringLiteral("private")) {
            const QString target = parts.value(2);
            for (int i = 0; i < m_userList->count(); ++i) {
                if (m_userList->item(i)->data(Qt::UserRole).toString() == target)
                    m_userList->setCurrentRow(i);
            }
            m_privateCheck->setChecked(true);
            m_inputEdit->setText(parts.value(3));
            sendMessage();
            QTimer::singleShot(2600, this, [this] { m_privateCheck->setChecked(false); });
        } else if (op == QStringLiteral("select")) {
            const QString target = parts.value(2);
            for (int i = 0; i < m_userList->count(); ++i) {
                if (m_userList->item(i)->data(Qt::UserRole).toString() == target)
                    m_userList->setCurrentRow(i);
            }
        } else if (op == QStringLiteral("drop")) {
            // 直接 abort，不发送 logout，模拟客户端进程异常消失
            m_socket->abortConnection();
            m_planTimer->stop();
            return;
        }

        ++m_planIndex;
    }
}

void ClientWindow::onConnected()
{
    m_loginFailed = false;
    m_socket->sendLogin(m_nameEdit->text().trimmed());
    setStatus(QStringLiteral("已连接，登录中…"), QStringLiteral("#1565c0"));
}

void ClientWindow::onLoginAccepted(int id, const QString &name)
{
    m_loggedIn = true;
    m_loginFailed = false;
    m_myName = name;
    m_nameEdit->setEnabled(false);
    m_hostEdit->setEnabled(false);
    m_portSpin->setEnabled(false);
    m_connectButton->setText(QStringLiteral("断开"));
    setStatus(QStringLiteral("已登录：%1（#%2）").arg(name).arg(id), QStringLiteral("#2e7d32"));
    appendSystem(QStringLiteral("已以“%1”的身份进入聊天室").arg(name));
    updateSendEnabled();

    if (m_planTimer && !m_planSteps.isEmpty() && !m_planTimer->isActive()) {
        m_planClock.start();
        m_planTimer->start();
    }
}

void ClientWindow::onServerError(const QString &text)
{
    appendSystem(QStringLiteral("服务器提示：%1").arg(text), QStringLiteral("#c62828"));
    if (!m_loggedIn) {
        // 登录阶段被拒绝（昵称重复、昵称非法等）：断开本次连接，让界面回到可重试状态
        m_loginFailed = true;
        setStatus(QStringLiteral("登录失败"), QStringLiteral("#c62828"));
        m_socket->abortConnection();
    }
}

void ClientWindow::onDisconnected()
{
    const bool loginFailed = m_loginFailed;
    const bool userDisconnect = m_userDisconnect;
    m_loggedIn = false;
    m_nameEdit->setEnabled(true);
    m_hostEdit->setEnabled(true);
    m_portSpin->setEnabled(true);
    m_connectButton->setText(QStringLiteral("连接"));
    m_userList->clear();
    if (loginFailed) {
        setStatus(QStringLiteral("登录失败"), QStringLiteral("#c62828"));
        appendSystem(QStringLiteral("连接已断开，请修改昵称或检查服务器后重试"));
    } else if (userDisconnect) {
        setStatus(QStringLiteral("未连接"), QStringLiteral("#8a8a8a"));
        appendSystem(QStringLiteral("已断开与服务器的连接"));
    } else {
        setStatus(QStringLiteral("连接断开"), QStringLiteral("#c62828"));
        appendSystem(QStringLiteral("与服务器的连接已断开，请检查服务器后重新连接"), QStringLiteral("#c62828"));
    }
    m_loginFailed = false;
    m_userDisconnect = false;
    updateSendEnabled();
}

void ClientWindow::onSocketError(const QString &text)
{
    if (!m_socket->isActive()) {
        m_connectButton->setText(QStringLiteral("连接"));
        setStatus(QStringLiteral("连接失败"), QStringLiteral("#c62828"));
    } else if (m_socket->isConnected()) {
        setStatus(QStringLiteral("连接异常"), QStringLiteral("#c62828"));
    }
    appendSystem(QStringLiteral("连接提示：%1").arg(text), QStringLiteral("#c62828"));
    updateSendEnabled();
}

void ClientWindow::sendMessage()
{
    const QString text = m_inputEdit->text().trimmed();
    if (text.isEmpty())
        return;

    if (!m_socket->isConnected() || !m_loggedIn) {
        appendSystem(QStringLiteral("尚未连接服务器，消息未发送"), QStringLiteral("#c62828"));
        return;
    }

    if (m_privateCheck->isChecked()) {
        QListWidgetItem *item = m_userList->currentItem();
        if (!item) {
            appendSystem(QStringLiteral("请先在在线用户列表中选择私聊对象"), QStringLiteral("#c62828"));
            return;
        }
        const QString target = item->data(Qt::UserRole).toString();
        if (target == m_myName) {
            appendSystem(QStringLiteral("不能给自己发私聊消息"), QStringLiteral("#c62828"));
            return;
        }
        m_socket->sendPrivate(target, text);
    } else {
        // 广播消息由服务器回送，客户端不再本地追加，避免同一消息显示两次
        m_socket->sendChat(text);
    }

    m_inputEdit->clear();
    m_inputEdit->setFocus();
}

void ClientWindow::onMessageReceived(const QJsonObject &message)
{
    const QString type = message.value(QStringLiteral("type")).toString();
    const QString time = message.value(QStringLiteral("time")).toString();

    if (type == QStringLiteral("chat")) {
        appendChat(message.value(QStringLiteral("from")).toString(),
                   message.value(QStringLiteral("text")).toString(),
                   QStringLiteral("#1565c0"), time);
    } else if (type == QStringLiteral("private")) {
        const QString from = message.value(QStringLiteral("from")).toString();
        const QString to = message.value(QStringLiteral("to")).toString();
        const QString who = (from == m_myName)
                ? QStringLiteral("我 → %1").arg(to)
                : QStringLiteral("%1 → 我（私聊）").arg(from);
        appendChat(who, message.value(QStringLiteral("text")).toString(),
                   QStringLiteral("#6a1b9a"), time);
    } else if (type == QStringLiteral("system")) {
        appendSystem(message.value(QStringLiteral("text")).toString());
    } else if (type == QStringLiteral("userlist")) {
        rebuildUserList(message.value(QStringLiteral("users")).toArray());
    }
}

void ClientWindow::appendSystem(const QString &text, const QString &color)
{
    m_chatView->append(QStringLiteral("<span style=\"color:%1;\">[%2] %3</span>")
                       .arg(color,
                            QTime::currentTime().toString(QStringLiteral("HH:mm:ss")),
                            text.toHtmlEscaped()));
}

void ClientWindow::appendChat(const QString &who, const QString &text,
                              const QString &color, const QString &time)
{
    const QString stamp = time.isEmpty()
            ? QTime::currentTime().toString(QStringLiteral("HH:mm:ss"))
            : time;
    m_chatView->append(QStringLiteral("<span style=\"color:#9e9e9e;\">[%1]</span> "
                                      "<b style=\"color:%2;\">%3</b>：%4")
                       .arg(stamp, color, who.toHtmlEscaped(), text.toHtmlEscaped()));
}

void ClientWindow::setStatus(const QString &text, const QString &color)
{
    m_statusLabel->setText(text);
    m_statusLabel->setStyleSheet(QStringLiteral("color:%1;font-weight:bold;").arg(color));
}

void ClientWindow::updateSendEnabled()
{
    const bool ready = m_socket->isConnected() && m_loggedIn;
    m_sendButton->setEnabled(ready);
    m_inputEdit->setEnabled(ready);
}

void ClientWindow::rebuildUserList(const QJsonArray &users)
{
    const QString previous = m_userList->currentItem()
            ? m_userList->currentItem()->data(Qt::UserRole).toString()
            : QString();

    m_userList->clear();
    for (const QJsonValue &value : users) {
        const QJsonObject user = value.toObject();
        const QString name = user.value(QStringLiteral("name")).toString();
        const int messages = user.value(QStringLiteral("messages")).toInt();
        auto *item = new QListWidgetItem(QStringLiteral("%1（%2 条）").arg(name).arg(messages));
        item->setData(Qt::UserRole, name);
        m_userList->addItem(item);
        if (name == previous)
            m_userList->setCurrentItem(item);
    }
}