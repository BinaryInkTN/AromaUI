"""Windows bundling: portable zip and unpacked folder.

Windows builds are produced with the MinGW-w64 cross toolchain (see
``build_windows_project`` in aroma_build).  The staged application contains
the executable renamed to the bundle display name plus the declared runtime
resources, which for Ember includes the bundled Tor client and GeoIP data
placed next to the executable where nat.c expects them.
"""

import os
import shutil
import sys
import tempfile
from typing import Dict, List, Optional

from aroma_build import build_windows_project
from aroma_bundle_archives import build_dir_bundle, build_zip_bundle
from aroma_bundle_meta import (
    get_windows_arch,
    normalize_bundle_formats,
    resolve_bundle_meta,
)
from aroma_bundle_stage import copy_runtime_resources
from aroma_output import Colors, Logger

_SKIP_WALK_DIRS = {"CMakeFiles", "aroma_sdk", "vendors", "_deps",
                   "libsodium_build", "noise_build", "ffmpeg"}


def _is_pe_file(path: str) -> bool:
    if not os.path.isfile(path) or not path.lower().endswith(".exe"):
        return False
    try:
        with open(path, "rb") as fh:
            return fh.read(2) == b"MZ"
    except OSError:
        return False


def find_windows_binary(cwd: str) -> Optional[str]:
    build_dir = os.path.join(cwd, "build_windows")
    if not os.path.isdir(build_dir):
        return None
    base = os.path.basename(os.path.abspath(cwd))
    preferred = os.path.join(build_dir, f"{base}.exe")
    if _is_pe_file(preferred):
        return preferred

    direct: List[str] = []
    for name in sorted(os.listdir(build_dir)):
        fp = os.path.join(build_dir, name)
        if _is_pe_file(fp):
            direct.append(fp)
    for fp in direct:
        if os.path.basename(fp).lower() == f"{base}.exe".lower():
            return fp
    if direct:
        direct.sort(key=lambda p: (len(p), p))
        return direct[0]

    found: List[str] = []
    for root, dirs, files in os.walk(build_dir):
        dirs[:] = [d for d in dirs if d not in _SKIP_WALK_DIRS]
        for name in files:
            fp = os.path.join(root, name)
            if _is_pe_file(fp):
                found.append(fp)
    if not found:
        return None
    found.sort(key=lambda p: (p.count(os.sep), len(p), p))
    return found[0]


def _cmake_build_type(build_dir: str) -> Optional[str]:
    cache = os.path.join(build_dir, "CMakeCache.txt")
    try:
        with open(cache, "r", errors="replace") as fh:
            for line in fh:
                if line.startswith("CMAKE_BUILD_TYPE:STRING="):
                    return line.split("=", 1)[1].strip()
    except OSError:
        pass
    return None


def _project_language(cwd: str) -> str:
    import json
    try:
        with open(os.path.join(cwd, "aroma.json"), "r") as fh:
            return json.load(fh).get("project", {}).get("language", "c")
    except (OSError, ValueError):
        return "c"


def ensure_windows_build(cwd: str, release: bool, rebuild: bool,
                         skip_build: bool) -> str:
    language = _project_language(cwd)
    if language != "c":
        Logger.error("Windows bundling currently supports C projects only.")
        sys.exit(1)
    existing = find_windows_binary(cwd)
    if skip_build:
        if existing:
            return existing
        Logger.error("No Windows executable found in build_windows/. "
                     "Run 'aroma build windows' first or drop --skip-build.")
        sys.exit(1)

    build_dir = os.path.join(cwd, "build_windows")
    build_type = "Release" if release else "Debug"
    current_type = _cmake_build_type(build_dir)
    type_mismatch = bool(current_type and current_type != build_type)
    if existing and not rebuild and not type_mismatch:
        return existing

    Logger.step(f"Building Windows executable ({build_type}) for bundling...")
    binary = build_windows_project(cwd, release=release)
    if not binary:
        Logger.error("Windows build failed")
        sys.exit(1)
    binary = find_windows_binary(cwd) or binary
    Logger.success(f"Built {binary}")
    return binary


def stage_windows_appdir(cwd: str, binary: str, meta: Dict[str, object],
                         parent: str) -> Dict[str, str]:
    appdir = os.path.join(parent, "WindowsApp")
    if os.path.isdir(appdir):
        shutil.rmtree(appdir)
    os.makedirs(appdir, exist_ok=True)

    exe_name = f"{meta['file_name']}.exe"
    dest_exe = os.path.join(appdir, exe_name)
    shutil.copy2(binary, dest_exe)

    # Copy sidecar DLLs next to a dynamic build so the folder is portable.
    bin_dir = os.path.dirname(os.path.abspath(binary))
    for name in os.listdir(bin_dir):
        src = os.path.join(bin_dir, name)
        if os.path.isfile(src) and name.lower().endswith(".dll"):
            shutil.copy2(src, os.path.join(appdir, name))

    copy_runtime_resources(cwd, appdir, meta)
    return {"appdir": appdir, "binary_name": exe_name, "exe_name": exe_name}


def cmd_bundle_windows(args, cwd: str, config: Dict) -> None:
    formats = normalize_bundle_formats(
        getattr(args, "bundle_formats", None),
        getattr(args, "format", None),
        platform="windows")
    if not formats:
        formats = ["zip"]
        Logger.info(f"No format given, defaulting to {', '.join(formats)}")

    meta = resolve_bundle_meta(cwd, config, args, platform="windows")
    arch_arg = getattr(args, "arch", None)
    arch = get_windows_arch(None if arch_arg in (None, "", "auto") else arch_arg)

    out_dir = os.path.abspath(getattr(args, "out", None) or "dist")
    os.makedirs(out_dir, exist_ok=True)

    release = not getattr(args, "debug", False)
    binary = ensure_windows_build(cwd, release=release,
                                  rebuild=bool(getattr(args, "rebuild", False)),
                                  skip_build=bool(getattr(args, "skip_build", False)))
    Logger.step(f"Bundling {meta['name']} {meta['version']} ({arch['generic']}) "
                f"from {binary}")
    print(f"  Package:    {meta['package']}")
    print(f"  App-ID:     {meta['app_id']}")
    print(f"  Formats:    {', '.join(formats)}")
    print(f"  Output:     {out_dir}")

    staging_parent = tempfile.mkdtemp(prefix="aroma-win-bundle-")
    stage = stage_windows_appdir(cwd, binary, meta, staging_parent)
    Logger.success(f"Staged Windows app ({stage['exe_name']})")

    results: Dict[str, str] = {}
    failures: List[str] = []
    for fmt in formats:
        Logger.step(f"Building {fmt}...")
        try:
            if fmt == "dir":
                out = build_dir_bundle(stage, meta, out_dir, arch)
            elif fmt == "zip":
                out = build_zip_bundle(stage, meta, out_dir, arch)
            else:
                Logger.error(f"Unsupported format: {fmt}")
                failures.append(fmt)
                continue
            if out:
                results[fmt] = out
                Logger.success(f"{fmt}: {out}")
            else:
                failures.append(fmt)
        except SystemExit:
            raise
        except Exception as e:
            Logger.error(f"{fmt} failed: {e}")
            failures.append(fmt)

    if getattr(args, "keep_staging", False):
        keep = os.path.join(out_dir,
                            f"{meta['file_name']}-{meta['version']}-win-staging")
        if os.path.isdir(keep):
            shutil.rmtree(keep)
        shutil.copytree(stage["appdir"], keep, symlinks=True)
        Logger.info(f"Kept staging folder: {keep}")
    shutil.rmtree(staging_parent, ignore_errors=True)

    print(f"\n{Colors.BOLD}Bundle summary:{Colors.ENDC}")
    for fmt in formats:
        if fmt in results:
            print(f"  [{Colors.OKGREEN}OK{Colors.ENDC}] {fmt}: {results[fmt]}")
        else:
            print(f"  [{Colors.FAIL}XX{Colors.ENDC}] {fmt}: failed")
    if failures:
        sys.exit(1)
