#include "sessionregistry.h"

#include <QMutexLocker>

void SessionRegistry::update(int id, const QString &name, int deltaMessages)
{
    QMutexLocker locker(&m_mutex);
    Stat &stat = m_stats[id];
    if (!name.isEmpty())
        stat.name = name;
    stat.messages += deltaMessages;
    stat.lastActive = QDateTime::currentDateTime();
}

void SessionRegistry::touch(int id)
{
    QMutexLocker locker(&m_mutex);
    auto it = m_stats.find(id);
    if (it != m_stats.end())
        it->lastActive = QDateTime::currentDateTime();
}

void SessionRegistry::remove(int id)
{
    QMutexLocker locker(&m_mutex);
    m_stats.remove(id);
}

void SessionRegistry::clear()
{
    QMutexLocker locker(&m_mutex);
    m_stats.clear();
}

int SessionRegistry::messageCount(int id) const
{
    QMutexLocker locker(&m_mutex);
    return m_stats.value(id).messages;
}

QDateTime SessionRegistry::lastActive(int id) const
{
    QMutexLocker locker(&m_mutex);
    return m_stats.value(id).lastActive;
}

int SessionRegistry::sessionCount() const
{
    QMutexLocker locker(&m_mutex);
    return m_stats.size();
}