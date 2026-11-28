#!/usr/bin/env python3
"""Generate src/catalog_data.h from tamlinux BindingCatalog.js."""
from __future__ import annotations

import json
from pathlib import Path
import sys


def c_escape(s: str) -> str:
    out = ['"']
    for ch in s:
        if ch == "\\":
            out.append("\\\\")
        elif ch == '"':
            out.append('\\"')
        elif ch == "\n":
            out.append("\\n")
        elif ch == "\r":
            out.append("\\r")
        elif ch == "\t":
            out.append("\\t")
        else:
            out.append(ch)
    out.append('"')
    return "".join(out)


def main() -> int:
    src = Path(
        sys.argv[1]
        if len(sys.argv) > 1
        else "/home/fred/Code/tamlinux/tamlinux/src/desktop/shell/services/keybindings/BindingCatalog.js"
    )
    dst = Path(
        sys.argv[2]
        if len(sys.argv) > 2
        else "/home/fred/Code/tamlinux/tam-keys/src/catalog_data.h"
    )
    text = src.read_text(encoding="utf-8")
    start = text.index("[")
    end = text.rindex("]") + 1
    entries = json.loads(text[start:end])

    lines = [
        "/* SPDX-License-Identifier: GPL-3.0-or-later */",
        "/* Generated from BindingCatalog.js by tools/gen-catalog.py. */",
        "#ifndef TK_CATALOG_DATA_H",
        "#define TK_CATALOG_DATA_H",
        "",
        '#include "tam_keys.h"',
        "",
        "const tk_catalog_entry_t tk_builtin_catalog[] = {",
    ]
    for item in entries:
        mask = int(item.get("mask", 0))
        key = c_escape(str(item.get("key", "")))
        disp = c_escape(str(item.get("dispatcher", "")))
        arg = c_escape(str(item.get("arg", "")))
        act = c_escape(str(item.get("action", "")))
        why = c_escape(str(item.get("why", "")))
        mnem = c_escape(str(item.get("mnemonic", "")))
        lines.append(
            f"\t{{ {mask}u, {key}, {disp}, {arg}, {act}, {why}, {mnem} }},"
        )
    lines.extend(
        [
            "};",
            "",
            f"const size_t tk_builtin_catalog_count = {len(entries)}u;",
            "",
            "#endif /* TK_CATALOG_DATA_H */",
            "",
        ]
    )
    dst.write_text("\n".join(lines), encoding="utf-8")
    print(f"Wrote {len(entries)} entries to {dst}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
