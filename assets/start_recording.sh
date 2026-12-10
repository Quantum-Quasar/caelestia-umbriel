#!/usr/bin/env sh

# Starts a recording like `caelestia record`, which needs Hyprland for that. It can still pause and stop
# the recording, so the files have to be the ones it expects.
#
# Usage: start_recording.sh STATE_DIR REGION_MONITORS [RECORDER_ARGS...]
# To select a region, REGION_MONITORS has a line with `X Y WIDTH HEIGHT FPS` for each monitor

notify() {
    notify-send -a caelestia-cli "$@"
}

dir=$1
monitors=$2
shift 2

if [ -n "$monitors" ]; then
    region=$(slurp -f '%wx%h+%x+%y' < /dev/null) || exit

    IFS=x+ read -r w h x y << EOF
$region
EOF

    # Record at the highest refresh rate of the monitors the region is on
    fps=0
    while read -r mx my mw mh mfps; do
        if [ "$x" -lt $((mx + mw)) ] && [ $((x + w)) -gt "$mx" ] && [ "$y" -lt $((my + mh)) ] &&
            [ $((y + h)) -gt "$my" ] && [ "$mfps" -gt "$fps" ]; then
            fps=$mfps
        fi
    done << EOF
$monitors
EOF

    set -- -w region -region "$region" -f "$fps" "$@"
fi

mkdir -p "$dir"
set -- gpu-screen-recorder "$@" -o "$dir/recording.mp4"
setsid "$@" &
pid=$!

notif=$(notify -p 'Recording started' 'Recording...')
printf %s "$notif" > "$dir/notifid.txt"

sleep 1
if ! kill -0 "$pid" 2> /dev/null; then
    wait "$pid"
    code=$?

    if [ "$code" -ne 0 ]; then
        gdbus call --session --dest=org.freedesktop.Notifications --object-path=/org/freedesktop/Notifications \
            --method=org.freedesktop.Notifications.CloseNotification "$notif" > /dev/null
        notify 'Recording failed' "An error occurred attempting to start recorder. Command \`$*\` failed with exit code $code"
    fi
fi
