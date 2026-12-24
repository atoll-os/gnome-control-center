#!/bin/sh
# test-on-screen-keyboard.sh TEST all|old|none: the Keyboard panel's switches for the on-screen keyboard
# (test-on-screen-keyboard.c) under Xvfb, with Atoll's schema with all its keys, with the word suggestions only, as an
# older shell has it, or without the schema. The session bus is the test's own.
set -eu
for b in Xvfb dbus-run-session glib-compile-schemas; do
    command -v "$b" > /dev/null || { echo "no $b here: skipped"; exit 77; }
done
if [ -z "${ON_SCREEN_KEYBOARD_BUS:-}" ]; then
    ON_SCREEN_KEYBOARD_BUS=1 exec dbus-run-session -- sh "$0" "$@"
fi
t=$(mktemp -d)
pids=
cleanup() {
    for p in $pids; do kill "$p" 2> /dev/null || :; done
    wait
    rm -rf "${t:?}"
}
trap cleanup EXIT
export ON_SCREEN_KEYBOARD_KEYS="$2"
case $2 in
    all) keys="word-suggestions autocorrect double-space-period" ;;
    old) keys=word-suggestions ;;
    none) keys= ;;
esac
mkdir "$t/schemas"
if [ -n "$keys" ]; then
    {
        echo '<schemalist><schema id="org.gnome.shell.extensions.atoll" path="/org/gnome/shell/extensions/atoll/">'
        for key in $keys; do echo "<key name=\"$key\" type=\"b\"><default>true</default></key>"; done
        echo '</schema></schemalist>'
    } > "$t/schemas/org.gnome.shell.extensions.atoll.gschema.xml"
    # the panel's own schemas come from the system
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
