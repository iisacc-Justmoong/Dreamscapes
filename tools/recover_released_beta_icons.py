"""Derive beta icons from the published 0.3.3 macOS icon, not an invented master."""
import hashlib
import json
from pathlib import Path

from PIL import Image
from generate_app_icons import generate

ROOT = Path(__file__).resolve().parents[1]
BETA = ROOT / "resources/Appicon/Beta"
RELEASED = BETA / "Dreamscapes-beta-release-0.3.3.icns"
EXPECTED_SHA256 = "533b06dca7010556bd436975684048d3a41b0abed4e9e1f816b6cedd3f18af5f"


def main():
    data = RELEASED.read_bytes()
    if hashlib.sha256(data).hexdigest() != EXPECTED_SHA256:
        raise ValueError("The released beta icon does not match the verified 0.3.3 app image")
    with Image.open(RELEASED) as icon:
        image = icon.convert("RGBA")
        source = BETA / "Dreamscapes-beta-release-0.3.3.png"
        image.save(source, format="PNG", optimize=True)
        output = BETA / "generated"
        manifest = generate(source, output)
        # Retain the byte-identical published macOS icon and derive the Windows
        # frames directly from its decoded image without adding a second mask.
        (output / "macos/Dreamscapes.icns").write_bytes(data)
        mac = icon.icns.getimage((512, 512, 1)).convert("RGBA")
        mac.save(output / "macos/Dreamscapes.png", format="PNG", optimize=True)
        image.save(output / "windows/Dreamscapes.ico", format="ICO",
                   sizes=[(size, size) for size in (16, 20, 24, 32, 40, 48, 64, 96, 128, 256)])
    for name in ("macos/Dreamscapes.icns", "macos/Dreamscapes.png", "windows/Dreamscapes.ico"):
        manifest["files"][name]["sha256"] = hashlib.sha256((output / name).read_bytes()).hexdigest()
    manifest["release_source"] = {"file": RELEASED.name, "sha256": EXPECTED_SHA256,
                                  "app_image_sha256": "f4856c8fb83dcf61b032f0454a92525c07846acb5c1b56886ac1eb9b57fa8892"}
    (output / "manifest.json").write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    print("Restored beta icons from verified Dreamscapes 0.3.3 release")


if __name__ == "__main__":
    main()
