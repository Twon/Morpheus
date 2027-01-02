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

"""Convert compile-time trace reports (Clang, GCC Externis, or MSVC /Bt+) into Bencher BMF JSON and normalized profile summaries."""

from __future__ import annotations

import argparse
import json
import os
import posixpath
import re
import sys
from collections import defaultdict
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

SOURCE_EXTENSIONS = frozenset({".cpp", ".cc", ".cxx", ".c", ".mm", ".m", ".c++"})

MSVC_BT_RE = re.compile(
    r"time\([^\r\n]*?(c1xx|c1|c2)\.dll\)=([\d.]+)s\b(?:[^\r\n]*?\[([^\]]+)\])?",
    re.IGNORECASE,
)

CBA_SECTION_RE = re.compile(r"^\*{4}\s+(.+?):\s*$")
CBA_ITEM_RE = re.compile(r"^\s*([\d.]+)\s*(s|ms|us|ns):\s*(.+?)\s*$")


def to_nanoseconds(value: str, unit: str) -> float:
    return float(value) * UNIT_TO_NS[unit]


def normalize_repo_path(raw_path: str, repo_root: Path | None) -> str:
    """Normalize a compiler source path to a forward-slash repo-relative path when possible."""
    cleaned = raw_path.strip().replace("\\", "/")
    cleaned = re.sub(r"/{2,}", "/", cleaned)

    if repo_root is not None:
        root_str = str(repo_root).replace("\\", "/").rstrip("/")
        if cleaned.lower().startswith(root_str.lower() + "/"):
            return cleaned[len(root_str) + 1 :]
        try:
            rel = os.path.relpath(cleaned, root_str).replace("\\", "/")
            if not rel.startswith("../") and rel != "..":
                return rel
        except ValueError:
            pass

    # Strip leading ./ or drive letters if not under repo_root
    cleaned = re.sub(r"^\./", "", cleaned)
    return cleaned


def normalize_clang_trace_tu_path(trace_path: Path, build_dir: Path) -> str:
    """Derive a clean repo-relative TU path from CMake's CMakeFiles/<target>.dir/<rel>.json layout."""
    rel = trace_path.relative_to(build_dir).as_posix()
    # Strip trailing .json
    if rel.endswith(".json"):
        rel = rel[:-5]

    parts = rel.split("/")
    try:
        cm_idx = parts.index("CMakeFiles")
    except ValueError:
        return rel

    prefix_parts = parts[:cm_idx]
    # Skip CMakeFiles/<target>.dir (and optional multi-config subdir like Release/Debug)
    rest = parts[cm_idx + 2 :]
    if rest and rest[0] in ("Debug", "Release", "RelWithDebInfo", "MinSizeRel"):
        rest = rest[1:]
    # CMake replaces ".." with "__" in object subdirectories
    rest = [".." if p == "__" else p for p in rest]

    joined = posixpath.normpath("/".join(prefix_parts + rest))
    return joined.lstrip("/")


def build_bmf(
    parsing_ns: float,
    codegen_ns: float,
    tu_count: int | None = None,
    per_tu: dict[str, dict[str, object]] | None = None,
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

    if per_tu:
        for tu_path in sorted(per_tu):
            tu_total_ns = float(per_tu[tu_path]["total_ns"])
            if tu_total_ns > 0:
                bmf[f"tu/{tu_path}"] = [{"measures": {"latency": {"value": round(tu_total_ns, 2)}}}]

    return bmf


def _parse_clang_build_analyzer_highlights(
    report_text: str, limit: int = 15
) -> dict[str, list[dict[str, object]]]:
    highlights: dict[str, list[dict[str, object]]] = {
        "headers": [],
        "templates": [],
        "functions": [],
    }

    current_bucket: str | None = None
    for line in report_text.splitlines():
        section_match = CBA_SECTION_RE.match(line)
        if section_match:
            title = section_match.group(1).lower()
            if "expensive headers" in title:
                current_bucket = "headers"
            elif "templates that took longest" in title:
                current_bucket = "templates"
            elif "functions that took longest" in title:
                current_bucket = "functions"
            else:
                current_bucket = None
            continue

        if current_bucket is None or len(highlights[current_bucket]) >= limit:
            continue

        item_match = CBA_ITEM_RE.match(line)
        if item_match:
            dur_ns = to_nanoseconds(item_match.group(1), item_match.group(2))
            name = item_match.group(3).strip()
            highlights[current_bucket].append({"name": name, "total_ns": round(dur_ns, 2)})

    return highlights


def _parse_single_clang_trace(trace_path: Path) -> tuple[float, float, float]:
    """Return (frontend_ns, backend_ns, total_ns) from a Clang -ftime-trace .json file."""
    data = json.loads(trace_path.read_text(encoding="utf-8"))
    events = data.get("traceEvents", [])

    total_us = 0.0
    frontend_us = 0.0
    backend_us = 0.0
    execute_compiler_us = 0.0

    for event in events:
        name = event.get("name")
        dur = event.get("dur")
        if dur is None:
            continue
        dur_f = float(dur)
        if name == "Total ExecuteCompiler":
            total_us = max(total_us, dur_f)
        elif name == "Total Frontend":
            frontend_us = max(frontend_us, dur_f)
        elif name == "Total Backend":
            backend_us = max(backend_us, dur_f)
        elif name == "ExecuteCompiler" and event.get("ph") == "X":
            execute_compiler_us += dur_f

    if total_us <= 0.0:
        total_us = execute_compiler_us if execute_compiler_us > 0.0 else (frontend_us + backend_us)
    if frontend_us <= 0.0 and total_us > 0.0:
        frontend_us = max(0.0, total_us - backend_us)

    return frontend_us * 1_000.0, backend_us * 1_000.0, total_us * 1_000.0


def parse_clang_traces(
    report_text: str,
    build_dir: Path | None = None,
    compiler_label: str = "clang",
    build_type: str = "Release",
) -> tuple[dict[str, list[dict[str, object]]], dict[str, object]]:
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

    per_tu: dict[str, dict[str, object]] = {}
    if build_dir is not None and build_dir.is_dir():
        for trace_path in sorted(build_dir.rglob("*.json")):
            parts = trace_path.parts
            if "CMakeFiles" not in parts:
                continue
            if not any(p.endswith(".dir") for p in parts):
                continue
            try:
                fe_ns, be_ns, tot_ns = _parse_single_clang_trace(trace_path)
            except (OSError, ValueError, KeyError):
                continue
            if tot_ns <= 0:
                continue
            tu_key = normalize_clang_trace_tu_path(trace_path, build_dir)
            per_tu[tu_key] = {
                "frontend_ns": round(fe_ns, 2),
                "backend_ns": round(be_ns, 2),
                "total_ns": round(tot_ns, 2),
                "trace_file": trace_path.relative_to(build_dir).as_posix(),
            }

    if tu_count is None and per_tu:
        tu_count = len(per_tu)

    total_ns = parsing_ns + codegen_ns
    bmf = build_bmf(parsing_ns, codegen_ns, tu_count, per_tu)
    profile: dict[str, object] = {
        "compiler": compiler_label,
        "build_type": build_type,
        "totals": {
            "tu_count": tu_count or 0,
            "frontend_ns": round(parsing_ns, 2),
            "backend_ns": round(codegen_ns, 2),
            "total_ns": round(total_ns, 2),
            "avg_per_tu_ns": round(total_ns / tu_count, 2) if tu_count else 0.0,
        },
        "translation_units": per_tu,
        "highlights": _parse_clang_build_analyzer_highlights(report_text),
    }
    return bmf, profile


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


def _parse_single_externis_trace(
    trace_path: Path,
    repo_root: Path | None,
) -> tuple[str, float, float, dict[str, float], dict[str, float], dict[str, float], bool]:
    """Return (tu_name, frontend_ns, backend_ns, header_ns, function_ns, pass_ns, has_compilation)."""
    data = json.loads(trace_path.read_text(encoding="utf-8"))
    events = data.get("traceEvents", [])
    if not events:
        return trace_path.stem, 0.0, 0.0, {}, {}, {}, False

    # Chrome Trace Event Format always encodes `ts` in microseconds (Externis output.cc
    # multiplies nanosecond timestamps by 0.001 even though displayTimeUnit is "ns").
    unit_scale = 1_000.0

    starts_by_uid: dict[object, tuple[str, str, float]] = {}
    tu_intervals: list[tuple[float, float]] = []
    backend_intervals: list[tuple[float, float]] = []
    header_ns: dict[str, float] = defaultdict(float)
    function_ns: dict[str, float] = defaultdict(float)
    pass_ns: dict[str, float] = defaultdict(float)

    min_ts: float | None = None
    max_ts: float | None = None
    detected_tu_name: str | None = None

    def maybe_capture_tu_name(candidate: str) -> None:
        nonlocal detected_tu_name
        if detected_tu_name is not None or not candidate:
            return
        ext = posixpath.splitext(candidate.replace("\\", "/"))[1].lower()
        if ext in SOURCE_EXTENSIONS:
            detected_tu_name = normalize_repo_path(candidate, repo_root)

    def record_span(cat: str, name: str, start_ts: float, end_ts: float) -> None:
        dur = end_ts - start_ts
        if dur <= 0:
            return
        if cat == "TU":
            tu_intervals.append((start_ts, end_ts))
            if name and name != "TU":
                maybe_capture_tu_name(name)
        elif cat in EXTERNIS_BACKEND_CATEGORIES:
            backend_intervals.append((start_ts, end_ts))
            if name:
                pass_ns[name] += dur
        elif cat == "PREPROCESS":
            if name:
                maybe_capture_tu_name(name)
                header_ns[normalize_repo_path(name, repo_root)] += dur
        elif cat == "FUNCTION":
            if name:
                function_ns[name] += dur

    for event in events:
        ts_raw = event.get("ts")
        if ts_raw is None:
            continue
        ts = float(ts_raw) * unit_scale
        min_ts = ts if min_ts is None else min(min_ts, ts)
        max_ts = ts if max_ts is None else max(max_ts, ts)

        ph = event.get("ph")
        cat = str(event.get("cat", ""))
        name = str(event.get("name", ""))
        args = event.get("args") or {}
        uid = args.get("UID")

        if isinstance(args.get("file"), str):
            maybe_capture_tu_name(args["file"])

        if ph == "X" and "dur" in event:
            dur = float(event["dur"]) * unit_scale
            record_span(cat, name, ts, ts + dur)
        elif ph == "B" and uid is not None:
            starts_by_uid[uid] = (cat, name, ts)
        elif ph == "E" and uid is not None and uid in starts_by_uid:
            start_cat, start_name, start_ts = starts_by_uid.pop(uid)
            record_span(start_cat, start_name, start_ts, ts)

    if tu_intervals:
        tu_ns = _merge_intervals(tu_intervals)
    elif min_ts is not None and max_ts is not None:
        tu_ns = max(0.0, max_ts - min_ts)
    else:
        tu_ns = 0.0

    backend_ns = min(tu_ns, _merge_intervals(backend_intervals))
    frontend_ns = max(0.0, tu_ns - backend_ns)
    tu_key = detected_tu_name or trace_path.stem
    has_compilation = bool(backend_intervals or function_ns)
    return tu_key, frontend_ns, backend_ns, header_ns, function_ns, pass_ns, has_compilation


def parse_externis_directory(
    externis_dir: Path,
    repo_root: Path | None = None,
    compiler_label: str = "gcc",
    build_type: str = "Release",
    highlight_limit: int = 15,
) -> tuple[dict[str, list[dict[str, object]]], str, dict[str, object]]:
    trace_files = sorted(externis_dir.glob("*.json"))
    if not trace_files:
        raise ValueError(f"No Externis .json trace files found in '{externis_dir}'.")

    parsed_traces = []
    for trace_file in trace_files:
        parsed = _parse_single_externis_trace(trace_file, repo_root)
        if parsed[1] + parsed[2] > 0:
            parsed_traces.append((trace_file, parsed))

    # CMake C++20 module dependency scanning invokes `g++ -E` with the plugin, emitting
    # preprocessor-only traces with no backend passes or function events. Filter those out
    # whenever real compilation traces are present.
    if any(p[6] for _, p in parsed_traces):
        parsed_traces = [(tf, p) for tf, p in parsed_traces if p[6]]

    total_frontend_ns = 0.0
    total_backend_ns = 0.0
    parsed_count = 0
    per_tu: dict[str, dict[str, object]] = {}

    agg_headers: dict[str, float] = defaultdict(float)
    agg_header_counts: dict[str, int] = defaultdict(int)
    agg_functions: dict[str, float] = defaultdict(float)
    agg_passes: dict[str, float] = defaultdict(float)

    for trace_file, (tu_key, frontend_ns, backend_ns, hdrs, funcs, passes, _) in parsed_traces:
        tu_total = frontend_ns + backend_ns

        total_frontend_ns += frontend_ns
        total_backend_ns += backend_ns
        parsed_count += 1

        # Avoid collisions if two targets compile the same TU path
        unique_key = tu_key
        suffix = 2
        while unique_key in per_tu:
            unique_key = f"{tu_key}#{suffix}"
            suffix += 1

        per_tu[unique_key] = {
            "frontend_ns": round(frontend_ns, 2),
            "backend_ns": round(backend_ns, 2),
            "total_ns": round(tu_total, 2),
            "trace_file": trace_file.name,
        }

        for h, dur in hdrs.items():
            agg_headers[h] += dur
            agg_header_counts[h] += 1
        for f, dur in funcs.items():
            agg_functions[f] += dur
        for p, dur in passes.items():
            agg_passes[p] += dur

    if parsed_count == 0:
        raise ValueError(f"Externis .json trace files in '{externis_dir}' contained no timing events.")

    total_ns = total_frontend_ns + total_backend_ns
    bmf = build_bmf(total_frontend_ns, total_backend_ns, parsed_count, per_tu)

    total_s = total_ns / 1e9
    frontend_s = total_frontend_ns / 1e9
    backend_s = total_backend_ns / 1e9
    avg_ms = (total_ns / parsed_count) / 1e6

    summary = (
        f"Externis trace summary ({parsed_count} translation units):\n"
        f"  Frontend / Remainder:           {frontend_s:.2f} s\n"
        f"  Codegen & Opts (passes >= 1ms): {backend_s:.2f} s\n"
        f"  Total Compile Time:             {total_s:.2f} s\n"
        f"  Average per TU:                 {avg_ms:.1f} ms\n"
    )

    profile: dict[str, object] = {
        "compiler": compiler_label,
        "build_type": build_type,
        "totals": {
            "tu_count": parsed_count,
            "frontend_ns": round(total_frontend_ns, 2),
            "backend_ns": round(total_backend_ns, 2),
            "total_ns": round(total_ns, 2),
            "avg_per_tu_ns": round(total_ns / parsed_count, 2),
        },
        "translation_units": per_tu,
        "highlights": {
            "headers": [
                {"name": name, "total_ns": round(dur, 2), "count": agg_header_counts[name]}
                for name, dur in sorted(agg_headers.items(), key=lambda kv: kv[1], reverse=True)[
                    :highlight_limit
                ]
            ],
            "functions": [
                {"name": name, "total_ns": round(dur, 2)}
                for name, dur in sorted(agg_functions.items(), key=lambda kv: kv[1], reverse=True)[
                    :highlight_limit
                ]
            ],
            "passes": [
                {"name": name, "total_ns": round(dur, 2)}
                for name, dur in sorted(agg_passes.items(), key=lambda kv: kv[1], reverse=True)[
                    :highlight_limit
                ]
            ],
        },
    }
    return bmf, summary, profile


def parse_msvc_bt_log(
    log_text: str,
    repo_root: Path | None = None,
    compiler_label: str = "msvc",
    build_type: str = "Release",
) -> tuple[dict[str, list[dict[str, object]]], str, dict[str, object]]:
    total_frontend_ns = 0.0
    total_backend_ns = 0.0
    frontend_count = 0
    backend_count = 0
    per_tu_accum: dict[str, dict[str, float]] = {}

    for match in MSVC_BT_RE.finditer(log_text):
        dll = match.group(1).lower()
        duration_ns = float(match.group(2)) * 1_000_000_000.0
        raw_source = match.group(3)

        if dll in ("c1xx", "c1"):
            total_frontend_ns += duration_ns
            frontend_count += 1
            bucket = "frontend_ns"
        elif dll == "c2":
            total_backend_ns += duration_ns
            backend_count += 1
            bucket = "backend_ns"
        else:
            continue

        if raw_source:
            tu_key = normalize_repo_path(raw_source, repo_root)
            entry = per_tu_accum.setdefault(tu_key, {"frontend_ns": 0.0, "backend_ns": 0.0})
            entry[bucket] += duration_ns

    tu_count = max(frontend_count, backend_count)
    if tu_count == 0:
        raise ValueError(
            "Could not find any MSVC /Bt+ timing lines (time(...c1xx.dll)=...s / c2.dll) in build log."
        )

    per_tu: dict[str, dict[str, object]] = {}
    for tu_key, entry in per_tu_accum.items():
        fe = entry["frontend_ns"]
        be = entry["backend_ns"]
        per_tu[tu_key] = {
            "frontend_ns": round(fe, 2),
            "backend_ns": round(be, 2),
            "total_ns": round(fe + be, 2),
        }

    total_ns = total_frontend_ns + total_backend_ns
    bmf = build_bmf(total_frontend_ns, total_backend_ns, tu_count, per_tu)
    total_s = total_ns / 1e9
    frontend_s = total_frontend_ns / 1e9
    backend_s = total_backend_ns / 1e9
    avg_ms = (total_ns / tu_count) / 1e6

    summary = (
        f"MSVC /Bt+ trace summary ({tu_count} translation units):\n"
        f"  Parsing / Frontend (c1xx/c1): {frontend_s:.2f} s\n"
        f"  Codegen & Opts (c2):          {backend_s:.2f} s\n"
        f"  Total Compile Time:           {total_s:.2f} s\n"
        f"  Average per TU:               {avg_ms:.1f} ms\n"
    )

    profile: dict[str, object] = {
        "compiler": compiler_label,
        "build_type": build_type,
        "totals": {
            "tu_count": tu_count,
            "frontend_ns": round(total_frontend_ns, 2),
            "backend_ns": round(total_backend_ns, 2),
            "total_ns": round(total_ns, 2),
            "avg_per_tu_ns": round(total_ns / tu_count, 2),
        },
        "translation_units": per_tu,
        "highlights": {},
    }
    return bmf, summary, profile


def parse_cmake_instrumentation_trace(
    trace_path: Path,
    highlight_limit: int = 15,
) -> tuple[dict[str, float], list[dict[str, object]], float | None]:
    """Parse a CMake Instrumentation v1 Google Trace JSON file.

    Returns (phase_ns_by_name, top_link_targets, avg_cpu_load).
    """
    raw = json.loads(trace_path.read_text(encoding="utf-8"))
    events = raw if isinstance(raw, list) else raw.get("traceEvents", [])

    configure_ns = 0.0
    generate_ns = 0.0
    link_ns = 0.0
    wall_build_ns = 0.0
    link_targets: dict[str, float] = defaultdict(float)
    load_samples: list[float] = []

    for event in events:
        if not isinstance(event, dict):
            continue
        dur_us = event.get("dur")
        if dur_us is None:
            continue
        dur_ns = float(dur_us) * 1_000.0
        cat = str(event.get("cat", ""))
        args = event.get("args") or {}

        dyn = args.get("dynamicSystemInformation") or {}
        for load_key in ("beforeCPULoadAverage", "afterCPULoadAverage"):
            val = dyn.get(load_key)
            if isinstance(val, (int, float)) and val >= 0:
                load_samples.append(float(val))

        if cat == "configure":
            configure_ns += dur_ns
        elif cat == "generate":
            generate_ns += dur_ns
        elif cat == "cmakeBuild":
            wall_build_ns += dur_ns
        elif cat == "link":
            link_ns += dur_ns
            target = str(args.get("target") or event.get("name") or "unknown")
            link_targets[target] += dur_ns

    phases: dict[str, float] = {}
    if configure_ns > 0:
        phases["cmake_configure"] = round(configure_ns, 2)
    if generate_ns > 0:
        phases["cmake_generate"] = round(generate_ns, 2)
    if link_ns > 0:
        phases["linking"] = round(link_ns, 2)
    if wall_build_ns > 0:
        phases["wall_build"] = round(wall_build_ns, 2)

    top_links = [
        {"name": name, "total_ns": round(dur, 2)}
        for name, dur in sorted(link_targets.items(), key=lambda kv: kv[1], reverse=True)[
            :highlight_limit
        ]
    ]
    avg_load = round(sum(load_samples) / len(load_samples), 2) if load_samples else None
    return phases, top_links, avg_load


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Convert compile-time trace reports into Bencher Metric Format (BMF) JSON and profile summaries."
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
        "--clang-build-dir",
        type=Path,
        default=None,
        help="CMake build directory containing Clang per-TU .json trace files (used with --input).",
    )
    parser.add_argument(
        "--repo-root",
        type=Path,
        default=None,
        help="Repository root path for normalizing TU and header paths.",
    )
    parser.add_argument(
        "--compiler-label",
        type=str,
        default="",
        help="Human-readable compiler label stored in profile_summary.json (e.g., 'Clang 22').",
    )
    parser.add_argument(
        "--build-type",
        type=str,
        default="Release",
        help="CMake build configuration stored in profile_summary.json.",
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
    parser.add_argument(
        "--cmake-trace",
        type=Path,
        default=None,
        help="Optional path to CMake Instrumentation Google Trace JSON file (trace-*.json).",
    )
    parser.add_argument(
        "--profile-output",
        type=Path,
        default=None,
        help="Optional output path for normalized profile_summary.json (per-TU timings + highlights).",
    )
    args = parser.parse_args(argv)

    summary_text: str | None = None
    if args.externis_dir is not None:
        bmf, summary_text, profile = parse_externis_directory(
            args.externis_dir,
            repo_root=args.repo_root,
            compiler_label=args.compiler_label or "GCC (Externis)",
            build_type=args.build_type,
        )
    elif args.msvc_log is not None:
        log_text = args.msvc_log.read_text(encoding="utf-8", errors="replace")
        bmf, summary_text, profile = parse_msvc_bt_log(
            log_text,
            repo_root=args.repo_root,
            compiler_label=args.compiler_label or "MSVC (/Bt+)",
            build_type=args.build_type,
        )
    elif args.input is not None:
        report_text = args.input.read_text(encoding="utf-8")
        bmf, profile = parse_clang_traces(
            report_text,
            build_dir=args.clang_build_dir,
            compiler_label=args.compiler_label or "Clang",
            build_type=args.build_type,
        )
    else:
        report_text = sys.stdin.read()
        bmf, profile = parse_clang_traces(
            report_text,
            build_dir=args.clang_build_dir,
            compiler_label=args.compiler_label or "Clang",
            build_type=args.build_type,
        )

    if args.cmake_trace is not None and args.cmake_trace.is_file():
        phases, top_links, avg_load = parse_cmake_instrumentation_trace(args.cmake_trace)
        for phase_key, dur_ns in phases.items():
            bmf[f"compile_time/{phase_key}"] = [{"measures": {"latency": {"value": dur_ns}}}]
        build_metrics: dict[str, object] = dict(phases)
        if avg_load is not None:
            build_metrics["avg_cpu_load"] = avg_load
        if build_metrics:
            profile["build_metrics"] = build_metrics
        if top_links:
            highlights = profile.setdefault("highlights", {})
            if isinstance(highlights, dict):
                highlights["links"] = top_links

    serialized = json.dumps(bmf, indent=2) + "\n"
    if args.output is not None:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(serialized, encoding="utf-8")
    else:
        sys.stdout.write(serialized)

    if args.summary_output is not None and summary_text is not None:
        args.summary_output.parent.mkdir(parents=True, exist_ok=True)
        args.summary_output.write_text(summary_text, encoding="utf-8")

    if args.profile_output is not None:
        args.profile_output.parent.mkdir(parents=True, exist_ok=True)
        args.profile_output.write_text(json.dumps(profile, indent=2) + "\n", encoding="utf-8")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
