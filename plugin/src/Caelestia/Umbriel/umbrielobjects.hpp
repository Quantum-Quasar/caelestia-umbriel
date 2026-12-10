#pragma once

#include <qjsonobject.h>
#include <qobject.h>
#include <qqmlintegration.h>
#include <qrect.h>
#include <qvariant.h>

// These types intentionally mirror the parts of Quickshell's HyprlandToplevel, HyprlandWorkspace and
// HyprlandMonitor which the shell uses (including the keys of lastIpcObject), so QML can use either
// without caring which compositor it is running on.

namespace caelestia::shell::umbriel {

class UmbrielMonitor;
class UmbrielWorkspace;

// Same interface as Quickshell's ObjectModel
class UmbrielObjectList : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("UmbrielObjectList instances can only be retrieved from Umbriel")

    Q_PROPERTY(QList<QObject*> values READ values NOTIFY valuesChanged)

public:
    explicit UmbrielObjectList(QObject* parent = nullptr);

    [[nodiscard]] QList<QObject*> values() const;
    void setValues(const QList<QObject*>& values);

signals:
    void valuesChanged();

private:
    QList<QObject*> m_values;
};

class UmbrielToplevel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("UmbrielToplevel instances can only be retrieved from Umbriel")

    Q_PROPERTY(QString address READ address CONSTANT)
    Q_PROPERTY(QString title READ title NOTIFY titleChanged)
    Q_PROPERTY(bool activated READ activated NOTIFY activatedChanged)
    Q_PROPERTY(bool urgent READ urgent NOTIFY urgentChanged)
    Q_PROPERTY(caelestia::shell::umbriel::UmbrielWorkspace* workspace READ workspace NOTIFY workspaceChanged)
    Q_PROPERTY(caelestia::shell::umbriel::UmbrielMonitor* monitor READ monitor NOTIFY monitorChanged)
    Q_PROPERTY(QVariantMap lastIpcObject READ lastIpcObject NOTIFY lastIpcObjectChanged)

public:
    explicit UmbrielToplevel(const QJsonObject& ipc, QObject* parent = nullptr);

    [[nodiscard]] QString address() const;
    [[nodiscard]] QString title() const;
    [[nodiscard]] bool activated() const;
    [[nodiscard]] bool urgent() const;
    [[nodiscard]] UmbrielWorkspace* workspace() const;
    [[nodiscard]] UmbrielMonitor* monitor() const;
    [[nodiscard]] QVariantMap lastIpcObject() const;

    [[nodiscard]] bool visible() const;
    [[nodiscard]] QString workspaceId() const;
    [[nodiscard]] QString scratchpad() const;
    [[nodiscard]] QString output() const;
    // Position in the scrolling strip, or (max, max) for windows which aren't in one
    [[nodiscard]] std::pair<int, int> stripPosition() const;

    void setIpc(const QJsonObject& ipc);
    void setWorkspace(UmbrielWorkspace* workspace);
    void setMonitor(UmbrielMonitor* monitor);

    // Rebuild lastIpcObject. Returns false if only the geometry changed, in which case the change
    // is held back until flushGeometry, as the geometry changes every frame while a window is dragged.
    bool updateIpcObject();
    void flushGeometry();

signals:
    void titleChanged();
    void activatedChanged();
    void urgentChanged();
    void workspaceChanged();
    void monitorChanged();
    void lastIpcObjectChanged();

private:
    QJsonObject m_ipc;
    QString m_initialClass;
    QString m_initialTitle;
    UmbrielWorkspace* m_workspace = nullptr;
    UmbrielMonitor* m_monitor = nullptr;
    QVariantMap m_lastIpcObject;
    QVariantMap m_pendingIpcObject;

    // Whether the window is fullscreen and actually covers its monitor. Scrolling away from a
    // fullscreen window keeps it fullscreen but moves it off the monitor.
    [[nodiscard]] bool coversMonitor() const;
    [[nodiscard]] QRect geometry() const;
};

class UmbrielWorkspace : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("UmbrielWorkspace instances can only be retrieved from Umbriel")

    // The workspace's stable id (e.g. DP-1:3), or special:<name> for a scratchpad
    Q_PROPERTY(QString address READ address CONSTANT)
    Q_PROPERTY(bool special READ special CONSTANT)
    Q_PROPERTY(QString name READ name NOTIFY nameChanged)
    // 1-based position on its monitor, or -1 for a scratchpad
    Q_PROPERTY(int index READ index NOTIFY indexChanged)
    Q_PROPERTY(bool named READ named NOTIFY namedChanged)
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(bool focused READ focused NOTIFY focusedChanged)
    Q_PROPERTY(bool urgent READ urgent NOTIFY urgentChanged)
    Q_PROPERTY(caelestia::shell::umbriel::UmbrielMonitor* monitor READ monitor NOTIFY monitorChanged)
    Q_PROPERTY(caelestia::shell::umbriel::UmbrielObjectList* toplevels READ toplevels CONSTANT)
    Q_PROPERTY(QVariantMap lastIpcObject READ lastIpcObject NOTIFY lastIpcObjectChanged)

public:
    struct State {
        QString name;
        int index = -1;
        bool named = false;
        bool active = false;
        bool focused = false;
        bool urgent = false;
    };

    explicit UmbrielWorkspace(QString address, bool special, QObject* parent = nullptr);

    [[nodiscard]] QString address() const;
    [[nodiscard]] bool special() const;
    [[nodiscard]] QString name() const;
    [[nodiscard]] int index() const;
    [[nodiscard]] bool named() const;
    [[nodiscard]] bool active() const;
    [[nodiscard]] bool focused() const;
    [[nodiscard]] bool urgent() const;
    [[nodiscard]] UmbrielMonitor* monitor() const;
    [[nodiscard]] UmbrielObjectList* toplevels();
    [[nodiscard]] QVariantMap lastIpcObject() const;

    void setState(const State& state);
    void setMonitor(UmbrielMonitor* monitor);
    void setToplevels(const QList<QObject*>& toplevels);

signals:
    void nameChanged();
    void indexChanged();
    void namedChanged();
    void activeChanged();
    void focusedChanged();
    void urgentChanged();
    void monitorChanged();
    void lastIpcObjectChanged();

private:
    const QString m_address;
    const bool m_special;
    State m_state;
    UmbrielMonitor* m_monitor = nullptr;
    UmbrielObjectList m_toplevels;
};

class UmbrielMonitor : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("UmbrielMonitor instances can only be retrieved from Umbriel")

    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(int id READ id NOTIFY idChanged)
    Q_PROPERTY(QString description READ description NOTIFY descriptionChanged)
    Q_PROPERTY(int x READ x NOTIFY geometryChanged)
    Q_PROPERTY(int y READ y NOTIFY geometryChanged)
    Q_PROPERTY(int width READ width NOTIFY geometryChanged)
    Q_PROPERTY(int height READ height NOTIFY geometryChanged)
    Q_PROPERTY(qreal scale READ scale NOTIFY scaleChanged)
    Q_PROPERTY(qreal refreshRate READ refreshRate NOTIFY refreshRateChanged)
    Q_PROPERTY(bool focused READ focused NOTIFY focusedChanged)
    Q_PROPERTY(
        caelestia::shell::umbriel::UmbrielWorkspace* activeWorkspace READ activeWorkspace NOTIFY activeWorkspaceChanged)
    // The scratchpad currently shown on this monitor
    Q_PROPERTY(caelestia::shell::umbriel::UmbrielWorkspace* specialWorkspace READ specialWorkspace NOTIFY
            specialWorkspaceChanged)

public:
    struct State {
        int id = -1;
        QString description;
        QRect geometry;
        qreal scale = 1;
        qreal refreshRate = 0;
        bool focused = false;
    };

    explicit UmbrielMonitor(QString name, QObject* parent = nullptr);

    [[nodiscard]] QString name() const;
    [[nodiscard]] int id() const;
    [[nodiscard]] QString description() const;
    [[nodiscard]] QRect geometry() const;
    [[nodiscard]] int x() const;
    [[nodiscard]] int y() const;
    // Logical size, unlike HyprlandMonitor
    [[nodiscard]] int width() const;
    [[nodiscard]] int height() const;
    [[nodiscard]] qreal scale() const;
    [[nodiscard]] qreal refreshRate() const;
    [[nodiscard]] bool focused() const;
    [[nodiscard]] UmbrielWorkspace* activeWorkspace() const;
    [[nodiscard]] UmbrielWorkspace* specialWorkspace() const;

    void setState(const State& state);
    void setActiveWorkspace(UmbrielWorkspace* workspace);
    void setSpecialWorkspace(UmbrielWorkspace* workspace);

signals:
    void idChanged();
    void descriptionChanged();
    void geometryChanged();
    void scaleChanged();
    void refreshRateChanged();
    void focusedChanged();
    void activeWorkspaceChanged();
    void specialWorkspaceChanged();

private:
    const QString m_name;
    State m_state;
    UmbrielWorkspace* m_activeWorkspace = nullptr;
    UmbrielWorkspace* m_specialWorkspace = nullptr;
};

} // namespace caelestia::shell::umbriel
