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

#include "GuiShortcutsCommandsTest.h"

#include <algorithm>

#include <core/AudioEngine/AudioEngine.h>
#include <core/AudioEngine/Transport.h>
#include <core/Basics/Drumkit.h>
#include <core/Basics/GridPoint.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentComponent.h>
#include <core/Basics/InstrumentLayer.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Playlist.h>
#include <core/Basics/Song.h>
#include <core/CoreActionController.h>
#include <core/Hydrogen.h>
#include <core/Midi/Midi.h>
#include <core/Preferences/Preferences.h>
#include <core/Timeline.h>

#include "HydrogenApp.h"
#include "PatternEditor/PatternEditorPanel.h"
#include "ScriptedDialogProvider.h"
#include "SongEditor/SongEditor.h"
#include "SongEditor/SongEditorPanel.h"
#include "Widgets/InputCaptureDialog.h"

#include <assertions/RoundTripAssertions.h>

#include <QElapsedTimer>
#include <QFileInfo>
#include <QLineEdit>
#include <QTest>
#include <QUndoStack>

#include <cmath>

using namespace H2Core;
using Action = Shortcuts::Action;

namespace {
GuiTestHelper* helper()
{
	return GuiTestHelper::get_instance();
}

std::shared_ptr<Song> song()
{
	return helper()->getSong();
}

std::shared_ptr<CoreActionController> controller()
{
	return HydrogenApp::pEngine()->getCoreActionController();
}

AudioEngine::State state()
{
	return helper()->getHydrogen()->getAudioEngine()->getState();
}

int column()
{
	return helper()
		->getHydrogen()
		->getAudioEngine()
		->getPlayhead()
		->getColumn();
}

long tick()
{
	return helper()->getHydrogen()->getAudioEngine()->getPlayhead()->getTick();
}

std::shared_ptr<Instrument> instrument( int nIndex )
{
	auto pInstrument = song()->getDrumkit()->getInstruments()->get( nIndex );
	CPPUNIT_ASSERT( pInstrument != nullptr );
	return pInstrument;
}

void waitForState( AudioEngine::State expected, const QString& sWhat )
{
	helper()->waitUntil( [=]() { return state() == expected; }, sWhat );
}

void startPlayback()
{
	HydrogenApp::pEngine()->sequencerPlay();
	waitForState( AudioEngine::State::Playing, "playback did not start" );
}

void waitForTransportToMove()
{
	helper()->waitUntil(
		[]() { return tick() > 0; }, "transport did not move"
	);
}

/** Puts @a nColumns columns into the song, each playing the first pattern,
 * and switches to song mode. */
void setUpSongColumns( int nColumns )
{
	for ( int nColumn = 1; nColumn < nColumns; ++nColumn ) {
		CPPUNIT_ASSERT(
			controller()->toggleGridCell( GridPoint( nColumn, 0 ) )
		);
	}
	CPPUNIT_ASSERT( controller()->activateSongMode( true ) );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL(
		nColumns, static_cast<int>( song()->getPatternGroupVector()->size() )
	);
}

void locate( int nColumn )
{
	CPPUNIT_ASSERT( controller()->locateToColumn( nColumn ) );
	helper()->waitUntil(
		[=]() { return column() == nColumn; }, "transport was not relocated"
	);
}

/** Records that @a action is not undoable so far. */
void checkNotUndoable( Action action )
{
	CPPUNIT_ASSERT_EQUAL_MESSAGE(
		QString( "undo steps of action [%1]" )
			.arg( static_cast<int>( action ) )
			.toStdString(),
		0, helper()->getUndoStack()->count()
	);
}

/** Two copies of the test song a playlist can refer to. */
QStringList setUpPlaylist()
{
	const QString sDir =
		QFileInfo( helper()->getTestSongPath() ).absolutePath();
	QStringList paths;
	for ( const auto& sName : { "playlist-a.h2song", "playlist-b.h2song" } ) {
		const QString sPath = sDir + "/" + sName;
		CPPUNIT_ASSERT( GuiTestHelper::copyTestSong( sPath ) );
		CPPUNIT_ASSERT(
			controller()->addToPlaylist(
				std::make_shared<PlaylistEntry>( sPath )
			)
		);
		paths << sPath;
	}
	helper()->waitForEvents();
	return paths;
}

void waitForSong( const QString& sPath )
{
	helper()->waitUntil(
		[=]() { return song()->getPath() == sPath; },
		QString( "song [%1] was not loaded" ).arg( sPath )
	);
}

float midiToVolume( int nValue )
{
	return 1.5f * static_cast<float>( nValue ) /
		   static_cast<float>( Midi::ParameterMaximum );
}

void assertFloat( float fExpected, float fActual, const QString& sWhat )
{
	CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(
		sWhat.toStdString(), fExpected, fActual, 1e-4
	);
}
}  // namespace

void GuiShortcutsCommandsTest::testPanic()
{
	___INFOLOG( "" );
	startPlayback();

	helper()->trigger( Action::Panic );
	waitForState( AudioEngine::State::Ready, "panic did not stop playback" );
	checkNotUndoable( Action::Panic );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testPlayPauseStop()
{
	___INFOLOG( "" );
	helper()->trigger( Action::Play );
	waitForState( AudioEngine::State::Playing, "play did not start playback" );

	// Pressing play while playing keeps playing.
	helper()->trigger( Action::Play );
	CPPUNIT_ASSERT( state() == AudioEngine::State::Playing );
	waitForTransportToMove();

	helper()->trigger( Action::Pause );
	waitForState( AudioEngine::State::Ready, "pause did not stop playback" );
	CPPUNIT_ASSERT_MESSAGE( "pause relocated transport", tick() > 0 );

	startPlayback();
	waitForTransportToMove();
	helper()->trigger( Action::Stop );
	waitForState( AudioEngine::State::Ready, "stop did not stop playback" );
	helper()->waitUntil(
		[]() { return tick() == 0; }, "stop did not relocate transport"
	);

	checkNotUndoable( Action::Stop );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testPlayPauseToggle()
{
	___INFOLOG( "" );
	helper()->trigger( Action::PlayPauseToggle );
	waitForState(
		AudioEngine::State::Playing, "toggle did not start playback"
	);
	waitForTransportToMove();

	helper()->trigger( Action::PlayPauseToggle );
	waitForState( AudioEngine::State::Ready, "toggle did not stop playback" );
	CPPUNIT_ASSERT_MESSAGE( "toggle relocated transport", tick() > 0 );

	checkNotUndoable( Action::PlayPauseToggle );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testPlayStopToggle()
{
	___INFOLOG( "" );
	helper()->trigger( Action::PlayStopToggle );
	waitForState(
		AudioEngine::State::Playing, "toggle did not start playback"
	);
	waitForTransportToMove();

	helper()->trigger( Action::PlayStopToggle );
	waitForState( AudioEngine::State::Ready, "toggle did not stop playback" );
	helper()->waitUntil(
		[]() { return tick() == 0; }, "toggle did not relocate transport"
	);

	checkNotUndoable( Action::PlayStopToggle );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testPlayPauseToggleAtCursor()
{
	___INFOLOG( "" );
	auto pHydrogenApp = helper()->getHydrogenApp();
	setUpSongColumns( 3 );

	// In the song editor playback starts in song mode at the cursor column.
	auto pSongEditorPanel = pHydrogenApp->getSongEditorPanel();
	CPPUNIT_ASSERT( controller()->activateSongMode( false ) );
	helper()->waitForEvents();
	const int nCursorColumn =
		pSongEditorPanel->getSongEditor()->getCursorPosition().getColumn();
	helper()->trigger( Action::PlayPauseToggleAtCursor, pSongEditorPanel );
	waitForState( AudioEngine::State::Playing, "playback did not start" );
	CPPUNIT_ASSERT( helper()->getHydrogen()->getMode() == Song::Mode::Song );
	CPPUNIT_ASSERT_EQUAL( nCursorColumn, column() );

	HydrogenApp::pEngine()->sequencerStop();
	waitForState( AudioEngine::State::Ready, "playback did not stop" );

	// In the pattern editor it starts in pattern mode.
	helper()->trigger(
		Action::PlayPauseToggleAtCursor, pHydrogenApp->getPatternEditorPanel()
	);
	waitForState( AudioEngine::State::Playing, "playback did not start" );
	CPPUNIT_ASSERT( helper()->getHydrogen()->getMode() == Song::Mode::Pattern );

	checkNotUndoable( Action::PlayPauseToggleAtCursor );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testRecordReady()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();
	CPPUNIT_ASSERT( !pHydrogen->getRecordEnabled() );

	helper()->trigger( Action::RecordReady );
	helper()->waitUntil(
		[=]() { return pHydrogen->getRecordEnabled(); },
		"record mode was not activated"
	);
	helper()->trigger( Action::RecordReady );
	helper()->waitUntil(
		[=]() { return !pHydrogen->getRecordEnabled(); },
		"record mode was not deactivated"
	);

	// Only toggles while transport is stopped.
	startPlayback();
	helper()->trigger( Action::RecordReady );
	CPPUNIT_ASSERT( !pHydrogen->getRecordEnabled() );

	checkNotUndoable( Action::RecordReady );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testRecordStrobeAndExit()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();

	for ( int ii = 0; ii < 2; ++ii ) {
		helper()->trigger( Action::RecordStrobe );
		helper()->waitUntil(
			[=]() { return pHydrogen->getRecordEnabled(); },
			"strobe did not activate record mode"
		);
	}
	for ( int ii = 0; ii < 2; ++ii ) {
		helper()->trigger( Action::RecordExit );
		helper()->waitUntil(
			[=]() { return !pHydrogen->getRecordEnabled(); },
			"exit did not deactivate record mode"
		);
	}

	helper()->trigger( Action::RecordStrobeToggle );
	helper()->waitUntil(
		[=]() { return pHydrogen->getRecordEnabled(); },
		"toggle did not activate record mode"
	);
	helper()->trigger( Action::RecordStrobeToggle );
	helper()->waitUntil(
		[=]() { return !pHydrogen->getRecordEnabled(); },
		"toggle did not deactivate record mode"
	);

	checkNotUndoable( Action::RecordStrobeToggle );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testMasterMute()
{
	___INFOLOG( "" );
	CPPUNIT_ASSERT( !song()->getIsMuted() );

	helper()->trigger( Action::MasterMute );
	helper()->waitUntil(
		[]() { return song()->getIsMuted(); }, "mute did not mute"
	);
	helper()->trigger( Action::MasterMute );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( song()->getIsMuted() );

	helper()->trigger( Action::MasterUnmute );
	helper()->waitUntil(
		[]() { return !song()->getIsMuted(); }, "unmute did not unmute"
	);

	helper()->trigger( Action::MasterMuteToggle );
	helper()->waitUntil(
		[]() { return song()->getIsMuted(); }, "toggle did not mute"
	);
	helper()->trigger( Action::MasterMuteToggle );
	helper()->waitUntil(
		[]() { return !song()->getIsMuted(); }, "toggle did not unmute"
	);

	checkNotUndoable( Action::MasterMuteToggle );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testMasterVolumeSteps()
{
	___INFOLOG( "" );
	const float fInitial = song()->getVolume();

	helper()->trigger( Action::MasterVolumeIncrease );
	helper()->waitUntil(
		[=]() { return song()->getVolume() > fInitial; },
		"volume was not increased"
	);
	assertFloat( fInitial + 0.05, song()->getVolume(), "increased volume" );

	helper()->trigger( Action::MasterVolumeDecrease );
	helper()->waitUntil(
		[=]() { return song()->getVolume() < fInitial + 0.025; },
		"volume was not decreased"
	);
	assertFloat( fInitial, song()->getVolume(), "decreased volume" );

	checkNotUndoable( Action::MasterVolumeIncrease );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testMasterVolumeStepsStayInRange()
{
	___INFOLOG( "" );
	// The volume range of the master fader.
	const float fMax = 1.5;

	// Returns whether MIDI feedback was sent, not whether it was set.
	controller()->setMasterVolume( fMax );
	assertFloat( fMax, song()->getVolume(), "volume set up" );
	helper()->trigger( Action::MasterVolumeIncrease );
	// The action is handled asynchronously. Undoing the faulty clamping is
	// checked after a second action which is known to finish.
	helper()->trigger( Action::MasterMute );
	helper()->waitUntil(
		[]() { return song()->getIsMuted(); }, "mute did not mute"
	);
	assertFloat( fMax, song()->getVolume(), "volume increased at maximum" );

	controller()->setMasterVolume( 0 );
	helper()->trigger( Action::MasterVolumeDecrease );
	helper()->trigger( Action::MasterUnmute );
	helper()->waitUntil(
		[]() { return !song()->getIsMuted(); }, "unmute did not unmute"
	);
	assertFloat( 0, song()->getVolume(), "volume decreased at minimum" );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testJumpToStart()
{
	___INFOLOG( "" );
	setUpSongColumns( 3 );
	locate( 2 );

	helper()->trigger( Action::JumpToStart );
	helper()->waitUntil(
		[]() { return column() == 0; }, "transport did not jump to start"
	);
	checkNotUndoable( Action::JumpToStart );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testJumpBar()
{
	___INFOLOG( "" );
	setUpSongColumns( 3 );
	CPPUNIT_ASSERT( controller()->activateLoopMode( false ) );

	helper()->trigger( Action::JumpBarForward );
	helper()->waitUntil(
		[]() { return column() == 1; }, "transport did not move forward"
	);
	helper()->trigger( Action::JumpBarForward );
	helper()->waitUntil(
		[]() { return column() == 2; }, "transport did not move forward"
	);

	// Stays in the last column without loop mode and wraps with it.
	helper()->trigger( Action::JumpBarForward );
	CPPUNIT_ASSERT_EQUAL( 2, column() );
	CPPUNIT_ASSERT( controller()->activateLoopMode( true ) );
	helper()->trigger( Action::JumpBarForward );
	helper()->waitUntil(
		[]() { return column() == 0; }, "transport did not wrap forward"
	);

	helper()->trigger( Action::JumpBarBackward );
	helper()->waitUntil(
		[]() { return column() == 2; }, "transport did not wrap backward"
	);
	helper()->trigger( Action::JumpBarBackward );
	helper()->waitUntil(
		[]() { return column() == 1; }, "transport did not move backward"
	);

	// Without loop mode the first column is the limit.
	CPPUNIT_ASSERT( controller()->activateLoopMode( false ) );
	locate( 0 );
	helper()->trigger( Action::JumpBarBackward );
	CPPUNIT_ASSERT_EQUAL( 0, column() );

	checkNotUndoable( Action::JumpBarForward );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testBpmSteps()
{
	___INFOLOG( "" );
	const float fInitial = song()->getBpm();

	const std::vector<std::pair<Action, float>> steps{
		{ Action::BPMIncreaseCoarse, 0.1 },
		{ Action::BPMDecreaseCoarse, -0.1 },
		{ Action::BPMIncreaseFine, 0.01 },
		{ Action::BPMDecreaseFine, -0.01 },
	};
	for ( const auto& [action, fDelta] : steps ) {
		const float fBefore = song()->getBpm();
		helper()->trigger( action );
		helper()->waitUntil(
			[=]() { return std::abs( song()->getBpm() - fBefore ) > 0.001; },
			QString( "tempo was not changed by action [%1]" )
				.arg( static_cast<int>( action ) )
		);
		assertFloat( fBefore + fDelta, song()->getBpm(), "tempo after step" );
		checkNotUndoable( action );
	}
	assertFloat( fInitial, song()->getBpm(), "tempo after all steps" );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testTapTempo()
{
	___INFOLOG( "" );
	CPPUNIT_ASSERT( controller()->setBpm( 80 ) );
	helper()->waitForEvents();

	// Taps about half a second apart amount to about 120 bpm. Pressing a
	// key can take much longer on slow machines, e.g. in emulation, so the
	// tempo is derived from the intervals actually measured.
	helper()->bindShortcut( Action::TapTempo, GuiTestHelper::getTriggerKey() );
	QElapsedTimer timer;
	std::vector<float> bpms;
	for ( int ii = 0; ii < 4; ++ii ) {
		if ( ii > 0 ) {
			bpms.push_back( 60000.0f / static_cast<float>( timer.restart() ) );
		}
		else {
			timer.start();
		}
		helper()->press( GuiTestHelper::getTriggerKey() );
		QTest::qWait( 500 );
	}
	const auto [itMin, itMax] = std::minmax_element( bpms.begin(), bpms.end() );
	// Tolerance covering the time between the start of a press and the
	// handling of the tap.
	const float fMin = *itMin * 0.8f;
	const float fMax = *itMax * 1.2f;
	helper()->waitUntil(
		[=]() {
			const float fBpm = song()->getBpm();
			return fBpm >= fMin && fBpm <= fMax;
		},
		QString( "tap tempo did not set the tempo to [%1, %2]" )
			.arg( fMin )
			.arg( fMax )
	);
	checkNotUndoable( Action::TapTempo );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testBeatCounter()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();
	CPPUNIT_ASSERT( controller()->setBpm( 80 ) );
	helper()->waitForEvents();

	// Each press counts a beat. Once all beats were tapped, the tempo is
	// set from the intervals between them.
	helper()->bindShortcut(
		Action::BeatCounter, GuiTestHelper::getTriggerKey()
	);
	const int nBeats = pHydrogen->getBeatCounterTotalBeats();
	const int nIntervalMs =
		static_cast<int>( 500 / pHydrogen->getBeatCounterBeatLength() * 0.25 );
	for ( int ii = 0; ii < nBeats; ++ii ) {
		helper()->press( GuiTestHelper::getTriggerKey() );
		if ( ii < nBeats - 1 ) {
			QTest::qWait( nIntervalMs );
		}
	}
	helper()->waitUntil(
		[]() { return std::abs( song()->getBpm() - 80 ) > 1; },
		"beat counter did not set the tempo"
	);

	HydrogenApp::pEngine()->sequencerStop();
	checkNotUndoable( Action::BeatCounter );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testPlaylistNextAndPreviousSong()
{
	___INFOLOG( "" );
	const auto paths = setUpPlaylist();
	auto pPlaylist = helper()->getHydrogen()->getPlaylist();

	helper()->trigger( Action::PlaylistNextSong );
	waitForSong( paths[0] );
	CPPUNIT_ASSERT_EQUAL( 0, pPlaylist->getActiveSongNumber() );

	helper()->trigger( Action::PlaylistNextSong );
	waitForSong( paths[1] );
	CPPUNIT_ASSERT_EQUAL( 1, pPlaylist->getActiveSongNumber() );

	// Stays at the last song.
	helper()->trigger( Action::PlaylistNextSong );
	CPPUNIT_ASSERT_EQUAL( 1, pPlaylist->getActiveSongNumber() );
	CPPUNIT_ASSERT_EQUAL(
		paths[1].toStdString(), song()->getPath().toStdString()
	);

	helper()->trigger( Action::PlaylistPrevSong );
	waitForSong( paths[0] );
	CPPUNIT_ASSERT_EQUAL( 0, pPlaylist->getActiveSongNumber() );

	helper()->trigger( Action::PlaylistPrevSong );
	CPPUNIT_ASSERT_EQUAL( 0, pPlaylist->getActiveSongNumber() );
	CPPUNIT_ASSERT_EQUAL(
		paths[0].toStdString(), song()->getPath().toStdString()
	);

	checkNotUndoable( Action::PlaylistNextSong );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testTimelineToggle()
{
	___INFOLOG( "" );
	setUpSongColumns( 2 );
	CPPUNIT_ASSERT( !song()->getIsTimelineActivated() );

	helper()->trigger( Action::TimelineToggle );
	helper()->waitUntil(
		[]() { return song()->getIsTimelineActivated(); },
		"timeline was not activated"
	);
	helper()->trigger( Action::TimelineToggle );
	helper()->waitUntil(
		[]() { return !song()->getIsTimelineActivated(); },
		"timeline was not deactivated"
	);

	// The timeline does not depend on the pattern the other song editor
	// actions act on.
	auto pHydrogen = HydrogenApp::pHydrogen();
	pHydrogen->setSelectedPatternNumber( -1 );
	CPPUNIT_ASSERT_EQUAL( -1, pHydrogen->getSelectedPatternNumber() );
	helper()->trigger( Action::TimelineToggle );
	helper()->waitUntil(
		[]() { return song()->getIsTimelineActivated(); },
		"timeline was not activated without a selected pattern"
	);
	helper()->trigger( Action::TimelineToggle );
	helper()->waitUntil(
		[]() { return !song()->getIsTimelineActivated(); },
		"timeline was not deactivated without a selected pattern"
	);
	pHydrogen->setSelectedPatternNumber( 0 );
	checkNotUndoable( Action::TimelineToggle );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testMetronomeToggle()
{
	___INFOLOG( "" );
	auto pPref = HydrogenApp::pPreferences();
	const bool bInitial = pPref->m_bUseMetronome;

	helper()->trigger( Action::MetronomeToggle );
	helper()->waitUntil(
		[=]() { return pPref->m_bUseMetronome != bInitial; },
		"metronome was not toggled"
	);
	helper()->trigger( Action::MetronomeToggle );
	helper()->waitUntil(
		[=]() { return pPref->m_bUseMetronome == bInitial; },
		"metronome was not toggled back"
	);
	checkNotUndoable( Action::MetronomeToggle );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testJackTogglesWithoutJack()
{
	___INFOLOG( "" );
	auto pPref = HydrogenApp::pPreferences();
	const int nTransportMode = pPref->m_nJackTransportMode;
	const int nTimebaseMode = pPref->m_bJackTimebaseMode;

	helper()->trigger( Action::JackTransportToggle );
	helper()->trigger( Action::JackTimebaseToggle );
	helper()->waitForEvents();

	CPPUNIT_ASSERT_EQUAL( nTransportMode, pPref->m_nJackTransportMode );
	CPPUNIT_ASSERT_EQUAL( nTimebaseMode, pPref->m_bJackTimebaseMode );
	checkNotUndoable( Action::JackTransportToggle );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testSongModeToggle()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();
	CPPUNIT_ASSERT( pHydrogen->getMode() == Song::Mode::Pattern );

	helper()->trigger( Action::SongModeToggle );
	helper()->waitUntil(
		[=]() { return pHydrogen->getMode() == Song::Mode::Song; },
		"song mode was not activated"
	);
	helper()->trigger( Action::SongModeToggle );
	helper()->waitUntil(
		[=]() { return pHydrogen->getMode() == Song::Mode::Pattern; },
		"pattern mode was not activated"
	);

	// The song mode is a property of the song: one undo step per press.
	auto pUndoStack = helper()->getUndoStack();
	CPPUNIT_ASSERT_EQUAL( 2, pUndoStack->count() );
	pUndoStack->undo();
	helper()->waitUntil(
		[=]() { return pHydrogen->getMode() == Song::Mode::Song; },
		"undo did not restore song mode"
	);
	pUndoStack->undo();
	helper()->waitUntil(
		[=]() { return pHydrogen->getMode() == Song::Mode::Pattern; },
		"undo did not restore pattern mode"
	);
	pUndoStack->redo();
	helper()->waitUntil(
		[=]() { return pHydrogen->getMode() == Song::Mode::Song; },
		"redo did not activate song mode"
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testLoopModeToggle()
{
	___INFOLOG( "" );
	const auto initial = song()->getLoopMode();

	helper()->trigger( Action::LoopModeToggle );
	helper()->waitUntil(
		[=]() { return song()->getLoopMode() != initial; },
		"loop mode was not toggled"
	);
	helper()->trigger( Action::LoopModeToggle );
	helper()->waitUntil(
		[=]() { return song()->getLoopMode() == initial; },
		"loop mode was not toggled back"
	);
	checkNotUndoable( Action::LoopModeToggle );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testLoadNextAndPreviousDrumkit()
{
	___INFOLOG( "" );
	auto pUndoStack = helper()->getUndoStack();

	// Next and previous refer to the kit loaded last.
	const auto pBefore = helper()->snapshotSong();
	helper()->trigger( Action::LoadNextDrumkit );
	helper()->waitUntil(
		[=]() { return pUndoStack->count() == 1; },
		"next drumkit was not loaded"
	);
	const QString sFirstPath = song()->getLastLoadedDrumkitPath();
	CPPUNIT_ASSERT( !sFirstPath.isEmpty() );
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	pUndoStack->clear();

	const auto pAfterFirst = helper()->snapshotSong();
	helper()->trigger( Action::LoadNextDrumkit );
	helper()->waitUntil(
		[=]() { return pUndoStack->count() == 1; },
		"next drumkit was not loaded"
	);
	const QString sSecondPath = song()->getLastLoadedDrumkitPath();
	CPPUNIT_ASSERT( sSecondPath != sFirstPath );
	helper()->checkUndoRedo( 1, pAfterFirst, helper()->snapshotSong() );
	pUndoStack->clear();

	const auto pAfterSecond = helper()->snapshotSong();
	helper()->trigger( Action::LoadPrevDrumkit );
	helper()->waitUntil(
		[=]() { return pUndoStack->count() == 1; },
		"previous drumkit was not loaded"
	);
	CPPUNIT_ASSERT_EQUAL(
		sFirstPath.toStdString(),
		song()->getLastLoadedDrumkitPath().toStdString()
	);
	helper()->checkUndoRedo( 1, pAfterSecond, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testCountIn()
{
	___INFOLOG( "" );
	helper()->trigger( Action::CountIn );
	helper()->waitUntil(
		[]() {
			return state() == AudioEngine::State::CountIn ||
				   state() == AudioEngine::State::Playing;
		},
		"count-in did not start"
	);
	helper()->waitUntil(
		[]() { return state() == AudioEngine::State::Playing; },
		"playback did not start after count-in", 15000
	);
	checkNotUndoable( Action::CountIn );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testCountInToggles()
{
	___INFOLOG( "" );
	// Count-in is aborted by pressing again.
	for ( const auto action :
		  { Action::CountInPauseToggle, Action::CountInStopToggle } ) {
		helper()->trigger( action );
		waitForState( AudioEngine::State::CountIn, "count-in did not start" );
		helper()->trigger( action );
		waitForState( AudioEngine::State::Ready, "count-in was not aborted" );
	}

	// While playing, the pause toggle keeps the position and the stop toggle
	// returns to the start.
	startPlayback();
	waitForTransportToMove();
	helper()->trigger( Action::CountInPauseToggle );
	waitForState( AudioEngine::State::Ready, "pause toggle did not stop" );
	CPPUNIT_ASSERT_MESSAGE( "pause toggle relocated transport", tick() > 0 );

	startPlayback();
	waitForTransportToMove();
	helper()->trigger( Action::CountInStopToggle );
	waitForState( AudioEngine::State::Ready, "stop toggle did not stop" );
	helper()->waitUntil(
		[]() { return tick() == 0; }, "stop toggle did not relocate transport"
	);

	checkNotUndoable( Action::CountInStopToggle );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testBpm()
{
	___INFOLOG( "" );
	helper()->expectInputs( { "142.5" } );
	helper()->trigger( Action::BPM );
	helper()->waitUntil(
		[]() { return std::abs( song()->getBpm() - 142.5 ) < 0.001; },
		"tempo was not set"
	);
	checkNotUndoable( Action::BPM );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testMasterVolume()
{
	___INFOLOG( "" );
	helper()->expectInputs( { "100" } );
	helper()->trigger( Action::MasterVolume );
	helper()->waitUntil(
		[]() {
			return std::abs( song()->getVolume() - midiToVolume( 100 ) ) < 1e-4;
		},
		"volume was not set"
	);
	checkNotUndoable( Action::MasterVolume );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testJumpToBar()
{
	___INFOLOG( "" );
	setUpSongColumns( 3 );

	helper()->expectInputs( { "2" } );
	helper()->trigger( Action::JumpToBar );
	helper()->waitUntil(
		[]() { return column() == 2; }, "transport did not jump to bar"
	);
	checkNotUndoable( Action::JumpToBar );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testSelectNextPattern()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();
	CPPUNIT_ASSERT(
		pHydrogen->getPatternMode() == Song::PatternMode::Selected
	);

	helper()->expectInputs( { "3" } );
	helper()->trigger( Action::SelectNextPattern );
	helper()->waitUntil(
		[=]() { return pHydrogen->getSelectedPatternNumber() == 3; },
		"pattern was not selected"
	);
	checkNotUndoable( Action::SelectNextPattern );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testSelectOnlyNextPattern()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();

	helper()->expectInputs( { "4" } );
	helper()->trigger( Action::SelectOnlyNextPattern );
	helper()->waitUntil(
		[=]() { return pHydrogen->getSelectedPatternNumber() == 4; },
		"pattern was not selected"
	);
	checkNotUndoable( Action::SelectOnlyNextPattern );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testSelectAndPlayPattern()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();

	helper()->expectInputs( { "2" } );
	helper()->trigger( Action::SelectAndPlayPattern );
	helper()->waitUntil(
		[=]() { return pHydrogen->getSelectedPatternNumber() == 2; },
		"pattern was not selected"
	);
	waitForState( AudioEngine::State::Playing, "playback did not start" );
	checkNotUndoable( Action::SelectAndPlayPattern );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testPlaylistSong()
{
	___INFOLOG( "" );
	const auto paths = setUpPlaylist();

	helper()->expectInputs( { "1" } );
	helper()->trigger( Action::PlaylistSong );
	waitForSong( paths[1] );
	CPPUNIT_ASSERT_EQUAL(
		1, helper()->getHydrogen()->getPlaylist()->getActiveSongNumber()
	);
	checkNotUndoable( Action::PlaylistSong );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testTimelineDeleteMarkerAndTag()
{
	___INFOLOG( "" );
	setUpSongColumns( 3 );
	CPPUNIT_ASSERT( controller()->addTempoMarker( 1, 140 ) );
	CPPUNIT_ASSERT( controller()->addTag( 2, "chorus" ) );
	helper()->waitForEvents();
	auto pTimeline = song()->getTimeline();

	helper()->expectInputs( { "1" } );
	helper()->trigger( Action::TimelineDeleteMarker );
	helper()->waitUntil(
		[=]() { return !pTimeline->hasColumnTempoMarker( 1 ); },
		"tempo marker was not deleted"
	);
	CPPUNIT_ASSERT( pTimeline->hasColumnTag( 2 ) );

	helper()->expectInputs( { "2" } );
	helper()->trigger( Action::TimelineDeleteTag );
	helper()->waitUntil(
		[=]() { return !pTimeline->hasColumnTag( 2 ); }, "tag was not deleted"
	);
	checkNotUndoable( Action::TimelineDeleteTag );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testSelectInstrument()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();

	helper()->expectInputs( { "5" } );
	helper()->trigger( Action::SelectInstrument );
	helper()->waitUntil(
		[=]() { return pHydrogen->getSelectedInstrumentNumber() == 5; },
		"instrument was not selected"
	);
	checkNotUndoable( Action::SelectInstrument );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testStripVolumeSteps()
{
	___INFOLOG( "" );
	auto pInstrument = instrument( 2 );
	const float fInitial = pInstrument->getVolume();
	CPPUNIT_ASSERT( fInitial < 1.4 );

	helper()->expectInputs( { "2" } );
	helper()->trigger( Action::StripVolumeIncrease );
	helper()->waitUntil(
		[=]() { return pInstrument->getVolume() > fInitial; },
		"strip volume was not increased"
	);
	assertFloat( fInitial + 0.1, pInstrument->getVolume(), "increased volume" );

	helper()->expectInputs( { "2" } );
	helper()->trigger( Action::StripVolumeDecrease );
	helper()->waitUntil(
		[=]() { return pInstrument->getVolume() < fInitial + 0.05; },
		"strip volume was not decreased"
	);
	assertFloat( fInitial, pInstrument->getVolume(), "decreased volume" );

	checkNotUndoable( Action::StripVolumeIncrease );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testStripVolumeStepsStayInRange()
{
	___INFOLOG( "" );
	auto pInstrument = instrument( 2 );
	auto pHydrogen = helper()->getHydrogen();
	// The volume range of a mixer strip.
	const float fMax = 1.5;

	// Returns whether MIDI feedback was sent, not whether it was set.
	controller()->setStripVolume( 2, fMax, false );
	assertFloat( fMax, pInstrument->getVolume(), "volume set up" );
	helper()->expectInputs( { "2" } );
	helper()->trigger( Action::StripVolumeIncrease );
	// The relative change also selects the strip, which tells when the
	// asynchronous action was handled.
	helper()->waitUntil(
		[=]() { return pHydrogen->getSelectedInstrumentNumber() == 2; },
		"strip was not handled"
	);
	assertFloat(
		fMax, pInstrument->getVolume(), "volume increased at maximum"
	);

	pHydrogen->setSelectedInstrumentNumber( 0 );
	controller()->setStripVolume( 2, 0, false );
	helper()->expectInputs( { "2" } );
	helper()->trigger( Action::StripVolumeDecrease );
	helper()->waitUntil(
		[=]() { return pHydrogen->getSelectedInstrumentNumber() == 2; },
		"strip was not handled"
	);
	assertFloat( 0, pInstrument->getVolume(), "volume decreased at minimum" );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testStripMuteAndSoloToggle()
{
	___INFOLOG( "" );
	auto pInstrument = instrument( 3 );
	CPPUNIT_ASSERT( !pInstrument->isMuted() && !pInstrument->isSoloed() );

	for ( const bool bExpected : { true, false } ) {
		helper()->expectInputs( { "3" } );
		helper()->trigger( Action::StripMuteToggle );
		helper()->waitUntil(
			[=]() { return pInstrument->isMuted() == bExpected; },
			"strip mute was not toggled"
		);
		helper()->expectInputs( { "3" } );
		helper()->trigger( Action::StripSoloToggle );
		helper()->waitUntil(
			[=]() { return pInstrument->isSoloed() == bExpected; },
			"strip solo was not toggled"
		);
	}
	checkNotUndoable( Action::StripSoloToggle );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testStripVolumePanAndFilterCutoff()
{
	___INFOLOG( "" );
	auto pInstrument = instrument( 4 );

	helper()->expectInputs( { "4", "100" } );
	helper()->trigger( Action::StripVolume );
	helper()->waitUntil(
		[=]() {
			return std::abs( pInstrument->getVolume() - midiToVolume( 100 ) ) <
				   1e-4;
		},
		"strip volume was not set"
	);

	helper()->expectInputs( { "4", "0" } );
	helper()->trigger( Action::StripPan );
	helper()->waitUntil(
		[=]() {
			return std::abs( pInstrument->getPanWithRangeFrom0To1() ) < 1e-4;
		},
		"strip pan was not set"
	);

	helper()->expectInputs( { "4", "64" } );
	helper()->trigger( Action::StripFilterCutoff );
	helper()->waitUntil(
		[=]() {
			return pInstrument->isFilterActive() &&
				   std::abs(
					   pInstrument->getFilterCutoff() -
					   64.0 / static_cast<float>( Midi::ParameterMaximum )
				   ) < 1e-4;
		},
		"strip filter cutoff was not set"
	);
	checkNotUndoable( Action::StripFilterCutoff );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testTimelineAddMarkerAndTag()
{
	___INFOLOG( "" );
	setUpSongColumns( 3 );
	auto pTimeline = song()->getTimeline();

	helper()->expectInputs( { "1", "150" } );
	helper()->trigger( Action::TimelineAddMarker );
	helper()->waitUntil(
		[=]() { return pTimeline->hasColumnTempoMarker( 1 ); },
		"tempo marker was not added"
	);
	assertFloat(
		150, pTimeline->getTempoAtColumn( 1, helper()->getHydrogen() ),
		"tempo of marker"
	);

	helper()->expectInputs( { "2", "bridge" } );
	helper()->trigger( Action::TimelineAddTag );
	helper()->waitUntil(
		[=]() { return pTimeline->hasColumnTag( 2 ); }, "tag was not added"
	);
	CPPUNIT_ASSERT_EQUAL(
		std::string( "bridge" ), pTimeline->getTagAtColumn( 2 ).toStdString()
	);

	checkNotUndoable( Action::TimelineAddTag );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testToggleGridCell()
{
	___INFOLOG( "" );
	const GridPoint cell( 0, 5 );
	CPPUNIT_ASSERT( !song()->isPatternActive( cell ) );

	helper()->expectInputs( { "0", "5" } );
	helper()->trigger( Action::ToggleGridCell );
	helper()->waitUntil(
		[=]() { return song()->isPatternActive( cell ); },
		"grid cell was not activated"
	);
	helper()->expectInputs( { "0", "5" } );
	helper()->trigger( Action::ToggleGridCell );
	helper()->waitUntil(
		[=]() { return !song()->isPatternActive( cell ); },
		"grid cell was not deactivated"
	);
	checkNotUndoable( Action::ToggleGridCell );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testLayerPitchAndGain()
{
	___INFOLOG( "" );
	auto pLayer = instrument( 0 )->getComponent( 0 )->getLayer( 0 );
	CPPUNIT_ASSERT( pLayer != nullptr );
	const float fMidiMax = static_cast<float>( Midi::ParameterMaximum );

	helper()->expectInputs( { "0", "0", "0", "127" } );
	helper()->trigger( Action::LayerPitch );
	helper()->waitUntil(
		[=]() {
			return std::abs(
					   pLayer->getPitchOffset() -
					   Instrument::fPitchOffsetMaximum
				   ) < 1e-3;
		},
		"layer pitch was not set"
	);

	helper()->expectInputs( { "0", "0", "0", "64" } );
	helper()->trigger( Action::LayerGain );
	helper()->waitUntil(
		[=]() {
			return std::abs( pLayer->getGain() - 5.0 * 64 / fMidiMax ) < 1e-4;
		},
		"layer gain was not set"
	);
	checkNotUndoable( Action::LayerGain );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testArgumentsOutOfRangeAreIgnored()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();
	setUpSongColumns( 3 );
	const auto pBefore = helper()->snapshotSong();
	const int nInstruments = song()->getDrumkit()->getInstruments()->size();
	const int nPatterns = song()->getPatternList()->size();
	const int nSelectedInstrument = pHydrogen->getSelectedInstrumentNumber();
	const int nSelectedPattern = pHydrogen->getSelectedPatternNumber();
	const int nColumn = column();

	// Each entry is rejected by the input dialog, so later inputs of the
	// same action are never asked for.
	const std::vector<std::pair<Action, QString>> inputs{
		{ Action::BPM, "1000" },
		{ Action::BPM, "fast" },
		{ Action::MasterVolume, "128" },
		{ Action::MasterVolume, "-1" },
		{ Action::JumpToBar, "3" },
		{ Action::SelectNextPattern, QString::number( nPatterns ) },
		{ Action::SelectOnlyNextPattern, QString::number( nPatterns ) },
		{ Action::SelectAndPlayPattern, QString::number( nPatterns ) },
		{ Action::PlaylistSong, "0" },
		{ Action::TimelineDeleteMarker, "-1" },
		{ Action::SelectInstrument, QString::number( nInstruments ) },
		{ Action::StripVolumeIncrease, QString::number( nInstruments ) },
		{ Action::StripMuteToggle, QString::number( nInstruments ) },
		{ Action::StripVolume, QString::number( nInstruments ) },
		{ Action::StripPan, "-1" },
		{ Action::TimelineAddMarker, "3" },
		{ Action::ToggleGridCell, "3" },
		{ Action::LayerGain, QString::number( nInstruments ) },
		{ Action::LayerPitch, "-1" },
	};
	for ( const auto& [action, sInput] : inputs ) {
		helper()->expectInputs( { sInput } );
		helper()->trigger( action );
	}
	// Later arguments out of range. The instrument is asked for first.
	const std::vector<std::pair<Action, QStringList>> secondInputs{
		{ Action::StripVolume, { "4", "128" } },
		{ Action::StripPan, { "4", "-1" } },
		{ Action::TimelineAddMarker, { "1", "1000" } },
		{ Action::ToggleGridCell, { "0", QString::number( nPatterns ) } },
		{ Action::LayerGain, { "0", "0", "0", "128" } },
		{ Action::LayerPitch, { "0", "0", "0", "-1" } },
	};
	for ( const auto& [action, inputList] : secondInputs ) {
		helper()->expectInputs( inputList );
		helper()->trigger( action );
	}
	// Component and layer out of range.
	helper()->expectInputs( { "0", "1" } );
	helper()->trigger( Action::LayerGain );
	helper()->expectInputs( { "0", "0", "1000" } );
	helper()->trigger( Action::LayerGain );

	CPPUNIT_ASSERT_EQUAL(
		nSelectedInstrument, pHydrogen->getSelectedInstrumentNumber()
	);
	CPPUNIT_ASSERT_EQUAL(
		nSelectedPattern, pHydrogen->getSelectedPatternNumber()
	);

	// Asynchronous actions are handled in order. Selecting an instrument in
	// range shows all before were handled.
	helper()->expectInputs( { "7" } );
	helper()->trigger( Action::SelectInstrument );
	helper()->waitUntil(
		[=]() { return pHydrogen->getSelectedInstrumentNumber() == 7; },
		"instrument in range was not selected"
	);

	CPPUNIT_ASSERT( state() == AudioEngine::State::Ready );
	CPPUNIT_ASSERT_EQUAL( nColumn, column() );
	RoundTripAssertions::assertSongEqual( helper()->snapshotSong(), pBefore );
	___INFOLOG( "passed" );
}

void GuiShortcutsCommandsTest::testCanceledInputDoesNothing()
{
	___INFOLOG( "" );
	const auto pBefore = helper()->snapshotSong();

	// Canceling the second input drops the first one, the instrument, as
	// well.
	helper()->getDialogs()->expectDialog<InputCaptureDialog>(
		[]( InputCaptureDialog* pDialog ) {
			auto pLineEdit = pDialog->findChild<QLineEdit*>();
			QTest::keyClicks( pLineEdit, "4" );
			QTest::keyClick( pDialog, Qt::Key_Return );
			return pDialog->result();
		}
	);
	helper()->getDialogs()->expectDialog<InputCaptureDialog>(
		[]( InputCaptureDialog* pDialog ) {
			QTest::keyClick( pDialog, Qt::Key_Escape );
			return pDialog->result();
		}
	);
	helper()->trigger( Action::StripVolume );
	helper()->waitForEvents();

	RoundTripAssertions::assertSongEqual( helper()->snapshotSong(), pBefore );
	___INFOLOG( "passed" );
}
