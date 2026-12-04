#!/usr/bin/env luajit
-- Generate src/catalog_data.h from a saved BindingCatalog.js.

local script_dir = arg[0]:match("^(.*)/[^/]+$") or "."
local usage = "usage: gen-catalog.lua SOURCE [DESTINATION]\n"
if arg[1] == "--help" or arg[1] == "-h" then
    io.write(usage)
    return
end
if #arg < 1 or #arg > 2 then
    io.stderr:write(usage)
    os.exit(2)
end

local source = assert(io.open(arg[1], "rb"))
local text = assert(source:read("*a"))
assert(source:close())
local first, last = text:find("[", 1, true), text:match(".*()%]")
assert(first and last and first < last, "missing binding array")

-- The source is JavaScript with a JSON array. jq validates the array and
-- transports its fields as JSON literals for the C initializer.
local filter = [[
    if length != 1 or (.[0] | type) != "array" then error("expected a catalog array") else .[0] end |
    map([((.mask // 0) | tonumber | trunc),
         ((.key // "") | tostring | @json),
         ((.dispatcher // "") | tostring | @json),
         ((.arg // "") | tostring | @json),
         ((.action // "") | tostring | @json),
         ((.why // "") | tostring | @json),
         ((.mnemonic // "") | tostring | @json)] |
        "\t{ \(.[0])u, \(.[1]), \(.[2]), \(.[3]), \(.[4]), \(.[5]), \(.[6]) },") |
    (.[]), length
]]
local function quote(value)
    return "'" .. value:gsub("'", "'\\''") .. "'"
end
local scratch = assert(os.tmpname())
local ok, rows, count = pcall(function()
    local input = assert(io.open(scratch, "wb"))
    assert(input:write(text:sub(first, last)))
    assert(input:close())
    local parser = assert(io.popen("jq -e -r -s " .. quote(filter) ..
        " < " .. quote(scratch) .. [[ && printf "\001"]]))
    local result = assert(parser:read("*a"))
    parser:close()
    local entries, size = result:match("^(.*)(%f[%d]%d+)\n\1$")
    assert(size, "could not parse binding catalog")
    return entries, size
end)
assert(os.remove(scratch))
if not ok then error(rows, 0) end

local destination = arg[2] or script_dir .. "/../src/catalog_data.h"
local output = assert(io.open(destination, "wb"))
assert(output:write([[
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Generated from BindingCatalog.js by tools/gen-catalog.lua. */
#ifndef TK_CATALOG_DATA_H
#define TK_CATALOG_DATA_H

#include "tam_keys.h"

const tk_catalog_entry_t tk_builtin_catalog[] = {
]], rows, "};\n\nconst size_t tk_builtin_catalog_count = ", count,
    "u;\n\n#endif /* TK_CATALOG_DATA_H */\n"))
assert(output:close())
print(("Wrote %s entries to %s"):format(count, destination))
