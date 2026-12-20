# Dependencies

Every dependency in `tam-keys` has a clear role:

| Library | How linked | Role in `tam-keys` |
| --- | --- | --- |
| `libc` (C17 / POSIX.1-2008) | dynamic | Standard C library and POSIX sockets/files |
| `libtam` (`libtam.a`) | static (`LIBTAM_PREFIX`) | Startup guard (`tam_install_guard`), dynamic strings (`tam_str_*`), file I/O (`tam_fs_*`), XDG paths (`tam_xdg_*`), Unix domain socket client (`tam_sock_*`), subprocesses with timeouts (`tam_exec*`), and PATH lookup (`tam_which`) |
| `libatom` (`libatom.a` from sibling `tam-atom`) | static (`ATOM_DIR` / `ATOM_BUILD`) | Graphical window, Tamarack-styled widgets, scrollers, entries, clipboard, shortcut inhibition, and Wayland client |

`tam-keys` links `libatom.a`, `libtam-keymap.a` (for Ta) and `libtam.a` statically and needs only
libc and libm at runtime. It uses the toolkit’s Wayland client,
scaling, and clipboard. All unit tests link `libtam.a` and run without
a display.
