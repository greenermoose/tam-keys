#!/bin/sh
# Map both Ta views on an isolated compositor with two output scales.
set -eu

bin=$1
repo=$(cd "$(dirname "$0")/.." && pwd)
pane=${TAM_PANE_BIN:-"$repo/../tam-pane/build/tam-pane"}
config="$repo/../tam-twig/src/desktop/session/tam-pane.lua"
[ -f "$config" ] || config="$repo/../tamlinux/src/desktop/session/tam-pane.lua"
if [ ! -x "$pane" ] || [ ! -f "$config" ]; then
	echo "test_atom_headless: tam-pane or its config is unavailable; skipping"
	exit 0
fi

tmp=$(mktemp -d /tmp/tk-atom.XXXXXX)
pane_pid=
keys_pid=
stop_pane() {
	if [ -n "$pane_pid" ]; then
		kill "$pane_pid" 2>/dev/null || true
		wait "$pane_pid" 2>/dev/null || true
		pane_pid=
	fi
}
cleanup() {
	if [ -n "$keys_pid" ]; then
		kill "$keys_pid" 2>/dev/null || true
		wait "$keys_pid" 2>/dev/null || true
	fi
	stop_pane
	rm -rf "$tmp"
}
trap cleanup EXIT
trap 'exit 1' INT TERM

fail() {
	echo "test_atom_headless: $*" >&2
	cat "$tmp/pane.log" >&2
	exit 1
}

check_section() {
	section=$1
	shift
	before=$(grep -c 'window mapped:.*org.tamlinux.keys' "$tmp/pane.log" || true)
	env "$@" "$bin" --section "$section" --close-after-ms 900 &
	keys_pid=$!
	for _ in $(seq 40); do
		now=$(grep -c 'window mapped:.*org.tamlinux.keys' "$tmp/pane.log" || true)
		[ "$now" -gt "$before" ] && break
		kill -0 "$keys_pid" 2>/dev/null || break
		sleep 0.05
	done
	[ "$now" -gt "$before" ] || fail "$section did not map at scale $scale"
	for _ in $(seq 60); do
		kill -0 "$keys_pid" 2>/dev/null || break
		sleep 0.05
	done
	kill -0 "$keys_pid" 2>/dev/null && fail "$section did not auto-close at scale $scale"
	wait "$keys_pid" || fail "$section exited unsuccessfully at scale $scale"
	keys_pid=
}

cat >"$tmp/macros.json" <<'JSON'
[{"key":"J","description":"Café <&>","text":"Line one: café\nLine two: 日本語"}]
JSON
cp "$tmp/macros.json" "$tmp/expected.json"
cat >"$tmp/actions" <<'ACTIONS'
version 1
action signature
  title Signature
  context editor
  chord Meta+Alt+m
  sequence m s
  token :sig
  text Best wishes, Sam
end
ACTIONS
: >"$tmp/empty-binds"
printf '[]\n' >"$tmp/empty-macros.json"

unset HYPRLAND_INSTANCE_SIGNATURE WAYLAND_DISPLAY DISPLAY TAM_PANE_SOCKET
unset TAM_KEYS_BINDS_FILE TAMLINUX_MACROS_FILE TAMLINUX_KEYBINDINGS_METADATA
unset TAMLINUX_ACTIONS_FILE TAMLINUX_ACTIONS_SYS_DIR TAMLINUX_ACTIONS_LOCAL_DIR
unset ATOM_THEME ATOM_FONT_SANS ATOM_FONT_SANS_BOLD ATOM_FONT_MONO ATOM_FONT_ICONS

for scale in 1.00 1.25; do
	home="$tmp/$scale"
	runtime="$home/rt"
	mkdir -p "$runtime" "$home/.config/tam-pane" "$home/.state"
	chmod 700 "$runtime"
	printf 'tp.monitor{ output = "HEADLESS-1", mode = "1920x1080@60", position = { 0, 0 }, scale = %s }\n' \
		"$scale" >"$home/.config/tam-pane/init.lua"
	export HOME="$home" XDG_RUNTIME_DIR="$runtime" XDG_CONFIG_HOME="$home/.config"
	export XDG_STATE_HOME="$home/.state"
	unset WAYLAND_DISPLAY TAM_PANE_SOCKET
	env WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=1 WLR_RENDERER=pixman \
		"$pane" -d -c "$config" >"$tmp/pane.log" 2>&1 &
	pane_pid=$!
	socket=
	for _ in $(seq 80); do
		for candidate in "$runtime/tam-pane/"wayland-*.sock; do
			[ -S "$candidate" ] && socket=$candidate && break
		done
		[ -n "$socket" ] && break
		sleep 0.05
	done
	[ -n "$socket" ] || fail "compositor socket did not appear"
	export WAYLAND_DISPLAY="$(basename "$socket" .sock)" TAM_PANE_SOCKET="$socket"
	"$pane" msg monitors | grep -F "scale=$scale	" >/dev/null ||
		fail "headless output was not configured at scale $scale"
	check_section shortcuts
	check_section applications
	check_section macros TAMLINUX_MACROS_FILE="$tmp/macros.json"
	check_section actions TAMLINUX_ACTIONS_FILE="$tmp/actions" TAMLINUX_ACTIONS_SYS_DIR="" TAMLINUX_ACTIONS_LOCAL_DIR=""
	check_section shortcuts TAM_KEYS_BINDS_FILE="$tmp/empty-binds"
	check_section macros TAMLINUX_MACROS_FILE="$tmp/empty-macros.json"
	cmp "$tmp/macros.json" "$tmp/expected.json"
	printf 'test_atom_headless: all sections mapped and auto-closed at %s\n' "$scale"
	stop_pane
done
