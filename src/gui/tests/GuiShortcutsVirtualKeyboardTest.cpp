/*
 * Hydrogen
 * Copyright(c) 2008-2026 The hydrogen development team
 * [hydrogen-devel@lists.sourceforge.net]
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
 * along with this program. If not, see https://www.gnu.org/licenses/
 *
 */

#include "GuiShortcutsVirtualKeyboardTest.h"

#include <core/AudioEngine/AudioEngine.h>
#include <core/Basics/Drumkit.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/Note.h>
#include <core/Basics/Pattern.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Song.h>
#include <core/CoreActionController.h>
#include <core/Hydrogen.h>
#include <core/Midi/Midi.h>
#include <core/Midi/MidiInstrumentMap.h>
#include <core/Preferences/Preferences.h>

#include "HydrogenApp.h"

#include <QUndoStack>

#include <map>

using namespace H2Core;
using Action = Shortcuts::Action;

namespace {
GuiTestHelper* helper()
{
	return GuiTestHelper::get_instance();
}

std::shared_ptr<Pattern> selectedPattern()
{
	auto pHydrogen = helper()->getHydrogen();
	auto pPattern = pHydrogen->getSong()->getPatternList()->get(
		pHydrogen->getSelectedPatternNumber()
	);
	CPPUNIT_ASSERT( pPattern != nullptr );
	return pPattern;
}

/** Number of notes in the selected pattern per instrument. */
std::map<Instrument::Id, int> countNotes()
{
	std::map<Instrument::Id, int> counts;
	for ( const auto& [nPosition, pNote] : *selectedPattern()->getNotes() ) {
		++counts[pNote->getInstrumentId()];
	}
	return counts;
}

int totalNotes()
{
	return static_cast<int>( selectedPattern()->getNotes()->size() );
}

/** Instruments the note of virtual keyboard key @a action is mapped to. */
std::vector<std::shared_ptr<Instrument>> mappedInstruments( Action action )
{
	const int nNote = static_cast<int>( action ) -
					  static_cast<int>( Action::VK_36_C2 ) +
					  static_cast<int>( Midi::NoteOffset );
	auto pHydrogen = helper()->getHydrogen();
	return HydrogenApp::pPreferences()->getMidiInstrumentMap()->mapInput(
		Midi::noteFromIntClamp( nNote ), Midi::ChannelAll,
		pHydrogen->getSong()->getDrumkit(), pHydrogen
	);
}

std::vector<Action> keys()
{
	std::vector<Action> actions;
	for ( int nAction = static_cast<int>( Action::VK_36_C2 );
		  nAction <= static_cast<int>( Action::VK_59_B3 ); ++nAction ) {
		actions.push_back( static_cast<Action>( nAction ) );
	}
	CPPUNIT_ASSERT_EQUAL( 24, static_cast<int>( actions.size() ) );
	return actions;
}

void startRecording()
{
	auto pHydrogen = helper()->getHydrogen();
	auto pController = HydrogenApp::pEngine()->getCoreActionController();
	CPPUNIT_ASSERT( pController->activateRecordMode( true ) );
	HydrogenApp::pEngine()->sequencerPlay();
	helper()->waitUntil(
		[=]() {
			return pHydrogen->getAudioEngine()->getState() ==
				   AudioEngine::State::Playing;
		},
		"playback did not start"
	);
}

void stopPlayback()
{
	auto pHydrogen = helper()->getHydrogen();
	HydrogenApp::pEngine()->sequencerStop();
	helper()->waitUntil(
		[=]() {
			return pHydrogen->getAudioEngine()->getState() !=
				   AudioEngine::State::Playing;
		},
		"playback did not stop"
	);
}
}  // namespace

void GuiShortcutsVirtualKeyboardTest::testKeysRecordTheirNotes()
{
	___INFOLOG( "" );
	auto pUndoStack = helper()->getUndoStack();
	CPPUNIT_ASSERT( helper()->getHydrogen()->getMode() == Song::Mode::Pattern );
	// Recording a note where the pattern already holds one adds nothing.
	// The second pattern of the test song is empty.
	helper()->getHydrogen()->setSelectedPatternNumber( 1 );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL( 0, totalNotes() );
	const auto pBefore = helper()->snapshotSong();
	startRecording();

	int nMappedKeys = 0;
	for ( const auto action : keys() ) {
		const auto instruments = mappedInstruments( action );
		const auto countsBefore = countNotes();
		const int nTotalBefore = totalNotes();

		helper()->trigger( action );
		if ( instruments.empty() ) {
			// Handled synchronously, so nothing is pending.
			CPPUNIT_ASSERT_EQUAL( nTotalBefore, totalNotes() );
			continue;
		}
		++nMappedKeys;

		const int nExpectedTotal =
			nTotalBefore + static_cast<int>( instruments.size() );
		helper()->waitUntil(
			[=]() { return totalNotes() == nExpectedTotal; },
			QString( "key [%1] did not record its note" )
				.arg( static_cast<int>( action ) )
		);
		auto counts = countNotes();
		for ( const auto& pInstrument : instruments ) {
			const auto id = pInstrument->getId();
			const int nBefore =
				countsBefore.count( id ) > 0 ? countsBefore.at( id ) : 0;
			CPPUNIT_ASSERT_EQUAL_MESSAGE(
				QString( "notes of instrument [%1] after key [%2]" )
					.arg( pInstrument->getName() )
					.arg( static_cast<int>( action ) )
					.toStdString(),
				nBefore + 1, counts[id]
			);
		}
	}
	// Most notes of the virtual keyboard map to an instrument of the test
	// kit.
	CPPUNIT_ASSERT( nMappedKeys >= 20 );

	stopPlayback();
	helper()->checkUndoRedo(
		pUndoStack->count(), pBefore, helper()->snapshotSong()
	);
	CPPUNIT_ASSERT( pUndoStack->count() >= nMappedKeys );
	___INFOLOG( "passed" );
}

void GuiShortcutsVirtualKeyboardTest::testKeysDoNotRecordWhileStopped()
{
	___INFOLOG( "" );
	CPPUNIT_ASSERT(
		HydrogenApp::pEngine()->getCoreActionController()->activateRecordMode(
			true
		)
	);
	const int nTotalBefore = totalNotes();

	for ( const auto action : keys() ) {
		helper()->trigger( action );
	}

	CPPUNIT_ASSERT_EQUAL( nTotalBefore, totalNotes() );
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	___INFOLOG( "passed" );
}
