# Dependencies

Every dependency in `tam-keys` has a clear role:

| Library | How linked | Role in `tam-keys` |
| --- | --- | --- |
| `libc` (C17 / POSIX.1-2008) | dynamic | Standard C library and POSIX sockets/files |
| `libtam` (`libtam.a`) | static (`LIBTAM_PREFIX`) | Startup guard (`tam_install_guard`), dynamic strings (`tam_str_*`), file I/O (`tam_fs_*`), XDG paths (`tam_xdg_*`), Unix domain socket client (`tam_sock_*`), subprocesses with timeouts (`tam_exec*`), and PATH lookup (`tam_which`) |
| `efl` (`elementary`, `ecore-wl2`, `evas`, `ecore`, `eina`) | dynamic (`pkg-config`) | Graphical window, Tamarack-styled widgets, scrollers, entries, and Ecore event loop |
| `wayland-client` + `wayland-protocols` | dynamic (`pkg-config` + `wayland-scanner`) | `zwp_keyboard_shortcuts_inhibit_manager_v1` client protocol for Capture Mode |
| `libxkbcommon` | passed by `pkg-config` in the EFL build | EFL build dependency |

The opt-in Ta build links `libatom.a` and `libtam.a` statically and
needs libc and libm at runtime. It uses the toolkit’s Wayland client,
scaling, and clipboard. All unit tests link `libtam.a` and run without
a display.
