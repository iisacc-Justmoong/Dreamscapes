#!/usr/bin/env python3
"""Check that a macOS native bundle contains the LVUI libraries it linked."""

import argparse
from pathlib import Path
import plistlib
import re
import subprocess
import sys


def uuids(path: Path) -> set[tuple[str, str]]:
    """Return architecture and Mach-O UUID pairs, independent of code signing."""
    result = subprocess.run(
        ["dwarfdump", "--uuid", str(path)], check=True, text=True, capture_output=True
    )
    return set(re.findall(r"UUID: ([0-9A-F-]+) \(([^)]+)\)", result.stdout))


def main() -> int:
    """Compare each linked LVUI dylib with the copy loaded from the bundle."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=Path)
    parser.add_argument("libraries", type=Path, nargs="+")
    arguments = parser.parse_args()
    executable = arguments.app / "Contents" / "MacOS" / arguments.app.stem
    links = subprocess.run(
        ["otool", "-L", str(executable)], check=True, text=True, capture_output=True
    ).stdout.splitlines()[1:]
    load_commands = subprocess.run(
        ["otool", "-l", str(executable)], check=True, text=True, capture_output=True
    ).stdout
    rpaths = re.findall(r"cmd LC_RPATH\s+cmdsize \d+\s+path (.+?) \(offset", load_commands)

    def expand(path: str) -> Path:
        """Resolve executable-relative Mach-O paths without loading the app."""
        return Path(path.replace("@executable_path", str(executable.parent))
                    .replace("@loader_path", str(executable.parent)))

    failures = []
    info = plistlib.loads((arguments.app / "Contents" / "Info.plist").read_bytes())
    signed = subprocess.run(
        ["codesign", "-d", "--entitlements", ":-", str(arguments.app)],
        check=True, capture_output=True,
    ).stdout
    entitlements = plistlib.loads(signed) if signed else {}
    group = info.get("SocietyAppGroup")
    if not group or group not in entitlements.get("com.apple.security.application-groups", []):
        failures.append("The signed app does not retain its Society App Group")
    for library in arguments.libraries:
        bundled = arguments.app / "Contents" / "Frameworks" / library.name
        matching = [line.strip().split(" (compatibility", 1)[0]
                    for line in links if Path(line.strip().split(" (compatibility", 1)[0]).name == library.name]
        if not matching:
            failures.append(f"The executable does not link {library.name}")
        if not bundled.is_file():
            failures.append(f"The bundle is missing {library.name}")
        elif not uuids(library) or uuids(library) != uuids(bundled):
            failures.append(f"The bundle contains an older {library.name}")
        if matching:
            name = matching[0]
            candidates = ([expand(path) / name[len("@rpath/"):] for path in rpaths]
                          if name.startswith("@rpath/") else [expand(name)])
            resolved = next((path for path in candidates if path.is_file()), None)
            if resolved is None or resolved.resolve() != bundled.resolve():
                failures.append(f"The executable does not resolve {library.name} from its bundle")
    if failures:
        print("\n".join(failures), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
