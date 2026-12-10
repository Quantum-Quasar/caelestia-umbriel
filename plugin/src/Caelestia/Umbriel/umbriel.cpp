#include "umbriel.hpp"

#include <qjsondocument.h>
#include <qloggingcategory.h>

#include <algorithm>
#include <array>
#include <utility>

#include "services/hyprdevices.hpp"
#include "util/umbriel.hpp"

namespace caelestia::shell::umbriel {

using Qt::StringLiterals::operator""_s;

namespace {

Q_LOGGING_CATEGORY(lcUmbriel, "caelestia.umbriel", QtInfoMsg)

constexpr int GEOMETRY_INTERVAL = 100;

constexpr QLatin1StringView SPECIAL_PREFIX("special:");

struct OptionMapping {
    QLatin1StringView hyprland;
    QLatin1StringView umbriel;
    bool isBool;
};

// Umbriel has a single gap for what Hyprland splits into gaps_in and gaps_out
constexpr std::array OPTION_MAPPINGS{
    OptionMapping{ QLatin1StringView("animations:enabled"), QLatin1StringView("animation.enabled"), true },
    OptionMapping{ QLatin1StringView("decoration:blur:enabled"), QLatin1StringView("appearance.blur.enabled"), true },
    OptionMapping{
        QLatin1StringView("decoration:shadow:enabled"), QLatin1StringView("appearance.shadow.enabled"), true },
    OptionMapping{ QLatin1StringView("decoration:rounding"), QLatin1StringView("appearance.corner_radius"), false },
    OptionMapping{ QLatin1StringView("general:border_size"), QLatin1StringView("appearance.border_width"), false },
    OptionMapping{ QLatin1StringView("general:gaps_in"), QLatin1StringView("layout.gap"), false },
    OptionMapping{ QLatin1StringView("general:gaps_out"), QLatin1StringView("layout.gap"), false },
};

// JSON scalars and arrays are also valid TOML
QString toToml(const QVariant& value) {
    auto json =
        QString::fromUtf8(QJsonDocument(QJsonArray{ QJsonValue::fromVariant(value) }).toJson(QJsonDocument::Compact));
    return json.sliced(1, json.size() - 2);
}

// Translate options to Umbriel config keys and TOML values
QMap<QString, QString> toUmbrielOptions(const QVariantMap& options) {
    QMap<QString, QString> result;

    for (const auto& [key, value] : options.asKeyValueRange()) {
        if (!key.contains(u':')) {
            result.insert(key, toToml(value));
            continue;
        }

        const auto mapping = std::ranges::find(OPTION_MAPPINGS, key, &OptionMapping::hyprland);
        if (mapping != OPTION_MAPPINGS.end())
            result.insert(mapping->umbriel, toToml(mapping->isBool ? QVariant(value.toBool()) : value));
        else
            qCInfo(lcUmbriel) << "Ignoring option without an equivalent in Umbriel:" << key;
    }

    return result;
}

// Drop the objects which aren't in `keep`. They are only deleted once control returns to the event
// loop, so nothing is left dangling as long as the rest of the sync clears the references to them.
template <typename T> void prune(QHash<QString, T*>& map, const QList<QObject*>& keep) {
    map.removeIf([&keep](const auto& it) {
        if (keep.contains(it.value()))
            return false;
        it.value()->deleteLater();
        return true;
    });
}

} // namespace

Umbriel::Umbriel(QObject* parent)
    : QObject(parent)
    , m_socketPath(util::umbriel::socketPath())
    , m_ipc(m_socketPath, { u"outputs"_s, u"workspaces"_s, u"windows"_s, u"keyboard_layout"_s, u"theme"_s })
    , m_devices(new services::hypr::HyprDevices(this)) {
    if (!available())
        return;

    m_geometryTimer.setSingleShot(true);
    m_geometryTimer.setInterval(GEOMETRY_INTERVAL);
    QObject::connect(&m_geometryTimer, &QTimer::timeout, this, [this] {
        for (auto* const toplevel : std::as_const(m_toplevelMap))
            toplevel->flushGeometry();
    });

    QObject::connect(&m_ipc, &UmbrielIpc::eventReceived, this, &Umbriel::handleEvent);
    QObject::connect(&m_lockKeys, &LockKeys::changed, this, &Umbriel::updateKeyboard);

    m_lockKeys.start();
    updateKeyboard();

    m_ipc.start();
    refreshOptions();
}

bool Umbriel::available() const {
    return !m_socketPath.isEmpty();
}

UmbrielObjectList* Umbriel::toplevels() {
    return &m_toplevels;
}

UmbrielObjectList* Umbriel::workspaces() {
    return &m_workspaces;
}

UmbrielObjectList* Umbriel::monitors() {
    return &m_monitors;
}

UmbrielMonitor* Umbriel::focusedMonitor() const {
    return m_focusedMonitor;
}

UmbrielWorkspace* Umbriel::focusedWorkspace() const {
    return m_focusedWorkspace;
}

UmbrielToplevel* Umbriel::activeToplevel() const {
    return m_activeToplevel;
}

services::hypr::HyprDevices* Umbriel::devices() const {
    return m_devices;
}

QStringList Umbriel::keyboardLayouts() const {
    return m_keyboardLayouts;
}

int Umbriel::keyboardLayoutIndex() const {
    return m_keyboardLayoutIndex;
}

QVariantMap Umbriel::options() const {
    return m_options;
}

void Umbriel::action(const QString& name, const QVariantMap& args) {
    if (!available())
        return;

    auto request = QJsonObject::fromVariantMap(args);
    request.insert(u"cmd"_s, u"action"_s);
    request.insert(u"action"_s, name);
    m_ipc.request(request);
}

void Umbriel::focusWorkspace(UmbrielWorkspace* workspace) {
    if (!workspace)
        return;

    if (workspace->special())
        toggleScratchpad(workspace->name().sliced(SPECIAL_PREFIX.size()));
    else if (workspace->monitor())
        action(u"workspace-switch"_s,
            { { u"workspace"_s, workspace->index() }, { u"output"_s, workspace->monitor()->name() } });
}

void Umbriel::toggleScratchpad(const QString& name) {
    if (!available())
        return;

    const auto toggle = [this](const QString& scratchpad) {
        // The implicit scratchpad can only be selected by leaving out the name
        action(u"scratchpad-toggle"_s, scratchpad.isEmpty() || scratchpad == u"default"_s
                                           ? QVariantMap()
                                           : QVariantMap{ { u"scratchpad"_s, scratchpad } });
    };

    if (!name.isEmpty()) {
        toggle(name);
        return;
    }

    // Hide the one on screen, or bring back the last used one
    if (const auto* const shown = m_focusedMonitor ? m_focusedMonitor->specialWorkspace() : nullptr) {
        toggle(shown->name().sliced(SPECIAL_PREFIX.size()));
        return;
    }
    if (m_workspaceMap.contains(SPECIAL_PREFIX + m_lastScratchpad)) {
        toggle(m_lastScratchpad);
        return;
    }

    // Prefer one with windows, then the first in the config
    const auto workspaces = m_workspaces.values();
    const auto populated = std::ranges::find_if(workspaces, [](const QObject* workspace) {
        return static_cast<const UmbrielWorkspace*>(workspace)->special();
    });
    if (populated != workspaces.end()) {
        toggle(static_cast<UmbrielWorkspace*>(*populated)->name().sliced(SPECIAL_PREFIX.size()));
        return;
    }

    m_ipc.request({ { u"cmd"_s, u"config-get"_s }, { u"args"_s, QJsonArray{ u"scratchpad"_s } } },
        [toggle](bool ok, const QJsonValue& result) {
            const auto scratchpads = ok ? result.toObject().value(u"value"_s).toArray() : QJsonArray();
            toggle(scratchpads.isEmpty() ? QString() : scratchpads.first().toObject().value(u"name"_s).toString());
        });
}

// Moving and pinning only work on the focused window. Requests are ordered, so focusing it first is enough.

void Umbriel::moveToplevel(UmbrielToplevel* toplevel, UmbrielWorkspace* workspace) {
    if (!toplevel || !workspace || workspace->special() || !workspace->monitor())
        return;

    action(u"window-focus"_s, { { u"window"_s, toplevel->address() } });
    action(u"window-move-to-workspace"_s,
        { { u"workspace"_s, workspace->index() }, { u"output"_s, workspace->monitor()->name() } });
}

void Umbriel::togglePinned(UmbrielToplevel* toplevel) {
    if (!toplevel)
        return;

    action(u"window-focus"_s, { { u"window"_s, toplevel->address() } });
    action(u"window-toggle-pinned"_s);
}

void Umbriel::switchKeyboardLayout(int index) {
    const auto count = static_cast<int>(m_keyboardLayouts.size());
    if (index < 0 || index >= count || m_keyboardLayoutIndex < 0)
        return;

    // Layouts can only be cycled through
    const int steps = (index - m_keyboardLayoutIndex + count) % count;
    for (int i = 0; i < steps; i++)
        action(u"keyboard-layout-next"_s);
}

void Umbriel::refreshOptions() {
    if (!available())
        return;

    for (const auto& name : { u"general:border_size"_s, u"decoration:rounding"_s }) {
        const auto mapping = std::ranges::find(OPTION_MAPPINGS, name, &OptionMapping::hyprland);
        m_ipc.request({ { u"cmd"_s, u"config-get"_s }, { u"args"_s, QJsonArray{ QString(mapping->umbriel) } } },
            [this, name](bool ok, const QJsonValue& result) {
                if (ok)
                    setOption(name, result.toObject().value(u"value"_s).toVariant());
            });
    }
}

void Umbriel::applyOptions(const QVariantMap& options) {
    if (!available())
        return;

    const auto umbrielOptions = toUmbrielOptions(options);
    for (const auto& [key, value] : umbrielOptions.asKeyValueRange())
        m_ipc.request({ { u"cmd"_s, u"config-set"_s }, { u"args"_s, QJsonArray{ key, value } } });
    refreshOptions();
}

void Umbriel::resetOptions(const QVariantMap& options) {
    if (!available())
        return;

    const auto umbrielOptions = toUmbrielOptions(options);
    for (auto it = umbrielOptions.constBegin(); it != umbrielOptions.constEnd(); ++it) {
        // Fails if there is no override, which is the state we want anyway
        m_ipc.request(
            { { u"cmd"_s, u"config-unset"_s }, { u"args"_s, QJsonArray{ it.key() } } }, [](bool, const QJsonValue&) {
            });
    }
    refreshOptions();
}

void Umbriel::handleEvent(const QString& event, const QJsonValue& data) {
    if (event == u"outputs"_s) {
        m_outputData = data.toArray();
        sync();
    } else if (event == u"workspaces"_s) {
        m_workspaceData = data.toArray();
        sync();
    } else if (event == u"windows"_s) {
        m_windowData = data.toArray();
        sync();
    } else if (event == u"keyboard_layout"_s) {
        const auto layouts = data[u"names"_s].toVariant().toStringList();
        const int index = data[u"current_index"_s].toInt(-1);

        if (m_keyboardLayouts != layouts) {
            m_keyboardLayouts = layouts;
            emit keyboardLayoutsChanged();
        }
        if (m_keyboardLayoutIndex != index) {
            m_keyboardLayoutIndex = index;
            emit keyboardLayoutIndexChanged();
        }
        updateKeyboard();
    } else if (event == u"theme"_s) {
        setOption(u"decoration:rounding"_s, data[u"corner_radius"_s].toVariant());
    }
}

void Umbriel::sync() {
    // The snapshots reference each other, so wait until there is one of each
    if (!m_outputData || !m_workspaceData || !m_windowData)
        return;

    syncMonitors();
    syncWorkspaces();
    syncToplevels();
    syncFocus();
}

void Umbriel::syncMonitors() {
    QList<QObject*> monitors;

    int id = 0;
    for (const auto& value : std::as_const(*m_outputData)) {
        const auto data = value.toObject();
        const int monitorId = id++;
        if (!data.value(u"enabled"_s).toBool())
            continue;

        const auto name = data.value(u"name"_s).toString();
        auto*& monitor = m_monitorMap[name];
        if (!monitor)
            monitor = new UmbrielMonitor(name, this);

        const auto position = data.value(u"position"_s);
        const auto size = data.value(u"logical_size"_s);
        const auto modes = data.value(u"modes"_s).toArray();
        const auto mode = std::ranges::find_if(modes, [](const QJsonValue& m) {
            return m[u"current"_s].toBool();
        });

        monitor->setState({
            .id = monitorId,
            .description = data.value(u"description"_s).toString(),
            .geometry = { position[u"x"_s].toInt(), position[u"y"_s].toInt(), size[u"width"_s].toInt(),
                size[u"height"_s].toInt() },
            .scale = data.value(u"scale"_s).toDouble(1),
            .refreshRate = mode == modes.end() ? 0 : (*mode)[u"refresh_mhz"_s].toDouble() / 1000,
            .focused = data.value(u"focused"_s).toBool(),
        });
        monitors << monitor;
    }

    prune(m_monitorMap, monitors);
    m_monitors.setValues(monitors);
}

void Umbriel::syncWorkspaces() {
    QList<QObject*> workspaces;

    for (const auto& value : std::as_const(*m_workspaceData)) {
        const auto data = value.toObject();
        const auto id = data.value(u"id"_s).toString();
        auto*& workspace = m_workspaceMap[id];
        if (!workspace)
            workspace = new UmbrielWorkspace(id, false, this);

        workspace->setState({
            .name = data.value(u"name"_s).toString(),
            .index = data.value(u"index"_s).toInt(-1),
            .named = data.value(u"named"_s).toBool(),
            .active = data.value(u"active"_s).toBool(),
            .focused = data.value(u"focused"_s).toBool(),
            .urgent = data.value(u"urgent"_s).toBool(),
        });
        workspace->setMonitor(m_monitorMap.value(data.value(u"output"_s).toString()));
        workspaces << workspace;
    }

    // Umbriel doesn't list scratchpads, so derive them from their windows
    struct Scratchpad {
        bool urgent = false;
        UmbrielMonitor* shownOn = nullptr;
    };

    QMap<QString, Scratchpad> scratchpads;
    for (const auto& value : std::as_const(*m_windowData)) {
        const auto name = value[u"scratchpad"_s].toString();
        if (name.isEmpty())
            continue;

        auto& scratchpad = scratchpads[name];
        scratchpad.urgent |= value[u"urgent"_s].toBool();
        if (value[u"visible"_s].toBool())
            scratchpad.shownOn = m_monitorMap.value(value[u"output"_s].toString());
    }

    for (const auto& [name, scratchpad] : scratchpads.asKeyValueRange()) {
        const auto address = SPECIAL_PREFIX + name;
        auto*& workspace = m_workspaceMap[address];
        if (!workspace)
            workspace = new UmbrielWorkspace(address, true, this);

        const auto* const monitor = scratchpad.shownOn;
        workspace->setState({
            .name = address,
            .active = monitor != nullptr,
            .focused = monitor && monitor->focused(),
            .urgent = scratchpad.urgent,
        });
        workspace->setMonitor(scratchpad.shownOn);
        workspaces << workspace;
    }

    prune(m_workspaceMap, workspaces);
    m_workspaces.setValues(workspaces);
}

void Umbriel::syncToplevels() {
    QHash<QString, QJsonObject> windows;
    QStringList added;
    for (const auto& value : std::as_const(*m_windowData)) {
        const auto data = value.toObject();
        const auto id = data.value(u"id"_s).toString();
        windows.insert(id, data);
        if (!m_toplevelMap.contains(id))
            added << id;
    }

    // Umbriel lists the last focused window first, so keep our own order
    auto toplevels = m_toplevels.values();
    toplevels.removeIf([&windows](const QObject* toplevel) {
        return !windows.contains(static_cast<const UmbrielToplevel*>(toplevel)->address());
    });
    for (const auto& id : std::as_const(added)) {
        auto* const toplevel = new UmbrielToplevel(windows.value(id), this);
        m_toplevelMap.insert(id, toplevel);
        toplevels << toplevel;
    }
    prune(m_toplevelMap, toplevels);

    QHash<UmbrielWorkspace*, QList<QObject*>> workspaceToplevels;
    bool geometryPending = false;

    for (auto* const object : std::as_const(toplevels)) {
        auto* const toplevel = static_cast<UmbrielToplevel*>(object);
        toplevel->setIpc(windows.value(toplevel->address()));

        const auto scratchpad = toplevel->scratchpad();
        auto* workspace =
            m_workspaceMap.value(scratchpad.isEmpty() ? toplevel->workspaceId() : SPECIAL_PREFIX + scratchpad);
        // A window can arrive before its new workspace, so keep it where it was until that does
        if (!workspace && m_workspaces.values().contains(toplevel->workspace()))
            workspace = toplevel->workspace();

        toplevel->setWorkspace(workspace);
        toplevel->setMonitor(m_monitorMap.value(toplevel->output()));
        geometryPending |= !toplevel->updateIpcObject();

        if (workspace)
            workspaceToplevels[workspace] << toplevel;
    }

    const auto workspaces = m_workspaces.values();
    for (auto* const object : workspaces) {
        auto* const workspace = static_cast<UmbrielWorkspace*>(object);
        auto list = workspaceToplevels.value(workspace);
        std::ranges::stable_sort(list, {}, [](const QObject* toplevel) {
            return static_cast<const UmbrielToplevel*>(toplevel)->stripPosition();
        });
        workspace->setToplevels(list);
    }

    m_toplevels.setValues(toplevels);

    if (geometryPending && !m_geometryTimer.isActive())
        m_geometryTimer.start();
}

void Umbriel::syncFocus() {
    UmbrielMonitor* focusedMonitor = nullptr;
    const auto workspaces = m_workspaces.values();
    const auto monitors = m_monitors.values();

    for (auto* const monitorObject : monitors) {
        auto* const monitor = static_cast<UmbrielMonitor*>(monitorObject);
        if (monitor->focused())
            focusedMonitor = monitor;

        UmbrielWorkspace* active = nullptr;
        UmbrielWorkspace* special = nullptr;
        for (auto* const object : workspaces) {
            auto* const workspace = static_cast<UmbrielWorkspace*>(object);
            if (workspace->monitor() == monitor && workspace->active())
                (workspace->special() ? special : active) = workspace;
        }
        monitor->setActiveWorkspace(active);
        monitor->setSpecialWorkspace(special);
    }

    if (m_focusedMonitor != focusedMonitor) {
        m_focusedMonitor = focusedMonitor;
        emit focusedMonitorChanged();
    }

    auto* const focusedWorkspace = focusedMonitor ? focusedMonitor->activeWorkspace() : nullptr;
    if (m_focusedWorkspace != focusedWorkspace) {
        m_focusedWorkspace = focusedWorkspace;
        emit focusedWorkspaceChanged();
    }

    if (focusedMonitor && focusedMonitor->specialWorkspace())
        m_lastScratchpad = focusedMonitor->specialWorkspace()->name().sliced(SPECIAL_PREFIX.size());

    auto* const activeToplevel = findActiveToplevel();
    if (m_activeToplevel != activeToplevel) {
        m_activeToplevel = activeToplevel;
        emit activeToplevelChanged();
    }
}

UmbrielToplevel* Umbriel::findActiveToplevel() const {
    const auto toplevels = m_toplevels.values();
    for (auto* const object : toplevels) {
        auto* const toplevel = static_cast<UmbrielToplevel*>(object);
        if (toplevel->activated())
            return toplevel;
    }

    // No window is active while a layer has the keyboard. The scratchpad's last window stays the active
    // one for as long as it is on screen, and workspaces know which of their windows gets the focus back.
    if (m_activeToplevel && toplevels.contains(m_activeToplevel) && !m_activeToplevel->scratchpad().isEmpty() &&
        m_activeToplevel->visible())
        return m_activeToplevel;

    for (const auto& value : std::as_const(*m_workspaceData)) {
        if (value[u"focused"_s].toBool())
            return m_toplevelMap.value(value[u"focused_window"_s].toString());
    }

    return nullptr;
}

void Umbriel::updateKeyboard() {
    m_devices->updateLastIpcObject(
        { { u"keyboards"_s, QJsonArray{ QJsonObject{
                                { u"address"_s, u"umbriel"_s },
                                { u"name"_s, u"umbriel"_s },
                                { u"main"_s, true },
                                { u"active_keymap"_s, m_keyboardLayouts.value(m_keyboardLayoutIndex) },
                                { u"capsLock"_s, m_lockKeys.capsLock() },
                                { u"numLock"_s, m_lockKeys.numLock() },
                            } } } });
}

void Umbriel::setOption(const QString& name, const QVariant& value) {
    if (m_options.value(name) == value)
        return;

    m_options.insert(name, value);
    emit optionsChanged();
}

} // namespace caelestia::shell::umbriel
