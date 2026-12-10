pragma Singleton

import Quickshell

// The active focus grab on Umbriel, of which there is at most one like on Hyprland
Singleton {
    property FocusGrab current

    function start(grab: FocusGrab): void {
        const old = current;
        current = grab;
        if (old !== grab)
            old?.cleared();
    }

    function end(grab: FocusGrab): void {
        if (current === grab)
            current = null;
    }

    function clear(): void {
        const old = current;
        current = null;
        old?.cleared();
    }
}
