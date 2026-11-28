# Dependencies

Every dependency in `tam-keys` has a clear role:

| Library | How linked | Role in `tam-keys` |
| --- | --- | --- |
| `libc` (C17 / POSIX.1-2008) | dynamic | Standard C library and POSIX sockets/files |
| `libtam` (`libtam.a`) | static (`LIBTAM_PREFIX`) | Startup guard (`tam_install_guard`), dynamic strings (`tam_str_*`), file I/O (`tam_fs_*`), XDG paths (`tam_xdg_*`), Unix domain socket client (`tam_sock_*`), subprocesses with timeouts (`tam_exec*`), and PATH lookup (`tam_which`) |
| `efl` (`elementary`, `ecore-wl2`, `evas`, `ecore`, `eina`) | dynamic (`pkg-config`) | Graphical window, Tamarack-styled widgets, scrollers, entries, and Ecore event loop |
| `wayland-client` + `wayland-protocols` | dynamic (`pkg-config` + `wayland-scanner`) | `zwp_keyboard_shortcuts_inhibit_manager_v1` client protocol for Capture Mode |
| `libxkbcommon` | dynamic (`pkg-config`) | Keysym canonicalization matching `tam-macro` and `tam-pane` |

The unit test binaries (`test_model`, `test_catalog`, `test_macros`,
`test_backend`) link only `libtam.a` and `libxkbcommon` (no EFL or Wayland
display needed).
