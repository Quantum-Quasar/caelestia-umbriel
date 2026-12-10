pragma Singleton

import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Io
import Caelestia.I18n
import Caelestia.Services
import Caelestia.Umbriel
import qs.components.misc

// The compositor, which is either Hyprland or Umbriel.
//
// Toplevels, workspaces and monitors are Hyprland(Toplevel|Workspace|Monitor) on Hyprland, and
// Umbriel(Toplevel|Workspace|Monitor) on Umbriel. The latter have the same properties (or at least the ones
// used in the shell), so they are interchangeable as long as they aren't passed through a typed property.
Singleton {
    id: root

    readonly property bool isUmbriel: Umbriel.available

    // Don't touch the Hyprland singleton on Umbriel, as it tries to connect when it's first used
    readonly property var toplevels: isUmbriel ? Umbriel.toplevels : Hyprland.toplevels
    readonly property var workspaces: isUmbriel ? Umbriel.workspaces : Hyprland.workspaces
    readonly property var monitors: isUmbriel ? Umbriel.monitors : Hyprland.monitors

    readonly property var focusedWorkspace: isUmbriel ? Umbriel.focusedWorkspace : Hyprland.focusedWorkspace
    readonly property var focusedMonitor: isUmbriel ? Umbriel.focusedMonitor : Hyprland.focusedMonitor
    readonly property int activeWsNumber: Math.max(0, workspaceNumber(focusedWorkspace?.address ?? "") || 0)
    readonly property var activeToplevel: {
        if (isUmbriel)
            return Umbriel.activeToplevel;

        const t = Hyprland.activeToplevel;
        return isSpecialWorkspace(t?.workspace ?? null) || focusedWorkspace?.toplevels.values.length > 0 ? t : null;
    }

    readonly property HyprKeyboard keyboard: devices.keyboards.find(kb => kb.main) ?? null
    readonly property bool capsLock: keyboard?.capsLock ?? false
    readonly property bool numLock: keyboard?.numLock ?? false
    readonly property string defaultKbLayout: {
        if (isUmbriel)
            return kbMap.get(Umbriel.keyboardLayouts[0]) ?? "??";
        return keyboard?.layout.split(",")[0] ?? "??";
    }
    readonly property string kbLayoutFull: keyboard?.activeKeymap ?? Tr.trCtx("Unknown", "keyboard layout")
    readonly property string kbLayout: kbMap.get(kbLayoutFull) ?? "??"
    property var kbMap: new Map()

    readonly property alias extras: extras // Does nothing on Umbriel
    readonly property var options: isUmbriel ? Umbriel.options : extras.options
    readonly property HyprDevices devices: isUmbriel ? Umbriel.devices : extras.devices

    readonly property var focusedSpecialWorkspace: specialWorkspaceFor(focusedMonitor)
    property var lastSpecialWorkspace: null

    signal configReloaded

    // Hyprland dispatcher (in Lua), or an Umbriel action with its arguments
    function dispatch(request: string): void {
        if (isUmbriel)
            Quickshell.execDetached(["sh", "-c", `umbriel msg ${request}`]);
        else
            Hyprland.dispatch(request);
    }

    function setDpms(enabled: bool): void {
        if (isUmbriel)
            Umbriel.action(enabled ? "dpms-on" : "dpms-off");
        else
            dispatch(`hl.dsp.dpms({ action = "${enabled ? "enable" : "disable"}" })`);
    }

    // Override compositor options until resetOptions is called. These are named like Hyprland's, but the
    // ones with an equivalent in Umbriel work there too, as do Umbriel's own (e.g. appearance.blur.enabled).
    function applyOptions(options: var): void {
        if (isUmbriel)
            Umbriel.applyOptions(options);
        else
            extras.applyOptions(options);
    }

    function resetOptions(options: var): void {
        if (isUmbriel)
            Umbriel.resetOptions(options);
        else
            extras.message("reload");
    }

    function refreshOptions(): void {
        if (isUmbriel)
            Umbriel.refreshOptions();
        else
            extras.refreshOptions();
    }

    function workspaceByAddress(ws: string): var {
        return ws ? workspaces.values.find(w => w.address === ws) ?? null : null;
    }

    // Number shown to the user, or NaN if it doesn't have one (special and, on Hyprland, named workspaces).
    // Unique on Hyprland, but each monitor has its own workspaces starting from 1 on Umbriel.
    function workspaceNumber(ws: string): real {
        if (!isUmbriel)
            return ws ? Number(ws) : NaN;

        const index = workspaceByAddress(ws)?.index ?? -1;
        return index > 0 ? index : NaN;
    }

    function isSpecialWorkspace(ws: var): bool {
        return ws?.lastIpcObject.type === "special";
    }

    function specialWorkspaceFor(mon: var): var {
        if (isUmbriel)
            return mon?.specialWorkspace ?? null;
        return workspaceByAddress(mon?.lastIpcObject.specialWorkspace?.address ?? "");
    }

    // Defensive escaping since Hyprland doesn't perform sanitization
    function luaString(value: string): string {
        return '"' + value.replace(/[\x00-\x1f\\"]/g, c => "\\" + c.charCodeAt(0).toString().padStart(3, "0")) + '"';
    }

    function focusWorkspace(ws: var): void {
        if (isUmbriel)
            Umbriel.focusWorkspace(workspaceByAddress(String(ws)));
        else
            dispatch(`hl.dsp.focus({ workspace = ${luaString(String(ws))} })`);
    }

    // Focus the workspace before (-1) or after (1) the active one on a monitor
    function focusAdjacentWorkspace(mon: var, offset: int): void {
        const active = mon?.activeWorkspace;
        if (!active)
            return;

        if (isUmbriel)
            Umbriel.focusWorkspace(workspaces.values.find(w => w.monitor === mon && w.index === active.index + offset) ?? null);
        else if (offset > 0 || active.address !== "1")
            focusWorkspace(`r${offset > 0 ? "+" : ""}${offset}`);
    }

    // Use "special" for the default one
    function toggleSpecial(name: string): void {
        if (isUmbriel)
            Umbriel.toggleScratchpad(name === "special" ? "" : trimWsName(name));
        else
            dispatch(`hl.dsp.workspace.toggle_special(${luaString(trimWsName(name))})`);
    }

    function moveToplevelToWorkspace(toplevel: var, ws: string): void {
        if (isUmbriel)
            Umbriel.moveToplevel(toplevel, workspaceByAddress(ws));
        else
            dispatch(`hl.dsp.window.move({ window = "address:0x${toplevel?.address}", workspace = "${ws}", follow = true })`);
    }

    function toggleToplevelFloating(toplevel: var): void {
        if (!isUmbriel)
            dispatch(`hl.dsp.window.float({ window = "address:0x${toplevel?.address}" })`);
        else if (toplevel)
            Umbriel.action("window-toggle-floating", {
                window: toplevel.address
            });
    }

    function toggleToplevelPinned(toplevel: var): void {
        if (isUmbriel)
            Umbriel.togglePinned(toplevel);
        else
            dispatch(`hl.dsp.window.pin({ window = "address:0x${toplevel?.address}" })`);
    }

    function killToplevel(toplevel: var): void {
        if (!isUmbriel)
            dispatch(`hl.dsp.window.kill({ window = "address:0x${toplevel?.address}" })`);
        else if (toplevel)
            Umbriel.action("window-kill", {
                window: toplevel.address
            });
    }

    function cycleSpecialWorkspace(direction: string): void {
        const openSpecials = workspaces.values.filter(w => isSpecialWorkspace(w) && w.lastIpcObject.windows > 0);

        if (openSpecials.length === 0)
            return;

        const activeSpecial = focusedSpecialWorkspace?.address;

        if (!activeSpecial) {
            if (lastSpecialWorkspace && lastSpecialWorkspace.lastIpcObject.windows > 0) {
                focusWorkspace(lastSpecialWorkspace.name);
                return;
            }

            focusWorkspace(openSpecials[0].name);
            return;
        }

        const currentIndex = openSpecials.findIndex(w => w.address === activeSpecial);
        let nextIndex = 0;

        if (currentIndex !== -1) {
            if (direction === "next")
                nextIndex = (currentIndex + 1) % openSpecials.length;
            else
                nextIndex = (currentIndex - 1 + openSpecials.length) % openSpecials.length;
        }

        focusWorkspace(openSpecials[nextIndex].name);
    }

    function monitorFor(screen: ShellScreen): var {
        if (isUmbriel)
            return monitors.values.find(m => m.name === screen?.name) ?? null;
        return Hyprland.monitorFor(screen);
    }

    function trimWsName(name: string): string {
        return name.startsWith("special:") ? name.slice("special:".length) : name;
    }

    function toplevelsForWs(ws: string, ignoredTags = []): var {
        // These are in the order they are laid out in
        if (isUmbriel)
            return workspaceByAddress(ws)?.toplevels.values.filter(t => !isToplevelIgnored(t, ignoredTags)) ?? [];
        return ws ? toplevels.values.filter(t => t.workspace?.address === ws && !isToplevelIgnored(t, ignoredTags)) : [];
    }

    function isToplevelIgnored(toplevel: var, ignoredTags = []): bool {
        const ipc = toplevel?.lastIpcObject;
        if (!ipc?.class || !ipc.mapped)
            return true;

        return ipc.tags?.some(tag => ignoredTags.includes(tag.replace(/\*$/, ""))) ?? false;
    }

    function reloadDynamicConfs(): void {
        extras.batchMessage(['eval hl.bind("Caps_Lock", hl.dsp.global("caelestia:refreshDevices"), { locked = true, non_consuming = true, ignore_mods = true, release = true })', 'eval hl.bind("Num_Lock", hl.dsp.global("caelestia:refreshDevices"), { locked = true, non_consuming = true, ignore_mods = true, release = true })', 'eval hl.bind("code:66", hl.dsp.global("caelestia:refreshDevices"), { locked = true, non_consuming = true, ignore_mods = true, release = true })']);
    }

    onFocusedSpecialWorkspaceChanged: {
        if (focusedSpecialWorkspace)
            lastSpecialWorkspace = focusedSpecialWorkspace;
    }
    Component.onCompleted: {
        if (!isUmbriel)
            reloadDynamicConfs();
    }

    Connections {
        function onRawEvent(event: HyprlandEvent): void {
            const n = event.name;
            if (n.endsWith("v2"))
                return;

            if (n === "configreloaded") {
                root.configReloaded();
                root.reloadDynamicConfs();
            } else if (["workspace", "moveworkspace", "activespecial", "focusedmon"].includes(n)) {
                Hyprland.refreshWorkspaces();
                Hyprland.refreshMonitors();
            } else if (["openwindow", "closewindow", "movewindow"].includes(n)) {
                Hyprland.refreshToplevels();
                Hyprland.refreshWorkspaces();
            } else if (n.includes("mon")) {
                Hyprland.refreshMonitors();
            } else if (n.includes("workspace")) {
                Hyprland.refreshWorkspaces();
            } else if (n.includes("window") || n.includes("group") || ["pin", "fullscreen", "changefloatingmode", "minimize"].includes(n)) {
                Hyprland.refreshToplevels();
            }
        }

        target: root.isUmbriel ? null : Hyprland
    }

    FileView {
        id: kbLayoutFile

        path: Quickshell.env("CAELESTIA_XKB_RULES_PATH") || "/usr/share/X11/xkb/rules/base.lst"
        onLoaded: {
            const kbMap = new Map();

            const layoutMatch = text().match(/! layout\n([\s\S]*?)\n\n/);
            if (layoutMatch) {
                const lines = layoutMatch[1].split("\n");
                for (const line of lines) {
                    if (!line.trim() || line.trim().startsWith("!"))
                        continue;

                    const match = line.match(/^\s*([a-z]{2,})\s+([a-zA-Z() ]+)$/);
                    if (match)
                        kbMap.set(match[2], match[1]);
                }
            }

            const variantMatch = text().match(/! variant\n([\s\S]*?)\n\n/);
            if (variantMatch) {
                const lines = variantMatch[1].split("\n");
                for (const line of lines) {
                    if (!line.trim() || line.trim().startsWith("!"))
                        continue;

                    const match = line.match(/^\s*([a-zA-Z0-9_-]+)\s+([a-z]{2,}): (.+)$/);
                    if (match)
                        kbMap.set(match[3], match[2]);
                }
            }

            root.kbMap = kbMap;
        }
    }

    IpcHandler {
        function refreshDevices(): void {
            extras.refreshDevices();
        }

        function cycleSpecialWorkspace(direction: string): void {
            root.cycleSpecialWorkspace(direction);
        }

        function listSpecialWorkspaces(): string {
            return root.workspaces.values.filter(w => root.isSpecialWorkspace(w) && w.lastIpcObject.windows > 0).map(w => w.name).join("\n");
        }

        target: "hypr"
    }

    // qmllint disable unresolved-type
    CustomShortcut {
        // qmllint enable unresolved-type
        name: "refreshDevices"
        description: "Reload devices"
        onPressed: extras.refreshDevices()
        onReleased: extras.refreshDevices()
    }

    HyprExtras {
        id: extras
    }
}
