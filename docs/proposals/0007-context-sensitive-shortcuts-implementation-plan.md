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

Out of scope:

- `SoundLibraryTree` context menus. They only act on the artifact selected in
  the tree and would not be of much use as shortcuts.
- `SampleEditor`.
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

Existing actions outside this plan (transport, `ShowMixer`, …) keep their
behaviour. Phase T records which of them are undoable.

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
  3 (refactor, then feature), 4, 5, 6, 7, 8, 9. Commits are made by the user
  after each phase; the phase summary suggests the messages.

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
