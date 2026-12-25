#!/bin/sh
# The real tam-macro writer gets only temporary JSON, Lua and lock paths.
set -eu
bin=$1
writer=$2
tmp=$(mktemp -d /tmp/tk-workflows.XXXXXX)
trap 'rm -rf "$tmp"' EXIT
trap 'exit 1' INT TERM
export HOME="$tmp" XDG_CONFIG_HOME="$tmp/config"
export TAMLINUX_MACROS_FILE="$tmp/macros.json"
export TAMLINUX_ACTIONS_FILE_TEST="$tmp/actions"
export TAMLINUX_MACRO_BIN="$writer" TAMLINUX_MACRO_SKIP_RELOAD=1
unset TAM_PANE_SOCKET WAYLAND_DISPLAY
unset TAMLINUX_ACTIONS_FILE TAMLINUX_ACTIONS_SYS_DIR TAMLINUX_ACTIONS_LOCAL_DIR
unset TAMLINUX_HYPR_MACROS_LUA TAMLINUX_PANE_MACROS_LUA TAMLINUX_MACROS_LUA
"$bin" "$tmp/binds"
