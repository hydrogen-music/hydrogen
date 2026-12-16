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

#include <core/Basics/Song.h>
#include <core/CommonStrings.h>
#include <core/CoreActionController.h>
#include <core/Hydrogen.h>
#include <core/Logger.h>
#include <core/Preferences/Preferences.h>
#include <core/Preferences/Shortcuts.h>

#include "HydrogenApp.h"
#include "MainToolBar/MainToolBar.h"

#include <QAction>
#include <QTemporaryFile>
#include <QUndoStack>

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
