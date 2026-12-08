import QtQuick
import Quickshell
import Quickshell.Hyprland
import Caelestia.Umbriel
import qs.components.misc

// Cleared when something other than the window is clicked. This is a HyprlandFocusGrab on Hyprland, while on
// Umbriel it is up to the drawers to catch clicks, as they are on every screen.
Scope {
    id: root

    required property var window
    property bool active
    property bool hyprGrabbed
    readonly property bool grabbed: Umbriel.available ? FocusGrabs.current === root : hyprGrabbed

    signal cleared

    function update(): void {
        if (!Umbriel.available)
            return;

        if (active)
            FocusGrabs.start(this);
        else
            FocusGrabs.end(this);
    }

    onActiveChanged: update()
    Component.onCompleted: update()
    Component.onDestruction: FocusGrabs?.end(this)

    LazyLoader {
        active: !Umbriel.available

        HyprlandFocusGrab {
            id: hyprGrab

            active: root.active
            windows: [root.window]
            onActiveChanged: root.hyprGrabbed = hyprGrab.active
            onCleared: root.cleared()
        }
    }
}
