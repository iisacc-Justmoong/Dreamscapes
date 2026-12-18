"""Verify local Mach-O imports, including symbols supplied by re-exported dylibs."""
from pathlib import Path
import plistlib
import re
import subprocess
import sys


def inspect(app):
    """Read bundle metadata only; the app and its libraries are never executed."""
    app = Path(app).resolve(strict=True)
    libraries = sorted((app / 'Contents/Frameworks').glob('*.dylib'))
    if not libraries:
        raise ValueError('The native app has no bundled runtime libraries')
    info = plistlib.loads((app / 'Contents/Info.plist').read_bytes())
    executable = app / 'Contents/MacOS' / info['CFBundleExecutable']
    exports, named_reexports, whole_reexports = {}, {}, {}
    for path in libraries:
        name = path.name.removesuffix('.dylib')
        if name in exports:
            raise ValueError('Ambiguous bundled library name: ' + name)
        output = subprocess.run(['xcrun', 'dyld_info', '-exports', str(path)], check=True,
                                capture_output=True, text=True).stdout
        exports[name] = set(re.findall(r'^\s*0x[0-9A-Fa-f]+\s+(\S+)', output, re.MULTILINE))
        named_reexports[name] = dict(re.findall(
            r'^\s*\[re-export\]\s+(\S+)\s+\(from ([^)]+)\)', output, re.MULTILINE))
        loads = subprocess.run(['otool', '-l', str(path)], check=True, capture_output=True, text=True).stdout
        whole_reexports[name] = [Path(item).name.removesuffix('.dylib') for item in re.findall(
            r'cmd LC_REEXPORT_DYLIB\s+cmdsize \d+\s+name (.+?) \(offset', loads)]

    def supplied(source, symbol, seen):
        """Resolve local re-export chains without accepting cycles as symbols."""
        if (source, symbol) in seen:
            return False
        seen = seen | {(source, symbol)}
        if symbol in exports[source]:
            return True
        target = named_reexports[source].get(symbol)
        if target:
            return target not in exports or supplied(target, symbol, seen)
        return any(child in exports and supplied(child, symbol, seen)
                   for child in whole_reexports[source])

    checked = 0
    failures = []
    for path in [executable, *libraries]:
        output = subprocess.run(['xcrun', 'dyld_info', '-imports', str(path)], check=True,
                                capture_output=True, text=True).stdout
        for line in output.splitlines():
            match = re.search(r'^\s*0x[0-9A-Fa-f]+\s+(\S+)\s+\(from ([^)]+)\)', line)
            if not match:
                continue
            symbol, source = match.groups()
            if source == '<this-image>' and path in libraries:
                source = path.name.removesuffix('.dylib')
            if source in exports:
                checked += 1
                if not supplied(source, symbol, set()) and 'weak import' not in line.lower():
                    failures.append(f'{path.name}: {source}: {symbol}')
    if failures:
        raise ValueError('Bundled libraries cannot resolve their imports:\n' + '\n'.join(failures[:30]))
    print(f'Verified {checked} local imports against {len(libraries)} bundled dylibs')


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit('Usage: test_native_symbol_bindings.py APP')
    inspect(sys.argv[1])
