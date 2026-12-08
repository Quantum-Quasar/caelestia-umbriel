pragma ComponentBehavior: Bound

import QtQuick
import Quickshell
import Caelestia.Blobs

// Approximates the shape of the blobs at rest: the border, and the panels with a fillet where they join something
Region {
    id: root

    required property Panels panels
    required property real borderRounding
    required property real smoothing

    required property BlobRect dashboard
    required property BlobRect launcher
    required property BlobRect session
    required property BlobRect sidebar
    required property BlobRect osd
    required property BlobRect notifications
    required property BlobRect utilities
    required property BlobRect popouts

    // Inner edges of the border
    readonly property real left: panels.x
    readonly property real right: panels.x + panels.width
    readonly property real top: panels.y
    readonly property real bottom: panels.y + panels.height

    Region {
        x: root.left
        y: root.top
        width: root.right - root.left
        height: root.bottom - root.top
        radius: root.borderRounding
        intersection: Intersection.Subtract
    }

    R {
        blob: root.dashboard
    }

    R {
        blob: root.launcher
    }

    R {
        blob: root.session
        right: root.left + root.panels.sessionWrapper.x + root.panels.sessionWrapper.width // Next to the sidebar
    }

    R {
        blob: root.sidebar
    }

    R {
        blob: root.osd
        right: root.left + root.panels.osdWrapper.x + root.panels.osdWrapper.width // Next to the session menu
    }

    R {
        blob: root.notifications
    }

    R {
        blob: root.utilities
    }

    R {
        blob: root.popouts
    }

    component R: Region {
        id: region

        required property BlobRect blob
        property real right: root.right

        readonly property bool joinsLeft: blob.x < root.left + 1
        readonly property bool joinsRight: blob.x + blob.width > right - 1
        readonly property bool joinsTop: blob.y < root.top + 1
        readonly property bool joinsBottom: blob.y + blob.height > root.bottom - 1

        // Ignore the part which is behind the border
        readonly property int x1: Math.max(root.left, blob.x)
        readonly property int x2: Math.min(right, blob.x + blob.width)
        readonly property int y1: Math.max(root.top, blob.y)
        readonly property int y2: Math.min(root.bottom, blob.y + blob.height)

        function cornerRadius(joined: bool, radius: real): real {
            return joined ? 0 : radius < 0 ? blob.radius : radius;
        }

        x: x1
        y: y1
        width: Math.max(0, x2 - x1)
        height: Math.max(0, y2 - y1)
        topLeftRadius: cornerRadius(joinsLeft || joinsTop, blob.topLeftRadius)
        topRightRadius: cornerRadius(joinsRight || joinsTop, blob.topRightRadius)
        bottomLeftRadius: cornerRadius(joinsLeft || joinsBottom, blob.bottomLeftRadius)
        bottomRightRadius: cornerRadius(joinsRight || joinsBottom, blob.bottomRightRadius)

        Fillet {
            panel: region
        }

        Fillet {
            panel: region
            isRight: true
        }

        Fillet {
            panel: region
            isBottom: true
        }

        Fillet {
            panel: region
            isRight: true
            isBottom: true
        }
    }

    // Fills the concave corner next to a corner of a panel, if one of its edges joins something
    component Fillet: Region {
        id: fillet

        required property R panel
        property bool isRight
        property bool isBottom

        readonly property bool joinsX: isRight ? panel.joinsRight : panel.joinsLeft
        readonly property bool joinsY: isBottom ? panel.joinsBottom : panel.joinsTop
        readonly property int size: joinsX !== joinsY ? Math.min(root.smoothing, panel.width, panel.height) : 0

        readonly property int cornerX: isRight ? panel.x2 : panel.x1
        readonly property int cornerY: isBottom ? panel.y2 : panel.y1
        readonly property bool extendsRight: isRight === joinsY
        readonly property bool extendsDown: isBottom !== joinsY

        x: cornerX - (extendsRight ? 0 : size)
        y: cornerY - (extendsDown ? 0 : size)
        width: size
        height: size

        Region {
            shape: RegionShape.Ellipse
            x: fillet.cornerX - (fillet.extendsRight ? 0 : fillet.size * 2)
            y: fillet.cornerY - (fillet.extendsDown ? 0 : fillet.size * 2)
            width: fillet.size * 2
            height: fillet.size * 2
            intersection: Intersection.Subtract
        }
    }
}
