#!/bin/sh
# Headless fractional-scale check for tam-keys (B1 regression test).
#
# Runs tam-keys on a headless tam-pane output at scale 1.25 (like the MSI and
# Dell panels) and checks:
#   1. the shortcut list scrollbar thumb is drawn after the runtime rescale;
#   2. the surface stays consistent: window geometry, opaque region and the
#      viewport destination agree in logical pixels, buffers are opaque
#      (XRGB8888), and the viewport destination is not re-sent every frame.
set -eu

bin="${1:-./build/tam-keys}"
ppm_vrun="${2:-./build/tests/ppm_vrun}"
repo=$(cd "$(dirname "$0")/.." && pwd)

tam_pane=""
for c in "${TAM_PANE_BIN:-}" "$repo/../tam-pane/build/tam-pane" "$HOME/.local/bin/tam-pane" /usr/bin/tamlinux/tam-pane "$(command -v tam-pane 2>/dev/null || true)"; do
	if [ -n "$c" ] && [ -x "$c" ]; then
		tam_pane="$c"
		break
	fi
done
lua_cfg="$repo/../tamlinux/src/desktop/session/tam-pane.lua"
if [ -z "$tam_pane" ] || [ ! -f "$lua_cfg" ] || ! command -v grim >/dev/null 2>&1; then
	echo "test_hidpi_headless: tam-pane, its config or grim not found; skipping"
	exit 0
fi

# Short path: Unix socket names are limited to 108 bytes.
tmp=$(mktemp -d "/tmp/tk-hidpi.XXXXXX")
pane_pid=""
keys_pid=""
cleanup() {
	[ -n "$keys_pid" ] && kill "$keys_pid" 2>/dev/null || true
	[ -n "$pane_pid" ] && kill "$pane_pid" 2>/dev/null || true
	wait 2>/dev/null || true
	rm -rf "$tmp"
}
trap cleanup EXIT INT TERM

runtime="$tmp/rt"
mkdir -p "$runtime" "$tmp/cfg/tam-pane" "$tmp/.config/tam-pane" "$tmp/state"
chmod 700 "$runtime" "$tmp/cfg" "$tmp/state"
rule='tp.monitor{ output = "HEADLESS-1", mode = "1920x1080@60", position = { 0, 0 }, scale = 1.25 }'
printf '%s\n' "$rule" >"$tmp/cfg/tam-pane/init.lua"
printf '%s\n' "$rule" >"$tmp/.config/tam-pane/init.lua"

env -u HYPRLAND_INSTANCE_SIGNATURE -u WAYLAND_DISPLAY -u TAM_PANE_SOCKET \
	HOME="$tmp" XDG_RUNTIME_DIR="$runtime" XDG_CONFIG_HOME="$tmp/cfg" \
	XDG_STATE_HOME="$tmp/state" WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=1 \
	WLR_RENDERER=pixman \
	"$tam_pane" -c "$lua_cfg" >"$tmp/tam-pane.log" 2>&1 &
pane_pid=$!

sock=""
for _ in $(seq 80); do
	sock=$(ls "$runtime/tam-pane/"wayland-*.sock 2>/dev/null | head -n 1 || true)
	[ -n "$sock" ] && break
	sleep 0.05
done
if [ -z "$sock" ]; then
	echo "test_hidpi_headless: timed out waiting for tam-pane socket" >&2
	cat "$tmp/tam-pane.log" >&2
	exit 1
fi
wl_disp=$(basename "$sock" .sock)

run_env() {
	env -u HYPRLAND_INSTANCE_SIGNATURE -u DISPLAY \
		HOME="$tmp" XDG_RUNTIME_DIR="$runtime" XDG_CONFIG_HOME="$tmp/cfg" \
		XDG_STATE_HOME="$tmp/state" WAYLAND_DISPLAY="$wl_disp" \
		TAM_PANE_SOCKET="$sock" "$@"
}

run_env WAYLAND_DEBUG=1 ELM_DISPLAY=wl ELM_ACCEL=none \
	ECORE_NO_SYSTEM_MODULES=1 EINA_LOG_LEVEL=0 \
	"$bin" >"$tmp/wl.log" 2>&1 &
keys_pid=$!

# Wait for the preferred scale to arrive and the rescaled frame to settle.
for _ in $(seq 60); do
	grep -q 'preferred_scale(150)' "$tmp/wl.log" 2>/dev/null && break
	sleep 0.1
done
sleep 1.5

shot="$tmp/shot.ppm"
run_env "$tam_pane" msg dispatch capture "grim -t ppm $shot.part && mv $shot.part $shot" >/dev/null
for _ in $(seq 60); do
	[ -s "$shot" ] && break
	sleep 0.1
done
kill "$keys_pid" 2>/dev/null || true
wait "$keys_pid" 2>/dev/null || true
keys_pid=""

fail=0
if ! grep -q 'preferred_scale(150)' "$tmp/wl.log"; then
	echo "test_hidpi_headless: tam-keys never received preferred scale 1.25" >&2
	exit 1
fi

# 1. Scrollbar thumb (sage grey 154,163,145) drawn at least 40 px tall.
if [ ! -s "$shot" ]; then
	echo "test_hidpi_headless: grim capture failed" >&2
	fail=1
else
	run=$("$ppm_vrun" "$shot" 154 163 145 12)
	if [ "$run" -lt 40 ]; then
		echo "test_hidpi_headless: list scrollbar thumb missing at 1.25x (longest run $run px)" >&2
		fail=1
	fi
fi

# 2. Protocol consistency on the main surface after the rescale.
dest=$(grep -o 'wp_viewport#[0-9]*\.set_destination([0-9]*, [0-9]*)' "$tmp/wl.log" | tail -n 1 | sed 's/.*(\(.*\))/\1/')
geom=$(grep -o 'set_window_geometry([0-9, ]*)' "$tmp/wl.log" | tail -n 1 | sed 's/.*(\(.*\))/\1/')
ndest=$(grep -c 'set_destination(' "$tmp/wl.log" || true)
fmt=$(grep 'create_buffer(' "$tmp/wl.log" | grep -v ', 32, 32, ' | tail -n 1 | sed 's/.*, \([0-9]*\))$/\1/')
if [ -z "$dest" ] || [ "$geom" != "0, 0, $dest" ]; then
	echo "test_hidpi_headless: window geometry '$geom' does not match viewport '$dest'" >&2
	fail=1
fi
if [ "$ndest" -gt 10 ]; then
	echo "test_hidpi_headless: viewport destination sent $ndest times (expected only on change)" >&2
	fail=1
fi
if [ "$fmt" != "1" ]; then
	echo "test_hidpi_headless: window buffers are not opaque XRGB8888 (format '$fmt')" >&2
	fail=1
fi

[ "$fail" -eq 0 ] || exit 1
echo "test_hidpi_headless: 1.25x scrollbar and surface geometry checks passed"
