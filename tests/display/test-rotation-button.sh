#!/bin/sh
# test-rotation-button.sh TEST with-key|without-key: the switch for the shell's rotation button (test-rotation-button.c)
# under Xvfb, with Atoll's schema with or without the key. Mutter is a mock with a built-in and an external display on a
# session bus of the test's own.
set -eu
for b in Xvfb dbus-run-session glib-compile-schemas python3; do
    command -v "$b" > /dev/null || { echo "no $b here: skipped"; exit 77; }
done
python3 -c 'import dbusmock' 2> /dev/null || { echo "no python-dbusmock here: skipped"; exit 77; }
if [ -z "${ROTATION_BUTTON_BUS:-}" ]; then
    ROTATION_BUTTON_BUS=1 exec dbus-run-session -- sh "$0" "$@"
fi
t=$(mktemp -d)
pids=
cleanup() {
    for p in $pids; do kill "$p" 2> /dev/null || :; done
    wait
    rm -rf "${t:?}"
}
trap cleanup EXIT
export ROTATION_KEY="$2"
key=suggest-rotation
[ "$ROTATION_KEY" = with-key ] || key=another-key
mkdir "$t/schemas"
cat > "$t/schemas/org.gnome.shell.extensions.atoll.gschema.xml" << EOF
<schemalist>
  <schema id="org.gnome.shell.extensions.atoll" path="/org/gnome/shell/extensions/atoll/">
    <key name="$key" type="b"><default>true</default></key>
  </schema>
</schemalist>
EOF
# the panel's own schemas come from the system
glib-compile-schemas "$t/schemas"
export HOME="$t" XDG_CONFIG_HOME="$t/config" XDG_CACHE_HOME="$t/cache" XDG_DATA_HOME="$t/data" GSETTINGS_BACKEND=memory \
    GSETTINGS_SCHEMA_DIR="$t/schemas" GDK_BACKEND=x11 GSK_RENDERER=cairo GTK_A11Y=none LC_ALL=C.UTF-8 \
    DBUS_SYSTEM_BUS_ADDRESS="$DBUS_SESSION_BUS_ADDRESS"
unset WAYLAND_DISPLAY
until_() { for _ in $(seq 100); do "$@" > /dev/null 2>&1 && return 0; sleep 0.1; done; echo "never: $*"; return 1; }

Xvfb -displayfd 3 -screen 0 800x1200x24 -nolisten tcp 3> "$t/display" 2> /dev/null & pids="$pids $!"
python3 -m dbusmock --session org.gnome.Mutter.DisplayConfig /org/gnome/Mutter/DisplayConfig \
    org.gnome.Mutter.DisplayConfig > "$t/mutter.log" 2>&1 & pids="$pids $!"
until_ test -s "$t/display"
DISPLAY=:$(cat "$t/display"); export DISPLAY
until_ dbus-send --session --print-reply --dest=org.gnome.Mutter.DisplayConfig /org/gnome/Mutter/DisplayConfig \
    org.freedesktop.DBus.Peer.Ping
python3 - << 'EOF'
import dbus

name = 'org.gnome.Mutter.DisplayConfig'
mutter = dbus.SessionBus().get_object(name, '/org/gnome/Mutter/DisplayConfig')
mock = 'org.freedesktop.DBus.Mock'
mutter.AddProperties(name, dbus.Dictionary({
    'ApplyMonitorsConfigAllowed': True, 'NightLightSupported': True, 'PanelOrientationManaged': True},
    signature='sv'), dbus_interface=mock)
modes = "a(siiddada{sv})"
mutter.AddMethod(name, 'GetCurrentState', '', 'ua((ssss)%sa{sv})a(iiduba(ssss)a{sv})a{sv}' % modes, '''
def monitor(connector, builtin):
    mode = ('1080x2340@60', 1080, 2340, 60.0, 3.0, dbus.Array([2.0, 3.0], signature='d'),
            dbus.Dictionary({'is-current': True, 'is-preferred': True}, signature='sv'))
    return ((connector, 'Example', connector, '0x0'), dbus.Array([mode], signature='(siiddada{sv})'),
            dbus.Dictionary({'is-builtin': builtin, 'display-name': connector}, signature='sv'))
def logical(connector, x):
    return (x, 0, 3.0, dbus.UInt32(0), x == 0, dbus.Array([(connector, 'Example', connector, '0x0')], signature='(ssss)'),
            dbus.Dictionary({}, signature='sv'))
ret = (dbus.UInt32(1),
       dbus.Array([monitor('DSI-1', True), monitor('HDMI-1', False)], signature='((ssss)a(siiddada{sv})a{sv})'),
       dbus.Array([logical('DSI-1', 0), logical('HDMI-1', 360)], signature='(iiduba(ssss)a{sv})'),
       dbus.Dictionary({'layout-mode': dbus.UInt32(1)}, signature='sv'))''', dbus_interface=mock)
EOF
"$1"
