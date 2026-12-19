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
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentComponent.h>
#include <core/Basics/InstrumentLayer.h>
#include <core/Basics/Pattern.h>
#include <core/Basics/Sample.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Song.h>
#include <core/CommonStrings.h>
#include <core/CoreActionController.h>
#include <core/Helpers/Filesystem.h>
#include <core/Hydrogen.h>
#include <core/Timeline.h>
#include <core/Logger.h>
#include <core/Preferences/Preferences.h>
#include <core/config.h>

#include "AudioFileBrowser/AudioFileBrowser.h"
#include "Footer/Footer.h"
#include "Footer/StatusMessageDisplay.h"
#include "HydrogenApp.h"
#include "MainForm.h"
#include "PatternEditor/PatternEditorPanel.h"
#include "SampleEditor/SampleEditor.h"
#include "ScriptedDialogProvider.h"
#include "SongEditor/PatternFillDialog.h"
#include "SongEditor/PlaybackTrackWaveDisplay.h"
#include "SongEditor/SongEditor.h"
#include "SongEditor/SongEditorPanel.h"
#include "SongEditor/SongEditorPanelBpmWidget.h"
#include "SongEditor/SongEditorPanelTagWidget.h"
#include "SongEditor/SongEditorPatternList.h"
#include "SongEditor/SongEditorPositionRuler.h"
#include "SongEditor/VirtualPatternDialog.h"
#include "Widgets/AutomationPathView.h"
#include "Widgets/Fader.h"
#include "Widgets/InlineEdit.h"
#include "Widgets/LCDSpinBox.h"

#include <QAction>
#include <QApplication>
#include <QDropEvent>
#include <QFileSystemModel>
#include <QFileInfo>
#include <QItemSelectionModel>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QTableWidget>
#include <QTest>
#include <QToolButton>
#include <QTreeView>
#include <QUndoStack>
#include <QUrl>

#include <algorithm>
#include <cmath>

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

QString sampleFile( const QString& sName )
{
	// absoluteFilePath() resolves the drive letter the path is relative
	// to. Without it the drive-less form baked in by the cross build
	// works for file access but is rejected by Windows-specific
	// consumers like QFileSystemModel::index().
	return QFileInfo(
		QString( CMAKE_SOURCE_DIR ) +
		"/src/tests/data/drumkits/instrument-type-ref/" + sName )
		.absoluteFilePath();
}

std::shared_ptr<Instrument> playbackTrack()
{
	return helper()->getSong()->getPlaybackTrackInstrument();
}

QString playbackTrackFile()
{
	auto pInstrument = playbackTrack();
	CPPUNIT_ASSERT( pInstrument != nullptr );
	return pInstrument->getComponent( 0 )
		->getLayer( 0 )
		->getSample()
		->getFilePath();
}

void loadPlaybackTrack( const QString& sName )
{
	CPPUNIT_ASSERT(
		HydrogenApp::pEngine()->getCoreActionController()->replaceInstrument(
			Instrument::createPlaybackTrack(
				Sample::load( sampleFile( sName ) ), HydrogenApp::pHydrogen()
			),
			playbackTrack()
		)
	);
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL(
		sampleFile( sName ).toStdString(), playbackTrackFile().toStdString()
	);
}

/** Lets the AudioFileBrowser open the sample @a sName, clicked by the
 * user. */
void expectSampleFile( const QString& sName )
{
	helper()->getDialogs()->expectDialog<AudioFileBrowser>(
		[=]( AudioFileBrowser* pDialog ) {
			auto pModel =
				qobject_cast<QFileSystemModel*>( pDialog->m_pTree->model() );
			CPPUNIT_ASSERT( pModel != nullptr );
			const auto index = pModel->index( sampleFile( sName ) );
			CPPUNIT_ASSERT( index.isValid() );
			pDialog->playSamplescheckBox->setChecked( false );
			pDialog->m_pTree->selectionModel()->select(
				index, QItemSelectionModel::ClearAndSelect |
						   QItemSelectionModel::Rows
			);
			emit pDialog->m_pTree->clicked( index );
			pDialog->openBTN->click();
			return pDialog->result();
		}
	);
}

QString playbackTrackStep( const QString& sAction, const QString& sName )
{
	return QString( "%1 [%2]" ).arg( sAction ).arg( sName );
}

/** The entry of the View menu showing the playback track row. */
QAction* playbackTrackMenuAction()
{
	QAction* pMenuAction = nullptr;
	for ( auto pAction :
		  helper()->getHydrogenApp()->getMainForm()->findChildren<QAction*>()
	) {
		if ( pAction->text() == "&Playback Track" ) {
			pMenuAction = pAction;
		}
	}
	CPPUNIT_ASSERT( pMenuAction != nullptr );
	return pMenuAction;
}

/** Hides the playback track row so the actions have to show it. */
void hidePlaybackTrack()
{
	songEditorPanel()->showPlaybackTrack( false );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( !HydrogenApp::pPreferences()->getShowPlaybackTrack() );
	CPPUNIT_ASSERT( !playbackTrackMenuAction()->isChecked() );
}

QToolButton* panelButton( const QString& sObjectName )
{
	auto pButton = songEditorPanel()->findChild<QToolButton*>( sObjectName );
	CPPUNIT_ASSERT_MESSAGE( sObjectName.toStdString(), pButton != nullptr );
	return pButton;
}

void setCursorColumn( int nColumn )
{
	songEditorPanel()->getSongEditor()->setCursorTo( GridPoint( nColumn, 0 ) );
	CPPUNIT_ASSERT_EQUAL(
		nColumn,
		songEditorPanel()->getSongEditor()->getCursorPosition().getColumn()
	);
}

/** Lets the tag dialog set @a sTag in the row it opened at. The row is
 * stored in @a pRow, as exceptions must not cross Qt's event handling. */
void expectTagDialog( const QString& sTag, std::shared_ptr<int> pRow )
{
	helper()->getDialogs()->expectDialog<SongEditorPanelTagWidget>(
		[=]( SongEditorPanelTagWidget* pDialog ) {
			*pRow = pDialog->tagTableWidget->currentRow();
			if ( pDialog->tagTableWidget->currentItem() != nullptr ) {
				pDialog->tagTableWidget->currentItem()->setText( sTag );
			}
			pDialog->okBtn->click();
			return pDialog->result();
		}
	);
}

/** Lets the tempo marker dialog set @a fBpm at the column it opened at,
 * which is stored in @a pColumn. */
void expectTempoMarkerDialog( float fBpm, std::shared_ptr<int> pColumn )
{
	helper()->getDialogs()->expectDialog<SongEditorPanelBpmWidget>(
		[=]( SongEditorPanelBpmWidget* pDialog ) {
			// The dialog shows the column starting at 1.
			*pColumn = static_cast<int>( pDialog->columnSpinBox->value() ) - 1;
			pDialog->bpmSpinBox->setValue( fBpm );
			pDialog->okBtn->click();
			return pDialog->result();
		}
	);
}

void checkPlaybackTrackShown()
{
	CPPUNIT_ASSERT( HydrogenApp::pPreferences()->getShowPlaybackTrack() );
	CPPUNIT_ASSERT( playbackTrackMenuAction()->isChecked() );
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
	checkUndoStep( 1, commonStrings().getActionEditTempoMarker() );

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

void GuiShortcutsSongEditorTest::testPlaybackTrackLoad()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();
	auto pUndoStack = helper()->getUndoStack();
	CPPUNIT_ASSERT( playbackTrack() == nullptr );

	// Like its button, disabled in pattern mode. The row is shown
	// nevertheless.
	hidePlaybackTrack();
	helper()->trigger( Action::PlaybackTrackLoad );
	helper()->checkDialogs( true );
	checkPlaybackTrackShown();
	CPPUNIT_ASSERT( playbackTrack() == nullptr );

	activateSongMode( true );
	hidePlaybackTrack();
	pHydrogen->setSongModified( false );
	const auto pBefore = helper()->snapshotSong();

	helper()->expectCanceled<AudioFileBrowser>();
	helper()->trigger( Action::PlaybackTrackLoad );
	helper()->checkDialogs( true );
	checkPlaybackTrackShown();
	CPPUNIT_ASSERT( playbackTrack() == nullptr );
	CPPUNIT_ASSERT_EQUAL( 0, pUndoStack->count() );

	expectSampleFile( "kick.wav" );
	helper()->trigger( Action::PlaybackTrackLoad );
	helper()->checkDialogs( true );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL(
		sampleFile( "kick.wav" ).toStdString(),
		playbackTrackFile().toStdString()
	);
	CPPUNIT_ASSERT( pHydrogen->getSong()->getIsModified() );
	checkUndoStep(
		1, playbackTrackStep(
			   commonStrings().getActionAddPlaybackTrack(), "kick.wav"
		   )
	);
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );

	// The button replaces it the same way.
	auto pButton = songEditorPanel()->findChild<QToolButton*>(
		"SongEditorPlaybackTrackEditButton"
	);
	CPPUNIT_ASSERT( pButton != nullptr );
	expectSampleFile( "snare.wav" );
	pButton->click();
	helper()->checkDialogs( true );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL(
		sampleFile( "snare.wav" ).toStdString(),
		playbackTrackFile().toStdString()
	);
	checkUndoStep(
		2, playbackTrackStep(
			   commonStrings().getActionAddPlaybackTrack(), "snare.wav"
		   )
	);
	pUndoStack->undo();
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL(
		sampleFile( "kick.wav" ).toStdString(),
		playbackTrackFile().toStdString()
	);

	// Dropping a file onto the waveform does the same.
	pHydrogen->setSongModified( false );
	const auto pBeforeDrop = helper()->snapshotSong();
	QMimeData mimeData;
	const auto url = QUrl::fromLocalFile( sampleFile( "snare.wav" ) );
	mimeData.setUrls( { url } );
	mimeData.setText( url.toString() );
	QDropEvent dropEvent(
		QPointF( 1, 1 ), Qt::CopyAction, &mimeData, Qt::LeftButton,
		Qt::NoModifier
	);
	// Without a drag in progress, QApplication::notify() does not deliver
	// drop events. QObject::event() is public, unlike QWidget::event().
	QObject* pWaveDisplay = songEditorPanel()->getPlaybackTrackWaveDisplay();
	pWaveDisplay->event( &dropEvent );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL(
		sampleFile( "snare.wav" ).toStdString(),
		playbackTrackFile().toStdString()
	);
	CPPUNIT_ASSERT( pHydrogen->getSong()->getIsModified() );
	checkUndoStep(
		2, playbackTrackStep(
			   commonStrings().getActionAddPlaybackTrack(), "snare.wav"
		   )
	);
	pUndoStack->undo();
	helper()->waitForEvents();
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBeforeDrop, "after undoing the drop"
	);

	activateSongMode( false );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testPlaybackTrackDeleteAndEdit()
{
	___INFOLOG( "" );
	auto pUndoStack = helper()->getUndoStack();

	// Without a playback track.
	activateSongMode( true );
	helper()->trigger( Action::PlaybackTrackDelete );
	helper()->trigger( Action::PlaybackTrackEdit );
	helper()->checkDialogs( true );
	CPPUNIT_ASSERT_EQUAL( 0, pUndoStack->count() );

	// Like their buttons, disabled in pattern mode.
	loadPlaybackTrack( "kick.wav" );
	activateSongMode( false );
	helper()->trigger( Action::PlaybackTrackDelete );
	helper()->trigger( Action::PlaybackTrackEdit );
	helper()->checkDialogs( true );
	CPPUNIT_ASSERT( playbackTrack() != nullptr );
	CPPUNIT_ASSERT_EQUAL( 0, pUndoStack->count() );

	activateSongMode( true );
	hidePlaybackTrack();
	helper()->expectCanceled<SampleEditor>();
	helper()->trigger( Action::PlaybackTrackEdit );
	helper()->checkDialogs( true );
	checkPlaybackTrackShown();
	CPPUNIT_ASSERT_EQUAL( 0, pUndoStack->count() );

	hidePlaybackTrack();
	const auto pBefore = helper()->snapshotSong();
	helper()->trigger( Action::PlaybackTrackDelete );
	helper()->waitForEvents();
	checkPlaybackTrackShown();
	CPPUNIT_ASSERT( playbackTrack() == nullptr );
	checkUndoStep(
		1, playbackTrackStep(
			   commonStrings().getActionDeletePlaybackTrack(), ""
		   )
	);
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );

	activateSongMode( false );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testPlaybackTrackMute()
{
	___INFOLOG( "" );
	auto pUndoStack = helper()->getUndoStack();
	auto pButton = songEditorPanel()->findChild<QPushButton*>(
		"SongEditorPlaybackTrackMuteButton"
	);
	CPPUNIT_ASSERT( pButton != nullptr );

	// Without a playback track.
	activateSongMode( true );
	helper()->trigger( Action::PlaybackTrackMuteToggle );
	CPPUNIT_ASSERT_EQUAL( 0, pUndoStack->count() );

	// Like its button, disabled in pattern mode.
	loadPlaybackTrack( "kick.wav" );
	activateSongMode( false );
	helper()->trigger( Action::PlaybackTrackMuteToggle );
	CPPUNIT_ASSERT( !playbackTrack()->isMuted() );
	CPPUNIT_ASSERT_EQUAL( 0, pUndoStack->count() );

	activateSongMode( true );
	hidePlaybackTrack();
	const auto pBefore = helper()->snapshotSong();
	helper()->trigger( Action::PlaybackTrackMuteToggle );
	helper()->waitForEvents();
	checkPlaybackTrackShown();
	CPPUNIT_ASSERT( playbackTrack()->isMuted() );
	CPPUNIT_ASSERT( pButton->isChecked() );
	checkUndoStep( 1, commonStrings().getActionTogglePlaybackTrackMute() );

	// One step per press.
	helper()->trigger( Action::PlaybackTrackMuteToggle );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( !playbackTrack()->isMuted() );
	CPPUNIT_ASSERT( !pButton->isChecked() );
	CPPUNIT_ASSERT_EQUAL( 2, pUndoStack->count() );
	helper()->checkUndoRedo( 2, pBefore, helper()->snapshotSong() );

	pButton->click();
	helper()->waitForEvents();
	CPPUNIT_ASSERT( playbackTrack()->isMuted() );
	CPPUNIT_ASSERT_EQUAL( 3, pUndoStack->count() );

	activateSongMode( false );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testPlaybackTrackVolume()
{
	___INFOLOG( "" );
	auto pUndoStack = helper()->getUndoStack();
	// Fader has no Q_OBJECT macro.
	auto pFader = dynamic_cast<Fader*>(
		songEditorPanel()->findChild<QWidget*>( "SongEditorPlaybackTrackFader" )
	);
	CPPUNIT_ASSERT( pFader != nullptr );
	auto rounded = []( float fValue ) {
		return std::round( fValue * 100 ) / 100;
	};

	// Without a playback track.
	activateSongMode( true );
	helper()->trigger( Action::PlaybackTrackVolumeIncrease );
	CPPUNIT_ASSERT_EQUAL( 0, pUndoStack->count() );

	// Like its fader, disabled in pattern mode.
	loadPlaybackTrack( "kick.wav" );
	const float fInitial = playbackTrack()->getVolume();
	activateSongMode( false );
	helper()->trigger( Action::PlaybackTrackVolumeIncrease );
	CPPUNIT_ASSERT_EQUAL( fInitial, playbackTrack()->getVolume() );
	CPPUNIT_ASSERT_EQUAL( 0, pUndoStack->count() );

	activateSongMode( true );
	hidePlaybackTrack();
	const auto pBefore = helper()->snapshotSong();
	helper()->trigger( Action::PlaybackTrackVolumeIncrease );
	helper()->waitForEvents();
	checkPlaybackTrackShown();
	const float fStep = pFader->getKeyboardStep();
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		rounded( fInitial + fStep ), playbackTrack()->getVolume(), 1e-4
	);

	// Consecutive presses are a single step, like dragging the fader.
	helper()->trigger( Action::PlaybackTrackVolumeIncrease );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( playbackTrack()->getVolume() > fInitial + fStep );
	helper()->getHydrogenApp()->endUndoContext();
	checkUndoStep( 1, commonStrings().getActionSetPlaybackTrackVolume() );
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );

	const float fRaised = playbackTrack()->getVolume();
	helper()->trigger( Action::PlaybackTrackVolumeDecrease );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( playbackTrack()->getVolume() < fRaised );
	CPPUNIT_ASSERT_EQUAL( 2, pUndoStack->count() );

	activateSongMode( false );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testTimelineEditTag()
{
	___INFOLOG( "" );
	auto pTimeline = helper()->getSong()->getTimeline();
	auto pUndoStack = helper()->getUndoStack();
	setUpSongColumns( 4 );
	setCursorColumn( 2 );

	// Like its button, disabled in pattern mode.
	helper()->trigger( Action::TimelineEditTag );
	helper()->checkDialogs( true );

	activateSongMode( true );
	auto pRow = std::make_shared<int>( -1 );
	expectTagDialog( "verse", pRow );
	helper()->trigger( Action::TimelineEditTag );
	helper()->checkDialogs( true );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL( 2, *pRow );
	CPPUNIT_ASSERT_EQUAL(
		std::string( "verse" ), pTimeline->getTagAtColumn( 2 ).toStdString()
	);
	CPPUNIT_ASSERT_EQUAL( 1, pUndoStack->count() );

	// So far, the button opened it at column 0.
	setCursorColumn( 3 );
	expectTagDialog( "chorus", pRow );
	auto pButton = panelButton( "TagButton" );
	CPPUNIT_ASSERT_EQUAL(
		commonStrings().getActionEditTag().toStdString(),
		pButton->toolTip().toStdString()
	);
	pButton->click();
	helper()->checkDialogs( true );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL( 3, *pRow );
	CPPUNIT_ASSERT_EQUAL(
		std::string( "chorus" ), pTimeline->getTagAtColumn( 3 ).toStdString()
	);
	CPPUNIT_ASSERT_EQUAL( 2, pUndoStack->count() );

	activateSongMode( false );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testTimelineEditTempoMarker()
{
	___INFOLOG( "" );
	auto pTimeline = helper()->getSong()->getTimeline();
	setUpSongColumns( 4 );
	setCursorColumn( 2 );

	// Like its button, disabled in pattern mode and while the Timeline is
	// inactive.
	helper()->trigger( Action::TimelineEditTempoMarker );
	helper()->checkDialogs( true );
	activateSongMode( true );
	helper()->trigger( Action::TimelineEditTempoMarker );
	helper()->checkDialogs( true );

	CPPUNIT_ASSERT( controller()->activateTimeline( true ) );
	helper()->waitForEvents();
	auto pColumn = std::make_shared<int>( -1 );
	expectTempoMarkerDialog( 140, pColumn );
	helper()->trigger( Action::TimelineEditTempoMarker );
	helper()->checkDialogs( true );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL( 2, *pColumn );
	CPPUNIT_ASSERT( pTimeline->hasColumnTempoMarker( 2 ) );
	CPPUNIT_ASSERT_EQUAL( 1, helper()->getUndoStack()->count() );

	// So far, the button opened it at column 0.
	setCursorColumn( 3 );
	expectTempoMarkerDialog( 150, pColumn );
	auto pButton = panelButton( "TempoMarkerButton" );
	CPPUNIT_ASSERT_EQUAL(
		commonStrings().getActionEditTempoMarker().toStdString(),
		pButton->toolTip().toStdString()
	);
	pButton->click();
	helper()->checkDialogs( true );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL( 3, *pColumn );
	CPPUNIT_ASSERT( pTimeline->hasColumnTempoMarker( 3 ) );

	activateSongMode( false );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testClearPatternSequence()
{
	___INFOLOG( "" );
	auto pUndoStack = helper()->getUndoStack();
	auto isSequenceEmpty = []() {
		for ( int nn = 0; nn < patterns()->size(); ++nn ) {
			if ( !activeColumns( nn ).empty() ) {
				return false;
			}
		}
		return true;
	};
	setUpSongColumns( 3 );
	const auto columnsBefore = activeColumns( 0 );
	CPPUNIT_ASSERT( !columnsBefore.empty() );
	const auto pBefore = helper()->snapshotSong();

	helper()->getDialogs()->expectMessageBox(
		QMessageBox::Information, QMessageBox::Cancel
	);
	helper()->trigger( Action::ClearPatternSequence );
	helper()->checkDialogs( true );
	CPPUNIT_ASSERT( activeColumns( 0 ) == columnsBefore );
	CPPUNIT_ASSERT_EQUAL( 0, pUndoStack->count() );

	helper()->getDialogs()->expectMessageBox(
		QMessageBox::Information, QMessageBox::Ok
	);
	helper()->trigger( Action::ClearPatternSequence );
	helper()->checkDialogs( true );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( isSequenceEmpty() );
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );

	pUndoStack->undo();
	helper()->waitForEvents();
	auto pButton = panelButton( "ClearPatternSequenceButton" );
	helper()->getDialogs()->expectMessageBox(
		QMessageBox::Information, QMessageBox::Ok
	);
	pButton->click();
	helper()->checkDialogs( true );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( isSequenceEmpty() );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testPatternModes()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();
	auto pSong = helper()->getSong();
	auto pUndoStack = helper()->getUndoStack();
	CPPUNIT_ASSERT( pSong->getPatternMode() == Song::PatternMode::Selected );

	// Like their buttons, disabled in song mode.
	activateSongMode( true );
	helper()->trigger( Action::StackedPatternMode );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( pSong->getPatternMode() == Song::PatternMode::Selected );
	activateSongMode( false );

	// Already active.
	helper()->trigger( Action::SelectedPatternMode );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL( 0, pUndoStack->count() );

	pHydrogen->setSongModified( false );
	const auto pBefore = helper()->snapshotSong();
	helper()->trigger( Action::StackedPatternMode );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( pSong->getPatternMode() == Song::PatternMode::Stacked );
	CPPUNIT_ASSERT( pSong->getIsModified() );
	CPPUNIT_ASSERT( panelButton( "StackedPatternModeButton" )->isChecked() );
	checkUndoStep( 1, commonStrings().getStackedPatternMode() );

	helper()->trigger( Action::SelectedPatternMode );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( pSong->getPatternMode() == Song::PatternMode::Selected );
	checkUndoStep( 2, commonStrings().getSelectedPatternMode() );
	helper()->checkUndoRedo( 2, pBefore, helper()->snapshotSong() );

	// The buttons do the same.
	panelButton( "StackedPatternModeButton" )->click();
	helper()->waitForEvents();
	CPPUNIT_ASSERT( pSong->getPatternMode() == Song::PatternMode::Stacked );
	checkUndoStep( 3, commonStrings().getStackedPatternMode() );
	panelButton( "SelectedPatternModeButton" )->click();
	helper()->waitForEvents();
	CPPUNIT_ASSERT( pSong->getPatternMode() == Song::PatternMode::Selected );
	checkUndoStep( 4, commonStrings().getSelectedPatternMode() );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testPatternEditorLock()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();
	auto pUndoStack = helper()->getUndoStack();
	CPPUNIT_ASSERT( !pHydrogen->isPatternEditorLocked() );

	// Like its button, disabled in pattern mode.
	helper()->trigger( Action::PatternEditorLockedToggle );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( !pHydrogen->isPatternEditorLocked() );
	CPPUNIT_ASSERT_EQUAL( 0, pUndoStack->count() );

	activateSongMode( true );
	pHydrogen->setSongModified( false );
	const auto pBefore = helper()->snapshotSong();
	helper()->trigger( Action::PatternEditorLockedToggle );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( pHydrogen->isPatternEditorLocked() );
	CPPUNIT_ASSERT( helper()->getSong()->getIsModified() );
	checkUndoStep( 1, commonStrings().getActionTogglePatternEditorLock() );

	// One step per press.
	helper()->trigger( Action::PatternEditorLockedToggle );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( !pHydrogen->isPatternEditorLocked() );
	CPPUNIT_ASSERT_EQUAL( 2, pUndoStack->count() );
	helper()->checkUndoRedo( 2, pBefore, helper()->snapshotSong() );

	panelButton( "PatternEditorLockedButton" )->click();
	helper()->waitForEvents();
	CPPUNIT_ASSERT( pHydrogen->isPatternEditorLocked() );
	checkUndoStep( 3, commonStrings().getActionTogglePatternEditorLock() );

	activateSongMode( false );
	___INFOLOG( "passed" );
}

void GuiShortcutsSongEditorTest::testZoom()
{
	___INFOLOG( "" );
	auto pPref = HydrogenApp::pPreferences();
	auto pSongEditor = songEditorPanel()->getSongEditor();
	auto pAutomation = songEditorPanel()->getAutomationPathView();
	auto checkWidth = [&]( int nExpected ) {
		CPPUNIT_ASSERT_EQUAL( nExpected, pSongEditor->getGridWidth() );
		CPPUNIT_ASSERT_EQUAL( nExpected, pAutomation->getGridWidth() );
		CPPUNIT_ASSERT_EQUAL(
			nExpected, static_cast<int>( pPref->getSongEditorGridWidth() )
		);
	};
	// The test preferences store a width beyond the limits, as older
	// versions did.
	CPPUNIT_ASSERT(
		pPref->getSongEditorGridWidth() > SongEditor::nMaxGridWidth
	);
	const int nInitial = pSongEditor->getGridWidth();
	CPPUNIT_ASSERT_EQUAL( SongEditor::nMaxGridWidth, nInitial );
	CPPUNIT_ASSERT_EQUAL( nInitial, pAutomation->getGridWidth() );

	// The ruler uses the clamped width as well, so a click hits the bar
	// under the pointer.
	setUpSongColumns( 12 );
	activateSongMode( true );
	auto pRuler = songEditorPanel()->getSongEditorPositionRuler();
	QTest::mouseClick(
		pRuler, Qt::LeftButton, Qt::NoModifier,
		QPoint(
			SongEditor::nMargin + 10 * nInitial + nInitial / 2,
			pRuler->height() - 2
		)
	);
	helper()->waitUntil(
		[]() { return column() == 10; }, "click did not hit bar 10"
	);
	activateSongMode( false );

	helper()->trigger( Action::SongEditorZoomOut );
	checkWidth( nInitial - 1 );
	helper()->trigger( Action::SongEditorZoomIn );
	checkWidth( nInitial );

	auto pZoomIn = songEditorPanel()->findChild<QWidget*>(
		"SongEditorZoomInButton"
	);
	auto pZoomOut = songEditorPanel()->findChild<QWidget*>(
		"SongEditorZoomOutButton"
	);
	CPPUNIT_ASSERT( pZoomIn != nullptr && pZoomOut != nullptr );
	CPPUNIT_ASSERT_EQUAL(
		commonStrings().getZoomIn().toStdString(),
		pZoomIn->toolTip().toStdString()
	);
	CPPUNIT_ASSERT_EQUAL(
		commonStrings().getZoomOut().toStdString(),
		pZoomOut->toolTip().toStdString()
	);
	QTest::mouseClick( pZoomOut, Qt::LeftButton );
	helper()->waitForEvents();
	checkWidth( nInitial - 1 );
	QTest::mouseClick( pZoomIn, Qt::LeftButton );
	helper()->waitForEvents();
	checkWidth( nInitial );

	// The width stays within its limits.
	for ( int nn = nInitial; nn <= SongEditor::nMaxGridWidth; ++nn ) {
		helper()->trigger( Action::SongEditorZoomIn );
	}
	checkWidth( SongEditor::nMaxGridWidth );
	for ( int nn = SongEditor::nMinGridWidth; nn <= SongEditor::nMaxGridWidth;
		  ++nn ) {
		helper()->trigger( Action::SongEditorZoomOut );
	}
	checkWidth( SongEditor::nMinGridWidth );

	// A view, not part of the song.
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );

	// The grid width is not restored between tests.
	for ( int nn = SongEditor::nMinGridWidth; nn < nInitial; ++nn ) {
		helper()->trigger( Action::SongEditorZoomIn );
	}
	checkWidth( nInitial );
	pPref->setSongEditorGridWidth( SongEditor::nMaxGridWidth + 1 );
	___INFOLOG( "passed" );
}
