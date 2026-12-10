import QtQuick
import Quickshell
import Quickshell.Hyprland
import Caelestia.Umbriel
import qs.components.misc

// A global shortcut on Hyprland. Can also be used through IPC, which is the only way on Umbriel.
Scope {
    id: root

    property string name
    property string description

    signal pressed
    signal released

    Component.onCompleted: CustomShortcuts.add(this)
    Component.onDestruction: CustomShortcuts?.remove(this)

    LazyLoader {
        active: !Umbriel.available

        // qmllint disable unresolved-type
        GlobalShortcut {
            // qmllint enable unresolved-type
            appid: "caelestia"
            name: root.name
            description: root.description
            onPressed: root.pressed()
            onReleased: root.released()
        }
    }
}
