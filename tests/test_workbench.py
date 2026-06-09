#!/usr/bin/env python3
"""Integration checks for the local visual workbench API."""

from __future__ import annotations

import importlib.util
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
SPEC = importlib.util.spec_from_file_location(
    "compiler_workbench_server", ROOT / "web" / "server.py"
)
assert SPEC and SPEC.loader
SERVER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(SERVER)


def main() -> None:
    valid_source = (ROOT / "tests" / "cases" / "expressions.c").read_text(
        encoding="utf-8"
    )
    valid = SERVER.analyze_source(valid_source)
    assert valid["ok"]
    assert valid["tokens"]
    assert "Program @" in valid["ast"]
    assert valid["symbols"]
    assert "main:" in valid["assembly"]
    assert valid["execution"]["exitCode"] == 0
    assert valid["execution"]["stdout"].splitlines() == ["5", "1", "0", "4.5", "5"]

    invalid_source = (ROOT / "tests" / "cases" / "invalid_semantics.c").read_text(
        encoding="utf-8"
    )
    invalid = SERVER.analyze_source(invalid_source)
    assert not invalid["ok"]
    assert invalid["stats"]["errors"] > 0
    assert invalid["diagnostics"]
    assert invalid["execution"]["status"] == "blocked"

    print("Visual workbench API tests passed.")


if __name__ == "__main__":
    main()
