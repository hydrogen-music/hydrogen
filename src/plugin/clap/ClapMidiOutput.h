/*
 * Hydrogen
 * Copyright(c) 2008-2026 The hydrogen development team [hydrogen-devel@lists.sourceforge.net]
 *
 * http://www.hydrogen-music.org
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY, without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see https://www.gnu.org/licenses
 *
 */

#ifndef H2C_PLUGIN_CLAP_MIDI_OUTPUT_H
#define H2C_PLUGIN_CLAP_MIDI_OUTPUT_H

#include <clap/events.h>

#include <core/IO/PluginMidiDriver.h>

namespace H2Core {

/** Hands one outgoing MIDI event of the engine (ADR 0042) to a CLAP host.
 *
 * Notes are sent as CLAP note events rather than raw MIDI. Both are valid for
 * a note port supporting either dialect, but clap-wrapper only translates note
 * events into VST3 note events and drops raw MIDI. All other messages
 * (control changes) are sent as raw MIDI and therefore only reach CLAP hosts.
 *
 * @return Whether the host accepted the event. */
inline bool pushClapMidiOutput( const clap_output_events_t* pOutEvents,
								uint16_t nPortIndex,
								const PluginMidiDriver::HostOutputEvent& event )
{
	if ( pOutEvents == nullptr || pOutEvents->try_push == nullptr ) {
		return false;
	}

	const uint8_t nStatus = event.data[0] & 0xF0;
	const bool bNoteOn = nStatus == 0x90 && event.data[2] > 0;
	// MIDI treats a Note-On without velocity as Note-Off.
	const bool bNoteOff = nStatus == 0x80 || ( nStatus == 0x90 && !bNoteOn );
	const uint32_t nTime = static_cast<uint32_t>( event.nSampleOffset );

	if ( bNoteOn || bNoteOff ) {
		clap_event_note_t note{};
		note.header.size = sizeof( note );
		note.header.time = nTime;
		note.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
		note.header.type = bNoteOn ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF;
		note.header.flags = 0;
		// Hydrogen does not track note ids of outgoing notes.
		note.note_id = -1;
		note.port_index = static_cast<int16_t>( nPortIndex );
		note.channel = static_cast<int16_t>( event.data[0] & 0x0F );
		note.key = static_cast<int16_t>( event.data[1] );
		note.velocity = static_cast<double>( event.data[2] ) / 127.0;
		return pOutEvents->try_push( pOutEvents, &note.header );
	}

	clap_event_midi_t midi{};
	midi.header.size = sizeof( midi );
	midi.header.time = nTime;
	midi.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
	midi.header.type = CLAP_EVENT_MIDI;
	midi.header.flags = 0;
	midi.port_index = nPortIndex;
	midi.data[0] = event.data[0];
	midi.data[1] = event.data[1];
	midi.data[2] = event.data[2];
	return pOutEvents->try_push( pOutEvents, &midi.header );
}

}  // namespace H2Core

#endif
