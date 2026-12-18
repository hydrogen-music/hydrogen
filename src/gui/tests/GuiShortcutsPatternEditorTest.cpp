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

#include <core/Basics/Drumkit.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Note.h>
#include <core/Basics/Pattern.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Song.h>
#include <core/CommonStrings.h>
#include <core/CoreActionController.h>
#include <core/Hydrogen.h>
#include <core/Logger.h>
#include <core/Preferences/Preferences.h>

#include "Footer/Footer.h"
#include "Footer/StatusMessageDisplay.h"
#include "HydrogenApp.h"
#include "PatternEditor/PatternEditor.h"
#include "PatternEditor/NotePropertiesRuler.h"
#include "PatternEditor/PatternEditorPanel.h"
#include "PatternEditor/PatternEditorRuler.h"
#include "ShortcutHandler.h"
#include "Widgets/LCDSpinBox.h"

#include <assertions/RoundTripAssertions.h>

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QMenu>
#include <QTabBar>
#include <QTest>
#include <QToolButton>
#include <QUndoStack>

#include <algorithm>
#include <cmath>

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

QToolButton* toolButton( const QString& sObjectName )
{
	auto pButton = panel()->findChild<QToolButton*>( sObjectName );
	CPPUNIT_ASSERT_MESSAGE( sObjectName.toStdString(), pButton != nullptr );
	return pButton;
}

QComboBox* comboBox( const QString& sObjectName )
{
	// Not all of them are children of the panel.
	QComboBox* pCombo = nullptr;
	for ( auto pWidget : QApplication::allWidgets() ) {
		if ( pWidget->objectName() == sObjectName ) {
			// LCDCombo has no Q_OBJECT macro.
			pCombo = dynamic_cast<QComboBox*>( pWidget );
		}
	}
	CPPUNIT_ASSERT_MESSAGE( sObjectName.toStdString(), pCombo != nullptr );
	return pCombo;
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

void checkNoUndoStep()
{
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
}

LCDSpinBox* spinBox( const QString& sObjectName )
{
	auto pSpinBox = panel()->findChild<LCDSpinBox*>( sObjectName );
	CPPUNIT_ASSERT_MESSAGE( sObjectName.toStdString(), pSpinBox != nullptr );
	return pSpinBox;
}

/** Checks the size of the pattern and the spin boxes showing it. */
void checkPatternSize( double fNumerator, int nDenominator )
{
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		fNumerator, spinBox( "PatternSizeNumerator" )->value(), 1e-6
	);
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		static_cast<double>( nDenominator ),
		spinBox( "PatternSizeDenominator" )->value(), 1e-6
	);
	CPPUNIT_ASSERT_EQUAL( nDenominator, pattern()->getDenominator() );
	CPPUNIT_ASSERT_EQUAL(
		static_cast<int>( std::round(
			4 * H2Core::nTicksPerQuarter * fNumerator / nDenominator
		) ),
		pattern()->getLength()
	);
}

/** Triggers @a action @a nTimes. */
void triggerTimes( Action action, int nTimes )
{
	for ( int nn = 0; nn < nTimes; ++nn ) {
		helper()->trigger( action );
	}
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

void GuiShortcutsPatternEditorTest::testEditModeToggle()
{
	___INFOLOG( "" );
	auto pButton = toolButton( "PatternEditorEditModeBtn" );
	CPPUNIT_ASSERT( !pButton->isChecked() );
	CPPUNIT_ASSERT( panel()->getInput() != Editor::Input::Edit );

	helper()->trigger( Action::PatternEditorEditModeToggle );
	CPPUNIT_ASSERT( pButton->isChecked() );
	CPPUNIT_ASSERT( panel()->getInput() == Editor::Input::Edit );

	helper()->trigger( Action::PatternEditorEditModeToggle );
	CPPUNIT_ASSERT( !pButton->isChecked() );
	CPPUNIT_ASSERT( panel()->getInput() != Editor::Input::Edit );
	checkNoUndoStep();
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorTest::testShowEditors()
{
	___INFOLOG( "" );
	CPPUNIT_ASSERT( panel()->getInstance() == Editor::Instance::DrumPattern );

	helper()->trigger( Action::ShowPianoRollEditor );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( panel()->getInstance() == Editor::Instance::PianoRoll );
	CPPUNIT_ASSERT( toolButton( "ShowPianoBtn" )->isChecked() );
	CPPUNIT_ASSERT( !toolButton( "ShowDrumBtn" )->isChecked() );

	helper()->trigger( Action::ShowDrumPatternEditor );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( panel()->getInstance() == Editor::Instance::DrumPattern );
	CPPUNIT_ASSERT( toolButton( "ShowDrumBtn" )->isChecked() );
	CPPUNIT_ASSERT( !toolButton( "ShowPianoBtn" )->isChecked() );
	checkNoUndoStep();
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorTest::testHearNewNotesToggle()
{
	___INFOLOG( "" );
	auto pPref = HydrogenApp::pPreferences();
	auto pButton = toolButton( "HearNotesBtn" );
	CPPUNIT_ASSERT( !pPref->getHearNewNotes() );
	CPPUNIT_ASSERT( !pButton->isChecked() );

	helper()->trigger( Action::HearNewNotesToggle );
	CPPUNIT_ASSERT( pPref->getHearNewNotes() );
	CPPUNIT_ASSERT( pButton->isChecked() );
	checkStatus( "Hear new notes = On" );

	// The button does the same.
	pButton->click();
	CPPUNIT_ASSERT( !pPref->getHearNewNotes() );
	CPPUNIT_ASSERT( !pButton->isChecked() );
	checkStatus( "Hear new notes = Off" );
	checkNoUndoStep();
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorTest::testQuantizeEventsToggle()
{
	___INFOLOG( "" );
	auto pPref = HydrogenApp::pPreferences();
	auto pButton = toolButton( "QuantizeEventsBtn" );
	CPPUNIT_ASSERT( pPref->getQuantizeEvents() );
	CPPUNIT_ASSERT( pButton->isChecked() );

	helper()->trigger( Action::QuantizeEventsToggle );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( !pPref->getQuantizeEvents() );
	CPPUNIT_ASSERT( !pButton->isChecked() );
	checkStatus( "Quantize incoming keyboard/midi events = Off" );

	pButton->click();
	helper()->waitForEvents();
	CPPUNIT_ASSERT( pPref->getQuantizeEvents() );
	CPPUNIT_ASSERT( pButton->isChecked() );
	checkStatus( "Quantize incoming keyboard/midi events = On" );
	checkNoUndoStep();
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorTest::testGridResolution()
{
	___INFOLOG( "" );
	auto pPref = HydrogenApp::pPreferences();
	auto pCombo = comboBox( "PatternEditorResolutionCombo" );
	CPPUNIT_ASSERT_EQUAL(
		commonStrings().getSelectGridResolution().toStdString(),
		pCombo->toolTip().toStdString()
	);
	const int nInitialIndex = pCombo->currentIndex();
	auto check = [&]( int nIndex, int nResolution, bool bTriplets ) {
		CPPUNIT_ASSERT_EQUAL( nIndex, pCombo->currentIndex() );
		CPPUNIT_ASSERT_EQUAL( nResolution, panel()->getResolution() );
		CPPUNIT_ASSERT_EQUAL( bTriplets, panel()->isUsingTriplets() );
		CPPUNIT_ASSERT_EQUAL(
			nResolution, pPref->getPatternEditorGridResolution()
		);
	};

	// Stops at the first entry.
	triggerTimes( Action::GridResolutionDecrease, pCombo->count() );
	helper()->waitForEvents();
	check( 0, 4, false );

	triggerTimes( Action::GridResolutionIncrease, 4 );
	helper()->waitForEvents();
	check( 4, 64, false );
	// Skips the separator.
	helper()->trigger( Action::GridResolutionIncrease );
	helper()->waitForEvents();
	check( 6, 8, true );
	helper()->trigger( Action::GridResolutionDecrease );
	helper()->waitForEvents();
	check( 4, 64, false );

	// Stops at the last entry, "off".
	triggerTimes( Action::GridResolutionIncrease, pCombo->count() );
	helper()->waitForEvents();
	check( pCombo->count() - 1, 4 * H2Core::nTicksPerQuarter, false );
	helper()->trigger( Action::GridResolutionDecrease );
	helper()->waitForEvents();
	check( pCombo->count() - 3, 64, true );

	triggerTimes( Action::GridResolutionDecrease, pCombo->count() );
	triggerTimes( Action::GridResolutionIncrease, nInitialIndex );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL( nInitialIndex, pCombo->currentIndex() );
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorTest::testGridResolutionUndo()
{
	___INFOLOG( "" );
	auto pPref = HydrogenApp::pPreferences();
	auto pStack = helper()->getUndoStack();
	auto pCombo = comboBox( "PatternEditorResolutionCombo" );
	auto check = [&]( int nIndex, int nResolution, bool bTriplets ) {
		CPPUNIT_ASSERT_EQUAL( nIndex, pCombo->currentIndex() );
		CPPUNIT_ASSERT_EQUAL( nResolution, panel()->getResolution() );
		CPPUNIT_ASSERT_EQUAL( bTriplets, panel()->isUsingTriplets() );
		CPPUNIT_ASSERT_EQUAL(
			nResolution, pPref->getPatternEditorGridResolution()
		);
		CPPUNIT_ASSERT_EQUAL(
			bTriplets, pPref->isPatternEditorUsingTriplets()
		);
	};
	// 1/16 in the test preferences.
	check( 2, 16, false );

	triggerTimes( Action::GridResolutionIncrease, 4 );
	helper()->waitForEvents();
	check( 7, 16, true );
	HydrogenApp::get_instance()->endUndoContext();
	CPPUNIT_ASSERT_EQUAL( 1, pStack->count() );
	CPPUNIT_ASSERT( pStack->text( 0 ).startsWith(
		commonStrings().getSelectGridResolution()
	) );

	pStack->undo();
	helper()->waitForEvents();
	check( 2, 16, false );
	pStack->redo();
	helper()->waitForEvents();
	check( 7, 16, true );

	// Selections in the combo box are merged with presses of the actions.
	auto select = [&]( int nIndex ) {
		pCombo->setCurrentIndex( nIndex );
		emit pCombo->activated( nIndex );
		helper()->waitForEvents();
	};
	select( 0 );
	check( 0, 4, false );
	// A press at the end of the combo box changes nothing.
	helper()->trigger( Action::GridResolutionDecrease );
	helper()->waitForEvents();
	check( 0, 4, false );
	helper()->trigger( Action::GridResolutionIncrease );
	helper()->waitForEvents();
	check( 1, 8, false );
	select( 11 );
	check( 11, 4 * H2Core::nTicksPerQuarter, false );
	// Selecting the current entry again changes nothing.
	select( 11 );
	check( 11, 4 * H2Core::nTicksPerQuarter, false );
	HydrogenApp::get_instance()->endUndoContext();
	CPPUNIT_ASSERT_EQUAL( 2, pStack->count() );
	CPPUNIT_ASSERT( pStack->canUndo() );

	pStack->undo();
	helper()->waitForEvents();
	check( 7, 16, true );
	pStack->undo();
	helper()->waitForEvents();
	check( 2, 16, false );
	pStack->redo();
	pStack->redo();
	helper()->waitForEvents();
	check( 11, 4 * H2Core::nTicksPerQuarter, false );
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorTest::testNotePropertySelect()
{
	___INFOLOG( "" );
	auto pCombo = comboBox( "PropertiesCombo" );
	CPPUNIT_ASSERT_EQUAL( 0, pCombo->currentIndex() );
	auto pVelocityRuler = panel()->getVisiblePropertiesRuler();

	// Stops at the first entry.
	helper()->trigger( Action::NotePropertySelectPrevious );
	CPPUNIT_ASSERT_EQUAL( 0, pCombo->currentIndex() );

	helper()->trigger( Action::NotePropertySelectNext );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL( 1, pCombo->currentIndex() );
	CPPUNIT_ASSERT( panel()->getVisiblePropertiesRuler() != pVelocityRuler );

	// Stops at the last entry.
	triggerTimes( Action::NotePropertySelectNext, pCombo->count() );
	CPPUNIT_ASSERT_EQUAL( pCombo->count() - 1, pCombo->currentIndex() );

	triggerTimes( Action::NotePropertySelectPrevious, pCombo->count() );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL( 0, pCombo->currentIndex() );
	CPPUNIT_ASSERT( panel()->getVisiblePropertiesRuler() == pVelocityRuler );
	checkNoUndoStep();
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorTest::testZoom()
{
	___INFOLOG( "" );
	auto pPref = HydrogenApp::pPreferences();
	auto pRuler = panel()->getPatternEditorRuler();
	auto checkConsistent = [&]() {
		CPPUNIT_ASSERT_DOUBLES_EQUAL(
			pRuler->getGridWidth(), editor()->getGridWidth(), 1e-6
		);
		// The preference holds an integer.
		CPPUNIT_ASSERT_EQUAL(
			static_cast<int>( pRuler->getGridWidth() ),
			static_cast<int>( pPref->getPatternEditorGridWidth() )
		);
	};

	const float fInitial = pRuler->getGridWidth();
	helper()->trigger( Action::PatternEditorZoomIn );
	helper()->waitForEvents();
	const float fZoomedIn = pRuler->getGridWidth();
	CPPUNIT_ASSERT( fZoomedIn > fInitial );
	checkConsistent();

	auto pZoomIn = panel()->findChild<QWidget*>( "PatternEditorZoomInButton" );
	auto pZoomOut =
		panel()->findChild<QWidget*>( "PatternEditorZoomOutButton" );
	CPPUNIT_ASSERT( pZoomIn != nullptr && pZoomOut != nullptr );
	QTest::mouseClick( pZoomIn, Qt::LeftButton );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( pRuler->getGridWidth() > fZoomedIn );
	checkConsistent();

	// Away from the narrowest width, at which zooming out stops.
	triggerTimes( Action::PatternEditorZoomIn, 2 );
	helper()->waitForEvents();
	const float fBefore = pRuler->getGridWidth();
	helper()->trigger( Action::PatternEditorZoomOut );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( pRuler->getGridWidth() < fBefore );
	checkConsistent();
	const float fBeforeClick = pRuler->getGridWidth();
	QTest::mouseClick( pZoomOut, Qt::LeftButton );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( pRuler->getGridWidth() < fBeforeClick );
	checkConsistent();

	// Both directions stop at a limit. The narrowest one comes last as
	// the test preferences start narrow.
	triggerTimes( Action::PatternEditorZoomIn, 20 );
	helper()->waitForEvents();
	const float fMaximum = pRuler->getGridWidth();
	helper()->trigger( Action::PatternEditorZoomIn );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( fMaximum, pRuler->getGridWidth(), 1e-6 );
	checkConsistent();
	triggerTimes( Action::PatternEditorZoomOut, 20 );
	helper()->waitForEvents();
	const float fMinimum = pRuler->getGridWidth();
	helper()->trigger( Action::PatternEditorZoomOut );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( fMinimum, pRuler->getGridWidth(), 1e-6 );
	checkConsistent();
	checkNoUndoStep();
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorTest::testPatternSizeNumerator()
{
	___INFOLOG( "" );
	auto pStack = helper()->getUndoStack();
	auto pNumerator = spinBox( "PatternSizeNumerator" );
	CPPUNIT_ASSERT_EQUAL(
		commonStrings().getPatternSizeNumerator().toStdString(),
		pNumerator->toolTip().toStdString()
	);
	checkPatternSize( 4, 4 );

	triggerTimes( Action::PatternSizeNumeratorIncrease, 2 );
	helper()->waitForEvents();
	checkPatternSize( 6, 4 );
	helper()->trigger( Action::PatternSizeNumeratorDecrease );
	helper()->waitForEvents();
	checkPatternSize( 5, 4 );
	HydrogenApp::get_instance()->endUndoContext();
	CPPUNIT_ASSERT_EQUAL( 1, pStack->count() );

	pStack->undo();
	helper()->waitForEvents();
	checkPatternSize( 4, 4 );
	pStack->redo();
	helper()->waitForEvents();
	checkPatternSize( 5, 4 );

	// Stops at one, like the arrow keys.
	triggerTimes( Action::PatternSizeNumeratorDecrease, 6 );
	helper()->waitForEvents();
	checkPatternSize( 1, 4 );
	helper()->trigger( Action::PatternSizeNumeratorDecrease );
	helper()->waitForEvents();
	checkPatternSize( 1, 4 );

	// The arrow keys do the same and edits by hand are merged as well.
	pNumerator->setFocus();
	QTest::keyClick( pNumerator, Qt::Key_Up );
	helper()->waitForEvents();
	// While it has focus, the spin boxes do not follow the pattern.
	pNumerator->clearFocus();
	checkPatternSize( 2, 4 );
	HydrogenApp::get_instance()->endUndoContext();
	CPPUNIT_ASSERT_EQUAL( 2, pStack->count() );
	CPPUNIT_ASSERT( pStack->canUndo() );
	pStack->undo();
	helper()->waitForEvents();
	checkPatternSize( 5, 4 );

	// Edits by hand alone are merged too.
	pNumerator->setValue( 7 );
	helper()->waitForEvents();
	pNumerator->setValue( 3 );
	helper()->waitForEvents();
	checkPatternSize( 3, 4 );
	HydrogenApp::get_instance()->endUndoContext();
	pStack->undo();
	helper()->waitForEvents();
	checkPatternSize( 5, 4 );
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorTest::testPatternSizeDenominator()
{
	___INFOLOG( "" );
	auto pStack = helper()->getUndoStack();
	auto pDenominator = spinBox( "PatternSizeDenominator" );
	CPPUNIT_ASSERT_EQUAL(
		commonStrings().getPatternSizeDenominator().toStdString(),
		pDenominator->toolTip().toStdString()
	);
	checkPatternSize( 4, 4 );

	// Steps through the common denominators.
	triggerTimes( Action::PatternSizeDenominatorIncrease, 2 );
	helper()->waitForEvents();
	checkPatternSize( 4, 8 );
	helper()->trigger( Action::PatternSizeDenominatorDecrease );
	helper()->waitForEvents();
	checkPatternSize( 4, 6 );
	HydrogenApp::get_instance()->endUndoContext();
	CPPUNIT_ASSERT_EQUAL( 1, pStack->count() );
	pStack->undo();
	helper()->waitForEvents();
	checkPatternSize( 4, 4 );

	// Stops at both ends.
	triggerTimes( Action::PatternSizeDenominatorDecrease, 4 );
	helper()->waitForEvents();
	checkPatternSize( 4, 1 );
	triggerTimes( Action::PatternSizeDenominatorIncrease, 20 );
	helper()->waitForEvents();
	checkPatternSize( 4, 192 );

	// From a denominator typed in by the user, to the neighbouring ones.
	// 128 is none of the common ones, but still results in an integer
	// length.
	pDenominator->setValue( 128 );
	helper()->waitForEvents();
	checkPatternSize( 4, 128 );
	helper()->trigger( Action::PatternSizeDenominatorDecrease );
	helper()->waitForEvents();
	checkPatternSize( 4, 96 );
	pDenominator->setValue( 128 );
	helper()->waitForEvents();
	helper()->trigger( Action::PatternSizeDenominatorIncrease );
	helper()->waitForEvents();
	checkPatternSize( 4, 192 );

	// Edits by hand are merged with the presses. The step replaces the one
	// undone above.
	HydrogenApp::get_instance()->endUndoContext();
	CPPUNIT_ASSERT_EQUAL( 1, pStack->count() );
	pStack->undo();
	helper()->waitForEvents();
	checkPatternSize( 4, 4 );
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorTest::testPatternSizeInactive()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();
	pHydrogen->setSelectedPatternNumber( -1 );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( panel()->getPattern() == nullptr );
	CPPUNIT_ASSERT( !spinBox( "PatternSizeNumerator" )->getIsActive() );
	const auto pBefore = helper()->snapshotSong();

	for ( const auto action :
		  { Action::PatternSizeNumeratorIncrease,
			Action::PatternSizeNumeratorDecrease,
			Action::PatternSizeDenominatorIncrease,
			Action::PatternSizeDenominatorDecrease } ) {
		helper()->trigger( action );
		helper()->waitForEvents();
		CPPUNIT_ASSERT_DOUBLES_EQUAL(
			4.0, spinBox( "PatternSizeNumerator" )->value(), 1e-6
		);
		CPPUNIT_ASSERT_DOUBLES_EQUAL(
			4.0, spinBox( "PatternSizeDenominator" )->value(), 1e-6
		);
	}
	checkNoUndoStep();
	RoundTripAssertions::assertSongEqual( helper()->snapshotSong(), pBefore );
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorTest::testSelectInstrument()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();
	CPPUNIT_ASSERT_EQUAL( 0, panel()->getSelectedRowDB() );

	// Right away, without a round trip through the engine.
	helper()->getHydrogenApp()->getShortcutHandler()->executeShortcut(
		Action::SelectInstrument,
		ShortcutArgs( { { H2Core::Shortcuts::Argument::Instrument, "3" } } )
	);
	CPPUNIT_ASSERT_EQUAL( 3, panel()->getSelectedRowDB() );
	CPPUNIT_ASSERT_EQUAL( 3, pHydrogen->getSelectedInstrumentNumber() );
	checkNoUndoStep();

	// Numbers outside of the kit, e.g. of a stored argument after the kit
	// changed, are clamped.
	const int nInstruments =
		pHydrogen->getSong()->getDrumkit()->getInstruments()->size();
	panel()->selectInstrument( nInstruments );
	CPPUNIT_ASSERT_EQUAL( nInstruments - 1, panel()->getSelectedRowDB() );
	panel()->selectInstrument( -1 );
	CPPUNIT_ASSERT_EQUAL( 0, panel()->getSelectedRowDB() );
	___INFOLOG( "passed" );
}

void GuiShortcutsPatternEditorTest::testPatternTabClick()
{
	___INFOLOG( "" );
	auto pHydrogen = helper()->getHydrogen();
	auto pController = HydrogenApp::pEngine()->getCoreActionController();
	auto pPatternList = pHydrogen->getSong()->getPatternList();
	CPPUNIT_ASSERT( pPatternList->size() >= 2 );

	// In song mode, the virtual patterns of the selected pattern get tabs
	// of their own.
	pController->activateSongMode( true );
	CPPUNIT_ASSERT( !pHydrogen->isPatternEditorLocked() );
	CPPUNIT_ASSERT( pController->setVirtualPatterns(
		0, { pPatternList->get( 1 )->getName() }
	) );
	pHydrogen->setSelectedPatternNumber( 1 );
	helper()->waitForEvents();
	pHydrogen->setSelectedPatternNumber( 0 );
	helper()->waitForEvents();

	auto pTabBar = panel()->findChild<QTabBar*>( "patternEditorTabBar" );
	CPPUNIT_ASSERT( pTabBar != nullptr );
	CPPUNIT_ASSERT_EQUAL( 2, pTabBar->count() );
	CPPUNIT_ASSERT_EQUAL( 0, pTabBar->currentIndex() );

	QTest::mouseClick(
		pTabBar, Qt::LeftButton, Qt::NoModifier,
		pTabBar->tabRect( 1 ).center()
	);
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL( 1, pHydrogen->getSelectedPatternNumber() );
	CPPUNIT_ASSERT( panel()->getPattern() == pPatternList->get( 1 ) );
	// The tabs stay.
	CPPUNIT_ASSERT_EQUAL( 2, pTabBar->count() );
	CPPUNIT_ASSERT_EQUAL( 1, pTabBar->currentIndex() );

	QTest::mouseClick(
		pTabBar, Qt::LeftButton, Qt::NoModifier,
		pTabBar->tabRect( 0 ).center()
	);
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL( 0, pHydrogen->getSelectedPatternNumber() );
	CPPUNIT_ASSERT_EQUAL( 0, pTabBar->currentIndex() );
	___INFOLOG( "passed" );
}
