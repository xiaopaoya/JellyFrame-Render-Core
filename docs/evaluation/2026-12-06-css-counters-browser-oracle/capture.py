#!/usr/bin/env python3
"""Serve fixture.html over loopback and capture Edge's rendered counter pseudos."""

from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import subprocess
import tempfile
import threading
import time
from datetime import datetime, timezone
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path


HERE = Path(__file__).resolve().parent
FIXTURE = HERE / "fixture.html"
NODE_COLLECTOR = HERE / "capture.cjs"
OUTPUT = HERE / "capture.json"
EDGE_CANDIDATES = (
    Path(r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"),
    Path(r"C:\Program Files\Microsoft\Edge\Application\msedge.exe"),
)


class FixtureHandler(SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=str(HERE), **kwargs)

    def log_message(self, format, *args):
        pass


def find_edge() -> Path:
    for candidate in EDGE_CANDIDATES:
        if candidate.is_file():
            return candidate
    discovered = shutil.which("msedge.exe")
    if discovered:
        return Path(discovered)
    raise FileNotFoundError("Microsoft Edge executable was not found")


def edge_version(edge: Path) -> str:
    version = subprocess.run(
        [str(edge), "--version"], capture_output=True, text=True, timeout=20
    )
    output = (version.stdout + version.stderr).strip()
    if output:
        return output
    return "FileVersion " + subprocess.check_output(
        ["powershell", "-NoProfile", "-Command",
         f"(Get-Item -LiteralPath '{edge}').VersionInfo.ProductVersion"],
        text=True,
    ).strip()


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--output",
        type=Path,
        help="write this repeat capture to a new file instead of only printing it",
    )
    arguments = parser.parse_args()
    output_path = arguments.output.resolve() if arguments.output else None
    if output_path == OUTPUT.resolve():
        parser.error("--output cannot target the frozen capture.json")
    if output_path is not None and output_path.exists():
        parser.error(f"--output already exists: {output_path}")

    edge = find_edge()
    version = edge_version(edge)
    server = ThreadingHTTPServer(("127.0.0.1", 0), FixtureHandler)
    server_thread = threading.Thread(target=server.serve_forever, daemon=True)
    server_thread.start()
    host, port = server.server_address
    url = f"http://{host}:{port}/fixture.html"

    with tempfile.TemporaryDirectory(prefix="counter-oracle-edge-") as profile:
        launch_command = [
            str(edge),
            "--headless=new",
            "--disable-gpu",
            "--no-first-run",
            "--no-default-browser-check",
            "--remote-debugging-port=0",
            f"--user-data-dir={profile}",
            "about:blank",
        ]
        browser = subprocess.Popen(
            launch_command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
        )
        try:
            debug_port = find_debug_port(profile)
            capture_command = ["node", str(NODE_COLLECTOR), str(debug_port), url]
            result = subprocess.run(
                capture_command, capture_output=True, text=True, timeout=45, check=False
            )
            if result.returncode != 0:
                raise RuntimeError(
                    f"CDP collector exited with {result.returncode}: {result.stderr[-2000:]}"
                )
            raw_capture = json.loads(result.stdout)
            before = extract_pseudo_content(raw_capture["beforeSnapshot"])
            after = extract_pseudo_content(raw_capture["afterSnapshot"])
            observation = {
                "resetSetIncrementOrdering": {
                    element_id: before[element_id]
                    for element_id in ("order-first", "order-second", "order-third")
                },
                "nestedScopesAndSiblingPropagation": {
                    element_id: before[element_id]
                    for element_id in (
                        "outside-first", "nested-first", "nested-second", "outside-second"
                    )
                },
                "classMutation": {
                    "classBefore": raw_capture["beforeMutation"]["mutation"]["mutation-first"]["className"],
                    "classAfter": raw_capture["afterMutation"]["mutation"]["mutation-first"]["className"],
                    "before": {
                        element_id: before[element_id]
                        for element_id in ("mutation-first", "mutation-second", "mutation-third")
                    },
                    "after": {
                        element_id: after[element_id]
                        for element_id in ("mutation-first", "mutation-second", "mutation-third")
                    },
                },
            }
        finally:
            if browser.poll() is None:
                browser.terminate()
            try:
                browser.wait(timeout=5)
            except subprocess.TimeoutExpired:
                browser.kill()
                browser.wait(timeout=5)
            server.shutdown()
            server.server_close()
            server_thread.join(timeout=5)

    document = {
        "capturedAtUtc": datetime.now(timezone.utc).isoformat(),
        "edgeExecutable": str(edge),
        "edgeVersion": version,
        "launchCommand": launch_command,
        "captureCommand": capture_command,
        "url": url,
        "httpServerBinding": f"{host}:{port}",
        "httpStatus": 200,
        "fixtureSha256": hashlib.sha256(FIXTURE.read_bytes()).hexdigest(),
        "capture": observation,
    }
    serialized = json.dumps(document, indent=2) + "\n"
    if output_path is not None:
        with output_path.open("x", encoding="utf-8") as output_file:
            output_file.write(serialized)
    print(serialized, end="")


def find_debug_port(profile: str) -> int:
    port_file = Path(profile) / "DevToolsActivePort"
    for _ in range(100):
        if port_file.is_file():
            return int(port_file.read_text(encoding="utf-8").splitlines()[0])
        time.sleep(0.1)
    raise TimeoutError("Edge did not publish a DevToolsActivePort file")


def extract_pseudo_content(snapshot: dict) -> dict[str, str]:
    strings = snapshot["strings"]
    nodes = snapshot["nodes"]
    layout = snapshot["layout"]
    element_ids: dict[int, str] = {}
    for node_index, attributes in enumerate(nodes["attributes"]):
        for offset in range(0, len(attributes), 2):
            if strings[attributes[offset]] == "id":
                element_ids[node_index] = strings[attributes[offset + 1]]
                break

    content: dict[str, str] = {}
    for pseudo_index in nodes["pseudoType"]["index"]:
        pseudo_type = strings[nodes["pseudoType"]["value"][
            nodes["pseudoType"]["index"].index(pseudo_index)
        ]]
        if pseudo_type != "before":
            continue
        owner_index = nodes["parentIndex"][pseudo_index]
        owner_id = element_ids.get(owner_index)
        if owner_id is None:
            continue
        rendered_runs = []
        for layout_index, node_index in enumerate(layout["nodeIndex"]):
            text_index = layout["text"][layout_index]
            if node_index == pseudo_index and text_index >= 0:
                rendered_runs.append(strings[text_index])
        content[owner_id] = "".join(rendered_runs)
    return content


if __name__ == "__main__":
    main()
