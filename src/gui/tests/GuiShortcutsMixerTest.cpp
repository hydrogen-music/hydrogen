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

#include "GuiShortcutsMixerTest.h"

#include <core/AudioEngine/AudioEngine.h>
#include <core/Basics/Drumkit.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentComponent.h>
#include <core/Basics/InstrumentLayer.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Sample.h>
#include <core/Basics/Song.h>
#include <core/Helpers/Filesystem.h>
#include <core/Hydrogen.h>
#include <core/Logger.h>
#include <core/Preferences/Shortcuts.h>
#include <core/Sampler/Sampler.h>

#include "HydrogenApp.h"
#include "Mixer/Mixer.h"
#include "Mixer/MixerLine.h"
#include "PatternEditor/PatternEditorPanel.h"
#include "Widgets/Fader.h"
#include "Widgets/Rotary.h"

#include <QPushButton>
#include <QTest>
#include <QUndoStack>

using namespace H2Core;
using Action = Shortcuts::Action;

namespace {
GuiTestHelper* helper()
{
	return GuiTestHelper::get_instance();
}

std::shared_ptr<Instrument> instrument( int nInstrument )
{
	auto pInstrument = helper()
						   ->getHydrogen()
						   ->getSong()
						   ->getDrumkit()
						   ->getInstruments()
						   ->get( nInstrument );
	CPPUNIT_ASSERT( pInstrument != nullptr );
	return pInstrument;
}

Mixer* mixer()
{
	auto pMixer = helper()->getHydrogenApp()->getMixer();
	CPPUNIT_ASSERT( pMixer != nullptr );
	return pMixer;
}

MixerLine* mixerLine( int nInstrument )
{
	const auto pInstrument = instrument( nInstrument );
	// QObject is not the first base of MixerLine, so findChildren<MixerLine*>()
	// would return wrong addresses.
	for ( auto ppWidget : mixer()->findChildren<QWidget*>() ) {
		auto pLine = dynamic_cast<MixerLine*>( ppWidget );
		if ( pLine != nullptr && pLine->getInstrument() == pInstrument ) {
			return pLine;
		}
	}
	CPPUNIT_FAIL( "no strip of the instrument" );
	return nullptr;
}

/** Fader and Rotary have no Q_OBJECT macro. */
template <typename T>
T* widgetOf( MixerLine* pLine )
{
	for ( auto ppWidget : pLine->findChildren<QWidget*>() ) {
		if ( auto pWidget = dynamic_cast<T*>( ppWidget ) ) {
			return pWidget;
		}
	}
	CPPUNIT_FAIL( "widget not found" );
	return nullptr;
}

QPushButton* button( QWidget* pParent, const QString& sObjectName, int nIndex )
{
	const auto buttons = pParent->findChildren<QPushButton*>( sObjectName );
	CPPUNIT_ASSERT( nIndex < buttons.size() );
	return buttons[ nIndex ];
}

void showMixer()
{
	helper()->getHydrogenApp()->showMixer( true );
	helper()->waitForEvents();
}

void select( int nInstrument )
{
	helper()->getHydrogen()->setSelectedInstrumentNumber( nInstrument );
	helper()->waitForEvents();
}

/** Instrument of the kit with the longest sample and its length in ms. */
std::pair<int, double> longestSample()
{
	const auto pInstruments =
		helper()->getHydrogen()->getSong()->getDrumkit()->getInstruments();
	int nLongest = -1;
	double fLongestMs = 0;
	for ( int ii = 0; ii < pInstruments->size(); ++ii ) {
		for ( const auto& ppComponent :
			  *pInstruments->get( ii )->getComponents() ) {
			for ( const auto& ppLayer : ppComponent->getLayers() ) {
				if ( ppLayer == nullptr || ppLayer->getSample() == nullptr ||
					 ppLayer->getSample()->getSampleRate() <= 0 ) {
					continue;
				}
				const auto pSample = ppLayer->getSample();
				const double fMs = 1000.0 * pSample->getFrames() /
								   pSample->getSampleRate();
				if ( fMs > fLongestMs ) {
					fLongestMs = fMs;
					nLongest = ii;
				}
			}
		}
	}
	CPPUNIT_ASSERT( nLongest != -1 );
	return { nLongest, fLongestMs };
}

void endUndoContext()
{
	helper()->getHydrogenApp()->endUndoContext();
}
}  // namespace

void GuiShortcutsMixerTest::testMuteToggle()
{
	___INFOLOG( "" );
	select( 2 );
	CPPUNIT_ASSERT( !mixer()->isVisible() );
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::InstrumentMuteToggle );
	CPPUNIT_ASSERT( mixer()->isVisible() );
	CPPUNIT_ASSERT( instrument( 2 )->isMuted() );
	CPPUNIT_ASSERT(
		button( mixerLine( 2 ), "MixerMuteButton", 0 )->isChecked()
	);
	CPPUNIT_ASSERT( !instrument( 1 )->isMuted() );
	const auto pMuted = helper()->snapshotSong();

	helper()->trigger( Action::InstrumentMuteToggle );
	CPPUNIT_ASSERT( !instrument( 2 )->isMuted() );
	CPPUNIT_ASSERT(
		!button( mixerLine( 2 ), "MixerMuteButton", 0 )->isChecked()
	);
	endUndoContext();
	CPPUNIT_ASSERT_EQUAL( 2, helper()->getUndoStack()->count() );
	helper()->getUndoStack()->undo();
	helper()->waitForEvents();
	CPPUNIT_ASSERT( instrument( 2 )->isMuted() );
	helper()->getUndoStack()->redo();
	helper()->waitForEvents();
	helper()->checkUndoRedo( 2, pBefore, helper()->snapshotSong() );
	helper()->getUndoStack()->undo();
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pMuted, "after undoing the unmute"
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsMixerTest::testSoloToggle()
{
	___INFOLOG( "" );
	select( 1 );
	const auto pBefore = helper()->snapshotSong();

	helper()->trigger( Action::InstrumentSoloToggle );
	CPPUNIT_ASSERT( mixer()->isVisible() );
	CPPUNIT_ASSERT( instrument( 1 )->isSoloed() );
	CPPUNIT_ASSERT(
		button( mixerLine( 1 ), "MixerSoloButton", 0 )->isChecked()
	);
	endUndoContext();
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMixerTest::testMuteAndSoloClicksAreNotMerged()
{
	___INFOLOG( "" );
	showMixer();
	auto pLine = mixerLine( 1 );
	const auto pBefore = helper()->snapshotSong();

	for ( const auto& sButton : { "MixerMuteButton", "MixerSoloButton" } ) {
		QTest::mouseClick( button( pLine, sButton, 0 ), Qt::LeftButton );
		QTest::mouseClick( button( pLine, sButton, 0 ), Qt::LeftButton );
	}
	helper()->waitForEvents();
	CPPUNIT_ASSERT( !instrument( 1 )->isMuted() );
	CPPUNIT_ASSERT( !instrument( 1 )->isSoloed() );
	endUndoContext();
	helper()->checkUndoRedo( 4, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMixerTest::testSidebarMuteAndSoloAreUndoable()
{
	___INFOLOG( "" );
	auto pPanel = helper()->getHydrogenApp()->getPatternEditorPanel();
	const auto pBefore = helper()->snapshotSong();

	QTest::mouseClick(
		button( pPanel, "SidebarRowMuteButton", 1 ), Qt::LeftButton
	);
	helper()->waitForEvents();
	CPPUNIT_ASSERT( instrument( 1 )->isMuted() );
	QTest::mouseClick(
		button( pPanel, "SidebarRowSoloButton", 1 ), Qt::LeftButton
	);
	helper()->waitForEvents();
	CPPUNIT_ASSERT( instrument( 1 )->isSoloed() );
	endUndoContext();
	helper()->checkUndoRedo( 2, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMixerTest::testVolumeSteps()
{
	___INFOLOG( "" );
	select( 1 );
	// Strips are created once the mixer is shown.
	showMixer();
	const auto pBefore = helper()->snapshotSong();
	const float fInitial = instrument( 1 )->getVolume();
	auto pFader = widgetOf<Fader>( mixerLine( 1 ) );
	const float fStep = pFader->getKeyboardStep();
	CPPUNIT_ASSERT( fInitial + 2 * fStep <= 1.5 );

	helper()->trigger( Action::InstrumentVolumeIncrease );
	helper()->trigger( Action::InstrumentVolumeIncrease );
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		fInitial + 2 * fStep, instrument( 1 )->getVolume(), 1e-5
	);
	helper()->trigger( Action::InstrumentVolumeDecrease );
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		fInitial + fStep, instrument( 1 )->getVolume(), 1e-5
	);
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		instrument( 1 )->getVolume(), pFader->getValue(), 1e-5
	);
	// Other strips stay.
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		pBefore->getDrumkit()->getInstruments()->get( 0 )->getVolume(),
		instrument( 0 )->getVolume(), 1e-5
	);
	endUndoContext();
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMixerTest::testPanSteps()
{
	___INFOLOG( "" );
	select( 3 );
	showMixer();
	const auto pBefore = helper()->snapshotSong();
	const float fInitial = instrument( 3 )->getPan();
	auto pRotary = widgetOf<Rotary>( mixerLine( 3 ) );
	const float fStep = pRotary->getKeyboardStep();
	CPPUNIT_ASSERT( fInitial + 2 * fStep <= 1.0 );

	helper()->trigger( Action::InstrumentPanIncrease );
	helper()->trigger( Action::InstrumentPanIncrease );
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		fInitial + 2 * fStep, instrument( 3 )->getPan(), 1e-5
	);
	helper()->trigger( Action::InstrumentPanDecrease );
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		fInitial + fStep, instrument( 3 )->getPan(), 1e-5
	);
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		instrument( 3 )->getPan(), pRotary->getValue(), 1e-5
	);
	endUndoContext();
	helper()->checkUndoRedo( 1, pBefore, helper()->snapshotSong() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMixerTest::testPlayAndStopSample()
{
	___INFOLOG( "" );
	// Stopping must end the sample well before it ends by itself.
	const auto [ nInstrument, fLengthMs ] = longestSample();
	CPPUNIT_ASSERT( fLengthMs > 1000 );
	select( nInstrument );
	auto pSampler = helper()->getHydrogen()->getAudioEngine()->getSampler();
	const auto pInstrument = instrument( nInstrument );
	CPPUNIT_ASSERT( !pSampler->isInstrumentPlaying( pInstrument ) );

	helper()->trigger( Action::InstrumentPlaySample );
	CPPUNIT_ASSERT( mixer()->isVisible() );
	helper()->waitUntil(
		[=]() { return pSampler->isInstrumentPlaying( pInstrument ); },
		"sample was not played"
	);
	helper()->trigger( Action::StopAllSamples );
	helper()->waitUntil(
		[=]() { return !pSampler->isInstrumentPlaying( pInstrument ); },
		"sample was not stopped", static_cast<int>( fLengthMs / 4 )
	);
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	___INFOLOG( "passed" );
}

void GuiShortcutsMixerTest::testWithoutSelectedInstrument()
{
	___INFOLOG( "" );
	select( -1 );
	CPPUNIT_ASSERT_EQUAL(
		-1, helper()->getHydrogen()->getSelectedInstrumentNumber()
	);
	const auto pBefore = helper()->snapshotSong();

	for ( const auto action :
		  { Action::InstrumentMuteToggle, Action::InstrumentSoloToggle,
			Action::InstrumentVolumeIncrease, Action::InstrumentVolumeDecrease,
			Action::InstrumentPanIncrease, Action::InstrumentPanDecrease,
			Action::InstrumentPlaySample, Action::StopAllSamples } ) {
		helper()->trigger( action );
	}
	helper()->waitForEvents();
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	GuiTestHelper::assertSavedSongEqual(
		helper()->snapshotSong(), pBefore, "without selected instrument"
	);
	CPPUNIT_ASSERT_EQUAL(
		0, helper()
			   ->getHydrogen()
			   ->getAudioEngine()
			   ->getSampler()
			   ->getPlayingNotesNumber()
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsMixerTest::testStaleStripsAreNotUsed()
{
	___INFOLOG( "" );
	showMixer();
	CPPUNIT_ASSERT( mixer()->getMixerLine( 1 ) != nullptr );
	helper()->getHydrogenApp()->showMixer( false );
	helper()->waitForEvents();

	// While hidden, the strips are not updated for the new song.
	CPPUNIT_ASSERT( HydrogenApp::openFile(
		Filesystem::Artifact::Song,
		helper()->getHydrogen()->getSong()->getPath()
	) );
	helper()->waitForEvents();
	CPPUNIT_ASSERT( mixer()->getMixerLine( 1 ) == nullptr );
	CPPUNIT_ASSERT( mixer()->getMixerLine( -1 ) == nullptr );

	// Showing the mixer updates them.
	showMixer();
	CPPUNIT_ASSERT( mixer()->getMixerLine( 1 ) != nullptr );
	CPPUNIT_ASSERT(
		mixer()->getMixerLine( 1 )->getInstrument() == instrument( 1 )
	);
	___INFOLOG( "passed" );
}

void GuiShortcutsMixerTest::testHomeAndEndKeys()
{
	___INFOLOG( "" );
	showMixer();
	auto pFader = widgetOf<Fader>( mixerLine( 1 ) );
	pFader->setFocus();

	QTest::keyClick( pFader, Qt::Key_End );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 0.0, instrument( 1 )->getVolume(), 1e-5 );
	QTest::keyClick( pFader, Qt::Key_Home );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 1.5, instrument( 1 )->getVolume(), 1e-5 );

	auto pRotary = widgetOf<Rotary>( mixerLine( 1 ) );
	pRotary->setFocus();
	QTest::keyClick( pRotary, Qt::Key_End );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_DOUBLES_EQUAL( -1.0, instrument( 1 )->getPan(), 1e-5 );
	QTest::keyClick( pRotary, Qt::Key_Home );
	helper()->waitForEvents();
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 1.0, instrument( 1 )->getPan(), 1e-5 );
	___INFOLOG( "passed" );
}
