pragma Singleton

import QtQuick
import Quickshell
import Quickshell.Io
import qs.services
import qs.utils

Singleton {
    id: root

    readonly property alias running: props.running
    readonly property alias paused: props.paused
    readonly property alias elapsed: props.elapsed
    property int refCount: 0
    property bool needsStart
    property list<string> startArgs
    property bool needsStop
    property bool needsPause

    function start(extraArgs = []): void {
        needsStart = true;
        startArgs = extraArgs;
        checkProc.running = true;
    }

    function getStartCommand(): list<string> {
        if (!Hypr.isUmbriel)
            return ["caelestia", "record", ...startArgs];

        // `caelestia record` can only stop and pause there, as it asks Hyprland for the monitors to start
        const flags = startArgs.join("");
        const region = flags.includes("r");
        const getFps = mon => Math.round(mon?.refreshRate ?? 0) || 60;

        const args = [];
        if (!region)
            args.push("-w", Hypr.focusedMonitor?.name ?? "screen", "-f", getFps(Hypr.focusedMonitor));
        if (flags.includes("s"))
            args.push("-a", "default_output");

        cliConfig.reload();
        try {
            args.push(...(JSON.parse(cliConfig.text() || "{}").record?.extraArgs ?? []));
        } catch (e) {
            console.warn(lc, "Unable to get the extra recorder arguments from the CLI config:", e);
        }

        const monitors = region ? Hypr.monitors.values.map(m => `${m.x} ${m.y} ${m.width} ${m.height} ${getFps(m)}`) : [];
        return ["sh", Quickshell.shellPath("assets/start_recording.sh"), `${Paths.state}/record`, monitors.join("\n"), ...args];
    }

    function stop(): void {
        needsStop = true;
        checkProc.running = true;
    }

    function togglePause(): void {
        needsPause = true;
        checkProc.running = true;
    }

    PersistentProperties {
        id: props

        property bool running: false
        property bool paused: false
        property real elapsed: 0 // Might get too large for int

        reloadableId: "recorder"
    }

    Process {
        id: checkProc

        running: true
        command: ["pidof", "gpu-screen-recorder"]
        onExited: code => {
            const running = code === 0;

            if (running && root.needsStop) {
                commandProc.exec(["caelestia", "record"]);
                props.running = false;
                props.paused = false;
            } else if (running && root.needsPause) {
                commandProc.exec(["caelestia", "record", "-p"]);
                props.paused = !props.paused;
            } else if (!running && root.needsStart) {
                commandProc.exec(root.getStartCommand());
                props.running = true;
                props.paused = false;
                props.elapsed = 0;
            } else if (running !== props.running && !commandProc.running) {
                // The recording was started/stopped outside the shell (e.g. via
                // keybind), or our command finished without reaching the optimistic state
                props.running = running;
                props.paused = false;
                props.elapsed = 0;
            }

            root.needsStart = false;
            root.needsStop = false;
            root.needsPause = false;
        }
    }

    Process {
        id: commandProc

        // The command owns the transition: `caelestia record` blocks on slurp for
        // region captures, and waits for the recorder to finalise the file when
        // stopping. Reconcile once it has actually finished.
        onExited: checkProc.running = true
    }

    FileView {
        id: cliConfig

        path: `${Paths.config}/cli.json`
        preload: false
        blockLoading: true
        printErrors: false
    }

    // Only poll while something is showing the state, i.e. the utilities drawer is open
    Timer {
        interval: 1000
        running: root.refCount > 0
        repeat: true
        triggeredOnStart: true

        onTriggered: checkProc.running = true
    }

    Connections {
        function onSecondsChanged(): void {
            props.elapsed++;
        }

        enabled: props.running && !props.paused
        target: Time
    }

    LoggingCategory {
        id: lc

        name: "caelestia.qml.recorder"
        defaultLogLevel: LoggingCategory.Info
    }
}
