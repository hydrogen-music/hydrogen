---
status: accepted
date: 2026-11-29
deciders: pm
---

# AD: Resolve the editor and the system data folder via the installed app on Windows

## Context and Problem Statement

This is the Windows counterpart of the macOS resolution anchored on the
installed application (ADR 0038): a plugin host passes no command line
options, so a plugin instance has to find

1. the **editor binary** it launches in a separate process
   (`HydrogenPlugin::resolveEditorBinary`), and
2. the shared **system data folder** — shipped drumkits, demo songs, the
   default `hydrogen.conf`, translations (`HydrogenPlugin::resolveSystemDataPath`
   feeding `Filesystem::bootstrap`).

On Linux both have a fixed system location (`<prefix>/bin/hydrogen`,
`<prefix>/share/hydrogen/data`), and the plugin finds the editor by walking up
from its own install location. On Windows neither works:

* Hosts load plugins from the per-user `Common` conventions
  (`%LOCALAPPDATA%\Programs\Common\{CLAP,VST3}`, `%APPDATA%\LV2`) or their
  machine-wide equivalents. The editor is installed elsewhere — the NSIS
  installer (CPack) puts it at `C:\Program Files\Hydrogen\hydrogen.exe` — so
  the walk-up never reaches it and the plugin falls back to `hydrogen.exe`
  on `PATH`, which a DAW started from the Start menu does not have.
* `Filesystem::bootstrap` derives the Windows system data folder from
  `QCoreApplication::applicationDirPath()`. Inside a plugin that is the
  *host's* executable folder, not Hydrogen's, so the shipped data is never
  found unless `$HYDROGEN_SYS_DATA_PATH` is set.

On Windows the shipped data lives with the installed application —
`hydrogen.exe` and the `data` folder side by side in the install folder —
which is the one place it exists (the same self-contained layout the
packaging scripts stage and the NSIS installer ships).

## Decision Drivers

* The macOS decision drivers apply unchanged (ADR 0038): shared data in
  exactly one place, never searched relative to the plugin; the editor stays
  the regular application; the version handshake remains the hard guarantee;
  the resolution must stay unit-testable; a platform's code is kept behind
  its own `#ifdef` so other platforms keep their behaviour.
* The Windows install locations are conventions, not APIs: the NSIS root
  (`CPACK_NSIS_INSTALL_ROOT "$PROGRAMFILES64"`, `CPACK_PACKAGE_INSTALL_DIRECTORY
  "Hydrogen"`), its 32-bit flavor, and the per-user `Programs` convention.

## Considered Options

1. **Anchor both lookups on the installed executable** — probe the
   conventional install locations for `hydrogen.exe` and use the `data`
   folder next to it.
2. **Ship the data inside every plugin folder.** Same objection as on macOS:
   three copies (CLAP, VST3, LV2) violate the single-location rule.
3. **A shared `%ProgramData%\Hydrogen\data`.** Requires an admin installer
   beyond the current one and splits the data from the application.
4. **Require `$HYDROGEN_EDITOR_PATH` / `$HYDROGEN_SYS_DATA_PATH`.** Status
   quo workaround; not something to ask DAW users for.

## Decision Outcome

Chosen option: **1, anchor both lookups on the installed executable**, as
the direct mirror of the macOS decision.

### Editor resolution (`resolveEditorBinary`)

Precedence (unchanged first steps, the new Windows step before the `PATH`
fallback):

1. explicit override (persisted via `setEditorBinary`, ADR 0022),
2. `$HYDROGEN_EDITOR_PATH`,
3. walk up from the plugin's install location (`setEditorSearchDir`) —
   covers the staged flat layout, where `hydrogen.exe` sits next to the
   `clap/`, `lv2/` and `vst3/` folders,
4. **Windows only:** the installed executables — `Hydrogen\hydrogen.exe`
   under `%ProgramFiles%`, `%ProgramFiles(x86)%` and
   `%LOCALAPPDATA%\Programs`. A candidate whose version resource
   `ProductVersion` equals the plugin's version is preferred over one that
   does not, so a stale release is not picked over a fresh per-user
   install by accident; the version handshake remains the hard guarantee,
5. `hydrogen.exe` on `PATH`.

The installed-executable list is injectable (the 3-argument
`resolveEditorBinary` overload), so tests can feed fixture executables
instead of the real system.

### Version resource

macOS reads the editor's version from the app bundle's
`CFBundleShortVersionString`. Windows has no such sidecar, so the version
resource (ADR template `windows/version.rc.in`, configured by CMake from
the same `VERSION_MAJOR/MINOR/PATCH/SUFFIX` variables) is embedded into
`hydrogen.exe` — and the tests binary, whose copy serves as the
version-matching fixture. `ProductVersion` is the exact string
`bundleVersion()` builds (`MAJOR.MINOR.PATCH[-SUFFIX]`, no git revision),
read through `version.dll` (`WinInstalledApps::read`). An executable
without the resource stays a usable, unpreferred candidate.

### System data resolution (`resolveSystemDataPath`)

1. `$HYDROGEN_SYS_DATA_PATH`,
2. **Windows only:** the `data` folder next to the resolved editor binary,
   if readable — the NSIS install layout as well as the staged flat
   layout,
3. empty — the `Filesystem` platform default.

Tying the shipped data to the installed application is by design, for the
same reasons as on macOS: the shipped data is only the starting point and
fallback; user content lives in the user data folder.

### First boot and an unresolvable system data folder

Unchanged from ADR 0038: an unresolvable folder is a warning, never an
error; first boot creates the user folder tree and the user-level
`hydrogen.conf` through the regular locked, merged `Preferences::save()`
path (ADR 0023). The `PluginFirstBoot*` CTests already pin
`HYDROGEN_SYS_DATA_PATH` and `HYDROGEN_EDITOR_PATH`, so they stay hermetic
against a Hydrogen installed on the build machine.

## Consequences

* Good: a plugin deployed to the per-user conventions finds the editor and
  the shipped data without any environment setup, as long as the
  application is installed.
* Neutral: the staged flat layout (packaging scripts) resolves the
  editor via the walk-up once the format shim has supplied the search
  dir, but at bootstrap time — when the data folder is derived — only the
  environment and the installed app are known. Without an installed
  application the staged tree's own `data` folder therefore stays
  unresolved, the same accepted limitation as on macOS (ADR 0038).
* Good: `hydrogen.exe` (and the tests binary) now carry a version resource;
  Windows Explorer shows the version in the file properties.
* Neutral: without an installed application (and no environment override)
  the plugin runs on user data only, exactly like macOS.
* Bad: the plugin now depends on `version.dll` on Windows.

## Validation

* `PluginLifecycleTest` (unit tests, fixture executables in a temporary
  directory): the installed-executable step incl. version preference and
  skip of unusable candidates, the earlier precedence steps still winning,
  and the derivation of the `data` folder next to the editor — Windows
  only.
* `PluginFirstBoot*` CTests: unchanged, already hermetic (see above).

## More Information

* [ADR 0013](0013-provide-hydrogen-as-an-audio-plugin.md),
  [ADR 0016](0016-out-of-process-plugin-ui.md),
  [ADR 0022](0022-layered-plugin-configuration.md),
  [ADR 0038](0038-macos-plugin-editor-and-system-data-lookup.md)
