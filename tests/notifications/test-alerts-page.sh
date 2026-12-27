#!/bin/sh
# test-alerts-page.sh TEST daemon|none: the page for the alerts of the mobile network (test-alerts-page.c) under Xvfb,
# with the keys of cellbroadcastd's settings that it uses, or without cellbroadcastd. The session bus is the test's own.
set -eu
for b in Xvfb dbus-run-session glib-compile-schemas; do
    command -v "$b" > /dev/null || { echo "no $b here: skipped"; exit 77; }
done
if [ -z "${ALERTS_PAGE_BUS:-}" ]; then
    ALERTS_PAGE_BUS=1 exec dbus-run-session -- sh "$0" "$@"
fi
t=$(mktemp -d)
pids=
cleanup() {
    for p in $pids; do kill "$p" 2> /dev/null || :; done
    wait
    rm -rf "${t:?}"
}
trap cleanup EXIT
export ALERTS_PAGE_DAEMON="$2"
if [ "$2" = daemon ]; then
    mkdir "$t/schemas"
    cat > "$t/schemas/org.freedesktop.cbd.gschema.xml" << 'X'
<schemalist>
  <flags id="org.freedesktop.cbd.LcbSeverityLevel">
    <value nick="presidential" value="1"/><value nick="extreme" value="2"/><value nick="severe" value="4"/>
    <value nick="public-safety" value="8"/><value nick="amber" value="16"/><value nick="test" value="32"/>
  </flags>
  <schema id="org.freedesktop.cbd" path="/org/freedesktop/cbd/">
    <key name="send-notifications" type="b"><default>false</default></key>
    <key name="send-notifications-filter" flags="org.freedesktop.cbd.LcbSeverityLevel"><default>[]</default></key>
  </schema>
</schemalist>
X
    glib-compile-schemas "$t/schemas"
    export GSETTINGS_SCHEMA_DIR="$t/schemas"
fi
export HOME="$t" XDG_CONFIG_HOME="$t/config" XDG_CACHE_HOME="$t/cache" XDG_DATA_HOME="$t/data" GSETTINGS_BACKEND=memory \
    GDK_BACKEND=x11 GSK_RENDERER=cairo GTK_A11Y=none LC_ALL=C.UTF-8 DBUS_SYSTEM_BUS_ADDRESS="$DBUS_SESSION_BUS_ADDRESS"
unset WAYLAND_DISPLAY

Xvfb -displayfd 3 -screen 0 800x1200x24 -nolisten tcp 3> "$t/display" 2> /dev/null & pids="$pids $!"
for _ in $(seq 100); do [ -s "$t/display" ] && break; sleep 0.1; done
DISPLAY=:$(cat "$t/display"); export DISPLAY
"$1"
