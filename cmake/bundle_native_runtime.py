"""Embed exactly the selected macOS runtime closure before signing the app."""
import hashlib
import importlib.util
import json
from pathlib import Path
import sys


def bundle(app, manifest):
    """Fail if any non-system dylib would be resolved outside the frozen inputs.

    The caller owns the app and input snapshot for the duration of this build.
    Only the app's Frameworks and Mach-O load commands may be changed.
    """
    app = Path(app).resolve(strict=True)
    manifest = Path(manifest).resolve(strict=True)
    root = manifest.parent / 'runtime'
    data = json.loads(manifest.read_text())
    if data.get('schema') != 1 or not isinstance(data.get('libraries'), list):
        raise ValueError('Invalid macOS runtime snapshot')
    libraries = []
    for entry in data['libraries']:
        name = entry.get('name')
        if not isinstance(name, str) or Path(name).name != name or not name.endswith('.dylib'):
            raise ValueError('Invalid runtime library name')
        path = root / name
        if path.is_symlink() or not path.is_file() or path.stat().st_size != entry.get('size'):
            raise ValueError('Runtime snapshot is incomplete: ' + name)
        digest = hashlib.sha256()
        with path.open('rb') as stream:
            for chunk in iter(lambda: stream.read(1024 * 1024), b''):
                digest.update(chunk)
        if digest.hexdigest() != entry.get('sha256'):
            raise ValueError('Runtime snapshot has changed: ' + name)
        libraries.append(path)
    if not libraries or len(set(libraries)) != len(libraries):
        raise ValueError('Runtime snapshot is empty or contains duplicates')
    script = Path(__file__).parent / 'single-app/deploy_macos.py'
    spec = importlib.util.spec_from_file_location('dreamscapes_runtime_deployment', script)
    deployment = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(deployment)
    executable = app / 'Contents/MacOS' / app.stem
    sources = deployment.native_sources(executable, libraries, [root])
    root = root.resolve(strict=True)
    if any(not path.is_relative_to(root) for path in sources.values()):
        raise ValueError('A runtime dependency is outside the selected snapshot')
    deployment.prepare_native(app, libraries, [root])
    # The resolved load commands now point inside the bundle. Remove build-host
    # search paths so a later dynamic lookup cannot silently use an SDK there.
    for binary in [executable] + [app / 'Contents/Frameworks' / name for name in sources]:
        changes = []
        for path in dict.fromkeys(deployment.rpaths(binary)):
            if path.startswith('/') and not Path(path).resolve().is_relative_to(app):
                changes.extend(['-delete_rpath', path])
        if changes:
            deployment.run('install_name_tool', *changes, binary)
    print(f'Embedded {len(sources)} selected macOS runtime libraries', flush=True)


if __name__ == '__main__':
    if len(sys.argv) != 3:
        raise SystemExit('Usage: bundle_native_runtime.py APP RUNTIME_SNAPSHOT')
    bundle(sys.argv[1], sys.argv[2])
