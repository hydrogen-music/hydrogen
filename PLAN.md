# MIDI note-off handover fix plan

## Problem

On `releases/1.2`, in MIDI Instrument mode, a NOTE_OFF for a selected instrument
releases voices on other instruments when they have the same MIDI pitch.
`Hydrogen::addRealtimeNote` passes only the pitch to
`Sampler::midiKeyboardNoteOff`, which releases all playing voices of that pitch.
The handover's standalone MIDI playback confirms the message sequence, but did
not include a separate audio assertion.

## Plan

1. Change the sampler's MIDI keyboard note-off declaration and implementation
   to accept an instrument and pitch. Pass the selected `pInstr` from
   `Hydrogen::addRealtimeNote`. Compare instrument objects, not names or IDs,
   and release every playing voice matching both instrument and MIDI pitch.
   Keep the existing audio-engine locking and do not change the other note-off
   paths or recording behavior.
2. Extend the existing registered `MidiNoteTest` CppUnit suite. Construct
   playing notes with independently observable ADSR states and no mute-group
   interaction. Exercise `addRealtimeNote` or `CoreActionController::handleNote`
   with Instrument mode enabled, changing the selected instrument as in the
   reproduction. Ensure notes have reached the sampler before note-off: note
   on first enters the audio engine's MIDI queue. Assert that:
   - Both matching voices on the selected instrument enter release, while a
     voice at the same pitch on another instrument remains active, including
     when the instruments have the same name.
   - A different pitch on the selected instrument remains active; a note-off
     with no matching pitch does not release anything.
   - An instrument with no playing voice cannot release another instrument's
     voice. Clean up playing notes and restore shared song and preferences
     state even on test failure.
3. Check that the regression fails before the fix and passes afterward. Build
   the existing `tests` CMake target and run `build/src/tests/tests` from the
   repository root. The current runner runs the whole registered suite and has
   no test-selection option; report any environmental blockers rather than
   claiming an unrun test passed.
4. Verify unchanged note-off behavior in the non-Instrument mapping modes and
   the MIDI input handling for Ignore note-off, zero-velocity NOTE_ON, and
   cymbal choke. Use existing coverage where available, or a focused test or
   manual check as appropriate; report what was actually verified.
5. If the required MIDI routing and sustained instruments are available, play
   the handover's MIDI reproduction and verify audibly or with an audio
   assertion that instrument 13 releases while instrument 12 continues.
   Otherwise explicitly report that this end-to-end check was not performed.

The target is the instrument selected at NOTE_OFF time, as in the reproduction;
tracking the instrument selected at NOTE_ON time and changing behavior for
notes still pending in the audio-engine queue are separate issues and out of
scope.

## Relevant code

- `src/core/Hydrogen.cpp` — `Hydrogen::addRealtimeNote` dispatches the selected
  instrument's note-off.
- `src/core/Sampler/Sampler.cpp` and `src/core/Sampler/Sampler.h` — sampler
  MIDI keyboard note-off currently matches only pitch.
- `src/core/IO/MidiInput.cpp` — Ignore note-off, zero-velocity NOTE_ON, and
  cymbal choke handling.
- `src/tests/MidiNoteTest.cpp` — existing registered MIDI CppUnit suite.

## Status

1. **Complete.** Passed the selected instrument to the sampler and matched
   playing voices by instrument identity and pitch. The core library built
   successfully; a temporary sampler-level check verified multiple matching
   voices, distinct instruments with the same name and ID, different pitches,
   and absent matches.
2. **Complete.** Added a registered Instrument-mode note-off regression with
   independently observable sampler voices and failure-safe state cleanup.
   The test target built, and the new test passed in the full suite.
3. **Complete.** Built the `translations` target to resolve the earlier missing
   translations failure, then built `tests` and ran the full suite from the
   repository root. With the original implementation restored temporarily,
   `MidiNoteTest::testInstrumentModeNoteOff` failed as expected (95 tests, one
   failure); with the fix restored and rebuilt, all 95 tests passed. JACK
   reported real-time scheduling and port connection warnings in both runs.
4. **Complete.** Added a MIDI-input test covering ignored NOTE_OFF and
   zero-velocity NOTE_ON, enabled NOTE_OFF and zero-velocity NOTE_ON, and
   cymbal choke at pressure 127 (but not 126), including while note-off is
   ignored. It also checks both instrument-list-position and fixed-MIDI-note
   mapping through the audio queue and sampler, including release of multiple
   voices on the mapped instrument without releasing another instrument.
   The test target built and all 96 registered tests passed; JACK reported
   real-time scheduling and port connection warnings.
5. **Complete (availability check).** The end-to-end audio check was not
   performed: the handover's MIDI file exists, but its original
   `template.h2song` is missing, so its sustained instruments could not be
   verified. No Hydrogen MIDI input was connected to the MIDI Through port,
   and no JACK server was running. No MIDI file was played.
