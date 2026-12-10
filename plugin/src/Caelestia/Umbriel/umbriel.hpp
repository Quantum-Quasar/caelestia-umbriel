#pragma once

#include <qhash.h>
#include <qjsonarray.h>
#include <qobject.h>
#include <qqmlintegration.h>
#include <qtimer.h>
#include <qvariant.h>

#include <optional>

#include "lockkeys.hpp"
#include "umbrielipc.hpp"
#include "umbrielobjects.hpp"

namespace caelestia::shell::services::hypr {

class HyprDevices;

}

namespace caelestia::shell::umbriel {

// State and control of the Umbriel compositor (https://github.com/noctalia-dev/umbriel).
// Does nothing when the shell isn't running on Umbriel.
class Umbriel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_MOC_INCLUDE("services/hyprdevices.hpp")

    // Whether the shell is running on Umbriel
    Q_PROPERTY(bool available READ available CONSTANT)

    Q_PROPERTY(caelestia::shell::umbriel::UmbrielObjectList* toplevels READ toplevels CONSTANT)
    // Workspaces of all monitors, followed by the scratchpads which have windows
    Q_PROPERTY(caelestia::shell::umbriel::UmbrielObjectList* workspaces READ workspaces CONSTANT)
    Q_PROPERTY(caelestia::shell::umbriel::UmbrielObjectList* monitors READ monitors CONSTANT)

    Q_PROPERTY(
        caelestia::shell::umbriel::UmbrielMonitor* focusedMonitor READ focusedMonitor NOTIFY focusedMonitorChanged)
    Q_PROPERTY(caelestia::shell::umbriel::UmbrielWorkspace* focusedWorkspace READ focusedWorkspace NOTIFY
            focusedWorkspaceChanged)
    // The focused window. Stays set while a layer (e.g. the launcher) has the keyboard.
    Q_PROPERTY(
        caelestia::shell::umbriel::UmbrielToplevel* activeToplevel READ activeToplevel NOTIFY activeToplevelChanged)

    // All keyboards as a single one, because Umbriel shares the layout and lock keys between them
    Q_PROPERTY(caelestia::shell::services::hypr::HyprDevices* devices READ devices CONSTANT)
    Q_PROPERTY(QStringList keyboardLayouts READ keyboardLayouts NOTIFY keyboardLayoutsChanged)
    Q_PROPERTY(int keyboardLayoutIndex READ keyboardLayoutIndex NOTIFY keyboardLayoutIndexChanged)

    // Config values under the names of the equivalent Hyprland options
    Q_PROPERTY(QVariantMap options READ options NOTIFY optionsChanged)

public:
    explicit Umbriel(QObject* parent = nullptr);

    [[nodiscard]] bool available() const;
    [[nodiscard]] UmbrielObjectList* toplevels();
    [[nodiscard]] UmbrielObjectList* workspaces();
    [[nodiscard]] UmbrielObjectList* monitors();
    [[nodiscard]] UmbrielMonitor* focusedMonitor() const;
    [[nodiscard]] UmbrielWorkspace* focusedWorkspace() const;
    [[nodiscard]] UmbrielToplevel* activeToplevel() const;
    [[nodiscard]] services::hypr::HyprDevices* devices() const;
    [[nodiscard]] QStringList keyboardLayouts() const;
    [[nodiscard]] int keyboardLayoutIndex() const;
    [[nodiscard]] QVariantMap options() const;

    // Run an action, with the arguments described in Umbriel's IPC docs
    Q_INVOKABLE void action(const QString& name, const QVariantMap& args = {});

    Q_INVOKABLE void focusWorkspace(caelestia::shell::umbriel::UmbrielWorkspace* workspace);
    // Show or hide a scratchpad. With an empty name, picks the one which is most likely wanted.
    Q_INVOKABLE void toggleScratchpad(const QString& name = {});

    Q_INVOKABLE void moveToplevel(
        caelestia::shell::umbriel::UmbrielToplevel* toplevel, caelestia::shell::umbriel::UmbrielWorkspace* workspace);
    Q_INVOKABLE void togglePinned(caelestia::shell::umbriel::UmbrielToplevel* toplevel);

    Q_INVOKABLE void switchKeyboardLayout(int index);

    Q_INVOKABLE void refreshOptions();
    // Override config values until resetOptions is called with the same options. Takes Umbriel keys
    // (e.g. appearance.blur.enabled) as well as the Hyprland options which have an equivalent.
    Q_INVOKABLE void applyOptions(const QVariantMap& options);
    Q_INVOKABLE void resetOptions(const QVariantMap& options);

signals:
    void focusedMonitorChanged();
    void focusedWorkspaceChanged();
    void activeToplevelChanged();
    void keyboardLayoutsChanged();
    void keyboardLayoutIndexChanged();
    void optionsChanged();

private:
    const QString m_socketPath;
    UmbrielIpc m_ipc;
    LockKeys m_lockKeys;
    QTimer m_geometryTimer;

    // Last snapshots, unset until the first event of each kind
    std::optional<QJsonArray> m_outputData;
    std::optional<QJsonArray> m_workspaceData;
    std::optional<QJsonArray> m_windowData;

    QHash<QString, UmbrielMonitor*> m_monitorMap;
    QHash<QString, UmbrielWorkspace*> m_workspaceMap;
    QHash<QString, UmbrielToplevel*> m_toplevelMap;

    UmbrielObjectList m_toplevels;
    UmbrielObjectList m_workspaces;
    UmbrielObjectList m_monitors;

    UmbrielMonitor* m_focusedMonitor = nullptr;
    UmbrielWorkspace* m_focusedWorkspace = nullptr;
    UmbrielToplevel* m_activeToplevel = nullptr;
    QString m_lastScratchpad;

    services::hypr::HyprDevices* const m_devices;
    QStringList m_keyboardLayouts;
    int m_keyboardLayoutIndex = -1;

    QVariantMap m_options;

    void handleEvent(const QString& event, const QJsonValue& data);
    void sync();
    void syncMonitors();
    void syncWorkspaces();
    void syncToplevels();
    void syncFocus();
    void updateKeyboard();
    void setOption(const QString& name, const QVariant& value);

    [[nodiscard]] UmbrielToplevel* findActiveToplevel() const;
};

} // namespace caelestia::shell::umbriel
