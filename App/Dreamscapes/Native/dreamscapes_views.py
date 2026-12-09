"""Python access to the Dreamscapes native view inventory, not product services."""
import json
from copy import deepcopy
from pathlib import Path


class ViewCatalog:
    def __init__(self, manifest=None):
        path = Path(manifest) if manifest else Path(__file__).resolve().parents[3] / "resources/migration/view-manifest.json"
        data = json.loads(path.read_text(encoding="utf-8"))
        self._views = tuple(data["views"])

    def views(self):
        return tuple(dict(view) for view in self._views)

    def find(self, path):
        return next((dict(view) for view in self._views if path == view["replacement"]), None)


class RemakeViewCatalog:
    """Read the Figma design inventory; entries do not imply implemented views."""

    def __init__(self, manifest=None):
        path = (Path(manifest) if manifest else
                Path(__file__).resolve().parents[3] / "resources/design/remake/figma-inventory.json")
        data = json.loads(path.read_text(encoding="utf-8"))
        self._views = tuple(data["views"]) + tuple(data["related_redesign_views"])
        self._by_id = {view["id"]: view for view in self._views}

    def views(self):
        """Return independent copies of all recorded design frames."""
        return tuple(deepcopy(view) for view in self._views)

    def find(self, node_id):
        """Return an independent copy of one Figma frame or None."""
        view = self._by_id.get(node_id)
        return deepcopy(view) if view is not None else None
