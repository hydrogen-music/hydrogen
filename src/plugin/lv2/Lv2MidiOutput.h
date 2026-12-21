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
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see https://www.gnu.org/licenses
 *
 */

#ifndef H2C_PLUGIN_LV2_MIDI_OUTPUT_H
#define H2C_PLUGIN_LV2_MIDI_OUTPUT_H

// Writer of the LV2 MIDI output port (ADR 0042). Header-only and independent
// of the core on purpose: the LV2 module (HydrogenLv2.cpp) and the LV2 smoke
// (lv2_smoke.cpp) share this source, so the smoke can check the written atom
// sequences directly.

#include <lv2/atom/atom.h>
#include <lv2/atom/forge.h>
#include <lv2/midi/midi.h>
#include <lv2/urid/urid.h>

#include <cstddef>
#include <cstdint>

namespace H2Core {

struct Lv2MidiOutput {
	LV2_Atom_Forge forge{};
	LV2_URID midiEvent = 0;

	void mapUrids( LV2_URID_Map* pMap ) {
		lv2_atom_forge_init( &forge, pMap );
		midiEvent = pMap->map( pMap->handle, LV2_MIDI__MidiEvent );
	}

	/** Writes @a events, ordered by sample offset, as the atom sequence of
	 * the output port @a pPort. Each event provides `nSampleOffset` and the
	 * three MIDI bytes in `data`.
	 *
	 * Must be called in every run(), even without events: the host passes
	 * the capacity of the port buffer as atom size and expects a valid
	 * sequence back. Events not fitting into the buffer are dropped.
	 *
	 * @return Number of events written. */
	template <typename Events>
	size_t write( LV2_Atom_Sequence* pPort, const Events& events ) {
		if ( pPort == nullptr ) {
			return 0;
		}
		const uint32_t nCapacity = pPort->atom.size;
		if ( nCapacity < sizeof( LV2_Atom_Sequence ) ) {
			// Not even room for an empty sequence. A host error.
			return 0;
		}

		lv2_atom_forge_set_buffer(
			&forge, reinterpret_cast<uint8_t*>( pPort ), nCapacity );
		LV2_Atom_Forge_Frame frame;
		if ( lv2_atom_forge_sequence_head( &forge, &frame, 0 ) == 0 ) {
			return 0;
		}

		// Time stamp, atom header, and the padded three MIDI bytes.
		const uint32_t nEventSize =
			sizeof( LV2_Atom_Event ) + lv2_atom_pad_size( 3 );
		size_t nWritten = 0;
		for ( const auto& event : events ) {
			// Checked up front so a full buffer never ends up holding a
			// partially written event.
			if ( forge.offset + nEventSize > forge.size ) {
				break;
			}
			lv2_atom_forge_frame_time( &forge, event.nSampleOffset );
			lv2_atom_forge_atom( &forge, 3, midiEvent );
			lv2_atom_forge_write( &forge, event.data.data(), 3 );
			++nWritten;
		}
		lv2_atom_forge_pop( &forge, &frame );

		return nWritten;
	}
};

}  // namespace H2Core

#endif
