#!/bin/sh
# test-sound-panel.sh TEST SRCDIR: the Sound panel (test-sound-panel.c) under Xvfb with PipeWire, pipewire-pulse and
# WirePlumber on a runtime directory and a session bus of their own. Null sinks stand in for the loudspeaker and for the
# sinks of WirePlumber's role-based policy, which have the policy's names. Nothing of the machine's own sound is used.
set -eu
for b in Xvfb dbus-run-session glib-compile-schemas pipewire pipewire-pulse wireplumber pw-cli pw-metadata pactl; do
    command -v "$b" > /dev/null || { echo "no $b here: skipped"; exit 77; }
done
if [ -z "${SOUND_PANEL_BUS:-}" ]; then
    SOUND_PANEL_BUS=1 exec dbus-run-session -- sh "$0" "$@"
fi
t=$(mktemp -d)
pids=
cleanup() {
    for p in $pids; do kill "$p" 2> /dev/null || :; done
    wait
    rm -rf "${t:?}"
}
trap cleanup EXIT
# pulse, too: pactl and pipewire-pulse both create it, and the server ends when pactl was first
mkdir -m 700 "$t/run" "$t/run/pulse"
mkdir -p "$t/schemas" "$t/config/wireplumber/wireplumber.conf.d"
cp "$2/org.sigxcpu.feedbackd.gschema.xml" "$t/schemas/"
# the panel's own schemas come from the system
glib-compile-schemas "$t/schemas"
cat > "$t/config/wireplumber/wireplumber.conf.d/99-test.conf" << 'EOF'
wireplumber.profiles = {
  main = {
    monitor.alsa = disabled, monitor.alsa-midi = disabled, monitor.bluez = disabled, monitor.bluez-midi = disabled
    monitor.v4l2 = disabled, monitor.libcamera = disabled
  }
}
EOF
export HOME="$t" XDG_RUNTIME_DIR="$t/run" PIPEWIRE_RUNTIME_DIR="$t/run" XDG_CONFIG_HOME="$t/config" \
    XDG_STATE_HOME="$t/state" XDG_CACHE_HOME="$t/cache" XDG_DATA_HOME="$t/data" GSETTINGS_BACKEND=memory \
    GSETTINGS_SCHEMA_DIR="$t/schemas" GIO_USE_VFS=local GDK_BACKEND=x11 GSK_RENDERER=cairo GTK_A11Y=none LC_ALL=C.UTF-8
unset PIPEWIRE_REMOTE PULSE_SERVER WAYLAND_DISPLAY
until_() { for _ in $(seq 100); do "$@" > /dev/null 2>&1 && return 0; sleep 0.1; done; echo "never: $*"; tail -n 5 "$t"/*.log; return 1; }

Xvfb -displayfd 3 -screen 0 800x1200x24 -nolisten tcp 3> "$t/display" 2> /dev/null & pids="$pids $!"
pipewire > "$t/pipewire.log" 2>&1 & pids="$pids $!"
# an answer, not only the socket: pipewire-pulse ends when nobody listens yet
until_ pw-cli info 0
pipewire-pulse > "$t/pulse.log" 2>&1 & pids="$pids $!"
wireplumber > "$t/wireplumber.log" 2>&1 & pids="$pids $!"
until_ pactl info
until_ test -s "$t/display"
DISPLAY=:$(cat "$t/display"); export DISPLAY
for sink in speaker input.loopback.sink.role.multimedia input.loopback.sink.role.ringtone input.loopback.sink.role.alarm; do
    pactl load-module module-null-sink sink_name=$sink > /dev/null
done
# WirePlumber gives a new sink a volume, too, so it is set until it stays
at_40() { pactl set-sink-volume "$1" 40%; sleep 0.3; pactl get-sink-volume "$1" | grep -q ' 40% '; }
for sink in speaker input.loopback.sink.role.multimedia input.loopback.sink.role.ringtone input.loopback.sink.role.alarm; do
    until_ at_40 $sink
done
pactl set-default-sink speaker
"$1"
