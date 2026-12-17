#ifndef CLIENTTASK_H
#define CLIENTTASK_H

#include <QByteArray>
#include <QMetaType>
#include <QObject>
#include <QRunnable>
#include <QString>

class SessionRegistry;

// 一条从客户端收到的报文（按行分帧后的一行 JSON）。
struct ParsedMessage
{
    int connectionId = 0;
    QString type;
    QString name;
    QString text;
    QString to;
};

Q_DECLARE_METATYPE(ParsedMessage)

// 线程池任务：只做纯计算（JSON 解析与字段提取），不接触任何 socket。
// 结果通过信号以队列连接的方式交回服务器线程，socket 的读写始终在服务器线程完成。
class ParseTask : public QObject, public QRunnable
{
    Q_OBJECT

public:
    ParseTask(int connectionId, const QByteArray &line,
              SessionRegistry *registry, QObject *parent = nullptr);

    void run() override;

signals:
    void parsed(const ParsedMessage &message);
    void failed(int connectionId, const QString &error);

private:
    int m_connectionId;
    QByteArray m_line;
    SessionRegistry *m_registry;
};

#endif // CLIENTTASK_H