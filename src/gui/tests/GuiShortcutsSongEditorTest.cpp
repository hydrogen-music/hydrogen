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

#include "GuiShortcutsSongEditorTest.h"

#include <core/AudioEngine/AudioEngine.h>
#include <core/AudioEngine/Transport.h>
#include <core/Basics/GridPoint.h>
#include <core/Basics/Pattern.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Song.h>
#include <core/CommonStrings.h>
#include <core/CoreActionController.h>
#include <core/Helpers/Filesystem.h>
#include <core/Hydrogen.h>
#include <core/Timeline.h>
#include <core/Logger.h>

#include "Footer/Footer.h"
#include "Footer/StatusMessageDisplay.h"
#include "HydrogenApp.h"
#include "PatternEditor/PatternEditorPanel.h"
#include "ScriptedDialogProvider.h"
#include "SongEditor/PatternFillDialog.h"
#include "SongEditor/SongEditor.h"
#include "SongEditor/SongEditorPanel.h"
#include "SongEditor/SongEditorPatternList.h"
#include "SongEditor/SongEditorPositionRuler.h"
#include "SongEditor/VirtualPatternDialog.h"
#include "Widgets/InlineEdit.h"
#include "Widgets/LCDSpinBox.h"

#include <QAction>
#include <QApplication>
#include <QFileInfo>
#include <QMenu>
#include <QPushButton>
#include <QTest>
#include <QToolButton>
#include <QUndoStack>

#include <algorithm>

using namespace H2Core;
using Action = Shortcuts::Action;

namespace {
GuiTestHelper* helper()
{
	return GuiTestHelper::get_instance();
}

const CommonStrings& commonStrings()
{
	return *helper()->getHydrogenApp()->getCommonStrings();
}

SongEditorPanel* songEditorPanel()
{
	auto pPanel = helper()->getHydrogenApp()->getSongEditorPanel();
	CPPUNIT_ASSERT( pPanel != nullptr );
	return pPanel;
}

SongEditorPatternList* patternList()
{
	auto pList = songEditorPanel()->getSongEditorPatternList();
	CPPUNIT_ASSERT( pList != nullptr );
	return pList;
}

std::shared_ptr<PatternList> patterns()
{
	auto pSong = helper()->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	return pSong->getPatternList();
}

int selectedPattern()
{
	return HydrogenApp::pEngine()->getSelectedPatternNumber();
}

void selectPattern( int nRow )
{
	CPPUNIT_ASSERT(
		HydrogenApp::pEngine()->getCoreActionController()->selectPattern( nRow )
	);
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL( nRow, selectedPattern() );
}

std::vector<int> activeColumns( int nRow )
{
	auto pSong = helper()->getSong();
	std::vector<int> columns;
	const int nColumns =
		static_cast<int>( pSong->getPatternGroupVector()->size() );
	for ( int nn = 0; nn < nColumns; ++nn ) {
		if ( pSong->isPatternActive( GridPoint( nn, nRow ) ) ) {
			columns.push_back( nn );
		}
	}
	return columns;
}

void checkUndoStep( int nIndex, const QString& sText )
{
	auto pStack = helper()->getUndoStack();
	CPPUNIT_ASSERT_EQUAL( nIndex, pStack->index() );
	CPPUNIT_ASSERT_EQUAL(
		sText.toStdString(), pStack->text( nIndex - 1 ).toStdString()
	);
}

/** Lets the PatternFillDialog fill (or clear) columns @a nFrom to @a nTo. */
void expectFillDialog( int nFrom, int nTo, bool bFill )
{
	helper()->getDialogs()->expectDialog<PatternFillDialog>(
		[=]( PatternFillDialog* pDialog ) {
			const auto spinBoxes = pDialog->findChildren<LCDSpinBox*>();
			CPPUNIT_ASSERT_EQUAL( 2, static_cast<int>( spinBoxes.size() ) );
			spinBoxes[1]->setValue( nTo );
			spinBoxes[0]->setValue( nFrom );
			const auto sButton = bFill ? commonStrings().getButtonFill()
									   : commonStrings().getButtonClear();
			for ( auto* pButton : pDialog->findChildren<QPushButton*>() ) {
				if ( pButton->text() == sButton ) {
					pButton->click();
					return pDialog->result();
				}
			}
			CPPUNIT_FAIL( "No fill/clear button" );
			return static_cast<int>( QDialog::Rejected );
		}
	);
}

void expectRejected()
{
	helper()->getDialogs()->expectDialog<QDialog>( []( QDialog* ) {
		return static_cast<int>( QDialog::Rejected );
	} );
}

std::shared_ptr<CoreActionController> controller()
{
	return HydrogenApp::pEngine()->getCoreActionController();
}

AudioEngine::State state()
{
	return helper()->getHydrogen()->getAudioEngine()->getState();
}

void waitForState( AudioEngine::State expected )
{
	helper()->waitUntil(
		[=]() { return state() == expected; }, "transport state"
	);
}

int column()
{
	return helper()->getHydrogen()->getAudioEngine()->getPlayhead()->getColumn(
	);
}

/** Activates the first @a nColumns columns, without undo step. */
void setUpSongColumns( int nColumns )
{
	for ( int nn = 0; nn < nColumns; ++nn ) {
		CPPUNIT_ASSERT( controller()->toggleGridCell( GridPoint( nn, 0 ) ) );
	}
	helper()->waitForEvents();
	helper()->getUndoStack()->clear();
}

/** Song mode, without undo step. */
void activateSongMode( bool bActivate )
{
	CPPUNIT_ASSERT( controller()->activateSongMode( bActivate ) );
	helper()->waitForEvents();
	helper()->getUndoStack()->clear();
}

/** The message shown in the status bar of the footer. */
void checkStatus( const QString& sExpected )
{
	auto pFooter = helper()->getHydrogenApp()->getFooter();
	auto pDisplay = pFooter->findChild<StatusMessageDisplay*>();
	CPPUNIT_ASSERT( pDisplay != nullptr );
	CPPUNIT_ASSERT_EQUAL(
		sExpected.toStdString(), pDisplay->text().toStdString()
	);
}

QString timelineStatus( bool bActive )
{
	return QString( "%1 = %2" )
		.arg( commonStrings().getTimelineBigButton() )
		.arg(
			bActive ? commonStrings().getStatusOn()
					: commonStrings().getStatusOff()
		);
}

InlineEdit* inlineEdit()
{
	auto pEdit = patternList()->findChild<InlineEdit*>();
	CPPUNIT_ASSERT( pEdit != nullptr );
	return pEdit;
}
}  // namespace

void GuiShortcutsSongEditorTest::testPopupEntriesShowKeys()
{
	___INFOLOG( "" );
	const auto& s = commonStrings();
	// The entry of the virtual pattern dialog keeps its own label.
	const std::vector<std::pair<Action, QString>> entries{
		{ Action::FillClearPatternRowCells, s.getActionFillClearCells() },
		{ Action::SelectPatternRowCells, s.getActionSelectCells() },
		{ Action::ReplacePattern, s.getReplaceLabel() },
		{ Action::DeletePattern, s.getMenuActionDelete() },
		{ Action::RenamePattern, s.getMenuActionRename() },
		{ Action::ToggleVirtualPattern, QString() },
	};
	auto pPopup = patternList()->findChild<QMenu*>( "PatternListPopup" );
	CPPUNIT_ASSERT( pPopup != nullptr );
	const QKeySequence key = GuiTestHelper::getTriggerKey();
	for ( const auto& [action, sEntry] : entries ) {
		helper()->bindShortcut( action, key );
		QList<QAction*> found;
		for ( auto* pAction : pPopup->actions() ) {
			if ( pAction->shortcuts().contains( key ) ) {
				found << pAction;
			}
		}
		const auto sAction =
			QString::number( static_cast<int>( action ) ).toStdString();
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sAction, 1, static_cast<int>( found.size() )
		);
		if ( !sEntry.isEmpty() ) {
			CPPUNIT_ASSERT_EQUAL(
				sEntry.toStdString(), found[0]->text().toStdString()
			);
		}
		CPPUNIT_ASSERT( found[0]->shortcutContext() == Qt::WidgetShortcut );
	}
	// Navigation has no popup entry.
	for ( const auto action :
		  { Action::SelectNextPatternRow, Action::SelectPreviousPatternRow } ) {
		helper()->bindShortcut( action, key );
		for ( auto* pAction : pPopup->actions() ) {
			CPPUNIT_ASSERT( !pAction->shortcuts().contains( key ) );
		}
	}
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testFillAndClearCells()
{
	___INFOLOG( "" );
	const int nRow = 1;
	selectPattern( nRow );
	const auto pBefore = helper()->snapshotSong();

	expectFillDialog( 1, 3, true );
	helper()->trigger( Action::FillClearPatternRowCells );
	for ( const int nColumn : { 1, 2, 3 } ) {
		CPPUNIT_ASSERT( helper()->getSong()->isPatternActive(
			GridPoint( nColumn, nRow )
		) );
	}
	CPPUNIT_ASSERT_EQUAL( 1, helper()->getUndoStack()->index() );

	expectFillDialog( 2, 2, false );
	helper()->trigger( Action::FillClearPatternRowCells );
	CPPUNIT_ASSERT(
		!helper()->getSong()->isPatternActive( GridPoint( 2, nRow ) )
	);
	CPPUNIT_ASSERT_EQUAL( 2, helper()->getUndoStack()->index() );

	helper()->checkUndoRedo( 2, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testSelectCells()
{
	___INFOLOG( "" );
	const int nRow = 1;
	selectPattern( nRow );
	expectFillDialog( 1, 3, true );
	helper()->trigger( Action::FillClearPatternRowCells );
	const int nSteps = helper()->getUndoStack()->index();

	helper()->trigger( Action::SelectPatternRowCells );

	auto pSongEditor = songEditorPanel()->getSongEditor();
	std::vector<int> selected;
	for ( const auto& ppCell : pSongEditor->m_selection ) {
		CPPUNIT_ASSERT_EQUAL( nRow, ppCell->getRow() );
		selected.push_back( ppCell->getColumn() );
	}
	std::sort( selected.begin(), selected.end() );
	CPPUNIT_ASSERT( selected == activeColumns( nRow ) );
	CPPUNIT_ASSERT( !selected.empty() );
	CPPUNIT_ASSERT_EQUAL( nSteps, helper()->getUndoStack()->index() );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testReplacePattern()
{
	___INFOLOG( "" );
	const int nRow = 1;
	selectPattern( nRow );
	const int nPatterns = patterns()->size();
	const auto sOld = patterns()->get( nRow )->getName();
	const auto pBefore = helper()->snapshotSong();

	// A shipped pattern, since paths into the source tree do not resolve
	// in the file dialog on Windows.
	const QString sPattern =
		Filesystem::systemPatternsDir() + "/afro-cuban/afro-cuban-1.h2pattern";
	CPPUNIT_ASSERT( QFileInfo::exists( sPattern ) );
	helper()->expectFile( sPattern );
	helper()->trigger( Action::ReplacePattern );

	CPPUNIT_ASSERT_EQUAL( nPatterns, static_cast<int>( patterns()->size() ) );
	CPPUNIT_ASSERT( patterns()->get( nRow )->getName() != sOld );
	CPPUNIT_ASSERT_EQUAL( 1, helper()->getUndoStack()->index() );
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testDeletePattern()
{
	___INFOLOG( "" );
	const int nRow = 1;
	selectPattern( nRow );
	const int nPatterns = patterns()->size();
	const auto sNext = patterns()->get( nRow + 1 )->getName();
	const auto sName = patterns()->get( nRow )->getName();
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::DeletePattern );

	CPPUNIT_ASSERT_EQUAL(
		nPatterns - 1, static_cast<int>( patterns()->size() )
	);
	CPPUNIT_ASSERT_EQUAL(
		sNext.toStdString(), patterns()->get( nRow )->getName().toStdString()
	);
	checkUndoStep(
		1, QString( "%1 [%2]" )
			   .arg( commonStrings().getActionRemovePattern() )
			   .arg( sName )
	);
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testRenamePattern()
{
	___INFOLOG( "" );
	const int nRow = 1;
	selectPattern( nRow );
	const auto sOld = patterns()->get( nRow )->getName();
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::RenamePattern );

	auto pEdit = inlineEdit();
	CPPUNIT_ASSERT( pEdit->isVisible() );
	CPPUNIT_ASSERT_EQUAL( sOld.toStdString(), pEdit->text().toStdString() );
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->index() );

	const QString sNew = "GuiShortcutsSongEditorTest";
	pEdit->setText( sNew );
	QTest::keyClick( pEdit, Qt::Key_Return );
	helper()->waitForEvents();

	CPPUNIT_ASSERT( !pEdit->isVisible() );
	CPPUNIT_ASSERT_EQUAL(
		sNew.toStdString(), patterns()->get( nRow )->getName().toStdString()
	);
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testToggleVirtualPattern()
{
	___INFOLOG( "" );
	const int nRow = 1;
	selectPattern( nRow );
	auto pPattern = patterns()->get( nRow );
	CPPUNIT_ASSERT( pPattern->getVirtualPatterns()->empty() );
	const auto sOther = patterns()->get( 0 )->getName();
	const auto pBefore = helper()->snapshotSong();

	helper()->getDialogs()->expectDialog<VirtualPatternDialog>(
		[=]( VirtualPatternDialog* pDialog ) {
			const auto items =
				pDialog->patternList->findItems( sOther, Qt::MatchExactly );
			CPPUNIT_ASSERT_EQUAL( 1, static_cast<int>( items.size() ) );
			items[0]->setSelected( true );
			return static_cast<int>( QDialog::Accepted );
		}
	);
	helper()->trigger( Action::ToggleVirtualPattern );

	pPattern = patterns()->get( nRow );
	CPPUNIT_ASSERT_EQUAL(
		1, static_cast<int>( pPattern->getVirtualPatterns()->size() )
	);
	CPPUNIT_ASSERT_EQUAL(
		sOther.toStdString(),
		( *pPattern->getVirtualPatterns()->begin() )->getName().toStdString()
	);
	checkUndoStep( 1, commonStrings().getActionModifyVirtualPatterns() );
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testCanceledDialogsChangeNothing()
{
	___INFOLOG( "" );
	selectPattern( 1 );
	const auto pBefore = helper()->snapshotSong();

	for ( const auto action :
		  { Action::FillClearPatternRowCells, Action::ReplacePattern,
			Action::ToggleVirtualPattern } ) {
		expectRejected();
		helper()->trigger( action );
	}
	// Rejecting the inline edit keeps the name.
	helper()->trigger( Action::RenamePattern );
	inlineEdit()->setText( "GuiShortcutsSongEditorTest" );
	QTest::keyClick( inlineEdit(), Qt::Key_Escape );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( !inlineEdit()->isVisible() );

	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBefore, "after canceling"
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testSelectPatternBelowAndAbove()
{
	___INFOLOG( "" );
	const int nLast = static_cast<int>( patterns()->size() ) - 1;
	CPPUNIT_ASSERT( nLast >= 2 );
	auto pSongEditor = songEditorPanel()->getSongEditor();
	const auto pBefore = helper()->snapshotSong();
	selectPattern( 0 );

	helper()->trigger( Action::SelectNextPatternRow );
	CPPUNIT_ASSERT_EQUAL( 1, selectedPattern() );
	CPPUNIT_ASSERT_EQUAL( 1, pSongEditor->getCursorPosition().getRow() );
	helper()->trigger( Action::SelectNextPatternRow );
	CPPUNIT_ASSERT_EQUAL( 2, selectedPattern() );

	helper()->trigger( Action::SelectPreviousPatternRow );
	CPPUNIT_ASSERT_EQUAL( 1, selectedPattern() );
	CPPUNIT_ASSERT_EQUAL( 1, pSongEditor->getCursorPosition().getRow() );
	helper()->trigger( Action::SelectPreviousPatternRow );
	helper()->trigger( Action::SelectPreviousPatternRow );
	CPPUNIT_ASSERT_EQUAL( 0, selectedPattern() );
	CPPUNIT_ASSERT_EQUAL( 0, pSongEditor->getCursorPosition().getRow() );

	selectPattern( nLast );
	helper()->trigger( Action::SelectNextPatternRow );
	CPPUNIT_ASSERT_EQUAL( nLast, selectedPattern() );
	CPPUNIT_ASSERT_EQUAL( nLast, pSongEditor->getCursorPosition().getRow() );

	// Selecting is no change of the song.
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBefore, "after navigating"
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testCursorRowSelectsPattern()
{
	___INFOLOG( "" );
	const int nLast = static_cast<int>( patterns()->size() ) - 1;
	CPPUNIT_ASSERT( nLast >= 2 );
	auto pSongEditor = songEditorPanel()->getSongEditor();
	selectPattern( 0 );
	pSongEditor->setCursorTo( GridPoint( 0, 0 ) );

	helper()->press( QKeySequence( Qt::Key_Down ), pSongEditor );
	CPPUNIT_ASSERT_EQUAL( 1, pSongEditor->getCursorPosition().getRow() );
	CPPUNIT_ASSERT_EQUAL( 1, selectedPattern() );

	helper()->press( QKeySequence( Qt::Key_Down ), pSongEditor );
	helper()->press( QKeySequence( Qt::Key_Up ), pSongEditor );
	CPPUNIT_ASSERT_EQUAL( 1, pSongEditor->getCursorPosition().getRow() );
	CPPUNIT_ASSERT_EQUAL( 1, selectedPattern() );

	helper()->press(
		QKeySequence( QKeySequence::MoveToEndOfDocument ), pSongEditor
	);
	CPPUNIT_ASSERT_EQUAL( nLast, pSongEditor->getCursorPosition().getRow() );
	CPPUNIT_ASSERT_EQUAL( nLast, selectedPattern() );

	// Moving within the row keeps the selection.
	helper()->press( QKeySequence( Qt::Key_Right ), pSongEditor );
	CPPUNIT_ASSERT_EQUAL( nLast, selectedPattern() );
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testMouseClickSelectsPattern()
{
	___INFOLOG( "" );
	const int nLast = static_cast<int>( patterns()->size() ) - 1;
	CPPUNIT_ASSERT( nLast >= 2 );
	auto pSongEditor = songEditorPanel()->getSongEditor();
	// A left click with selected cells only clears the selection.
	pSongEditor->clearSelection();
	selectPattern( 0 );
	pSongEditor->setCursorTo( GridPoint( 0, 0 ) );
	const QPoint cellCenter(
		pSongEditor->getGridWidth() / 2, pSongEditor->getGridHeight() / 2
	);

	// An empty cell, so the click moves the cursor.
	int nColumn = 0;
	const auto columns = activeColumns( nLast );
	while ( std::find( columns.begin(), columns.end(), nColumn ) !=
			columns.end() ) {
		++nColumn;
	}
	QTest::mouseClick(
		pSongEditor, Qt::LeftButton, Qt::NoModifier,
		pSongEditor->gridPointToPoint( GridPoint( nColumn, nLast ) ) +
			cellCenter
	);
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL( nLast, pSongEditor->getCursorPosition().getRow() );
	CPPUNIT_ASSERT_EQUAL( nLast, selectedPattern() );

	QTest::mouseClick(
		pSongEditor, Qt::RightButton, Qt::NoModifier,
		pSongEditor->gridPointToPoint( GridPoint( nColumn, 1 ) ) + cellCenter
	);
	helper()->waitForEvents();
	auto pPopup = QApplication::activePopupWidget();
	if ( pPopup != nullptr ) {
		pPopup->close();
		helper()->waitForEvents();
	}
	CPPUNIT_ASSERT_EQUAL( 1, pSongEditor->getCursorPosition().getRow() );
	CPPUNIT_ASSERT_EQUAL( 1, selectedPattern() );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testSelectedCellsAreShownAtOnce()
{
	___INFOLOG( "" );
	const int nRow = 1;
	selectPattern( nRow );
	expectFillDialog( 1, 3, true );
	helper()->trigger( Action::FillClearPatternRowCells );
	auto pSongEditor = songEditorPanel()->getSongEditor();
	pSongEditor->m_selection.clearSelection();
	pSongEditor->updateEditor( Editor::Update::Content );
	helper()->waitForEvents();
	const QImage unselected = pSongEditor->grab().toImage();

	helper()->trigger( Action::SelectPatternRowCells );
	CPPUNIT_ASSERT( !pSongEditor->m_selection.isEmpty() );
	const QImage shown = pSongEditor->grab().toImage();

	// Repainting all cells shows what the editor should have shown.
	pSongEditor->updateEditor( Editor::Update::Content );
	const QImage expected = pSongEditor->grab().toImage();
	CPPUNIT_ASSERT( expected != unselected );
	CPPUNIT_ASSERT( shown == expected );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testPlayPauseToggleAtCursor()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();
	auto pHydrogenApp = helper()->getHydrogenApp();
	auto pController = HydrogenApp::pEngine()->getCoreActionController();
	auto pUndoStack = helper()->getUndoStack();
	auto state = [=]() { return pHydrogen->getAudioEngine()->getState(); };
	auto waitForState = [=]( AudioEngine::State expected ) {
		helper()->waitUntil(
			[=]() { return state() == expected; }, "transport state"
		);
	};
	for ( int nColumn = 1; nColumn < 3; ++nColumn ) {
		CPPUNIT_ASSERT(
			pController->toggleGridCell( GridPoint( nColumn, 0 ) )
		);
	}
	helper()->waitForEvents();
	pUndoStack->clear();
	CPPUNIT_ASSERT( pHydrogen->getMode() == Song::Mode::Pattern );

	// In the song editor playback starts in song mode at the cursor column.
	const int nCursorColumn =
		songEditorPanel()->getSongEditor()->getCursorPosition().getColumn();
	helper()->trigger( Action::PlayPauseToggleAtCursor, songEditorPanel() );
	waitForState( AudioEngine::State::Playing );
	CPPUNIT_ASSERT( pHydrogen->getMode() == Song::Mode::Song );
	CPPUNIT_ASSERT_EQUAL(
		nCursorColumn, pHydrogen->getAudioEngine()->getPlayhead()->getColumn()
	);
	CPPUNIT_ASSERT_EQUAL( 1, pUndoStack->count() );
	CPPUNIT_ASSERT_EQUAL(
		commonStrings().getSongMode().toStdString(),
		pUndoStack->text( 0 ).toStdString()
	);

	HydrogenApp::pEngine()->sequencerStop();
	waitForState( AudioEngine::State::Ready );

	// In the pattern editor it starts in pattern mode.
	helper()->trigger(
		Action::PlayPauseToggleAtCursor, pHydrogenApp->getPatternEditorPanel()
	);
	waitForState( AudioEngine::State::Playing );
	CPPUNIT_ASSERT( pHydrogen->getMode() == Song::Mode::Pattern );
	CPPUNIT_ASSERT_EQUAL( 2, pUndoStack->count() );

	HydrogenApp::pEngine()->sequencerStop();
	waitForState( AudioEngine::State::Ready );

	// Without a change of mode, there is no undo step.
	helper()->trigger(
		Action::PlayPauseToggleAtCursor, pHydrogenApp->getPatternEditorPanel()
	);
	waitForState( AudioEngine::State::Playing );
	CPPUNIT_ASSERT_EQUAL( 2, pUndoStack->count() );

	HydrogenApp::pEngine()->sequencerStop();
	waitForState( AudioEngine::State::Ready );
	pUndoStack->undo();
	helper()->waitUntil(
		[=]() { return pHydrogen->getMode() == Song::Mode::Song; },
		"undo did not restore song mode"
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testJumpToBar()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();
	auto pUndoStack = helper()->getUndoStack();
	setUpSongColumns( 3 );
	CPPUNIT_ASSERT( pHydrogen->getMode() == Song::Mode::Pattern );

	helper()->expectInputs( { "2" } );
	helper()->trigger( Action::JumpToBar );
	helper()->waitUntil(
		[]() { return column() == 2; }, "transport did not jump to bar 2"
	);
	CPPUNIT_ASSERT( pHydrogen->getMode() == Song::Mode::Song );
	checkUndoStep( 1, commonStrings().getSongMode() );

	// Already in song mode: no undo step.
	helper()->expectInputs( { "1" } );
	helper()->trigger( Action::JumpToBar );
	helper()->waitUntil(
		[]() { return column() == 1; }, "transport did not jump to bar 1"
	);
	CPPUNIT_ASSERT_EQUAL( 1, pUndoStack->count() );

	// The click into the ruler does the same.
	pUndoStack->undo();
	helper()->waitUntil(
		[=]() { return pHydrogen->getMode() == Song::Mode::Pattern; },
		"undo did not restore pattern mode"
	);
	auto pRuler = songEditorPanel()->getSongEditorPositionRuler();
	const int nGridWidth = songEditorPanel()->getSongEditor()->getGridWidth();
	QTest::mouseClick(
		pRuler, Qt::LeftButton, Qt::NoModifier,
		QPoint(
			SongEditor::nMargin + 2 * nGridWidth + nGridWidth / 2,
			pRuler->height() - 2
		)
	);
	helper()->waitUntil(
		[]() { return column() == 2; }, "click did not move transport"
	);
	CPPUNIT_ASSERT( pHydrogen->getMode() == Song::Mode::Song );
	CPPUNIT_ASSERT_EQUAL( 1, pUndoStack->count() );
	checkUndoStep( 1, commonStrings().getSongMode() );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testSelectNextPattern()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();
	CPPUNIT_ASSERT(
		pHydrogen->getPatternMode() == Song::PatternMode::Selected
	);

	helper()->expectInputs( { "3" } );
	helper()->trigger( Action::SelectNextPattern );
	helper()->waitUntil(
		[]() { return selectedPattern() == 3; }, "pattern 3 not selected"
	);
	helper()->expectInputs( { "4" } );
	helper()->trigger( Action::SelectOnlyNextPattern );
	helper()->waitUntil(
		[]() { return selectedPattern() == 4; }, "pattern 4 not selected"
	);

	// Stacked mode
	pHydrogen->setPatternMode( Song::PatternMode::Stacked );
	helper()->waitForEvents();
	auto pNext = pHydrogen->getAudioEngine()->getNextPatterns();
	CPPUNIT_ASSERT_EQUAL( 0, pNext->size() );
	for ( const auto& sPattern : { "1", "2" } ) {
		helper()->expectInputs( { sPattern } );
		helper()->trigger( Action::SelectNextPattern );
	}
	helper()->waitUntil(
		[=]() { return pNext->size() == 2; }, "next patterns not added"
	);
	helper()->expectInputs( { "1" } );
	helper()->trigger( Action::SelectNextPattern );
	helper()->waitUntil(
		[=]() { return pNext->size() == 1; }, "next pattern not toggled"
	);
	CPPUNIT_ASSERT( pNext->index( patterns()->get( 2 ) ) != -1 );

	// Queues pattern 3 and stops all others: the patterns queued so far are
	// dropped, the playing ones are queued to stop.
	auto pPlaying = pHydrogen->getAudioEngine()->getPlayingPatterns();
	CPPUNIT_ASSERT_EQUAL( -1, pPlaying->index( patterns()->get( 2 ) ) );
	helper()->expectInputs( { "3" } );
	helper()->trigger( Action::SelectOnlyNextPattern );
	helper()->waitUntil(
		[=]() {
			return pNext->index( patterns()->get( 3 ) ) != -1 &&
				   pNext->index( patterns()->get( 2 ) ) == -1;
		},
		"only next pattern not set"
	);
	pHydrogen->getAudioEngine()->clearNextPatterns();
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testSelectAndPlayPattern()
{
	___INFOLOG( "" );
	helper()->expectInputs( { "2" } );
	helper()->trigger( Action::SelectAndPlayPattern );
	helper()->waitUntil(
		[]() { return selectedPattern() == 2; }, "pattern 2 not selected"
	);
	waitForState( AudioEngine::State::Playing );
	checkStatus( "Playing." );

	// While playing, only the pattern is selected.
	helper()->getHydrogenApp()->showStatusBarMessage( "unchanged" );
	helper()->expectInputs( { "3" } );
	helper()->trigger( Action::SelectAndPlayPattern );
	helper()->waitUntil(
		[]() { return selectedPattern() == 3; }, "pattern 3 not selected"
	);
	CPPUNIT_ASSERT( state() == AudioEngine::State::Playing );
	checkStatus( "unchanged" );

	HydrogenApp::pEngine()->sequencerStop();
	waitForState( AudioEngine::State::Ready );
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testTimelineToggle()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();
	auto pSong = helper()->getSong();
	setUpSongColumns( 2 );

	// Like its button, disabled in pattern mode.
	helper()->trigger( Action::TimelineToggle );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( !pSong->getIsTimelineActivated() );
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );

	activateSongMode( true );
	pHydrogen->setSongModified( false );
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::TimelineToggle );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( pSong->getIsTimelineActivated() );
	CPPUNIT_ASSERT( pHydrogen->getSong()->getIsModified() );
	checkStatus( timelineStatus( true ) );
	checkUndoStep( 1, timelineStatus( true ) );
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );

	// The button does the same.
	auto pButton =
		songEditorPanel()->findChild<QToolButton*>( "TimelineBtn" );
	CPPUNIT_ASSERT( pButton != nullptr );
	pButton->click();
	helper()->waitForEvents();
	CPPUNIT_ASSERT( !pSong->getIsTimelineActivated() );
	checkStatus( timelineStatus( false ) );
	checkUndoStep( 2, timelineStatus( false ) );

	activateSongMode( false );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testTimelineMarkers()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();
	auto pUndoStack = helper()->getUndoStack();
	setUpSongColumns( 3 );
	activateSongMode( true );
	CPPUNIT_ASSERT( controller()->activateTimeline( true ) );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( pHydrogen->isTimelineEnabled() );
	auto pTimeline = helper()->getSong()->getTimeline();
	const auto pBefore = helper()->snapshotSong();
	auto tempoAt = [=]( int nColumn ) {
		return pTimeline->getTempoAtColumn( nColumn, pHydrogen );
	};

	helper()->expectInputs( { "1", "150" } );
	helper()->trigger( Action::TimelineAddMarker );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( pTimeline->hasColumnTempoMarker( 1 ) );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 150, tempoAt( 1 ), 1e-4 );
	checkUndoStep( 1, QObject::tr( "Edit tempo marker" ) );

	// An existing marker is changed.
	helper()->expectInputs( { "1", "160" } );
	helper()->trigger( Action::TimelineAddMarker );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 160, tempoAt( 1 ), 1e-4 );
	CPPUNIT_ASSERT_EQUAL( 2, pUndoStack->count() );
	// Undo restores the previous tempo of the marker.
	pUndoStack->undo();
	helper()->waitForEvents();
	CPPUNIT_ASSERT( pTimeline->hasColumnTempoMarker( 1 ) );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 150, tempoAt( 1 ), 1e-4 );
	pUndoStack->redo();
	helper()->waitForEvents();
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 160, tempoAt( 1 ), 1e-4 );

	// Beyond the end of the song.
	helper()->expectInputs( { "10", "120" } );
	helper()->trigger( Action::TimelineAddMarker );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( pTimeline->hasColumnTempoMarker( 10 ) );
	helper()->expectInputs( { "10" } );
	helper()->trigger( Action::TimelineDeleteMarker );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( !pTimeline->hasColumnTempoMarker( 10 ) );
	checkUndoStep( 4, QObject::tr( "Delete tempo marker" ) );

	// Without a marker, nothing is deleted.
	helper()->expectInputs( { "2" } );
	helper()->trigger( Action::TimelineDeleteMarker );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL( 4, pUndoStack->count() );
	helper()->checkUndoRedo( 4, pBefore, helper()->snapshotSong() );

	// Ignored while the Timeline is disabled, like the ruler.
	CPPUNIT_ASSERT( controller()->activateTimeline( false ) );
	helper()->waitForEvents();
	helper()->expectInputs( { "2", "120" } );
	helper()->trigger( Action::TimelineAddMarker );
	helper()->expectInputs( { "1" } );
	helper()->trigger( Action::TimelineDeleteMarker );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( !pTimeline->hasColumnTempoMarker( 2 ) );
	CPPUNIT_ASSERT( pTimeline->hasColumnTempoMarker( 1 ) );
	CPPUNIT_ASSERT_EQUAL( 4, pUndoStack->count() );

	activateSongMode( false );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testTimelineTags()
{
	___INFOLOG( "" );
	auto pUndoStack = helper()->getUndoStack();
	setUpSongColumns( 3 );
	auto pTimeline = helper()->getSong()->getTimeline();
	const auto pBefore = helper()->snapshotSong();

	// In pattern mode as well, like the ruler.
	helper()->expectInputs( { "2", "bridge" } );
	helper()->trigger( Action::TimelineAddTag );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL(
		std::string( "bridge" ), pTimeline->getTagAtColumn( 2 ).toStdString()
	);
	checkUndoStep( 1, QObject::tr( "Edit timeline tag" ) );

	helper()->expectInputs( { "2", "chorus" } );
	helper()->trigger( Action::TimelineAddTag );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL(
		std::string( "chorus" ), pTimeline->getTagAtColumn( 2 ).toStdString()
	);
	CPPUNIT_ASSERT_EQUAL( 2, pUndoStack->count() );

	helper()->expectInputs( { "2" } );
	helper()->trigger( Action::TimelineDeleteTag );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( !pTimeline->hasColumnTag( 2 ) );
	CPPUNIT_ASSERT_EQUAL( 3, pUndoStack->count() );

	// Without a tag, nothing is deleted.
	helper()->expectInputs( { "1" } );
	helper()->trigger( Action::TimelineDeleteTag );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL( 3, pUndoStack->count() );
	helper()->checkUndoRedo( 3, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testToggleGridCell()
{
	___INFOLOG( "" );
	auto pSong = helper()->getSong();
	auto pSongEditor = songEditorPanel()->getSongEditor();
	const GridPoint cell( 0, 5 );
	CPPUNIT_ASSERT( !pSong->isPatternActive( cell ) );
	CPPUNIT_ASSERT( !( pSongEditor->getCursorPosition() == cell ) );
	const auto pBefore = helper()->snapshotSong();

	helper()->expectInputs( { "0", "5" } );
	helper()->trigger( Action::ToggleGridCell );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( pSong->isPatternActive( cell ) );
	CPPUNIT_ASSERT( pSongEditor->getCursorPosition() == cell );
	checkUndoStep( 1, commonStrings().getActionTogglePatternCells() );

	// Removing a cell keeps the cursor, as a click does.
	const GridPoint elsewhere( 2, 1 );
	pSongEditor->setCursorTo( elsewhere );
	helper()->expectInputs( { "0", "5" } );
	helper()->trigger( Action::ToggleGridCell );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( !pSong->isPatternActive( cell ) );
	CPPUNIT_ASSERT( pSongEditor->getCursorPosition() == elsewhere );
	CPPUNIT_ASSERT_EQUAL( 2, helper()->getUndoStack()->count() );
	helper()->checkUndoRedo( 2, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}
