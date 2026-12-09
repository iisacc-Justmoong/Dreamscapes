#!/usr/bin/env python3
"""The design inventory is a source snapshot, not a claim of implemented views."""
import json
import importlib.util
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


class RemakeFigmaInventory(unittest.TestCase):
    def test_identifiers_pages_and_annotations_are_preserved(self):
        data = json.loads((ROOT / "resources/design/remake/figma-inventory.json").read_text(encoding="utf-8"))
        views = data["views"]
        related = data["related_redesign_views"]
        self.assertEqual(data["source"]["file_key"], "bn8O4AHKr1X9DWnhR1TgEy")
        self.assertGreaterEqual(len(views), 587)
        self.assertGreaterEqual(len(related), 11)
        self.assertEqual(len({view["id"] for view in views + related}), len(views) + len(related))
        self.assertEqual({view["page"] for view in views}, {
            "Home", "Image", "Video", "Editor", "Storage (Society mirror)", "Publish", "Account", "Preference"})
        self.assertTrue(all(re.search(r"remake|redesign|리메이크|리디자인", view["name"], re.I) for view in views))
        self.assertTrue(all(view["width"] > 0 and view["height"] > 0 for view in views + related))
        self.assertTrue(all(isinstance(view["annotations"], list) for view in views + related))
        self.assertIn("1831:4229", {view["id"] for view in related})

    def test_python_catalog_reads_the_same_snapshot_without_exposing_internal_lists(self):
        path = ROOT / "App/Dreamscapes/Native/dreamscapes_views.py"
        spec = importlib.util.spec_from_file_location("dreamscapes_views", path)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        catalog = module.RemakeViewCatalog(ROOT / "resources/design/remake/figma-inventory.json")
        entry = catalog.find("1831:4229")
        self.assertEqual(entry["name"], "01 · Open document")
        self.assertIsNone(catalog.find("not-a-figma-node"))
        entry["annotations"].clear()
        self.assertTrue(catalog.find("1831:4229")["annotations"])
        self.assertGreaterEqual(len(catalog.views()), 598)


if __name__ == "__main__":
    unittest.main()
