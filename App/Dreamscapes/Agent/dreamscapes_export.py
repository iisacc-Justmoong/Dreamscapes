"""Explicit-process Python client for Dreamscapes' native export CLI.

The caller supplies the executable, working directory, environment and every
input/output path. This module does not locate an app, acquire credentials,
open documents or retry a potentially partially completed export on its own.
"""

from __future__ import annotations

import json
import math
import os
from pathlib import Path
import subprocess
from typing import Callable, Mapping, Sequence


class ExportError(RuntimeError):
    """A failed export and the paths completed before the failure, if any."""

    def __init__(self, message: str, files: Sequence[str] = ()) -> None:
        super().__init__(message)
        self.files = tuple(files)


class ExportClient:
    """Invoke one native CLI request at a time with caller-owned authority.

    The process runner is injectable for embedding and tests. Calls do not
    mutate the client or retain caller selections; concurrent callers must
    coordinate writes to the same output directory themselves.
    """

    def __init__(self, executable: str | os.PathLike[str], *,
                 working_directory: str | os.PathLike[str],
                 environment: Mapping[str, str], timeout: float | None = None,
                 runner: Callable[..., subprocess.CompletedProcess[str]] = subprocess.run) -> None:
        self._executable = str(Path(executable))
        self._directory = str(Path(working_directory))
        if (not Path(self._executable).is_absolute() or not Path(self._directory).is_absolute() or
                (timeout is not None and (not math.isfinite(timeout) or timeout <= 0))):
            raise ValueError("The executable and working directory must be absolute; an optional timeout must be positive and finite")
        self._environment = dict(environment)
        self._timeout = timeout
        self._runner = runner

    @staticmethod
    def _source(file: str | os.PathLike[str] | None, current_endpoint: str | os.PathLike[str] | None) -> list[str]:
        if (file is None) == (current_endpoint is None):
            raise ValueError("Choose exactly one saved file or current editor endpoint")
        return ["--file", os.fspath(file)] if file is not None else ["--current", os.fspath(current_endpoint)]

    def _run(self, arguments: list[str]) -> dict:
        try:
            completed = self._runner([self._executable, "export", *arguments], cwd=self._directory,
                                     env=dict(self._environment), stdin=subprocess.DEVNULL,
                                     stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                                     encoding="utf-8", timeout=self._timeout, check=False)
        except subprocess.TimeoutExpired as error:
            raise ExportError("Export timed out; files may already have been written") from error
        except OSError as error:
            raise ExportError("Could not start Dreamscapes export") from error
        try:
            result = json.loads(completed.stdout)
        except (TypeError, ValueError) as error:
            raise ExportError("Dreamscapes returned an invalid export response") from error
        if not isinstance(result, dict) or type(result.get("ok")) is not bool:
            raise ExportError("Dreamscapes returned an invalid export response")
        if completed.returncode or not result["ok"]:
            files = result.get("files", [])
            if not isinstance(files, list) or any(not isinstance(path, str) for path in files):
                files = []
            raise ExportError(str(result.get("error", "Dreamscapes export failed")), files)
        return result

    def inspect(self, *, file: str | os.PathLike[str] | None = None,
                current_endpoint: str | os.PathLike[str] | None = None) -> dict:
        """Return canvas IDs and timeline metadata for one explicit source."""
        return self._run(["inspect", *self._source(file, current_endpoint)])

    def export(self, destination: str | os.PathLike[str], media: str,
               canvases: Sequence[tuple[str, int | None]], *,
               file: str | os.PathLike[str] | None = None,
               current_endpoint: str | os.PathLike[str] | None = None,
               profile: str | None = None) -> dict:
        """Export ordered canvases; image frames start at 1 and video uses all frames."""
        if media not in ("image", "video") or not canvases:
            raise ValueError("Choose image or video and at least one canvas")
        arguments = ["write", *self._source(file, current_endpoint),
                     "--destination", os.fspath(destination), "--format", media]
        if profile is not None:
            arguments.extend(("--profile", profile))
        for canvas_id, frame in canvases:
            if not canvas_id or (media == "image" and (type(frame) is not int or frame < 1)) or (media == "video" and frame is not None):
                raise ValueError("Each image needs a positive frame; video must omit frame numbers")
            arguments.extend(("--canvas", canvas_id))
            if frame is not None:
                arguments.extend(("--frame", str(frame)))
        return self._run(arguments)

    def mcp_configuration(self) -> dict:
        """Return a standard stdio MCP launch configuration owned by the caller."""
        return {"command": self._executable, "args": ["export", "mcp"],
                "env": dict(self._environment), "cwd": self._directory}
