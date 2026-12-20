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

#include "GuiShortcutsPatternEditorRowTest.h"

#include <core/Basics/Drumkit.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Note.h>
#include <core/Basics/Pattern.h>
#include <core/Basics/Song.h>
#include <core/CommonStrings.h>
#include <core/CoreActionController.h>
#include <core/Hydrogen.h>
#include <core/Logger.h>

#include "HydrogenApp.h"
#include "PatternEditor/PatternEditor.h"
#include "PatternEditor/PatternEditorPanel.h"
#include "PatternEditor/PatternEditorSidebar.h"
#include "PatternEditor/PianoRollEditor.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QMenu>
#include <QTest>
#include <QUndoStack>

#include <algorithm>

using namespace H2Core;
using Action = Shortcuts::Action;

namespace {
GuiTestHelper* helper()
{
	return GuiTestHelper::get_instance();
}

PatternEditorPanel* panel()
{
	auto pPanel = helper()->getHydrogenApp()->getPatternEditorPanel();
	CPPUNIT_ASSERT( pPanel != nullptr );
	return pPanel;
}

std::shared_ptr<Pattern> pattern()
{
	auto pPattern = panel()->getPattern();
	CPPUNIT_ASSERT( pPattern != nullptr );
	return pPattern;
}

std::shared_ptr<InstrumentList> instruments()
{
	auto pSong = helper()->getSong();
	CPPUNIT_ASSERT( pSong != nullptr && pSong->getDrumkit() != nullptr );
	return pSong->getDrumkit()->getInstruments();
}

const CommonStrings& commonStrings()
{
	return *helper()->getHydrogenApp()->getCommonStrings();
}

bool isEmpty( int nRow )
{
	const auto row = panel()->getRowDB( nRow );
	for ( const auto& [_, ppNote] : *pattern()->getNotes() ) {
		if ( ppNote != nullptr && row.contains( ppNote ) ) {
			return false;
		}
	}
	return true;
}

/** Rows of instruments of the drumkit without notes, so a test sees only
 * its own ones. */
std::vector<int> emptyRows( int nCount )
{
	std::vector<int> rows;
	for ( int nnRow = 0; nnRow < panel()->getRowNumberDB() &&
						 static_cast<int>( rows.size() ) < nCount;
		  ++nnRow ) {
		if ( panel()->getRowDB( nnRow ).id != Instrument::EmptyId &&
			 isEmpty( nnRow ) ) {
			rows.push_back( nnRow );
		}
	}
	CPPUNIT_ASSERT_EQUAL( nCount, static_cast<int>( rows.size() ) );
	return rows;
}

/** Adds a note to @a nRow without touching the undo stack. */
void addNote(
	int nRow,
	int nPosition,
	Note::Pitch pitch = Note::Pitch::Default
)
{
	const auto row = panel()->getRowDB( nRow );
	CPPUNIT_ASSERT( HydrogenApp::pEngine()->getCoreActionController()
						->addOrRemoveNote(
							nPosition, static_cast<int>( row.id ), row.sType,
							panel()->getPatternNumber(), LENGTH_ENTIRE_SAMPLE,
							VELOCITY_DEFAULT, PAN_DEFAULT, LEAD_LAG_DEFAULT,
							static_cast<int>( pitch.toKey() ),
							static_cast<int>( pitch.toOctave() ),
							PROBABILITY_DEFAULT, false, false,
							row.bMappedToDrumkit, nullptr
						) );
	helper()->waitForEvents();
}

/** Positions of the notes in @a nRow, ascending. */
std::vector<int> positions( int nRow )
{
	const auto row = panel()->getRowDB( nRow );
	std::vector<int> result;
	for ( const auto& [_, ppNote] : *pattern()->getNotes() ) {
		if ( ppNote != nullptr && row.contains( ppNote ) ) {
			result.push_back( ppNote->getPosition() );
		}
	}
	std::sort( result.begin(), result.end() );
	return result;
}

void selectRow( int nRow )
{
	panel()->setSelectedRowDB( nRow );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL( nRow, panel()->getSelectedRowDB() );
}

/** Checks that @a nIndex steps are done and the last one is @a sText. */
void checkUndoStep( int nIndex, const QString& sText )
{
	auto pStack = helper()->getUndoStack();
	CPPUNIT_ASSERT_EQUAL( nIndex, pStack->index() );
	CPPUNIT_ASSERT_EQUAL(
		sText.toStdString(), pStack->text( nIndex - 1 ).toStdString()
	);
}

/** Entries of the popup menus below @a pWidget holding @a keySequence. */
QList<QAction*> popupEntriesWithKey(
	QWidget* pWidget,
	const QKeySequence& keySequence
)
{
	QList<QAction*> entries;
	for ( auto* pAction : pWidget->findChildren<QAction*>() ) {
		if ( qobject_cast<QMenu*>( pAction->parent() ) != nullptr &&
			 pAction->shortcuts().contains( keySequence ) ) {
			entries << pAction;
		}
	}
	return entries;
}

/** Sidebar labels of instrument names currently open for editing. */
QList<QLineEdit*> editedInstrumentNames()
{
	QList<QLineEdit*> edited;
	const auto labels = panel()->getSidebar()->findChildren<SidebarLabel*>();
	for ( auto* pLabel : labels ) {
		if ( !pLabel->isReadOnly() ) {
			edited << pLabel;
		}
	}
	return edited;
}

/** Adds a note of a type not part of the drumkit and returns the row
 * created for it. */
int addRowWithoutInstrument()
{
	const QString sType = "GuiShortcutsPatternEditorRowTest";
	CPPUNIT_ASSERT( HydrogenApp::pEngine()->getCoreActionController()
						->addOrRemoveNote(
							0, static_cast<int>( Instrument::EmptyId ), sType,
							panel()->getPatternNumber(), LENGTH_ENTIRE_SAMPLE,
							VELOCITY_DEFAULT, PAN_DEFAULT, LEAD_LAG_DEFAULT,
							static_cast<int>( Note::KeyMinimum ),
							static_cast<int>( Note::OctaveDefault ),
							PROBABILITY_DEFAULT, false, false, false, nullptr
						) );
	helper()->waitForEvents();
	// Such rows are usually created when loading a song or pattern, not
	// when adding a note.
	panel()->updateDB();
	panel()->updateEditors( Editor::Update::Content );
	helper()->waitForEvents();
	for ( int nnRow = 0; nnRow < panel()->getRowNumberDB(); ++nnRow ) {
		const auto row = panel()->getRowDB( nnRow );
		if ( row.id == Instrument::EmptyId && row.sType == sType ) {
			return nnRow;
		}
	}
	CPPUNIT_FAIL( "No row for the type without instrument" );
	return -1;
}

int fillStep( PatternEditorPanel::FillNotes every )
{
	const int nBase = panel()->isUsingTriplets() ? 3 : 4;
	return 4 * 4 * nTicksPerQuarter * static_cast<int>( every ) /
		   ( nBase * panel()->getResolution() );
}

std::vector<int> fillPositions( PatternEditorPanel::FillNotes every )
{
	std::vector<int> result;
	for ( int nn = 0; nn < pattern()->getLength(); nn += fillStep( every ) ) {
		result.push_back( nn );
	}
	return result;
}
}  // namespace

void GuiShortcutsPatternEditorRowTest::setUp()
{
	GuiTestFixture::setUp();
	panel()->setInstance( Editor::Instance::DrumPattern );
	QApplication::clipboard()->clear();
	helper()->waitForEvents();
}

void GuiShortcutsPatternEditorRowTest::tearDown()
{
	panel()->setInstance( Editor::Instance::DrumPattern );
	GuiTestFixture::tearDown();
}

void GuiShortcutsPatternEditorRowTest::testPopupEntriesShowKeys()
{
	___INFOLOG( "" );
	const auto& s = commonStrings();
	// Entries shared by both popups.
	const std::vector<std::pair<Action, QString>> noteEntries{
		{ Action::ClearNotesInRow, s.getActionClearAllNotesInRow() },
		{ Action::FillNotesInRowAll, s.getActionFillAllNotes() },
		{ Action::FillNotesInRowEvery2nd, s.getActionFillEverySecondNote() },
		{ Action::FillNotesInRowEvery3rd, s.getActionFillEveryThirdNote() },
		{ Action::FillNotesInRowEvery4th, s.getActionFillEveryFourthNote() },
		{ Action::FillNotesInRowEvery6th, s.getActionFillEverySixthNote() },
		{ Action::FillNotesInRowEvery8th, s.getActionFillEveryEighthNote() },
		{ Action::FillNotesInRowEvery12th, s.getActionFillEveryTwelfthNote() },
		{ Action::FillNotesInRowEvery16th,
		  s.getActionFillEverySixteenthNote() },
		{ Action::SelectNotesInRow, s.getActionSelectNotes() },
		// Shown below the section "Edit all patterns".
		{ Action::CutNotesInRowAllPatterns, s.getActionCutAllNotes() },
		{ Action::CopyNotesInRowAllPatterns, s.getActionCopyNotes() },
		{ Action::PasteNotesInRowAllPatterns, s.getActionPasteAllNotes() },
		{ Action::ClearNotesInRowAllPatterns, s.getActionClearAllNotes() },
	};
	const std::vector<std::pair<Action, QString>> instrumentEntries{
		{ Action::DuplicateInstrument, s.getActionDuplicateInstrument() },
		{ Action::RenameInstrument, s.getActionRenameInstrument() },
		{ Action::DeleteInstrument, s.getActionDeleteInstrument() },
	};
	auto pPianoRollPopup =
		panel()->findChild<QMenu*>( "PianoRollFunctionPopup" );
	CPPUNIT_ASSERT( pPianoRollPopup != nullptr );
	const int nSidebarRows = panel()->getSidebar()
								 ->findChildren<QMenu*>(
									 "PatternEditorFunctionPopup"
								 )
								 .size();
	CPPUNIT_ASSERT( nSidebarRows > 0 );

	const QKeySequence key = GuiTestHelper::getTriggerKey();
	auto check = [&]( QWidget* pWidget, Action action, const QString& sEntry,
					  int nExpected ) {
		helper()->bindShortcut( action, key );
		const auto found = popupEntriesWithKey( pWidget, key );
		const auto sAction = sEntry.toStdString();
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sAction, nExpected, static_cast<int>( found.size() )
		);
		for ( const auto* pEntry : found ) {
			CPPUNIT_ASSERT_EQUAL( sAction, pEntry->text().toStdString() );
			CPPUNIT_ASSERT( pEntry->shortcutContext() == Qt::WidgetShortcut );
		}
	};
	for ( const auto& [action, sEntry] : noteEntries ) {
		// One popup per sidebar row.
		check( panel()->getSidebar(), action, sEntry, nSidebarRows );
		check( pPianoRollPopup, action, sEntry, 1 );
	}
	for ( const auto& [action, sEntry] : instrumentEntries ) {
		check( panel()->getSidebar(), action, sEntry, nSidebarRows );
		check( pPianoRollPopup, action, sEntry, 0 );
	}
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorRowTest::testClearNotesInRow()
{
	___INFOLOG( "" );
	const auto rows = emptyRows( 2 );
	addNote( rows[0], 0 );
	addNote( rows[0], 48 );
	addNote( rows[1], 24 );
	selectRow( rows[0] );
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::ClearNotesInRow );

	CPPUNIT_ASSERT( positions( rows[0] ).empty() );
	CPPUNIT_ASSERT( positions( rows[1] ) == std::vector<int>( { 24 } ) );
	checkUndoStep(
		1, QString( "%1 [%2]" )
			   .arg( commonStrings().getActionClearAllNotesInRow() )
			   .arg( rows[0] )
	);
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorRowTest::testFillNotesInRow()
{
	___INFOLOG( "" );
	using FillNotes = PatternEditorPanel::FillNotes;
	const std::vector<std::pair<Action, FillNotes>> fills{
		{ Action::FillNotesInRowAll, FillNotes::All },
		{ Action::FillNotesInRowEvery2nd, FillNotes::EverySecond },
		{ Action::FillNotesInRowEvery3rd, FillNotes::EveryThird },
		{ Action::FillNotesInRowEvery4th, FillNotes::EveryFourth },
		{ Action::FillNotesInRowEvery6th, FillNotes::EverySixth },
		{ Action::FillNotesInRowEvery8th, FillNotes::EveryEighth },
		{ Action::FillNotesInRowEvery12th, FillNotes::EveryTwelfth },
		{ Action::FillNotesInRowEvery16th, FillNotes::EverySixteenth },
	};
	const int nRow = emptyRows( 1 )[0];
	selectRow( nRow );
	auto pStack = helper()->getUndoStack();

	for ( const auto& [action, every] : fills ) {
		const auto sFill =
			PatternEditorPanel::FillNotesToQString( every ).toStdString();
		const int nSteps = pStack->index();

		helper()->trigger( action );

		CPPUNIT_ASSERT_MESSAGE(
			sFill, positions( nRow ) == fillPositions( every )
		);
		checkUndoStep(
			nSteps + 1, PatternEditorPanel::FillNotesToQString( every )
		);
		pStack->undo();
		helper()->waitForEvents();
		CPPUNIT_ASSERT_MESSAGE( sFill, positions( nRow ).empty() );
	}

	// Positions already holding a note are left alone.
	addNote( nRow, fillStep( FillNotes::EveryFourth ) );
	const auto pBefore = helper()->snapshotSong();
	const int nSteps = pStack->index();
	helper()->trigger( Action::FillNotesInRowEvery2nd );
	CPPUNIT_ASSERT(
		positions( nRow ) == fillPositions( FillNotes::EverySecond )
	);
	CPPUNIT_ASSERT_EQUAL( nSteps + 1, pStack->index() );
	CPPUNIT_ASSERT_EQUAL(
		static_cast<int>( fillPositions( FillNotes::EverySecond ).size() ) - 1,
		pStack->command( nSteps )->childCount()
	);
	pStack->undo();
	helper()->waitForEvents();
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBefore, "fill undone"
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorRowTest::testSelectNotesInRow()
{
	___INFOLOG( "" );
	const auto rows = emptyRows( 2 );
	addNote( rows[0], 0 );
	addNote( rows[0], 48 );
	addNote( rows[1], 24 );
	selectRow( rows[0] );
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::SelectNotesInRow );

	auto pEditor = panel()->getVisibleEditor();
	const auto row = panel()->getRowDB( rows[0] );
	std::vector<int> selected;
	for ( const auto& ppNote : pEditor->m_selection ) {
		CPPUNIT_ASSERT( row.contains( ppNote ) );
		selected.push_back( ppNote->getPosition() );
	}
	std::sort( selected.begin(), selected.end() );
	CPPUNIT_ASSERT( selected == std::vector<int>( { 0, 48 } ) );
	// Selecting is no change of the song.
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBefore, "after selecting"
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorRowTest::testCopyCutPasteClearAllPatterns()
{
	___INFOLOG( "" );
	const auto& s = commonStrings();
	const auto rows = emptyRows( 2 );
	addNote( rows[0], 0 );
	addNote( rows[0], 48 );

	selectRow( rows[0] );
	const auto pBefore = helper()->snapshotSong();
	helper()->trigger( Action::CopyNotesInRowAllPatterns );
	CPPUNIT_ASSERT( !QApplication::clipboard()->text().isEmpty() );
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );

	selectRow( rows[1] );
	helper()->trigger( Action::PasteNotesInRowAllPatterns );
	CPPUNIT_ASSERT( positions( rows[1] ) == std::vector<int>( { 0, 48 } ) );
	checkUndoStep( 1, s.getActionPasteAllNotes() );

	selectRow( rows[0] );
	helper()->trigger( Action::CutNotesInRowAllPatterns );
	CPPUNIT_ASSERT( positions( rows[0] ).empty() );
	CPPUNIT_ASSERT( !QApplication::clipboard()->text().isEmpty() );
	checkUndoStep( 2, s.getActionCutAllNotes() );

	selectRow( rows[1] );
	helper()->trigger( Action::ClearNotesInRowAllPatterns );
	CPPUNIT_ASSERT( positions( rows[1] ).empty() );
	checkUndoStep(
		3, QString( "%1 [%2]" )
			   .arg( s.getActionClearAllNotesInRow() )
			   .arg( rows[1] )
	);

	helper()->checkUndoRedo( 3, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorRowTest::testPasteWithoutClipboardData()
{
	___INFOLOG( "" );
	selectRow( emptyRows( 1 )[0] );
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::PasteNotesInRowAllPatterns );
	QApplication::clipboard()->setText( "no serialized notes" );
	helper()->trigger( Action::PasteNotesInRowAllPatterns );

	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBefore, "without notes to paste"
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorRowTest::testDuplicateAndDeleteInstrument()
{
	___INFOLOG( "" );
	const int nRow = 1;
	CPPUNIT_ASSERT( instruments()->size() > nRow + 1 );
	const auto sName = instruments()->get( nRow )->getName();
	const auto sNext = instruments()->get( nRow + 1 )->getName();
	const int nInstruments = instruments()->size();
	selectRow( nRow );
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::DuplicateInstrument );
	CPPUNIT_ASSERT_EQUAL( nInstruments + 1, instruments()->size() );
	// The copy is inserted below the original.
	CPPUNIT_ASSERT( instruments()->get( nRow + 1 )->getName() != sName );
	CPPUNIT_ASSERT(
		instruments()->get( nRow + 1 )->getName().startsWith( sName )
	);

	selectRow( nRow );
	helper()->trigger( Action::DeleteInstrument );
	CPPUNIT_ASSERT_EQUAL( nInstruments, instruments()->size() );
	CPPUNIT_ASSERT( instruments()->get( nRow )->getName().startsWith( sName ) );
	CPPUNIT_ASSERT_EQUAL(
		sNext.toStdString(),
		instruments()->get( nRow + 1 )->getName().toStdString()
	);

	helper()->checkUndoRedo( 2, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorRowTest::testRenameInstrument()
{
	___INFOLOG( "" );
	const int nRow = 1;
	CPPUNIT_ASSERT( editedInstrumentNames().isEmpty() );
	selectRow( nRow );

	helper()->trigger( Action::RenameInstrument );

	// The name is opened for editing. Renaming itself is undone like a
	// rename via the popup.
	const auto edited = editedInstrumentNames();
	CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( edited.size() ) );
	CPPUNIT_ASSERT_EQUAL(
		instruments()->get( nRow )->getName().toStdString(),
		edited[0]->text().toStdString()
	);
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	edited[0]->setReadOnly( true );
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorRowTest::testRenameInstrumentWithElidedName()
{
	___INFOLOG( "" );
	const int nRow = 1;
	const QString sLong = QString( "Instrument name too long for the sidebar " )
							  .repeated( 3 );
	auto pInstrument = instruments()->get( nRow );
	pInstrument->setName( sLong );
	panel()->getSidebar()->updateRows();
	helper()->waitForEvents();
	QLineEdit* pLabel = nullptr;
	for ( auto* ppLabel :
		  panel()->getSidebar()->findChildren<SidebarLabel*>() ) {
		if ( ppLabel->text().startsWith( sLong.left( 5 ) ) ) {
			pLabel = ppLabel;
		}
	}
	CPPUNIT_ASSERT( pLabel != nullptr );
	CPPUNIT_ASSERT( pLabel->text() != sLong );
	selectRow( nRow );
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::RenameInstrument );
	CPPUNIT_ASSERT( !pLabel->isReadOnly() );
	CPPUNIT_ASSERT_EQUAL( sLong.toStdString(), pLabel->text().toStdString() );

	// Rejecting restores the elided name.
	QTest::keyClick( pLabel, Qt::Key_Escape );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( pLabel->isReadOnly() );
	CPPUNIT_ASSERT( pLabel->text() != sLong );
	CPPUNIT_ASSERT_EQUAL(
		sLong.toStdString(), pInstrument->getName().toStdString()
	);
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );

	// Accepting stores the whole new name.
	helper()->trigger( Action::RenameInstrument );
	const QString sNew = sLong + "(renamed)";
	pLabel->setText( sNew );
	QTest::keyClick( pLabel, Qt::Key_Return );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( pLabel->isReadOnly() );
	CPPUNIT_ASSERT_EQUAL(
		sNew.toStdString(),
		instruments()->get( nRow )->getName().toStdString()
	);
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorRowTest::
	testInstrumentActionsOnRowWithoutInstrument()
{
	___INFOLOG( "" );
	const int nRow = addRowWithoutInstrument();
	selectRow( nRow );
	const auto pBefore = helper()->snapshotSong();

	for ( const auto action :
		  { Action::DuplicateInstrument, Action::RenameInstrument,
			Action::DeleteInstrument } ) {
		helper()->trigger( action );
	}

	CPPUNIT_ASSERT( editedInstrumentNames().isEmpty() );
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBefore, "row without instrument"
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorRowTest::testPianoRollActsOnCursorLine()
{
	___INFOLOG( "" );
	using FillNotes = PatternEditorPanel::FillNotes;
	const int nRow = emptyRows( 1 )[0];
	const auto other = Note::Pitch::fromLine( 10 );
	const auto cursor = Note::Pitch::fromLine( 20 );
	addNote( nRow, 0, other );
	selectRow( nRow );
	panel()->setInstance( Editor::Instance::PianoRoll );
	helper()->waitForEvents();
	auto pPianoRoll = panel()->getPianoRollEditor();
	CPPUNIT_ASSERT( panel()->getVisibleEditor() == pPianoRoll );
	pPianoRoll->setCursorPitch( cursor );
	const auto pBefore = helper()->snapshotSong();

	auto notesWithPitch = [&]( Note::Pitch pitch ) {
		std::vector<int> result;
		const auto row = panel()->getRowDB( nRow );
		for ( const auto& [_, ppNote] : *pattern()->getNotes() ) {
			if ( ppNote != nullptr && row.contains( ppNote ) &&
				 ppNote->toPitch() == pitch ) {
				result.push_back( ppNote->getPosition() );
			}
		}
		std::sort( result.begin(), result.end() );
		return result;
	};

	helper()->trigger( Action::FillNotesInRowAll );
	CPPUNIT_ASSERT(
		notesWithPitch( cursor ) == fillPositions( FillNotes::All )
	);
	CPPUNIT_ASSERT( notesWithPitch( other ) == std::vector<int>( { 0 } ) );

	helper()->trigger( Action::ClearNotesInRow );
	CPPUNIT_ASSERT( notesWithPitch( cursor ).empty() );
	CPPUNIT_ASSERT( notesWithPitch( other ) == std::vector<int>( { 0 } ) );

	helper()->checkUndoRedo( 2, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorRowTest::testSelectRowBelowAndAbove()
{
	___INFOLOG( "" );
	const int nRowWithoutInstrument = addRowWithoutInstrument();
	CPPUNIT_ASSERT( nRowWithoutInstrument > 0 );
	const int nLast = panel()->getRowNumberDB() - 1;
	CPPUNIT_ASSERT( nLast >= 2 );
	const auto pBefore = helper()->snapshotSong();
	selectRow( 0 );

	helper()->trigger( Action::SelectNextInstrumentRow );
	CPPUNIT_ASSERT_EQUAL( 1, panel()->getSelectedRowDB() );
	helper()->trigger( Action::SelectNextInstrumentRow );
	CPPUNIT_ASSERT_EQUAL( 2, panel()->getSelectedRowDB() );
	helper()->trigger( Action::SelectPreviousInstrumentRow );
	CPPUNIT_ASSERT_EQUAL( 1, panel()->getSelectedRowDB() );
	helper()->trigger( Action::SelectPreviousInstrumentRow );
	helper()->trigger( Action::SelectPreviousInstrumentRow );
	CPPUNIT_ASSERT_EQUAL( 0, panel()->getSelectedRowDB() );

	selectRow( nLast - 1 );
	helper()->trigger( Action::SelectNextInstrumentRow );
	CPPUNIT_ASSERT_EQUAL( nLast, panel()->getSelectedRowDB() );
	helper()->trigger( Action::SelectNextInstrumentRow );
	CPPUNIT_ASSERT_EQUAL( nLast, panel()->getSelectedRowDB() );

	// Rows without an instrument are reached as well.
	selectRow( nRowWithoutInstrument - 1 );
	helper()->trigger( Action::SelectNextInstrumentRow );
	CPPUNIT_ASSERT_EQUAL( nRowWithoutInstrument, panel()->getSelectedRowDB() );

	// In the piano roll, Up and Down change the pitch. The shortcuts still
	// change the row.
	selectRow( 1 );
	panel()->setInstance( Editor::Instance::PianoRoll );
	helper()->waitForEvents();
	CPPUNIT_ASSERT(
		panel()->getVisibleEditor() == panel()->getPianoRollEditor()
	);
	helper()->trigger( Action::SelectNextInstrumentRow );
	CPPUNIT_ASSERT_EQUAL( 2, panel()->getSelectedRowDB() );
	helper()->trigger( Action::SelectPreviousInstrumentRow );
	CPPUNIT_ASSERT_EQUAL( 1, panel()->getSelectedRowDB() );

	// Selecting is no change of the song.
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBefore, "after navigating"
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorRowTest::testSelectPitchAboveAndBelow()
{
	___INFOLOG( "" );
	const int nRow = 1;
	selectRow( nRow );
	auto pPianoRoll = panel()->getPianoRollEditor();
	const auto start = Note::Pitch::fromLine( 20 );
	pPianoRoll->setCursorPitch( start );
	const auto above =
		Note::Pitch::fromFloatClamp( static_cast<float>( start ) + 1 );
	const auto below =
		Note::Pitch::fromFloatClamp( static_cast<float>( start ) - 1 );
	CPPUNIT_ASSERT( above != start && below != start );
	const auto pBefore = helper()->snapshotSong();

	// The drum pattern editor has no pitch cursor.
	helper()->trigger( Action::SelectNextPitch );
	helper()->trigger( Action::SelectPreviousPitch );
	CPPUNIT_ASSERT( pPianoRoll->getCursorPitch() == start );

	panel()->setInstance( Editor::Instance::PianoRoll );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( panel()->getVisibleEditor() == pPianoRoll );

	helper()->trigger( Action::SelectNextPitch );
	CPPUNIT_ASSERT( pPianoRoll->getCursorPitch() == above );
	helper()->trigger( Action::SelectPreviousPitch );
	helper()->trigger( Action::SelectPreviousPitch );
	CPPUNIT_ASSERT( pPianoRoll->getCursorPitch() == below );
	CPPUNIT_ASSERT_EQUAL( nRow, panel()->getSelectedRowDB() );

	pPianoRoll->setCursorPitch( Note::Pitch::Maximum );
	helper()->trigger( Action::SelectNextPitch );
	CPPUNIT_ASSERT( pPianoRoll->getCursorPitch() == Note::Pitch::Maximum );
	pPianoRoll->setCursorPitch( Note::Pitch::Minimum );
	helper()->trigger( Action::SelectPreviousPitch );
	CPPUNIT_ASSERT( pPianoRoll->getCursorPitch() == Note::Pitch::Minimum );

	// Selecting is no change of the song.
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBefore, "after navigating"
	);
	___INFOLOG( "passed" );
}
