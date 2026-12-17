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


#include <core/AudioEngine/AudioEngine.h>
#include <core/AudioEngine/Transport.h>
#include <core/Basics/Drumkit.h>
#include <core/Basics/GridPoint.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentComponent.h>
#include <core/Basics/InstrumentLayer.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/PatternList.h>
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

	// In stacked mode, the pattern is added to the next patterns, unlike
	// SelectOnlyNextPattern.
	pHydrogen->setPatternMode( Song::PatternMode::Stacked );
	auto pPatterns = song()->getPatternList();
	pHydrogen->toggleNextPattern( 1 );
	auto pNextPatterns = pHydrogen->getAudioEngine()->getNextPatterns();
	CPPUNIT_ASSERT_EQUAL( 1, pNextPatterns->size() );
	helper()->expectInputs( { "2" } );
	helper()->trigger( Action::SelectNextPattern );
	helper()->waitUntil(
		[=]() { return pNextPatterns->size() == 2; },
		"pattern was not added to the next patterns"
	);
	CPPUNIT_ASSERT( pNextPatterns->index( pPatterns->get( 1 ) ) != -1 );
	CPPUNIT_ASSERT( pNextPatterns->index( pPatterns->get( 2 ) ) != -1 );
	pHydrogen->getAudioEngine()->clearNextPatterns();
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

void GuiShortcutsCommandsTest::testTimelineDeleteMarkerAndTag()
{
	___INFOLOG( "" );
	setUpSongColumns( 3 );
	CPPUNIT_ASSERT( controller()->addTempoMarker( 1, 140 ) );
	CPPUNIT_ASSERT( controller()->addTag( 2, "chorus" ) );
	// Beyond the end of the song.
	CPPUNIT_ASSERT( controller()->addTempoMarker( 10, 150 ) );
	helper()->waitForEvents();
	auto pTimeline = song()->getTimeline();
	CPPUNIT_ASSERT( pTimeline->hasColumnTempoMarker( 10 ) );

	helper()->expectInputs( { "10" } );
	helper()->trigger( Action::TimelineDeleteMarker );
	helper()->waitUntil(
		[=]() { return !pTimeline->hasColumnTempoMarker( 10 ); },
		"tempo marker beyond the song was not deleted"
	);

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

	helper()->expectInputs( { "4", "32" } );
	helper()->trigger( Action::StripPan );
	helper()->waitUntil(
		[=]() {
			return std::abs(
					   pInstrument->getPanWithRangeFrom0To1() -
					   32.0 / static_cast<float>( Midi::ParameterMaximum )
				   ) < 1e-4;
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

	// Another component and layer.
	auto pOld = instrument( 0 );
	auto pNew = std::make_shared<Instrument>( pOld );
	pNew->addComponent(
		std::make_shared<InstrumentComponent>( pNew->getComponent( 0 ) )
	);
	CPPUNIT_ASSERT( controller()->replaceInstrument( pNew, pOld ) );
	helper()->waitForEvents();
	auto pOther = instrument( 0 )->getComponent( 1 )->getLayer( 2 );
	CPPUNIT_ASSERT( pOther != nullptr );
	auto pFirst = instrument( 0 )->getComponent( 0 )->getLayer( 2 );
	const float fFirstGain = pFirst->getGain();
	const float fOtherLayerGain =
		instrument( 0 )->getComponent( 1 )->getLayer( 0 )->getGain();

	helper()->expectInputs( { "0", "1", "2", "32" } );
	helper()->trigger( Action::LayerGain );
	helper()->waitUntil(
		[=]() {
			return std::abs( pOther->getGain() - 5.0 * 32 / fMidiMax ) < 1e-4;
		},
		"gain of the layer of the other component was not set"
	);
	assertFloat( fFirstGain, pFirst->getGain(), "gain of component 0" );
	assertFloat(
		fOtherLayerGain,
		instrument( 0 )->getComponent( 1 )->getLayer( 0 )->getGain(),
		"gain of layer 0"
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

	// The last input of each list must be rejected by its dialog, all
	// others accepted. Checked at the dialog, since the core ignores most of
	// these values as well.
	QStringList wrongResults;
	int nAnswered = 0;
	auto expectLastRejected = [&]( const QStringList& inputs ) {
		for ( int ii = 0; ii < inputs.size(); ++ii ) {
			const auto expected = ii == inputs.size() - 1 ? QDialog::Rejected
														  : QDialog::Accepted;
			const QString sInput = inputs[ ii ];
			helper()->getDialogs()->expectDialog<InputCaptureDialog>(
				[&, expected, sInput]( InputCaptureDialog* pDialog ) {
					auto pLineEdit = pDialog->findChild<QLineEdit*>();
					QTest::keyClicks( pLineEdit, sInput );
					QTest::keyClick( pDialog, Qt::Key_Return );
					++nAnswered;
					if ( pDialog->result() != expected ) {
						wrongResults << sInput;
					}
					return pDialog->result();
				}
			);
		}
	};
	int nExpected = 0;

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
		expectLastRejected( { sInput } );
		++nExpected;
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
		expectLastRejected( inputList );
		nExpected += inputList.size();
		helper()->trigger( action );
	}
	// Component and layer out of range.
	expectLastRejected( { "0", "1" } );
	helper()->trigger( Action::LayerGain );
	expectLastRejected( { "0", "0", "1000" } );
	helper()->trigger( Action::LayerGain );
	nExpected += 5;
	CPPUNIT_ASSERT_EQUAL( nExpected, nAnswered );
	CPPUNIT_ASSERT_MESSAGE(
		QString( "wrong dialog results for [%1]" )
			.arg( wrongResults.join( ", " ) )
			.toStdString(),
		wrongResults.isEmpty()
	);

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

	// Canceling the first input does not ask for the second one.
	helper()->getDialogs()->expectDialog<InputCaptureDialog>(
		[]( InputCaptureDialog* pDialog ) {
			QTest::keyClick( pDialog, Qt::Key_Escape );
			return pDialog->result();
		}
	);
	helper()->expectInputs( { "100" } );
	helper()->trigger( Action::StripVolume );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL( 1, helper()->getDialogs()->getPendingExpectations() );
	helper()->getDialogs()->reset();

	RoundTripAssertions::assertSongEqual( helper()->snapshotSong(), pBefore );
	___INFOLOG( "passed" );
}
