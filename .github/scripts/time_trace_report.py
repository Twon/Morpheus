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

"""Generate a unified Markdown compile-time breakdown and PR diff report across Clang, GCC, and MSVC."""

from __future__ import annotations

import argparse
import json
import statistics
import sys
from pathlib import Path
from urllib.parse import quote

STICKY_MARKER = "<!-- morpheus-time-trace-report -->"


def fmt_duration(ns: float) -> str:
    abs_ns = abs(ns)
    if abs_ns >= 1e9:
        return f"{ns / 1e9:.2f} s"
    if abs_ns >= 1e6:
        return f"{ns / 1e6:.0f} ms"
    return f"{ns / 1e3:.0f} us"


def fmt_delta(cur_ns: float, base_ns: float) -> str:
    diff = cur_ns - base_ns
    sign = "+" if diff >= 0 else ""
    pct = (diff / base_ns * 100.0) if base_ns > 0 else 0.0
    if abs(diff) < 1e6:
        return "0 ms (0.0%)"
    indicator = ""
    if pct >= 5.0 and diff >= 100_000_000.0:
        indicator = "🔴 "
    elif pct <= -5.0 and diff <= -100_000_000.0:
        indicator = "🟢 "
    return f"{indicator}{sign}{fmt_duration(diff)} ({sign}{pct:.1f}%)"


def load_profiles(root_dir: Path | None) -> dict[str, dict[str, object]]:
    """Load all profile_summary.json files under root_dir keyed by compiler label."""
    profiles: dict[str, dict[str, object]] = {}
    if root_dir is None or not root_dir.is_dir():
        return profiles

    for path in sorted(root_dir.rglob("profile_summary.json")):
        try:
            data = json.loads(path.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            continue
        label = str(data.get("compiler") or path.parent.name)
        profiles[label] = data
    return profiles


def _escape_md(text: str, max_len: int = 110) -> str:
    cleaned = text.replace("|", "\\|").replace("\n", " ").strip()
    if len(cleaned) > max_len:
        cleaned = cleaned[: max_len - 1] + "…"
    return cleaned


def compute_runner_scale_factor(
    cur_tus: dict[str, dict[str, float]],
    base_tus: dict[str, dict[str, float]],
    min_tu_ns: float = 50_000_000.0,
    min_common_tus: int = 5,
) -> float:
    """Estimate VM/host speed ratio (cur / base) via median per-TU ratio across unchanged TUs."""
    ratios: list[float] = []
    for tu, stats in cur_tus.items():
        if tu not in base_tus:
            continue
        cur_t = float(stats["total_ns"])
        base_t = float(base_tus[tu]["total_ns"])
        if base_t >= min_tu_ns and cur_t > 0.0:
            ratios.append(cur_t / base_t)

    if len(ratios) < min_common_tus:
        return 1.0
    scale = statistics.median(ratios)
    return scale if scale > 0.0 else 1.0


def load_staged_manifest(
    manifest_path: Path | None,
) -> tuple[dict[tuple[str, str], str], dict[str, str]]:
    """Load ((compiler_label, tu_key) -> trace_path, compiler_label -> build_timeline_path)."""
    mapping: dict[tuple[str, str], str] = {}
    timelines: dict[str, str] = {}
    if manifest_path is None or not manifest_path.is_file():
        return mapping, timelines
    try:
        data = json.loads(manifest_path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return mapping, timelines
    for compiler in data.get("compilers", []):
        label = str(compiler.get("label", ""))
        timeline = compiler.get("build_timeline")
        if isinstance(timeline, str) and timeline:
            timelines[label] = timeline
        for entry in compiler.get("translation_units", []):
            tu = entry.get("tu")
            trace_path = entry.get("trace_path")
            if isinstance(tu, str) and isinstance(trace_path, str) and trace_path:
                mapping[(label, tu)] = trace_path
    return mapping, timelines


def _profile_link_cell(
    label: str,
    tu: str,
    staged_traces: dict[tuple[str, str], str],
    pages_base_url: str | None,
) -> str:
    if pages_base_url and (label, tu) in staged_traces:
        rel_trace = staged_traces[(label, tu)]
        viewer_url = (
            f"{pages_base_url.rstrip('/')}/viewer.html"
            f"?trace={quote(rel_trace, safe='/')}&title={quote(f'{label}: {tu}', safe='')}"
        )
        return f"[Flame Graph]({viewer_url})"
    return "—"


def render_report(
    current: dict[str, dict[str, object]],
    baseline: dict[str, dict[str, object]],
    top_n: int = 10,
    min_delta_ms: float = 100.0,
    min_delta_pct: float = 5.0,
    pages_base_url: str | None = None,
    run_slug: str | None = None,
    run_url: str | None = None,
    staged_traces: dict[tuple[str, str], str] | None = None,
    staged_timelines: dict[str, str] | None = None,
) -> str:
    staged = staged_traces or {}
    timelines = staged_timelines or {}
    lines: list[str] = [
        STICKY_MARKER,
        "## Compile-Time Profile Report",
        "",
    ]

    if pages_base_url and run_slug and (staged or timelines):
        manifest_url = f"{pages_base_url.rstrip('/')}/viewer.html?manifest={quote(f'{run_slug}/manifest.json', safe='/')}"
        lines.append(f"🔍 **[Browse all per-TU flame graphs for `{run_slug}` in Perfetto]({manifest_url})**")
        lines.append("")

    if not current:
        lines.append("_No compile-time profile summaries were produced in this run._")
        return "\n".join(lines) + "\n"

    # Precompute median-ratio VM speed scale factors per compiler
    scale_factors: dict[str, float] = {}
    for label, cur_data in current.items():
        base_data = baseline.get(label)
        if base_data:
            scale_factors[label] = compute_runner_scale_factor(
                cur_data.get("translation_units", {}),
                base_data.get("translation_units", {}),
            )

    # 1. High-level summary table across compilers
    has_any_baseline = any(label in baseline for label in current)
    if has_any_baseline:
        lines.append("| Compiler | TUs | Frontend | Backend | Total | Avg / TU | Runner Scale | Normalized Δ vs `main` |")
        lines.append("| :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |")
    else:
        lines.append("| Compiler | TUs | Frontend | Backend | Total | Avg / TU |")
        lines.append("| :--- | ---: | ---: | ---: | ---: | ---: |")

    for label in sorted(current):
        totals = current[label]["totals"]
        row = [
            f"**{label}** ({current[label].get('build_type', 'Release')})",
            str(totals["tu_count"]),
            fmt_duration(totals["frontend_ns"]),
            fmt_duration(totals["backend_ns"]),
            fmt_duration(totals["total_ns"]),
            fmt_duration(totals["avg_per_tu_ns"]),
        ]
        if has_any_baseline:
            if label in baseline:
                scale = scale_factors.get(label, 1.0)
                base_total = baseline[label]["totals"]["total_ns"]
                norm_total = totals["total_ns"] / scale
                row.append(f"{scale:.2f}×")
                row.append(fmt_delta(norm_total, base_total))
            else:
                row.append("—")
                row.append("_no baseline_")
        lines.append("| " + " | ".join(row) + " |")

    lines.append("")

    # 2. Per-compiler breakdown
    min_delta_ns = min_delta_ms * 1e6
    for label in sorted(current):
        cur_data = current[label]
        base_data = baseline.get(label)
        cur_tus: dict[str, dict[str, float]] = cur_data.get("translation_units", {})
        base_tus: dict[str, dict[str, float]] = (base_data or {}).get("translation_units", {})

        lines.append("<details>")
        lines.append(f"<summary><strong>{label} — Per-TU Deltas &amp; Largest Areas of Impact</strong></summary>")
        lines.append("")

        has_staged_for_compiler = bool(
            pages_base_url and any(comp == label for comp, _ in staged)
        )
        if pages_base_url and label in timelines:
            tl_url = (
                f"{pages_base_url.rstrip('/')}/viewer.html"
                f"?trace={quote(timelines[label], safe='/')}&title={quote(f'{label}: Whole-Build Timeline', safe='')}"
            )
            lines.append(f"🔥 **[Open Whole-Build Timeline (configure → compile → link) in Perfetto]({tl_url})**")
            lines.append("")

        build_metrics: dict[str, float] = cur_data.get("build_metrics") or {}
        if build_metrics:
            metric_bits: list[str] = []
            for key, title in (
                ("cmake_configure", "Configure"),
                ("cmake_generate", "Generate"),
                ("linking", "Linking"),
                ("wall_build", "Wall Build"),
            ):
                if key in build_metrics:
                    metric_bits.append(f"**{title}:** {fmt_duration(float(build_metrics[key]))}")
            if "avg_cpu_load" in build_metrics:
                metric_bits.append(f"**Avg Host Load:** {float(build_metrics['avg_cpu_load']):.2f}")
            if metric_bits:
                lines.append(" · ".join(metric_bits))
                lines.append("")

        if not has_staged_for_compiler and run_url and "msvc" in label.lower():
            lines.append(
                f"💡 **MSVC Build Insights trace (`msvc_trace.etl`)**: Download the `time-trace-msvc-*` artifact "
                f"from [this GitHub Actions run]({run_url}) and open `msvc_trace.etl` in "
                f"[Windows Performance Analyzer (WPA)](https://learn.microsoft.com/en-us/cpp/build-insights/get-started-with-cpp-build-insights) "
                f"to inspect headers, templates, and build phases."
            )
            lines.append("")

        # 2a. Per-TU slowdowns & speedups vs main (normalized by median per-TU runner scale)
        if base_tus and cur_tus:
            scale = scale_factors.get(label, 1.0)
            if abs(scale - 1.0) >= 0.03:
                direction = "slower" if scale > 1.0 else "faster"
                lines.append(
                    f"_Detected runner speed factor vs `main`: **{scale:.2f}×** ({direction}). "
                    f"Per-TU deltas below are normalized by dividing PR times by {scale:.2f}× to cancel VM/noisy-neighbor variance._"
                )
                lines.append("")

            slowdowns: list[tuple[float, str, float, float, float]] = []
            speedups: list[tuple[float, str, float, float, float]] = []
            for tu, stats in cur_tus.items():
                if tu not in base_tus:
                    continue
                cur_t = float(stats["total_ns"])
                base_t = float(base_tus[tu]["total_ns"])
                norm_cur_t = cur_t / scale
                diff = norm_cur_t - base_t
                pct = (diff / base_t * 100.0) if base_t > 0 else 0.0
                if diff >= min_delta_ns and pct >= min_delta_pct:
                    slowdowns.append((diff, tu, base_t, cur_t, norm_cur_t))
                elif diff <= -min_delta_ns and pct <= -min_delta_pct:
                    speedups.append((diff, tu, base_t, cur_t, norm_cur_t))

            slowdowns.sort(key=lambda x: x[0], reverse=True)
            speedups.sort(key=lambda x: x[0])

            show_profile_col = has_staged_for_compiler
            if slowdowns:
                lines.append(f"#### Top Slowdowns vs `main` (normalized ≥ +{min_delta_ms:.0f} ms & ≥ +{min_delta_pct:.0f}%)")
                if show_profile_col:
                    lines.append("| Translation Unit | `main` | PR (raw) | Normalized Δ | Profile |")
                    lines.append("| :--- | ---: | ---: | ---: | :--- |")
                    for _, tu, base_t, cur_t, norm_cur_t in slowdowns[:top_n]:
                        link = _profile_link_cell(label, tu, staged, pages_base_url)
                        lines.append(
                            f"| `{_escape_md(tu)}` | {fmt_duration(base_t)} | {fmt_duration(cur_t)} | {fmt_delta(norm_cur_t, base_t)} | {link} |"
                        )
                else:
                    lines.append("| Translation Unit | `main` | PR (raw) | Normalized Δ |")
                    lines.append("| :--- | ---: | ---: | ---: |")
                    for _, tu, base_t, cur_t, norm_cur_t in slowdowns[:top_n]:
                        lines.append(
                            f"| `{_escape_md(tu)}` | {fmt_duration(base_t)} | {fmt_duration(cur_t)} | {fmt_delta(norm_cur_t, base_t)} |"
                        )
                lines.append("")

            if speedups:
                lines.append(f"#### Top Speedups vs `main` (normalized ≤ -{min_delta_ms:.0f} ms & ≤ -{min_delta_pct:.0f}%)")
                if show_profile_col:
                    lines.append("| Translation Unit | `main` | PR (raw) | Normalized Δ | Profile |")
                    lines.append("| :--- | ---: | ---: | ---: | :--- |")
                    for _, tu, base_t, cur_t, norm_cur_t in speedups[:top_n]:
                        link = _profile_link_cell(label, tu, staged, pages_base_url)
                        lines.append(
                            f"| `{_escape_md(tu)}` | {fmt_duration(base_t)} | {fmt_duration(cur_t)} | {fmt_delta(norm_cur_t, base_t)} | {link} |"
                        )
                else:
                    lines.append("| Translation Unit | `main` | PR (raw) | Normalized Δ |")
                    lines.append("| :--- | ---: | ---: | ---: |")
                    for _, tu, base_t, cur_t, norm_cur_t in speedups[:top_n]:
                        lines.append(
                            f"| `{_escape_md(tu)}` | {fmt_duration(base_t)} | {fmt_duration(cur_t)} | {fmt_delta(norm_cur_t, base_t)} |"
                        )
                lines.append("")

            if not slowdowns and not speedups:
                lines.append(
                    f"_No translation units changed by more than ±{min_delta_ms:.0f} ms and ±{min_delta_pct:.0f}% vs `main` (after runner normalization)._"
                )
                lines.append("")

        # 2b. Slowest TUs overall
        if cur_tus:
            show_profile_col = has_staged_for_compiler
            slowest_tus = sorted(
                cur_tus.items(),
                key=lambda kv: float(kv[1]["total_ns"]),
                reverse=True,
            )[:top_n]
            lines.append(f"#### Top {len(slowest_tus)} Slowest Translation Units")
            if show_profile_col:
                lines.append("| Translation Unit | Frontend | Backend | Total | Profile |")
                lines.append("| :--- | ---: | ---: | ---: | :--- |")
                for tu, stats in slowest_tus:
                    link = _profile_link_cell(label, tu, staged, pages_base_url)
                    lines.append(
                        f"| `{_escape_md(tu)}` | {fmt_duration(float(stats['frontend_ns']))} | "
                        f"{fmt_duration(float(stats['backend_ns']))} | {fmt_duration(float(stats['total_ns']))} | {link} |"
                    )
            else:
                lines.append("| Translation Unit | Frontend | Backend | Total |")
                lines.append("| :--- | ---: | ---: | ---: |")
                for tu, stats in slowest_tus:
                    lines.append(
                        f"| `{_escape_md(tu)}` | {fmt_duration(float(stats['frontend_ns']))} | "
                        f"{fmt_duration(float(stats['backend_ns']))} | {fmt_duration(float(stats['total_ns']))} |"
                    )
            lines.append("")

        # 2c. Highlights (headers, templates, functions, passes)
        highlights: dict[str, list[dict[str, object]]] = cur_data.get("highlights", {})
        for key, heading in (
            ("links", "Slowest Link Targets"),
            ("headers", "Most Expensive Headers"),
            ("templates", "Slowest Template Instantiations"),
            ("functions", "Slowest Functions"),
            ("passes", "Slowest Optimization Passes"),
        ):
            items = highlights.get(key) or []
            if not items:
                continue
            has_count = any("count" in item for item in items)
            lines.append(f"#### {heading}")
            if has_count:
                lines.append("| Item | Includes | Cumulative Time |")
                lines.append("| :--- | ---: | ---: |")
                for item in items[:top_n]:
                    lines.append(
                        f"| `{_escape_md(str(item['name']))}` | {item.get('count', '')} | {fmt_duration(float(item['total_ns']))} |"
                    )
            else:
                lines.append("| Item | Cumulative Time |")
                lines.append("| :--- | ---: |")
                for item in items[:top_n]:
                    lines.append(
                        f"| `{_escape_md(str(item['name']))}` | {fmt_duration(float(item['total_ns']))} |"
                    )
            lines.append("")

        lines.append("</details>")
        lines.append("")

    return "\n".join(lines).rstrip() + "\n"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Generate a unified Markdown compile-time breakdown and PR diff report."
    )
    parser.add_argument(
        "--current-dir",
        type=Path,
        required=True,
        help="Directory containing current run's time-trace artifacts.",
    )
    parser.add_argument(
        "--baseline-dir",
        type=Path,
        default=None,
        help="Optional directory containing baseline (main) time-trace artifacts.",
    )
    parser.add_argument(
        "--top",
        type=int,
        default=10,
        help="Maximum rows per breakdown table (default: 10).",
    )
    parser.add_argument(
        "--pages-base-url",
        type=str,
        default=None,
        help="Optional GitHub Pages base URL for hosted flame-graph viewer (e.g. https://twon.github.io/Morpheus/traces).",
    )
    parser.add_argument(
        "--run-slug",
        type=str,
        default=None,
        help="Optional run slug under traces/ (e.g. pr-641 or main).",
    )
    parser.add_argument(
        "--run-url",
        type=str,
        default=None,
        help="Optional GitHub Actions run URL for MSVC WPA .etl artifact links.",
    )
    parser.add_argument(
        "--manifest",
        type=Path,
        default=None,
        help="Optional staged manifest.json used as the source of truth for hosted Flame Graph links.",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=None,
        help="Optional Markdown output path (defaults to stdout).",
    )
    args = parser.parse_args(argv)

    current = load_profiles(args.current_dir)
    baseline = load_profiles(args.baseline_dir)
    staged_traces, staged_timelines = load_staged_manifest(args.manifest)
    markdown = render_report(
        current,
        baseline,
        top_n=args.top,
        pages_base_url=args.pages_base_url,
        run_slug=args.run_slug,
        run_url=args.run_url,
        staged_traces=staged_traces,
        staged_timelines=staged_timelines,
    )

    if args.output is not None:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(markdown, encoding="utf-8")
    else:
        sys.stdout.write(markdown)

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
