pragma Singleton

import QtQuick
import Quickshell
import Quickshell.Io

// Every CustomShortcut, so they can be used through IPC
Singleton {
    id: root

    readonly property var shortcuts: new Map()

    function add(shortcut: CustomShortcut): void {
        shortcuts.set(shortcut.name, shortcut);
    }

    function remove(shortcut: CustomShortcut): void {
        if (shortcuts.get(shortcut.name) === shortcut)
            shortcuts.delete(shortcut.name);
    }

    function find(name: string): CustomShortcut {
        const shortcut = shortcuts.get(name) ?? null;
        if (!shortcut)
            console.warn(lc, `Shortcut "${name}" does not exist`);
        return shortcut;
    }

    IpcHandler {
        function list(): string {
            return [...root.shortcuts.values()].map(s => `${s.name}: ${s.description}`).sort().join("\n");
        }

        function press(name: string): void {
            root.find(name)?.pressed();
        }

        function release(name: string): void {
            root.find(name)?.released();
        }

        function trigger(name: string): void {
            const shortcut = root.find(name);
            shortcut?.pressed();
            shortcut?.released();
        }

        target: "shortcuts"
    }

    LoggingCategory {
        id: lc

        name: "caelestia.qml.shortcuts"
        defaultLogLevel: LoggingCategory.Info
    }
}
