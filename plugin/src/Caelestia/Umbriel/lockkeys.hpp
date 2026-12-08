#pragma once

#include <qobject.h>
#include <qstringlist.h>
#include <qtimer.h>

namespace caelestia::shell::umbriel {

// Caps and num lock state, read from the keyboard LEDs.
//
// Wayland only tells the focused client about modifiers and Umbriel doesn't expose them over IPC.
// The LEDs follow the compositor's state, but sysfs has no change notification for them, so they
// have to be polled.
class LockKeys : public QObject {
    Q_OBJECT

public:
    explicit LockKeys(QObject* parent = nullptr);

    [[nodiscard]] bool capsLock() const;
    [[nodiscard]] bool numLock() const;

    void start();

signals:
    void changed();

private:
    QTimer m_timer;
    QStringList m_capsLeds;
    QStringList m_numLeds;
    int m_pollsUntilScan = 0;
    bool m_capsLock = false;
    bool m_numLock = false;

    void poll();
    void scan();
};

} // namespace caelestia::shell::umbriel
