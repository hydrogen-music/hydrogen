# DEVELOPER INFO

1. [Coding Conventions](#coding-conventions)
2. [Commiting Your Code](#commiting-your-code)
3. [Making A Release](#making-a-release)

## Coding Conventions

We are aware of the fact that not the whole codebase uses the same conventions at the moment.
But we would like to establish the following rules, based on best practices. The numbering has no deeper meaning,
its just for referencing the items.

1. Use the tabs for indentation. Set the tabwidth of your editor to `4`.

2. Allow extra space within parentheses, like this:

    ``` c++
    while ( !done ) {
        foo();
    }
    ```

3. Please don't refactor our code because you just don't like its style or you think that things could be
   just a little bit better if reformat the code to fit your style.

4. Use curly braces for all if statements, even one liners. We don't need to minimize the lines of code.

    Good:
    ```c++
    if ( a ) {
        doB();
    }
    ```

    Error prone:
    ```c++
    if( a ) doB();
    
    if ( a )
        doB();
    ```

5. Method names follow the camel case naming scheme, starting with a lowercase letter.

    Example:
    ```c++
    void doB( int * myArgument );
    ```

7. Use speaking and self-explaining names for your variables (exception: loop-variables). We don't need to use short
   likes _i_, _n_, _aux_ etc...

8. Prepend pointer types with a `p` (for example: pMySample), floats with an `f`, integer types with an `n` and 
   members of a class with an `m_` (for example: m_pEngine)

9. Use `auto` or range-based for loops to make iterations on container classes more readable

10. The singleton pattern is quite over-used in Hydrogen. If you're adding new classes / servers, 
   please take a moment to consider if it really has to be a singleton.

11. Maximum line length is 80 chars

12. Hydrogen is a cross platform application, which needs to be build on a great range of architectures and operating systems.
    Use only C++17 features and do not use any platform specific compiler extensions without the need to do so.

## Commiting Your Code

The easiest way to participate in the development of hydrogen is to create a fork at github and create a pull request
from your changes.

Please take the following things into account:

1. If you want to send us a bug fix, please include only the commits which are part of the bug fix. Do *not* mix in new
features or refactor code.

2. You can reference the github issue number in your pull request if you want to fix a bug which is already known in our bugtracker

## Notes on Plugin Release

Our plugin release should be build of the release tags.

But this is not done within our AppVeyor Pipeline. The reason for this is our
underlying Qt toolkit. Although the plugin is a headless version of the Hydrogen
engine starting the GUI in an external process, it still uses some parts of the
Qt library. In case the version between plugin and host (or another plugin)
mismatch, e.g. Qt5 and Qt6, the host process would crash due to a symbol clash.
In order to prevent this the release plugins are built against a static Qt
with a dedicated namespace derived from the release version
(`tools/qt_namespace`).

Since we already maxed out our cache usage within AppVeyor, we can not build a
static version of Qt in there without wasting too much resources. The plugin
artifacts are therefore built locally, from pinned sources, using the
`linux-*`, `macos-*`, and `windows-plugin-*` recipes of the
[Justfile](Justfile) (see the sections below).

**Attention**: Only the plugins are built with static Qt. The `hydrogen` binary must
not be built statically! The universal macOS bundles described below and the
Windows cross builds (see [windows/README.md](windows/README.md#cross-compiling-on-linux-or-macos))
are the only exceptions.

## Universal macOS Bundles

Our AppVeyor pipeline only produces x86_64 macOS artifacts linked against
Homebrew. Portable, universal (arm64 + x86_64) bundles of both the application
and the plugins are built locally using the `macos-*` recipes of the
[Justfile](Justfile) instead.

Regular users and everyday development are not affected by this: `build.sh`
still builds Hydrogen for the architecture of the machine (arm64 or x86_64)
against the libraries installed via Homebrew.

### How it works

Homebrew packages are built for a single architecture and the latest macOS
release only. Therefore, all dependencies - Qt included - are built from pinned
sources by [macos/build_universal_deps.sh](macos/build_universal_deps.sh):

- Qt 6.8 LTS (qtbase, qtsvg, qttools) as a static, universal build with the
  `H2_MAJOR_MINOR_PATCH` namespace.
- libogg, libvorbis, FLAC, opus, mpg123, LAME (MP3 support), libsndfile,
  libarchive, Rubber Band, and CppUnit (unit tests only) as static libraries.
  They are built once per architecture and merged using `lipo`.

Since everything is linked statically, the resulting bundles only depend on
libraries shipped with macOS and run on every Mac with `MACOS_TARGET` (default:
macOS 12, the oldest release supported by Qt 6.8) or newer.

JACK is disabled in these builds. On macOS it can only be linked dynamically
and the app would refuse to start on systems without JACK installed. PortAudio,
PortMidi, and OSC are disabled as well. CoreAudio and CoreMIDI are used instead.

### Prerequisites

- Xcode or the Command Line Tools (`xcode-select --install`)
- `cmake`, `pkg-config`, and `just` (e.g. via Homebrew; they are only used as
  tools, nothing is linked against Homebrew)
- Rosetta for running the x86_64 unit tests (`softwareupdate --install-rosetta`)
- The plugin submodules (`git submodule update --init`)

### Workflow

```bash
just macos-deps       # Build Qt and all libraries (~1h the first time)
just macos-universal  # Build, stage into dist-universal/ and verify the bundles
just macos-test       # Unit tests for arm64 and x86_64 (via Rosetta) + CTest suite
just macos-install    # Install into /Applications and ~/Library/Audio/Plug-Ins
just macos-dmg        # Create build-universal/Hydrogen-<version>-universal.dmg
```

`just macos` runs the first three steps in one go and `just macos-clean` removes
the build directory and the staged bundles (but keeps the dependencies).

All settings are defined at the top of the [Justfile](Justfile) and can be
overridden using environment variables of the same name:

| Variable           | Default                                   | Purpose                                          |
|--------------------|-------------------------------------------|--------------------------------------------------|
| `MACOS_SOURCE_DIR` | `~/software/src`                          | Downloaded tarballs, sources and their builds    |
| `MACOS_TARGET`     | `12.0`                                    | Oldest supported macOS release                   |
| `MACOS_DEPS_DIR`   | `~/software/h2-macos-universal-<target>` | Static Qt and libraries                          |
| `MACOS_BUILD_DIR`  | `build-universal`                         | CMake build directory                            |
| `MACOS_PREFIX`     | `dist-universal`                          | Staged `bin/hydrogen.app` and `lib/{clap,lv2,vst3}` |
| `MACOS_APP_DIR`    | `/Applications`                           | Destination of `macos-install`                   |

```bash
# e.g. keep the sources on an external drive
MACOS_SOURCE_DIR=/Volumes/scratch/h2-src just macos-deps
```

### Verification

`macos-universal` and `macos-test` run
[tools/check_macos_portable](tools/check_macos_portable) on the staged bundles.
It fails if any binary

- lacks an arm64 or x86_64 slice,
- requires a macOS release newer than `MACOS_TARGET`,
- links against a library not shipped with macOS (e.g. from Homebrew),
- carries an rpath pointing outside of its bundle,
- has a missing or invalid code signature, or
- if the app does not declare `LSMinimumSystemVersion`.

The check is not part of the regular CTest suite, so builds via `build.sh` are
not affected.

The bundles are only signed ad hoc (Apple Silicon does not run unsigned code)
and are not notarized. Downloaded copies have to be released from quarantine
(right click > Open, or `xattr -dr com.apple.quarantine <bundle>`).

### Updating a dependency

Adjust the version, URL, and SHA-256 sum in the `SOURCES` list of
[macos/build_universal_deps.sh](macos/build_universal_deps.sh) and run `just
macos-deps` again. Each dependency is rebuilt once its version changes.

The macOS job of our AppVeyor pipeline uses the same script, too. Homebrew does
not publish bottles for Intel Macs (all AppVeyor macOS workers) anymore and
would compile every package - Qt included - from source. Instead, the job uses
the Qt shipped with the image and builds the remaining libraries via
`build_universal_deps.sh -a x86_64 -n` (single architecture, no Qt). They are
stored in the AppVeyor build cache, which is invalidated each time the script
changes. Since AppVeyor only saves the cache for successful builds, the first
build after such a change builds the libraries (about five minutes) as well as
Hydrogen.

## Static Windows Plugins

Our AppVeyor pipeline builds the Windows plugins against the shared Qt of the
MSYS2 repositories. This is fine for development and testing but not for a
release: the host process (a DAW, or another plugin loaded into the same
process) may use a different Qt version and crash due to a symbol clash.
Release plugins are therefore built locally against a static Qt with the
dedicated namespace, using the `windows-plugin-*` recipes of the
[Justfile](Justfile). Only the plugin bundles are distributed this way; they
are offered as three individual downloads (CLAP, LV2, and VST3) so users can
pick the format their host supports. They are built for 64-bit Windows only
and require Windows 10 or newer.

Without a Windows machine, statically linked plugins (and the whole
application) can be cross-compiled on Linux or macOS using MXE instead (see
[windows/README.md](windows/README.md#cross-compiling-on-linux-or-macos)).
Its Qt 6 is pinned to the same Qt 6.8 LTS as below, but built by MXE with
its own toolchain and C runtime.

### How it works

Exactly like the macOS bundles above, all dependencies - Qt included - are
built from pinned sources by
[windows/build_static_deps.sh](windows/build_static_deps.sh), executed
inside an MSYS2 UCRT64 shell:

- Qt 6.8 LTS (qtbase, qtsvg, qttools) as a static build with the
  `H2_MAJOR_MINOR_PATCH` namespace. The additional `-static-runtime` option
  of the Windows Qt build links the MinGW runtime statically, so the plugin
  binaries do not depend on any compiler DLLs. The Microsoft UCRT remains
  the only dynamic dependency; it ships with Windows 10 and later.
- zlib, libogg, libvorbis, FLAC, opus, mpg123, LAME (MP3 support),
  libsndfile, libarchive, Rubber Band, and CppUnit (unit tests only) as
  static libraries, using the same versions and SHA-256 sums as the macOS
  build.

Already-built dependencies are skipped (stamp files in
`<deps-dir>/.stamps`), so subsequent runs only rebuild what changed.

JACK, PortAudio, and PortMidi are disabled in these builds. The plugin
renders audio through the callbacks of its host; standalone drivers would
only add more DLLs to the plugin binaries.

The editor is not affected by any of this: it is the dynamically linked
`hydrogen.exe` of the regular installer, launched as a separate process
when the user opens the plugin UI (see
[docs/decisions/0016-out-of-process-plugin-ui.md](docs/decisions/0016-out-of-process-plugin-ui.md)).
The `hydrogen.exe` staged by `windows-plugin-install` is an internal
byproduct for local testing - the plugin finds its editor right next to
itself - and is not part of the downloaded archives.

### Prerequisites

- [MSYS2](https://www.msys2.org) with an up-to-date UCRT64 environment:
  `pacman -S mingw-w64-ucrt-x86_64-toolchain mingw-w64-ucrt-x86_64-cmake
  mingw-w64-ucrt-x86_64-make mingw-w64-ucrt-x86_64-pkgconf`
- `just` (a Windows binary is available on
  [GitHub](https://github.com/casey/just#installation))
- The plugin submodules (`git submodule update --init`)

### Workflow

All commands are run inside an MSYS2 UCRT64 shell (the recipes use its
`bash`, `cmake`, and `g++`).

```bash
just windows-plugin-deps      # Build Qt and all libraries (several hours the first time)
just windows-plugin-build     # Build the plugins against the static Qt
just windows-plugin-test      # Unit tests + plugin CTest suite
just windows-plugin-install   # Stage into dist-plugins-win/
just windows-plugin-package   # Create the three download archives
just windows-plugin           # All of the above in one go
just windows-plugin-clean     # Remove the build directory
```

`just windows-plugin-clean` removes the build directory (but keeps the
dependencies).

All settings are defined at the top of the [Justfile](Justfile) and can be
overridden using environment variables of the same name:

| Variable          | Default                      | Purpose                                             |
|-------------------|------------------------------|-----------------------------------------------------|
| `WIN_SOURCE_DIR`  | `~/software/src-win-static`  | Downloaded tarballs, sources and their builds       |
| `WIN_DEPS_DIR`    | `~/software/h2-win-static`   | Static Qt and libraries                             |
| `WIN_BUILD_DIR`   | `build-plugins-win`           | CMake build directory                               |
| `WIN_PREFIX`      | `dist-plugins-win`            | Staged `hydrogen.exe` and `clap/`, `lv2/`, `vst3/`  |

On Windows the install prefix is flat: `hydrogen.exe` and the plugin folders
sit next to each other in `<prefix>` (`H2_BIN_PATH`/`H2_LIB_PATH` in
[CMakeLists.txt](CMakeLists.txt)), the same layout the NSIS installer uses.

### Archives

`windows-plugin-package` writes one archive per format into
`<prefix>/packages/`, so users can download only the format they need:

- `Hydrogen-<version>-win64-clap.zip` (extract to `%CommonProgramFiles%\CLAP`)
- `Hydrogen-<version>-win64-lv2.zip` (extract to `%APPDATA%\LV2`)
- `Hydrogen-<version>-win64-vst3.zip` (extract to `%CommonProgramFiles%\VST3`)

Each archive contains the plugin bundle(s) of its format and a `README.txt`
with these paths and a licensing note: the bundle embeds a statically
linked Qt 6.8 (LGPLv3); the Qt sources and the build scripts used to produce
it are part of this repository. The `<version>` is derived from
`VERSION_MAJOR`/`VERSION_MINOR`/`VERSION_PATCH` in
[CMakeLists.txt](CMakeLists.txt) - the same numbers the release process
adjusts for the namespace of the static Qt.

### Verification

`windows-plugin-test` runs the full unit test suite with the plugins
linked against the namespaced static Qt - compiling the sources against
that Qt is itself the namespace check (a Qt class forward declaration
outside `QT_BEGIN_NAMESPACE` only breaks in this build) - followed by the
same conformance tests the AppVeyor Windows job runs (`clap-validate`,
`lv2-smoke`, `lv2lint`, `vst3-smoke`, and `PluginUiSmoke`). The
symbol-hygiene and `vst3-validate` tests are UNIX-only: their map-file
tooling does not exist on Windows.

### Updating a dependency

Adjust the version, URL, and SHA-256 sum in the `SOURCES` list of
[windows/build_static_deps.sh](windows/build_static_deps.sh) and run `just
windows-plugin-deps` again. Each dependency is rebuilt once its version
changes.

## Static Linux Plugins

The release plugins are built against a static Qt with the dedicated
namespace, using the `linux-*` recipes of the [Justfile](Justfile) - for the
same reason as on macOS and Windows: the host process (a DAW, or another
plugin loaded into the same process) may use a different Qt version and
crash due to a symbol clash. The resulting bundles are self-contained except
for the X11 client stack (see below), so they load on any Linux distribution,
including headless plugin hosts.

### How it works

Exactly like the macOS and Windows builds above, all dependencies - Qt
included - are built from pinned sources by
[linux/build_static_deps.sh](linux/build_static_deps.sh):

- Qt 6.8 LTS (qtbase, qtsvg, qttools) as a static build with the
  `H2_MAJOR_MINOR_PATCH` namespace. Every optional library Qt could pick up
  from the distribution (glib, systemd, ICU, OpenSSL, OpenGL, Vulkan, ...) is
  disabled or replaced by a bundled copy, so the bundles carry no hidden
  dependency on optional desktop libraries.
- zlib, libogg, libvorbis, FLAC, opus, mpg123, LAME (MP3 support),
  libsndfile, libarchive, Rubber Band, and CppUnit (unit tests only) as
  static, position-independent libraries - they end up inside the shared
  plugin bundles - using the same versions and SHA-256 sums as the macOS
  and Windows builds.

One deliberate exception: the X11 client stack of the build machine (libxcb,
xkbcommon, fontconfig, freetype) stays a dynamic dependency of the bundles.
Those libraries exist to integrate with the running desktop (fontconfig
reads its fonts, xcb speaks to its X server), so bundling them would defeat
their purpose - and they ship with every desktop distribution.

Already-built dependencies are skipped (stamp files in
`<deps-dir>/.stamps`), so subsequent runs only rebuild what changed.

JACK, ALSA, PulseAudio, PortAudio, PortMidi, and OSC are disabled in these
builds. The plugin renders audio through the callbacks of its host; the
system's driver libraries would end up in the bundles' `DT_NEEDED` and a
host without them could not even load the bundle.

### Prerequisites

- The GCC toolchain (`gcc`, `g++`), `make`, `cmake` (>= 3.23), `pkg-config`,
  `patch`, and `curl`
- The X11 client development packages (Debian/Ubuntu: `libxcb*-dev
  libxkbcommon-dev libxkbcommon-x11-dev libfontconfig1-dev
  libfreetype-dev`)
- `just` ([GitHub](https://github.com/casey/just#installation))
- The plugin submodules (`git submodule update --init`)

### Workflow

```bash
just linux-deps      # Build Qt and all libraries (~1-2h the first time)
just linux-build     # Build the plugins against the static Qt
just linux-test     # Unit tests + CTest suite
just linux-install   # Stage into dist-linux/ and deploy to ~/.clap, ~/.lv2, ~/.vst3
just linux           # All of the above in one go
just linux-clean     # Remove the build directory and the staging prefix
```

All settings are defined at the top of the [Justfile](Justfile) and can be
overridden using environment variables of the same name:

| Variable           | Default                       | Purpose                                           |
|--------------------|-------------------------------|---------------------------------------------------|
| `LINUX_SOURCE_DIR` | `~/software/src-linux-static` | Downloaded tarballs, sources and their builds     |
| `LINUX_DEPS_DIR`   | `~/software/h2-linux-static`  | Static Qt and libraries                           |
| `LINUX_BUILD_DIR`  | `build-linux`                 | CMake build directory                             |
| `LINUX_PREFIX`     | `dist-linux`                  | Staged `bin/hydrogen` and `lib/{clap,lv2,vst3}`   |

### Verification

`linux-test` runs the full unit test suite with the plugins linked against
the namespaced static Qt - compiling the sources against that Qt is itself
the namespace check (a Qt class forward declaration outside
`QT_BEGIN_NAMESPACE` only breaks in this build) - followed by the full
CTest suite: the GUI smoke test, the plugin conformance tests
(`clap-validate`, `lv2-smoke`, `lv2lint`, `vst3-smoke`, and `PluginUiSmoke`)
whenever their validator binaries are available (see `build.sh`'s `deps`
command), and the UNIX-only `symbol-hygiene` and `vst3-validate` tests
(their map-file tooling does not exist on Windows). The one exception is
`NetworkTest`: the static Qt is built without OpenSSL, and Linux - unlike
macOS and Windows, whose OS-native TLS backends (SecureTransport,
SChannel) keep the ssl feature on - then does not declare `QSslSocket` at
all, so the test is left out of the suite (see
`src/tests/CMakeLists.txt`).

### Updating a dependency

Adjust the version, URL, and SHA-256 sum in the `SOURCES` list of
[linux/build_static_deps.sh](linux/build_static_deps.sh) and run `just
linux-deps` again. Each dependency is rebuilt once its version changes.

## Making A Release

Transitioning the code to remove some of the development hooks in
order to make a release has several, easy-to-forget steps.  They are:

  1. Set the version

     a. Configure the correct version in [CMakeLists.txt](CMakeLists.txt)

     b. Update [CHAMGELOG.md](CHAMGELOG.md)

     c. Check if nothing has changed and update version and date in
        [linux/h2cli.1](linux/h2cli.1), [linux/h2player.1](linux/h2player.1),
        and [linux/hydrogen.1](linux/hydrogen.1)

     d. Update the `TARGET_VERSION` variable in [.appveyor.yml](.appveyor.yml)
 
     e. In default config file [data/hydrogen.default.conf](data/hydrogen.default.conf)

     f. Rebuild the static Qt builds (`just linux-deps`, `just macos-deps`,
        `just windows-plugin-deps`, `just mxe-image`). Their `QT_NAMESPACE`
        is derived from the version (`tools/qt_namespace`), so only Qt
        itself is rebuilt.

  2. Check whether pinned versions of static libraries are still up to date
     (`linux/build_static_deps.sh`, `macos/build_universal_deps.sh`,
     `windows/build_static_deps.sh`, `MXE_COMMIT` in `windows/mxe/Dockerfile`
     and `windows/mxe/plugins/*/overrides.mk`). The Qt 6 version is pinned in
     all three places and should stay the same.

  3. Run `src/gui/src/about_dialog_contributor_list_update.sh
     GIT_TAG_OF_LAST_RELEASE HEAD` to update the list of recent
     contributors.

  4. Add a corresponding version tag in the documentation and update
     the submodule in [data/doc](data/doc).

  5. Commit your changes.

  6. Create a dedicated branch containing the suffix `-artifacts`, like
     `releases/1.2.2-release-artifacts`, and manually set in `CMakeLists.txt`
     the `IS_DEVEL_BUILD` variable to "false" and ensure `DISPLAY_VERSION` does
     not have a suffix as well as removing the lines from the Windows pipeline
     in `.appveyor` tweaking the `DISPLAY_VERSION` variable according to tag and
     commit id. When pushing this branch to Github, our AppVeyor pipeline will
     create release artifacts for Linux, macOS, and Windows.
	 
	 Note that this does not include any plugins. Since these have to be build
     against a static Qt with a dedicated namespace, they can not be compiled in
     our current pipeline and have to build locally. The Linux plugin
     bundles are built, tested, and deployed into the per-user plugin
     folders locally using `just linux` (see [Static Linux
     Plugins](#static-linux-plugins)). The universal macOS disk image
     containing both the application and the plugins is created locally
     using `just macos` and `just macos-dmg` (see [Universal macOS
     Bundles](#universal-macos-bundles)). The individual Windows plugin
     archives are created locally using `just windows-plugin` (see [Static
     Windows Plugins](#static-windows-plugins)).

  7. Call your friends.  Have a party.  Be sure to tests the artifacts
     on as many systems as possible.  Be sure to install and uninstall
     them, too.

  8. If the release passes these "internal" tests, add new version,
     date, `CHANGELOG.md` updates as well as the release artifacts including
     their SHA256 sums to [linux/org.hydrogenmusic.Hydrogen.metainfo.xml.in](linux/org.hydrogenmusic.Hydrogen.metainfo.xml.in)
     and run `make` in [linux](linux)

  9. Tag the release.  Remember, after tagging the release you may not
     commit changes to the tag.

      ```bash
      git tag -a 0.9.4 -m "Tagging 0.9.4"
      git push origin 0.9.4
      ```

  10. In case the release is a new major or minor version, also create
     a dedicated release branch, like `releases/1.2`.

  11. Create a Github release, incorporating binary packages, source
      package, tag and release announcement.

  12. Upload the release artifacts to
      [SourceForge](https://sourceforge.net/projects/hydrogen/files/Hydrogen/)
      and make them the default download for all supported platforms.

  13. Add the new download links to the `README.md` on the `main` branch as well
      as the Download section of the hydrogen-music.org web page.

  14. Make release announcements on
      - hydrogen-users@lists.sourceforge.net
      - [hydrogen-music.org](https://github.com/hydrogen-music/hydrogen-music)

  15. Update third party repos. Make a PR against:
      - Flatpak: https://github.com/flathub/org.hydrogenmusic.Hydrogen/
