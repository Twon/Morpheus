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

"""Convert compile-time trace reports (ClangBuildAnalyzer, GCC Externis, or MSVC /Bt+) into Bencher Metric Format (BMF) JSON."""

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

EXTERNIS_BACKEND_CATEGORIES = frozenset(
    {"GIMPLE_PASS", "RTL_PASS", "SIMPLE_IPA_PASS", "IPA_PASS", "IPA_PAS"}
)

MSVC_BT_RE = re.compile(r"time\([^\r\n]*?(c1xx|c1|c2)\.dll\)=([\d.]+)s\b", re.IGNORECASE)


def to_nanoseconds(value: str, unit: str) -> float:
    return float(value) * UNIT_TO_NS[unit]


def build_bmf(
    parsing_ns: float,
    codegen_ns: float,
    tu_count: int | None = None,
) -> dict[str, list[dict[str, object]]]:
    total_ns = parsing_ns + codegen_ns

    bmf: dict[str, list[dict[str, object]]] = {
        "compile_time/total": [{"measures": {"latency": {"value": round(total_ns, 2)}}}],
        "compile_time/parsing_frontend": [{"measures": {"latency": {"value": round(parsing_ns, 2)}}}],
        "compile_time/codegen_backend": [{"measures": {"latency": {"value": round(codegen_ns, 2)}}}],
    }

    if tu_count is not None and tu_count > 0:
        avg_ns = total_ns / tu_count
        bmf["compile_time/avg_per_tu"] = [{"measures": {"latency": {"value": round(avg_ns, 2)}}}]

    return bmf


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

    compilation_match = COMPILATION_RE.search(report_text)
    tu_count = int(compilation_match.group(1)) if compilation_match else None

    return build_bmf(parsing_ns, codegen_ns, tu_count)


def _merge_intervals(intervals: list[tuple[float, float]]) -> float:
    if not intervals:
        return 0.0
    sorted_intervals = sorted(intervals)
    total = 0.0
    cur_start, cur_end = sorted_intervals[0]
    for start, end in sorted_intervals[1:]:
        if start <= cur_end:
            if end > cur_end:
                cur_end = end
        else:
            total += cur_end - cur_start
            cur_start, cur_end = start, end
    total += cur_end - cur_start
    return total


def _parse_single_externis_trace(trace_path: Path) -> tuple[float, float]:
    """Return (parsing_ns, codegen_ns) for a single Externis JSON trace file."""
    data = json.loads(trace_path.read_text(encoding="utf-8"))
    events = data.get("traceEvents", [])
    if not events:
        return 0.0, 0.0

    # Chrome Trace Event Format always encodes `ts` in microseconds (Externis output.cc
    # multiplies nanosecond timestamps by 0.001 even though displayTimeUnit is "ns").
    unit_scale = 1_000.0

    starts_by_uid: dict[object, tuple[str, float]] = {}
    tu_intervals: list[tuple[float, float]] = []
    backend_intervals: list[tuple[float, float]] = []
    min_ts: float | None = None
    max_ts: float | None = None

    for event in events:
        ts_raw = event.get("ts")
        if ts_raw is None:
            continue
        ts = float(ts_raw) * unit_scale
        min_ts = ts if min_ts is None else min(min_ts, ts)
        max_ts = ts if max_ts is None else max(max_ts, ts)

        ph = event.get("ph")
        cat = str(event.get("cat", ""))
        args = event.get("args") or {}
        uid = args.get("UID")

        if ph == "X" and "dur" in event:
            dur = float(event["dur"]) * unit_scale
            if dur > 0:
                if cat == "TU":
                    tu_intervals.append((ts, ts + dur))
                elif cat in EXTERNIS_BACKEND_CATEGORIES:
                    backend_intervals.append((ts, ts + dur))
        elif ph == "B" and uid is not None:
            starts_by_uid[uid] = (cat, ts)
        elif ph == "E" and uid is not None and uid in starts_by_uid:
            start_cat, start_ts = starts_by_uid.pop(uid)
            if ts > start_ts:
                if start_cat == "TU":
                    tu_intervals.append((start_ts, ts))
                elif start_cat in EXTERNIS_BACKEND_CATEGORIES:
                    backend_intervals.append((start_ts, ts))

    if tu_intervals:
        tu_ns = _merge_intervals(tu_intervals)
    elif min_ts is not None and max_ts is not None:
        tu_ns = max(0.0, max_ts - min_ts)
    else:
        tu_ns = 0.0

    backend_ns = min(tu_ns, _merge_intervals(backend_intervals))
    frontend_ns = max(0.0, tu_ns - backend_ns)
    return frontend_ns, backend_ns


def parse_externis_directory(externis_dir: Path) -> tuple[dict[str, list[dict[str, object]]], str]:
    trace_files = sorted(externis_dir.glob("*.json"))
    if not trace_files:
        raise ValueError(f"No Externis .json trace files found in '{externis_dir}'.")

    total_frontend_ns = 0.0
    total_backend_ns = 0.0
    parsed_count = 0

    for trace_file in trace_files:
        frontend_ns, backend_ns = _parse_single_externis_trace(trace_file)
        if frontend_ns + backend_ns > 0:
            total_frontend_ns += frontend_ns
            total_backend_ns += backend_ns
            parsed_count += 1

    if parsed_count == 0:
        raise ValueError(f"Externis .json trace files in '{externis_dir}' contained no timing events.")

    bmf = build_bmf(total_frontend_ns, total_backend_ns, parsed_count)
    total_s = (total_frontend_ns + total_backend_ns) / 1e9
    frontend_s = total_frontend_ns / 1e9
    backend_s = total_backend_ns / 1e9
    avg_ms = ((total_frontend_ns + total_backend_ns) / parsed_count) / 1e6

    summary = (
        f"Externis trace summary ({parsed_count} translation units):\n"
        f"  Frontend / Remainder:           {frontend_s:.2f} s\n"
        f"  Codegen & Opts (passes >= 1ms): {backend_s:.2f} s\n"
        f"  Total Compile Time:             {total_s:.2f} s\n"
        f"  Average per TU:                 {avg_ms:.1f} ms\n"
    )
    return bmf, summary


def parse_msvc_bt_log(log_text: str) -> tuple[dict[str, list[dict[str, object]]], str]:
    total_frontend_ns = 0.0
    total_backend_ns = 0.0
    frontend_count = 0
    backend_count = 0

    for match in MSVC_BT_RE.finditer(log_text):
        dll = match.group(1).lower()
        duration_ns = float(match.group(2)) * 1_000_000_000.0
        if dll in ("c1xx", "c1"):
            total_frontend_ns += duration_ns
            frontend_count += 1
        elif dll == "c2":
            total_backend_ns += duration_ns
            backend_count += 1

    tu_count = max(frontend_count, backend_count)
    if tu_count == 0:
        raise ValueError(
            "Could not find any MSVC /Bt+ timing lines (time(...c1xx.dll)=...s / c2.dll) in build log."
        )

    bmf = build_bmf(total_frontend_ns, total_backend_ns, tu_count)
    total_s = (total_frontend_ns + total_backend_ns) / 1e9
    frontend_s = total_frontend_ns / 1e9
    backend_s = total_backend_ns / 1e9
    avg_ms = ((total_frontend_ns + total_backend_ns) / tu_count) / 1e6

    summary = (
        f"MSVC /Bt+ trace summary ({tu_count} translation units):\n"
        f"  Parsing / Frontend (c1xx/c1): {frontend_s:.2f} s\n"
        f"  Codegen & Opts (c2):          {backend_s:.2f} s\n"
        f"  Total Compile Time:           {total_s:.2f} s\n"
        f"  Average per TU:               {avg_ms:.1f} ms\n"
    )
    return bmf, summary


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Convert compile-time trace reports into Bencher Metric Format (BMF) JSON."
    )
    source_group = parser.add_mutually_exclusive_group()
    source_group.add_argument(
        "--input",
        type=Path,
        default=None,
        help="Path to ClangBuildAnalyzer text report (defaults to stdin when no other source flag is set).",
    )
    source_group.add_argument(
        "--externis-dir",
        type=Path,
        default=None,
        help="Directory containing GCC Externis .json trace files.",
    )
    source_group.add_argument(
        "--msvc-log",
        type=Path,
        default=None,
        help="Path to MSVC build log containing /Bt+ timing output.",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=None,
        help="Optional output path for BMF JSON (defaults to stdout).",
    )
    parser.add_argument(
        "--summary-output",
        type=Path,
        default=None,
        help="Optional path to write a human-readable summary report (supported with --externis-dir and --msvc-log).",
    )
    args = parser.parse_args(argv)

    summary_text: str | None = None
    if args.externis_dir is not None:
        bmf, summary_text = parse_externis_directory(args.externis_dir)
    elif args.msvc_log is not None:
        log_text = args.msvc_log.read_text(encoding="utf-8", errors="replace")
        bmf, summary_text = parse_msvc_bt_log(log_text)
    elif args.input is not None:
        report_text = args.input.read_text(encoding="utf-8")
        bmf = parse_clang_build_analyzer_report(report_text)
    else:
        report_text = sys.stdin.read()
        bmf = parse_clang_build_analyzer_report(report_text)

    serialized = json.dumps(bmf, indent=2) + "\n"

    if args.output is not None:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(serialized, encoding="utf-8")
    else:
        sys.stdout.write(serialized)

    if args.summary_output is not None and summary_text is not None:
        args.summary_output.parent.mkdir(parents=True, exist_ok=True)
        args.summary_output.write_text(summary_text, encoding="utf-8")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
