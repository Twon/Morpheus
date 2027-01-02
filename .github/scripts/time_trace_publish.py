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

"""Package per-TU JSON traces into a gzipped GitHub Pages directory alongside viewer.html and manifest.json."""

from __future__ import annotations

import argparse
import gzip
import hashlib
import json
import re
import shutil
import tarfile
from pathlib import Path


def slugify_compiler(label: str) -> str:
    slug = re.sub(r"[^a-z0-9]+", "-", label.lower()).strip("-")
    return slug or "compiler"


def safe_tu_rel_path(tu_path: str) -> str:
    cleaned = tu_path.replace("\\", "/").lstrip("/")
    parts = [
        re.sub(r"[^A-Za-z0-9._+-]+", "_", p)
        for p in cleaned.split("/")
        if p not in ("", ".", "..")
    ]
    parts = [p for p in parts if p]
    base = "/".join(parts) or "unknown"
    digest = hashlib.sha256(tu_path.encode("utf-8")).hexdigest()[:8]
    return f"{base}.{digest}"


def _shorten_header_path(detail: str) -> str:
    cleaned = detail.replace("\\", "/")
    # Strip common CI / Conan / system prefixes so the header name fits on Perfetto slices
    for marker in ("/include/", "/libraries/", "/examples/"):
        idx = cleaned.rfind(marker)
        if idx != -1:
            return cleaned[idx + len(marker) :] if marker == "/include/" else cleaned[idx + 1 :]
    return cleaned


def enrich_trace_for_perfetto(raw_bytes: bytes) -> bytes:
    """Promote Clang -ftime-trace args.detail into event names so Perfetto displays header/template names."""
    try:
        data = json.loads(raw_bytes.decode("utf-8"))
    except (UnicodeDecodeError, ValueError):
        return raw_bytes

    if not isinstance(data, dict):
        return raw_bytes
    events = data.get("traceEvents")
    if not isinstance(events, list):
        return raw_bytes

    modified = False
    for event in events:
        if not isinstance(event, dict):
            continue
        args = event.get("args")
        if not isinstance(args, dict):
            continue
        detail = args.get("detail")
        if not isinstance(detail, str) or not detail:
            continue
        name = str(event.get("name", ""))
        if not name or name.startswith("Total "):
            continue

        display_detail = _shorten_header_path(detail) if name == "Source" else detail
        if len(display_detail) > 160:
            display_detail = display_detail[:159] + "…"
        event.setdefault("cat", name)
        event["name"] = f"{name}: {display_detail}"
        modified = True

    if not modified:
        return raw_bytes
    return json.dumps(data, separators=(",", ":")).encode("utf-8")


def _find_tar_member(
    members_by_norm: dict[str, tarfile.TarInfo],
    members_by_name: dict[str, list[tarfile.TarInfo]],
    trace_file: str,
) -> tarfile.TarInfo | None:
    norm = trace_file.replace("\\", "/").lstrip("./")
    if norm in members_by_norm:
        return members_by_norm[norm]
    # Try suffix match (e.g. build/Release/<trace_file> in tar archive)
    suffix = "/" + norm
    for path, info in members_by_norm.items():
        if path.endswith(suffix):
            return info
    basename = norm.split("/")[-1]
    candidates = members_by_name.get(basename, [])
    if len(candidates) == 1:
        return candidates[0]
    return None


def stage_pages_traces(
    artifacts_dir: Path,
    output_dir: Path,
    run_slug: str,
    viewer_html: Path,
) -> dict[str, object]:
    output_dir.mkdir(parents=True, exist_ok=True)
    shutil.copy2(viewer_html, output_dir / "viewer.html")

    run_dir = output_dir / run_slug
    if run_dir.exists():
        shutil.rmtree(run_dir)
    run_dir.mkdir(parents=True, exist_ok=True)

    manifest_compilers: list[dict[str, object]] = []

    for summary_path in sorted(artifacts_dir.rglob("profile_summary.json")):
        artifact_root = summary_path.parent
        profile = json.loads(summary_path.read_text(encoding="utf-8"))
        compiler_label = str(profile.get("compiler") or artifact_root.name)
        compiler_slug = slugify_compiler(compiler_label)
        tus: dict[str, dict[str, object]] = profile.get("translation_units", {})

        build_timeline_rel: str | None = None
        cmake_trace_path = artifact_root / "cmake_build_trace.json"
        if cmake_trace_path.is_file():
            build_timeline_rel = f"{run_slug}/{compiler_slug}/build_timeline.json.gz"
            dest_timeline = output_dir / build_timeline_rel
            dest_timeline.parent.mkdir(parents=True, exist_ok=True)
            with cmake_trace_path.open("rb") as src_f, gzip.open(
                dest_timeline, "wb", compresslevel=6
            ) as gz_out:
                shutil.copyfileobj(src_f, gz_out)

        manifest_tus: list[dict[str, object]] = []
        tar_path = artifact_root / "time_trace_json.tar.gz"
        if tar_path.is_file() and tus:
            with tarfile.open(tar_path, "r:gz") as tf:
                members_by_norm: dict[str, tarfile.TarInfo] = {}
                members_by_name: dict[str, list[tarfile.TarInfo]] = {}
                for member in tf.getmembers():
                    if not member.isfile():
                        continue
                    norm = member.name.replace("\\", "/").lstrip("./")
                    members_by_norm[norm] = member
                    members_by_name.setdefault(norm.split("/")[-1], []).append(member)

                for tu_key, stats in sorted(tus.items()):
                    trace_file = stats.get("trace_file")
                    if not isinstance(trace_file, str) or not trace_file:
                        continue
                    member = _find_tar_member(members_by_norm, members_by_name, trace_file)
                    if member is None:
                        continue

                    extracted = tf.extractfile(member)
                    if extracted is None:
                        continue

                    rel_tu = safe_tu_rel_path(tu_key)
                    rel_trace_path = f"{run_slug}/{compiler_slug}/{rel_tu}.json.gz"
                    dest_path = output_dir / rel_trace_path
                    dest_path.parent.mkdir(parents=True, exist_ok=True)

                    raw_bytes = extracted.read()
                    enriched_bytes = enrich_trace_for_perfetto(raw_bytes)
                    with gzip.open(dest_path, "wb", compresslevel=6) as gz_out:
                        gz_out.write(enriched_bytes)

                    manifest_tus.append(
                        {
                            "tu": tu_key,
                            "frontend_ns": stats.get("frontend_ns", 0.0),
                            "backend_ns": stats.get("backend_ns", 0.0),
                            "total_ns": stats.get("total_ns", 0.0),
                            "trace_path": rel_trace_path,
                        }
                    )

        if manifest_tus or build_timeline_rel:
            compiler_entry: dict[str, object] = {
                "label": compiler_label,
                "slug": compiler_slug,
                "build_type": profile.get("build_type", "Release"),
                "translation_units": manifest_tus,
            }
            if build_timeline_rel:
                compiler_entry["build_timeline"] = build_timeline_rel
            manifest_compilers.append(compiler_entry)

    manifest = {
        "run_slug": run_slug,
        "compilers": manifest_compilers,
    }
    (run_dir / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return manifest


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Stage gzipped per-TU JSON traces, manifest.json, and viewer.html for GitHub Pages."
    )
    parser.add_argument(
        "--artifacts-dir",
        type=Path,
        required=True,
        help="Directory containing downloaded time-trace-* artifacts.",
    )
    parser.add_argument(
        "--output-dir",
        type=Path,
        required=True,
        help="Staging directory to publish under gh-pages/traces/.",
    )
    parser.add_argument(
        "--run-slug",
        type=str,
        required=True,
        help="Subdirectory slug for this run (e.g., 'pr-641' or 'main').",
    )
    parser.add_argument(
        "--viewer-html",
        type=Path,
        default=Path(__file__).resolve().parent / "time_trace_viewer" / "viewer.html",
        help="Path to viewer.html template.",
    )
    args = parser.parse_args(argv)

    manifest = stage_pages_traces(
        artifacts_dir=args.artifacts_dir,
        output_dir=args.output_dir,
        run_slug=args.run_slug,
        viewer_html=args.viewer_html,
    )
    total_tus = sum(len(c["translation_units"]) for c in manifest["compilers"])
    print(f"Staged {total_tus} per-TU flame-graph traces for {args.run_slug} in {args.output_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
