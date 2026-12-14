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

#include "GuiShortcutsPatternEditorTest.h"

#include <core/Basics/Note.h>
#include <core/Basics/Pattern.h>
#include <core/Basics/Song.h>
#include <core/CommonStrings.h>
#include <core/CoreActionController.h>
#include <core/Hydrogen.h>
#include <core/Logger.h>
#include <core/Preferences/Preferences.h>

#include "HydrogenApp.h"
#include "PatternEditor/PatternEditor.h"
#include "PatternEditor/PatternEditorPanel.h"

#include <QAction>
#include <QApplication>
#include <QMenu>
#include <QTest>
#include <QUndoStack>

#include <algorithm>

using namespace H2Core;
using Action = Shortcuts::Action;

namespace {
/** Row of the drum pattern editor the notes of a test are added to. Set by
 * addOffGridNotes(). */
int nRow = -1;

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

PatternEditor* editor()
{
	auto pEditor = panel()->getVisibleEditor();
	CPPUNIT_ASSERT( pEditor != nullptr );
	CPPUNIT_ASSERT( pEditor->isVisible() );
	return pEditor;
}

std::shared_ptr<Pattern> pattern()
{
	auto pPattern = panel()->getPattern();
	CPPUNIT_ASSERT( pPattern != nullptr );
	return pPattern;
}

const CommonStrings& commonStrings()
{
	return *helper()->getHydrogenApp()->getCommonStrings();
}

/** Adds a note to #nRow without touching the undo stack. */
void addNote( int nPosition )
{
	const auto row = panel()->getRowDB( nRow );
	CPPUNIT_ASSERT( HydrogenApp::pEngine()->getCoreActionController()
						->addOrRemoveNote(
							nPosition, static_cast<int>( row.id ), row.sType,
							panel()->getPatternNumber(), LENGTH_ENTIRE_SAMPLE,
							VELOCITY_DEFAULT, PAN_DEFAULT, LEAD_LAG_DEFAULT,
							static_cast<int>( Note::KeyMinimum ),
							static_cast<int>( Note::OctaveDefault ),
							PROBABILITY_DEFAULT, false, false, true, nullptr
						) );
	helper()->waitForEvents();
}

/** Positions of the notes in #nRow, ascending. */
std::vector<int> positions()
{
	const auto row = panel()->getRowDB( nRow );
	std::vector<int> result;
	for ( const auto& [nPosition, ppNote] : *pattern()->getNotes() ) {
		if ( ppNote != nullptr && row.contains( ppNote ) ) {
			result.push_back( ppNote->getPosition() );
		}
	}
	std::sort( result.begin(), result.end() );
	return result;
}

std::shared_ptr<Note> noteAt( int nPosition )
{
	const auto row = panel()->getRowDB( nRow );
	for ( const auto& [_, ppNote] : *pattern()->getNotes() ) {
		if ( ppNote != nullptr && row.contains( ppNote ) &&
			 ppNote->getPosition() == nPosition ) {
			return ppNote;
		}
	}
	return nullptr;
}

/** Where PatternEditor::alignToGrid() moves a note at @a nPosition. */
int aligned( int nPosition )
{
	const int nBase = panel()->isUsingTriplets() ? 3 : 4;
	const int nGranularity =
		4 * 4 * nTicksPerQuarter / ( nBase * panel()->getResolution() );
	return nGranularity * ( ( nPosition + ( nGranularity / 2 ) + 1 ) /
							nGranularity );
}

/** Two notes, both off the grid and moved to different grid points by
 * aligning them. */
std::pair<int, int> addOffGridNotes()
{
	// A row without notes, so the test sees only its own ones.
	nRow = -1;
	for ( int nnRow = 0; nnRow < panel()->getRowNumberDB(); ++nnRow ) {
		const auto row = panel()->getRowDB( nnRow );
		bool bEmpty = true;
		for ( const auto& [_, ppNote] : *pattern()->getNotes() ) {
			if ( ppNote != nullptr && row.contains( ppNote ) ) {
				bEmpty = false;
				break;
			}
		}
		if ( bEmpty ) {
			nRow = nnRow;
			break;
		}
	}
	CPPUNIT_ASSERT( nRow != -1 );

	const int nFirst = 5;
	const int nSecond = pattern()->getLength() / 2 + 5;
	CPPUNIT_ASSERT( aligned( nFirst ) != nFirst );
	CPPUNIT_ASSERT( aligned( nSecond ) != nSecond );
	CPPUNIT_ASSERT( aligned( nFirst ) != aligned( nSecond ) );
	addNote( nFirst );
	addNote( nSecond );
	CPPUNIT_ASSERT( positions() == std::vector<int>( { nFirst, nSecond } ) );
	return { nFirst, nSecond };
}

/** Selects only the notes added by the test, unlike selectAll(). */
void selectNotes( std::initializer_list<int> positions )
{
	auto pEditor = editor();
	pEditor->m_selection.clearSelection();
	for ( const int nPosition : positions ) {
		auto pNote = noteAt( nPosition );
		CPPUNIT_ASSERT( pNote != nullptr );
		pEditor->m_selection.addToSelection( pNote );
	}
}

void moveCursorTo( int nColumn )
{
	panel()->setSelectedRowDB( nRow );
	panel()->setCursorColumn( nColumn );
	helper()->waitForEvents();
}

void checkSingleUndoStep( const QString& sText )
{
	auto pStack = helper()->getUndoStack();
	CPPUNIT_ASSERT_EQUAL( 1, pStack->count() );
	CPPUNIT_ASSERT_EQUAL(
		sText.toStdString(), pStack->text( 0 ).toStdString()
	);
}

/** Popup entries of the visible editor holding @a keySequence. */
QList<QAction*> popupEntriesWithKey( const QKeySequence& keySequence )
{
	QList<QAction*> entries;
	for ( auto* pAction : editor()->findChildren<QAction*>() ) {
		if ( qobject_cast<QMenu*>( pAction->parent() ) != nullptr &&
			 pAction->shortcuts().contains( keySequence ) ) {
			entries << pAction;
		}
	}
	return entries;
}
}  // namespace

void GuiShortcutsPatternEditorTest::testPopupEntriesShowKeys()
{
	___INFOLOG( "" );
	const std::vector<std::pair<Action, QString>> entries{
		// The same texts as the undo history and the shortcut descriptions.
		{ Action::AlignNotesToGrid, commonStrings().getActionAlignNotesToGrid() },
		{ Action::RandomizeNoteVelocity,
		  commonStrings().getActionRandomizeVelocity() },
	};
	const QKeySequence key = GuiTestHelper::getTriggerKey();
	for ( const auto& [action, sEntry] : entries ) {
		helper()->bindShortcut( action, key );

		const auto found = popupEntriesWithKey( key );
		CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( found.size() ) );
		CPPUNIT_ASSERT_EQUAL(
			sEntry.toStdString(), found[0]->text().toStdString()
		);
		// The key is only shown. Dispatch is up to the ShortcutHandler.
		CPPUNIT_ASSERT( found[0]->shortcutContext() == Qt::WidgetShortcut );
	}
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorTest::testAlignSelectionToGrid()
{
	___INFOLOG( "" );
	const auto [nFirst, nSecond] = addOffGridNotes();
	selectNotes( { nFirst, nSecond } );
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::AlignNotesToGrid );

	CPPUNIT_ASSERT(
		positions() ==
		std::vector<int>( { aligned( nFirst ), aligned( nSecond ) } )
	);
	checkSingleUndoStep( commonStrings().getActionAlignNotesToGrid() );
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorTest::testAlignNoteAtCursorToGrid()
{
	___INFOLOG( "" );
	const auto [nFirst, nSecond] = addOffGridNotes();
	CPPUNIT_ASSERT( editor()->m_selection.isEmpty() );
	moveCursorTo( nSecond );
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::AlignNotesToGrid );

	CPPUNIT_ASSERT(
		positions() == std::vector<int>( { nFirst, aligned( nSecond ) } )
	);
	// The note was selected only while acting on it.
	CPPUNIT_ASSERT( editor()->m_selection.isEmpty() );
	checkSingleUndoStep( commonStrings().getActionAlignNotesToGrid() );
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorTest::testRandomizeSelectionVelocity()
{
	___INFOLOG( "" );
	const auto [nFirst, nSecond] = addOffGridNotes();
	selectNotes( { nFirst, nSecond } );
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::RandomizeNoteVelocity );

	checkSingleUndoStep( commonStrings().getActionRandomizeVelocity() );
	// One velocity change per selected note.
	CPPUNIT_ASSERT_EQUAL( 2, helper()->getUndoStack()->command( 0 )->childCount() );
	CPPUNIT_ASSERT( positions() == std::vector<int>( { nFirst, nSecond } ) );
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorTest::testRandomizeVelocityOfNoteAtCursor()
{
	___INFOLOG( "" );
	const auto [nFirst, nSecond] = addOffGridNotes();
	moveCursorTo( nSecond );
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::RandomizeNoteVelocity );

	checkSingleUndoStep( commonStrings().getActionRandomizeVelocity() );
	CPPUNIT_ASSERT_EQUAL( 1, helper()->getUndoStack()->command( 0 )->childCount() );
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		VELOCITY_DEFAULT, noteAt( nFirst )->getVelocity(), 1e-6
	);
	CPPUNIT_ASSERT( editor()->m_selection.isEmpty() );
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorTest::testNothingToActOn()
{
	___INFOLOG( "" );
	addOffGridNotes();
	moveCursorTo( pattern()->getLength() / 4 );
	const auto pBefore = helper()->snapshotSong();

	for ( const auto action :
		  { Action::AlignNotesToGrid, Action::RandomizeNoteVelocity } ) {
		helper()->trigger( action );
	}

	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBefore, "without notes to act on"
	);
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorTest::testPopupKeyActsOnClickedNote()
{
	___INFOLOG( "" );
	const auto [nFirst, nSecond] = addOffGridNotes();
	// The key must not act on the selection or the cursor instead.
	moveCursorTo( nFirst );
	helper()->bindShortcut(
		Action::AlignNotesToGrid, GuiTestHelper::getTriggerKey()
	);

	auto pEditor = editor();
	QTest::mouseClick(
		pEditor, Qt::RightButton, Qt::NoModifier,
		pEditor->gridPointToPoint( GridPoint( nSecond, nRow ) )
	);
	helper()->waitForEvents();
	auto pPopup = qobject_cast<QMenu*>( QApplication::activePopupWidget() );
	CPPUNIT_ASSERT( pPopup != nullptr );

	helper()->press( GuiTestHelper::getTriggerKey(), pPopup );

	CPPUNIT_ASSERT( QApplication::activePopupWidget() == nullptr );
	QStringList found;
	for ( const int nPosition : positions() ) {
		found << QString::number( nPosition );
	}
	CPPUNIT_ASSERT_MESSAGE(
		QString( "positions: [%1], undo steps: %2" )
			.arg( found.join( ", " ) )
			.arg( helper()->getUndoStack()->count() )
			.toStdString(),
		positions() == std::vector<int>( { nFirst, aligned( nSecond ) } )
	);
	checkSingleUndoStep( commonStrings().getActionAlignNotesToGrid() );
	___INFOLOG( "passed" );
}
