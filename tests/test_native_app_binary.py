#!/usr/bin/env python3
import subprocess
import sys
import re
import plistlib
from pathlib import Path

binary = sys.argv[1]
if sys.platform == "darwin":
    qt_library = re.compile(r"^(?:lib)?Qt(?:(?:[0-9]+)?[A-Za-z_]|[0-9]*(?:\.|$))")
    executable = Path(binary).resolve()
    bundle = executable.parents[2]
    checked = set()
    crypto_versions = set()

    def inspect(path, inherited_rpaths):
        path = path.resolve()
        if path in checked:
            return
        checked.add(path)
        load_commands = subprocess.run(["otool", "-l", str(path)], check=True, text=True, capture_output=True).stdout
        rpaths = []
        for raw in re.findall(r"cmd LC_RPATH\s+cmdsize \d+\s+path (.*?) \(offset \d+\)", load_commands):
            if raw.startswith("/") and not Path(raw).resolve().is_relative_to(bundle):
                raise SystemExit(f"native application has an external runtime search path: {raw}")
            rpaths.append(raw.replace("@loader_path", str(path.parent)).replace("@executable_path", str(executable.parent)))
        rpaths += inherited_rpaths
        output = subprocess.run(["otool", "-L", str(path)], check=True, text=True, capture_output=True).stdout
        own_ids = subprocess.run(["otool", "-D", str(path)], check=True, text=True, capture_output=True).stdout
        own_ids = {line.strip() for line in own_ids.splitlines() if line.strip() and not line.rstrip().endswith(":")}
        for line in output.splitlines()[1:]:
            if not line[:1].isspace():
                continue  # A universal library has an additional architecture heading.
            dependency = line.strip().split(" (compatibility version", 1)[0]
            if dependency in own_ids:
                continue  # LC_ID_DYLIB names this library; it is not a loaded dependency.
            if "iiSocialIntegration" in dependency:
                raise SystemExit(f"native application still links a retired social publishing library: {dependency}")
            crypto = re.search(r"libcrypto\.(\d+)\.dylib$", dependency)
            if crypto:
                crypto_versions.add(crypto.group(1))
            if qt_library.match(dependency.rsplit("/", 1)[-1]) or "LVRS" in dependency:
                raise SystemExit(f"native application links a Qt or LVRS library: {dependency}")
            if dependency.startswith(("/usr/lib/", "/System/Library/")):
                continue
            if dependency.startswith("@rpath/"):
                candidates = [Path(folder) / dependency.removeprefix("@rpath/") for folder in rpaths]
                found = next((candidate for candidate in candidates if candidate.is_file()), None)
                if found is None:
                    raise SystemExit(f"native application dependency is not resolvable: {dependency}")
            else:
                value = dependency.replace("@loader_path", str(path.parent)).replace("@executable_path", str(executable.parent))
                found = Path(value)
                if not found.is_file():
                    raise SystemExit(f"native application dependency is not resolvable: {dependency}")
            if not found.resolve().is_relative_to(bundle):
                raise SystemExit(f"native application dependency is outside its bundle: {dependency}")
            inspect(found, rpaths)

    inspect(executable, [])
    symbols = subprocess.run(["nm", "-g", str(executable)], check=True, text=True, capture_output=True).stdout
    if re.search(r"(?:iiSocialIntegration|BufferIntegration|PublicationService)", symbols):
        raise SystemExit("native application still exposes a retired social publishing service")
    if re.search(r"(?:QQml|QQuick|QJSEngine|qmlRegister)", symbols):
        raise SystemExit("native application contains QML or Qt Quick runtime symbols")
    if len(crypto_versions) > 1:
        raise SystemExit(f"native application loads incompatible OpenSSL major versions: {sorted(crypto_versions)}")
    info = plistlib.loads((bundle / "Contents/Info.plist").read_bytes())
    if not info.get("CFBundleShortVersionString") or not info.get("CFBundleVersion"):
        raise SystemExit("native app bundle is missing its version metadata")
    for name in (info.get("CFBundleIconFile"), "Pretendard-Regular.ttf"):
        if not name or not (bundle / "Contents/Resources" / name).is_file():
            raise SystemExit(f"native app bundle is missing a visual resource: {name}")
    if not info.get("NSCameraUsageDescription") or not info.get("NSPhotoLibraryUsageDescription"):
        raise SystemExit("native app bundle is missing its camera or photo permission description")
    remaining = [path for path in bundle.rglob("*") if path.is_file() and path.suffix.lower() == ".qml"]
    if remaining:
        raise SystemExit(f"native app bundle contains a QML file: {remaining[0].relative_to(bundle)}")
    frameworks = bundle / "Contents/Frameworks"
    if frameworks.is_dir():
        obsolete = [path.name for path in frameworks.iterdir()
                    if qt_library.match(path.name) or "LVRS" in path.name or "iiSocialIntegration" in path.name]
        if obsolete:
            raise SystemExit(f"native app bundle contains a retired runtime: {obsolete[0]}")
    if (bundle / "Contents/Resources/qml").exists():
        raise SystemExit("native app bundle contains a retired QML module directory")
    signed = subprocess.run(["codesign", "--verify", "--strict", str(bundle)], text=True, capture_output=True)
    if signed.returncode:
        raise SystemExit(f"native app bundle signature is invalid: {signed.stderr.strip()}")
elif sys.platform == "win32":
    if len(sys.argv) != 4 or sys.argv[2] != "--msvc-linker":
        print("Windows PE import inspection is unavailable without the MSVC linker", file=sys.stderr)
        raise SystemExit(77)
    from windows_pe_dependencies import audit_binary

    try:
        dependencies = audit_binary(binary, sys.argv[3])
    except ValueError as error:
        raise SystemExit(str(error)) from error
    print(f"Checked {len(dependencies)} direct static and delay-load DLL imports")
