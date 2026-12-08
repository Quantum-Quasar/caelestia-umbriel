import QtQuick
import Quickshell
import Quickshell.Hyprland
import Caelestia.Umbriel

// Cleared when something other than the window is clicked. This is a HyprlandFocusGrab on Hyprland, while on
// Umbriel it is up to the drawers to catch clicks, as they are on every screen.
Scope {
    id: root

    required property var window
    property bool active
    readonly property bool grabbed: Umbriel.available ? FocusGrabs.current === root : (grab.item as HyprlandFocusGrab)?.active ?? false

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
        id: grab

        active: !Umbriel.available

        HyprlandFocusGrab {
            active: root.active
            windows: [root.window]
            onCleared: root.cleared()
        }
    }
}
