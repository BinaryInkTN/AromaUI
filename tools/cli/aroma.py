"""AromaUI CLI entry point (argument parsing and command dispatch)."""

import argparse
import sys

from aroma_bindings import cmd_bindings
from aroma_bundle import cmd_bundle
from aroma_build import cmd_build, cmd_clean, cmd_run
from aroma_constants import AROMA_INSTALL_DIR, AROMA_SDK_DIR
from aroma_doctor import cmd_doctor
from aroma_output import Colors, Logger
from aroma_project import cmd_create

def main():
    parser = argparse.ArgumentParser(
        prog="aroma",
        description="AromaUI CLI Tool",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog=f"Examples:\n  aroma doctor\n  aroma create myapp\n  aroma create myapp --python\n  aroma create myapp --rust\n  aroma bindings --check\n  aroma build android\n  aroma build windows\n  aroma clean android\n  aroma run android --emu\n  aroma run windows\n  aroma bundle linux deb appimage\n  aroma bundle linux --format deb,rpm,flatpak,snap,tar.gz\n  aroma bundle windows\n  aroma bundle windows zip\n\nPaths:\n  Install: {AROMA_INSTALL_DIR}\n  SDK:     {AROMA_SDK_DIR}"
    )
    
    parser.add_argument("--config", help="Config file path")
    parser.add_argument("--verbose", "-v", action="store_true")
    parser.add_argument("--no-color", action="store_true")
    
    subparsers = parser.add_subparsers(dest="command")
    subparsers.add_parser("doctor", help="Check installed components")
    
    p = subparsers.add_parser("create", help="Create new project")
    p.add_argument("name", nargs="?", help="Project name")
    p.add_argument("--python", action="store_true",
                   help="Scaffold a Python app (src/main.py + Chaquopy Android bootstrap)")
    p.add_argument("--rust", action="store_true",
                   help="Scaffold a Rust app (src/main.rs + aroma bindings crate)")
    
    p = subparsers.add_parser(
        "bindings",
        help="Generate Python or Rust bindings",
        description="Generate the Python ctypes bindings (aroma.py + aroma_raw.py) "
                    "or the Rust crate (Cargo.toml + src/ffi.rs + src/lib.rs) "
                    "from the public C headers via tools/generate_*_bindings.py.",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="Examples:\n"
               "  aroma bindings\n"
               "  aroma bindings --language rust\n"
               "  aroma bindings --output bindings/python/aroma.py --check\n"
               "  aroma bindings --language rust --output bindings/rust --check\n"
               "  aroma bindings --stats\n",
    )
    p.add_argument("--language", choices=["python", "rust"], default="python",
                   help="Bindings to generate (default: python)")
    p.add_argument("--output", "-o", default=None,
                   help="Where to write the bindings "
                        "(default: bindings/python/aroma.py or bindings/rust "
                        "under the current directory)")
    p.add_argument("--include-dir", default=None,
                   help="Headers to parse (default: ./include if present, else the SDK include dir)")
    p.add_argument("--check", action="store_true",
                   help="Verify the generated bindings and report counts")
    p.add_argument("--stats", action="store_true",
                   help="Print parse stats only (no files written)")
    
    p = subparsers.add_parser("build", help="Build project")
    p.add_argument("platform", choices=["linux", "android", "web", "windows"], nargs="?", default="linux")
    p.add_argument("--release", action="store_true")
    p.add_argument("--aab", action="store_true")
    p.add_argument("--sdk-version", help="Android SDK version")
    p.add_argument("--build-tools", help="Build tools version")
    p.add_argument("--ndk-version", help="NDK version")
    p.add_argument("--cmake-version", help="CMake version")
    
    p = subparsers.add_parser("run", help="Run project")
    p.add_argument("platform", choices=["linux", "android", "web", "windows"], nargs="?", default="linux")
    p.add_argument("--emu", action="store_true", help="Start/use emulator for Android")

    p = subparsers.add_parser("clean", help="Remove build outputs for a platform")
    p.add_argument("platform", choices=["linux", "android", "web", "windows"], nargs="?",
                   default=None, help="Platform build to remove")
    p.add_argument("--all", action="store_true",
                   help="Remove build outputs for all platforms")

    p = subparsers.add_parser(
        "bundle",
        help="Package a Linux or Windows build",
        description="Build (if needed) and package a desktop app. "
                    "Linux formats: appimage, deb, rpm, flatpak, snap, tar.gz, "
                    "tar.xz, tar.bz2, zip, dir. Windows formats: zip, dir.",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="Examples:\n"
               "  aroma bundle linux deb appimage\n"
               "  aroma bundle linux --format deb,rpm,tar.gz\n"
               "  aroma bundle linux --format all --out dist\n"
               "  aroma bundle linux appimage --appimagetool ./appimagetool.AppImage\n"
               "  aroma bundle windows\n"
               "  aroma bundle windows --format zip --out dist\n\n"
               "Metadata comes from aroma.json (project.* and bundle.*) with CLI overrides.",
    )
    p.add_argument("platform", choices=["linux", "windows"], nargs="?", default="linux")
    p.add_argument("bundle_formats", nargs="*", metavar="FORMAT",
                   help="Formats: Linux: appimage, deb, rpm, flatpak, snap, tar.gz, tar.xz, tar.bz2, zip, dir, all. Windows: zip, dir, all")
    p.add_argument("--format", action="append", dest="format", default=None,
                   help="Comma-separated formats (repeatable). Same values as FORMAT.")
    p.add_argument("--out", default="dist", help="Output directory (default: dist)")
    p.add_argument("--name", dest="bundle_name", help="Display name")
    p.add_argument("--package-name", help="Lowercase package name for deb/rpm")
    p.add_argument("--app-id", help="Reverse-DNS app ID (Flatpak/metainfo)")
    p.add_argument("--version", dest="bundle_version", help="Version (e.g. 1.0.0)")
    p.add_argument("--description", dest="bundle_description", help="Short/long description")
    p.add_argument("--maintainer", dest="bundle_maintainer", help="Maintainer 'Name <email>'")
    p.add_argument("--license", dest="bundle_license", help="License identifier (default: MIT)")
    p.add_argument("--homepage", dest="bundle_homepage", help="Homepage URL")
    p.add_argument("--icon", dest="bundle_icon", help="Path to .svg/.png icon")
    p.add_argument("--categories", dest="bundle_categories",
                   help="Freedesktop categories (default: Utility;)")
    p.add_argument("--depends", dest="bundle_depends",
                   help="Extra Debian Depends (default covers GL/EGL/GLES/curl/libc)")
    p.add_argument("--requires", dest="bundle_requires",
                   help="RPM Requires (default covers GL/EGL/curl/glibc)")
    p.add_argument("--resources", dest="bundle_resources",
                   help="Comma-separated runtime files/dirs to bundle "
                        "(default: ui, assets, resources, data, ...)")
    p.add_argument("--arch", default="auto",
                   help="Target arch (auto, x86_64/amd64, aarch64/arm64, armv7l, i686)")
    p.add_argument("--debug", action="store_true",
                   help="Bundle a Debug build (default is Release)")
    p.add_argument("--rebuild", action="store_true", help="Force rebuild before bundling")
    p.add_argument("--skip-build", action="store_true",
                   help="Use existing build/ binary without rebuilding")
    p.add_argument("--keep-staging", action="store_true",
                   help="Keep the staged AppDir under dist/ for inspection")
    p.add_argument("--appimagetool", help="Path to appimagetool binary/AppImage")
    
    if len(sys.argv) == 1:
        parser.print_help()
        sys.exit(1)
    
    args = parser.parse_args()
    
    Logger.setup(verbose=args.verbose)
    if args.no_color:
        Colors.disable()
    
    if args.command == "doctor":
        cmd_doctor(args)
    elif args.command == "create":
        cmd_create(args)
    elif args.command == "bindings":
        cmd_bindings(args)
    elif args.command == "build":
        cmd_build(args)
    elif args.command == "run":
        cmd_run(args)
    elif args.command == "clean":
        cmd_clean(args)
    elif args.command == "bundle":
        cmd_bundle(args)
    else:
        parser.print_help()


if __name__ == "__main__":
    main()
