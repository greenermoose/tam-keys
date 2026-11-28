#!/bin/sh
# End-to-end headless tam-pane integration test for tam-keys:
# 1. Starts headless tam-pane with the packaged tam-pane.lua config.
# 2. Verifies `tam-keys --print` and `tam-keys --records` over $TAM_PANE_SOCKET.
# 3. Launches the EFL `tam-keys` window on headless tam-pane (--close-after-ms 600)
#    and verifies clean exit.
set -eu

bin="${1:-./build/tam-keys}"
repo=$(cd "$(dirname "$0")/.." && pwd)

tam_pane=""
for c in "${TAM_PANE_BIN:-}" "$repo/../tam-pane/build/tam-pane" "$HOME/.local/bin/tam-pane" /usr/bin/tamlinux/tam-pane "$(command -v tam-pane 2>/dev/null || true)"; do
	if [ -n "$c" ] && [ -x "$c" ]; then
		tam_pane="$c"
		break
	fi
done

if [ -z "$tam_pane" ]; then
	echo "test_tam_pane_headless: tam-pane not found; skipping headless check"
	exit 0
fi

lua_cfg="$repo/../tamlinux/src/desktop/session/tam-pane.lua"
if [ ! -f "$lua_cfg" ]; then
	echo "test_tam_pane_headless: $lua_cfg not found; skipping"
	exit 0
fi

tmp=$(mktemp -d "/tmp/tam-keys-headless.XXXXXX")
pane_pid=""
cleanup() {
	if [ -n "$pane_pid" ]; then
		kill "$pane_pid" 2>/dev/null || true
		wait "$pane_pid" 2>/dev/null || true
	fi
	rm -rf "$tmp"
}
trap cleanup EXIT INT TERM

runtime="$tmp/runtime"
config="$tmp/config"
state="$tmp/state"
mkdir -p "$runtime" "$config" "$state"
chmod 700 "$runtime" "$config" "$state"

env -u HYPRLAND_INSTANCE_SIGNATURE -u WAYLAND_DISPLAY -u TAM_PANE_SOCKET \
	HOME="$tmp" XDG_RUNTIME_DIR="$runtime" XDG_CONFIG_HOME="$config" \
	XDG_STATE_HOME="$state" WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=1 \
	WLR_RENDERER=pixman \
	"$tam_pane" -c "$lua_cfg" >"$tmp/tam-pane.log" 2>&1 &
pane_pid=$!

sock=""
for _ in $(seq 80); do
	sock=$(ls "$runtime/tam-pane/"wayland-*.sock 2>/dev/null | head -n 1 || true)
	if [ -n "$sock" ]; then
		break
	fi
	sleep 0.05
done

if [ -z "$sock" ]; then
	echo "test_tam_pane_headless: timed out waiting for tam-pane socket" >&2
	cat "$tmp/tam-pane.log" >&2
	exit 1
fi

wl_disp=$(basename "$sock" .sock)

# 1. Test --print and --records over live $TAM_PANE_SOCKET
out_print=$(env -u HYPRLAND_INSTANCE_SIGNATURE \
	XDG_RUNTIME_DIR="$runtime" XDG_CONFIG_HOME="$config" \
	WAYLAND_DISPLAY="$wl_disp" TAM_PANE_SOCKET="$sock" \
	"$bin" --print)

echo "$out_print" | grep -q "Keybindings" || {
	echo "test_tam_pane_headless: --print output missing Keybindings" >&2
	exit 1
}
echo "$out_print" | grep -q "Terminal" || {
	echo "test_tam_pane_headless: --print output missing Terminal" >&2
	exit 1
}

out_rec=$(env -u HYPRLAND_INSTANCE_SIGNATURE \
	XDG_RUNTIME_DIR="$runtime" XDG_CONFIG_HOME="$config" \
	WAYLAND_DISPLAY="$wl_disp" TAM_PANE_SOCKET="$sock" \
	"$bin" --records)

echo "$out_rec" | grep -q "tam-launch-terminal" || {
	echo "test_tam_pane_headless: --records output missing terminal command" >&2
	exit 1
}

# 2. Launch the EFL GUI window on headless tam-pane and verify clean exit
env -u HYPRLAND_INSTANCE_SIGNATURE -u DISPLAY \
	HOME="$tmp" XDG_RUNTIME_DIR="$runtime" XDG_CONFIG_HOME="$config" \
	XDG_STATE_HOME="$state" WAYLAND_DISPLAY="$wl_disp" \
	TAM_PANE_SOCKET="$sock" ELM_DISPLAY=wl ELM_ACCEL=none \
	ECORE_NO_SYSTEM_MODULES=1 EINA_LOG_LEVEL=0 \
	"$bin" --close-after-ms 400

echo "test_tam_pane_headless: live IPC and headless EFL window checks passed"
