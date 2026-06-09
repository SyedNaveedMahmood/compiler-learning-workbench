#!/usr/bin/env python3
"""Local server for the compiler learning workbench."""

from __future__ import annotations

import argparse
import json
import mimetypes
import subprocess
import tempfile
import time
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import unquote, urlparse


ROOT = Path(__file__).resolve().parent.parent
STATIC_ROOT = Path(__file__).resolve().parent / "static"
COMPILER = ROOT / "compiler"
MAX_SOURCE_BYTES = 256 * 1024

EXAMPLES = {
    "language-features": {
        "title": "Language tour",
        "description": "Functions, arrays, loops, switch, and character output.",
        "path": ROOT / "examples" / "language_features.c",
    },
    "expressions": {
        "title": "Expressions and types",
        "description": "Operator precedence, type promotion, and for-loop scope.",
        "path": ROOT / "tests" / "cases" / "expressions.c",
    },
    "control-flow": {
        "title": "Control flow",
        "description": "Nested conditionals, break, continue, and floating point.",
        "path": ROOT / "tests" / "cases" / "control_flow.c",
    },
    "semantic-errors": {
        "title": "Semantic errors",
        "description": "A broken program designed for diagnostic exploration.",
        "path": ROOT / "tests" / "cases" / "invalid_semantics.c",
    },
}


def run_command(arguments: list[str], timeout: float) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        arguments,
        cwd=ROOT,
        text=True,
        capture_output=True,
        timeout=timeout,
        check=False,
    )


def analyze_source(source: str) -> dict:
    started = time.perf_counter()
    with tempfile.TemporaryDirectory(prefix="compiler-lab-") as directory:
        workspace = Path(directory)
        source_path = workspace / "program.c"
        source_path.write_text(source, encoding="utf-8")

        inspect_started = time.perf_counter()
        try:
            inspection = run_command(
                [str(COMPILER), "--inspect-json", str(source_path)],
                timeout=5,
            )
        except subprocess.TimeoutExpired:
            return {
                "ok": False,
                "fatal": "Compiler inspection exceeded the five-second limit.",
            }

        inspect_ms = round((time.perf_counter() - inspect_started) * 1000, 2)
        try:
            result = json.loads(inspection.stdout)
        except json.JSONDecodeError:
            return {
                "ok": False,
                "fatal": "The compiler returned malformed inspection data.",
                "details": inspection.stderr or inspection.stdout,
            }

        result["assembly"] = ""
        result["execution"] = {
            "status": "blocked",
            "exitCode": None,
            "stdout": "",
            "stderr": "",
            "timedOut": False,
        }
        result["timings"] = {
            "inspectionMs": inspect_ms,
            "backendMs": 0,
            "executionMs": 0,
            "totalMs": 0,
        }

        if result.get("ok"):
            backend_started = time.perf_counter()
            assembly_path = workspace / "program.s"
            try:
                assembly = run_command(
                    [
                        str(COMPILER),
                        "-S",
                        "-o",
                        str(assembly_path),
                        str(source_path),
                    ],
                    timeout=8,
                )
            except subprocess.TimeoutExpired:
                assembly = None

            executable = workspace / "program"
            try:
                native = run_command(
                    [
                        str(COMPILER),
                        "-o",
                        str(executable),
                        str(source_path),
                    ],
                    timeout=8,
                )
            except subprocess.TimeoutExpired:
                native = None

            result["timings"]["backendMs"] = round(
                (time.perf_counter() - backend_started) * 1000, 2
            )

            if assembly and assembly.returncode == 0 and assembly_path.exists():
                result["assembly"] = assembly_path.read_text(
                    encoding="utf-8", errors="replace"
                )
            elif assembly is None:
                result["backendError"] = "Assembly generation timed out."
            else:
                result["backendError"] = assembly.stderr

            if native and native.returncode == 0 and executable.exists():
                execution_started = time.perf_counter()
                try:
                    process = run_command([str(executable)], timeout=2)
                    result["execution"] = {
                        "status": "completed",
                        "exitCode": process.returncode,
                        "stdout": process.stdout,
                        "stderr": process.stderr,
                        "timedOut": False,
                    }
                except subprocess.TimeoutExpired as timeout:
                    result["execution"] = {
                        "status": "timed-out",
                        "exitCode": None,
                        "stdout": timeout.stdout or "",
                        "stderr": timeout.stderr or "",
                        "timedOut": True,
                    }
                result["timings"]["executionMs"] = round(
                    (time.perf_counter() - execution_started) * 1000, 2
                )
            elif native is None:
                result["execution"]["stderr"] = "Native compilation timed out."
            else:
                result["execution"]["stderr"] = native.stderr

        result["timings"]["totalMs"] = round(
            (time.perf_counter() - started) * 1000, 2
        )
        return result


class WorkbenchHandler(BaseHTTPRequestHandler):
    server_version = "CompilerWorkbench/1.0"

    def send_json(self, payload: object, status: HTTPStatus = HTTPStatus.OK) -> None:
        body = json.dumps(payload).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self) -> None:
        path = urlparse(self.path).path
        if path == "/api/health":
            self.send_json({"ok": True, "compiler": COMPILER.exists()})
            return
        if path == "/api/examples":
            examples = []
            for example_id, metadata in EXAMPLES.items():
                examples.append(
                    {
                        "id": example_id,
                        "title": metadata["title"],
                        "description": metadata["description"],
                        "source": metadata["path"].read_text(encoding="utf-8"),
                    }
                )
            self.send_json({"examples": examples})
            return
        self.serve_static(path)

    def do_POST(self) -> None:
        if urlparse(self.path).path != "/api/analyze":
            self.send_json({"error": "Not found"}, HTTPStatus.NOT_FOUND)
            return
        try:
            length = int(self.headers.get("Content-Length", "0"))
        except ValueError:
            length = 0
        if length <= 0 or length > MAX_SOURCE_BYTES:
            self.send_json(
                {"error": "Source must be between 1 byte and 256 KiB."},
                HTTPStatus.BAD_REQUEST,
            )
            return
        try:
            request = json.loads(self.rfile.read(length))
        except (UnicodeDecodeError, json.JSONDecodeError):
            self.send_json({"error": "Invalid JSON request."}, HTTPStatus.BAD_REQUEST)
            return
        source = request.get("source")
        if not isinstance(source, str) or not source.strip():
            self.send_json(
                {"error": "A non-empty source string is required."},
                HTTPStatus.BAD_REQUEST,
            )
            return
        self.send_json(analyze_source(source))

    def serve_static(self, request_path: str) -> None:
        relative = "index.html" if request_path == "/" else unquote(request_path[1:])
        candidate = (STATIC_ROOT / relative).resolve()
        try:
            candidate.relative_to(STATIC_ROOT.resolve())
        except ValueError:
            self.send_error(HTTPStatus.FORBIDDEN)
            return
        if not candidate.is_file():
            self.send_error(HTTPStatus.NOT_FOUND)
            return
        body = candidate.read_bytes()
        content_type, _ = mimetypes.guess_type(candidate.name)
        self.send_response(HTTPStatus.OK)
        self.send_header(
            "Content-Type", (content_type or "application/octet-stream") + "; charset=utf-8"
        )
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-cache")
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, message: str, *args: object) -> None:
        print(f"[workbench] {self.address_string()} - {message % args}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8000)
    args = parser.parse_args()

    if not COMPILER.exists():
        subprocess.run(["make", "compiler"], cwd=ROOT, check=True)

    server = ThreadingHTTPServer((args.host, args.port), WorkbenchHandler)
    print(f"Compiler workbench: http://{args.host}:{args.port}")
    print("Press Ctrl+C to stop.")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nStopping compiler workbench.")
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
