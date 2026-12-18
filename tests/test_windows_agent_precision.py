#!/usr/bin/env python3
"""Check that the Windows build copies the DLL imported by the agent SDK.

This host-side contract test inspects build rules and PE metadata only. It
does not run the application or load the agent DLL.
"""

import argparse
from pathlib import Path
import re
import subprocess


def main() -> None:
    """Fail when the generated copy rule cannot satisfy the actual PE import."""
    parser = argparse.ArgumentParser()
    parser.add_argument("--build-dir", required=True)
    parser.add_argument("--agent-dll", required=True)
    parser.add_argument("--objdump", required=True)
    parser.add_argument("--ninja", required=True)
    args = parser.parse_args()

    imports = subprocess.run(
        [args.objdump, "-p", args.agent_dll], check=True, text=True, capture_output=True
    ).stdout
    names = re.findall(r"^\s*DLL Name:\s*(\S+)", imports, re.MULTILINE)
    expected = [name for name in names if name.lower() == "iiagent_precision_schema.dll"]
    if len(expected) != 1:
        raise AssertionError("The agent DLL must import its precision runtime exactly once")

    commands = subprocess.run(
        [args.ninja, "-t", "commands", "Dreamscapes"],
        cwd=args.build_dir,
        check=True,
        text=True,
        capture_output=True,
    ).stdout
    copies = []
    for line in commands.splitlines():
        for match in re.finditer(r'copy_if_different\s+(?:"([^"]+)"|(\S+))', line):
            source = Path(match.group(1) or match.group(2))
            if "iiagent_precision_schema" in source.name.lower():
                copies.append(source)
    if len(copies) != 1 or copies[0].name.lower() != expected[0].lower():
        raise AssertionError("The build must copy the precision DLL named by the agent import")
    if not copies[0].is_file():
        raise AssertionError("The precision DLL selected by the build must exist")


if __name__ == "__main__":
    main()
