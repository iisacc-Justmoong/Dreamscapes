"""Check independent icon variants and their actual macOS CMake selection."""
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
ICONS = ROOT / "resources/Appicon"
BETA = ICONS / "Beta/generated"
SCRIPT = r"""
set(APPLE TRUE)
set(CMAKE_CURRENT_SOURCE_DIR "${TEST_ROOT}")
function(set_source_files_properties)
endfunction()
function(qt_add_resources)
    set_property(GLOBAL PROPERTY runtime_icon "${ARGN}")
endfunction()
function(target_sources)
    set_property(GLOBAL PROPERTY bundle_icon "${ARGN}")
endfunction()
function(set_target_properties)
endfunction()
include("${TEST_ROOT}/cmake/AppIcons.cmake")
dreamscapes_add_app_icons(probe)
get_property(runtime GLOBAL PROPERTY runtime_icon)
get_property(bundle GLOBAL PROPERTY bundle_icon)
set(expected_runtime "${TEST_EXPECTED}/macos/Dreamscapes.png")
set(expected_bundle "${TEST_EXPECTED}/macos/Dreamscapes.icns")
string(FIND "${runtime}" "${expected_runtime}" runtime_pos)
string(FIND "${bundle}" "${expected_bundle}" bundle_pos)
if(runtime_pos EQUAL -1 OR bundle_pos EQUAL -1)
    message(FATAL_ERROR "Incorrect selected icons: runtime=${runtime}; bundle=${bundle}")
endif()
"""

NATIVE_SCRIPT = r"""
set(CMAKE_CURRENT_SOURCE_DIR "${TEST_ROOT}")
set(CMAKE_CURRENT_BINARY_DIR "${TEST_SCRATCH}")
if(TEST_WINDOWS)
    set(APPLE FALSE)
    set(WIN32 TRUE)
else()
    set(APPLE TRUE)
    set(WIN32 FALSE)
endif()
function(set_source_files_properties)
endfunction()
function(set_target_properties)
endfunction()
function(enable_language)
endfunction()
function(set_property)
endfunction()
function(target_sources)
    set(CAPTURED_TARGET_SOURCES "${ARGN}" CACHE INTERNAL "")
endfunction()
include("${TEST_ROOT}/cmake/AppIcons.cmake")
dreamscapes_add_native_app_icons(probe)
if(TEST_WINDOWS)
    file(READ "${TEST_SCRATCH}/Dreamscapes-icon.rc" generated_rc)
    string(FIND "${generated_rc}" "${TEST_EXPECTED}/windows/Dreamscapes.ico" icon_pos)
else()
    string(FIND "${CAPTURED_TARGET_SOURCES}" "${TEST_EXPECTED}/macos/Dreamscapes.icns" icon_pos)
endif()
if(icon_pos EQUAL -1)
    message(FATAL_ERROR "Native app did not select the requested platform icon")
endif()
"""


class IconVariantTests(unittest.TestCase):
    """Verify that variant selection does not alter the regular brand assets."""

    def assert_selection(self, expected, override):
        """Configure the existing icon function with its default or an override."""
        state = ROOT / "resources/.state"
        state.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="beta-icon-selection-", dir=state) as temp:
            script = Path(temp) / "selection.cmake"
            script.write_text(SCRIPT)
            command = ["cmake", f"-DTEST_ROOT={ROOT.as_posix()}", f"-DTEST_EXPECTED={expected.as_posix()}"]
            if override:
                command.append(f"-DDREAMSCAPES_APP_ICON_DIRECTORY={expected.as_posix()}")
            command += ["-P", str(script)]
            result = subprocess.run(command, cwd=ROOT, text=True, capture_output=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_default_and_beta_resolve_independently(self):
        """The default stays regular while a beta override selects beta assets."""
        self.assert_selection(ICONS / "generated", False)
        self.assert_selection(BETA, True)

    def test_beta_derivatives_record_their_actual_master(self):
        """The beta manifest identifies and hashes the actual supplied master."""
        source = ICONS / "Beta/Dreamscapes-beta-release-0.3.3.png"
        manifest = json.loads((BETA / "manifest.json").read_text())
        self.assertEqual(manifest["source"], source.name)
        self.assertEqual(manifest["source_sha256"], hashlib.sha256(source.read_bytes()).hexdigest())
        released = ICONS / "Beta" / manifest["release_source"]["file"]
        self.assertEqual(hashlib.sha256(released.read_bytes()).hexdigest(), manifest["release_source"]["sha256"])
        self.assertEqual((BETA / "macos/Dreamscapes.icns").read_bytes(), released.read_bytes())
        for name in ("common/Dreamscapes.png", "macos/Dreamscapes.png",
                     "macos/Dreamscapes.icns", "windows/Dreamscapes.ico"):
            self.assertEqual(hashlib.sha256((BETA / name).read_bytes()).hexdigest(),
                             manifest["files"][name]["sha256"])

    def test_native_app_selects_the_beta_icon_on_macos_and_windows(self):
        """Exercise the current native target's platform icon selection."""
        native = (ROOT / "cmake/NativeViewApp.cmake").read_text()
        self.assertTrue("dreamscapes_add_native_app_icons(Dreamscapes)" in native,
                        "The native application must attach its selected platform icon")
        state = ROOT / "resources/.state"
        state.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="native-beta-icons-", dir=state) as temp:
            script = Path(temp) / "native-selection.cmake"
            script.write_text(NATIVE_SCRIPT)
            for windows in (False, True):
                with self.subTest(windows=windows):
                    command = ["cmake", f"-DTEST_ROOT={ROOT.as_posix()}", f"-DTEST_EXPECTED={BETA.as_posix()}",
                               f"-DTEST_SCRATCH={Path(temp).as_posix()}",
                               f"-DDREAMSCAPES_APP_ICON_DIRECTORY={BETA.as_posix()}",
                               f"-DTEST_WINDOWS={'ON' if windows else 'OFF'}",
                               "-P", str(script)]
                    result = subprocess.run(command, cwd=ROOT, text=True, capture_output=True)
                    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()

