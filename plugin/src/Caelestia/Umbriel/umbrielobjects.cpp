#include "umbrielobjects.hpp"

#include <limits>
#include <utility>

namespace caelestia::shell::umbriel {

using Qt::StringLiterals::operator""_s;

namespace {

// Values of `fullscreen` in Hyprland's client objects
constexpr int FS_NONE = 0;
constexpr int FS_MAXIMISED = 1;
constexpr int FS_FULLSCREEN = 2;

// Fraction of the monitor which a fullscreen window has to cover to be considered as such
constexpr qreal MIN_COVERAGE = 0.9;

} // namespace

UmbrielObjectList::UmbrielObjectList(QObject* parent)
    : QObject(parent) {}

QList<QObject*> UmbrielObjectList::values() const {
    return m_values;
}

void UmbrielObjectList::setValues(const QList<QObject*>& values) {
    if (m_values == values)
        return;

    m_values = values;
    emit valuesChanged();
}

UmbrielToplevel::UmbrielToplevel(const QJsonObject& ipc, QObject* parent)
    : QObject(parent)
    , m_ipc(ipc)
    , m_initialClass(ipc.value(u"app_id"_s).toString())
    , m_initialTitle(ipc.value(u"title"_s).toString()) {}

QString UmbrielToplevel::address() const {
    return m_ipc.value(u"id"_s).toString();
}

QString UmbrielToplevel::title() const {
    return m_ipc.value(u"title"_s).toString();
}

bool UmbrielToplevel::activated() const {
    return m_ipc.value(u"active"_s).toBool();
}

bool UmbrielToplevel::urgent() const {
    return m_ipc.value(u"urgent"_s).toBool();
}

UmbrielWorkspace* UmbrielToplevel::workspace() const {
    return m_workspace;
}

UmbrielMonitor* UmbrielToplevel::monitor() const {
    return m_monitor;
}

QVariantMap UmbrielToplevel::lastIpcObject() const {
    return m_lastIpcObject;
}

bool UmbrielToplevel::visible() const {
    return m_ipc.value(u"visible"_s).toBool();
}

QString UmbrielToplevel::workspaceId() const {
    return m_ipc.value(u"workspace"_s).toString();
}

QString UmbrielToplevel::scratchpad() const {
    return m_ipc.value(u"scratchpad"_s).toString();
}

QString UmbrielToplevel::output() const {
    return m_ipc.value(u"output"_s).toString();
}

std::pair<int, int> UmbrielToplevel::stripPosition() const {
    constexpr int last = std::numeric_limits<int>::max();
    const int column = m_ipc.value(u"column"_s).toInt(-1);
    return column < 0 ? std::pair(last, last) : std::pair(column, m_ipc.value(u"row"_s).toInt());
}

QRect UmbrielToplevel::geometry() const {
    return { m_ipc.value(u"x"_s).toInt(), m_ipc.value(u"y"_s).toInt(), m_ipc.value(u"w"_s).toInt(),
        m_ipc.value(u"h"_s).toInt() };
}

bool UmbrielToplevel::coversMonitor() const {
    if (!m_ipc.value(u"fullscreen"_s).toBool() || !m_monitor)
        return false;

    // Not exact, because changing the gap (which game mode does) leaves the strip slightly scrolled
    const auto monitor = m_monitor->geometry();
    const auto covered = geometry().intersected(monitor);
    return covered.width() >= monitor.width() * MIN_COVERAGE && covered.height() >= monitor.height() * MIN_COVERAGE;
}

void UmbrielToplevel::setIpc(const QJsonObject& ipc) {
    const auto last = std::exchange(m_ipc, ipc);

    if (last.value(u"title"_s) != ipc.value(u"title"_s))
        emit titleChanged();
    if (last.value(u"active"_s) != ipc.value(u"active"_s))
        emit activatedChanged();
    if (last.value(u"urgent"_s) != ipc.value(u"urgent"_s))
        emit urgentChanged();
}

void UmbrielToplevel::setWorkspace(UmbrielWorkspace* workspace) {
    if (m_workspace == workspace)
        return;

    m_workspace = workspace;
    emit workspaceChanged();
}

void UmbrielToplevel::setMonitor(UmbrielMonitor* monitor) {
    if (m_monitor == monitor)
        return;

    m_monitor = monitor;
    emit monitorChanged();
}

bool UmbrielToplevel::updateIpcObject() {
    const auto rect = geometry();
    const auto tag = m_ipc.value(u"xdg_tag"_s).toString();
    const int fullscreen = coversMonitor()                        ? FS_FULLSCREEN
                           : m_ipc.value(u"maximized"_s).toBool() ? FS_MAXIMISED
                                                                  : FS_NONE;

    // The title is left out on purpose, as it can change often and has its own property
    QVariantMap object{
        { u"address"_s, address() },
        { u"class"_s, m_ipc.value(u"app_id"_s).toString() },
        { u"initialClass"_s, m_initialClass },
        { u"initialTitle"_s, m_initialTitle },
        { u"mapped"_s, true }, // Umbriel only lists mapped windows
        { u"hidden"_s, !visible() },
        { u"floating"_s, m_ipc.value(u"floating"_s).toBool() },
        { u"pinned"_s, m_ipc.value(u"pinned"_s).toBool() },
        { u"fullscreen"_s, fullscreen },
        { u"pid"_s, m_ipc.value(u"pid"_s).toInt(-1) },
        { u"xwayland"_s, m_ipc.value(u"xwayland"_s).toBool() },
        { u"tags"_s, tag.isEmpty() ? QStringList() : QStringList(tag) },
        { u"at"_s, m_lastIpcObject.value(u"at"_s) },
        { u"size"_s, m_lastIpcObject.value(u"size"_s) },
    };

    const bool stateChanged = object != m_lastIpcObject;
    object.insert(u"at"_s, QVariantList{ rect.x(), rect.y() });
    object.insert(u"size"_s, QVariantList{ rect.width(), rect.height() });
    m_pendingIpcObject = object;

    if (!stateChanged)
        return m_pendingIpcObject == m_lastIpcObject;

    flushGeometry();
    return true;
}

void UmbrielToplevel::flushGeometry() {
    if (m_pendingIpcObject == m_lastIpcObject)
        return;

    m_lastIpcObject = m_pendingIpcObject;
    emit lastIpcObjectChanged();
}

UmbrielWorkspace::UmbrielWorkspace(QString address, bool special, QObject* parent)
    : QObject(parent)
    , m_address(std::move(address))
    , m_special(special) {
    QObject::connect(&m_toplevels, &UmbrielObjectList::valuesChanged, this, &UmbrielWorkspace::lastIpcObjectChanged);
}

QString UmbrielWorkspace::address() const {
    return m_address;
}

bool UmbrielWorkspace::special() const {
    return m_special;
}

QString UmbrielWorkspace::name() const {
    return m_state.name;
}

int UmbrielWorkspace::index() const {
    return m_state.index;
}

bool UmbrielWorkspace::named() const {
    return m_state.named;
}

bool UmbrielWorkspace::active() const {
    return m_state.active;
}

bool UmbrielWorkspace::focused() const {
    return m_state.focused;
}

bool UmbrielWorkspace::urgent() const {
    return m_state.urgent;
}

UmbrielMonitor* UmbrielWorkspace::monitor() const {
    return m_monitor;
}

UmbrielObjectList* UmbrielWorkspace::toplevels() {
    return &m_toplevels;
}

QVariantMap UmbrielWorkspace::lastIpcObject() const {
    return {
        { u"address"_s, m_address },
        { u"name"_s, m_state.name },
        { u"type"_s, m_special ? u"special"_s : u"normal"_s },
        { u"windows"_s, m_toplevels.values().size() },
    };
}

void UmbrielWorkspace::setState(const State& state) {
    const auto last = std::exchange(m_state, state);

    if (last.name != state.name) {
        emit nameChanged();
        emit lastIpcObjectChanged();
    }
    if (last.index != state.index)
        emit indexChanged();
    if (last.named != state.named)
        emit namedChanged();
    if (last.active != state.active)
        emit activeChanged();
    if (last.focused != state.focused)
        emit focusedChanged();
    if (last.urgent != state.urgent)
        emit urgentChanged();
}

void UmbrielWorkspace::setMonitor(UmbrielMonitor* monitor) {
    if (m_monitor == monitor)
        return;

    m_monitor = monitor;
    emit monitorChanged();
}

void UmbrielWorkspace::setToplevels(const QList<QObject*>& toplevels) {
    m_toplevels.setValues(toplevels);
}

UmbrielMonitor::UmbrielMonitor(QString name, QObject* parent)
    : QObject(parent)
    , m_name(std::move(name)) {}

QString UmbrielMonitor::name() const {
    return m_name;
}

int UmbrielMonitor::id() const {
    return m_state.id;
}

QString UmbrielMonitor::description() const {
    return m_state.description;
}

QRect UmbrielMonitor::geometry() const {
    return m_state.geometry;
}

int UmbrielMonitor::x() const {
    return m_state.geometry.x();
}

int UmbrielMonitor::y() const {
    return m_state.geometry.y();
}

int UmbrielMonitor::width() const {
    return m_state.geometry.width();
}

int UmbrielMonitor::height() const {
    return m_state.geometry.height();
}

qreal UmbrielMonitor::scale() const {
    return m_state.scale;
}

qreal UmbrielMonitor::refreshRate() const {
    return m_state.refreshRate;
}

bool UmbrielMonitor::focused() const {
    return m_state.focused;
}

UmbrielWorkspace* UmbrielMonitor::activeWorkspace() const {
    return m_activeWorkspace;
}

UmbrielWorkspace* UmbrielMonitor::specialWorkspace() const {
    return m_specialWorkspace;
}

void UmbrielMonitor::setState(const State& state) {
    const auto last = std::exchange(m_state, state);

    if (last.id != state.id)
        emit idChanged();
    if (last.description != state.description)
        emit descriptionChanged();
    if (last.geometry != state.geometry)
        emit geometryChanged();
    if (!qFuzzyCompare(last.scale, state.scale))
        emit scaleChanged();
    if (!qFuzzyCompare(last.refreshRate + 1, state.refreshRate + 1))
        emit refreshRateChanged();
    if (last.focused != state.focused)
        emit focusedChanged();
}

void UmbrielMonitor::setActiveWorkspace(UmbrielWorkspace* workspace) {
    if (m_activeWorkspace == workspace)
        return;

    m_activeWorkspace = workspace;
    emit activeWorkspaceChanged();
}

void UmbrielMonitor::setSpecialWorkspace(UmbrielWorkspace* workspace) {
    if (m_specialWorkspace == workspace)
        return;

    m_specialWorkspace = workspace;
    emit specialWorkspaceChanged();
}

} // namespace caelestia::shell::umbriel
