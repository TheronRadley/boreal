#!/usr/bin/env python3
"""Check that shell commands and the on-screen reference stay in sync."""
import re
from pathlib import Path

shell = Path("kernel/ui/shell.c").read_text()
reference = Path("kernel/ui/help.c").read_text()
commands_block = shell.split("static const char *const commands[] = {", 1)[1].split("};", 1)[0]
commands = set(re.findall(r'"([a-z]+)"', commands_block))
groups = re.findall(r"static const struct entry [a-z]+\[\] = \{(.*?)\n\};", reference, re.S)
assert len(groups) == 6 and all(0 < group.count('ENTRY("') <= 16 for group in groups), "Help menu exceeds its visible rows"
entries = []
for line in reference.splitlines():
    if not line.lstrip().startswith('ENTRY("'):
        continue
    fields = re.findall(r'"([^"\\]*)"', line)
    assert len(fields) == 7, f"Could not parse help entry: {line}"
    name, description, syntax, syntax2, example, note, note2 = fields
    assert len(name) <= 17 and all(len(value) <= 38 for value in fields[1:]), name
    assert description and syntax and example, f"Missing reference details: {name}"
    entries.append(name)
assert len(entries) == len(set(entries)), "Duplicate help entry"
covered = {name.split()[0] for name in entries}
assert commands == covered, f"Reference mismatch: missing={commands-covered}, extra={covered-commands}"
print("Command reference coverage and layout tests passed")
