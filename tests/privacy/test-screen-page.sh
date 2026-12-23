#!/bin/sh
# test-screen-page.sh TEST CHASSIS: the Screen Lock page (test-screen-page.c) under Xvfb, on a device of the type CHASSIS.
# hostnamed and AccountsService are mocks on a session bus of the test's own, which is the system bus for it, too. The
# helper for the password is there on a handset only, and is never run.
set -eu
for b in Xvfb dbus-run-session python3; do
    command -v "$b" > /dev/null || { echo "no $b here: skipped"; exit 77; }
done
python3 -c 'import dbusmock' 2> /dev/null || { echo "no python-dbusmock here: skipped"; exit 77; }
if [ -z "${SCREEN_PAGE_BUS:-}" ]; then
    SCREEN_PAGE_BUS=1 exec dbus-run-session -- sh "$0" "$@"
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
export CC_ATOLL_SET_OWN_PASSWORD="$t/helper" CHASSIS="$2"
if [ "$CHASSIS" = handset ]; then printf '#!/bin/sh\nexit 1\n' > "$t/helper"; chmod +x "$t/helper"; fi
until_() { for _ in $(seq 100); do "$@" > /dev/null 2>&1 && return 0; sleep 0.1; done; echo "never: $*"; return 1; }

Xvfb -displayfd 3 -screen 0 800x1200x24 -nolisten tcp 3> "$t/display" 2> /dev/null & pids="$pids $!"
python3 -m dbusmock --session org.freedesktop.hostname1 /org/freedesktop/hostname1 org.freedesktop.hostname1 \
    > "$t/hostnamed.log" 2>&1 & pids="$pids $!"
python3 -m dbusmock --session org.freedesktop.Accounts /org/freedesktop/Accounts org.freedesktop.Accounts \
    > "$t/accounts.log" 2>&1 & pids="$pids $!"
until_ test -s "$t/display"
DISPLAY=:$(cat "$t/display"); export DISPLAY
for name in hostname1 Accounts; do
    until_ dbus-send --session --print-reply --dest="org.freedesktop.$name" "/org/freedesktop/$name" org.freedesktop.DBus.Peer.Ping
done
python3 - << 'EOF'
import os
import pwd

import dbus

bus = dbus.SessionBus()
mock = 'org.freedesktop.DBus.Mock'


def properties(**values):
    return dbus.Dictionary(values, signature='sv')


hostnamed = bus.get_object('org.freedesktop.hostname1', '/org/freedesktop/hostname1')
hostnamed.AddProperties('org.freedesktop.hostname1', properties(Chassis=os.environ['CHASSIS']), dbus_interface=mock)

name = 'org.freedesktop.Accounts'
uid = os.getuid()
path = '/org/freedesktop/Accounts/User%d' % uid
accounts = bus.get_object(name, '/org/freedesktop/Accounts')
accounts.AddProperties(name, properties(DaemonVersion='1', HasNoUsers=False, HasMultipleUsers=False), dbus_interface=mock)
answer = 'ret = dbus.ObjectPath("%s")' % path
accounts.AddMethods(name, [('ListCachedUsers', '', 'ao', 'ret = [dbus.ObjectPath("%s")]' % path),
                           ('FindUserById', 'x', 'o', answer), ('FindUserByName', 's', 'o', answer)], dbus_interface=mock)
accounts.AddObject(path, name + '.User', properties(
    Uid=dbus.UInt64(uid), UserName=pwd.getpwuid(uid).pw_name, RealName='Robin Sample', AccountType=dbus.Int32(1),
    PasswordMode=dbus.Int32(0), Shell='/bin/sh', LocalAccount=True, Locked=False, SystemAccount=False),
    dbus.Array([], signature='(ssss)'), dbus_interface=mock)
EOF
"$1"
