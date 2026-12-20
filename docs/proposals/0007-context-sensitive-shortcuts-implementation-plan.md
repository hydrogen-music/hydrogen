---
status: accepted
date: 2026-12-08
owner: phil (theGreatWhiteShark)
---

# Implementation plan: Context-sensitive shortcuts

## Goal

Besides the main menu, the Hydrogen GUI has several context menus (`QMenu`) and
editor widgets whose functions can only be reached with the mouse. Unlike the
main menu, these act on a context: the row a menu was opened on, the selected
instrument, a component, a layer, and so on.

This plan adds shortcuts for those functions. Each shortcut acts on the
*current* element (the cursor row in the pattern editor, the current
component, the selected layer, …). Helper shortcuts to move to the next or
previous element are added where no such navigation exists yet.

Each phase corresponds to one class and is meant to be committed separately.
The GUI test harness and tests for the shortcuts that already exist come
first, so they guard the refactoring in Phases 0a and 0b.

## Scope

In scope, by phase:

| Phase | Class / area | Source |
|---|---|---|
| H | In-process GUI test harness (ADR 0041, adoption steps 1–3) | – |
| T | Tests for all existing shortcut actions | – |
| 0a, 0b | Shortcut infrastructure (`MainForm` → `ShortcutHandler`) | – |
| 1 | `MainForm::createMenuBar()` entries without a shortcut | main menu |
| 2 | `PatternEditor` (note grid) | context menu |
| 3 | `PatternEditorSidebar` and `PitchSidebar` | context menus |
| 4 | `SongEditorPatternList` | context menu |
| 5 | `ComponentEditor` (current component, navigation) | – |
| 6 | `ComponentView` component toolbar | buttons |
| 7 | `ComponentView` layer toolbar | buttons |
| 8 | `InstrumentEditor` (all widgets) | rotaries, spin boxes, check boxes, buttons |
| 9 | `MainToolBar` and `BpmTap` | buttons |
| 10 | Categories: several per action, no `Command*` categories, Rack tabs; toolbar, playlist and Rack shortcuts through their widgets | – |
| 11 | `SongEditorPanel` | buttons, fader |
| 12 | `PatternEditorPanel` | buttons, spin boxes, combo boxes |
| 13 | `Mixer` and the mute/solo buttons of `PatternEditorSidebar` | buttons, faders, rotaries |
| 14 | `SoundLibraryPanel` | navigation, context menus, buttons |
| 15 | `SampleEditor` | markers, spin boxes, combo boxes, buttons |

Phases 10 to 15 were added on 2026-12-16. They reverse two earlier
exclusions: the `SoundLibraryTree` context menus and the `SampleEditor`.

Out of scope:

- Cut, copy, paste, delete, select all and deselect in `PatternEditor`,
  `NotePropertiesRuler` and `SongEditor`. These already have hardcoded keys in
  `EditorBase::keyPressEvent` (`QKeySequence::Copy` etc.).
- View toggles: `InfoView` field visibility and "Always show type labels" in
  `PatternEditorSidebar`.
- `StatusMessageDisplay`, the type menu in `DrumkitPropertiesDialog`, the
  source menu in `OnlineImportDialog`, and the "Open Recent" submenu.
- The menus of the `MainToolBar` play button (play / count in) and the `BpmTap`
  tap button (tap tempo / BeatCounter / BeatCounter and play). They only pick
  what a click on the button does. Each variant already has its own action
  (`PlayPauseToggle`, `CountInPauseToggle`, `TapTempo`, `BeatCounter`). The
  buttons themselves are covered in Phase 9.
- Pattern list entries already covered by Phase 1 main-menu actions: New,
  Duplicate, Add (`OpenPattern`), Save, Save as (`ExportPattern`) and
  Properties. "Current pattern" means the selected pattern, which is what the
  main-menu actions act on.

## Constraints and decisions

- **Unbound by default.** None of the new actions gets a default key binding.
  The defaults are meant to be unique throughout Hydrogen, and the virtual
  keyboard already takes most plain letter keys. Users assign keys in
  *Preferences > Shortcuts*.
- **Action IDs may change.** The shortcut code has not been released yet, so
  the `Shortcuts::Action` enum may be renumbered and regrouped. No migration of
  stored integer IDs is needed.
- **`ClearAllInstruments` is kept** for backward compatibility, even though it
  currently calls the same slot as `NewDrumkit`.
- **Pitch sidebar (Option A).** The piano roll's pitch sidebar reuses the
  pattern editor row actions. Dispatch checks which editor is visible: the drum
  pattern editor passes the row, the piano roll passes the row plus the cursor
  pitch.
- **Cursor row.** Pattern editor row actions act on the cursor row
  (`PatternEditorPanel::getSelectedRowDB()`, plus the cursor pitch in the piano
  roll), not on the row the popup was opened on.
- **Single write surface.** Where an action changes engine state, it goes
  through `CoreActionController` or the existing undo actions (ADR 0027). There
  are no new direct mutations of `Basics` objects from the GUI.
- **Every action is undoable.** Going through `CoreActionController` is not
  enough. See [Undo](#undo).
- **No automatic commits.** Work stops after each phase. The phase ends with a
  summary of the changes and suggested commit messages (one per commit listed
  under [Applies to every phase](#applies-to-every-phase)). The user reviews
  and commits.
- **No `Basics` members are added,** so the serialization, `RoundTripAssertions`
  and `IpcRoundTripTest` checklist does not apply.

### Undo

1. Every new action that changes state pushes exactly one `QUndoCommand` (or
   one macro) per key press onto the `HydrogenApp` undo stack. Undo restores
   the previous state completely, redo applies it again.
2. Where the widget or menu entry has no undo command today, the phase adds
   one and uses it from **both** the widget and the shortcut, so mouse and
   keyboard behave the same. That is a user-facing change and gets a
   `CHANGELOG.md` entry.
3. Every test of a state-changing action checks undo and redo
   (`undoAll`/`redoAll` with `RoundTripAssertions`, ADR 0041).
4. Exempt, because they change nothing that could be undone:
   - navigation and selection: `SelectNext…` / `SelectPrevious…`,
     `SelectNotesInRow`, `SelectPatternRowCells`
   - views, windows, dialogs and inline editors: `ShowMidiControlDialog`,
     `ToggleComponentLayers`, `EditLayer`. For `EditPatternProperties`,
     `RenameInstrument`, `RenamePattern` and `RenameComponent`, the confirmed
     edit is undoable, not the opening.
   - file output: `SavePattern`, `SaveAsDrumkit`
   - clipboard reads: `CopyNotesInRowAllPatterns`
   - transport and the connection to a headless engine: `IpcConnectionToggle`
   - application settings changed from the toolbar: `EditorInputModeSelect` /
     `…Draw`, `RubberBandBatchModeToggle`, `BeatCounter…`. Like every other
     preference except the custom library folders, they stay off the song's
     undo stack.
5. Needs a new undo command (not undoable today):
   - `PatternMode` / `SongMode` (the song mode is a property of the song).
     The toolbar buttons and `SongModeToggle` switch to the same command.
   - Phase 11: `TimelineToggle`, `SelectedPatternMode` /
     `StackedPatternMode`, `PatternEditorLockedToggle` and
     `PlaybackTrackLoad`, for their buttons as well.
   - Phase 13: the mute and solo buttons of `PatternEditorSidebar` (reusing
     `SE_setStripPropertyAction`) and the master actions moved from
     `CommandNoArgs` (reusing `SE_setMasterPropertyAction`).
   - 10e: `LoopModeToggle`, for the loop button as well (the loop mode is a
     property of the song).
   - Existing shortcuts that bypassed their widget get its undo command
     once they run through it (10e, 10f, Phases 11 to 13): the BPM actions,
     the timeline markers and tags, `ToggleGridCell`, the `Strip*` and
     master actions, `StripFilterCutoff`, `LayerPitch` and `LayerGain`.
6. Further exemptions of Phases 10 to 15:
   - views: showing a Rack or library tab, zoom, the drum / piano roll
     editor, edit mode, note property, envelope type, focusing the library
     search
   - application settings: hear new notes, quantize, grid resolution, peaks
   - navigation in the library trees, expanding and collapsing their items
   - previews: playing an instrument sample, playing in the sample editor
   - files: properties, duplicate, delete and export of library artifacts,
     rescanning the library
   - loading a song from the library, which replaces the undo history
   - opening dialogs: tag, tempo marker, mixer settings, playback track
     editor

Phase T records which of the existing actions are undoable. Since
2026-12-17, the existing actions that bypass their widget are rewritten to
run through it, see [Shortcuts run through their
widgets](#shortcuts-run-through-their-widgets-10e-10f-phases-1113).

### Translatable strings

1. Reuse a `CommonStrings` getter whenever an existing undo or menu string fits.
2. If the matching string only exists as a local `tr()` in a GUI class, move it
   into `CommonStrings` with its text unchanged, and carry its existing
   translations over in the `.ts` files.
3. Menu entries whose text is ambiguous on its own get a prefix:
   `"<prefix>: <entry>"`, for example
   `getPattern() + ": " + getMenuActionNew()` → "Pattern: New".
4. Increase/decrease pairs reuse the existing "Set …" string with a
   ` (+)` / ` (−)` suffix.
5. New strings are only added where nothing can be reused (navigation helpers,
   new categories). They go into `CommonStrings.h`.
6. The existing `QT_TRANSLATE_NOOP( "Shortcuts", … )` descriptions in
   `Shortcuts.cpp` stay as they are unless a `CommonStrings` string can replace
   them. In that case `CommonStrings` wins.

The strings this plan adds or moves are listed and approved under
[String decisions](#string-decisions). Any further new or moved string must be
approved before implementation.

## Phase H: GUI test harness

Implements adoption steps 1–3 of [ADR
0041](../decisions/0041-in-process-gui-test-harness.md):

1. Split the GUI into the `hydrogen-gui-objects` `OBJECT` library. The existing
   GUI CTests (`--quit-after-startup`, `--exercise-editor-paths`,
   `--verify-plugin-transport-gating`) pass unchanged.
2. `GuiSession`, the `gui_tests` binary with its suite filter, the
   per-test reset fixture and the helpers (`waitForEvents`, `waitUntil`,
   `press`, `bindShortcut`). One smoke suite, registered with CTest and run
   by the `Justfile` test recipes and AppVeyor. `undoAll` / `redoAll` follow
   in Phase T, together with the first tests that need them.
3. `DialogProvider` (`QtDialogProvider`, `ScriptedDialogProvider`) for the
   dialogs reached by existing shortcuts, plus the grep check with its
   allow-list.

No user-facing change, no `CHANGELOG.md` entry.

## Phase T: Tests for the existing shortcuts

One suite per `Shortcuts::Category` (`GuiShortcutsCommands`,
`GuiShortcutsVirtualKeyboard`, `GuiShortcutsMainMenu`,
`GuiShortcutsPlaylistEditor`), covering every existing `Shortcuts::Action`.

- **Through the key path.** Each test binds a key with `bindShortcut`, sends it
  with `press`, and checks the effect. Tests never call
  `MainForm::executeShortcut` directly, so they stay valid when Phase 0a moves
  the dispatch into `ShortcutHandler`.
- **Effects:** core state (transport, song, pattern, drumkit, mixer, playlist),
  window visibility, and the dialog requested from `ScriptedDialogProvider`.
  Undoable actions are also checked for undo and redo.
- **Actions with arguments** (`Command1Args`, `Command2Args`,
  `CommandManyArgs`) are tested with valid arguments and with arguments out of
  range, which must be ignored.
- **External effects:** `OpenManual`, `ShowReportBug`, `ShowDonate` and
  `OpenLogFile` use `QDesktopServices::openUrl()`. The tests catch the URL
  with `QDesktopServices::setUrlHandler()`; no browser is started. `Quit` is
  checked by intercepting the close request, not by quitting the test process.
  `DebugPrintObjects` and the `LogLevel…` actions check the logger state.
- **Audio-dependent actions** run with the Fake driver. JACK actions
  (`JackTransportToggle`, `JackTimebaseToggle`) are tested for doing nothing
  without JACK.
- The core-side `ShortcutsTest` is extended where gaps show up (unique default
  bindings, XML round trip of every action).
- Bugs found are fixed in this phase, each with its failing test first, and
  listed in the phase summary. A bug needing a larger change is reported and
  its test is marked as expected to fail until it is fixed.

No user-facing change unless bugs are fixed. Each such fix gets a
`CHANGELOG.md` entry.

## Phase 0a: Move shortcut handling out of `MainForm`

Pure refactor. No change in behaviour, no new strings, no changelog entry.

1. Run the full test suite to get a baseline.
2. Add `gui/src/ShortcutHandler.{h,cpp}`, owned by `HydrogenApp`. It takes over
   from `MainForm`:
   - `handleKeyEvent()` and `executeShortcut()` (`MainForm.cpp:3092`–`4026`)
   - `struct ShortcutArgs`
   - the dialogs that ask for shortcut arguments (`InputCaptureDialog`)
3. `MainForm::eventFilter` keeps the `QEvent::KeyPress` branch and forwards it
   to `ShortcutHandler::handleKeyEvent()`.
4. Main-menu actions keep calling the `MainForm` slots, which become public.
   Playlist actions keep going to `PlaylistEditor`.
5. Split the large `switch` into one private method per category (core,
   virtual keyboard, main menu, playlist editor). Later phases each add their
   own method.
6. Add `ShortcutHandler::bind( QAction*, Shortcuts::Action )`. It replaces all
   `setShortcut( Skin::toQKeySequence( pShortcuts->getKeySequence( … ) ) )`
   calls in `MainForm` and `PlaylistEditor`. It does not live in `Skin`, which
   is for UI styling only.
   - It sets the key sequence on the action.
   - It keeps a registry of bound actions and refreshes them on
     `HydrogenApp::preferencesChanged`.
   - For context-menu actions it sets `Qt::WidgetShortcut` and
     `setShortcutVisibleInContextMenu( true )`, and the action is never added
     to a widget. This shows the key in the popup while `ShortcutHandler`
     stays the only place that fires it. Both calls exist in Qt 5.15.
7. Verification:
   - existing unit tests pass
   - `EditorPathExerciser` and `PluginTransportGatingVerifier`, which read
     `getActionInfoMap()`, still work
   - manual spot-check: main menu keys, virtual keyboard, one action that asks
     for an argument

## Phase 0b: Shortcut infrastructure

1. **Descriptions become a type.** `ActionInfo::sDescription` (`QString`) is
   replaced by a `Description` type that holds one of:
   - `Legacy{ const char* }`: the existing `QT_TRANSLATE_NOOP` texts
   - `Common{ getter }`: a pointer to a `CommonStrings` getter
   - `Composed{ prefix getter, getter }`: rule 3 above
   - `Stepped{ getter, Direction::Increase | Direction::Decrease }`: rule 4
     above

   It is resolved by `QString Shortcuts::describe( Action,
   const CommonStrings& )`. `CommonStrings` lives in core, so this works and
   can be unit-tested. `PreferencesDialog`, `EditorPathExerciser`,
   `PluginTransportGatingVerifier` and `ShortcutHandler` switch to
   `describe()`. Removing the raw field makes the compiler catch every place
   that still reads it.
2. **New `Shortcuts::Category` values:** `PatternEditor`, `SongEditor`,
   `ComponentEditor` and `InstrumentEditor`. They are handled in
   `categoryToQString()`, reusing existing labels where possible, and added to
   the category filter in `PreferencesDialog.cpp:2803`.
3. **Regroup `Shortcuts::Action`** into one contiguous block per category, with
   `static_assert`s that the block boundaries do not overlap.
   `ClearAllInstruments` stays.
4. **Tests (`ShortcutsTest`), written red first:**
   - every action has an `ActionInfo` with a category other than `None`
   - every action resolves to a non-empty description against a
     `CommonStrings` instance
   - no two actions resolve to the same description (catches ambiguous
     composed strings)
   - action IDs are unique
   - saving and loading keeps all actions
   - none of the new actions has a key after `createDefaultShortcuts()`

## Phase 1: `MainForm::createMenuBar()` gaps

New strings: none.

| Action | Target | Description |
|---|---|---|
| `NewPattern` | `action_pattern_new()` | `getPattern()` + `getMenuActionNew()` |
| `EditPatternProperties` | `action_pattern_properties()` | `getPattern()` + `getMenuActionProperties()` |
| `SavePattern` | `action_pattern_save()` | `getPattern()` + `getMenuActionSave()` |
| `DuplicatePattern` | `action_pattern_duplicate()` | `getActionDuplicatePattern()` |
| `ImportOnlinePattern` | `action_pattern_onlineImport()` | `getPattern()` + `getMenuActionOnlineImport()` |
| `SaveAsDrumkit` | `action_drumkit_save_as()` | `getDrumkitLabel()` + `getMenuActionSaveAs()` |
| `ShowMidiControlDialog` | `MainToolBar::setMidiControlDialogVisible( true )` | `getMidiControl()` |

- Bind the pattern Open (`OpenPattern`) and Save as (`ExportPattern`) entries
  and Drumkit Save (`SaveDrumkitToSoundLibrary`). Their `setShortcut()` calls
  are currently commented out.
- Remove the commented-out Drumkit Save as line, which reuses the wrong action.

## Phase 2: `PatternEditor` (note grid)

New strings: none. Two strings are moved into `CommonStrings`.

| Action | Target | Description |
|---|---|---|
| `AlignNotesToGrid` | `PatternEditor::alignToGrid()` | moved: "Align notes to grid" (undo macro, popup) |
| `RandomizeNoteVelocity` | `PatternEditor::randomizeVelocity()` | moved: "Randomize velocity" (undo macro, popup) |

- The undo macros and the shortcut descriptions both use the moved strings.
- Target: `PatternEditorPanel::getVisibleEditor()`. Acts on the selection. If
  nothing is selected it acts on the note under the cursor, as the popup does.
  Otherwise it does nothing.
- Bind the popup entries with `ShortcutHandler::bind()`.

## Phase 3: `PatternEditorSidebar` and `PitchSidebar`

New strings: none.

1. **Refactor first** (separate commit). Move the lambdas in
   `PatternEditorSidebar.cpp:681ff` and `PianoRollEditor.cpp:265ff` into
   `PatternEditorPanel` methods that take a row and an optional `Note::Pitch`.
   The popups pass `m_row` / `m_nRowClicked`. The shortcuts pass the cursor
   row and pitch.
2. Actions:

| Action | Description |
|---|---|
| `ClearNotesInRow` | `getActionClearAllNotesInRow()` |
| `FillNotesInRowAll`, `…Every2nd`, `…Every3rd`, `…Every4th`, `…Every6th`, `…Every8th`, `…Every12th`, `…Every16th` | `getActionFillAllNotes()`, `getActionFillEvery*Note()` |
| `SelectNotesInRow` | `getActionSelectNotes()` |
| `CutNotesInRowAllPatterns` | `getActionEditAllPatterns()` + `getActionCutAllNotes()` |
| `CopyNotesInRowAllPatterns` | `getActionEditAllPatterns()` + `getActionCopyNotes()` |
| `PasteNotesInRowAllPatterns` | `getActionEditAllPatterns()` + `getActionPasteAllNotes()` |
| `ClearNotesInRowAllPatterns` | `getActionEditAllPatterns()` + `getActionClearAllNotes()` |
| `DuplicateInstrument` | `getActionDuplicateInstrument()` |
| `RenameInstrument` | `getActionRenameInstrument()` |
| `DeleteInstrument` | `getActionDeleteInstrument()` |

3. Moving to the next or previous row already works through the editors'
   Up/Down cursor keys (`EditorBase::keyPressEvent`).
4. Edge cases:
   - no song or pattern: do nothing
   - row with `Instrument::EmptyId`: Rename and Delete do nothing (the popup
     entries are disabled for such rows)
   - paste with no row data on the clipboard: do nothing
   - instrument actions while the piano roll is visible: act on the selected
     row
5. Where the fill, clear and cut/copy/paste logic is pure note manipulation,
   move it into core or `CoreActionController` and cover it with CppUnit tests,
   red first.

Implemented on 2026-12-14:

- `PatternEditorPanel::RowAction` and `applyRowAction( action, nRow, pitch )`
  replace the lambdas of both popups. `bindRowAction()` binds each popup
  entry with `Scope::ContextMenu`, as in Phase 2, so the entries show their
  keys.
- IDs 702–718 in the `PatternEditor` block. The four "all patterns" actions
  use `Composed{ getActionEditAllPatterns, … }`, e.g. "Edit all patterns:
  Cut notes".
- In the piano roll the shortcuts act on `PatternEditor::getCursorPitch()`.
- Of the note logic, only the search for free positions when filling is pure
  note manipulation. It moved to `Pattern::findFreePositions()`. Clear,
  cut, copy and paste build undo commands and stay in the GUI.
- Duplicate, like Rename and Delete, does nothing for type-only rows. Before,
  the popup entry logged an error.

Added on 2026-12-15: step 3 was wrong. Up/Down only change the row in the
drum pattern editor; in the piano roll they change the pitch. The actions
`SelectNextInstrumentRow` (719) and `SelectPreviousInstrumentRow` (720),
"Select row below/above" (new strings), move the selected row in both
editors, type-only rows included. `SelectNextPitch` (721) and
`SelectPreviousPitch` (722), "Select pitch above/below" (new strings), move
the cursor pitch of the piano roll by one and do nothing in the drum pattern
editor. Together, they let the user change both row and pitch while in the
piano roll.

## Phase 4: `SongEditorPatternList`

New strings: 2 (navigation). Two strings are moved into `CommonStrings`.

| Action | Target | Description |
|---|---|---|
| `FillClearPatternRowCells` | `patternPopup_fill()` | moved: "Fill/Clear cells" |
| `SelectPatternRowCells` | `SongEditor::selectAllCellsInRow()` | moved: "Select cells" |
| `ReplacePattern` | `patternPopup_replace()` | `getActionReplacePattern()` |
| `DeletePattern` | `patternPopup_delete()` | `getActionRemovePattern()` |
| `RenamePattern` | `inlineEditPatternName()` | `getPattern()` + `getMenuActionRename()` |
| `ToggleVirtualPattern` | `patternPopup_virtualPattern()` | `getActionModifyVirtualPatterns()` |
| `SelectNextPatternRow` | moves the selected pattern and the song editor cursor row | **new**: "Select pattern below" |
| `SelectPreviousPatternRow` | same | **new**: "Select pattern above" |

- Refactor the `patternPopup_*` slots to take a row instead of reading
  `m_nRowClicked`.
- Navigation clamps at the first and last pattern. It does nothing when the
  pattern list is empty.

Implemented on 2026-12-14:

- "Select next pattern" already describes the MIDI action `SelectNextPattern`,
  which selects a pattern by number. To keep the two apart in the shortcut
  list, the navigation uses "Select pattern below" / "Select pattern above"
  instead of the strings approved on 2026-12-08 (decided 2026-12-14).
- IDs 800–807 in the `SongEditor` block. The actions act on the selected
  pattern; right-clicking a pattern selects it, so this is the row the popup
  acts on as well.
- The popup entries are bound with `Scope::ContextMenu` and show their keys.
- The dialogs of the popup (fill range, file dialog, virtual patterns, load
  error) are shown through `DialogProvider`.

## Phase 5: `ComponentEditor`: current component and navigation

New strings: 4 (navigation).

1. Fix `ComponentEditor::getCurrentView()` (`ComponentEditor.cpp:232`): the
   condition uses `!= nullptr ||` instead of `&&`, so it always returns the
   first view and would dereference a null pointer. Add a null guard.
2. Store the current component explicitly (`m_nCurrentComponent`) and
   highlight its view. It changes on click and on shortcut, and is reset on
   `drumkitLoadedEvent`, `selectedInstrumentChangedEvent` and when the current
   component is deleted.
3. Actions:

| Action | Target | Description |
|---|---|---|
| `SelectNextComponent` | current component +1, expand its view | **new**: "Select next component" |
| `SelectPreviousComponent` | current component −1, expand its view | **new**: "Select previous component" |
| `SelectNextLayer` | `ComponentView::setSelectedLayer()` +1 | **new**: "Select next layer" |
| `SelectPreviousLayer` | `ComponentView::setSelectedLayer()` −1 | **new**: "Select previous layer" |

4. Edge cases: no selected instrument, an instrument without components, a
   component without layers. Navigation clamps at both ends.
5. `AddComponent` already exists and keeps calling
   `ComponentEditor::addComponent()`.

Implemented on 2026-12-15:

- `getCurrentView()` returns the view of `m_nCurrentComponent`, or `nullptr`
  if the selected instrument has no components.
- The current view's header gets a frame in the theme's highlight color. A
  mouse press anywhere in a view makes its component the current one.
- Editing an instrument replaces it by a copy and fires `DrumkitLoaded`.
  Resetting on that event would lose the current component on every edit.
  It is reset instead when the drumkit object or the id of the selected
  instrument changes, and when components were removed: components are
  copied along with the instrument, so the removed one can not be told
  apart.
- "Select next/previous component" expand the new current view and leave
  the others as they are. The layer actions do not expand the view.
- IDs 900–903 in the `ComponentEditor` block.

## Phase 6: `ComponentView`: component toolbar

New strings: none, unless the show/hide-layers button has no tooltip to reuse.

| Action | Target | Description |
|---|---|---|
| `ToggleComponentLayers` | `expand()` / `collapse()` | the button's existing tooltip; new string only if there is none |
| `RenameComponent` | start the inline edit of `m_pComponentNameLbl` | `getActionRenameComponent()` |
| `DuplicateComponent` | lambda at `ComponentView.cpp:245`, moved into a method | `getActionDuplicateComponent()` |
| `DeleteComponent` | `deleteComponent()` | `getActionDeleteComponent()` |
| `ComponentMuteToggle` | `pushComponentUndo( …IsMuted… )` | `getActionToggleComponentMute()` |
| `ComponentSoloToggle` | `pushComponentUndo( …IsSoloed… )` | `getActionToggleComponentSolo()` |
| `ComponentGainIncrease` / `…Decrease` | `pushComponentUndo( …Gain… )` | `Stepped( getActionSetComponentGain )` |
| `CycleSampleSelection` | `sampleSelectionChanged()` | `getActionSetSampleSelection()` |

The following applies here and in Phases 7 and 8:

- **Step size:** the rotary's (or spin box's) own keyboard step, so one press
  equals one notch. The value is clamped to the widget's range.
- **Undo:** toggles are one undo step per press. The per-parameter undo
  context is normally closed in `leaveEvent()`, which never fires for key
  presses, so the shortcut path closes it explicitly. Revised on
  2026-12-15: consecutive presses changing a value (gain, pitch, sample
  selection, …) are merged into a single undo step, like turning the
  rotary. The step ends with the edit of another property, undo, redo or
  the mouse leaving the view.
- The actions target the current component from Phase 5 and do nothing
  without a selected instrument or component.

Implemented on 2026-12-15:

- New string "Show/hide layers", also the new tooltip of the button.
- IDs 904–912 in the `ComponentEditor` block. The gain pair uses
  `Stepped( getActionSetComponentGain )`.
- The lambdas of the toolbar became `ComponentView` methods: toggling the
  layers, renaming, duplicating, deleting (now public), mute, solo, gain and
  the sample selection. The shortcuts call them on the current view.
- Mute and solo click their buttons, so mouse and keyboard share the undo
  command and the repaint. The gain steps by
  `WidgetWithInput::getKeyboardStep()`, the arrow key step of the rotary.
  The sample selection combo reacts to `activated()` only, so cycling calls
  its handler directly.
- Mute and solo close the undo context after each press. Consecutive gain
  or sample selection presses are merged into one undo step.

## Phase 7: `ComponentView`: layer toolbar

New strings: none.

| Action | Target | Description |
|---|---|---|
| `AddLayer` | `addNewLayer()` | `getActionAddInstrumentLayer()` |
| `ReplaceLayer` | `replaceLayer( m_nSelectedLayer, "" )` | `getActionReplaceInstrumentLayer()` |
| `DuplicateLayer` | lambda at `ComponentView.cpp:406`, moved into a method | `getActionDuplicateInstrumentLayer()` |
| `DeleteLayer` | `removeLayerButtonClicked()` | `getActionDeleteInstrumentLayer()` |
| `EditLayer` | `showSampleEditor()` | `getActionEditInstrumentLayer()` |
| `LayerMuteToggle` | `pushLayerUndo( …IsMuted… )` | `getActionToggleLayerMute()` |
| `LayerSoloToggle` | `pushLayerUndo( …IsSoloed… )` | `getActionToggleLayerSolo()` |
| `LayerGainIncrease` / `…Decrease` | `pushLayerUndo( …Gain… )` | `Stepped( getActionSetLayerGain )` |
| `LayerPitchCoarseIncrease` / `…Decrease` | pitch coarse rotary logic (`:649`) | `getPitchCoarseLabel()` prefix + `Stepped( getActionSetLayerPitch )` |
| `LayerPitchFineIncrease` / `…Decrease` | pitch fine rotary logic (`:686`) | `getPitchFineLabel()` prefix + `Stepped( getActionSetLayerPitch )` |

- Pitch is clamped to `Instrument::fPitchOffsetMinimum` and
  `Instrument::fPitchOffsetMaximum`, gain to the rotary's range.
- Every action does nothing when there is no layer at the selected index.
- The existing `LayerGain` and `LayerPitch` actions (absolute values with
  explicit instrument/component/layer arguments) stay unchanged.

Implemented on 2026-12-15:

- IDs 913–925 in the `ComponentEditor` block. `Description::Stepped` got an
  optional prefix for the pitch pairs: "Coarse: Set layer pitch (+)".
- The duplicate lambda became `ComponentView::duplicateLayer()`;
  `addNewLayer()` and `removeLayerButtonClicked()` are public now. Mute and
  solo click their buttons, gain and pitch step their rotaries by the arrow
  key step: a semitone for coarse, a cent for fine. The rotary ranges keep
  the pitch within the offset limits.
- The shortcut path checks `hasSelectedLayer()` first, so nothing is logged
  as error for a component without layers.
- Undo as revised for Phase 6: consecutive gain or pitch presses are a single
  step, coarse and fine together. The other actions are one step each.
- Adding, replacing and editing open modal dialogs and are skipped by the
  `EditorPathExerciser`. The `AudioFileBrowser` calls in `ComponentView` now
  use the `DialogProvider`, so tests can script them.
- Fixes found on the way: the `AudioFileBrowser` timer scrolling to the
  preset file now has the dialog as context. Before, it crashed if the
  dialog was closed within 50 ms. The undo texts of adding, replacing,
  duplicating and deleting a layer fell through to "Edit layer".

## Phase 8: `InstrumentEditor`

New strings: none. Every widget already has a `CommonStrings` tooltip or undo
string. All actions target the selected instrument and go through the existing
undo path (`pushInstrumentPropertyUndo` and the rotary callbacks). Rotaries and
spin boxes use the step, clamping and undo rules from Phase 6.

| Widget | Action(s) | Description |
|---|---|---|
| Name (`m_pNameLbl`, inline edit) | `RenameInstrument` (from Phase 3) | `getActionRenameInstrument()` |
| Pitch coarse (`m_pPitchCoarseRotary`) | `InstrumentPitchCoarseIncrease` / `…Decrease` | `getPitchCoarseLabel()` prefix + `Stepped( getActionSetInstrumentPitch )` |
| Pitch fine (`m_pPitchFineRotary`) | `InstrumentPitchFineIncrease` / `…Decrease` | `getPitchFineLabel()` prefix + `Stepped( getActionSetInstrumentPitch )` |
| Random pitch (`m_pRandomPitchRotary`) | `InstrumentRandomPitchIncrease` / `…Decrease` | `Stepped( getActionSetRandomPitch )` |
| Filter bypass (`m_pFilterBypassButton`) | `InstrumentFilterToggle` | `getActionToggleFilter()` |
| Filter cutoff (`m_pCutoffRotary`) | `InstrumentFilterCutoffIncrease` / `…Decrease` | `Stepped( getActionSetFilterCutoff )` |
| Filter resonance (`m_pResonanceRotary`) | `InstrumentFilterResonanceIncrease` / `…Decrease` | `Stepped( getActionSetFilterResonance )` |
| Attack (`m_pAttackRotary`) | `InstrumentAttackIncrease` / `…Decrease` | `Stepped( getActionSetAttack )` |
| Decay (`m_pDecayRotary`) | `InstrumentDecayIncrease` / `…Decrease` | `Stepped( getActionSetDecay )` |
| Sustain (`m_pSustainRotary`) | `InstrumentSustainIncrease` / `…Decrease` | `Stepped( getActionSetSustain )` |
| Release (`m_pReleaseRotary`) | `InstrumentReleaseIncrease` / `…Decrease` | `Stepped( getActionSetRelease )` |
| Gain (`m_pInstrumentGain`) | `InstrumentGainIncrease` / `…Decrease` | `Stepped( getActionSetInstrumentGain )` |
| Mute group (`m_pMuteGroupLCD`) | `InstrumentMuteGroupIncrease` / `…Decrease` | `Stepped( getActionSetMuteGroup )` |
| Stop note (`m_pIsStopNoteCheckBox`) | `InstrumentStopNoteToggle` | `getActionToggleStopNotes()` |
| Apply velocity (`m_pApplyVelocity`) | `InstrumentApplyVelocityToggle` | `getActionToggleApplyVelocity()` |
| MIDI out channel (`m_pMidiOutChannelLCD`) | `InstrumentMidiOutChannelIncrease` / `…Decrease` | `Stepped( getActionSetMidiOutChannel )` |
| MIDI out note (`m_pMidiOutNoteLCD`) | `InstrumentMidiOutNoteIncrease` / `…Decrease` | `Stepped( getActionSetMidiOutNote )` |
| Hi-hat group (`m_pHihatGroupLCD`) | `InstrumentHihatGroupIncrease` / `…Decrease` | `Stepped( getActionSetHihatGroup )` |
| Hi-hat min range (`m_pHihatMinRangeLCD`) | `InstrumentHihatMinRangeIncrease` / `…Decrease` | `Stepped( getActionSetHihatMinRange )` |
| Hi-hat max range (`m_pHihatMaxRangeLCD`) | `InstrumentHihatMaxRangeIncrease` / `…Decrease` | `Stepped( getActionSetHihatMaxRange )` |

Edge cases:

- Spin boxes with an "off" value (`ZeroAsOff` for the MIDI out channel,
  `MinusOneAsOff` for the hi-hat group) step into and out of "off" like the
  widget does.
- Hi-hat min range must not exceed max range, and the other way round. The
  shortcut path applies the same constraint as the spin box callbacks
  (`InstrumentEditor.cpp:540`, `:567`).
- Cutoff and resonance can be changed while the filter is bypassed, as with
  the rotaries.
- The MIDI out note label (`updateMidiNoteLabel()`) and the pitch LCD are
  updated after each step.

Implemented on 2026-12-16:

- IDs 1000–1034 in the `InstrumentEditor` block, in the order of the table
  above. `RenameInstrument` stays the action of Phase 3.
- `InstrumentEditor::step( Stepped, int )` and `toggle( Toggled )` with an
  enum per kind of property, instead of one method per widget. Rotaries step
  by `WidgetWithInput::stepValue()`, spin boxes by the new
  `LCDSpinBox::stepValue()`, which mirrors an arrow key press. The minimum
  is the "off" value of a spin box, so stepping enters and leaves "off" on
  its own. Toggles click their buttons.
- The widget callbacks push the undo commands, update the pitch LCD and keep
  the hi-hat range consistent, so the shortcuts need no logic of their own.
- Undo as revised for Phase 6: consecutive value presses are a single step,
  coarse and fine pitch together. Toggles are one step each.
- Deviations: cutoff and resonance do nothing while the filter is bypassed.
  The rotaries are inactive then and refuse input. The MIDI out note label
  only depends on a preference, not on the value, so it needs no update.

## Phase 9: `MainToolBar` and `BpmTap`

Most toolbar buttons already have an action, so this phase is mostly an audit.
It adds actions for the gaps only. All new actions go into
`Category::CommandNoArgs`, next to the existing transport and toggle actions,
so no new category label is needed.

Already covered, no new action:

| Widget | Existing action |
|---|---|
| Rewind (`m_pRwdButton`) | `JumpBarBackward` |
| Record (`m_pRecButton`) | `RecordReady` |
| Play/Pause (`m_pPlayButton`) | `PlayPauseToggle`, `CountInPauseToggle` |
| Stop (`m_pStopButton`) | `Stop` |
| Fast forward (`m_pFfwdButton`) | `JumpBarForward` |
| Pattern / Song mode (`m_pPatternModeAction`, `m_pSongModeAction`) | `SongModeToggle` |
| Loop song (`m_pSongLoopButton`) | `LoopModeToggle` |
| Metronome (`m_pMetronomeButton`) | `MetronomeToggle` |
| BPM (`m_pBpmSpinBox`) | `BPMIncreaseCoarse` / `…Fine`, `BPMDecreaseCoarse` / `…Fine` |
| Tap (`BpmTap::m_pTapButton`) | `TapTempo`, `BeatCounter` |
| MIDI control (`m_pMidiControlButton`) | `ShowMidiControlDialog` (Phase 1) |
| JACK transport (`m_pJackTransportAction`) | `JackTransportToggle` |
| JACK Timebase (`m_pJackTimebaseButton`) | `JackTimebaseToggle` |
| Show Playlist / Director / Mixer / Rack / Automation / Playback Track | `ShowPlaylist`, `ShowDirector`, `ShowMixer`, `ShowRack`, `ShowAutomation`, `ShowPlaybackTrack` |
| Show Preferences (`m_pShowPreferencesAction`) | `ShowPreferencesDialog` |

New actions:

| Widget | Action(s) | Description |
|---|---|---|
| Select mode (`m_pSelectAction`) | `EditorInputModeSelect` | `getSelectModeButton()` |
| Draw mode (`m_pDrawAction`) | `EditorInputModeDraw` | `getDrawModeButton()` |
| Pattern mode (`m_pPatternModeAction`) | `PatternMode` | "Pattern Mode", moved from `MainToolBar` (open, see below) |
| Song mode (`m_pSongModeAction`) | `SongMode` | "Song Mode", moved from `MainToolBar` (open) |
| Rubber Band batch mode (`m_pRubberBandAction`) | `RubberBandBatchModeToggle` | "Recalculate Rubberband modified samples if bpm will change", moved from `MainToolBar` (open) |
| IPC connection (`m_pIpcConnectionButton`) | `IpcConnectionToggle` | new string (open) |
| BeatCounter note length up/down (`BpmTap::m_pBeatLength{Up,Down}Btn`) | `BeatCounterBeatLengthIncrease` / `…Decrease` | new string + ` (+)` / ` (−)` (open) |
| BeatCounter number of taps up/down (`BpmTap::m_pTotalBeats{Up,Down}Btn`) | `BeatCounterTotalBeatsIncrease` / `…Decrease` | new string + ` (+)` / ` (−)` (open) |

`PatternMode` and `SongMode` set the mode explicitly. Unlike
`SongModeToggle`, they do the same thing no matter which mode is active, which
is what a user expects from a key that stands for one toolbar button.

Implementation:

- Each new action triggers the same code path as its button, so the
  toolbar's checked state, the status bar messages and the MIDI feedback stay
  in sync. `MainToolBar` and `BpmTap` get small public slots for this (for
  example `MainToolBar::setInput( Editor::Input )`, `BpmTap::stepBeatLength(
  int )`). The lambdas move into those slots. No button is clicked
  programmatically.
- Engine state is changed through `CoreActionController` or the setters the
  buttons already use (ADR 0027), wrapped in an undo command as described
  under [Undo](#undo). `PatternMode` / `SongMode` get a new
  `SE_setSongModeAction`, which the toolbar buttons and `SongModeToggle` use
  as well.

Edge cases:

- `RubberBandBatchModeToggle` does nothing while the Rubber Band CLI is not
  found, matching the hidden button.
- `IpcConnectionToggle` does nothing unless Hydrogen runs in connect-via-IPC
  mode (`HydrogenApp::isConnectViaIpcMode()`).
- The BeatCounter actions wrap around like the buttons do: the note length
  cycles through its values and the number of taps through 2 to 16. They are
  ignored under the same conditions as the tap button (Timeline active,
  external JACK Timebase controller).
- `PatternMode` / `SongMode` are no-ops when the mode is already active, and
  are rejected under the same conditions as the toolbar buttons.

Tests (GUI harness): trigger each new action and check the resulting
`Editor::Input`, song mode, `Preferences::getRubberBandBatchMode()` and
BeatCounter settings, plus the toolbar's checked state. Check the
wrap-around at both ends. `IpcConnectionToggle` is only tested for being a
no-op outside connect-via-IPC mode. Connecting is covered by the existing IPC
tests.

Implemented on 2026-12-16:

- IDs 39–48 in the `CommandNoArgs` block, in the order of the table above.
- `MainToolBar::setSongMode( Song::Mode )`, `toggleRubberBandBatchMode()`,
  `toggleIpcConnection()` and the existing `setInput()`, as well as
  `BpmTap::stepBeatLength( int )` and `stepTotalBeats( int )`. The button
  callbacks call them. `MainToolBar::activateSongMode( bool )` is gone.
- `SE_setSongModeAction` is pushed by `setSongMode()`, which the toolbar
  buttons, `PatternMode`, `SongMode` and `SongModeToggle` use. Its text is
  "Pattern Mode" or "Song Mode". As a result, `SongModeToggle` also shows
  the status bar message of the buttons.
- Whether the Rubber Band CLI exists is checked on every press, not only
  when the toolbar is created.
- Deviations: the BeatCounter actions are also ignored while MIDI clock
  sets the tempo, since the tap button is deactivated then as well. The
  BeatCounter buttons themselves stay available in all these cases, as
  before.

## Phase 10: Categories

Added on 2026-12-16. So far, the ID block of an action fixes its one
category, and `CommandNoArgs` collects actions of many GUI elements. This
phase lets an action be listed under every GUI element it belongs to, moves
the actions of the `Command*` categories to their GUI elements and makes the
Rack follow the shortcuts. Since 2026-12-17, it also runs the toolbar,
playlist and Rack shortcuts through their widgets (10e, 10f). Phases 11 to
15 build on it.

### 10a: Several categories per action

- `ActionInfo::category` becomes `categories`: a non-empty list without
  duplicates, `None` and `All`. The first entry is the *home* category. It
  owns the ID block (`categoryOf()`) and picks the `ShortcutHandler`
  executor (until 10c, also the argument prompt). The further entries only
  list the action under more GUI elements.
- `insertActionInfo( action, description, { extra categories } )`.
- An action still has one description and one set of key bindings. Where it
  is listed does not change what it does.
- *Preferences > Shortcuts*: the category filter matches any entry of the
  list. The category column shows all of them, home first, separated by
  ", ".
- Extra categories added in this phase:

| Action | Home | Also |
|---|---|---|
| `ShowPlaylist`, `ShowDirector`, `ShowMixer`, `ShowRack`, `ShowAutomation`, `ShowPlaybackTrack`, `ShowPreferencesDialog`, `ShowMidiControlDialog` | `MainMenu` | `MainToolBar` |
| `NewPattern` | `MainMenu` | `SongEditor` (button "Create new pattern") |
| `ImportDrumkit`, `ImportOnlineDrumkit`, `ImportOnlinePattern` | `MainMenu` | `SoundLibrary` (tree menus) |

  Later phases add theirs, for example the instrument mute and solo of
  Phase 13 (`Mixer`, also `PatternEditor`).

Tests: `ShortcutsTest` checks for every action that the home category is
`categoryOf( action )`, that the list has no duplicates and contains neither
`None` nor `All`, and the extra categories of the table above. A GUI test
filters *Preferences > Shortcuts* by both categories of an action and finds
it each time.

Implemented on 2026-12-16:

- `ActionInfo` holds `homeCategory` and `extraCategories` instead of one
  list, so an action cannot lack a home. `hasCategory()` matches either.
  `Shortcuts::categoriesToQString()` builds the column of *Preferences >
  Shortcuts*.
- The extra categories are added at the end of `createActionInfoMap()` by
  `addExtraCategories()`, which rejects `None`, `All` and duplicates.
- `ShortcutHandler` dispatches by `homeCategory`.
- Deviation: only `NewPattern` (also `SongEditor`) is listed twice so far.
  The rows of the table naming `MainToolBar` and `SoundLibrary` follow in
  10b, which creates these categories.

### 10b: `CommandNoArgs` is dropped

New categories, each with its own block of IDs:

| Category | IDs | Label |
|---|---|---|
| `MainToolBar` | 1100–1199 | "Main Toolbar" (new, approved 2026-12-16) |
| `Mixer` | 1200–1299 | `getMixerTab()` "Mixer" |
| `SoundLibrary` | 1300–1399 | "Library", moved from `Rack` (approved) |
| `SampleEditor` | 1400–1499 | "Sample Editor" (new, approved) |

The block 0–99 stays unused. The `CommandNoArgs` actions move to the block
of their new home and get new IDs. No release contains the shortcut code
(checked against the 1.2.x tags on 2026-12-16), so no migration is needed.

| Home | Actions |
|---|---|
| `MainToolBar` | `Play`, `Pause`, `Stop`, `PlayPauseToggle`, `PlayStopToggle`, `RecordReady`, `RecordStrobe`, `RecordStrobeToggle`, `RecordExit`, `JumpToStart`, `JumpBarForward`, `JumpBarBackward`, `BPMIncrease…` / `BPMDecrease…` (coarse, fine), `BeatCounter`, `TapTempo`, `MetronomeToggle`, `JackTransportToggle`, `JackTimebaseToggle`, `SongModeToggle`, `LoopModeToggle`, `CountIn`, `CountInPauseToggle`, `CountInStopToggle`, `Panic` and the Phase 9 actions |
| `Mixer` | `MasterMute`, `MasterUnmute`, `MasterMuteToggle`, `MasterVolumeIncrease`, `MasterVolumeDecrease` |
| `SongEditor` (also `PatternEditor`) | `PlayPauseToggleAtCursor` |
| `SongEditor` | `TimelineToggle` |
| `PlaylistEditor` | `PlaylistNextSong`, `PlaylistPrevSong` |
| `SoundLibrary` | `LoadNextDrumkit`, `LoadPrevDrumkit` |

`Panic`, `Pause`, `PlayStopToggle` and the `RecordStrobe…` / `RecordExit`
actions have no widget of their own. They go to `MainToolBar`, next to the
transport buttons (decided 2026-12-16).

`executeCommandNoArgs` is split among the executors of the new homes. The
actions keep their behaviour in this phase. `PlayPauseToggleAtCursor` keeps
receiving the object the key event was sent to. The plugin-host gate
(`isShortcutGatedUnderPluginHost`) is keyed by action and stays as it is.

Implemented on 2026-12-17:

- IDs: `MainToolBar` 1100–1136 and `Mixer` 1200–1204 in the order of the
  old block, `SoundLibrary` 1300–1301, `PlaylistNextSong` /
  `PlaylistPrevSong` 611–612, `PlayPauseToggleAtCursor` 808 and
  `TimelineToggle` 809. The markers `FirstWith0Args` / `LastWith0Args` are
  gone.
- The extra categories of the 10a table naming `MainToolBar` and
  `SoundLibrary` are added here.
- `executeMainToolBar()`, `executeMixer()` and `executeSoundLibrary()` are
  new. `executeSongEditor()` receives the object of the key event and runs
  `PlayPauseToggleAtCursor` and `TimelineToggle` before looking for a
  selected pattern. `executePlaylistEditor()` switches songs before looking
  for the editor.
- *Preferences > Shortcuts* lists `SampleEditor` once it holds actions
  (Phase 15).
- `PlayPauseToggleAtCursor` keeps its default bindings. It is the only
  action of an editor category with defaults.
- The bindings stored in `src/tests/data/preferences/current.conf` and
  `midi-instrument-mapping.conf` are moved to the new IDs.

### 10c: The `Command*Args` actions move to their GUI elements

Revised on 2026-12-17: instead of renaming `Command1Args`, `Command2Args` and
`CommandManyArgs` to `Midi*Args`, the three categories are dropped like
`CommandNoArgs`. Their actions move to the category of the GUI element
offering the same change, and the arguments become a property of the action.

- `ActionInfo::arguments`: the ordered list of values the user is asked for,
  empty for most actions.

  ```cpp
  enum class Argument {
      Bpm, Column, Pattern, PlaylistSong, Instrument, Component, Layer,
      Volume, Pan, FilterCutoff, Pitch, Gain, TagText
  };
  ```

  `ShortcutHandler` asks for them whenever the list is not empty, whatever
  the category. The range of each prompt follows from the song and from the
  arguments asked for before (`Component` from `Instrument`, `Layer` from
  `Component`). Canceling any prompt cancels the action.
- `ShortcutArgs` holds the values by `Argument` instead of the positional
  `sArg1` … `sArg4`.
- The home category still picks the executor. The ID blocks 100–399 are
  retired like 0–99.

| Action(s) | Home | Also | Arguments |
|---|---|---|---|
| `BPM` | `MainToolBar` | – | `Bpm` |
| `MasterVolume` | `Mixer` | – | `Volume` |
| `JumpToBar` | `SongEditor` | – | `Column` |
| `SelectNextPattern`, `SelectOnlyNextPattern`, `SelectAndPlayPattern` | `SongEditor` | – | `Pattern` |
| `PlaylistSong` | `PlaylistEditor` | – | `PlaylistSong` |
| `TimelineDeleteMarker`, `TimelineDeleteTag` | `SongEditor` | – | `Column` |
| `TimelineAddMarker` | `SongEditor` | – | `Column`, `Bpm` |
| `TimelineAddTag` | `SongEditor` | – | `Column`, `TagText` |
| `ToggleGridCell` | `SongEditor` | – | `Column`, `Pattern` |
| `SelectInstrument` | `PatternEditor` | `Mixer` | `Instrument` |
| `StripVolumeIncrease` / `…Decrease`, `StripMuteToggle`, `StripSoloToggle` | `Mixer` | – | `Instrument` |
| `StripVolume`, `StripPan` | `Mixer` | – | `Instrument`, `Volume` / `Pan` |
| `StripFilterCutoff` | `InstrumentEditor` | `Mixer` | `Instrument`, `FilterCutoff` |
| `LayerPitch`, `LayerGain` | `ComponentEditor` | – | `Instrument`, `Component`, `Layer`, `Pitch` / `Gain` |

- The instrument is asked for first, then what it narrows down, then the
  value. So far, the value came first for the `Strip*` and `Layer*`
  actions.
- The actions keep their behaviour in this sub-phase, MIDI path included.
  Sub-phases 10e and 10f and Phases 11 to 13 move them to their widgets.
- *Preferences > Shortcuts* no longer offers the three categories. Their
  labels "Commands (1 arg)" etc. are removed. Since nothing was renamed, the
  "MIDI actions (…)" labels approved on 2026-12-16 are not needed.
- The bindings in `src/tests/data/preferences/*.conf` move to the new IDs,
  as in 10b.

Tests: `ShortcutsTest` checks the home, extra categories and arguments of
every moved action, and that no action is left below ID 400 except the
virtual keyboard. The GUI tests of `GuiShortcutsCommandsTest` keep passing
with the new prompt order.

Implemented on 2026-12-17:

- IDs: `PlaylistSong` 613, `SelectInstrument` 723, `JumpToBar` to
  `ToggleGridCell` 810–818 in the order of the table, `LayerPitch` /
  `LayerGain` 926–927, `StripFilterCutoff` 1035, `BPM` 1137, `MasterVolume`
  and the `Strip…` actions 1205–1211. No configuration in `src/tests/data`
  bound one of them, so none was remapped.
- `ShortcutArgs` is a class holding one value per `Argument`.
  `executeShortcut()` refuses an action if one of its arguments is missing,
  instead of using 0 for it.
- The executors of the home categories handle the moved actions before
  looking for their editor, so they work as before without it. The layer
  actions go through the new `executeLayerValue()`.
- Deviation: the playlist song is asked for with the existing label "Song"
  (`getInputCaptureSong()`), which was meant for it, instead of "Pattern".
- The tag and tempo marker deletion keeps its column range up to the
  maximum number of bars. All other columns stay within the song.

### 10d: The Rack and the Mixer follow the shortcut

Before an action of the home category `InstrumentEditor`, `ComponentEditor`
or `SoundLibrary` runs, `ShortcutHandler` shows its tab:

- `HydrogenApp::showRack( true )` (in the tabbed layout, this also selects
  the tab containing the Rack), then
- the Rack tab: "Param." for `InstrumentEditor`, "Comp." for
  `ComponentEditor`, "Library" for `SoundLibrary`, and
- for `SoundLibrary` actions about one kind of artifact, the inner tab
  "Drumkits", "Patterns" or "Songs" of `SoundLibraryPanel`. Actions about no
  particular kind (rescan, search) keep the inner tab.

The tab is shown first, so inline editors (`RenameComponent`) and the
search field are visible when the action runs. Only the home category
counts. Actions merely listed under one of these categories switch nothing.

New API: `Rack::showTab( Rack::Tab )` and `SoundLibraryPanel::showTab(
SoundLibraryInfo::Type )`. `Rack::showInstrument()` and friends only enable
their tab, without showing it, and stay as they are for the shotlist.

This applies to the actions of Phases 5 to 8 as well. Their test suites can
drop their own tab handling in `setUp()`.

Likewise, an action of the home category `Mixer` first calls
`HydrogenApp::showMixer( true )` (decided 2026-12-16). In the tabbed layout,
this selects the Mixer tab. As of 10b, this applies to the master mute and
volume actions, which so far changed the value without showing the Mixer.

Tests: hide the Rack or select another tab, trigger an action of each
category, check the Rack, its tab and the inner library tab. The same with
the Mixer hidden and a `Mixer` action. Showing a tab or window is a view
change and adds no undo step.

Implemented on 2026-12-17:

- `ShortcutHandler::showElementOf()` runs in `executeShortcut()` after the
  plugin-host gate and the argument check, before the executor.
- `Rack::Tab` is `InstrumentEditor`, `ComponentEditor` or `SoundLibrary`.
  `SoundLibraryPanel::showTab()` shows instruments on the "Drumkits" tab and
  does nothing in an Open from Library dialog. `SoundLibraryTree::getType()`
  is new.
- So far, only `LoadNextDrumkit` / `LoadPrevDrumkit` select an inner
  library tab ("Drumkits"). Phase 14 adds its actions to `libraryTypeOf()`
  in `ShortcutHandler.cpp`.
- `GuiTestHelper::resetState()` restores the Rack tab and the inner library
  tab, since any shortcut may now change them. `GuiShortcutsComponentEditorTest`
  no longer shows its tab itself. `GuiShortcutsInstrumentEditorTest` never
  did.

### Shortcuts run through their widgets (10e, 10f, Phases 11–13)

Added on 2026-12-17. Many existing shortcuts call a `MidiAction` or
`CoreActionController` directly. That skips what the widget does on top:
its undo command, its checks (read-only spin boxes, unsaved changes), its
status bar message. From now on, a shortcut runs the code of the widget
offering the same change.

1. The widget's handler becomes a function that the widget and the
   shortcut both call, as `MainToolBar::setSongMode()` in Phase 9. Where the
   handler belongs to one of several widgets of the same kind (mixer strips,
   layers), the function takes the element it acts on.
2. Actions with an `Instrument`, `Component` or `Layer` argument first
   select that element, as a click on its row, strip or tab does, and then
   act like the action on the selected element. The editor showing it
   (Phase 10d) then shows the change.
3. Values are asked for in the unit the widget shows and within its range,
   no longer as MIDI values 0–127.
4. Value changes merge consecutive presses into one undo step, as for the
   other value actions.
5. `MidiAction` stays the path of MIDI input. Shortcuts no longer use it.
6. Without a widget, an action uses the functions of the widget closest to
   it (`Pause` and `PlayStopToggle` those of the play and stop buttons). Only
   where nothing in the GUI does the same, the core is called directly:
   `Panic`, `RecordStrobe`, `RecordStrobeToggle`, `RecordExit` and the
   virtual keyboard.

Each sub-phase and phase removes its actions from `GuiShortcutsCommandsTest`
and tests them in the suite of their GUI element, undo and redo included.
`GuiShortcutsCommandsTest` is gone once the last action has moved.

### 10e: Main toolbar and playlist through their widgets

| Action(s) | Widget path | Undo |
|---|---|---|
| `Play`, `Pause`, `Stop`, `PlayPauseToggle`, `PlayStopToggle` | `playBtnClicked()` / `stopBtnClicked()` of `MainToolBar` | exempt (transport) |
| `CountIn`, `CountInPauseToggle`, `CountInStopToggle` | the count-in entry of the play button | exempt (transport) |
| `RecordReady` | `recBtnClicked()` | exempt (transport) |
| `JumpBarForward` / `JumpBarBackward` | `fastForwardBtnClicked()` / `rewindBtnClicked()` | exempt (transport) |
| `JumpToStart` | the relocation of the stop button, without stopping | exempt (transport) |
| `BPMIncrease…` / `BPMDecrease…`, `BPM` | the BPM spin box, which pushes `SE_tempoChangeAction` | existing, merged |
| `BeatCounter`, `TapTempo` | the buttons of `BpmTap` | exempt (transport) |
| `MetronomeToggle` | the metronome button | exempt (application setting) |
| `LoopModeToggle` | the loop button | new command for button and shortcut (song property) |
| `JackTransportToggle`, `JackTimebaseToggle` | `jackTransportBtnClicked()`, `jackTimebaseBtnClicked()` | exempt (transport) |
| `PlaylistNextSong` / `PlaylistPrevSong`, `PlaylistSong` | `PlaylistTableWidget::loadCurrentRow()` on the row | exempt (replaces the song) |
| `PlayPauseToggleAtCursor` | switches the song mode by `MainToolBar::setSongMode()` | existing (`SE_setSongModeAction`) |

- The BPM actions keep their steps of 0.1 and 0.01. Like the spin box, they
  are no-ops while the Timeline or a JACK Timebase controller sets the
  tempo. So far, they changed the tempo anyway.
- The fast forward and rewind buttons only act in song mode. The shortcuts
  follow them. So far, they also moved in pattern mode.
- The playlist actions ask about unsaved changes of the current song, as
  `HydrogenApp::openFile()` does for a double click. So far, they discarded
  them.
- `LoadNextDrumkit` / `LoadPrevDrumkit` already use
  `MainForm::switchDrumkit()` and stay as they are.

Implemented on 2026-12-17:

- `MainToolBar` offers `startPlayback( bCountIn )`, `pausePlayback()`,
  `stopPlayback()`, `jumpToStart()`, `jumpBarForward()` /
  `jumpBarBackward()`, `setRecordMode()`, `setBpm()` / `stepBpm()`,
  `setMetronome()`, `setLoopMode()`, `toggleJackTransport()` and
  `toggleJackTimebase()`. The buttons call them. `BpmTap` offers
  `tapTempo()` and `countBeat()`, which the tap button calls.
- The shortcuts keep their meaning on top of them: `Play` only starts,
  `Pause` only pauses, the toggles decide by the transport state. The
  count-in toggles abort a count-in through `pausePlayback()` /
  `stopPlayback()`, which also deactivates record mode, as stopping does.
- `SE_setLoopModeAction` is new. Its text is the existing status message
  of the loop button, "Loop song = On" or "Loop song = Off", so no string
  was added. Unlike its button, which is only enabled in song mode, the
  shortcut keeps working in pattern mode.
- `TapTempo` and `BeatCounter` are ignored while tapping is unavailable,
  like the tap button.
- The JACK buttons warn through `DialogProvider` now. The editor path
  exerciser skips both JACK toggles because of the modal warning.
- `PlaylistEditor::loadSong()` and `PlaylistTableWidget::loadRow()` make the
  row current and load it like a double click. As before, the active song
  is not loaded again.
- Deviation: `HydrogenApp::openFile()` does not ask about unsaved changes,
  so a double click on a playlist row discards them, and the playlist
  shortcuts still do. Asking would change the double click as well and is
  left open.
- Fixed in passing: before transport entered the song (column -1), the fast
  forward button stopped playback instead of moving to the second column,
  as -1 was compared with an unsigned size.
- `PlayPauseToggleAtCursor` switches the mode by `setSongMode()` and starts
  by `startPlayback()`. Switching the mode adds one undo step.
- The tests moved from `GuiShortcutsCommandsTest` to
  `GuiShortcutsMainToolBarTest`, `GuiShortcutsPlaylistEditorTest` and
  `GuiShortcutsSongEditorTest`. They check the status messages of the
  buttons as a sign of the widget path.

### 10f: Instrument and component editor through their widgets

| Action | Widget path | Undo |
|---|---|---|
| `StripFilterCutoff` | selects the instrument, then the cutoff rotary of `InstrumentEditor` | existing (`SE_setInstrumentPropertyAction`), merged |
| `LayerPitch`, `LayerGain` | selects instrument, component and layer, then the pitch / gain rotaries of `ComponentView` | existing (`SE_setLayerPropertyAction`), merged |

Implemented on 2026-12-17:

- The values are asked in the unit and range of the rotaries: cutoff
  0–1, layer gain 0–5, layer pitch in semitones from −24.5 to 24.5, as the
  pitch display shows it. Rotaries and prompts share the range constants of
  `InstrumentEditor` and `ComponentView`. The labels stay, so no string was
  added.
- `InstrumentEditor::setFilterCutoff()` turns the cutoff rotary.
  `ComponentEditor::showLayer()` makes the component current, expands it
  and selects the layer, `ComponentView::setLayerGain()` turns the gain
  rotary and `ComponentView::setLayerPitch()` is called by the coarse and
  fine rotaries as well.
- The selection reaches the editors by event only. So the shortcuts update
  the editor right after selecting, before setting the value.
- Like its rotary, `StripFilterCutoff` does nothing but select the
  instrument while its filter is bypassed. So far, it activated the filter.
- The tests moved from `GuiShortcutsCommandsTest` to
  `GuiShortcutsInstrumentEditorTest` and `GuiShortcutsComponentEditorTest`.

## Phase 11: `SongEditorPanel`

Added on 2026-12-16. All actions are no-ops while their widget is disabled
(no song, pattern mode, no playback track, …), as clicks are.

| Widget | Action(s) | Undo |
|---|---|---|
| Playback track fader | `PlaybackTrackVolumeIncrease` / `…Decrease` | `SE_setPlaybackTrackPropertyAction`, consecutive presses merged |
| Load playback track | `PlaybackTrackLoad` (opens the file browser) | new for button and shortcut: `SE_replaceInstrumentAction` with the existing type `AddPlaybackTrack` |
| Delete playback track | `PlaybackTrackDelete` | existing |
| Edit playback track | `PlaybackTrackEdit` (opens `SampleEditor`) | exempt (dialog) |
| Mute playback track | `PlaybackTrackMuteToggle` | existing |
| Timeline | `TimelineToggle` (moved in Phase 10b) | new command for button and shortcut (song property) |
| Tag | `TimelineEditTag` (opens the tag dialog) | the dialog's edits are undoable already |
| Tempo marker | `TimelineEditTempoMarker` (opens the BPM dialog) | same |
| Clear pattern sequence | `ClearPatternSequence` (confirmation via `DialogProvider`) | existing macro |
| New pattern | `NewPattern` (extra category, Phase 10a) | existing |
| Selected / stacked pattern mode | `SelectedPatternMode`, `StackedPatternMode` | new command for buttons and shortcuts (song property) |
| Lock pattern editor | `PatternEditorLockedToggle` | new command for button and shortcut (song property) |
| Zoom in / out | `SongEditorZoomIn`, `SongEditorZoomOut` | exempt (view, stored as preference) |

Moved here in 10c and run through their widgets from this phase on (added
2026-12-17, see [Shortcuts run through their
widgets](#shortcuts-run-through-their-widgets-10e-10f-phases-1113)):

| Action(s) | Widget path | Undo |
|---|---|---|
| `JumpToBar` | a click into the position ruler | exempt (transport) |
| `SelectNextPattern`, `SelectOnlyNextPattern`, `SelectAndPlayPattern` | a click into the pattern list: selects the pattern, in stacked mode toggles it as next pattern. `SelectOnlyNextPattern` clears the other next patterns first, `SelectAndPlayPattern` starts playback like the play button. | exempt (selection, transport) |
| `TimelineAddMarker`, `TimelineDeleteMarker` | the functions of the tempo marker dialog (`SongEditorPanelBpmWidget`) | existing (`SE_editTimelineAction`, `SE_deleteTimelineAction`) |
| `TimelineAddTag`, `TimelineDeleteTag` | the functions of the tag dialog (`SongEditorPanelTagWidget`) | existing (`SE_editTagAction`) |
| `ToggleGridCell` | a click into a cell of `SongEditor` | existing (`SE_addOrRemovePatternCellAction`) |

- The tag and tempo marker dialogs open at the column of the song editor
  cursor (`SongEditor::getCursorPosition()`), for the shortcuts and for the
  buttons. So far, the buttons open them at column 0 (decided 2026-12-16).
- `TimelineToggle` switches from `CoreActionController::toggleTimeline()` to
  the button's code path, so the status bar message and the modified flag of
  the song are the same for both.
- Bugs fixed in this phase (decided 2026-12-16), each with a test failing
  first:
  - The timeline button is not checkable, so its status bar message always
    says "Off" (`SongEditorPanel.cpp:333`).
  - The zoom slots are swapped relative to their buttons, and the unclamped
    width is stored as preference (`SongEditorPanel.cpp:468`, `:1180`).
- Out of scope: the automation combo (one entry, no handler) and the scroll
  bars.

Split on 2026-12-17 into 11a (the actions moved in 10c and
`TimelineToggle`), 11b (playback track) and 11c (the remaining new
actions).

### 11a: Moved actions and `TimelineToggle`

Implemented on 2026-12-17:

- `SongEditorPositionRuler::locateToColumn()` is called by a click into the
  ruler and by `JumpToBar`. In pattern mode, both switch to song mode by
  `MainToolBar::setSongMode()`, as one undo step with status message
  (decided 2026-12-17). So far, the click switched without undo step.
- `SongEditorPatternList::selectPattern()` and `toggleNextPattern()` are
  called by its clicks and by `SelectNextPattern`, `SelectOnlyNextPattern`
  and `SelectAndPlayPattern`. The latter starts playback by
  `MainToolBar::startPlayback()`.
- Deviation: in stacked mode, `SelectOnlyNextPattern` keeps the
  `MidiAction`, as nothing in the GUI drops the other next patterns and the
  `CoreActionController` offers no such function (decided 2026-12-17).
- `SongEditorPanel::toggleTimeline()` is called by the Timeline button and
  `TimelineToggle`. It pushes the new `SE_activateTimelineAction`, whose
  text is the status message "Timeline = On" / "Off", so no string was
  added. Like the button, it does nothing in pattern mode. The status
  message bug is fixed.
- `SongEditorPanelBpmWidget::setTempoMarker()` / `deleteTempoMarker()` and
  `SongEditorPanelTagWidget::setTag()` are called by the dialogs and the
  timeline actions, which are undoable now. Like the ruler, the tempo
  marker actions are ignored while the Timeline is disabled. Deleting where
  there is no marker or tag adds no undo step.
- The prompts of `TimelineAddMarker` and `TimelineAddTag` accept columns up
  to the maximum number of bars, as the dialogs do. So far, only columns
  within the song.
- `SongEditor::editCell()` is called by clicks, Enter and `ToggleGridCell`.
  As a click does, adding a cell moves the cursor to it.
- The tests moved from `GuiShortcutsCommandsTest` to
  `GuiShortcutsSongEditorTest`.

### 11b: Playback track

Implemented on 2026-12-17:

- New actions 819 to 824 (`PlaybackTrackVolumeIncrease` / `…Decrease`,
  `PlaybackTrackLoad`, `PlaybackTrackDelete`, `PlaybackTrackEdit`,
  `PlaybackTrackMuteToggle`) without arguments. Their descriptions reuse the
  strings of the undo steps, so no string was added.
- `SongEditorPanel::loadPlaybackTrack()`, `deletePlaybackTrack()`,
  `editPlaybackTrack()`, `togglePlaybackTrackMute()` and
  `stepPlaybackTrackVolume()` are called by the widgets and the actions.
  Like the widgets, they do nothing in pattern mode or without a playback
  track.
- While the playback track row is hidden, the actions show it first, like
  the Mixer and the rack tabs in 10d (decided 2026-12-17). Its widgets are
  not updated while hidden.
- Loading is undoable now (`SE_replaceInstrumentAction` with type
  `AddPlaybackTrack`) and marks the song modified, by the button, the
  action and dropping a file onto the waveform alike
  (`SongEditorPanel::loadPlaybackTrackFile()`). The instrument is created
  by the new `Instrument::createPlaybackTrack()`. The file browser is
  opened by the `DialogProvider`.
- `Hydrogen::loadPlaybackTrack()`, `IEngineAccess::loadPlaybackTrack()` and
  `IpcOpcode::LoadPlaybackTrack` were removed, as nothing used them anymore
  (decided 2026-12-18). The IPC protocol is not released yet, so its version
  was kept.
- Volume presses are merged like dragging the fader, each mute press is a
  step of its own.
- Bug fixed: the "Playback Track" entry of the View menu was checked only
  at startup. It now follows the visibility of the row.
- `EditorPathExerciser` skips the load and edit actions, as they open
  dialogs.

### 11c: Remaining buttons

Implemented on 2026-12-18:

- New actions 825 to 832 (`TimelineEditTag`, `TimelineEditTempoMarker`,
  `ClearPatternSequence`, `SelectedPatternMode`, `StackedPatternMode`,
  `PatternEditorLockedToggle`, `SongEditorZoomIn`, `SongEditorZoomOut`)
  without arguments.
- Strings (decided 2026-12-18): "Edit tempo marker", "Clear pattern
  sequence", "selected pattern mode", "stacked pattern mode", "Zoom in" and
  "Zoom out" were moved unchanged into `CommonStrings`. "Edit tag" and
  "Toggle pattern editor lock" were added. The tag, tempo marker and zoom
  buttons got them as tool tips.
- `SongEditorPanel::editTag()`, `editTempoMarker()`, `clearSequence()`,
  `setPatternMode()`, `togglePatternEditorLocked()`, `zoomIn()` and
  `zoomOut()` are called by the buttons and the actions. Nothing happens
  while a button is disabled.
- The tag and tempo marker dialogs open at the column of the cursor. They
  and the confirmation of clearing are shown by the `DialogProvider`.
- New `SE_setPatternModeAction` and `SE_setPatternEditorLockedAction`, one
  step per press. Choosing the active pattern mode adds no step.
- Zoom bug fixed: the slots are named after what they do, and the clamped
  width is stored and passed to the ruler and the automation view. Beyond
  the plan, widths stored out of range by older versions are clamped on
  startup, and the automation view starts at the width of the song editor
  instead of 16.
- `EditorPathExerciser` skips the three actions opening dialogs.

## Phase 12: `PatternEditorPanel`

Added on 2026-12-16. Actions acting on the pattern size are no-ops while no
pattern is selected, as the spin boxes are inactive then.

| Widget | Action(s) | Undo |
|---|---|---|
| Edit mode | `PatternEditorEditModeToggle` | exempt (view) |
| Drum / piano roll editor | `ShowDrumPatternEditor`, `ShowPianoRollEditor` | exempt (view) |
| Hear new notes | `HearNewNotesToggle` | exempt (application setting) |
| Quantize | `QuantizeEventsToggle` | exempt (application setting) |
| Pattern size numerator | `PatternSizeNumeratorIncrease` / `…Decrease` | `SE_patternSizeChangedAction`, merged |
| Pattern size denominator | `PatternSizeDenominatorIncrease` / `…Decrease` | same |
| Resolution | `GridResolutionIncrease` / `…Decrease` | exempt (application setting) |
| Note property (`NotePropertiesRuler`) | `NotePropertySelectNext` / `…Previous` | exempt (view) |
| Zoom in / out | `PatternEditorZoomIn`, `PatternEditorZoomOut` | exempt (view, stored as preference) |
| Sidebar row (added 2026-12-17) | `SelectInstrument` (moved here in 10c, also `Mixer`) selects its row like a click | exempt (selection) |

- The spin boxes step by `LCDSpinBox::stepValue()` (Phase 8), so the
  denominator steps through 1, 2, 3, 4, 6, 8, 12, … like its arrow keys.
- The resolution steps through the entries of its combo box, skipping the
  separators, from "1/4" to "off". It stops at both ends.
- The note property steps through velocity, pan, lead and lag, key and
  octave, and probability. It stops at both ends.
- Bug fixed in this phase (decided 2026-12-16), with a test failing first:
  a click on a pattern tab never selects its pattern. The condition
  compares an entry with itself, and the bounds check uses `<=`
  (`PatternEditorPanel.cpp:220`).
- Out of scope: shortcuts for the pattern tab bar (its selection is already
  covered by the pattern list navigation of Phase 4) and the drumkit label.

Split on 2026-12-18 into 12a (views and settings of the tool bar) and 12b
(pattern size, `SelectInstrument` and the pattern tab bug).

### 12a: Views and settings

Implemented on 2026-12-18:

- New actions 724 to 734 (`PatternEditorEditModeToggle`,
  `ShowDrumPatternEditor`, `ShowPianoRollEditor`, `HearNewNotesToggle`,
  `QuantizeEventsToggle`, `GridResolutionIncrease` / `…Decrease`,
  `NotePropertySelectNext` / `…Previous`, `PatternEditorZoomIn` / `…Out`)
  without arguments and without undo steps.
- Strings (decided 2026-12-18): "Edit mode", "Show drumkit editor", "Show
  piano roll editor", "Zoom in" and "Zoom out" are reused. "Hear new
  notes", "Quantize keyboard/midi events to grid" and "Select note
  properties" were moved unchanged into `CommonStrings`. "Select grid
  resolution" was added and is the tool tip of the resolution combo box.
- Descriptions have to be unique, so the zoom actions of both editors are
  composed with the name of their editor, e.g. "Song Editor: Zoom in".
- `PatternEditorPanel::toggleEditMode()`, `setHearNewNotes()`,
  `setQuantizeEvents()`, `stepGridResolution()`, `stepNoteProperty()`,
  `zoomIn()` and `zoomOut()` are called by the widgets and the actions.
- Known issue, not fixed: the grid width is stored as an integer, so zoom
  levels like 1.5 are truncated in the preferences.
- Follow-up (2026-12-18): changing the grid resolution is undoable
  (`SE_setGridResolutionAction`), both in the combo box and by the actions.
  Successive changes, by the actions and in the combo box alike, are merged
  into one undo step.

### 12b: Pattern size, instrument selection and tabs

Implemented on 2026-12-18:

- New actions 735 to 738 (`PatternSizeNumeratorIncrease` / `…Decrease`,
  `PatternSizeDenominatorIncrease` / `…Decrease`) step the spin boxes via
  `LCDSpinBox::stepValue()`. Their changes reach
  `PatternEditorPanel::patternSizeChanged()` like changes made in the spin
  boxes and are undoable. Successive changes, by the actions and by hand
  alike, are merged into one undo step (decided 2026-12-18).
  The denominator steps through the common denominators, from other values
  to the neighbouring ones, and the numerator does not step below one, like
  the arrow keys. Without a pattern, the actions do nothing.
- Strings (decided 2026-12-18): "Pattern size numerator" and "Pattern size
  denominator" were added and are the tool tips of the spin boxes.
- `SelectInstrument` selects the row of the instrument via
  `PatternEditorPanel::selectInstrument()`, the way a click on the row does,
  instead of a MIDI action. Out of range numbers are clamped.
- Bug fix: a click on a pattern tab did not select its pattern.

## Phase 13: `Mixer`

Added on 2026-12-16. Instrument actions act on the selected instrument
(`Hydrogen::getSelectedInstrumentNumber()`), which is the cursor row of the
pattern editor and the strip with the lit selection LED. They step their
widget by `WidgetWithInput::stepValue()`, so every change goes through the
same `SE_setStripPropertyAction` / `SE_setMasterPropertyAction` as a mouse
edit.

| Widget | Action(s) | Categories | Undo |
|---|---|---|---|
| Strip mute / solo | `InstrumentMuteToggle`, `InstrumentSoloToggle` | `Mixer`, also `PatternEditor` | `SE_setStripPropertyAction` |
| Strip fader | `InstrumentVolumeIncrease` / `…Decrease` | `Mixer` | same, merged |
| Strip pan | `InstrumentPanIncrease` / `…Decrease` | `Mixer` | same, merged |
| Strip play sample | `InstrumentPlaySample`, `StopAllSamples` (right click) | `Mixer` | exempt (preview) |
| Master fader | `MasterVolumeIncrease` / `…Decrease` (moved in 10b) | `Mixer` | `SE_setMasterPropertyAction`, merged |
| Master mute | `MasterMuteToggle`, `MasterMute`, `MasterUnmute` (moved in 10b) | `Mixer` | `SE_setMasterPropertyAction` |
| Humanize velocity / time, swing | `HumanizeVelocityIncrease` / `…Decrease`, `HumanizeTime…`, `Swing…` | `Mixer` | `SE_setMasterPropertyAction`, merged |
| Peak | `ShowInstrumentPeaksToggle` | `Mixer` | exempt (application setting) |
| Mixer settings | `ShowMixerSettings` (opens the dialog, via `DialogProvider`) | `Mixer` | exempt (dialog) |

- The mute and solo buttons of `PatternEditorSidebar` switch from
  `CoreActionController` to `SE_setStripPropertyAction`, so the same mute is
  undoable from the sidebar as it already is from the mixer.
- The master actions switch from their `MidiAction` path to the widgets.
  This makes them undoable and changes the volume step from 0.05 to the
  fader's keyboard step of 1.5 % (decided 2026-12-16: being undoable
  matters more than the step).
- Mixer actions show the Mixer first (Phase 10d).
- Bug fixed in this phase (decided 2026-12-16), with a test failing first:
  `Key_Home` is checked twice in faders and rotaries, so End does nothing
  (`WidgetWithInput.cpp:314`).
- `SelectRowAbove` / `SelectRowBelow` (Phase 3) get `Mixer` as an extra
  category, to move the selection between strips.
- Revised on 2026-12-17: the `Strip…` actions and `MasterVolume`, moved
  here in 10c, run through the mixer as well. The `Strip…` actions select
  their instrument first and then act like the corresponding `Instrument…`
  action. `MasterVolume` and `StripVolume` set the fader, `StripPan` the
  pan rotary, to the value asked for. Undo: `SE_setStripPropertyAction` /
  `SE_setMasterPropertyAction`.

Split on 2026-12-18 into 13a (strip of the selected instrument) and 13b
(master strip, peaks, settings and the `Strip…` / `MasterVolume` actions).

### 13a: Strip of the selected instrument

Implemented on 2026-12-18:

- New actions 1212 to 1219 (`InstrumentMuteToggle`, `InstrumentSoloToggle`,
  `InstrumentVolumeIncrease` / `…Decrease`, `InstrumentPanIncrease` /
  `…Decrease`, `InstrumentPlaySample`, `StopAllSamples`) without arguments.
  They call `MixerLine::toggleMute()`, `toggleSolo()`, `stepVolume()`,
  `stepPan()`, `playSample()` and `stopAllSamples()` of the strip returned
  by `Mixer::getMixerLine()`, which the widgets of the strip call as well.
  Without a selected instrument of the kit, they do nothing.
- Strings (decided 2026-12-18): "Toggle strip mute", "Toggle strip solo",
  "Set strip volume" and "Set strip pan" are reused, "Play sample" and "Stop
  all samples" were added.
- Undo (decided 2026-12-18): clicks on mute and solo buttons are not merged
  anymore. Each toggle is an undo step of its own, in the mixer, in the
  sidebar and by the actions. Volume and pan steps are merged.
- The mute and solo buttons of the pattern editor sidebar push
  `SE_setStripPropertyAction` instead of calling `CoreActionController`.
- `SelectNextInstrumentRow` / `SelectPreviousInstrumentRow` got `Mixer` and
  `InstrumentMuteToggle` / `InstrumentSoloToggle` got `PatternEditor` as
  extra category.
- Bug fix: End did nothing in faders and rotaries.
- `QObject` is not the first base of `PixmapWidget` and its subclasses, so
  `findChildren<MixerLine*>()` returns wrong addresses. Tests look them up
  via `findChildren<QWidget*>()` and `dynamic_cast`.

### 13b: Master strip, mixer buttons and the `Strip…` actions

Implemented on 2026-12-18:

- New actions 1220 to 1227 (`HumanizeVelocityIncrease` / `…Decrease`,
  `HumanizeTimeIncrease` / `…Decrease`, `SwingIncrease` / `…Decrease`,
  `ShowInstrumentPeaksToggle`, `ShowMixerSettings`) without arguments.
- Strings (decided 2026-12-18): the humanize and swing descriptions are
  reused with (+) / (−). "Show instrument peaks" and "Mixer Settings" moved
  unchanged into `CommonStrings`.
- The master actions (`MasterMute`, `MasterUnmute`, `MasterMuteToggle`,
  `MasterVolumeIncrease` / `…Decrease`, `MasterVolume`) and the `Strip…`
  actions do not send MIDI actions anymore. They act on the widgets of the
  master strip and of the strip of the instrument asked for, and are
  undoable like them. Steps are the keyboard steps of the widgets. Values
  asked for are still MIDI values (0 to 127), mapped to the range of the
  widget. Like edits of their widgets, the `Strip…` actions select their
  instrument.
- Clicks on the master mute button are not merged anymore (decided
  2026-12-18 for all mute and solo buttons).
- The mixer settings dialog is shown via `DialogProvider`.

## Phase 14: `SoundLibraryPanel`

Added on 2026-12-16, navigation and folders revised the same day. All
actions act on the library in the Rack, not on the standalone "Open from
library" dialog. Actions of one tree show its tab first (Phase 10d).

Navigation, exempt from undo:

| Action(s) | Effect |
|---|---|
| `DrumkitTreeSelectAbove` / `…Below` | makes the visible item above / below the current one current in the drumkit tree |
| `PatternTreeSelectAbove` / `…Below` | the same in the pattern tree |
| `SongTreeSelectAbove` / `…Below` | the same in the song tree |
| `LibraryItemExpand` / `LibraryItemCollapse` | expands / collapses the current item of the shown tree |
| `RescanSoundLibrary` | the rescan button |
| `FocusSoundLibrarySearch` | focuses the search field and selects its text |

- Above and below follow `QTreeWidget::itemAbove()` / `itemBelow()`: every
  visible item counts, whatever its level. Folders, drumkits and the
  instruments of an expanded drumkit are reached alike, and the selection
  moves into a folder or back to its parent level as the rows suggest
  (decided 2026-12-16). Collapsed items are skipped together with their
  children.
- The new item becomes the only selected one, as for a click, and is
  scrolled into view. The actions stop at both ends.
- They load nothing and, unlike a click on an instrument, play no preview.
  `LoadNextDrumkit` / `LoadPrevDrumkit` keep loading the next kit of the
  database.
- Expand and collapse act on items with children: folders and drumkits.
  Otherwise, and when the item is already expanded or collapsed, they are
  no-ops. They act on the tree of the shown inner tab, like rescan and
  search. Expanding or collapsing a drumkit keeps selecting it, as it does
  today.

Context menu entries act on what their menu acts on: the current item, and
for Add and Delete the selection. The popup `QAction`s get
`ShortcutHandler::bind( …, Scope::ContextMenu )`. Entries disabled in the
menu (Delete on read-only items, Remove on built-in folders, entries other
than Add and Delete with several items selected) are no-ops, as are actions
whose menu the current item does not show.

| Item | Action(s) | Undo |
|---|---|---|
| Drumkit | `DrumkitLoad` | existing (`SE_switchDrumkitAction`) |
| Drumkit | `DrumkitProperties`, `DrumkitDuplicate`, `DrumkitDelete`, `DrumkitExport` | exempt (file output) |
| Drumkit | `ImportDrumkit`, `ImportOnlineDrumkit` (extra category, Phase 10a) | – |
| Instrument below a drumkit | `LibraryInstrumentAdd` | existing (`SE_addInstrumentAction`) |
| Pattern | `LibraryPatternAdd` | existing (`SE_insertPatternAction`) |
| Pattern | `LibraryPatternProperties`, `…Duplicate`, `…Delete` | exempt (file output) |
| Pattern | `ImportOnlinePattern` (extra category) | – |
| Song | `LibrarySongLoad` | exempt (replaces the song and its undo history, like `OpenSong`) |
| Song | `LibrarySongProperties`, `…Duplicate`, `…Delete`, `…OnlineImport` | exempt (file output) |
| Top-level folder | `LibraryFolderAdd` (opens the folder dialog) | existing (`SE_modifyCustomLibraryDirsAction`) |
| Top-level folder | `LibraryFolderRemove` | same |

- The descriptions use the composed format with the kind of item as
  prefix, for example "Drumkit: Load" and "Instrument: Add".
- `LibraryFolderAdd` does not depend on the item, so it acts whatever is
  current. `LibraryFolderRemove` acts on a custom top-level folder only.
  Both concern the whole library and keep the inner tab.
- The dialogs of `SoundLibraryTree`, the folder dialog included, go through
  `DialogProvider`. Their actions join the `skipSet` of
  `EditorPathExerciser`.
- While the search field has focus, it consumes the keys it handles itself,
  as any line edit does.

Split on 2026-12-18 into 14a (navigation) and 14b (context menu entries).

### 14a: Navigation

Implemented on 2026-12-18:

- New actions 1302 to 1311 as in the table above, without arguments.
- Strings (decided 2026-12-18): the tree actions compose the tab labels and
  "Select row above" / "Select row below", e.g. "Drumkits: Select row
  above". "Library: Expand item" / "Library: Collapse item" and "Rescan
  library" are new, the latter also as tool tip of the rescan button.
  "Library: Search..." reuses the placeholder of the search field.
- Above and below use `QTreeView::moveCursor()`, like the arrow keys, and
  select via `SoundLibraryTree::selectionCommand()` with a plain click.
  Without a current item, the first visible item becomes current. Items
  hidden by the search are skipped.
- Focusing the search selects its text, also while it has focus already.
- The tree and expand / collapse actions focus their tree, which marks its
  current item. While a tree of the library has focus, keys bound to
  shortcuts are left to the `ShortcutHandler` instead of the keyboard
  search and other key handling of the tree (fixed on 2026-12-18 after
  manual testing). Unbound keys, like the arrow keys by default, are still
  handled by the tree. The tree of the Open from Library dialog keeps all
  its keys.

### 14b: Context menu entries

Implemented on 2026-12-18:

- New actions 1312 to 1328 as in the table above, without arguments.
- Strings (decided 2026-12-18): the tab labels are the prefixes, as in
  14a, e.g. "Drumkits: Load", "Patterns: Properties", "Songs: Online
  Import". "Pattern: Properties" was taken by `EditPatternProperties`.
  "Instrument: Add" reuses the label of the instrument button. The folder
  entries keep their texts. No new strings.
- `SoundLibraryTree::triggerMenuEntry()` triggers the entry bound to the
  action in the menu the current item would show (`popupMenu()`, shared
  with the right click). Missing and disabled entries are no-ops.
  `LibraryFolderAdd` calls `actionAddFolder()` directly.
- The Import / Online Import entries are bound to `ImportDrumkit`,
  `ImportOnlineDrumkit` and `ImportOnlinePattern`, so they show their keys.
- All dialogs of `SoundLibraryTree` go through `DialogProvider`. The
  actions opening them are skipped by `EditorPathExerciser`.

## Phase 15: `SampleEditor`

Added on 2026-12-16. The actions only act while the sample editor is open
(`HydrogenApp::getSampleEditor()`). While it plays a preview, its widgets are
locked and only the play actions act.

| Widget | Action(s) | Undo |
|---|---|---|
| Start, loop and end markers | `SampleStartMarkerLeft` / `…Right`, `SampleLoopMarker…`, `SampleEndMarker…` | `SE_changeSliderAction`, merged |
| Loop count | `SampleLoopCountIncrease` / `…Decrease` | `SE_changeLoopsAction`, merged |
| Loop mode | `SampleLoopModeNext` / `…Previous` | `SE_changeLoopsAction` |
| Length (Rubber Band) | `SampleLengthIncrease` / `…Decrease` | `SE_changeRubberbandAction`, merged |
| Pitch (Rubber Band) | `SamplePitchCoarse…` / `SamplePitchFine…` (`Increase` / `Decrease`) | same, merged |
| Crispness (Rubber Band) | `SampleCrispnessIncrease` / `…Decrease` | same, merged |
| Envelope type | `SampleEnvelopeTypeToggle` | exempt (view) |
| Apply | `SampleApply` | existing (`SE_replaceInstrumentAction`) |
| Play / play original | `SamplePlay`, `SamplePlayOriginal` | exempt (preview) |

- A marker moves by 0.1 % of the frames of the original sample, at least
  one frame (1 % until 2026-12-19, which was too coarse). The setters clamp it and keep start ≤ loop ≤ end, as for a drag.
  Each marker has its own pair of actions instead of acting on the selected
  marker, which the user cannot see without the detail view.
- Coarse pitch steps by a semitone, fine pitch by 0.01, as in Phase 8.
- Pitch and crispness are no-ops while the length is "off", as their widgets
  are inactive then. All Rubber Band actions are no-ops while the section is
  hidden.
- Apply is a no-op while there is nothing to apply. Play and play original
  start and stop like their buttons.
- Tests need to run actions while the modal dialog is open. If
  `DialogProvider` cannot yet run a callback inside `exec()`, this phase adds
  that first.
- Bugs fixed in this phase (decided 2026-12-16), each with a test failing
  first:
  - The crispness handler is connected to the length combo, so choosing a
    crispness alone changes nothing (`SampleEditor.cpp:582`). The crispness
    actions depend on this fix.
  - An envelope check uses `nIndex != 1` where `-1` is meant
    (`SampleEditor.cpp:1034`).
- Out of scope: the zoom slider and the envelope points.

Implemented on 2026-12-18:

- Actions 1400 to 1421, without arguments or default keys.
- Strings (decided 2026-12-18): the three marker tooltips moved into
  `CommonStrings` and are used as "… (−)" / "… (+)". New: "Set loop count",
  "Set loop mode", "Set sample length", "Set sample pitch" (prefixed
  "Coarse" / "Fine" like the layer pitch), "Set crispness", "Toggle envelope
  type", "Play original sample". Apply and Play are composed with "Sample
  Editor". The undo texts are the existing ones.
- `DialogProvider` needed no change: the scripted provider hands the editor
  to a callback instead of running `exec()`, so tests trigger actions while
  `HydrogenApp::getSampleEditor()` is set.
- The combo handlers became member functions shared by the actions. The
  crispness one is connected to its own combo now.
- As for a choice in the combos, steps of the loop mode, length and
  crispness are merged into one undo step each. All combos stop at their
  ends.
- Pitch and crispness act while their widgets are enabled. The editor
  enables them once the sample was recomputed after the length left "off",
  20 ms later.
- A marker pushed by another one keeps its old value in its spin box. Its
  action steps from the actual position nonetheless.
- Apply checks for changes itself, since a preview enables the button again
  even without changes.

## Decisions taken during the phases

All decisions that were still open on 2026-12-16 were settled before the
phase they belonged to (status of 2026-12-19):

1. **Strings.** Each phase asked for its strings before implementing them
   and records the outcome in its "Strings (decided …)" note.
   - The category labels "Main Toolbar", "Library" and "Sample Editor" were
     approved on 2026-12-16 (see 10a). The labels "Commands (1 arg)" etc.
     were removed in 10c.
   - Moved unchanged into `CommonStrings`, new strings and composed
     descriptions: see the notes of 11c, 12a, 12b, 13a, 13b, 14a, 14b and
     15.
   - Two deviations from the proposals. The library actions compose the tab
     labels ("Drumkits", "Patterns", "Songs") instead of "Drumkit",
     "Pattern" and "Song", since "Pattern: Properties" was taken (14b). The
     sample editor reuses its existing undo texts instead of new ones (15).
2. **Running through the widgets** (proposed on 2026-12-17) was confirmed
   before 10c and implemented in 10c to 13b. The rules are under "Shortcuts
   run through their widgets", the behaviour changes in the notes of 10e.

Decided on 2026-12-16 and worked into the phases above:

- The bugs found while planning are fixed in the phase touching their
  widget: timeline button and song editor zoom in Phase 11, pattern tab bar
  in Phase 12, End in faders and rotaries in Phase 13, crispness and
  envelope in Phase 15.
- The actions without a widget go to `MainToolBar` (10b).
- The master volume and mute switch to the mixer widgets. Being undoable
  matters more than keeping the step of 0.05 (Phase 13).
- The tag and tempo marker dialogs open at the song editor cursor, for the
  buttons as well (Phase 11).
- `Mixer` actions show the Mixer (10d).
- The library folder entries and "Add" on instruments are in scope. Above
  and below move to the visible neighbouring item at any level, and a pair
  of actions expands and collapses folders and drumkits (Phase 14).

## Applies to every phase

- **Run the tests** before starting a phase.
- **Red/green TDD.** Core logic is tested in `src/tests`. GUI effects are
  tested with the in-process GUI harness from [ADR
  0041](../decisions/0041-in-process-gui-test-harness.md): one suite per phase
  that binds the new actions, presses their keys, checks the resulting core
  state, undoes, and checks that the original state is restored. Every test
  starts with `___INFOLOG( "" );` and ends with `___INFOLOG( "passed" );`.
- **Each new action** gets an `ActionInfo` entry (category plus
  `Description`), a dispatch branch in its category's `ShortcutHandler` method,
  and a `ShortcutHandler::bind()` call on the corresponding popup `QAction`
  where one exists.
- **CHANGELOG.md:** one user-facing entry per phase, none for Phase 0a.
- **Style:** `.clang-format` and `DEVELOPERS.md`. Builds must work with
  Qt >= 5.15.
- **Commits:** H (build split, harness, `DialogProvider`), T, 0a, 0b, 1, 2,
  3 (refactor, then feature), 4, 5, 6, 7, 8, 9, 10 (one per sub-phase, a to
  f), 11, 12, 13, 14, 15. Commits are made by the user after each phase;
  the phase summary suggests the messages.

## Prerequisites

Phases H and T are done before Phase 0a. Every later phase adds its own suite
to the harness.

## String decisions

Settled on 2026-12-08:

1. **Increase/decrease descriptions** use a ` (+)` / ` (−)` suffix on the
   existing "Set …" string. No new strings.
2. **New strings** (approved):
   - navigation: "Select next pattern", "Select previous pattern", "Select next
     component", "Select previous component", "Select next layer", "Select
     previous layer" (the pattern ones became "Select pattern below" / "Select
     pattern above" on 2026-12-14, see Phase 4)
   - category labels: "Pattern Editor", "Song Editor", "Component Editor",
     "Instrument Editor", reusing existing labels where possible
3. **Strings moved into `CommonStrings`** with their text unchanged
   (approved):
   - "Align notes to grid" and "Randomize velocity" (`PatternEditor`)
   - "Fill/Clear cells" and "Select cells" (`SongEditorPatternList`)

   Revised on 2026-12-14: the popup entries use these strings as well,
   replacing their labels "A&lign to grid" and "Randomize velocity". The undo
   text "Random velocity" became "Randomize velocity". The pitch rotary label
   "Random" became the generic `CommonStrings::getRandom()`, also used by the
   sample selection combo of `ComponentView`.
4. **Composed format** `"<prefix>: <entry>"` (e.g. "Pattern: New") is
   approved.

Settled on 2026-12-09:

5. **Strings moved into `CommonStrings`** with their text unchanged:
   "Pattern Mode", "Song Mode" and "Recalculate Rubberband modified samples if
   bpm will change" (`MainToolBar`).
6. **New strings** (approved), since the existing tooltips describe state
   rather than an action:
   - IPC connection: "Connect to/disconnect from headless engine" (the tooltip
     is "Connection state to headless engine")
   - BeatCounter: "BeatCounter note length" and "BeatCounter number of taps"
     (the tooltips are "Indicates the type of note you are tapping" and
     "Current vs. total number of taps to average")
7. **Undo for application settings** changed from the toolbar (input mode,
   Rubber Band batch mode, BeatCounter settings): exempt.
