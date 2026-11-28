#!/usr/bin/env python3
"""Compare selected SDK binaries with the app's loadable bundled copies."""
from pathlib import Path
import re
import subprocess
import sys

app = Path(sys.argv[1])
arguments = sys.argv[2:]
assert arguments and len(arguments) % 2 == 0

def uuids(path):
    result = subprocess.run(["dwarfdump", "--uuid", str(path)], check=True, capture_output=True, text=True)
    return set(re.findall(r"UUID: ([0-9A-F-]+) \(([^)]+)\)", result.stdout))

for source, soname in zip(arguments[::2], arguments[1::2]):
    source = Path(source)
    bundled = app / "Contents" / "Frameworks" / soname
    assert bundled.is_file(), f"Missing bundled runtime {soname}"
    assert uuids(source) and uuids(source) == uuids(bundled), f"Stale bundled runtime {soname}"
