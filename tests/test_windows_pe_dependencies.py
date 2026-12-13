#!/usr/bin/env python3
import unittest

from windows_pe_dependencies import audit_binary, audit_output


class WindowsPEDependenciesTests(unittest.TestCase):
    def test_static_and_delay_imports_are_checked(self):
        output = """
  Image has the following dependencies:

    KERNEL32.dll
    iiSDKCore.dll

  Image has the following delay load dependencies:

    USER32.dll

  Summary
"""
        self.assertEqual(audit_output(output), {"KERNEL32.dll", "iiSDKCore.dll", "USER32.dll"})

    def test_retired_and_qt_libraries_are_rejected_in_either_table(self):
        for name in ("Qt6Core.dll", "libQt5Gui.dll", "Qt.dll", "Qt6.dll", "LVRS.dll", "iiSocialIntegration.dll"):
            for table in ("dependencies", "delay load dependencies"):
                with self.subTest(name=name, table=table):
                    output = f"    KERNEL32.dll\n  Image has the following {table}:\n    {name}\n"
                    with self.assertRaisesRegex(ValueError, "retired|Qt|LVRS"):
                        audit_output(output)

    def test_empty_or_unrecognized_tool_output_is_not_a_pass(self):
        for output in ("", "link: cannot open file", "Summary\n  1000 .text\n"):
            with self.subTest(output=output):
                with self.assertRaisesRegex(ValueError, "no DLL dependencies"):
                    audit_output(output)

    def test_missing_binary_or_tool_cannot_be_reported_as_a_pass(self):
        with self.assertRaisesRegex(ValueError, "binary does not exist"):
            audit_binary("a-nonexistent-dreamscapes-binary.exe", "no-linker.exe")
        with self.assertRaisesRegex(ValueError, "could not inspect"):
            audit_binary(__file__, "a-nonexistent-linker.exe")


if __name__ == "__main__":
    unittest.main()
