"""Guard the native application's source and build against retired QML runtime code."""

from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "App" / "Dreamscapes"
BUILD_RUNTIME = re.compile(
    r"\b(?:qt6?_add_qml_module|lvrs_configure_qml_app)\b|"
    r"\b(?:LVRS::\w+|Qt[56]::(?:Qml|Quick)\w*)\b|"
    r"\bfind_package\s*\(\s*(?:Qt[56](?:Qml|Quick)\w*|LVRS)\b|"
    r"\bfind_package\s*\(\s*Qt[56]\b[^)]*\b(?:Qml|Quick)\w*\b",
    re.I | re.S,
)


class NoQmlRuntime(unittest.TestCase):
    def test_application_sources_have_no_qml_or_quick_runtime(self):
        runtime = re.compile(
            r"\b(?:QQml\w*|QQuick\w*|QSG\w*|QJS\w*|"
            r"qml(?:Register|Engine|Context)\w*|QML_[A-Z_]+)\b|"
            r"[<\"](?:QtQml|QtQuick)(?:/|[>\"])|\.qml\b"
        )
        failures = []
        cpp_suffixes = {".h", ".hpp", ".cpp", ".mm"}
        paths = [path for path in APP.rglob("*")
                 if path.suffix in cpp_suffixes | {".py"} and not path.name.startswith("tst_")]
        paths.extend(path for path in (ROOT / "tests").glob("*")
                     if path.is_file() and path.suffix in cpp_suffixes)
        for path in paths:
            code = path.read_text(encoding="utf-8")
            # Keep quoted literals: QML runtime class names and paths can also
            # be passed to reflective APIs. Only actual comments are ignored.
            tokens = re.compile(r'"(?:\\.|[^"\\])*"|\'(?:(?:\\.)|[^\'\\])*\'|/\*.*?\*/|//[^\n]*', re.S)
            code = tokens.sub(lambda m: "" if m.group().startswith(("//", "/*")) else m.group(), code)
            match = runtime.search(code)
            if match:
                failures.append(f"{path.relative_to(ROOT)}: {match.group()}")
        self.assertEqual(failures, [], "\n" + "\n".join(failures))

    def test_build_configuration_does_not_enable_retired_runtime(self):
        paths = [ROOT / "CMakeLists.txt", *sorted((ROOT / "cmake").glob("Native*.cmake"))]
        failures = [str(p.relative_to(ROOT)) for p in paths if BUILD_RUNTIME.search(p.read_text(encoding="utf-8"))]
        self.assertEqual(failures, [])

    def test_build_guard_recognizes_runtime_entry_points(self):
        for declaration in ("qt6_add_qml_module(app)", "target_link_libraries(app Qt6::QuickControls2)",
                            "find_package(Qt6 REQUIRED COMPONENTS Core Qml)", "find_package(LVRS CONFIG REQUIRED)"):
            with self.subTest(declaration=declaration):
                self.assertIsNotNone(BUILD_RUNTIME.search(declaration))

    def test_view_lookup_accepts_only_current_lvui_paths(self):
        import importlib.util
        spec = importlib.util.spec_from_file_location("dreamscapes_views", APP / "Native/dreamscapes_views.py")
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        catalog = module.ViewCatalog()
        for view in catalog.views():
            self.assertIsNotNone(catalog.find(view["replacement"]))
            self.assertIsNone(catalog.find(view["source"]))


if __name__ == "__main__":
    unittest.main()
