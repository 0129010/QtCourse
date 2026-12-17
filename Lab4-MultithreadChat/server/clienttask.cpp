#include "clienttask.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

#include "sessionregistry.h"

ParseTask::ParseTask(int connectionId, const QByteArray &line,
                     SessionRegistry *registry, QObject *parent)
    : QObject(parent)
    , m_connectionId(connectionId)
    , m_line(line)
    , m_registry(registry)
{
}

void ParseTask::run()
{
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(m_line, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        emit failed(m_connectionId,
                    QStringLiteral("JSON 解析失败：%1").arg(error.errorString()));
        return;
    }

    const QJsonObject obj = doc.object();
    ParsedMessage message;
    message.connectionId = m_connectionId;
    message.type = obj.value(QStringLiteral("type")).toString();
    message.name = obj.value(QStringLiteral("name")).toString();
    message.text = obj.value(QStringLiteral("text")).toString();
    message.to = obj.value(QStringLiteral("to")).toString();

    if (message.type.isEmpty()) {
        emit failed(m_connectionId, QStringLiteral("报文缺少 type 字段"));
        return;
    }

    // 线程安全地刷新该会话的最后活跃时间（由 SessionRegistry 内部加锁）
    if (m_registry)
        m_registry->touch(m_connectionId);

    emit parsed(message);
}