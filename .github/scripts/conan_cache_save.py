#!/usr/bin/env python3
# The MIT License (MIT)
#
# Copyright (c) 2026 Antony Peacock
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in
# all copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.

"""Clean the local Conan 2 cache and save only built-from-source packages."""

from __future__ import annotations

import argparse
from collections.abc import Callable
import json
from pathlib import Path
import subprocess
import sys
import tempfile

EXIT_SAVED = 0
EXIT_NOTHING_TO_SAVE = 2


def is_built_from_source_path(pkg_path: str | Path) -> bool:
    """Return True if a Conan 2 cache path is under the built-from-source `p/b/` tree."""
    parts = Path(pkg_path).parts
    return any(parts[i] == "p" and parts[i + 1] == "b" for i in range(len(parts) - 1))


def resolve_conan_cache_path(pkg_ref: str) -> str | None:
    """Query `conan cache path` for a package reference, returning None on failure."""
    res = subprocess.run(
        ["conan", "cache", "path", pkg_ref],
        capture_output=True,
        text=True,
        check=False,
    )
    if res.returncode != 0:
        return None
    return res.stdout.strip()


def extract_package_refs(pkglist: dict) -> set[str]:
    """Extract full package references (`ref#rrev:pkg_id` and `ref#rrev:pkg_id#prev`) from a Conan list dict."""
    refs: set[str] = set()
    for ref, ref_data in pkglist.get("Local Cache", {}).items():
        for rrev, rrev_data in ref_data.get("revisions", {}).items():
            for pkg_id, pkg_data in rrev_data.get("packages", {}).items():
                base_ref = f"{ref}#{rrev}:{pkg_id}"
                refs.add(base_ref)
                for prev in pkg_data.get("revisions", {}):
                    refs.add(f"{base_ref}#{prev}")
    return refs


def filter_built_from_source_packages(
    pkglist: dict,
    path_resolver: Callable[[str], str | None],
    exclude_prefixes: tuple[str, ...] = ("morpheus/",),
    restored_refs: set[str] | None = None,
) -> tuple[dict, list[str], list[str]]:
    """Filter a Conan `conan list --format=json` dict to built-from-source and restored packages.

    Packages listed in `restored_refs` (inherited from a restored cache archive) are retained even
    if Conan restored them into the canonical `p/<hash>/p` layout rather than `p/b/<hash>/p`.

    Returns `(filtered_pkglist, kept_labels, skipped_labels)`.
    """
    inherited = restored_refs or set()
    local_cache = pkglist.get("Local Cache", {})
    filtered_cache: dict = {}
    kept: list[str] = []
    skipped: list[str] = []

    for ref, ref_data in local_cache.items():
        if any(ref.startswith(prefix) for prefix in exclude_prefixes):
            skipped.append(ref)
            continue

        filtered_rrevs: dict = {}
        for rrev, rrev_data in ref_data.get("revisions", {}).items():
            filtered_pkgs: dict = {}
            for pkg_id, pkg_data in rrev_data.get("packages", {}).items():
                label = f"{ref}:{pkg_id[:8]}"
                base_ref = f"{ref}#{rrev}:{pkg_id}"
                revs = pkg_data.get("revisions", {})
                if revs:
                    filtered_prevs: dict = {}
                    for prev, prev_data in revs.items():
                        full_ref = f"{base_ref}#{prev}"
                        if full_ref in inherited:
                            filtered_prevs[prev] = prev_data
                            kept.append(label)
                            continue
                        pkg_path = path_resolver(full_ref)
                        if pkg_path and is_built_from_source_path(pkg_path):
                            filtered_prevs[prev] = prev_data
                            kept.append(label)
                        else:
                            skipped.append(label)
                    if filtered_prevs:
                        new_pkg_data = dict(pkg_data)
                        new_pkg_data["revisions"] = filtered_prevs
                        filtered_pkgs[pkg_id] = new_pkg_data
                else:
                    if base_ref in inherited:
                        filtered_pkgs[pkg_id] = pkg_data
                        kept.append(label)
                        continue
                    pkg_path = path_resolver(base_ref)
                    if pkg_path and is_built_from_source_path(pkg_path):
                        filtered_pkgs[pkg_id] = pkg_data
                        kept.append(label)
                    else:
                        skipped.append(label)

            if filtered_pkgs:
                new_rrev_data = dict(rrev_data)
                new_rrev_data["packages"] = filtered_pkgs
                filtered_rrevs[rrev] = new_rrev_data

        if filtered_rrevs:
            new_ref_data = dict(ref_data)
            new_ref_data["revisions"] = filtered_rrevs
            filtered_cache[ref] = new_ref_data

    return {"Local Cache": filtered_cache}, kept, skipped


def save_conan_cache(
    output_file: Path,
    compress_level: int = 0,
    exclude_prefixes: tuple[str, ...] = ("morpheus/",),
    restored_list_file: Path | None = None,
    dry_run: bool = False,
) -> bool:
    """Clean the Conan cache, filter to built-from-source/restored packages, and save an archive.

    Returns True if packages were found (and saved unless `dry_run` is True), False otherwise.
    """
    restored_refs: set[str] = set()
    if restored_list_file and restored_list_file.is_file():
        with restored_list_file.open("r", encoding="utf-8") as f:
            restored_refs = extract_package_refs(json.load(f))

    if not dry_run:
        subprocess.run(["conan", "cache", "clean"], check=True)

    list_res = subprocess.run(
        ["conan", "list", "*/*:*#*", "--format=json"],
        capture_output=True,
        text=True,
        check=True,
    )
    pkglist = json.loads(list_res.stdout)

    filtered, kept, skipped = filter_built_from_source_packages(
        pkglist,
        path_resolver=resolve_conan_cache_path,
        exclude_prefixes=exclude_prefixes,
        restored_refs=restored_refs,
    )

    print(f"Caching {len(kept)} built-from-source package(s): {', '.join(sorted(kept))}")
    print(f"Skipping {len(skipped)} prebuilt/header-only package(s): {', '.join(sorted(skipped))}")

    if not filtered.get("Local Cache"):
        print("No built-from-source packages to cache.")
        return False

    if dry_run:
        return True

    with tempfile.NamedTemporaryFile(mode="w", suffix=".json", encoding="utf-8", delete=False) as tmp:
        json.dump(filtered, tmp)
        tmp_path = Path(tmp.name)

    try:
        subprocess.run(
            [
                "conan",
                "cache",
                "save",
                f"--list={tmp_path}",
                "--file",
                str(output_file),
                "-cc",
                f"core:compresslevel={compress_level}",
            ],
            check=True,
        )
    finally:
        tmp_path.unlink(missing_ok=True)

    return True


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Clean the local Conan 2 cache and save only built-from-source packages.",
    )
    parser.add_argument(
        "-o",
        "--output",
        type=Path,
        default=Path("conan_cache_save.tgz"),
        help="Path to the output archive (default: conan_cache_save.tgz).",
    )
    parser.add_argument(
        "--compress-level",
        type=int,
        default=0,
        help="Conan core:compresslevel value (default: 0, letting actions/cache compress).",
    )
    parser.add_argument(
        "--exclude",
        action="append",
        default=None,
        help="Package reference prefix to exclude (repeatable; default: morpheus/).",
    )
    parser.add_argument(
        "--restored-list",
        type=Path,
        default=None,
        help="Optional Conan list JSON snapshot captured right after cache restore to retain inherited packages.",
    )
    parser.add_argument(
        "--dry-run",
        action="store_true",
        help="List which packages would be cached or skipped without cleaning or saving.",
    )
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    exclude_prefixes = tuple(args.exclude) if args.exclude is not None else ("morpheus/",)
    has_packages = save_conan_cache(
        output_file=args.output,
        compress_level=args.compress_level,
        exclude_prefixes=exclude_prefixes,
        restored_list_file=args.restored_list,
        dry_run=args.dry_run,
    )
    return EXIT_SAVED if has_packages else EXIT_NOTHING_TO_SAVE


if __name__ == "__main__":
    sys.exit(main())
