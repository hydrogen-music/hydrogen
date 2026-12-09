---
status: accepted
date: 2026-12-08
deciders: pm
---

# AD: In-process test harness for the Qt GUI

## Context and Problem Statement

Hydrogen's unit tests (`src/tests`, CppUnit) cover `src/core` and `src/plugin`.
The test binary links `hydrogen-plugin` and `hydrogen-plugin-ui-models`
(`PluginLifecycleTest`, `PluginTransportTest`, `PluginUiModelTest`,
`PluginUiFrameGateTest`, `EngineEventSinkTest`). The command-line tools are
tested by starting their binaries (`CliTest`, `H2PlayerTest`). `src/plugin`
also registers its own CTest entries (`PluginFirstBoot*`, `clap-validate`,
`lv2-smoke`, `lv2lint`, symbol hygiene).

The Qt GUI in `src/gui` is the only part without in-process tests. It is
covered by out-of-process CTest entries alone (`src/gui/CMakeLists.txt`):

* `GuiStartup` and `SplashStartup` start the real binary headless
  (`QT_QPA_PLATFORM=offscreen`) with `--quit-after-startup` and check that it
  exits cleanly.
* `EditorAttach`, `EditorTransportGating`, `EditorVersionMismatch` and
  `EditorModeAssertGuard` ([ADR
  0033](0033-editor-mode-assert-guard-integration-test.md)) start the GUI in
  editor mode. `EditorPathExerciser` runs every safe `Shortcuts::Action`
  through `MainForm::executeShortcut()`. It checks that no
  `ASSERT_NO_EDITOR_MODE` site is reached, but not that an action did the
  right thing.

None of these tests checks the *effect* of a user interaction: that a key
press, a menu action or a button click changed the song, pattern, instrument or
undo stack as intended. Regressions in editing features are only found by
manual testing.

[Proposal 0007](../proposals/0007-context-sensitive-shortcuts-implementation-plan.md)
adds shortcuts for almost every context-menu entry and editor widget. Once
testable, "press a key → check the core state → undo → check the original state
is back" covers most of the GUI's main editing features. This gets us close to
end-to-end coverage, but only if the GUI can be driven and inspected from a
test.

Facts about the codebase:

* The GUI exists only as an executable: `add_executable(hydrogen …)` built from
  `file(GLOB_RECURSE hydrogen_SRCS src/*.cpp src/*.h)`
  (`src/gui/CMakeLists.txt:2`, `:57`). A test binary cannot link against it.
* The startup sequence (preferences, engine, `HydrogenApp`, `MainForm`) lives
  in `src/gui/src/main.cpp` (786 lines) and can't be reused.
* Qt Test is already a required dependency
  (`find_package(Qt${QT_VERSION_MAJOR}Test REQUIRED)`). The CppUnit tests
  already use `QSignalSpy` (`OnlineImporterTest`) and `QTest::qSleep`
  (`OscServerTest`).
* The GUI already starts headless on Linux, macOS and MXE with the `offscreen`
  platform plugin. Static Qt builds import that plugin explicitly
  (`qt_import_plugins(hydrogen INCLUDE Qt6::QOffscreenIntegrationPlugin)`).
* `StartupTestModes::applyNonInteractivePreferences()` selects the no-op Fake
  audio driver and suppresses the development-build warning dialog.
* There are about 178 calls that block for input:
  `QMessageBox::warning|information|critical|question`,
  `QFileDialog::get*` and `exec()`.
* `HydrogenApp` is the only process-wide singleton, because it is tied to the
  `QApplication`. `Hydrogen` and `Preferences` are per-instance objects
  (ADR 0015). Several can coexist in one process, and each thread is bound to
  one of them through a thread-local scope. `HydrogenApp` holds the instance
  the GUI works with and hands it out through `getHydrogen()` and
  `getPreferences()`. The core tests create one engine per process
  (`src/tests/main.cpp`) and reuse it.
* `ASSERT_NO_EDITOR_MODE` calls `assert(false)` and kills the whole process
  (ADR 0033).

## Decision Drivers

* **Tests check effects.** A test must be able to send real input (keys, mouse,
  `QAction::trigger()`) and inspect core state, widget state and the undo
  stack afterwards.
* **Red/green TDD for GUI work,** as `AGENTS.md` requires. Tests must be fast
  enough to run during development and easy to debug.
* **Reuse.** Use the existing test data (`src/tests/data`), assertions
  (`src/tests/assertions`), `TestHelper` and CTest setup rather than building
  a second stack.
* **Every supported target:** Linux, macOS (universal), static MXE builds,
  Qt 5.15 and Qt 6.
* **Headless CI** with no display, accessibility bus or desktop session.
* **The shipped binary stays as it is:** no test code or test hooks in release
  builds.

## Considered Options

* **A: In-process harness.** Compile the GUI into a library that a test binary
  links against. Drive it with the `QTest` input functions and check core state
  directly.
* **B: Out-of-process scripted mode.** Add `--run-gui-script <file>` to
  `StartupTestModes`, with a small DSL for keys, slot calls and assertions.
  This would grow `ShotList`, which is Qt5-only today, into a scenario runner.
* **C: Remote test agent.** A compile-time-gated JSON-RPC server inside the GUI
  (object lookup, input injection, property and core state queries), driven by
  pytest. Squish-like, but self-built.
* **D: Platform accessibility automation.** AT-SPI/dogtail, macOS AX, Windows
  UIA/Appium, or commercial Squish.
* **E: Screenshot comparison.** Compare `QWidget::grab()` images against
  reference images.

### Pros and cons

| | A | B | C | D | E |
|---|---|---|---|---|---|
| Checks effects on core state | yes, directly | indirectly (dump and compare) | yes, through RPC | only what is visible | only pixels |
| Debuggable in an IDE | yes | poorly | poorly | no | no |
| Speed | fast (one GUI per suite) | slow (one start per script) | medium | slow | medium |
| Survives `assert(false)` | no (CTest isolates per suite) | yes | yes | yes | no |
| Infrastructure to build | build split, fixture, dialog seam | DSL and assertion vocabulary | RPC agent plus a Python stack | per platform, plus accessible names | reference images per platform |
| Works headless with `offscreen` | yes | yes | yes | no | yes (fonts vary) |
| Reuses existing test code | yes | no | no | no | no |

* B and C rebuild, with less expressiveness, what Qt Test already does in
  process.
* D does not run headless. It also needs accessible names, which Hydrogen's
  custom widgets (`Rotary`, `LCDSpinBox`, the editors) don't provide.
* E only catches rendering regressions. It may complement A later.

## Decision Outcome

Chosen option: **A, an in-process harness, with the GUI compiled as a CMake
`OBJECT` library.** The existing out-of-process tests stay for anything that
can abort the process (ADR 0033) and for startup and teardown of the real
binary.

### 1. Build split: `hydrogen-gui-objects`

```cmake
# src/gui/CMakeLists.txt
file(GLOB_RECURSE hydrogen_gui_SRCS src/*.cpp src/*.h)
list(REMOVE_ITEM hydrogen_gui_SRCS ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp)

add_library(hydrogen-gui-objects OBJECT ${hydrogen_gui_SRCS})
target_link_libraries(hydrogen-gui-objects PUBLIC
	hydrogen-core-${VERSION}
	Qt${QT_VERSION_MAJOR}::Network
	Qt${QT_VERSION_MAJOR}::Widgets
	Qt${QT_VERSION_MAJOR}::Svg )

add_executable(hydrogen WIN32 MACOSX_BUNDLE src/main.cpp …)
target_link_libraries(hydrogen PRIVATE hydrogen-gui-objects)

add_executable(gui_tests tests/main.cpp tests/…)
target_link_libraries(gui_tests PRIVATE hydrogen-gui-objects
	Qt${QT_VERSION_MAJOR}::Test ${CPPUNIT_LIBRARIES})
```

Why `OBJECT` and not `STATIC`:

* The GUI sources are compiled **once** and linked into both executables
  unchanged. The `hydrogen` binary ends up with exactly the same objects as
  before.
* No archive is created, so unused objects can't be dropped. This matters for
  static-initialization registrations such as `H2_OBJECT` counters and Qt's
  plugin and resource initializers, which a `STATIC` library could lose
  without `--whole-archive`.
* `target_link_libraries` with an `OBJECT` library passes on its usage
  requirements (include paths, Qt modules, `config.h` dependencies). This needs
  CMake ≥ 3.12, and the project already requires ≥ 3.16.

Packaging does not change:

* An `OBJECT` library produces no library file. Its objects are linked into
  `hydrogen` directly, as today, so there is no new shared or static library
  to install or ship.
* `hydrogen-gui-objects` gets no `install()` rule. `gui_tests` is only built
  when `H2CORE_HAVE_CPPUNIT` is set (like `src/tests`) and is not installed.
* A `SHARED` GUI library was rejected because it would have to be installed,
  versioned and found at runtime (RPATH, macOS bundle, MXE), which changes
  packaging.

Things to move or keep:

* `AUTOMOC` and `AUTOUIC` (global, `CMakeLists.txt:259`) apply to the object
  library. `ui_*.h` headers are generated in its build directory, which stays
  on the include path through `PUBLIC` usage requirements.
* `target_precompile_headers` and the `config.h` file dependencies move to
  `hydrogen-gui-objects`.
* `qt_import_plugins(… QOffscreenIntegrationPlugin)` for static Qt is applied
  to **both** executables, because plugin import is per executable.
* The macOS bundle settings, `windows/icon.rc`, `version.rc`, `install()` and
  the existing CTest entries stay on `hydrogen`.
* `Backtrace` linking moves to the object library's `PUBLIC` link interface.

### 2. `GuiSession`: one startup path

The startup sequence in `main.cpp` moves into
`src/gui/src/GuiSession.{h,cpp}`:

* `GuiSession::Options`: data path, preferences location, audio driver
  override, splash on or off, process mode.
* `GuiSession::start()` builds `Preferences`, the engine, `HydrogenApp` and
  `MainForm`, in the same order as today. `GuiSession::stop()` and the
  destructor tear them down in reverse order.
* `main()` parses the command line, fills `Options`, runs the session and
  calls `StartupTestModes`.
* The test binary creates one `GuiSession` per process with the Fake audio
  driver, the `offscreen` platform and a throwaway `HOME`.

The existing CTest entries (`GuiStartup`, `SplashStartup`, `Editor*`) check
that this refactor changes nothing.

### 3. `DialogProvider`: injectable modal dialogs

A small interface in `src/gui/src/DialogProvider.h` replaces direct calls to
`QMessageBox` and `QFileDialog` statics:

* `QMessageBox::StandardButton question( … )`, `warning( … )`,
  `information( … )`, `critical( … )`
* `QString openFileName( … )`, `saveFileName( … )`, `existingDirectory( … )`
* Custom dialogs run through a helper (for example
  `int exec( QDialog* )`).

`HydrogenApp` owns the current provider:

* **Production** (`QtDialogProvider`) forwards to Qt, so behaviour is
  unchanged.
* **Tests** (`ScriptedDialogProvider`) return answers queued per test, such as
  `expectQuestion( QMessageBox::Yes )` or `expectSaveFileName( path )`. **Any
  dialog the test did not expect fails the test.** Leftover expectations at the
  end of a test also fail it.

This is adopted step by step. The first step covers the dialogs that the
proposal 0007 shortcuts can reach. The rest of the ~178 call sites follow later
and are tracked by a grep-based CppUnit check (like `QtGuiGateTest`) with an
allow-list that only shrinks.

### 4. Test binary and runner

* Location: `src/gui/tests/` with `main.cpp`, `GuiTestHelper.{h,cpp}` and
  one file pair per suite.
* `main()` creates the `QApplication`, the `GuiSession` and `TestHelper`, then
  runs the registered suites.
* A suite filter on the command line (`gui_tests -t <Suite>`) lets CTest run
  one suite per process:

  ```cmake
  foreach(_suite GuiShortcutsMainMenu GuiShortcutsPatternEditor …)
  	add_test(NAME ${_suite} COMMAND gui_tests -t ${_suite} -P ${CMAKE_SOURCE_DIR}/data)
  	set_tests_properties(${_suite} PROPERTIES
  		ENVIRONMENT "QT_QPA_PLATFORM=offscreen;HOME=${CMAKE_BINARY_DIR}/${_suite}-home"
  		TIMEOUT 300)
  endforeach()
  ```

  A crash or failed assert then only takes down its own suite.
* The tests use CppUnit together with the Qt Test library; see
  [Test framework](#test-framework). Every test starts with
  `___INFOLOG( "" );` and ends with `___INFOLOG( "passed" );`.

### 5. Isolation between tests

`HydrogenApp` and `MainForm` are created once per process, together with the
`Hydrogen` and `Preferences` instances they are bound to. A fresh `Hydrogen`
per test is possible in core, but would also mean rebuilding `HydrogenApp` and
every widget that cached the old instance, which is slow and a test target of
its own. Before each test case, the fixture therefore returns everything to a
known state:

* loads a fixed test song from `src/tests/data`, which resets the drumkit,
  patterns and selection
* clears the undo stack
* resets the editor cursors and the selected pattern and instrument
* checks that `ScriptedDialogProvider` has no leftover expectations
* drains the event loop and the `EventQueue` (see helpers below)

Preferences that a test changes are restored by the fixture. Tests must not
depend on the order they run in.

### 6. Helpers (`GuiTestHelper`)

* `waitForEvents()`: processes Qt events and the Hydrogen `EventQueue` until
  both are idle, using `QTest::qWaitFor` with a timeout that fails the test.
* `press( QKeySequence )`: sends the key sequence to the focused widget through
  `QTest::keyClick`, so `MainForm::eventFilter` and `ShortcutHandler` handle it
  just as they would a real key press.
* `bindShortcut( Shortcuts::Action, QKeySequence )`: assigns a key in the
  session's `Shortcuts`. The new actions are unbound by default (proposal
  0007).
* Accessors for what tests check most often: current song, pattern,
  instrument, component, layer, the notes in a row, the size and top entry of
  the undo stack.
* `undoAll()` / `redoAll()` together with the existing `RoundTripAssertions`,
  to check that undo restores the original state.

### 7. Relation to the out-of-process tests

| Concern | Harness |
|---|---|
| Effects of GUI interactions, undo and redo, widget state | `gui_tests` (in-process) |
| Startup, splash, teardown of the shipped binary | `GuiStartup`, `SplashStartup` (unchanged) |
| Editor-mode IPC and `ASSERT_NO_EDITOR_MODE` | ADR 0033 harnesses (unchanged) |

The in-process harness runs in standalone mode only. Editor-mode effects stay
out of process for now.

### Test framework

**Decided: CppUnit as the framework, with the Qt Test library for input
simulation, waiting and signal spying.**

The test framework and the Qt Test *library* are separate choices. `QTest::keyClick`, `mouseClick`,
`QTest::qWaitFor` and `QSignalSpy` are ordinary functions and classes that work
inside CppUnit tests too, and the CppUnit tests already use them.

| | CppUnit | Qt Test (framework) |
|---|---|---|
| Consistency with `src/tests` | same macros, registry, runner, conventions | a second framework in the project |
| `src/tests/assertions` (`RoundTripAssertions` with 43 `CPPUNIT_ASSERT`s, `File`, `AudioFile`) | usable directly | would need a wrapper that turns `CppUnit::Exception` into `QFAIL` |
| Failing inside helper functions | assertions throw, so a failure deep inside a helper ends the test | `QVERIFY`/`QCOMPARE` only `return` from the current function. Helpers must be macros or check `QTest::currentTestFailed()` afterwards |
| Waiting for asynchronous effects | `QTest::qWaitFor( pred, ms )` plus `CPPUNIT_ASSERT` (one helper) | `QTRY_VERIFY` / `QTRY_COMPARE` built in |
| Data-driven tests (8 fill variants, + and − pairs) | loops or helper templates | `_data()` functions with `QFETCH`, each row reported separately |
| Running single tests from the CLI | needs a small `-t` option in our runner (`TestRunner::run( name )`) | built in (`gui_tests testFoo`) |
| CI reporting | `AppVeyorTestListener` and the `-o` log file already exist | JUnit XML (`-o file,junitxml`); AppVeyor reporting would need to be redone |
| Printing values on failure | needs `assertion_traits` for Qt types | `QCOMPARE` prints Qt types |
| Expected failures and skipping | not built in | `QEXPECT_FAIL`, `QSKIP` |
| Several test classes in one binary | registry handles it | one `QTest::qExec()` per class in a custom `main()` (needed for `GuiSession` anyway) |
| Maintenance | CppUnit's last release was 1.15.1 (2019), but it is already a dependency | maintained with Qt |

Reasons for CppUnit:

* it keeps one framework in the project
* the existing assertions and helpers are reused unchanged
* a failure inside a deep helper ends the test, which GUI tests depend on

What CppUnit lacks is small to add:

* a `-t` suite filter in the runner, which CTest needs anyway
* a `waitUntil()` helper wrapping `QTest::qWaitFor`
* `assertion_traits` for `QString` and `QKeySequence`
* loops or small helper templates in place of data-driven tests

### Consequences

* Good, because GUI changes can be developed red/green and regressions in
  editing features are caught in CI.
* Good, because proposal 0007's shortcuts become the test interface for most
  editing features: each new shortcut comes with a test of its effect and its
  undo.
* Good, because `GuiSession` gives `main()`, `StartupTestModes` and the tests
  one startup path, and `DialogProvider` removes the last obstacle to running
  any GUI path headless.
* Good, because the shipped `hydrogen` binary is built from the same objects as
  before. No test code ends up in it.
* Bad, because the build split, `GuiSession` and `DialogProvider` are upfront
  work that touches `main.cpp` and many call sites.
* Bad, because tests share one GUI per process. Isolation depends on the
  per-test reset being complete, and leftover state can cause tests to depend
  on each other's order. The per-suite CTest split limits the damage.
* Bad, because an `assert(false)` in a GUI path aborts the whole suite instead
  of failing a single test. This is accepted: ADR 0033 covers that class of
  failure out of process.
* Neutral, because the extra `gui_tests` link step makes builds slightly
  slower, while compiling the GUI sources once keeps the cost low.

### Incremental adoption

1. Build split and `GuiSession`. Existing CTests pass unchanged.
2. `gui_tests` skeleton with one smoke suite (start, load song, press a bound
   shortcut, check, undo). Register it with CTest and run it in the `Justfile`
   test recipes and the AppVeyor job.
3. `DialogProvider` for the dialogs reached by the existing shortcuts.
4. Tests for every existing shortcut action (proposal 0007, Phase T), before
   the shortcut code is refactored. After that, each proposal 0007 phase adds
   its own suite (`GuiShortcutsPatternEditor`, …).
5. Migrate the remaining dialog call sites and extend coverage beyond
   shortcuts (mouse editing in the editors, mixer, playlist).

## More Information

* [Proposal 0007: Context-sensitive shortcuts](../proposals/0007-context-sensitive-shortcuts-implementation-plan.md)
* [ADR 0027: CoreActionController is the single GUI→engine write surface](0027-coreactioncontroller-single-write-surface.md)
* [ADR 0033: Editor-mode assert guard integration test](0033-editor-mode-assert-guard-integration-test.md)
* Qt Test input simulation and `QSignalSpy`:
  <https://doc.qt.io/qt-6/qtest.html>, <https://doc.qt.io/qt-6/qsignalspy.html>
