#include "lockkeys.hpp"

#include <qdir.h>
#include <qfile.h>

#include <algorithm>

namespace caelestia::shell::umbriel {

using Qt::StringLiterals::operator""_s;

namespace {

constexpr int POLL_INTERVAL = 200;
constexpr int POLLS_PER_SCAN = 25; // Look for (un)plugged keyboards every 5 seconds

QStringList findLeds(const QString& name) {
    const QDir dir(u"/sys/class/leds"_s);
    QStringList paths;
    const auto entries = dir.entryList({ u"*::"_s + name }, QDir::Dirs | QDir::NoDotAndDotDot);
    paths.reserve(entries.size());
    for (const auto& entry : entries)
        paths << dir.filePath(entry + u"/brightness"_s);
    return paths;
}

bool anyLit(const QStringList& paths) {
    return std::ranges::any_of(paths, [](const QString& path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly | QIODevice::Unbuffered) && file.read(8).trimmed().toInt() > 0;
    });
}

} // namespace

LockKeys::LockKeys(QObject* parent)
    : QObject(parent) {
    m_timer.setInterval(POLL_INTERVAL);
    m_timer.setTimerType(Qt::CoarseTimer);
    QObject::connect(&m_timer, &QTimer::timeout, this, &LockKeys::poll);
}

bool LockKeys::capsLock() const {
    return m_capsLock;
}

bool LockKeys::numLock() const {
    return m_numLock;
}

void LockKeys::start() {
    poll();
    m_timer.start();
}

void LockKeys::poll() {
    if (m_pollsUntilScan-- <= 0) {
        m_pollsUntilScan = POLLS_PER_SCAN;
        scan();
    }

    const bool capsLock = anyLit(m_capsLeds);
    const bool numLock = anyLit(m_numLeds);
    if (capsLock == m_capsLock && numLock == m_numLock)
        return;

    m_capsLock = capsLock;
    m_numLock = numLock;
    emit changed();
}

void LockKeys::scan() {
    m_capsLeds = findLeds(u"capslock"_s);
    m_numLeds = findLeds(u"numlock"_s);
}

} // namespace caelestia::shell::umbriel
