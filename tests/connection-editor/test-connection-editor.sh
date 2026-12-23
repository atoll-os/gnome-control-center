#!/bin/sh
# test-connection-editor.sh TEST: the network details (test-connection-editor.c) under Xvfb, with a mocked NetworkManager
# on a session bus of its own, which is the system bus for it, too. Nothing of the machine's own network is touched.
set -eu
for b in Xvfb dbus-run-session python3; do
    command -v "$b" > /dev/null || { echo "no $b here: skipped"; exit 77; }
done
python3 -c 'import dbusmock' 2> /dev/null || { echo "no python-dbusmock here: skipped"; exit 77; }
if [ -z "${CONNECTION_EDITOR_BUS:-}" ]; then
    CONNECTION_EDITOR_BUS=1 exec dbus-run-session -- sh "$0" "$@"
fi
t=$(mktemp -d)
pids=
cleanup() {
    for p in $pids; do kill "$p" 2> /dev/null || :; done
    wait
    rm -rf "${t:?}"
}
trap cleanup EXIT
export HOME="$t" XDG_CONFIG_HOME="$t/config" XDG_CACHE_HOME="$t/cache" XDG_DATA_HOME="$t/data" GSETTINGS_BACKEND=memory \
    GDK_BACKEND=x11 GSK_RENDERER=cairo GTK_A11Y=none LC_ALL=C.UTF-8 DBUS_SYSTEM_BUS_ADDRESS="$DBUS_SESSION_BUS_ADDRESS"
unset WAYLAND_DISPLAY
until_() { for _ in $(seq 100); do "$@" > /dev/null 2>&1 && return 0; sleep 0.1; done; echo "never: $*"; return 1; }

Xvfb -displayfd 3 -screen 0 800x1200x24 -nolisten tcp 3> "$t/display" 2> /dev/null & pids="$pids $!"
python3 -m dbusmock --session --template networkmanager > "$t/nm.log" 2>&1 & pids="$pids $!"
until_ test -s "$t/display"
DISPLAY=:$(cat "$t/display"); export DISPLAY
until_ dbus-send --session --print-reply --dest=org.freedesktop.NetworkManager / org.freedesktop.DBus.Peer.Ping
python3 - << 'EOF'
import dbus
bus = dbus.SessionBus()
manager = bus.get_object('org.freedesktop.NetworkManager', '/org/freedesktop/NetworkManager')
manager.AddMethod('org.freedesktop.NetworkManager', 'GetPermissions', '', 'a{ss}',
                  "ret = {'org.freedesktop.NetworkManager.settings.modify.system': 'yes'}",
                  dbus_interface='org.freedesktop.DBus.Mock')
settings = bus.get_object('org.freedesktop.NetworkManager', '/org/freedesktop/NetworkManager/Settings')
path = settings.AddConnection({
    'connection': {'id': 'Harbour', 'uuid': '5e5a0c1e-6d0f-4f2b-9a53-3f1f0a7d2b11', 'type': '802-3-ethernet'},
    '802-3-ethernet': {'mtu': dbus.UInt32(1400)},
    'ipv4': {'method': 'auto'},
    'ipv6': {'method': 'auto'},
}, dbus_interface='org.freedesktop.NetworkManager.Settings')
# libnm saves with Update2, which the template lacks
bus.get_object('org.freedesktop.NetworkManager', path).AddMethod(
    'org.freedesktop.NetworkManager.Settings.Connection', 'Update2', 'a{sa{sv}}ua{sv}', 'a{sv}',
    'self.ConnectionUpdate(self, args[0]); ret = dbus.Dictionary({}, signature="sv")',
    dbus_interface='org.freedesktop.DBus.Mock')
EOF
"$1"
