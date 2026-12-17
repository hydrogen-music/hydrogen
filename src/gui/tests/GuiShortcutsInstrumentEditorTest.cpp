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


#include "GuiShortcutsInstrumentEditorTest.h"

#include <core/Basics/Adsr.h>
#include <core/Basics/Drumkit.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Song.h>
#include <core/CommonStrings.h>
#include <core/Hydrogen.h>
#include <core/Logger.h>
#include <core/Preferences/Shortcuts.h>

#include "HydrogenApp.h"
#include "ScriptedDialogProvider.h"
#include "Rack/InstrumentEditor.h"
#include "Widgets/LCDSpinBox.h"
#include "Widgets/Rotary.h"

#include <QUndoStack>

#include <functional>
#include <vector>

using namespace H2Core;
using Action = Shortcuts::Action;

namespace {
GuiTestHelper* helper()
{
	return GuiTestHelper::get_instance();
}

InstrumentEditor* editor()
{
	auto pEditor = helper()->getHydrogenApp()->getInstrumentEditor();
	CPPUNIT_ASSERT( pEditor != nullptr );
	return pEditor;
}

std::shared_ptr<Instrument> instrument( int nInstrument )
{
	auto pInstrument =
		helper()->getSong()->getDrumkit()->getInstruments()->get( nInstrument );
	CPPUNIT_ASSERT( pInstrument != nullptr );
	return pInstrument;
}

/** Rotary and LCDSpinBox lack Q_OBJECT, which findChild<T*> requires. */
template <typename T>
T* widget( const QString& sName )
{
	auto pWidget = dynamic_cast<T*>( editor()->findChild<QWidget*>( sName ) );
	CPPUNIT_ASSERT_MESSAGE( sName.toStdString(), pWidget != nullptr );
	return pWidget;
}

const CommonStrings& commonStrings()
{
	return *helper()->getHydrogenApp()->getCommonStrings();
}

/** Checks that @a nIndex steps are done and the text of the last one
 * starts with @a sText. Undo texts add the edited values. */
void checkUndoStep( int nIndex, const QString& sText )
{
	auto pStack = helper()->getUndoStack();
	CPPUNIT_ASSERT_EQUAL( nIndex, pStack->index() );
	const auto sStep = pStack->text( nIndex - 1 );
	CPPUNIT_ASSERT_MESSAGE(
		sStep.toStdString(), sStep.startsWith( sText )
	);
}

/** Closes the step that consecutive edits of the same property are merged
 * into, as undo and redo do. */
void endUndoContext()
{
	helper()->getHydrogenApp()->endUndoContext();
	helper()->waitForEvents();
}

void trigger( Action action, int nTimes = 1 )
{
	for ( int ii = 0; ii < nTimes; ++ii ) {
		helper()->trigger( action );
	}
}

/** A property of an instrument as float. */
using Getter = std::function<float( std::shared_ptr<Instrument> )>;

struct Stepped {
	Action increase;
	Action decrease;
	QString sWidget;
	Getter getter;
	QString sUndo;
};

void selectInstrument( int nInstrument )
{
	HydrogenApp::pEngine()->setSelectedInstrumentNumber(
		nInstrument, Event::Trigger::Default
	);
	helper()->waitForEvents();
}

/** Of the selected instrument @a nInstrument, without undo step. */
void setFilterActive( bool bActive, int nInstrument = 0 )
{
	if ( instrument( nInstrument )->isFilterActive() != bActive ) {
		helper()->trigger( Action::InstrumentFilterToggle );
		endUndoContext();
		helper()->getUndoStack()->clear();
	}
	CPPUNIT_ASSERT_EQUAL(
		bActive, instrument( nInstrument )->isFilterActive()
	);
}
}  // namespace

void GuiShortcutsInstrumentEditorTest::testRotaries()
{
	___INFOLOG( "" );
	setFilterActive( true );
	const auto& s = commonStrings();
	const std::vector<Stepped> rotaries{
		{ Action::InstrumentRandomPitchIncrease,
		  Action::InstrumentRandomPitchDecrease, "InstrumentRandomPitchRotary",
		  []( auto p ) { return p->getRandomPitchFactor(); },
		  s.getActionSetRandomPitch() },
		{ Action::InstrumentFilterCutoffIncrease,
		  Action::InstrumentFilterCutoffDecrease, "InstrumentCutoffRotary",
		  []( auto p ) { return p->getFilterCutoff(); },
		  s.getActionSetFilterCutoff() },
		{ Action::InstrumentFilterResonanceIncrease,
		  Action::InstrumentFilterResonanceDecrease,
		  "InstrumentResonanceRotary",
		  []( auto p ) { return p->getFilterResonance(); },
		  s.getActionSetFilterResonance() },
		{ Action::InstrumentAttackIncrease, Action::InstrumentAttackDecrease,
		  "InstrumentAttackRotary",
		  []( auto p ) {
			  return static_cast<float>( p->getAdsr()->getAttack() );
		  },
		  s.getActionSetAttack() },
		{ Action::InstrumentDecayIncrease, Action::InstrumentDecayDecrease,
		  "InstrumentDecayRotary",
		  []( auto p ) {
			  return static_cast<float>( p->getAdsr()->getDecay() );
		  },
		  s.getActionSetDecay() },
		{ Action::InstrumentSustainIncrease,
		  Action::InstrumentSustainDecrease, "InstrumentSustainRotary",
		  []( auto p ) { return p->getAdsr()->getSustain(); },
		  s.getActionSetSustain() },
		{ Action::InstrumentReleaseIncrease,
		  Action::InstrumentReleaseDecrease, "InstrumentReleaseRotary",
		  []( auto p ) {
			  return static_cast<float>( p->getAdsr()->getRelease() );
		  },
		  s.getActionSetRelease() },
		{ Action::InstrumentGainIncrease, Action::InstrumentGainDecrease,
		  "InstrumentGainRotary", []( auto p ) { return p->getGain(); },
		  s.getActionSetInstrumentGain() },
	};
	const auto pBefore = helper()->snapshotSong();

	int nSteps = 0;
	for ( const auto& rotary : rotaries ) {
		const auto sName = rotary.sWidget.toStdString();
		auto pRotary = widget<Rotary>( rotary.sWidget );
		const float fStep = pRotary->getKeyboardStep();
		CPPUNIT_ASSERT_MESSAGE( sName, fStep > 0 );
		const float fStart = pRotary->getValue();
		const float fProperty = rotary.getter( instrument( 0 ) );
		const float fOther = rotary.getter( instrument( 1 ) );

		// Move away from the closer bound.
		const bool bUp = fStart + 2 * fStep <= pRotary->getMax();
		const auto towards = bUp ? rotary.increase : rotary.decrease;
		const auto back = bUp ? rotary.decrease : rotary.increase;
		trigger( towards, 2 );
		trigger( back );
		CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(
			sName, fStart + ( bUp ? fStep : -fStep ), pRotary->getValue(),
			1e-3 );
		CPPUNIT_ASSERT_MESSAGE(
			sName, rotary.getter( instrument( 0 ) ) != fProperty );
		CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(
			sName, fOther, rotary.getter( instrument( 1 ) ), 1e-6 );
		endUndoContext();
		checkUndoStep( ++nSteps, rotary.sUndo );

		// Clamped to the range of the rotary.
		trigger( rotary.increase, 300 );
		CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(
			sName, pRotary->getMax(), pRotary->getValue(), 1e-4 );
		trigger( rotary.decrease, 300 );
		CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(
			sName, pRotary->getMin(), pRotary->getValue(), 1e-4 );
		endUndoContext();
		checkUndoStep( ++nSteps, rotary.sUndo );
	}

	helper()->checkUndoRedo( nSteps, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsInstrumentEditorTest::testPitch()
{
	___INFOLOG( "" );
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		0.0, instrument( 0 )->getPitchOffset(), 1e-6 );
	const float fOther = instrument( 1 )->getPitchOffset();
	const auto pBefore = helper()->snapshotSong();

	trigger( Action::InstrumentPitchCoarseIncrease, 2 );
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		2.0, instrument( 0 )->getPitchOffset(), 1e-4 );
	trigger( Action::InstrumentPitchFineDecrease );
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		1.99, instrument( 0 )->getPitchOffset(), 1e-4 );
	trigger( Action::InstrumentPitchCoarseDecrease );
	trigger( Action::InstrumentPitchFineIncrease, 2 );
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		1.01, instrument( 0 )->getPitchOffset(), 1e-4 );
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		fOther, instrument( 1 )->getPitchOffset(), 1e-6 );

	// Coarse and fine both change the pitch: a single step.
	endUndoContext();
	checkUndoStep( 1, commonStrings().getActionSetInstrumentPitch() );
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );

	// Clamped to the pitch range.
	for ( int ii = 0; ii < 100; ++ii ) {
		trigger( Action::InstrumentPitchCoarseIncrease );
		trigger( Action::InstrumentPitchFineIncrease );
	}
	CPPUNIT_ASSERT_DOUBLES_EQUAL( Instrument::fPitchOffsetMaximum,
								  instrument( 0 )->getPitchOffset(), 1e-4 );
	for ( int ii = 0; ii < 100; ++ii ) {
		trigger( Action::InstrumentPitchCoarseDecrease );
		trigger( Action::InstrumentPitchFineDecrease );
	}
	CPPUNIT_ASSERT_DOUBLES_EQUAL( Instrument::fPitchOffsetMinimum,
								  instrument( 0 )->getPitchOffset(), 1e-4 );
	___INFOLOG( "passed" );
}

void GuiShortcutsInstrumentEditorTest::testSpinBoxes()
{
	___INFOLOG( "" );
	const auto& s = commonStrings();
	const std::vector<Stepped> spinBoxes{
		{ Action::InstrumentMuteGroupIncrease,
		  Action::InstrumentMuteGroupDecrease, "InstrumentMuteGroupLCD",
		  []( auto p ) { return static_cast<float>( p->getMuteGroup() ); },
		  s.getActionSetMuteGroup() },
		{ Action::InstrumentMidiOutChannelIncrease,
		  Action::InstrumentMidiOutChannelDecrease,
		  "InstrumentMidiOutChannelLCD",
		  []( auto p ) {
			  return static_cast<float>(
				  static_cast<int>( p->getMidiOutChannel() ) );
		  },
		  s.getActionSetMidiOutChannel() },
		{ Action::InstrumentMidiOutNoteIncrease,
		  Action::InstrumentMidiOutNoteDecrease, "InstrumentMidiOutNoteLCD",
		  []( auto p ) {
			  return static_cast<float>(
				  static_cast<int>( p->getMidiOutNote() ) );
		  },
		  s.getActionSetMidiOutNote() },
		{ Action::InstrumentHihatGroupIncrease,
		  Action::InstrumentHihatGroupDecrease, "InstrumentHihatGroupLCD",
		  []( auto p ) { return static_cast<float>( p->getHihatGrp() ); },
		  s.getActionSetHihatGroup() },
	};
	const auto pBefore = helper()->snapshotSong();

	int nSteps = 0;
	for ( const auto& spinBox : spinBoxes ) {
		const auto sName = spinBox.sWidget.toStdString();
		auto pSpinBox = widget<LCDSpinBox>( spinBox.sWidget );
		const double fStart = pSpinBox->value();
		CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(
			sName, fStart, spinBox.getter( instrument( 0 ) ), 1e-6 );
		const float fOther = spinBox.getter( instrument( 1 ) );

		const bool bUp = fStart + 2 <= pSpinBox->maximum();
		const auto towards = bUp ? spinBox.increase : spinBox.decrease;
		const auto back = bUp ? spinBox.decrease : spinBox.increase;
		trigger( towards, 2 );
		trigger( back );
		CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(
			sName, fStart + ( bUp ? 1 : -1 ), pSpinBox->value(), 1e-6 );
		CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(
			sName, pSpinBox->value(), spinBox.getter( instrument( 0 ) ),
			1e-6 );
		CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(
			sName, fOther, spinBox.getter( instrument( 1 ) ), 1e-6 );
		endUndoContext();
		checkUndoStep( ++nSteps, spinBox.sUndo );

		// Clamped to the range, the minimum being "off" for some.
		trigger( spinBox.increase, 200 );
		CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(
			sName, pSpinBox->maximum(), spinBox.getter( instrument( 0 ) ),
			1e-6 );
		trigger( spinBox.decrease, 200 );
		CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(
			sName, pSpinBox->minimum(), spinBox.getter( instrument( 0 ) ),
			1e-6 );
		// And out of "off" again.
		trigger( spinBox.increase );
		CPPUNIT_ASSERT_DOUBLES_EQUAL_MESSAGE(
			sName, pSpinBox->minimum() + 1, spinBox.getter( instrument( 0 ) ),
			1e-6 );
		endUndoContext();
		checkUndoStep( ++nSteps, spinBox.sUndo );
	}

	helper()->checkUndoRedo( nSteps, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsInstrumentEditorTest::testHihatRange()
{
	___INFOLOG( "" );
	auto lower = []() {
		return static_cast<int>( instrument( 0 )->getLowerCc() );
	};
	auto higher = []() {
		return static_cast<int>( instrument( 0 )->getHigherCc() );
	};
	CPPUNIT_ASSERT( lower() < higher() );
	const int nLower = lower();
	const int nHigher = higher();
	const auto pBefore = helper()->snapshotSong();

	// The maximum stops at the minimum.
	trigger( Action::InstrumentHihatMaxRangeDecrease, 200 );
	CPPUNIT_ASSERT_EQUAL( nLower, higher() );
	endUndoContext();
	checkUndoStep( 1, commonStrings().getActionSetHihatMaxRange() );

	trigger( Action::InstrumentHihatMaxRangeIncrease, 10 );
	CPPUNIT_ASSERT_EQUAL( nLower + 10, higher() );
	endUndoContext();

	// The minimum stops at the maximum.
	trigger( Action::InstrumentHihatMinRangeIncrease, 200 );
	CPPUNIT_ASSERT_EQUAL( nLower + 10, lower() );
	endUndoContext();
	checkUndoStep( 3, commonStrings().getActionSetHihatMinRange() );

	trigger( Action::InstrumentHihatMinRangeDecrease, 200 );
	trigger( Action::InstrumentHihatMaxRangeIncrease, 200 );
	CPPUNIT_ASSERT_EQUAL( nLower, lower() );
	CPPUNIT_ASSERT_EQUAL( nHigher, higher() );
	endUndoContext();

	helper()->checkUndoRedo( 5, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsInstrumentEditorTest::testToggles()
{
	___INFOLOG( "" );
	const bool bFilter = instrument( 0 )->isFilterActive();
	const bool bStopNotes = instrument( 0 )->isStopNotes();
	const bool bApplyVelocity = instrument( 0 )->getApplyVelocity();
	const auto pBefore = helper()->snapshotSong();

	trigger( Action::InstrumentFilterToggle );
	CPPUNIT_ASSERT_EQUAL( !bFilter, instrument( 0 )->isFilterActive() );
	CPPUNIT_ASSERT_EQUAL( bFilter, instrument( 1 )->isFilterActive() );
	checkUndoStep( 1, commonStrings().getActionToggleFilter() );

	trigger( Action::InstrumentStopNoteToggle );
	CPPUNIT_ASSERT_EQUAL( !bStopNotes, instrument( 0 )->isStopNotes() );
	checkUndoStep( 2, commonStrings().getActionToggleStopNotes() );

	trigger( Action::InstrumentApplyVelocityToggle );
	CPPUNIT_ASSERT_EQUAL(
		!bApplyVelocity, instrument( 0 )->getApplyVelocity() );
	checkUndoStep( 3, commonStrings().getActionToggleApplyVelocity() );

	// Again on the same property is another step.
	trigger( Action::InstrumentFilterToggle );
	CPPUNIT_ASSERT_EQUAL( bFilter, instrument( 0 )->isFilterActive() );
	CPPUNIT_ASSERT_EQUAL( 4, helper()->getUndoStack()->index() );

	helper()->checkUndoRedo( 4, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsInstrumentEditorTest::testFilterBypassed()
{
	___INFOLOG( "" );
	setFilterActive( false );
	const auto pBefore = helper()->snapshotSong();

	trigger( Action::InstrumentFilterCutoffIncrease );
	trigger( Action::InstrumentFilterCutoffDecrease, 2 );
	trigger( Action::InstrumentFilterResonanceIncrease );
	trigger( Action::InstrumentFilterResonanceDecrease, 2 );

	endUndoContext();
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBefore, "with filter bypassed"
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsInstrumentEditorTest::testStripFilterCutoff()
{
	___INFOLOG( "" );
	selectInstrument( 5 );
	setFilterActive( false, 5 );
	selectInstrument( 4 );
	setFilterActive( true, 4 );
	selectInstrument( 0 );
	auto pRotary = widget<Rotary>( "InstrumentCutoffRotary" );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 0.0, pRotary->getMin(), 1e-6 );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 1.0, pRotary->getMax(), 1e-6 );
	const float fOther = instrument( 0 )->getFilterCutoff();
	const auto pBefore = helper()->snapshotSong();

	helper()->expectInputs( { "4", "0.25" } );
	helper()->trigger( Action::StripFilterCutoff );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL(
		4, HydrogenApp::pEngine()->getSelectedInstrumentNumber()
	);
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		0.25, instrument( 4 )->getFilterCutoff(), 1e-4
	);
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 0.25, pRotary->getValue(), 1e-4 );

	helper()->expectInputs( { "4", "0.5" } );
	helper()->trigger( Action::StripFilterCutoff );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		0.5, instrument( 4 )->getFilterCutoff(), 1e-4
	);
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		fOther, instrument( 0 )->getFilterCutoff(), 1e-6
	);
	endUndoContext();
	checkUndoStep( 1, commonStrings().getActionSetFilterCutoff() );
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );

	// Bypassed: only selects the instrument.
	const float fBypassed = instrument( 5 )->getFilterCutoff();
	helper()->expectInputs( { "5", "0.3" } );
	helper()->trigger( Action::StripFilterCutoff );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL(
		5, HydrogenApp::pEngine()->getSelectedInstrumentNumber()
	);
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		fBypassed, instrument( 5 )->getFilterCutoff(), 1e-6
	);
	CPPUNIT_ASSERT( !instrument( 5 )->isFilterActive() );
	endUndoContext();
	CPPUNIT_ASSERT_EQUAL( 1, helper()->getUndoStack()->count() );

	// MIDI values are out of range.
	helper()->expectInputs( { "4", "64" } );
	helper()->trigger( Action::StripFilterCutoff );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		0.5, instrument( 4 )->getFilterCutoff(), 1e-4
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsInstrumentEditorTest::testWithoutInstrument()
{
	___INFOLOG( "" );
	HydrogenApp::pEngine()->setSelectedInstrumentNumber(
		-1, Event::Trigger::Default
	);
	helper()->waitForEvents();
	CPPUNIT_ASSERT(
		HydrogenApp::pEngine()->getSelectedInstrument() == nullptr );
	const auto pBefore = helper()->snapshotSong();

	for ( int nAction =
			  static_cast<int>( Action::InstrumentPitchCoarseIncrease );
		  nAction <=
		  static_cast<int>( Action::InstrumentHihatMaxRangeDecrease );
		  ++nAction ) {
		helper()->trigger( static_cast<Action>( nAction ) );
	}

	endUndoContext();
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBefore, "without instrument"
	);
	___INFOLOG( "passed" );
}
