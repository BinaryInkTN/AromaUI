
AromaUI builds for Linux, Windows, Android, and Web. The `aroma` CLI wraps each toolchain. Run all commands inside your project folder.

## Commands

| Command | What it does |
|---|---|
| `python3 bin/aroma build linux` | Compile with CMake and Make |
| `python3 bin/aroma build linux --release` | Compile an optimized Release binary |
| `python3 bin/aroma build android` | Build a debug APK with Gradle |
| `python3 bin/aroma build android --release` | Build a signed release APK or AAB |
| `python3 bin/aroma build web` | Compile to WASM with Emscripten |
| `python3 bin/aroma build windows` | Cross-compile a Windows .exe with MinGW-w64 |
| `python3 bin/aroma run linux` | Build and launch on Linux |
| `python3 bin/aroma run android --emu` | Install and launch on an emulator |
| `python3 bin/aroma run web` | Build for Web |
| `python3 bin/aroma run windows` | Launch the Windows build (Wine on Linux) |
| `python3 bin/aroma bundle linux deb appimage` | Package Release build as .deb + .AppImage |
| `python3 bin/aroma bundle linux --format all` | Package every Linux format |
| `python3 bin/aroma bundle windows` | Package a portable `dist/*-win64.zip` bundle |

Check your setup first:

```bash
python3 bin/aroma doctor
```

## Linux Builds

```bash
python3 bin/aroma build linux
python3 bin/aroma run linux
```

The same steps by hand (C projects):

```bash
mkdir build && cd build
cmake ..
make -j$(nproc)
./MyApp
```

The binary name matches your project folder. If `run` cannot find it, open `build/` and launch the binary directly.

Rust projects build through cargo instead: `aroma build linux`
generates `bindings/rust`, builds `libaroma.so` once into
`build/aroma-lib/`, then runs `cargo build` (needs the Rust toolchain).
The first build takes several minutes. See
[Rust Bindings](../Rust-Bindings.md).

## Android Builds

You need JDK 17, an Android SDK platform, build tools, NDK, and CMake. The build asks you to pick versions the first time and saves them.

```bash
# Debug APK
python3 bin/aroma build android

# Signed release APK
python3 bin/aroma build android --release

# App Bundle for Google Play
python3 bin/aroma build android --aab
```

Run on a device or emulator:

```bash
python3 bin/aroma run android --emu
```

For release builds, set up your keystore in the Android project first. Gradle signs the output.

## Web Builds

You need the Emscripten SDK under `vendors/emscripten` or `~/.aroma/vendors/emscripten`.

```bash
python3 bin/aroma build web
python3 -m http.server 8080 --directory build_web
```

Open `http://localhost:8080` in your browser. Output goes to `build_web/`.

## Windows Builds and Bundling

Install a MinGW-w64 cross toolchain (`x86_64-w64-mingw32-gcc`) under
`~/.local/mingw64/usr/bin`, on `PATH`, or point `AROMA_MINGW_BIN` at its
`bin/` directory.

```bash
python3 bin/aroma build windows --release
python3 bin/aroma run windows        # launches with wine64/wine on Linux
python3 bin/aroma bundle windows     # dist/Name-Version-win64.zip
```

`aroma build windows` configures `build_windows/` with a generated MinGW
toolchain file and produces the project `.exe`. `aroma bundle windows`
stages the executable (renamed to the bundle display name) plus runtime
resources and Windows sidecars from `bundle.windows_resources` (or
`bundle.resources_windows`), then writes a portable `zip` (or unpacked
`dir`) under `dist/`. Resource entries accept `src=>dest` to place a source
path at a different location in the bundle.

## Build Flow

```
aroma build <target>
  linux:   CMake, then Make, then a native binary
  windows: CMake with MinGW-w64 toolchain, then a .exe in build_windows/
  android: Gradle, then an APK or AAB
  web:     Emscripten with CMake, then WASM plus JS
```

## Linux Bundling

`aroma bundle linux` mirrors electron-builder / Tauri / CPack coverage on
Linux. It builds a Release binary if needed, stages an AppDir (binary +
`ldd` shared libs excluding host libc + `.desktop` + icons + metainfo), then
produces the requested artifacts under `dist/`.

Packaged launchers also include your runtime resources (`ui/`, `assets/`,
`resources/`, `data/`, fonts, shaders, themes, and locales by default) and run
with the resource root as their working directory. Aroma apps can therefore
keep loading `ui/app.aroma` and `assets/...` with relative paths after
installation.

```bash
# Most common: Debian package + portable AppImage + tarball
python3 bin/aroma bundle linux deb appimage tar.gz

# Everything (AppImage, deb, rpm, Flatpak, Snap, tar.gz/xz/bz2, zip, dir)
python3 bin/aroma bundle linux --format all --out dist

# Reuse the existing build/ binary without rebuilding
python3 bin/aroma bundle linux deb --skip-build

# Override which runtime files/directories are bundled
python3 bin/aroma bundle linux dir --resources "ui,assets,locales"
```

| Format | Output | Tool required |
|---|---|---|
| `appimage` | `Name-Version-x86_64.AppImage` | `appimagetool` (auto-downloaded if missing) |
| `deb` | `pkg_version_arch.deb` | `dpkg-deb` |
| `rpm` | `pkg-version-1.arch.rpm` | `rpmbuild` |
| `flatpak` | manifest + `.flatpak` (if builder present) | `flatpak-builder` (+ `flatpak` for bundle) |
| `snap` | `snapcraft.yaml` + `.snap` (if builder present) | `snapcraft` |
| `tar.gz` / `tgz` | `Name-Version-arch.tar.gz` | `tar` (stdlib) |
| `tar.xz` / `txz` | `Name-Version-arch.tar.xz` | `tar` + `xz` |
| `tar.bz2` / `tbz2` | `Name-Version-arch.tar.bz2` | `tar` (stdlib) |
| `zip` | `Name-Version-arch.zip` | stdlib |
| `dir` | `Name-Version-arch/` unpacked folder | none |

Metadata comes from `aroma.json` (`project.*` plus a `bundle.*` section
created by `aroma create`) with CLI overrides. The app ID defaults to
`project.package`; use `--app-id` to override it. Runtime resources can be
listed as `bundle.resources` (a string or array) or with `--resources`.

```bash
aroma bundle linux deb \
  --name MyApp --package-name myapp --version 1.0.0 \
  --description "My app" --maintainer "Me <me@example.com>" \
  --homepage https://example.com --icon packaging/icon.svg
```

Python projects are not bundleable yet; `aroma bundle` reports a clear error
instead of trying to configure a CMake build. Use `aroma build linux` for
development or bundle a C/Rust project.

`aroma doctor` lists which bundling tools are installed. Formats whose
tools are missing either auto-download (`appimagetool`) or scaffold their
metadata (`packaging/flatpak/*.json`, `snap/snapcraft.yaml`) and print the
manual build command, so `flatpak`/`snap`/`rpm` never silently do nothing.

## Troubleshooting

* `Emscripten SDK not found`: install the SDK in one of the paths above, then retry.
* `No Android SDK platforms found`: install a platform with the SDK Manager and set `ANDROID_HOME`.
* `Not an Aroma project (no android/ directory)`: run the command inside a folder made by `aroma create`.
* `Executable not found. Run 'aroma build linux' first`: build before you run.
* `Rust projects support the Linux desktop target only`: Android and Web are not wired for Rust yet; use a C or Python project for those targets.

## Next Steps

* Learn [Project Creation](Project-Creation-and-Scaffolding.md) to scaffold a new app.
* Explore the [Widget Library](../widget-library/Input-and-Control-Widgets.md) to build your UI.
* Check [Testing and Quality](../Testing-and-Quality.md) for CI setup.
