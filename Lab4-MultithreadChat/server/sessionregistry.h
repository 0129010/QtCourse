#ifndef SESSIONREGISTRY_H
#define SESSIONREGISTRY_H

#include <QDateTime>
#include <QHash>
#include <QMutex>
#include <QString>

// 在线会话统计表。
// 服务器线程（收发、广播）与线程池工作线程（解析、计数）都会访问本对象，
// 因此所有成员函数都在 QMutex 保护下读写，保证多线程下的数据一致性。
class SessionRegistry
{
public:
    void update(int id, const QString &name, int deltaMessages);
    void touch(int id);
    void remove(int id);
    void clear();

    int messageCount(int id) const;
    QDateTime lastActive(int id) const;
    int sessionCount() const;

private:
    struct Stat
    {
        QString name;
        int messages = 0;
        QDateTime lastActive;
    };

    mutable QMutex m_mutex;
    QHash<int, Stat> m_stats;
};

#endif // SESSIONREGISTRY_H