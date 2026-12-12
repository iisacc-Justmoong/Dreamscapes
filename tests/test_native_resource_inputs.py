"""Validate the actual inputs embedded by the native application."""
from pathlib import Path
import json
import unittest
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]


class NativeResourceInputs(unittest.TestCase):
    def test_canvas_catalogue_matches_authored_data(self):
        actual = (ROOT / "resources/native/canvas-presets.json").read_bytes()
        authored = (ROOT / "App/Dreamscapes/Views/Home/Data/canvas-presets.json").read_bytes()
        self.assertEqual(actual, authored)
        catalogue = json.loads(actual)
        self.assertEqual(len(catalogue["categories"]), 14)

    def test_queue_indicator_is_the_ready_indicator(self):
        root = ET.parse(ROOT / "resources/design/Home/queue-ready.svg").getroot()
        self.assertEqual(root.attrib["viewBox"], "0 0 6 6")
        circle = root.find("{http://www.w3.org/2000/svg}circle")
        self.assertIsNotNone(circle)
        self.assertEqual(circle.attrib["id"], "Queue / Ready indicator")

    def test_preferences_catalogue_has_unique_categories(self):
        lines = (ROOT / "resources/native/preferences-categories.txt").read_text(encoding="utf-8").splitlines()
        entries = [line.split("|", 1) for line in lines]
        self.assertTrue(all(len(entry) == 2 and all(entry) for entry in entries))
        identifiers = [entry[0] for entry in entries]
        self.assertEqual(len(identifiers), len(set(identifiers)))
        self.assertTrue({"Account", "General", "Integration", "About"}.issubset(identifiers))


if __name__ == "__main__":
    unittest.main()
