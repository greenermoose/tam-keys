# Dependencies

Every dependency in `tam-keys` has a clear role:

| Library | How linked | Role in `tam-keys` |
| --- | --- | --- |
| `libc` (C17 / POSIX.1-2008) | dynamic | Standard C library and POSIX sockets/files |
| `libtam` (`libtam.a`) | static (`LIBTAM_PREFIX`) | Startup guard (`tam_install_guard`), dynamic strings (`tam_str_*`), file I/O (`tam_fs_*`), XDG paths (`tam_xdg_*`), Unix domain socket client (`tam_sock_*`), subprocesses with timeouts (`tam_exec*`), and PATH lookup (`tam_which`) |
| `libatom` (`libatom.a` from sibling `tam-atom`) | static (`ATOM_DIR` / `ATOM_BUILD`) | Default graphical window, Tamarack-styled widgets, scrollers, entries, clipboard, shortcut inhibition, and Wayland client |
| `efl` (`elementary`, `ecore-wl2`, `evas`, `ecore`, `eina`) | dynamic (`pkg-config`) | Opt-in legacy UI (`make UI=efl`): window, widgets, scrollers, entries, and Ecore event loop |
| `wayland-client` + `wayland-protocols` | dynamic (`pkg-config` + `wayland-scanner`) | EFL build only: `zwp_keyboard_shortcuts_inhibit_manager_v1` client protocol for Capture Mode |
| `libxkbcommon` | passed by `pkg-config` in the EFL build | EFL build dependency |

The default Ta build links `libatom.a` and `libtam.a` statically and
needs libc and libm at runtime. It uses the toolkit’s Wayland client,
scaling, and clipboard. All unit tests link `libtam.a` and run without
a display.
