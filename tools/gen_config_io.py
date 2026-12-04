#!/usr/bin/env python3
"""Regenerates src/core/ConfigIO.hpp from src/core/Config.hpp (run after adding config fields)."""
import re, pathlib
root = pathlib.Path(__file__).resolve().parent.parent / "src" / "core"
s = (root / "Config.hpp").read_text()
structs = re.findall(r'struct (\w+) \{(.*?)\n\};', s, flags=re.S)
out = ['#pragma once', '// GENERATED from Config.hpp by tools/gen_config_io.py - do not edit by hand.',
       '// JSON (de)serialisation of FluidiumConfig. Missing keys fall back to the defaults in Config.hpp.',
       '#include <nlohmann/json.hpp>', '#include "Config.hpp"', '', 'namespace fl {']
for name, body in structs:
    fields = []
    for line in body.split('\n'):
        line = line.split('//')[0].strip()
        for decl in line.split(';'):
            decl = decl.strip()
            m = re.match(r'^[\w:<>, ]+?[ &*]+(\w+)\s*(=.*)?$', decl) if decl else None
            if m: fields.append(m.group(1))
    out.append(f'NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT({name}, {", ".join(fields)})')
out.append('}  // namespace fl\n')
(root / "ConfigIO.hpp").write_text('\n'.join(out))
