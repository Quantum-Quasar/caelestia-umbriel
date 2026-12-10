#pragma once

#include <qfileinfo.h>
#include <qstring.h>
#include <qstringlist.h>

namespace caelestia::shell::util::umbriel {

// Path of the IPC socket if the shell is running on Umbriel, empty otherwise.
//
// The variables of either compositor can be present on the other: the systemd user manager outlives
// sessions, and compositors can be nested. XDG_CURRENT_DESKTOP is set by Umbriel itself, so it decides.
inline QString socketPath() {
    using Qt::StringLiterals::operator""_s;

    const auto desktops = qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(u':');
    const bool isUmbriel = desktops.contains(u"umbriel"_s, Qt::CaseInsensitive);
    if (!isUmbriel && (qEnvironmentVariableIsSet("HYPRLAND_INSTANCE_SIGNATURE") ||
                          desktops.contains(u"hyprland"_s, Qt::CaseInsensitive)))
        return {};

    const auto path = qEnvironmentVariable("UMBRIEL_SOCKET");
    if (!path.isEmpty() && QFileInfo::exists(path))
        return path;

    const auto fallback = u"%1/umbriel-%2.sock"_s.arg(
        qEnvironmentVariable("XDG_RUNTIME_DIR"), qEnvironmentVariable("WAYLAND_DISPLAY", u"wayland-0"_s));
    return isUmbriel && QFileInfo::exists(fallback) ? fallback : QString();
}

} // namespace caelestia::shell::util::umbriel
