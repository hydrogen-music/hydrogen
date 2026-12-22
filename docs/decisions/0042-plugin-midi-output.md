---
status: accepted
date: 2026-12-20
deciders: pm
---

# AD: The plugin sends notes and control changes to the host, sample-accurately

## Context and Problem Statement

Standalone Hydrogen sends MIDI: Note-On/Off for every played instrument with a
MIDI output channel, control changes (e.g. MIDI feedback, "all notes off"),
and, if enabled, MIDI clock and transport messages. All of it passes through
`MidiBaseDriver::enqueueOutputMessage()`, a worker thread, and the driver's
`send…Message()` functions. Messages created while rendering carry their frame
offset within the current process block (`MidiMessage::getFrameOffset()`).

The plugin's `PluginMidiDriver` reported its output as active but implemented
none of the `send…Message()` functions, and none of the formats declared a MIDI
output. Every message was dropped silently.

## Decision Drivers

* Notes must reach the host in the block they belong to, at their frame
  offset: a drum machine driving other instruments must stay in time.
* The host owns transport and clock ([ADR 0026](0026-plugin-mode-feature-disablement-and-gui.md)).
* No unbounded growth or allocations on the process thread.
* Work in CLAP, VST3 (via clap-wrapper), and LV2.

## Decision Outcome

1. **Synchronous sending.** `PluginMidiDriver` overrides
   `enqueueOutputMessage()` and sends right away on the calling thread instead
   of handing the message to the worker thread, the output counterpart of how
   host input is dispatched (`handleInputMessageSync()`). Otherwise a
   message rendered in one block could reach the driver only after the host
   collected that block's output, shifting it by one block at random.
2. **Collected per block.** The driver encodes channel messages into three
   MIDI bytes plus a sample offset (`HostOutputEvent`) and queues them behind a
   mutex, as they are sent from the process thread as well as from others (GUI
   actions, OSC). `HydrogenPlugin::process()` takes the queue after rendering
   and exposes it via `getMidiOutput()` for the format shim.
   * Events are ordered by sample offset; ties keep their sending order (a
     Note-Off sent right before a Note-On of the same note stays first).
   * Events beyond the block stay queued for the next block with their offset
     shifted, instead of being clamped to the block end.
   * The queue holds at most `nMaxHostOutputEvents` (1024) events and drops
     further ones, e.g. when a GUI action sends while the host does not
     process. The storage is reserved up front.
3. **Notes and control changes only.** MIDI clock, Start, Stop, and Continue
   are dropped (ADR 0026). So are messages without a single valid channel.
4. **Per format:**
   * **CLAP** — a second note port, "MIDI Out", supporting both dialects.
     Notes are sent as `CLAP_EVENT_NOTE_ON/OFF`, control changes as
     `CLAP_EVENT_MIDI` (`plugin/clap/ClapMidiOutput.h`).
   * **VST3** — the CLAP output note port becomes a VST3 event output bus.
     clap-wrapper (v0.10.1) translates CLAP note events into VST3 note events
     but drops raw MIDI, which is why notes use the CLAP dialect. **Control
     changes do not reach VST3 hosts.**
   * **LV2** — an `atom:Sequence` output port `midi_out` supporting
     `midi:MidiEvent`, appended after all audio ports so existing port indices
     (and saved host connections) stay valid. It is written in every `run()`,
     an empty sequence included; events not fitting into the host's buffer are
     dropped (`plugin/lv2/Lv2MidiOutput.h`).

### Consequences

* Users enable MIDI output as in standalone Hydrogen: a MIDI output channel per
  instrument (off by default) and the MIDI output mapping in the preferences.
* Sending on the process thread inherits what the input path already does
  there: the handled-output backlog (GUI MIDI monitor) takes a `QMutex` and
  allocates a small record, and a `MidiOutput` event is queued.
* VST3 users get notes but no control changes until clap-wrapper translates
  `CLAP_EVENT_MIDI` into VST3 `kLegacyMIDICCOutEvent`.

## More Information

* `src/core/IO/PluginMidiDriver.*`, `src/plugin/HydrogenPlugin.*`,
  `src/plugin/clap/`, `src/plugin/lv2/`.
* Tests: `PluginMidiTest` (driver and `HydrogenPlugin`), `ClapMidiOutputTest`,
  `lv2-smoke` (writer and port).
* Related: [ADR 0013](0013-provide-hydrogen-as-an-audio-plugin.md),
  [ADR 0026](0026-plugin-mode-feature-disablement-and-gui.md),
  [proposal 0003](/docs/proposals/0003-hydrogen-as-an-audio-plugin.md).
