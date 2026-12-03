---
status: accepted
date: 2026-11-27
deciders: pm
---

# AD: Cross-compile static Windows builds with MXE inside Docker

## Context and Problem Statement

Windows artifacts are built natively in MSYS2 (`windows/Build-WinNative.ps1`,
AppVeyor). They link Qt and all other libraries dynamically and ship the DLLs
next to `hydrogen.exe`. That does not work for the plugin artifacts (CLAP, LV2,
VST3, ADR 0013/0014): a plugin is loaded into a host process that may contain
another Qt, or other plugins with their own Qt. Linux and macOS solve this
with a static Qt using `QT_NAMESPACE` (Justfile `linux-*` and `macos-*`).
When this decision was made, Windows had no such build.

The repository also contained an MXE based cross-compilation setup
(`windows/mxe_installer.sh`, `windows/cross_compile.sh`). It had not been used
for years and no longer worked: it edited MXE's own files with GNU `sed`,
installed into `/opt/mxe` via `sudo`, built the whole Qt 5 meta package,
copied a hard-coded list of DLLs, referred to dead download URLs, and knew
nothing about Qt 6 or the plugins.

## Decision Drivers

* Plugin artifacts for Windows must embed a namespaced static Qt.
* Windows artifacts should be reproducible on any Linux or macOS machine, not
  only on Windows or in CI.
* Both supported Qt major versions (5.15 and 6) have to be buildable.
* The unit tests should run against the cross-compiled binaries.

## Considered Options

1. Static Qt within MSYS2. MSYS2 provides no static, namespaced Qt; it has
   to be built from source on Windows. The AppVeyor cache is too small for
   it, so this only works on a developer's Windows machine.
2. Revive the old MXE scripts on the host. Installs MXE system-wide, depends on
   the host distribution, cannot be used on macOS in practice.
3. MXE with a static target inside a Docker image, pinned to an MXE commit and
   adjusted via MXE's plugin mechanism.

## Decision Outcome

Chosen option 3. Option 1 was implemented later as well, for the release
plugins (`just windows-plugin-*`, `windows/build_static_deps.sh`, see
`DEVELOPERS.md`): it uses a pinned Qt 6.8 LTS and runs on the platform the
plugins are for. Both builds coexist; the MXE one covers what the native one
does not need to (see Consequences).

* `windows/mxe/Dockerfile` builds MXE at a pinned commit for the single
  target `x86_64-w64-mingw32.static` (posix thread model). 32-bit Windows is
  no longer supported.
* `windows/mxe/settings.mk` configures MXE without modifying its sources.
  Adjustments of MXE packages live in `windows/mxe/plugins/{libs,qt5,qt6}`
  (MXE "overrides" plugins). There is one folder per build step, so each step
  is a separate, cacheable image layer.
* Qt 5 (`qtbase`, `qtsvg`, `qttools`) and Qt 6 (`qt6-qtbase`, `qt6-qtsvg`,
  `qt6-qttools`) are built with `QT_NAMESPACE=H2_<MAJOR>_<MINOR>_<PATCH>` of
  the Hydrogen version (`tools/qt_namespace`), the same scheme as
  the macOS build. It is passed to the image build as an argument (`just
  mxe-image`) and recorded in the image. `windows/mxe/build.sh` refuses to
  build a Hydrogen version whose namespace differs from the one of the image.
  Features needing further dependencies (MySQL/PostgreSQL drivers, D-Bus,
  OpenGL, qdoc, Designer, QML tooling) are disabled to cut the build time and
  the number of packages to maintain. OpenSSL stays, since Qt 5
  has no other TLS backend on Windows.
* CppUnit, PortMidi, and Rubber Band are replaced by the versions used in the
  macOS build. The ones of MXE are too old (no C++17 support, no PortMidi 2
  API).
* Hydrogen, its core library, and the plugins are linked statically
  (`WANT_SHARED=0`). The results only import DLLs shipped with Windows, which
  `tools/check_windows_portable` verifies.
* JACK is disabled: it can only be linked dynamically against the DLL of the
  installed JACK server.
* The image contains Wine and NSIS. `just mxe-*` drives configure, build,
  unit tests (via Wine, `CMAKE_CROSSCOMPILING_EMULATOR`), the portability
  check, and the installer.

### Consequences

* Good: Windows plugin artifacts with an isolated Qt can be built on any
  machine running Docker, for both Qt 5 and Qt 6.
* Good: Besides the plugins, it builds the whole application and its NSIS
  installer statically and runs the unit tests using Wine, so Windows
  specific breakage can be caught without a Windows machine.
* Neutral: There are now two static Windows builds to maintain. Both use Qt
  6.8 LTS, but they differ in the toolchain (MXE's GCC vs. MSYS2 UCRT64) and
  the C runtime (msvcrt vs. UCRT). The release plugins come from the native
  one.
* Bad: MXE's own Qt 6 (6.12 at the pinned commit) is not used, so that all
  static builds share the same Qt version. `plugins/qt6/overrides.mk` pins Qt
  6.8 LTS instead, so the Qt 6 recipes of MXE have to be checked against that
  version when bumping the MXE commit.
* Good: The installer no longer carries dozens of DLLs that have to be
  collected by hand.
* Bad: The first image build takes several hours. Bumping the MXE commit
  requires checking the overrides against the changed recipes.
* Bad: Wine is not Windows. Passing unit tests under Wine do not replace
  testing on Windows (the native MSYS2 pipeline stays).
* Neutral: Windows users of the MXE artifacts cannot use JACK. The MSYS2
  artifacts still support it.

## More Information

* MXE plugin mechanism: `plugins/README.md` within the MXE repository.
* Linux/macOS counterparts: Justfile `linux-*` and `macos-*`,
  `linux/build_static_deps.sh` and `macos/build_universal_deps.sh`.
* Native Windows counterpart: Justfile `windows-plugin-*`,
  `windows/build_static_deps.sh`.
* [ADR 0039](0039-windows-plugin-editor-and-system-data-lookup.md): how the
  Windows plugins locate their editor and the system data folder.
