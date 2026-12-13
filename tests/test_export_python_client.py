"""Verify the Python client without starting the Dreamscapes application."""
import importlib.util
import json
from pathlib import Path
import subprocess
import sys

spec = importlib.util.spec_from_file_location("dreamscapes_export", Path(sys.argv[1]))
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
calls = []


def success(arguments, **options):
    calls.append((arguments, options))
    return subprocess.CompletedProcess(arguments, 0, json.dumps({"ok": True, "files": ["/out/01-둘.png"]}), "")


client = module.ExportClient("/app/Dreamscapes", working_directory="/work",
                             environment={"DREAMSCAPES_EXPORT_AGENT_TOKEN": "secret"}, runner=success)
result = client.export("/out", "image", [("둘", 2), ("첫째", 1)], file="/work/그림.iisc", profile="instagram")
assert result["files"] == ["/out/01-둘.png"]
assert calls[-1][0] == ["/app/Dreamscapes", "export", "write", "--file", "/work/그림.iisc",
                         "--destination", "/out", "--format", "image", "--profile", "instagram",
                         "--canvas", "둘", "--frame", "2", "--canvas", "첫째", "--frame", "1"]
assert calls[-1][1]["cwd"] == "/work" and calls[-1][1]["env"] == {"DREAMSCAPES_EXPORT_AGENT_TOKEN": "secret"}
assert calls[-1][1]["timeout"] is None
client.inspect(current_endpoint="/work/agent.sock")
assert calls[-1][0][-2:] == ["--current", "/work/agent.sock"]
client.export("/out", "video", [("둘", None)], current_endpoint="/work/agent.sock")
assert "--frame" not in calls[-1][0]
assert client.mcp_configuration()["args"] == ["export", "mcp"]
timed = module.ExportClient("/app/Dreamscapes", working_directory="/work", environment={}, timeout=5, runner=success)
timed.inspect(file="/work/a.iisc")
assert calls[-1][1]["timeout"] == 5
for invalid in (0, -1, float("nan"), float("inf")):
    try:
        module.ExportClient("/app/Dreamscapes", working_directory="/work", environment={}, timeout=invalid)
    except ValueError:
        pass
    else:
        raise AssertionError("An invalid explicit timeout was accepted")

try:
    client.export("/out", "image", [("둘", None)], file="/work/a.iisc")
except ValueError:
    pass
else:
    raise AssertionError("An image without its explicit frame was accepted")


def partial(arguments, **options):
    return subprocess.CompletedProcess(arguments, 1, json.dumps({"ok": False, "error": "exists", "files": ["/out/01.png"]}), "")


client = module.ExportClient("/app/Dreamscapes", working_directory="/work", environment={}, runner=partial)
try:
    client.export("/out", "image", [("a", 1)], file="/work/a.iisc")
except module.ExportError as error:
    assert str(error) == "exists" and error.files == ("/out/01.png",)
else:
    raise AssertionError("A partial failure was reported as success")


def timeout(arguments, **options):
    raise subprocess.TimeoutExpired(arguments, 1)


client = module.ExportClient("/app/Dreamscapes", working_directory="/work", environment={}, runner=timeout)
try:
    client.inspect(file="/work/a.iisc")
except module.ExportError as error:
    assert "may already have been written" in str(error)
else:
    raise AssertionError("A timeout was hidden")
