pragma ComponentBehavior: Bound

import QtQuick
import Quickshell.Wayland
import Caelestia.Umbriel
import qs.services

// Shows the contents of a window, with an implicit size which fits in constraintSize
Loader {
    id: root

    required property var toplevel
    property bool live
    property size constraintSize: Qt.size(0, 0)
    readonly property bool hasContent: (item as ScreencopyView)?.hasContent ?? (item as ToplevelView)?.hasContent ?? false

    // ScreencopyView can only capture windows on Hyprland
    sourceComponent: Hypr.isUmbriel ? umbrielView : hyprlandView

    Component {
        id: hyprlandView

        ScreencopyView {
            captureSource: root.toplevel?.wayland ?? null
            live: root.live
            constraintSize: root.constraintSize
        }
    }

    Component {
        id: umbrielView

        ToplevelView {
            address: root.toplevel?.address ?? ""
            live: root.live
            constraintSize: root.constraintSize
        }
    }
}
