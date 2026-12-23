#!/bin/sh
# test-wwan-dialogs.sh TEST: the Mobile Network panel's dialogs (test-wwan-dialogs.c) under Xvfb, with a mocked modem and
# NetworkManager on a session bus of its own, which is the system bus for it, too. No modem of the machine is touched.
set -eu
for b in Xvfb dbus-run-session python3; do
    command -v "$b" > /dev/null || { echo "no $b here: skipped"; exit 77; }
done
python3 -c 'import dbusmock' 2> /dev/null || { echo "no python-dbusmock here: skipped"; exit 77; }
if [ -z "${WWAN_DIALOGS_BUS:-}" ]; then
    WWAN_DIALOGS_BUS=1 exec dbus-run-session -- sh "$0" "$@"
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
python3 -m dbusmock --session --template modemmanager > "$t/mm.log" 2>&1 & pids="$pids $!"
python3 -m dbusmock --session --template networkmanager > "$t/nm.log" 2>&1 & pids="$pids $!"
until_ test -s "$t/display"
DISPLAY=:$(cat "$t/display"); export DISPLAY
for name in NetworkManager ModemManager1; do
    until_ dbus-send --session --print-reply --dest="org.freedesktop.$name" / org.freedesktop.DBus.Peer.Ping
done
python3 - << 'EOF'
import dbus
from dbus import String as S, UInt32 as U
bus = dbus.SessionBus()
name = 'org.freedesktop.ModemManager1'
mock = 'org.freedesktop.DBus.Mock'
manager = bus.get_object(name, '/org/freedesktop/ModemManager1')
manager.AddSimpleModem(dbus_interface=mock)
modem = bus.get_object(name, '/org/freedesktop/ModemManager1/Modems/8')


def set_properties(interface, properties):
    for key, value in properties.items():
        try:
            modem.UpdateProperties(interface, dbus.Dictionary({key: value}, signature='sv'), dbus_interface=mock)
        except dbus.DBusException:  # one the template lacks
            modem.AddProperty(interface, key, value, dbus_interface=mock)


set_properties(name + '.Modem', {
    'State': dbus.Int32(8), 'UnlockRequired': U(1), 'PrimaryPort': S('wwan0'),
    'SupportedModes': dbus.Array([(U(6), U(4)), (U(14), U(8)), (U(30), U(16))], signature='(uu)'),
    'CurrentModes': dbus.Struct((U(30), U(16)), signature='uu')})
set_properties(name + '.Modem.Modem3gpp', {
    'RegistrationState': U(1), 'OperatorName': S('Example Mobile'), 'EnabledFacilityLocks': U(0)})
modem.AddMethod(name + '.Modem.Modem3gpp', 'Scan', '', 'aa{sv}', '''ret = [
    {'status': dbus.UInt32(2), 'operator-long': 'Example Mobile', 'operator-code': '00101'},
    {'status': dbus.UInt32(1), 'operator-long': 'Another Example Carrier', 'operator-code': '00102'}]''',
    dbus_interface=mock)
EOF
"$1"
