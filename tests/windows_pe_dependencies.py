"""Check the direct PE imports reported by the MSVC linker."""

import re
import subprocess
from pathlib import Path


_DLL_LINE = re.compile(r"^[ \t]+([A-Za-z0-9_.+-]+\.dll)(?:[ \t]+\([^\r\n]*\))?[ \t]*$", re.I | re.M)
_RETIRED = re.compile(r"^(?:(?:lib)?qt(?:(?:[0-9]+)?[a-z_]|[0-9]*\.)|lvrs|iisocialintegration)", re.I)


def audit_output(output):
    dependencies = set(_DLL_LINE.findall(output))
    if not dependencies:
        raise ValueError("linker output contains no DLL dependencies")
    for dependency in sorted(dependencies, key=str.lower):
        if _RETIRED.match(dependency):
            raise ValueError(f"native application links a retired, Qt, or LVRS library: {dependency}")
    return dependencies


def audit_binary(binary, linker):
    if not Path(binary).is_file():
        raise ValueError(f"native application binary does not exist: {binary}")
    try:
        result = subprocess.run(
            [linker, "/dump", "/dependents", str(binary)],
            check=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            text=True, encoding="utf-8", errors="replace", timeout=60,
        )
    except (OSError, subprocess.SubprocessError) as error:
        raise ValueError(f"could not inspect native application imports: {error}") from error
    return audit_output(result.stdout)
