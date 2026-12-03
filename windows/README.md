# Building for Windows

## Compiling on Windows

Using the **PowerShell** script `Build-WinNative.ps1` you can compile Hydrogen
on Windows natively. Note that you need to setup an
[MSYS2](https://www.msys2.org/) environment first (the UCRT64 one).

You have the following options available:
- `build`: compile all sources
- `test`: run all unit tests
- `installdeps`: install all MSYS2 package required for compilation
- `installdeps -qt5`: install all MSYS2 package required for Qt5 compilation
- `deploy`: create a `.exe` from the compiled sources (it will be located within
  the `build/` folder)
- `qt5`: configure the build process to use Qt5 instead of Qt6 (default)

## Building the plugins with a static Qt

`build_static_deps.sh` and `package_plugins.sh` belong to the static
Windows plugin pipeline, the counterpart of the macOS one. Together with
the `windows-plugin-*` recipes of the `Justfile` they build the CLAP, LV2
and VST3 plugins against a custom **static** Qt (namespace
`H2_<MAJOR>_<MINOR>_<PATCH>`, see `tools/qt_namespace`) so
the plugin DLLs are self-contained and can not clash with the Qt of a
plugin host. They are not used by the regular application build above.

- `build_static_deps.sh`: downloads, verifies (sha256) and builds every
  third-party dependency - including Qt itself - as a static library from
  pinned sources for x86_64/ucrt64. Windows counterpart of
  `macos/build_universal_deps.sh`; must be run from an "MSYS2 UCRT64"
  shell. Finished libraries are skipped via stamp files.
- `package_plugins.sh`: packages the installed plugin bundles as three
  separate zip files - one per format, so users only download the one
  their host needs. The zip is written by `powershell.exe
  Compress-Archive`.

The complete flow - prerequisites, build steps, output locations - is
documented in `DEVELOPERS.md`, section "Static Windows Plugins"; `just
windows-plugin` runs it from start to finish.

## Cross-compiling on Linux or macOS

Statically linked 64-bit builds of Hydrogen and its plugins (CLAP, LV2, VST3)
can also be cross-compiled using [MXE](https://mxe.cc) inside a Docker image,
without a Windows machine. Unlike the plugin pipeline above, it builds the
whole application including the NSIS installer, against Qt 6 or Qt 5, and
runs the unit tests using Wine. The plugins of a release are built by the
native pipeline above (see "Making A Release" in `DEVELOPERS.md`).

The resulting binaries only depend on DLLs shipped with Windows and embed a
Qt using the `H2_<MAJOR>_<MINOR>_<PATCH>` namespace of the Hydrogen version
(`tools/qt_namespace`), so the plugins do not clash with the Qt of a plugin
host. JACK is not supported in these builds.

Requirements: Docker (or podman via `MXE_DOCKER=podman`),
[just](https://github.com/casey/just), and the plugin submodules (`git
submodule update --init`). The image has to run x86_64 code, which works on
Apple Silicon via Rosetta (e.g. `colima start --vm-type vz --vz-rosetta`).

```bash
just mxe-image    # Build the image (several hours the first time)
just mxe-build    # Configure, compile, and stage into dist-mxe-qt6/
just mxe-test     # Unit tests and CTest suite using Wine
just mxe-check    # Verify the binaries only import Windows system DLLs
just mxe-package  # NSIS installer in build-mxe-qt6/
just mxe-deploy   # Copy the build onto a Windows machine via SSH
```

`just mxe` runs all steps in one go, `just mxe-shell` opens a shell inside the
image, and `just mxe-clean` removes the build directory and staging prefix.
Set `MXE_QT=5` to build against Qt 5 instead of Qt 6 (both are part of the
image). After the version in `CMakeLists.txt` changed, `just mxe-build` asks
for a new `just mxe-image`, which only rebuilds the Qt layers.

`just mxe-deploy` puts the staged build in place on a Windows machine in
the local network, e.g. a slow test laptop, given as
`MXE_DEPLOY_HOST=[user@]host`. The editor and its data go into
`%LOCALAPPDATA%\Programs\Hydrogen`, where the plugins look for an installed
editor, and the plugins into the per-user CLAP, VST3 and LV2 folders (the same
ones `just windows-plugin-install` uses). Close Hydrogen and any DAW using
the plugins first: Windows does not allow replacing loaded binaries. The
machine needs the OpenSSH server shipped with Windows (keeping `cmd.exe` as
its shell) and key based login:

```powershell
# PowerShell as administrator
Add-WindowsCapability -Online -Name OpenSSH.Server~~~~0.0.1.0
Start-Service sshd; Set-Service sshd -StartupType Automatic
```

Add your public key to `%USERPROFILE%\.ssh\authorized_keys`, or to
`%ProgramData%\ssh\administrators_authorized_keys` for accounts of the
Administrators group. A Hydrogen of the same version installed in
`C:\Program Files` may be picked as editor instead; set the user environment
variable `HYDROGEN_EDITOR_PATH` to the deployed `hydrogen.exe` in that case.

Running the unit tests on Apple Silicon has limitations:

- Under Rosetta, the IPC test suites (e.g. `IpcRoundTripTest`,
  `EngineSessionTest`) crash with `rosetta error: invalid gdt selector index`.
  They pass when the VM emulates x86_64 using QEMU instead (with colima:
  `colima ssh -- sudo sh -c 'echo 0 > /proc/sys/fs/binfmt_misc/rosetta; echo
  1 > /proc/sys/fs/binfmt_misc/qemu-x86_64'`, reverse to switch back).
- Emulation can make timing-sensitive tests fail:
  `IpcRoundTripTest::testSongRoundTrip` exceeds its timeout under QEMU, and
  `MidiActionTest::testBeatCounterAction` occasionally fails under Rosetta.

The MXE setup lives in [mxe/](mxe/):

- `Dockerfile`: MXE at a pinned commit, the dependencies, NSIS, and Wine.
- `settings.mk`: MXE configuration (target, packages).
- `plugins/{libs,qt5,qt6}/overrides.mk`: Hydrogen specific adjustments of MXE
  packages (minimal Qt, newer CppUnit/PortMidi/Rubber Band, MP3 support).
- `run.sh`: runs a command inside the image with the repository mounted.
- `build.sh`: the build steps executed inside the image.

See [ADR 0040](../docs/decisions/0040-static-mxe-windows-cross-build.md) for
the background.
