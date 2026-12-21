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

#include "ClapMidiOutputTest.h"

#ifdef H2_TEST_HAVE_CLAP

#include <core/Object.h>
#include <plugin/clap/ClapMidiOutput.h>

#include <cstring>
#include <vector>

using namespace H2Core;

namespace {

/** Output event list of a fake host keeping copies of all pushed events. */
struct FakeOutputEvents {
	std::vector<clap_event_note_t> notes;
	std::vector<clap_event_midi_t> midi;
	bool bAccept = true;
	clap_output_events_t list{ this, &FakeOutputEvents::tryPush };

	static bool CLAP_ABI tryPush( const clap_output_events_t* pList,
								  const clap_event_header_t* pHeader )
	{
		auto* pSelf = static_cast<FakeOutputEvents*>( pList->ctx );
		if ( !pSelf->bAccept ) {
			return false;
		}
		if ( pHeader->type == CLAP_EVENT_NOTE_ON ||
			 pHeader->type == CLAP_EVENT_NOTE_OFF ) {
			CPPUNIT_ASSERT_EQUAL( static_cast<uint32_t>(
									  sizeof( clap_event_note_t ) ),
								  pHeader->size );
			clap_event_note_t note;
			std::memcpy( &note, pHeader, sizeof( note ) );
			pSelf->notes.push_back( note );
		}
		else if ( pHeader->type == CLAP_EVENT_MIDI ) {
			CPPUNIT_ASSERT_EQUAL( static_cast<uint32_t>(
									  sizeof( clap_event_midi_t ) ),
								  pHeader->size );
			clap_event_midi_t midi;
			std::memcpy( &midi, pHeader, sizeof( midi ) );
			pSelf->midi.push_back( midi );
		}
		CPPUNIT_ASSERT_EQUAL( CLAP_CORE_EVENT_SPACE_ID, pHeader->space_id );
		return true;
	}
};

PluginMidiDriver::HostOutputEvent event( int nOffset, uint8_t nStatus,
										 uint8_t nData1, uint8_t nData2 )
{
	return { nOffset, { nStatus, nData1, nData2 } };
}

}  // namespace

void ClapMidiOutputTest::testNoteOnBecomesNoteEvent()
{
	___INFOLOG( "" );

	FakeOutputEvents out;
	CPPUNIT_ASSERT(
		pushClapMidiOutput( &out.list, 1, event( 120, 0x92, 40, 127 ) ) );

	CPPUNIT_ASSERT_EQUAL( (size_t)1, out.notes.size() );
	CPPUNIT_ASSERT( out.midi.empty() );
	const auto& note = out.notes[0];
	CPPUNIT_ASSERT_EQUAL( (uint16_t)CLAP_EVENT_NOTE_ON, note.header.type );
	CPPUNIT_ASSERT_EQUAL( 120u, note.header.time );
	CPPUNIT_ASSERT_EQUAL( 0u, note.header.flags );
	CPPUNIT_ASSERT_EQUAL( -1, note.note_id );
	CPPUNIT_ASSERT_EQUAL( (int16_t)1, note.port_index );
	CPPUNIT_ASSERT_EQUAL( (int16_t)2, note.channel );
	CPPUNIT_ASSERT_EQUAL( (int16_t)40, note.key );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 1.0, note.velocity, 1e-9 );

	___INFOLOG( "passed" );
}

void ClapMidiOutputTest::testNoteOffBecomesNoteEvent()
{
	___INFOLOG( "" );

	FakeOutputEvents out;
	CPPUNIT_ASSERT(
		pushClapMidiOutput( &out.list, 0, event( 7, 0x8F, 41, 64 ) ) );
	CPPUNIT_ASSERT(
		pushClapMidiOutput( &out.list, 0, event( 8, 0x90, 42, 0 ) ) );

	CPPUNIT_ASSERT_EQUAL( (size_t)2, out.notes.size() );
	CPPUNIT_ASSERT_EQUAL( (uint16_t)CLAP_EVENT_NOTE_OFF,
						  out.notes[0].header.type );
	CPPUNIT_ASSERT_EQUAL( 7u, out.notes[0].header.time );
	CPPUNIT_ASSERT_EQUAL( (int16_t)15, out.notes[0].channel );
	CPPUNIT_ASSERT_EQUAL( (int16_t)41, out.notes[0].key );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 64.0 / 127.0, out.notes[0].velocity, 1e-9 );

	CPPUNIT_ASSERT_EQUAL( (uint16_t)CLAP_EVENT_NOTE_OFF,
						  out.notes[1].header.type );
	CPPUNIT_ASSERT_EQUAL( (int16_t)0, out.notes[1].channel );
	CPPUNIT_ASSERT_EQUAL( (int16_t)42, out.notes[1].key );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 0.0, out.notes[1].velocity, 1e-9 );

	___INFOLOG( "passed" );
}

void ClapMidiOutputTest::testControlChangeBecomesMidiEvent()
{
	___INFOLOG( "" );

	FakeOutputEvents out;
	CPPUNIT_ASSERT(
		pushClapMidiOutput( &out.list, 3, event( 33, 0xB4, 7, 99 ) ) );

	CPPUNIT_ASSERT( out.notes.empty() );
	CPPUNIT_ASSERT_EQUAL( (size_t)1, out.midi.size() );
	const auto& midi = out.midi[0];
	CPPUNIT_ASSERT_EQUAL( (uint16_t)CLAP_EVENT_MIDI, midi.header.type );
	CPPUNIT_ASSERT_EQUAL( 33u, midi.header.time );
	CPPUNIT_ASSERT_EQUAL( (uint16_t)3, midi.port_index );
	CPPUNIT_ASSERT_EQUAL( (int)0xB4, (int)midi.data[0] );
	CPPUNIT_ASSERT_EQUAL( 7, (int)midi.data[1] );
	CPPUNIT_ASSERT_EQUAL( 99, (int)midi.data[2] );

	___INFOLOG( "passed" );
}

void ClapMidiOutputTest::testRejectedByHost()
{
	___INFOLOG( "" );

	FakeOutputEvents out;
	out.bAccept = false;
	CPPUNIT_ASSERT(
		!pushClapMidiOutput( &out.list, 0, event( 0, 0x90, 40, 100 ) ) );
	CPPUNIT_ASSERT(
		!pushClapMidiOutput( &out.list, 0, event( 0, 0xB0, 1, 2 ) ) );

	___INFOLOG( "passed" );
}

#endif	// H2_TEST_HAVE_CLAP
