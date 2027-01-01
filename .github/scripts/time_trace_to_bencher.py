#!/usr/bin/env python3
#
# Copyright 2026 Antony Peacock
#
# Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
# documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
# rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
# persons to whom the Software is furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in all copies or substantial portions of the
# Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
# WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
# COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
# OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
#

"""Convert a ClangBuildAnalyzer --analyze text report into Bencher Metric Format (BMF) JSON."""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

UNIT_TO_NS = {
    "s": 1_000_000_000.0,
    "ms": 1_000_000.0,
    "us": 1_000.0,
    "ns": 1.0,
}

COMPILATION_RE = re.compile(r"Compilation\s*\((\d+)\s+times?\):")
PARSING_RE = re.compile(r"Parsing\s*\(frontend\):\s*([\d.]+)\s*(s|ms|us|ns)\b")
CODEGEN_RE = re.compile(r"Codegen\s*&\s*opts\s*\(backend\):\s*([\d.]+)\s*(s|ms|us|ns)\b")


def to_nanoseconds(value: str, unit: str) -> float:
    return float(value) * UNIT_TO_NS[unit]


def parse_clang_build_analyzer_report(report_text: str) -> dict[str, list[dict[str, object]]]:
    parsing_match = PARSING_RE.search(report_text)
    codegen_match = CODEGEN_RE.search(report_text)

    if not parsing_match or not codegen_match:
        raise ValueError(
            "Could not find 'Parsing (frontend)' and 'Codegen & opts (backend)' "
            "entries in ClangBuildAnalyzer report."
        )

    parsing_ns = to_nanoseconds(parsing_match.group(1), parsing_match.group(2))
    codegen_ns = to_nanoseconds(codegen_match.group(1), codegen_match.group(2))
    total_ns = parsing_ns + codegen_ns

    bmf: dict[str, list[dict[str, object]]] = {
        "compile_time/total": [{"measures": {"latency": {"value": round(total_ns, 2)}}}],
        "compile_time/parsing_frontend": [{"measures": {"latency": {"value": round(parsing_ns, 2)}}}],
        "compile_time/codegen_backend": [{"measures": {"latency": {"value": round(codegen_ns, 2)}}}],
    }

    compilation_match = COMPILATION_RE.search(report_text)
    if compilation_match:
        tu_count = int(compilation_match.group(1))
        if tu_count > 0:
            avg_ns = total_ns / tu_count
            bmf["compile_time/avg_per_tu"] = [{"measures": {"latency": {"value": round(avg_ns, 2)}}}]

    return bmf


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Convert ClangBuildAnalyzer --analyze output into Bencher Metric Format (BMF) JSON."
    )
    parser.add_argument(
        "--input",
        type=Path,
        default=None,
        help="Path to ClangBuildAnalyzer text report (defaults to stdin).",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=None,
        help="Optional output path for BMF JSON (defaults to stdout).",
    )
    args = parser.parse_args(argv)

    if args.input is not None:
        report_text = args.input.read_text(encoding="utf-8")
    else:
        report_text = sys.stdin.read()

    bmf = parse_clang_build_analyzer_report(report_text)
    serialized = json.dumps(bmf, indent=2) + "\n"

    if args.output is not None:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(serialized, encoding="utf-8")
    else:
        sys.stdout.write(serialized)

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
