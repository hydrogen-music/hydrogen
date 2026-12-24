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


#include "GuiShortcutsMainToolBarTest.h"

#include <core/AudioEngine/AudioEngine.h>
#include <core/AudioEngine/Transport.h>
#include <core/Basics/GridPoint.h>
#include <core/Basics/Song.h>
#include <core/CommonStrings.h>
#include <core/CoreActionController.h>
#include <core/EventQueue.h>
#include <core/Hydrogen.h>
#include <core/IO/SoftwareDriver.h>
#include <core/Logger.h>
#include <core/Preferences/Preferences.h>
#include <core/Preferences/Shortcuts.h>
#include <core/config.h>

#include "Footer/Footer.h"
#include "Footer/StatusMessageDisplay.h"
#include "HydrogenApp.h"
#include "MainToolBar/BpmSpinBox.h"
#include "MainToolBar/MainToolBar.h"
#include "ScriptedDialogProvider.h"

#include <QAction>
#include <QElapsedTimer>
#include <QTemporaryFile>
#include <QTest>
#include <QToolButton>
#include <QUndoStack>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace H2Core;
using Action = Shortcuts::Action;

namespace {
GuiTestHelper* helper()
{
	return GuiTestHelper::get_instance();
}

MainToolBar* toolBar()
{
	auto pToolBar = helper()->getHydrogenApp()->getMainToolBar();
	CPPUNIT_ASSERT( pToolBar != nullptr );
	return pToolBar;
}

QAction* toolBarAction( const QString& sName )
{
	auto pAction = toolBar()->findChild<QAction*>( sName );
	CPPUNIT_ASSERT_MESSAGE( sName.toStdString(), pAction != nullptr );
	return pAction;
}

const CommonStrings& commonStrings()
{
	return *helper()->getHydrogenApp()->getCommonStrings();
}

std::shared_ptr<CoreActionController> controller()
{
	return HydrogenApp::pEngine()->getCoreActionController();
}

QUndoStack* undoStack()
{
	return helper()->getUndoStack();
}

Song::Mode mode()
{
	return helper()->getHydrogen()->getMode();
}

void checkMode( Song::Mode expected )
{
	const bool bSong = expected == Song::Mode::Song;
	auto pSongButton = toolBarAction( "MainToolBarSongModeButton" );
	auto pPatternButton = toolBarAction( "MainToolBarPatternModeButton" );
	// The toolbar follows the event of the mode change.
	helper()->waitUntil(
		[=]() {
			return mode() == expected && pSongButton->isChecked() == bSong &&
				   pPatternButton->isChecked() == !bSong;
		},
		"song mode was not set"
	);
}

/** Checks that @a nIndex steps are done and the last one is @a sText. */
void checkUndoStep( int nIndex, const QString& sText )
{
	CPPUNIT_ASSERT_EQUAL( nIndex, undoStack()->index() );
	CPPUNIT_ASSERT_EQUAL(
		sText.toStdString(), undoStack()->text( nIndex - 1 ).toStdString()
	);
}

/** Beat length as the denominator of the tapped note, as the BeatCounter
 * shows it. */
int beatLength()
{
	return static_cast<int>(
		helper()->getHydrogen()->getBeatCounterBeatLength() * 4
	);
}

void setBeatLength( int nLength )
{
	helper()->getHydrogen()->setBeatCounterBeatLength(
		static_cast<float>( nLength ) / 4
	);
}

int totalBeats()
{
	return helper()->getHydrogen()->getBeatCounterTotalBeats();
}

std::shared_ptr<Song> song()
{
	return helper()->getSong();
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

void checkNotUndoable( Action action )
{
	CPPUNIT_ASSERT_EQUAL_MESSAGE(
		QString( "undo steps of action [%1]" )
			.arg( static_cast<int>( action ) )
			.toStdString(),
		0, undoStack()->count()
	);
}

void assertFloat( float fExpected, float fActual, const QString& sWhat )
{
	CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(
		sWhat.toStdString(), fExpected, fActual, 1e-4
	);
}

/** The message shown in the status bar of the footer. The buttons of the
 * toolbar report what they did there. */
void checkStatus( const QString& sExpected )
{
	auto pFooter = helper()->getHydrogenApp()->getFooter();
	auto pDisplay = pFooter->findChild<StatusMessageDisplay*>();
	CPPUNIT_ASSERT( pDisplay != nullptr );
	CPPUNIT_ASSERT_EQUAL(
		sExpected.toStdString(), pDisplay->text().toStdString()
	);
}

QToolButton* toolBarButton( const QString& sName )
{
	auto pButton = toolBar()->findChild<QToolButton*>( sName );
	CPPUNIT_ASSERT_MESSAGE( sName.toStdString(), pButton != nullptr );
	return pButton;
}

void endUndoContext()
{
	helper()->getHydrogenApp()->endUndoContext();
}

/** Triggers @a action once for each entry of @a expected and checks the
 * value of @a getter afterwards. */
template <typename Getter>
void checkCycle(
	Action action,
	Getter getter,
	const std::vector<int>& expected
)
{
	for ( const int nExpected : expected ) {
		helper()->trigger( action );
		CPPUNIT_ASSERT_EQUAL( nExpected, getter() );
	}
}
}  // namespace

void GuiShortcutsMainToolBarTest::setUp()
{
	GuiTestFixture::setUp();
	auto pPref = HydrogenApp::pPreferences();
	auto pHydrogen = helper()->getHydrogen();
	m_nInitialRubberBandBatchMode = pPref->getRubberBandBatchMode();
	m_sInitialRubberBandCli = pPref->m_sRubberBandCLIexecutable;
	m_fInitialBeatLength = pHydrogen->getBeatCounterBeatLength();
	m_nInitialTotalBeats = pHydrogen->getBeatCounterTotalBeats();
	m_initialInput = toolBar()->getInput();
}

void GuiShortcutsMainToolBarTest::tearDown()
{
	auto pPref = HydrogenApp::pPreferences();
	auto pHydrogen = helper()->getHydrogen();
	pPref->m_sRubberBandCLIexecutable = m_sInitialRubberBandCli;
	controller()->setRubberBandBatchMode( m_nInitialRubberBandBatchMode );
	pHydrogen->setBeatCounterBeatLength( m_fInitialBeatLength );
	pHydrogen->setBeatCounterTotalBeats( m_nInitialTotalBeats );
	toolBar()->setInput( m_initialInput );
	toolBar()->updateActions();
	GuiTestFixture::tearDown();
}

void GuiShortcutsMainToolBarTest::testInputMode()
{
	___INFOLOG( "" );
	auto pSelect = toolBarAction( "PatternEditorSelectModeBtn" );
	auto pDraw = toolBarAction( "PatternEditorDrawModeBtn" );

	helper()->trigger( Action::EditorInputModeDraw );
	CPPUNIT_ASSERT( toolBar()->getInput() == Editor::Input::Draw );
	CPPUNIT_ASSERT( pDraw->isChecked() );
	CPPUNIT_ASSERT( !pSelect->isChecked() );

	helper()->trigger( Action::EditorInputModeDraw );
	CPPUNIT_ASSERT( toolBar()->getInput() == Editor::Input::Draw );

	helper()->trigger( Action::EditorInputModeSelect );
	CPPUNIT_ASSERT( toolBar()->getInput() == Editor::Input::Select );
	CPPUNIT_ASSERT( pSelect->isChecked() );
	CPPUNIT_ASSERT( !pDraw->isChecked() );

	CPPUNIT_ASSERT_EQUAL( 0, undoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testPatternAndSongMode()
{
	___INFOLOG( "" );
	const auto& s = commonStrings();
	checkMode( Song::Mode::Pattern );

	// Already active: no step.
	helper()->trigger( Action::PatternMode );
	checkMode( Song::Mode::Pattern );
	CPPUNIT_ASSERT_EQUAL( 0, undoStack()->count() );

	helper()->trigger( Action::SongMode );
	checkMode( Song::Mode::Song );
	checkUndoStep( 1, s.getSongMode() );

	helper()->trigger( Action::SongMode );
	checkMode( Song::Mode::Song );
	CPPUNIT_ASSERT_EQUAL( 1, undoStack()->count() );

	helper()->trigger( Action::PatternMode );
	checkMode( Song::Mode::Pattern );
	checkUndoStep( 2, s.getPatternMode() );

	undoStack()->undo();
	checkMode( Song::Mode::Song );
	undoStack()->undo();
	checkMode( Song::Mode::Pattern );
	undoStack()->redo();
	checkMode( Song::Mode::Song );
	undoStack()->redo();
	checkMode( Song::Mode::Pattern );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testSongModeButtons()
{
	___INFOLOG( "" );
	const auto& s = commonStrings();
	checkMode( Song::Mode::Pattern );

	toolBarAction( "MainToolBarSongModeButton" )->trigger();
	checkMode( Song::Mode::Song );
	checkUndoStep( 1, s.getSongMode() );

	// Clicking the checked button again changes nothing.
	toolBarAction( "MainToolBarSongModeButton" )->trigger();
	checkMode( Song::Mode::Song );
	CPPUNIT_ASSERT_EQUAL( 1, undoStack()->count() );

	toolBarAction( "MainToolBarPatternModeButton" )->trigger();
	checkMode( Song::Mode::Pattern );
	checkUndoStep( 2, s.getPatternMode() );

	undoStack()->undo();
	checkMode( Song::Mode::Song );
	undoStack()->redo();
	checkMode( Song::Mode::Pattern );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testRubberBandBatchMode()
{
	___INFOLOG( "" );
	auto pPref = HydrogenApp::pPreferences();
	QTemporaryFile cli;
	CPPUNIT_ASSERT( cli.open() );
	pPref->m_sRubberBandCLIexecutable = cli.fileName();
	controller()->setRubberBandBatchMode( 0 );
	toolBar()->updateActions();
	auto pButton = toolBarAction( "MainToolBarRubberbandButton" );

	helper()->trigger( Action::RubberBandBatchModeToggle );
	CPPUNIT_ASSERT_EQUAL( 1, pPref->getRubberBandBatchMode() );
	CPPUNIT_ASSERT( pButton->isChecked() );

	helper()->trigger( Action::RubberBandBatchModeToggle );
	CPPUNIT_ASSERT_EQUAL( 0, pPref->getRubberBandBatchMode() );
	CPPUNIT_ASSERT( !pButton->isChecked() );

	CPPUNIT_ASSERT_EQUAL( 0, undoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testRubberBandWithoutCli()
{
	___INFOLOG( "" );
	auto pPref = HydrogenApp::pPreferences();
	pPref->m_sRubberBandCLIexecutable = "/no/such/rubberband";
	controller()->setRubberBandBatchMode( 0 );

	helper()->trigger( Action::RubberBandBatchModeToggle );
	CPPUNIT_ASSERT_EQUAL( 0, pPref->getRubberBandBatchMode() );
	CPPUNIT_ASSERT_EQUAL( 0, undoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testIpcConnectionWithoutIpcMode()
{
	___INFOLOG( "" );
	CPPUNIT_ASSERT( !HydrogenApp::isConnectViaIpcMode() );

	helper()->trigger( Action::IpcConnectionToggle );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( !HydrogenApp::isIpcConnected() );
	CPPUNIT_ASSERT_EQUAL( 0, undoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testBeatCounterBeatLength()
{
	___INFOLOG( "" );
	setBeatLength( 8 );
	checkCycle(
		Action::BeatCounterBeatLengthIncrease, beatLength, { 4, 2, 1, 8 }
	);
	checkCycle(
		Action::BeatCounterBeatLengthDecrease, beatLength, { 1, 2, 4, 8, 1 }
	);
	CPPUNIT_ASSERT_EQUAL( 0, undoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testBeatCounterTotalBeats()
{
	___INFOLOG( "" );
	helper()->getHydrogen()->setBeatCounterTotalBeats( 15 );
	checkCycle(
		Action::BeatCounterTotalBeatsIncrease, totalBeats, { 16, 2, 3 }
	);
	checkCycle(
		Action::BeatCounterTotalBeatsDecrease, totalBeats, { 2, 16, 15 }
	);
	CPPUNIT_ASSERT_EQUAL( 0, undoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testBeatCounterWithTimeline()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();
	controller()->activateSongMode( true );
	controller()->activateTimeline( true );
	helper()->waitUntil(
		[=]() { return pHydrogen->isTimelineEnabled(); },
		"Timeline was not enabled"
	);
	setBeatLength( 4 );
	pHydrogen->setBeatCounterTotalBeats( 4 );

	for ( const auto action :
		  { Action::BeatCounterBeatLengthIncrease,
			Action::BeatCounterBeatLengthDecrease,
			Action::BeatCounterTotalBeatsIncrease,
			Action::BeatCounterTotalBeatsDecrease } ) {
		helper()->trigger( action );
	}
	CPPUNIT_ASSERT_EQUAL( 4, beatLength() );
	CPPUNIT_ASSERT_EQUAL( 4, totalBeats() );

	controller()->activateTimeline( false );
	controller()->activateSongMode( false );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testPanic()
{
	___INFOLOG( "" );
	startPlayback();

	helper()->trigger( Action::Panic );
	waitForState( AudioEngine::State::Ready, "panic did not stop playback" );
	checkNotUndoable( Action::Panic );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testPlayPauseStop()
{
	___INFOLOG( "" );
	helper()->trigger( Action::Play );
	waitForState( AudioEngine::State::Playing, "play did not start playback" );
	checkStatus( "Playing." );

	// Pressing play while playing keeps playing.
	helper()->trigger( Action::Play );
	CPPUNIT_ASSERT( state() == AudioEngine::State::Playing );
	waitForTransportToMove();

	helper()->trigger( Action::Pause );
	waitForState( AudioEngine::State::Ready, "pause did not stop playback" );
	CPPUNIT_ASSERT_MESSAGE( "pause relocated transport", tick() > 0 );
	checkStatus( "Pause." );

	startPlayback();
	waitForTransportToMove();
	helper()->trigger( Action::Stop );
	waitForState( AudioEngine::State::Ready, "stop did not stop playback" );
	helper()->waitUntil(
		[]() { return tick() == 0; }, "stop did not relocate transport"
	);
	checkStatus( "Stopped." );

	checkNotUndoable( Action::Stop );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testPlayPauseToggle()
{
	___INFOLOG( "" );
	helper()->trigger( Action::PlayPauseToggle );
	waitForState(
		AudioEngine::State::Playing, "toggle did not start playback"
	);
	checkStatus( "Playing." );
	waitForTransportToMove();

	helper()->trigger( Action::PlayPauseToggle );
	waitForState( AudioEngine::State::Ready, "toggle did not stop playback" );
	CPPUNIT_ASSERT_MESSAGE( "toggle relocated transport", tick() > 0 );
	checkStatus( "Pause." );

	checkNotUndoable( Action::PlayPauseToggle );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testPlayStopToggle()
{
	___INFOLOG( "" );
	helper()->trigger( Action::PlayStopToggle );
	waitForState(
		AudioEngine::State::Playing, "toggle did not start playback"
	);
	checkStatus( "Playing." );
	waitForTransportToMove();

	helper()->trigger( Action::PlayStopToggle );
	waitForState( AudioEngine::State::Ready, "toggle did not stop playback" );
	helper()->waitUntil(
		[]() { return tick() == 0; }, "toggle did not relocate transport"
	);
	checkStatus( "Stopped." );

	checkNotUndoable( Action::PlayStopToggle );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testCountIn()
{
	___INFOLOG( "" );
	auto pPref = HydrogenApp::pPreferences();
	const bool bCountIn = pPref->getCountIn();

	helper()->trigger( Action::CountIn );
	helper()->waitUntil(
		[]() {
			return state() == AudioEngine::State::CountIn ||
				   state() == AudioEngine::State::Playing;
		},
		"count-in did not start"
	);
	checkStatus( "Counting in" );
	helper()->waitUntil(
		[]() { return state() == AudioEngine::State::Playing; },
		"playback did not start after count-in", 15000
	);
	// The mode of the play button stays.
	CPPUNIT_ASSERT_EQUAL( bCountIn, pPref->getCountIn() );

	// Like the play button, it does nothing while playing.
	helper()->getHydrogenApp()->showStatusBarMessage( "unchanged" );
	helper()->trigger( Action::CountIn );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( state() == AudioEngine::State::Playing );
	checkStatus( "unchanged" );
	checkNotUndoable( Action::CountIn );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testCountInToggles()
{
	___INFOLOG( "" );
	// Count-in is aborted by pressing again.
	for ( const auto action :
		  { Action::CountInPauseToggle, Action::CountInStopToggle } ) {
		helper()->trigger( action );
		waitForState( AudioEngine::State::CountIn, "count-in did not start" );
		checkStatus( "Counting in" );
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
	checkStatus( "Pause." );

	startPlayback();
	waitForTransportToMove();
	helper()->trigger( Action::CountInStopToggle );
	waitForState( AudioEngine::State::Ready, "stop toggle did not stop" );
	helper()->waitUntil(
		[]() { return tick() == 0; }, "stop toggle did not relocate transport"
	);
	checkStatus( "Stopped." );

	checkNotUndoable( Action::CountInStopToggle );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testRecordReady()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();
	auto pButton = toolBarButton( "MainToolBarRecordButton" );
	CPPUNIT_ASSERT( !pHydrogen->getRecordEnabled() );

	helper()->trigger( Action::RecordReady );
	helper()->waitUntil(
		[=]() { return pHydrogen->getRecordEnabled() && pButton->isChecked(); },
		"record mode was not activated"
	);
	checkStatus( "Record midi events = On" );
	helper()->trigger( Action::RecordReady );
	helper()->waitUntil(
		[=]() {
			return !pHydrogen->getRecordEnabled() && !pButton->isChecked();
		},
		"record mode was not deactivated"
	);
	checkStatus( "Record midi events = Off" );

	// Only toggles while transport is stopped.
	startPlayback();
	helper()->trigger( Action::RecordReady );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( !pHydrogen->getRecordEnabled() );
	CPPUNIT_ASSERT( !pButton->isChecked() );

	checkNotUndoable( Action::RecordReady );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testRecordStrobeAndExit()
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

void GuiShortcutsMainToolBarTest::testJumpToStart()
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

void GuiShortcutsMainToolBarTest::testJumpBar()
{
	___INFOLOG( "" );
	setUpSongColumns( 3 );
	CPPUNIT_ASSERT( controller()->activateLoopMode( false ) );

	helper()->trigger( Action::JumpBarForward );
	helper()->waitUntil(
		[]() { return column() == 1; },
		"transport did not move forward to column 1"
	);
	helper()->trigger( Action::JumpBarForward );
	helper()->waitUntil(
		[]() { return column() == 2; },
		"transport did not move forward to column 2"
	);

	// Without loop mode, the end of the song is reached, as the stop button
	// does.
	helper()->trigger( Action::JumpBarForward );
	helper()->waitUntil(
		[]() { return column() == 0; }, "transport did not reach the end"
	);
	checkStatus( "Stopped." );

	// With loop mode, it wraps in both directions.
	CPPUNIT_ASSERT( controller()->activateLoopMode( true ) );
	helper()->trigger( Action::JumpBarBackward );
	helper()->waitUntil(
		[]() { return column() == 2; }, "transport did not wrap backward"
	);
	helper()->trigger( Action::JumpBarForward );
	helper()->waitUntil(
		[]() { return column() == 0; }, "transport did not wrap forward"
	);
	helper()->trigger( Action::JumpBarForward );
	helper()->waitUntil(
		[]() { return column() == 1; },
		"transport did not move forward to column 1"
	);
	helper()->trigger( Action::JumpBarBackward );
	helper()->waitUntil(
		[]() { return column() == 0; }, "transport did not move backward"
	);

	// Without loop mode the first column is the limit.
	CPPUNIT_ASSERT( controller()->activateLoopMode( false ) );
	helper()->trigger( Action::JumpBarBackward );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL( 0, column() );

	checkNotUndoable( Action::JumpBarForward );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testJumpBarInPatternMode()
{
	___INFOLOG( "" );
	CPPUNIT_ASSERT( helper()->getHydrogen()->getMode() == Song::Mode::Pattern );
	CPPUNIT_ASSERT( controller()->locateToTick( 96 ) );
	helper()->waitUntil( []() { return tick() == 96; }, "not relocated" );

	helper()->trigger( Action::JumpBarForward );
	helper()->trigger( Action::JumpBarBackward );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL( 96L, tick() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testBpmSteps()
{
	___INFOLOG( "" );
	const float fInitial = song()->getBpm();
	const auto pBefore = helper()->snapshotSong();

	const std::vector<std::pair<Action, float>> steps{
		{ Action::BPMIncreaseCoarse, 0.1 },
		{ Action::BPMIncreaseCoarse, 0.1 },
		{ Action::BPMDecreaseCoarse, -0.1 },
		{ Action::BPMIncreaseFine, 0.01 },
		{ Action::BPMDecreaseFine, -0.01 },
		{ Action::BPMIncreaseFine, 0.01 },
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
	}
	assertFloat( fInitial + 0.11, song()->getBpm(), "tempo after all steps" );

	// Consecutive presses are a single step, closed as undo would do it.
	endUndoContext();
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testBpmStepWithPendingTempo()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();
	auto pDriver = std::dynamic_pointer_cast<SoftwareDriver>(
		pHydrogen->getAudioEngine()->getAudioDriver()
	);
	CPPUNIT_ASSERT( pDriver != nullptr );
	auto pSpinBox = toolBar()->findChild<BpmSpinBox*>();
	CPPUNIT_ASSERT( pSpinBox != nullptr );
	const float fInitial = song()->getBpm();

	// Without process cycles the playhead keeps the former tempo.
	pDriver->deactivate();
	const auto restart = []( SoftwareDriver* p ) { p->connect(); };
	std::unique_ptr<SoftwareDriver, decltype( restart )> pRestart(
		pDriver.get(), restart
	);

	helper()->trigger( Action::BPMIncreaseCoarse );
	assertFloat( fInitial + 0.1, song()->getBpm(), "tempo after first step" );

	// A tempo change of an earlier process cycle arrives only now.
	pHydrogen->getEventQueue()->pushEvent( Event::Type::TempoChanged, 0 );
	helper()->waitForEvents();
	assertFloat( fInitial + 0.1, pSpinBox->value(), "tempo shown" );

	helper()->trigger( Action::BPMIncreaseCoarse );
	assertFloat( fInitial + 0.2, song()->getBpm(), "tempo after second step" );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testBpm()
{
	___INFOLOG( "" );
	const auto pBefore = helper()->snapshotSong();
	helper()->expectInputs( { "142.5" } );
	helper()->trigger( Action::BPM );
	helper()->waitUntil(
		[]() { return std::abs( song()->getBpm() - 142.5 ) < 0.001; },
		"tempo was not set"
	);
	endUndoContext();
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testBpmWithTimeline()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();
	controller()->activateSongMode( true );
	controller()->activateTimeline( true );
	helper()->waitUntil(
		[=]() { return pHydrogen->isTimelineEnabled(); },
		"Timeline was not enabled"
	);
	const float fInitial = song()->getBpm();
	auto pSpinBox = toolBar()->findChild<BpmSpinBox*>();
	CPPUNIT_ASSERT( pSpinBox != nullptr );
	const double fShown = pSpinBox->value();

	helper()->trigger( Action::BPMIncreaseCoarse );
	helper()->trigger( Action::BPMDecreaseFine );
	helper()->expectInputs( { "142.5" } );
	helper()->trigger( Action::BPM );
	helper()->waitForEvents();
	assertFloat( fInitial, song()->getBpm(), "tempo" );
	// The read-only spin box keeps showing the tempo of the Timeline.
	assertFloat( fShown, pSpinBox->value(), "tempo shown" );
	CPPUNIT_ASSERT_EQUAL( 0, undoStack()->count() );

	controller()->activateTimeline( false );
	controller()->activateSongMode( false );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testTapTempo()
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

void GuiShortcutsMainToolBarTest::testBeatCounter()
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
	CPPUNIT_ASSERT( nBeats > 2 );
	for ( int ii = 0; ii < nBeats; ++ii ) {
		helper()->press( GuiTestHelper::getTriggerKey() );
		if ( ii < nBeats - 1 ) {
			// Unlike tap tempo, the tempo is kept until the last beat.
			helper()->waitForEvents();
			assertFloat( 80, song()->getBpm(), "tempo before the last beat" );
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

void GuiShortcutsMainToolBarTest::testMetronomeToggle()
{
	___INFOLOG( "" );
	auto pPref = HydrogenApp::pPreferences();
	auto pButton = toolBarButton( "MetronomeButton" );
	const bool bInitial = pPref->m_bUseMetronome;

	helper()->trigger( Action::MetronomeToggle );
	helper()->waitUntil(
		[=]() {
			return pPref->m_bUseMetronome != bInitial &&
				   pButton->isChecked() != bInitial;
		},
		"metronome was not toggled"
	);
	helper()->trigger( Action::MetronomeToggle );
	helper()->waitUntil(
		[=]() {
			return pPref->m_bUseMetronome == bInitial &&
				   pButton->isChecked() == bInitial;
		},
		"metronome was not toggled back"
	);
	checkNotUndoable( Action::MetronomeToggle );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testLoopModeToggle()
{
	___INFOLOG( "" );
	auto pButton = toolBarButton( "MainToolBarLoopButton" );
	CPPUNIT_ASSERT( controller()->activateLoopMode( false ) );
	helper()->waitForEvents();
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::LoopModeToggle );
	helper()->waitUntil(
		[=]() {
			return song()->getLoopMode() == Song::LoopMode::Enabled &&
				   pButton->isChecked();
		},
		"loop mode was not enabled"
	);
	checkStatus( "Loop song = On" );
	checkUndoStep( 1, "Loop song = On" );
	const auto pEnabled = helper()->snapshotSong();

	helper()->trigger( Action::LoopModeToggle );
	helper()->waitUntil(
		[=]() {
			return song()->getLoopMode() != Song::LoopMode::Enabled &&
				   !pButton->isChecked();
		},
		"loop mode was not disabled"
	);
	checkStatus( "Loop song = Off" );
	checkUndoStep( 2, "Loop song = Off" );

	// One undo step per press.
	undoStack()->undo();
	helper()->waitUntil(
		[=]() { return pButton->isChecked(); }, "undo did not enable loop mode"
	);
	helper()->assertSavedSongEqual(
		helper()->snapshotSong(), pEnabled, "after undo"
	);
	undoStack()->undo();
	helper()->waitUntil(
		[=]() { return !pButton->isChecked(); },
		"undo did not disable loop mode"
	);
	helper()->assertSavedSongEqual(
		helper()->snapshotSong(), pBefore, "after undo"
	);
	undoStack()->redo();
	helper()->waitUntil(
		[=]() { return pButton->isChecked(); }, "redo did not enable loop mode"
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testLoopButton()
{
	___INFOLOG( "" );
	auto pButton = toolBarButton( "MainToolBarLoopButton" );
	// The button is only enabled in song mode.
	CPPUNIT_ASSERT( controller()->activateSongMode( true ) );
	CPPUNIT_ASSERT( controller()->activateLoopMode( false ) );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( pButton->isEnabled() );

	pButton->click();
	helper()->waitUntil(
		[]() { return song()->getLoopMode() == Song::LoopMode::Enabled; },
		"loop mode was not enabled"
	);
	checkUndoStep( 1, "Loop song = On" );
	pButton->click();
	helper()->waitUntil(
		[]() { return song()->getLoopMode() != Song::LoopMode::Enabled; },
		"loop mode was not disabled"
	);
	checkUndoStep( 2, "Loop song = Off" );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testJackTogglesWithoutJack()
{
	___INFOLOG( "" );
	auto pPref = HydrogenApp::pPreferences();
	auto pDialogs = helper()->getDialogs();
	const int nTransportMode = pPref->m_nJackTransportMode;
	const int nTimebaseMode = pPref->m_bJackTimebaseMode;

	pDialogs->expectMessageBox( QMessageBox::Warning, QMessageBox::Ok );
	helper()->trigger( Action::JackTransportToggle );
#ifdef H2CORE_HAVE_JACK
	pDialogs->expectMessageBox( QMessageBox::Warning, QMessageBox::Ok );
#endif
	helper()->trigger( Action::JackTimebaseToggle );
	helper()->waitForEvents();
	helper()->checkDialogs( true );

	CPPUNIT_ASSERT_EQUAL( nTransportMode, pPref->m_nJackTransportMode );
	CPPUNIT_ASSERT_EQUAL( nTimebaseMode, pPref->m_bJackTimebaseMode );
	checkNotUndoable( Action::JackTransportToggle );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testSongModeToggle()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();
	CPPUNIT_ASSERT( pHydrogen->getMode() == Song::Mode::Pattern );

	helper()->trigger( Action::SongModeToggle );
	checkMode( Song::Mode::Song );
	helper()->trigger( Action::SongModeToggle );
	checkMode( Song::Mode::Pattern );

	// The song mode is a property of the song: one undo step per press.
	CPPUNIT_ASSERT_EQUAL( 2, undoStack()->count() );
	undoStack()->undo();
	checkMode( Song::Mode::Song );
	undoStack()->undo();
	checkMode( Song::Mode::Pattern );
	undoStack()->redo();
	checkMode( Song::Mode::Song );
	___INFOLOG( "passed" );
}

void GuiShortcutsMainToolBarTest::testTapWithTimeline()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();
	controller()->activateSongMode( true );
	controller()->activateTimeline( true );
	helper()->waitUntil(
		[=]() { return pHydrogen->isTimelineEnabled(); },
		"Timeline was not enabled"
	);
	const float fInitial = song()->getBpm();

	for ( const auto action : { Action::TapTempo, Action::BeatCounter } ) {
		helper()->bindShortcut( action, GuiTestHelper::getTriggerKey() );
		for ( int ii = 0; ii < 16; ++ii ) {
			helper()->press( GuiTestHelper::getTriggerKey() );
			QTest::qWait( 100 );
		}
		helper()->waitForEvents();
		assertFloat(
			fInitial, song()->getBpm(),
			QString( "tempo after [%1]" ).arg( static_cast<int>( action ) )
		);
	}
	CPPUNIT_ASSERT_EQUAL( 0, undoStack()->count() );

	controller()->activateTimeline( false );
	controller()->activateSongMode( false );
	___INFOLOG( "passed" );
}
