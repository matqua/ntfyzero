#!/bin/sh
# Read-only diagnostics for ntfyzero on a CardputerZero. Run as the normal user, not root.
# It never plays sound and never writes to the device apart from its own output.
#
#   sh device_probe.sh info          system, packages, input, audio, backlight, LEDs, clock
#   sh device_probe.sh ps            whether ntfyzero is running, and its state
#   sh device_probe.sh idle [SECS]   CPU and memory of a running ntfyzero (default 60 s)
#   sh device_probe.sh keys [DEV]    print raw key codes until Ctrl+C (default: every keyboard)

set -u

section() { printf '\n=== %s ===\n' "$1"; }
run() { printf '$ %s\n' "$*"; "$@" 2>&1 || printf '(exit %s)\n' "$?"; }
have() { command -v "$1" >/dev/null 2>&1; }

app_pid() {
    pgrep -x ntfyzero 2>/dev/null | head -n 1
}

info() {
    section "User"
    run id
    section "System"
    run uname -a
    run cat /etc/os-release
    section "Packages"
    for p in ntfyzero libcurl4t64 libasound2t64 libpng16-16 libjpeg62-turbo libfreetype6; do
        printf '%-18s %s\n' "$p" "$(dpkg-query -W -f '${Status} ${Version}' "$p" 2>/dev/null || echo 'not installed')"
    done
    if [ -x /usr/bin/ntfyzero ]; then
        printf 'Missing libraries for /usr/bin/ntfyzero:\n'
        ldd /usr/bin/ntfyzero 2>&1 | grep 'not found' || printf '  none\n'
    fi

    section "Input devices"
    run cat /proc/bus/input/devices
    run ls -l /dev/input
    for d in /dev/input/event*; do
        [ -e "$d" ] || continue
        if [ -r "$d" ]; then printf '%s readable\n' "$d"; else printf '%s NOT readable\n' "$d"; fi
    done

    section "Audio"
    run cat /proc/asound/cards
    run ls -l /dev/snd
    if have aplay; then run aplay -l; run aplay -L; else printf 'aplay not installed\n'; fi
    for f in /etc/asound.conf "$HOME/.asoundrc"; do
        [ -f "$f" ] && run cat "$f"
    done
    printf 'Sound servers running:\n'
    ps -eo user,comm | grep -E 'pipewire|pulseaudio|wireplumber' || printf '  none\n'

    section "Backlight"
    for b in /sys/class/backlight/*; do
        [ -e "$b" ] || { printf 'no backlight devices\n'; break; }
        printf '%s: brightness=%s max=%s\n' "$b" "$(cat "$b/brightness" 2>/dev/null)" "$(cat "$b/max_brightness" 2>/dev/null)"
        ls -lL "$b/brightness"
        if [ -w "$b/brightness" ]; then printf '  writable by this user\n'; else printf '  NOT writable by this user\n'; fi
    done

    section "LEDs and vibration"
    run ls /sys/class/leds
    printf 'Input devices with force feedback:\n'
    grep -B5 -E '^B: FF=[^0]' /proc/bus/input/devices | grep '^N:' || printf '  none\n'

    section "Clock"
    run date
    if have timedatectl; then run timedatectl; fi
    printf 'TZ=%s\n' "${TZ:-unset}"

    section "Launcher"
    ps -eo pid,user,stat,etime,comm,args | grep -iE 'launch|ntfyzero' | grep -v grep || printf 'none found\n'
    run ls /usr/share/APPLaunch/applications

    section "ntfyzero files"
    run ls -la "${XDG_CONFIG_HOME:-$HOME/.config}/ntfyzero" "${XDG_DATA_HOME:-$HOME/.local/share}/ntfyzero"
}

ps_state() {
    pid=$(app_pid)
    if [ -z "$pid" ]; then
        printf 'ntfyzero is not running\n'
        return 0
    fi
    ps -o pid,user,stat,etime,rss,pcpu,nlwp,args -p "$pid"
    printf 'State: %s  (S = sleeping/running normally, T = stopped/suspended)\n' \
        "$(awk '/^State:/ {print $2, $3}' "/proc/$pid/status")"
}

idle() {
    secs=${1:-60}
    pid=$(app_pid)
    [ -n "$pid" ] || { printf 'ntfyzero is not running\n'; return 1; }
    tck=$(getconf CLK_TCK)
    t0=$(awk '{print $14 + $15}' "/proc/$pid/stat")
    printf 'Sampling pid %s for %s s...\n' "$pid" "$secs"
    sleep "$secs"
    [ -d "/proc/$pid" ] || { printf 'ntfyzero exited during the sample\n'; return 1; }
    t1=$(awk '{print $14 + $15}' "/proc/$pid/stat")
    awk -v d=$((t1 - t0)) -v t="$tck" -v s="$secs" \
        'BEGIN { printf "CPU: %.2f%% of one core (%d ticks in %d s)\n", d / t / s * 100, d, s }'
    grep -E '^(VmRSS|VmHWM|VmSize|Threads):' "/proc/$pid/status"
    printf 'Open sockets: %s\n' "$(ls -l "/proc/$pid/fd" 2>/dev/null | grep -c socket)"
}

# struct input_event on 64-bit Linux is 24 bytes: 16-byte time, u16 type, u16 code, s32 value.
keys() {
    if [ $# -gt 0 ]; then
        devs=$1
    else
        devs=$(awk '/^H:.*kbd/ { for (i = 1; i <= NF; i++) if ($i ~ /^event/) print "/dev/input/" $i }' \
            /proc/bus/input/devices)
    fi
    [ -n "$devs" ] || { printf 'no keyboard devices found\n'; return 1; }
    printf 'Reading %s. Press keys; Ctrl+C to stop.\n' "$(echo $devs)"
    printf 'Columns: device, code, press(1)/release(0)/repeat(2)\n'
    # od must not buffer its output, and the reader must be the shell: Debian's mawk buffers its
    # input, so key presses would only appear once od exits.
    for d in $devs; do
        stdbuf -o0 od -An -v -t d2 -w24 "$d" |
            while read -r _ _ _ _ _ _ _ _ type code value _; do
                [ "$type" = 1 ] && printf '%s code=%s value=%s\n' "$d" "$code" "$value"
            done &
    done
    trap 'kill 0' INT TERM
    wait
}

case "${1:-info}" in
    info) info ;;
    ps) ps_state ;;
    idle) shift; idle "$@" ;;
    keys) shift; keys "$@" ;;
    *) sed -n '2,9p' "$0"; exit 2 ;;
esac
