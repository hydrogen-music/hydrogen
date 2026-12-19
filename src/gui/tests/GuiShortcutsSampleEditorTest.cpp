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


#include "GuiShortcutsSampleEditorTest.h"

#include <core/Basics/Drumkit.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentComponent.h>
#include <core/Basics/InstrumentLayer.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Sample.h>
#include <core/Basics/Song.h>
#include <core/Preferences/Shortcuts.h>

#include "HydrogenApp.h"
#include "SampleEditor/SampleEditor.h"
#include "SampleEditor/SampleWaveDisplay.h"
#include "ScriptedDialogProvider.h"

#include <QAbstractButton>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QTest>
#include <QUndoStack>

#include <algorithm>
#include <exception>
#include <functional>

using namespace H2Core;
using Action = Shortcuts::Action;
using Mode = Sample::Loops::Mode;

namespace {
GuiTestHelper* helper()
{
	return GuiTestHelper::get_instance();
}

std::shared_ptr<Instrument> instrument()
{
	auto pInstrument =
		helper()->getSong()->getDrumkit()->getInstruments()->get( 0 );
	CPPUNIT_ASSERT( pInstrument != nullptr );
	return pInstrument;
}

std::shared_ptr<InstrumentLayer> layer()
{
	auto pLayer = instrument()->getComponent( 0 )->getLayer( 0 );
	CPPUNIT_ASSERT( pLayer != nullptr && pLayer->getSample() != nullptr );
	return pLayer;
}

/** Runs @a body while the modal sample editor of layer() is open. Its
 * failures are raised after the editor was closed. */
void withEditor( const std::function<void( SampleEditor* )>& body )
{
	std::exception_ptr pError;
	helper()->getDialogs()->expectDialog<SampleEditor>(
		[&]( SampleEditor* pEditor ) {
			CPPUNIT_ASSERT(
				helper()->getHydrogenApp()->getSampleEditor() == pEditor
			);
			try {
				body( pEditor );
			}
			catch ( ... ) {
				pError = std::current_exception();
			}
			return static_cast<int>( QDialog::Rejected );
		}
	);
	auto pInstrument = instrument();
	helper()->getHydrogenApp()->showSampleEditor(
		layer(), pInstrument->getComponent( 0 ), pInstrument
	);
	helper()->checkDialogs( true );
	if ( pError ) {
		std::rethrow_exception( pError );
	}
}

int undoCount()
{
	return helper()->getUndoStack()->count();
}

void endUndoContext()
{
	helper()->getHydrogenApp()->endUndoContext();
	helper()->waitForEvents();
}

bool isPlaying( SampleEditor* pEditor )
{
	return pEditor->getPlayback() != SampleEditor::Playback::None;
}

long long markerStep()
{
	return std::max( 1LL, layer()->getSample()->getFrames() / 1000 );
}

/** Undoing restores @a before, redoing @a after. */
template <typename T>
void checkUndoRedo(
	const std::function<T()>& get,
	const T& before,
	const T& after,
	const std::string& sWhat
)
{
	endUndoContext();
	helper()->getUndoStack()->undo();
	helper()->waitForEvents();
	CPPUNIT_ASSERT_MESSAGE( sWhat + " undo", get() == before );
	helper()->getUndoStack()->redo();
	helper()->waitForEvents();
	CPPUNIT_ASSERT_MESSAGE( sWhat + " redo", get() == after );
}
}  // namespace

void GuiShortcutsSampleEditorTest::testNoOpWhileClosed()
{
	___INFOLOG( "" );
	CPPUNIT_ASSERT( helper()->getHydrogenApp()->getSampleEditor() == nullptr );
	const auto pBefore = helper()->snapshotSong();
	for ( int nn = static_cast<int>( Action::SampleStartMarkerLeft );
		  nn <= static_cast<int>( Action::SamplePlayOriginal ); ++nn ) {
		helper()->trigger( static_cast<Action>( nn ) );
	}
	helper()->checkDialogs( true );
	CPPUNIT_ASSERT_EQUAL( 0, undoCount() );
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBefore, "closed editor"
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsSampleEditorTest::testMarkers()
{
	___INFOLOG( "" );
	withEditor( []( SampleEditor* pEditor ) {
		const long long nStep = markerStep();
		const long long nLast = layer()->getSample()->getFrames() - 1;
		struct Marker {
			Action left;
			Action right;
			std::function<long long()> get;
		};
		// The loop marker first, as the start marker pushes it.
		const std::vector<Marker> markers{
			{ Action::SampleLoopMarkerLeft, Action::SampleLoopMarkerRight,
			  [=]() { return pEditor->getLoopLoopFrame(); } },
			{ Action::SampleStartMarkerLeft, Action::SampleStartMarkerRight,
			  [=]() { return pEditor->getLoopStartFrame(); } },
		};
		for ( const auto& marker : markers ) {
			const auto sWhat =
				std::to_string( static_cast<int>( marker.right ) );
			const long long nBefore = marker.get();
			CPPUNIT_ASSERT_EQUAL( 0LL, pEditor->getLoopStartFrame() );
			const int nUndo = undoCount();

			// Stops at the start.
			helper()->trigger( marker.left );
			CPPUNIT_ASSERT_EQUAL( nBefore, marker.get() );
			CPPUNIT_ASSERT_EQUAL( nUndo, undoCount() );

			helper()->trigger( marker.right );
			helper()->trigger( marker.right );
			CPPUNIT_ASSERT_EQUAL( nBefore + 2 * nStep, marker.get() );
			helper()->trigger( marker.left );
			CPPUNIT_ASSERT_EQUAL( nBefore + nStep, marker.get() );
			CPPUNIT_ASSERT_EQUAL( nUndo + 1, undoCount() );
			checkUndoRedo<long long>(
				marker.get, nBefore, nBefore + nStep, sWhat
			);
		}

		auto end = [=]() { return pEditor->getLoopEndFrame(); };
		CPPUNIT_ASSERT_EQUAL( nLast, end() );
		const int nUndo = undoCount();
		helper()->trigger( Action::SampleEndMarkerRight );
		CPPUNIT_ASSERT_EQUAL( nLast, end() );
		CPPUNIT_ASSERT_EQUAL( nUndo, undoCount() );
		helper()->trigger( Action::SampleEndMarkerLeft );
		CPPUNIT_ASSERT_EQUAL( nLast - nStep, end() );
		checkUndoRedo<long long>( end, nLast, nLast - nStep, "end" );
	} );
	___INFOLOG( "passed" );
}

void GuiShortcutsSampleEditorTest::testMarkersKeepOrder()
{
	___INFOLOG( "" );
	withEditor( []( SampleEditor* pEditor ) {
		const long long nStep = markerStep();
		// Start pushes loop ahead of it.
		helper()->trigger( Action::SampleStartMarkerRight );
		CPPUNIT_ASSERT_EQUAL( nStep, pEditor->getLoopStartFrame() );
		CPPUNIT_ASSERT_EQUAL( nStep, pEditor->getLoopLoopFrame() );
		// Loop moved by the start marker steps from its position, although
		// its spin box was not updated. Loop pulls start back.
		helper()->trigger( Action::SampleLoopMarkerLeft );
		CPPUNIT_ASSERT_EQUAL( 0LL, pEditor->getLoopLoopFrame() );
		CPPUNIT_ASSERT_EQUAL( 0LL, pEditor->getLoopStartFrame() );
		helper()->trigger( Action::SampleLoopMarkerRight );
		CPPUNIT_ASSERT_EQUAL( nStep, pEditor->getLoopLoopFrame() );
		// End pulls both back.
		pEditor->setLoopEndFrame( nStep );
		helper()->trigger( Action::SampleEndMarkerLeft );
		CPPUNIT_ASSERT_EQUAL( 0LL, pEditor->getLoopEndFrame() );
		CPPUNIT_ASSERT_EQUAL( 0LL, pEditor->getLoopLoopFrame() );
		CPPUNIT_ASSERT_EQUAL( 0LL, pEditor->getLoopStartFrame() );
	} );
	___INFOLOG( "passed" );
}

void GuiShortcutsSampleEditorTest::testLoopCount()
{
	___INFOLOG( "" );
	withEditor( []( SampleEditor* pEditor ) {
		auto count = [=]() { return pEditor->getLoops().nCount; };
		CPPUNIT_ASSERT_EQUAL( 0, count() );
		helper()->trigger( Action::SampleLoopCountDecrease );
		CPPUNIT_ASSERT_EQUAL( 0, count() );
		CPPUNIT_ASSERT_EQUAL( 0, undoCount() );
		helper()->trigger( Action::SampleLoopCountIncrease );
		helper()->trigger( Action::SampleLoopCountIncrease );
		helper()->trigger( Action::SampleLoopCountIncrease );
		helper()->trigger( Action::SampleLoopCountDecrease );
		CPPUNIT_ASSERT_EQUAL( 2, count() );
		CPPUNIT_ASSERT_EQUAL( 1, undoCount() );
		checkUndoRedo<int>( count, 0, 2, "count" );
	} );
	___INFOLOG( "passed" );
}

void GuiShortcutsSampleEditorTest::testLoopMode()
{
	___INFOLOG( "" );
	withEditor( []( SampleEditor* pEditor ) {
		auto mode = [=]() { return pEditor->getLoops().mode; };
		CPPUNIT_ASSERT( mode() == Mode::Forward );
		helper()->trigger( Action::SampleLoopModePrevious );
		CPPUNIT_ASSERT( mode() == Mode::Forward );
		CPPUNIT_ASSERT_EQUAL( 0, undoCount() );
		helper()->trigger( Action::SampleLoopModeNext );
		CPPUNIT_ASSERT( mode() == Mode::Reverse );
		helper()->trigger( Action::SampleLoopModeNext );
		CPPUNIT_ASSERT( mode() == Mode::PingPong );
		helper()->trigger( Action::SampleLoopModeNext );
		CPPUNIT_ASSERT( mode() == Mode::PingPong );
		auto pCombo = pEditor->findChild<QComboBox*>( "SampleEditorLoopMode" );
		CPPUNIT_ASSERT( pCombo != nullptr );
		CPPUNIT_ASSERT_EQUAL( 2, pCombo->currentIndex() );
		helper()->trigger( Action::SampleLoopModePrevious );
		CPPUNIT_ASSERT( mode() == Mode::Reverse );
		// Merged like choices in the combo.
		CPPUNIT_ASSERT_EQUAL( 1, undoCount() );
		checkUndoRedo<Mode>( mode, Mode::Forward, Mode::Reverse, "mode" );
	} );
	___INFOLOG( "passed" );
}

void GuiShortcutsSampleEditorTest::testLength()
{
	___INFOLOG( "" );
	withEditor( []( SampleEditor* pEditor ) {
		auto rubberband = [=]() { return pEditor->getRubberband(); };
		CPPUNIT_ASSERT( !rubberband().bUse );
		const float fBefore = rubberband().fLengthInBeats;
		helper()->trigger( Action::SampleLengthDecrease );
		CPPUNIT_ASSERT( !rubberband().bUse );
		CPPUNIT_ASSERT_EQUAL( 0, undoCount() );

		helper()->trigger( Action::SampleLengthIncrease );
		CPPUNIT_ASSERT( rubberband().bUse );
		CPPUNIT_ASSERT_EQUAL( 1.0f / 64.0f, rubberband().fLengthInBeats );
		helper()->trigger( Action::SampleLengthIncrease );
		CPPUNIT_ASSERT_EQUAL( 1.0f / 32.0f, rubberband().fLengthInBeats );
		CPPUNIT_ASSERT_EQUAL( 1, undoCount() );
		auto length = [=]() { return pEditor->getRubberband().fLengthInBeats; };
		checkUndoRedo<float>( length, fBefore, 1.0f / 32.0f, "length" );

		// Stops at the longest length.
		for ( int ii = 0; ii < 40; ++ii ) {
			helper()->trigger( Action::SampleLengthIncrease );
		}
		CPPUNIT_ASSERT_EQUAL( 32.0f, rubberband().fLengthInBeats );
		for ( int ii = 0; ii < 40; ++ii ) {
			helper()->trigger( Action::SampleLengthDecrease );
		}
		CPPUNIT_ASSERT( !rubberband().bUse );
	} );
	___INFOLOG( "passed" );
}

void GuiShortcutsSampleEditorTest::testPitchAndCrispness()
{
	___INFOLOG( "" );
	withEditor( []( SampleEditor* pEditor ) {
		auto rubberband = [=]() { return pEditor->getRubberband(); };
		const auto before = rubberband();
		for ( const auto action :
			  { Action::SamplePitchCoarseIncrease,
				Action::SamplePitchFineIncrease,
				Action::SampleCrispnessIncrease,
				Action::SampleCrispnessDecrease } ) {
			helper()->trigger( action );
		}
		CPPUNIT_ASSERT_EQUAL( before.fSemitonesToShift,
							  rubberband().fSemitonesToShift );
		CPPUNIT_ASSERT_EQUAL( before.nCrispness, rubberband().nCrispness );
		CPPUNIT_ASSERT_EQUAL( 0, undoCount() );

		helper()->trigger( Action::SampleLengthIncrease );
		endUndoContext();
		// Enabled once the sample was updated.
		auto pPitch = pEditor->findChild<QWidget*>( "SampleEditorPitch" );
		CPPUNIT_ASSERT( pPitch != nullptr );
		helper()->waitUntil(
			[=]() { return pPitch->isEnabled(); }, "pitch not enabled"
		);
		const float fPitch = before.fSemitonesToShift;
		helper()->trigger( Action::SamplePitchCoarseIncrease );
		helper()->trigger( Action::SamplePitchCoarseIncrease );
		helper()->trigger( Action::SamplePitchFineDecrease );
		CPPUNIT_ASSERT_DOUBLES_EQUAL(
			fPitch + 1.99, rubberband().fSemitonesToShift, 1e-4
		);
		CPPUNIT_ASSERT_EQUAL( 2, undoCount() );
		auto pitch = [=]() {
			return std::round( pEditor->getRubberband().fSemitonesToShift *
							   100 );
		};
		checkUndoRedo<float>(
			pitch, std::round( fPitch * 100 ),
			std::round( ( fPitch + 1.99f ) * 100 ), "pitch"
		);
		helper()->waitUntil(
			[=]() { return pPitch->isEnabled(); }, "pitch not enabled"
		);
		helper()->trigger( Action::SamplePitchCoarseDecrease );
		CPPUNIT_ASSERT_DOUBLES_EQUAL(
			fPitch + 0.99, rubberband().fSemitonesToShift, 1e-4
		);
		endUndoContext();

		const int nCrispness = rubberband().nCrispness;
		helper()->trigger( Action::SampleCrispnessDecrease );
		CPPUNIT_ASSERT_EQUAL( nCrispness - 1, rubberband().nCrispness );
		auto crispness = [=]() { return pEditor->getRubberband().nCrispness; };
		checkUndoRedo<int>( crispness, nCrispness, nCrispness - 1, "crisp" );
		for ( int ii = 0; ii < 10; ++ii ) {
			helper()->trigger( Action::SampleCrispnessIncrease );
		}
		CPPUNIT_ASSERT_EQUAL( 4, rubberband().nCrispness );
		for ( int ii = 0; ii < 10; ++ii ) {
			helper()->trigger( Action::SampleCrispnessDecrease );
		}
		CPPUNIT_ASSERT_EQUAL( 0, rubberband().nCrispness );
	} );
	___INFOLOG( "passed" );
}

void GuiShortcutsSampleEditorTest::testRubberBandHidden()
{
	___INFOLOG( "" );
	withEditor( []( SampleEditor* pEditor ) {
		auto pSection =
			pEditor->findChild<QWidget*>( "SampleEditorRubberBand" );
		CPPUNIT_ASSERT( pSection != nullptr );
		helper()->trigger( Action::SampleLengthIncrease );
		endUndoContext();
		const int nUndo = undoCount();
		CPPUNIT_ASSERT_EQUAL( 1, nUndo );
		const auto before = pEditor->getRubberband();
		auto pPitch = pEditor->findChild<QWidget*>( "SampleEditorPitch" );
		helper()->waitUntil(
			[=]() { return pPitch->isEnabled(); }, "pitch not enabled"
		);

		pSection->hide();
		for ( const auto action :
			  { Action::SampleLengthIncrease, Action::SampleLengthDecrease,
				Action::SamplePitchCoarseIncrease,
				Action::SamplePitchFineIncrease,
				Action::SampleCrispnessDecrease } ) {
			helper()->trigger( action );
		}
		CPPUNIT_ASSERT_EQUAL( nUndo, undoCount() );
		CPPUNIT_ASSERT_EQUAL(
			before.fLengthInBeats, pEditor->getRubberband().fLengthInBeats
		);
		CPPUNIT_ASSERT_EQUAL(
			before.nCrispness, pEditor->getRubberband().nCrispness
		);
		CPPUNIT_ASSERT_EQUAL(
			before.fSemitonesToShift,
			pEditor->getRubberband().fSemitonesToShift
		);
	} );
	___INFOLOG( "passed" );
}

void GuiShortcutsSampleEditorTest::testCrispnessComboAppliesItsValue()
{
	___INFOLOG( "" );
	withEditor( []( SampleEditor* pEditor ) {
		auto pCombo =
			pEditor->findChild<QComboBox*>( "SampleEditorCrispness" );
		CPPUNIT_ASSERT( pCombo != nullptr );
		const int nNew = pEditor->getRubberband().nCrispness == 1 ? 2 : 1;
		// Like a choice by the user.
		pCombo->setCurrentIndex( nNew );
		emit pCombo->activated( nNew );
		helper()->waitForEvents();
		CPPUNIT_ASSERT_EQUAL( nNew, pEditor->getRubberband().nCrispness );
		CPPUNIT_ASSERT_EQUAL( 1, undoCount() );
	} );
	___INFOLOG( "passed" );
}

void GuiShortcutsSampleEditorTest::testToggleSecondEnvelopePoint()
{
	___INFOLOG( "" );
	withEditor( []( SampleEditor* pEditor ) {
		using Type = SampleEditor::EnvelopeType;
		const std::vector<EnvelopePoint> points{
			EnvelopePoint( 10, 20 ), EnvelopePoint( 30, 40 ),
			EnvelopePoint( 50, 60 )
		};
		for ( const auto& point : points ) {
			pEditor->editEnvelopePoint(
				point, Type::Velocity, Editor::Action::Add
			);
		}
		const auto envelope = pEditor->getVelocityEnvelope();
		CPPUNIT_ASSERT( envelope.size() >= 3 );
		const auto second = envelope[ 1 ];
		pEditor->editEnvelopePoint(
			second, Type::Velocity, Editor::Action::Toggle
		);
		const auto& after = pEditor->getVelocityEnvelope();
		CPPUNIT_ASSERT_EQUAL( envelope.size() - 1, after.size() );
		CPPUNIT_ASSERT(
			std::find( after.begin(), after.end(), second ) == after.end()
		);
	} );
	___INFOLOG( "passed" );
}

void GuiShortcutsSampleEditorTest::testEnvelopeTypeToggle()
{
	___INFOLOG( "" );
	withEditor( []( SampleEditor* pEditor ) {
		using Type = SampleEditor::EnvelopeType;
		auto pCombo = pEditor->findChild<QComboBox*>( "SampleEditorEnvelope" );
		CPPUNIT_ASSERT( pCombo != nullptr );
		CPPUNIT_ASSERT( pEditor->getEnvelopeType() == Type::Velocity );
		helper()->trigger( Action::SampleEnvelopeTypeToggle );
		CPPUNIT_ASSERT( pEditor->getEnvelopeType() == Type::Pan );
		CPPUNIT_ASSERT_EQUAL( 1, pCombo->currentIndex() );
		helper()->trigger( Action::SampleEnvelopeTypeToggle );
		CPPUNIT_ASSERT( pEditor->getEnvelopeType() == Type::Velocity );
		CPPUNIT_ASSERT_EQUAL( 0, pCombo->currentIndex() );
		// A view.
		CPPUNIT_ASSERT_EQUAL( 0, undoCount() );
	} );
	___INFOLOG( "passed" );
}

void GuiShortcutsSampleEditorTest::testApply()
{
	___INFOLOG( "" );
	const long long nStep = markerStep();
	withEditor( [=]( SampleEditor* pEditor ) {
		// Nothing to apply yet, also after a preview enabled the button.
		helper()->trigger( Action::SampleApply );
		helper()->trigger( Action::SamplePlay );
		helper()->trigger( Action::SamplePlay );
		CPPUNIT_ASSERT( !isPlaying( pEditor ) );
		helper()->trigger( Action::SampleApply );
		CPPUNIT_ASSERT_EQUAL( 0, undoCount() );

		helper()->trigger( Action::SampleStartMarkerRight );
		endUndoContext();
		CPPUNIT_ASSERT_EQUAL( 1, undoCount() );
		helper()->trigger( Action::SampleApply );
		helper()->waitUntil(
			[=]() {
				return layer()->getSample()->getLoops().nStartFrame == nStep;
			},
			"changes were not applied"
		);
		CPPUNIT_ASSERT_EQUAL( 2, undoCount() );

		// Clean again.
		helper()->trigger( Action::SampleApply );
		CPPUNIT_ASSERT_EQUAL( 2, undoCount() );
		CPPUNIT_ASSERT_EQUAL( nStep, pEditor->getLoopStartFrame() );
	} );
	___INFOLOG( "passed" );
}

void GuiShortcutsSampleEditorTest::testPlayLocksWidgets()
{
	___INFOLOG( "" );
	withEditor( []( SampleEditor* pEditor ) {
		using Playback = SampleEditor::Playback;
		const long long nStep = markerStep();
		// Something to apply.
		helper()->trigger( Action::SampleStartMarkerRight );
		endUndoContext();
		CPPUNIT_ASSERT_EQUAL( 1, undoCount() );

		const std::vector<std::pair<Action, Playback>> plays{
			{ Action::SamplePlay, Playback::Target },
			{ Action::SamplePlayOriginal, Playback::Original },
		};
		for ( const auto& [play, playback] : plays ) {
			CPPUNIT_ASSERT( !isPlaying( pEditor ) );
			helper()->trigger( play );
			CPPUNIT_ASSERT( pEditor->getPlayback() == playback );

			const auto loops = pEditor->getLoops();
			const auto rubberband = pEditor->getRubberband();
			for ( const auto action :
				  { Action::SampleStartMarkerRight,
					Action::SampleEndMarkerLeft,
					Action::SampleLoopCountIncrease,
					Action::SampleLoopModeNext,
					Action::SampleLengthIncrease,
					Action::SampleEnvelopeTypeToggle,
					Action::SampleApply } ) {
				helper()->trigger( action );
			}
			CPPUNIT_ASSERT_EQUAL( 1, undoCount() );
			CPPUNIT_ASSERT_EQUAL( nStep, pEditor->getLoopStartFrame() );
			CPPUNIT_ASSERT_EQUAL(
				loops.nEndFrame, pEditor->getLoopEndFrame()
			);
			CPPUNIT_ASSERT_EQUAL( loops.nCount, pEditor->getLoops().nCount );
			CPPUNIT_ASSERT_EQUAL(
				rubberband.bUse, pEditor->getRubberband().bUse
			);
			CPPUNIT_ASSERT(
				pEditor->getEnvelopeType() ==
				SampleEditor::EnvelopeType::Velocity
			);

			// Either play action stops the preview.
			helper()->trigger(
				play == Action::SamplePlay ? Action::SamplePlayOriginal
										   : Action::SamplePlay
			);
			CPPUNIT_ASSERT( !isPlaying( pEditor ) );
		}
		helper()->trigger( Action::SampleStartMarkerRight );
		CPPUNIT_ASSERT_EQUAL( 2 * nStep, pEditor->getLoopStartFrame() );
	} );
	___INFOLOG( "passed" );
}

namespace {
QDoubleSpinBox* spinBox( SampleEditor* pEditor, const QString& sName )
{
	auto pSpinBox = pEditor->findChild<QDoubleSpinBox*>( sName );
	CPPUNIT_ASSERT( pSpinBox != nullptr );
	return pSpinBox;
}

/** The markers and their spin boxes agree. */
void checkSpinBoxes( SampleEditor* pEditor, const std::string& sWhat )
{
	CPPUNIT_ASSERT_EQUAL_MESSAGE(
		sWhat + " start", pEditor->getLoopStartFrame(),
		static_cast<long long>(
			spinBox( pEditor, "SampleEditorStartFrame" )->value()
		)
	);
	CPPUNIT_ASSERT_EQUAL_MESSAGE(
		sWhat + " loop", pEditor->getLoopLoopFrame(),
		static_cast<long long>(
			spinBox( pEditor, "SampleEditorLoopFrame" )->value()
		)
	);
	CPPUNIT_ASSERT_EQUAL_MESSAGE(
		sWhat + " end", pEditor->getLoopEndFrame(),
		static_cast<long long>(
			spinBox( pEditor, "SampleEditorEndFrame" )->value()
		)
	);
}
}  // namespace

void GuiShortcutsSampleEditorTest::testPushedMarkersUpdateSpinBoxes()
{
	___INFOLOG( "" );
	withEditor( []( SampleEditor* pEditor ) {
		const long long nStep = markerStep();
		pEditor->setLoopStartFrame( 3 * nStep );
		CPPUNIT_ASSERT_EQUAL( 3 * nStep, pEditor->getLoopLoopFrame() );
		checkSpinBoxes( pEditor, "start pushes loop" );

		// Like a click on the arrow of the loop spin box.
		spinBox( pEditor, "SampleEditorLoopFrame" )->stepBy( 1 );
		CPPUNIT_ASSERT_EQUAL( 3 * nStep + 1, pEditor->getLoopLoopFrame() );
		CPPUNIT_ASSERT_EQUAL( 3 * nStep, pEditor->getLoopStartFrame() );

		pEditor->setLoopEndFrame( nStep );
		CPPUNIT_ASSERT_EQUAL( nStep, pEditor->getLoopStartFrame() );
		checkSpinBoxes( pEditor, "end pulls both" );
	} );
	___INFOLOG( "passed" );
}

void GuiShortcutsSampleEditorTest::testUndoRestoresPushedMarkers()
{
	___INFOLOG( "" );
	withEditor( []( SampleEditor* pEditor ) {
		const long long nStep = markerStep();
		const auto before = pEditor->getLoops();
		helper()->trigger( Action::SampleStartMarkerRight );
		CPPUNIT_ASSERT_EQUAL( nStep, pEditor->getLoopLoopFrame() );
		endUndoContext();

		helper()->getUndoStack()->undo();
		helper()->waitForEvents();
		CPPUNIT_ASSERT( pEditor->getLoops() == before );
		checkSpinBoxes( pEditor, "undo" );
		helper()->getUndoStack()->redo();
		helper()->waitForEvents();
		CPPUNIT_ASSERT_EQUAL( nStep, pEditor->getLoopStartFrame() );
		CPPUNIT_ASSERT_EQUAL( nStep, pEditor->getLoopLoopFrame() );
	} );
	___INFOLOG( "passed" );
}

void GuiShortcutsSampleEditorTest::testUndoDragRestoresPushedMarkers()
{
	___INFOLOG( "" );
	withEditor( []( SampleEditor* pEditor ) {
		pEditor->show();
		helper()->waitForEvents();
		auto pDisplay =
			pEditor->findChild<SampleWaveDisplay*>( "SampleEditorWaveLeft" );
		CPPUNIT_ASSERT( pDisplay != nullptr );
		pEditor->setLoopLoopFrame( markerStep() );
		const auto before = pEditor->getLoops();

		// Grab the start handle a few pixels right of the marker, so the
		// pressed frame differs from the marker's.
		const QPoint grab(
			SampleWaveDisplay::nHandleWidth / 2,
			SampleWaveDisplay::nHandleMargin +
				SampleWaveDisplay::nHandleSlope +
				SampleWaveDisplay::nHandleHeight / 2
		);
		const QPoint target( pDisplay->width() / 2, grab.y() );
		QTest::mousePress( pDisplay, Qt::LeftButton, Qt::NoModifier, grab );
		QMouseEvent move(
			QEvent::MouseMove, target, pDisplay->mapToGlobal( target ),
			Qt::NoButton, Qt::LeftButton, Qt::NoModifier
		);
		QApplication::sendEvent( pDisplay, &move );
		QTest::mouseRelease( pDisplay, Qt::LeftButton, Qt::NoModifier, target );
		helper()->waitForEvents();
		CPPUNIT_ASSERT( pEditor->getLoopStartFrame() > 0 );
		CPPUNIT_ASSERT_EQUAL(
			pEditor->getLoopStartFrame(), pEditor->getLoopLoopFrame()
		);
		endUndoContext();

		helper()->getUndoStack()->undo();
		helper()->waitForEvents();
		CPPUNIT_ASSERT( pEditor->getLoops() == before );
		checkSpinBoxes( pEditor, "undo drag" );
		pEditor->hide();
	} );
	___INFOLOG( "passed" );
}

void GuiShortcutsSampleEditorTest::testApplyDisabledAfterPreview()
{
	___INFOLOG( "" );
	withEditor( []( SampleEditor* pEditor ) {
		auto pApply =
			pEditor->findChild<QAbstractButton*>( "SampleEditorApply" );
		CPPUNIT_ASSERT( pApply != nullptr );
		CPPUNIT_ASSERT( !pApply->isEnabled() );
		helper()->trigger( Action::SamplePlay );
		helper()->trigger( Action::SamplePlay );
		CPPUNIT_ASSERT( !isPlaying( pEditor ) );
		CPPUNIT_ASSERT( !pApply->isEnabled() );

		// With a change, it is enabled again after a preview.
		helper()->trigger( Action::SampleStartMarkerRight );
		CPPUNIT_ASSERT( pApply->isEnabled() );
		helper()->trigger( Action::SamplePlay );
		CPPUNIT_ASSERT( !pApply->isEnabled() );
		helper()->trigger( Action::SamplePlay );
		CPPUNIT_ASSERT( pApply->isEnabled() );
	} );
	___INFOLOG( "passed" );
}
