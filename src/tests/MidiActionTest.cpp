/*
 * Hydrogen
 * Copyright(c) 2008-2026 The hydrogen development team [hydrogen-devel@lists.sourceforge.net]
 *
 * http://www.hydrogen-music.org
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY, without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see https://www.gnu.org/licenses
 *
 */

#include "MidiActionTest.h"

#include "TestHelper.h"
#include "core/Midi/Midi.h"

#include <chrono>
#include <thread>

#include <core/AudioEngine/AudioEngine.h>
#include <core/AudioEngine/Transport.h>
#include <core/Basics/Drumkit.h>
#include <core/Basics/Event.h>
#include <core/Basics/GridPoint.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentComponent.h>
#include <core/Basics/InstrumentLayer.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Note.h>
#include <core/Basics/Pattern.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Playlist.h>
#include <core/Basics/Song.h>
#include <core/CoreActionController.h>
#include <core/EventQueue.h>
#include <core/Helpers/TimeHelper.h>
#include <core/Helpers/Wine.h>
#include <core/Hydrogen.h>
#include <core/IO/LoopBackMidiDriver.h>
#include <core/IO/SoftwareDriver.h>
#include <core/LocalEngineAccess.h>
#include <core/Midi/MidiActionManager.h>
#include <core/Midi/MidiEventMap.h>
#include <core/Midi/MidiMessage.h>

using namespace H2Core;

void MidiActionTest::setUp()
{
	auto pPref = pTestPreferences();
	pPref->m_midiActionChannel = Midi::ChannelAll;

	pTestHydrogen()->getCoreActionController()->activateSongMode( true );
	pTestHydrogen()->getCoreActionController()->activateTimeline( false );
}

void MidiActionTest::tearDown()
{
	pTestPreferences()->getMidiEventMap()->reset();
}

void MidiActionTest::testBeatCounterAction()
{
	___INFOLOG( "" );
	// The taps must arrive on a millisecond grid. Wine's sleeps are not
	// accurate enough for that.
	if ( H2Core::runsUnderWine() ) {
		___WARNINGLOG( "Running in Wine. Unit test not applicable." );
		___INFOLOG( "skipped" );
		return;
	}

	auto pTestHelper = TestHelper::get_instance();
	auto pHydrogen = pTestHydrogen();
	auto pTimeHelper = pHydrogen->getTimeHelper();
	auto pAudioEngine = pHydrogen->getAudioEngine();
	auto pPref = pTestPreferences();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto beatCounterPara = Midi::parameterFromInt( 0 );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, beatCounterPara,
		std::make_shared<MidiAction>( MidiAction::Type::BeatCounter ),
		Event::Trigger::Suppress,
		pTestHydrogen() );
	pPref->m_bpmTap = Preferences::BpmTap::BeatCounter;
	pPref->m_beatCounter = Preferences::BeatCounter::Tap;
	pPref->m_nBeatCounterDriftCompensation = 0;
	pHydrogen->setBeatCounterTotalBeats( 8 );
	pHydrogen->setBeatCounterBeatLength( 1 );
	pHydrogen->updateBeatCounterSettings();

	// Since we do not have a proper audio driver here picking up the new BPM
	// during the next process cycle, we just check whether the next value did
	// change.
	pAudioEngine->lock( RIGHT_HERE );
	const auto fOldBpm = pAudioEngine->getNextBpm();
	pAudioEngine->unlock();

	const float fTargetBpm = 338.4;
	const float fIntervalMs = 60000.0 / fTargetBpm;
	const auto interval =
		std::chrono::duration<float, std::milli>{ fIntervalMs };
	CPPUNIT_ASSERT( fTargetBpm < MAX_BPM );

	___DEBUGLOG( QString( "interval: %1" ).arg( fIntervalMs ) );

	const auto beatCounterMessage = MidiMessage(
		MidiMessage::Type::ControlChange, beatCounterPara,
		Midi::ParameterMinimum, Midi::ChannelDefault
	);

	// Tap on an absolute grid - like a steady hand - so neither the time
	// spent sending nor a late wake-up shifts the following taps.
	const auto start = Clock::now();
	for ( int nnMessage = 1; nnMessage <= 8; ++nnMessage ) {
		pTimeHelper->sleepUntil(
			start +
			std::chrono::duration_cast<Clock::duration>( nnMessage * interval )
		);
		sendMessage( beatCounterMessage );
	}

	// Wait for the audio engine to adopt the new tempo.
	TestHelper::waitForAudioDriver();

	pAudioEngine->lock( RIGHT_HERE );
	const auto fNewBpm = pAudioEngine->getNextBpm();
	pAudioEngine->unlock();

	// Taps are placed on a fixed grid with sub-millisecond accuracy.
	const float fTolerance = 0.25;
	___INFOLOG( QString( "[%1] -> [%2] target [%3 +/- %4]" )
					.arg( fOldBpm )
					.arg( fNewBpm )
					.arg( fTargetBpm )
					.arg( fTolerance ) );
	CPPUNIT_ASSERT( fNewBpm != fOldBpm );
	if ( !pTestHelper->isAppveyor() ) {
		CPPUNIT_ASSERT( std::abs( fTargetBpm - fNewBpm ) < fTolerance );
	}

	___INFOLOG( "done" );
}

void MidiActionTest::testBpmCcRelativeAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pAudioEngine = pHydrogen->getAudioEngine();
	auto pPlayhead = pAudioEngine->getPlayhead();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	auto pDriver = std::dynamic_pointer_cast<SoftwareDriver>(
		pAudioEngine->getAudioDriver()
	);
	CPPUNIT_ASSERT( pDriver != nullptr );

	const auto parameter = Midi::parameterFromInt( 1 );
	const float fFactor = 3.0;
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::BpmCcRelative );
	pAction->setFactor( fFactor );

	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	pAudioEngine->lock( RIGHT_HERE );
	const auto fOldBpm = 120;
	pAudioEngine->setNextBpm( fOldBpm );
	pAudioEngine->unlock();

	// Wait for the audio engine to pick up the new tempo.
	TestHelper::waitForAudioDriver();
	CPPUNIT_ASSERT( pPlayhead->getBpm() == fOldBpm );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );

	TestHelper::waitForAudioDriver();

	pAudioEngine->lock( RIGHT_HERE );
	const auto fNewBpm = pPlayhead->getBpm();
	pAudioEngine->unlock();

	___INFOLOG( QString( "[%1] -> [%2]" ).arg( fOldBpm ).arg( fNewBpm ) );
	CPPUNIT_ASSERT( fNewBpm == fOldBpm - fFactor );

	___INFOLOG( "done" );
}

void MidiActionTest::testBpmDecreaseAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pAudioEngine = pHydrogen->getAudioEngine();
	auto pPlayhead = pAudioEngine->getPlayhead();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	auto pDriver = std::dynamic_pointer_cast<SoftwareDriver>(
		pAudioEngine->getAudioDriver()
	);
	CPPUNIT_ASSERT( pDriver != nullptr );

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nValue = 1;
	const float fFactor = 5;
	auto pAction = std::make_shared<MidiAction>( MidiAction::Type::BpmDecr );
	pAction->setValue( nValue );
	pAction->setFactor( fFactor );

	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	pAudioEngine->lock( RIGHT_HERE );
	const auto fOldBpm = 130;
	pAudioEngine->setNextBpm( fOldBpm );
	pAudioEngine->unlock();

	// Wait for the audio engine to pick up the new tempo.
	TestHelper::waitForAudioDriver();
	CPPUNIT_ASSERT( pPlayhead->getBpm() == fOldBpm );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );

	TestHelper::waitForAudioDriver();

	pAudioEngine->lock( RIGHT_HERE );
	const auto fNewBpm = pAudioEngine->getNextBpm();
	pAudioEngine->unlock();

	___INFOLOG( QString( "[%1] -> [%2]" ).arg( fOldBpm ).arg( fNewBpm ) );
	CPPUNIT_ASSERT( fNewBpm == fOldBpm - fFactor );

	___INFOLOG( "done" );
}

void MidiActionTest::testBpmFineCcRelativeAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pAudioEngine = pHydrogen->getAudioEngine();
	auto pPlayhead = pAudioEngine->getPlayhead();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	auto pDriver = std::dynamic_pointer_cast<SoftwareDriver>(
		pAudioEngine->getAudioDriver()
	);
	CPPUNIT_ASSERT( pDriver != nullptr );

	const auto parameter = Midi::parameterFromInt( 1 );
	const float fFactor = 2.0;
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::BpmFineCcRelative );
	pAction->setFactor( fFactor );

	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	pAudioEngine->lock( RIGHT_HERE );
	const auto fOldBpm = 140;
	pAudioEngine->setNextBpm( fOldBpm );
	pAudioEngine->unlock();

	// Wait for the audio engine to pick up the new tempo.
	TestHelper::waitForAudioDriver();
	CPPUNIT_ASSERT( pPlayhead->getBpm() == fOldBpm );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );

	TestHelper::waitForAudioDriver();

	pAudioEngine->lock( RIGHT_HERE );
	const auto fNewBpm = pPlayhead->getBpm();
	pAudioEngine->unlock();

	___INFOLOG( QString( "[%1] -> [%2]" ).arg( fOldBpm ).arg( fNewBpm ) );
	CPPUNIT_ASSERT( std::abs( fNewBpm - ( fOldBpm - 0.01 * fFactor ) ) < 0.01 );

	___INFOLOG( "done" );
}

void MidiActionTest::testBpmIncreaseAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pAudioEngine = pHydrogen->getAudioEngine();
	auto pPlayhead = pAudioEngine->getPlayhead();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	auto pDriver = std::dynamic_pointer_cast<SoftwareDriver>(
		pAudioEngine->getAudioDriver()
	);
	CPPUNIT_ASSERT( pDriver != nullptr );

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nValue = 1;
	const float fFactor = 7.0;
	auto pAction = std::make_shared<MidiAction>( MidiAction::Type::BpmIncr );
	pAction->setValue( nValue );
	pAction->setFactor( fFactor );

	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	pAudioEngine->lock( RIGHT_HERE );
	const auto fOldBpm = 150;
	pAudioEngine->setNextBpm( fOldBpm );
	pAudioEngine->unlock();

	// Wait for the audio engine to pick up the new tempo.
	TestHelper::waitForAudioDriver();
	CPPUNIT_ASSERT( pPlayhead->getBpm() == fOldBpm );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );

	TestHelper::waitForAudioDriver();

	pAudioEngine->lock( RIGHT_HERE );
	const auto fNewBpm = pPlayhead->getBpm();
	pAudioEngine->unlock();

	___INFOLOG( QString( "[%1] -> [%2]" ).arg( fOldBpm ).arg( fNewBpm ) );
	CPPUNIT_ASSERT( fNewBpm == fOldBpm + fFactor );

	___INFOLOG( "done" );
}

void MidiActionTest::testClearPatternAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter,
		std::make_shared<MidiAction>( MidiAction::Type::ClearPattern ),
		Event::Trigger::Suppress,
		pTestHydrogen() );

	const int nPatternNumber = pHydrogen->getSelectedPatternNumber();
	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );

	// We first add note and then ensure it is gone after triggering the action.
	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	auto pPattern = pSong->getPatternList()->get( nPatternNumber );
	CPPUNIT_ASSERT( pPattern != nullptr );

	pPattern->insertNote( std::make_shared<Note>( nullptr, 0 ) );
	CPPUNIT_ASSERT( pPattern->getNotes()->size() == 1 );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pPattern->getNotes()->size() == 0 );

	// Check robustness against having no pattern selected (should not happen).
	pHydrogen->setSelectedPatternNumber(
		-1, true /* bNeedsLock */, Event::Trigger::Suppress
	);
	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	pHydrogen->setSelectedPatternNumber(
		nPatternNumber, true /* bNeedsLock */, Event::Trigger::Suppress
	);

	___INFOLOG( "done" );
}

void MidiActionTest::testClearSelectedInstrumentAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	const auto parameterClearPattern = Midi::parameterFromInt( 2 );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter,
		std::make_shared<MidiAction>( MidiAction::Type::ClearSelectedInstrument
		),
		Event::Trigger::Suppress,
		pTestHydrogen() );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameterClearPattern,
		std::make_shared<MidiAction>( MidiAction::Type::ClearPattern ),
		Event::Trigger::Suppress,
		pTestHydrogen() );

	// We reset the whole pattern to have a clean canvas.
	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameterClearPattern,
		Midi::ParameterMinimum, Midi::ChannelDefault
	) );

	// We first add note and then ensure it is gone after triggering the action.
	const int nPatternNumber = pHydrogen->getSelectedPatternNumber();
	const int nSelectedInstrument = pHydrogen->getSelectedInstrumentNumber();
	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	auto pInstrument =
		pSong->getDrumkit()->getInstruments()->get( nSelectedInstrument );
	CPPUNIT_ASSERT( pInstrument != nullptr );
	auto pAnotherInstrument =
		pSong->getDrumkit()->getInstruments()->get( nSelectedInstrument + 1 );
	CPPUNIT_ASSERT( pAnotherInstrument != nullptr );
	CPPUNIT_ASSERT( pAnotherInstrument != pInstrument );

	auto pPattern = pSong->getPatternList()->get( nPatternNumber );
	CPPUNIT_ASSERT( pPattern != nullptr );
	CPPUNIT_ASSERT( pPattern->getNotes()->size() == 0 );

	pPattern->insertNote( std::make_shared<Note>( pInstrument, 0 ) );
	pPattern->insertNote( std::make_shared<Note>( pAnotherInstrument, 0 ) );
	CPPUNIT_ASSERT( pPattern->getNotes()->size() == 2 );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pPattern->getNotes()->size() == 1 );

	// Check robustness against having no pattern selected (should not happen).
	pHydrogen->setSelectedInstrumentNumber( -1, Event::Trigger::Suppress );
	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	pHydrogen->setSelectedInstrumentNumber(
		nSelectedInstrument, Event::Trigger::Suppress
	);

	___INFOLOG( "done" );
}

void MidiActionTest::testHumanizationSwingAbsoluteAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nValue = 100;
	auto pAction = std::make_shared<MidiAction>(
		MidiAction::Type::HumanizationSwingAbsolute
	);
	pAction->setValue( nValue );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );

	const float fOldValue = pSong->getSwingFactor();

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter,
		Midi::parameterFromInt( nValue ), Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pSong->getSwingFactor() != fOldValue );

	___INFOLOG( QString( "new value: [%1], ref: [%2]" )
					.arg( pSong->getSwingFactor() )
					.arg( static_cast<float>( nValue / 127.0 ) ) );
	CPPUNIT_ASSERT(
		std::abs(
			pSong->getSwingFactor() - ( static_cast<float>( nValue ) / 127.0 )
		) < 0.01
	);
	pSong->setSwingFactor( fOldValue );

	___INFOLOG( "done" );
}

void MidiActionTest::testHumanizationSwingRelativeAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nValue = 1;
	auto pAction = std::make_shared<MidiAction>(
		MidiAction::Type::HumanizationSwingRelative
	);
	pAction->setValue( nValue );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );

	const float fOldValue = pSong->getSwingFactor();
	const float fNewValue = 0.42;
	pSong->setSwingFactor( fNewValue );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter,
		Midi::parameterFromInt( nValue ), Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pSong->getSwingFactor() != fNewValue );
	___INFOLOG( QString( "new value: [%1], ref: [%2]" )
					.arg( pSong->getSwingFactor() )
					.arg( fNewValue + 0.05 ) );
	CPPUNIT_ASSERT(
		std::abs( pSong->getSwingFactor() - ( fNewValue + 0.05 ) ) < 0.01
	);
	pSong->setSwingFactor( fOldValue );

	___INFOLOG( "done" );
}

void MidiActionTest::testHumanizationTimingAbsoluteAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nValue = 100;
	auto pAction = std::make_shared<MidiAction>(
		MidiAction::Type::HumanizationTimingAbsolute
	);
	pAction->setValue( nValue );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );

	const float fOldValue = pSong->getHumanizeTimeValue();

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter,
		Midi::parameterFromInt( nValue ), Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pSong->getHumanizeTimeValue() != fOldValue );

	___INFOLOG( QString( "new value: [%1], ref: [%2]" )
					.arg( pSong->getHumanizeTimeValue() )
					.arg( static_cast<float>( nValue / 127.0 ) ) );
	CPPUNIT_ASSERT(
		std::abs(
			pSong->getHumanizeTimeValue() -
			( static_cast<float>( nValue ) / 127.0 )
		) < 0.01
	);
	pSong->setHumanizeTimeValue( fOldValue );

	___INFOLOG( "done" );
}

void MidiActionTest::testHumanizationTimingRelativeAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nValue = 1;
	auto pAction = std::make_shared<MidiAction>(
		MidiAction::Type::HumanizationTimingRelative
	);
	pAction->setValue( nValue );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );

	const float fOldValue = pSong->getHumanizeTimeValue();
	const float fNewValue = 0.42;
	pSong->setHumanizeTimeValue( fNewValue );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter,
		Midi::parameterFromInt( nValue ), Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pSong->getHumanizeTimeValue() != fNewValue );
	___INFOLOG( QString( "new value: [%1], ref: [%2]" )
					.arg( pSong->getHumanizeTimeValue() )
					.arg( fNewValue + 0.05 ) );
	CPPUNIT_ASSERT(
		std::abs( pSong->getHumanizeTimeValue() - ( fNewValue + 0.05 ) ) < 0.01
	);
	pSong->setHumanizeTimeValue( fOldValue );

	___INFOLOG( "done" );
}

void MidiActionTest::testHumanizationVelocityAbsoluteAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nValue = 100;
	auto pAction = std::make_shared<MidiAction>(
		MidiAction::Type::HumanizationVelocityAbsolute
	);
	pAction->setValue( nValue );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );

	const float fOldValue = pSong->getHumanizeVelocityValue();

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter,
		Midi::parameterFromInt( nValue ), Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pSong->getHumanizeVelocityValue() != fOldValue );

	___INFOLOG( QString( "new value: [%1], ref: [%2]" )
					.arg( pSong->getHumanizeVelocityValue() )
					.arg( static_cast<float>( nValue / 127.0 ) ) );
	CPPUNIT_ASSERT(
		std::abs(
			pSong->getHumanizeVelocityValue() -
			( static_cast<float>( nValue ) / 127.0 )
		) < 0.01
	);
	pSong->setHumanizeVelocityValue( fOldValue );

	___INFOLOG( "done" );
}

void MidiActionTest::testHumanizationVelocityRelativeAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nValue = 1;
	auto pAction = std::make_shared<MidiAction>(
		MidiAction::Type::HumanizationVelocityRelative
	);
	pAction->setValue( nValue );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );

	const float fOldValue = pSong->getHumanizeVelocityValue();
	const float fNewValue = 0.42;
	pSong->setHumanizeVelocityValue( fNewValue );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter,
		Midi::parameterFromInt( nValue ), Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pSong->getHumanizeVelocityValue() != fNewValue );
	___INFOLOG( QString( "new value: [%1], ref: [%2]" )
					.arg( pSong->getHumanizeVelocityValue() )
					.arg( fNewValue + 0.05 ) );
	CPPUNIT_ASSERT(
		std::abs( pSong->getHumanizeVelocityValue() - ( fNewValue + 0.05 ) ) <
		0.01
	);
	pSong->setHumanizeVelocityValue( fOldValue );

	___INFOLOG( "done" );
}

void MidiActionTest::testFilterCutoffLevelAbsoluteAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nCutoffValue = 101;
	const int nInstrumentNumber = 3;
	auto pAction = std::make_shared<MidiAction>(
		MidiAction::Type::FilterCutoffLevelAbsolute
	);
	pAction->setValue( nCutoffValue );
	pAction->setInstrument( nInstrumentNumber );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	auto pInstrument =
		pSong->getDrumkit()->getInstruments()->get( nInstrumentNumber );
	CPPUNIT_ASSERT( pInstrument != nullptr );

	const float fOldValue = 0.92;
	pInstrument->setFilterCutoff( fOldValue );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter,
		Midi::parameterFromInt( nCutoffValue ), Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pInstrument->getFilterCutoff() != fOldValue );

	___INFOLOG( QString( "new value: [%1], ref: [%2]" )
					.arg( pInstrument->getFilterCutoff() )
					.arg( static_cast<float>( nCutoffValue ) / 127.0 ) );
	CPPUNIT_ASSERT(
		std::abs(
			pInstrument->getFilterCutoff() -
			( static_cast<float>( nCutoffValue ) / 127.0 )
		) <= 0.01
	);
	pInstrument->setFilterCutoff( fOldValue );

	___INFOLOG( "done" );
}

void MidiActionTest::testGainLevelAbsoluteAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nGainValue = 101;
	const int nInstrumentNumber = 3;
	const int nComponentId = 0;
	const int nLayerId = 0;
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::GainLevelAbsolute );
	pAction->setValue( nGainValue );
	pAction->setInstrument( nInstrumentNumber );
	pAction->setComponent( nComponentId );
	pAction->setLayer( nLayerId );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	auto pInstrument =
		pSong->getDrumkit()->getInstruments()->get( nInstrumentNumber );
	CPPUNIT_ASSERT( pInstrument != nullptr );
	auto pComponent = pInstrument->getComponent( nComponentId );
	CPPUNIT_ASSERT( pComponent != nullptr );
	auto pLayer = pComponent->getLayer( nLayerId );
	CPPUNIT_ASSERT( pLayer != nullptr );

	const float fOldValue = 0.92;
	pLayer->setGain( fOldValue );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter,
		Midi::parameterFromInt( nGainValue ), Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pLayer->getGain() != fOldValue );

	___INFOLOG( QString( "new value: [%1], ref: [%2]" )
					.arg( pLayer->getGain() )
					.arg( 5.0 * static_cast<float>( nGainValue ) / 127.0 ) );
	CPPUNIT_ASSERT(
		std::abs(
			pLayer->getGain() -
			5.0 * ( static_cast<float>( nGainValue ) / 127.0 )
		) <= 0.01
	);
	pLayer->setGain( fOldValue );

	___INFOLOG( "done" );
}

void MidiActionTest::testInstrumentPitchAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nPitchValue = 101;
	const int nInstrumentNumber = 3;
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::InstrumentPitch );
	pAction->setValue( nPitchValue );
	pAction->setInstrument( nInstrumentNumber );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	auto pInstrument =
		pSong->getDrumkit()->getInstruments()->get( nInstrumentNumber );
	CPPUNIT_ASSERT( pInstrument != nullptr );

	const float fOldValue = 0.92;
	pInstrument->setPitchOffset( fOldValue );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter,
		Midi::parameterFromInt( nPitchValue ), Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pInstrument->getPitchOffset() != fOldValue );
	const float fRef =
		( Instrument::fPitchOffsetMaximum - Instrument::fPitchOffsetMinimum ) *
			( static_cast<float>( nPitchValue ) / 127.0 ) +
		Instrument::fPitchOffsetMinimum;
	___INFOLOG( QString( "new value: [%1], ref: [%2]" )
					.arg( pInstrument->getPitchOffset() )
					.arg( fRef ) );
	CPPUNIT_ASSERT( std::abs( pInstrument->getPitchOffset() - fRef ) <= 0.01 );
	pInstrument->setPitchOffset( fOldValue );

	___INFOLOG( "done" );
}

void MidiActionTest::testLoadNextDrumkitAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::LoadNextDrumkit );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	auto pOldDrumkit = pSong->getDrumkit();
	CPPUNIT_ASSERT( pOldDrumkit != nullptr );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	auto pNewDrumkit = pSong->getDrumkit();
	CPPUNIT_ASSERT( pNewDrumkit != nullptr );
	CPPUNIT_ASSERT( pNewDrumkit != pOldDrumkit );

	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->setDrumkit( pOldDrumkit ) );

	___INFOLOG( "done" );
}

void MidiActionTest::testLoadPrevDrumkitAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::LoadPrevDrumkit );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	auto pOldDrumkit = pSong->getDrumkit();
	CPPUNIT_ASSERT( pOldDrumkit != nullptr );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	auto pNewDrumkit = pSong->getDrumkit();
	CPPUNIT_ASSERT( pNewDrumkit != nullptr );
	CPPUNIT_ASSERT( pNewDrumkit != pOldDrumkit );

	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->setDrumkit( pOldDrumkit ) );

	___INFOLOG( "done" );
}

void MidiActionTest::testLoadNextDrumkitActionNoSong()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pOldSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pOldSong != nullptr );

	// MidiInput drops all incoming messages as long as no song is set.
	// The IPC action path used by an attached editor has no such upstream
	// guard and the action itself has to bail out cleanly.
	pHydrogen->setSong( nullptr );

	LocalEngineAccess access( pHydrogen );
	CPPUNIT_ASSERT( ! access.handleMidiAction(
		std::make_shared<MidiAction>( MidiAction::Type::LoadNextDrumkit ) ) );

	CPPUNIT_ASSERT( pHydrogen->getSong() == nullptr );

	pHydrogen->setSong( pOldSong );

	___INFOLOG( "done" );
}

void MidiActionTest::testLoadPrevDrumkitActionNoSong()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pOldSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pOldSong != nullptr );

	// MidiInput drops all incoming messages as long as no song is set.
	// The IPC action path used by an attached editor has no such upstream
	// guard and the action itself has to bail out cleanly.
	pHydrogen->setSong( nullptr );

	LocalEngineAccess access( pHydrogen );
	CPPUNIT_ASSERT( ! access.handleMidiAction(
		std::make_shared<MidiAction>( MidiAction::Type::LoadPrevDrumkit ) ) );

	CPPUNIT_ASSERT( pHydrogen->getSong() == nullptr );

	pHydrogen->setSong( pOldSong );

	___INFOLOG( "done" );
}

void MidiActionTest::testMasterVolumeAbsoluteAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	const auto volumeValue = Midi::parameterFromInt( 102 );
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::MasterVolumeAbsolute );
	pAction->setValue( static_cast<int>( volumeValue ) );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );

	const float fOldValue = 0.92;
	pSong->setVolume( fOldValue );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, volumeValue,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pSong->getVolume() != fOldValue );

	const float fRef = 1.5 * static_cast<float>( volumeValue ) / 127.0;
	___INFOLOG( QString( "new value: [%1], ref: [%2]" )
					.arg( pSong->getVolume() )
					.arg( fRef ) );
	CPPUNIT_ASSERT( std::abs( pSong->getVolume() - fRef ) <= 0.01 );
	pSong->setVolume( fOldValue );

	___INFOLOG( "done" );
}

void MidiActionTest::testMasterVolumeRelativeAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	const auto volumeValue = Midi::parameterFromInt( 1 );
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::MasterVolumeRelative );
	pAction->setValue( static_cast<int>( volumeValue ) );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );

	const float fOldValue = 0.92;
	pSong->setVolume( fOldValue );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, volumeValue,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pSong->getVolume() != fOldValue );

	const float fRef = fOldValue + 0.05;
	___INFOLOG( QString( "new value: [%1], ref: [%2]" )
					.arg( pSong->getVolume() )
					.arg( fRef ) );
	CPPUNIT_ASSERT( std::abs( pSong->getVolume() - fRef ) <= 0.01 );
	pSong->setVolume( fOldValue );

	___INFOLOG( "done" );
}

void MidiActionTest::testMasterVolumeRelativeActionStaysInRange()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	// The value of the message decides: 1 increases the volume, all others
	// decrease it.
	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction = std::make_shared<MidiAction>(
		MidiAction::Type::MasterVolumeRelative
	);
	pAction->setValue( 1 );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen()
	);

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	const float fOldValue = pSong->getVolume();

	// Range of the master fader.
	const float fMax = 1.5;
	const std::vector<std::tuple<float, int, float>> cases{
		{ fMax, 1, fMax },
		{ fMax - 0.01, 1, fMax },
		{ 0, 2, 0 },
		{ 0.01, 2, 0 },
	};
	for ( const auto& [fStart, nValue, fExpected] : cases ) {
		pSong->setVolume( fStart );
		sendMessage( MidiMessage(
			MidiMessage::Type::ControlChange, parameter,
			Midi::parameterFromInt( nValue ), Midi::ChannelDefault
		) );
		___INFOLOG( QString( "start: [%1], new value: [%2], ref: [%3]" )
						.arg( fStart )
						.arg( pSong->getVolume() )
						.arg( fExpected ) );
		CPPUNIT_ASSERT( std::abs( pSong->getVolume() - fExpected ) <= 1e-4 );
	}
	pSong->setVolume( fOldValue );

	___INFOLOG( "passed" );
}

void MidiActionTest::testMuteAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction = std::make_shared<MidiAction>( MidiAction::Type::Mute );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );

	const bool bOldValue = false;
	pSong->setIsMuted( bOldValue );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pSong->getIsMuted() != bOldValue );
	pSong->setIsMuted( bOldValue );

	___INFOLOG( "done" );
}

void MidiActionTest::testMuteToggleAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction = std::make_shared<MidiAction>( MidiAction::Type::MuteToggle );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );

	const bool bOldValue = false;
	pSong->setIsMuted( bOldValue );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pSong->getIsMuted() != bOldValue );
	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pSong->getIsMuted() == bOldValue );

	___INFOLOG( "done" );
}

void MidiActionTest::testNextBarAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pAudioEngine = pHydrogen->getAudioEngine();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction = std::make_shared<MidiAction>( MidiAction::Type::NextBar );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	const auto pPreviousSong = pHydrogen->getSong();
	const auto pNewSong = Song::getEmptySong( pTestHydrogen() );
	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->setSong( pNewSong ) );

	const int nPatternNumber = 0;
	const int nColumn = 5;
	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->activateSongMode( true ) );
	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->toggleGridCell(
		GridPoint( nColumn, nPatternNumber )
	) );
	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	auto pPatternGroupVector = pSong->getPatternGroupVector();
	___INFOLOG(
		QString( "number of columns: [%1]" ).arg( pPatternGroupVector->size() )
	);
	CPPUNIT_ASSERT( pPatternGroupVector->size() == nColumn + 1 );

	const int nOldValue = 2;
	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->locateToColumn( nOldValue ) );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );

	pAudioEngine->lock( RIGHT_HERE );
	const int nNewValue = pAudioEngine->getPlayhead()->getColumn();
	pAudioEngine->unlock();

	___INFOLOG( QString( "new value: [%1], ref: [%2]" )
					.arg( nNewValue )
					.arg( nOldValue ) );
	CPPUNIT_ASSERT( nNewValue == nOldValue + 1 );

	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->toggleGridCell(
		GridPoint( nColumn, nPatternNumber )
	) );
	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->setSong( pPreviousSong ) );

	___INFOLOG( "done" );
}

void MidiActionTest::testPanAbsoluteAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nPanValue = 101;
	const int nInstrumentNumber = 2;
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::PanAbsolute );
	pAction->setValue( nPanValue );
	pAction->setInstrument( nInstrumentNumber );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	auto pInstrument =
		pSong->getDrumkit()->getInstruments()->get( nInstrumentNumber );
	CPPUNIT_ASSERT( pInstrument != nullptr );

	const float fOldValue = 0.92;
	pInstrument->setPanWithRangeFrom0To1( fOldValue );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter,
		Midi::parameterFromInt( nPanValue ), Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pInstrument->getPanWithRangeFrom0To1() != fOldValue );
	const float fRef = static_cast<float>( nPanValue ) / 127.0;
	___INFOLOG( QString( "new value: [%1], ref: [%2]" )
					.arg( pInstrument->getPanWithRangeFrom0To1() )
					.arg( fRef ) );
	CPPUNIT_ASSERT(
		std::abs( pInstrument->getPanWithRangeFrom0To1() - fRef ) <= 0.01
	);
	pInstrument->setPanWithRangeFrom0To1( fOldValue );

	___INFOLOG( "done" );
}

void MidiActionTest::testPanAbsoluteSymAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nPanValue = 101;
	const int nInstrumentNumber = 2;
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::PanAbsoluteSym );
	pAction->setValue( nPanValue );
	pAction->setInstrument( nInstrumentNumber );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	auto pInstrument =
		pSong->getDrumkit()->getInstruments()->get( nInstrumentNumber );
	CPPUNIT_ASSERT( pInstrument != nullptr );

	const float fOldValue = 0.92;
	pInstrument->setPan( fOldValue );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter,
		Midi::parameterFromInt( nPanValue ), Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pInstrument->getPan() != fOldValue );
	const float fRef = static_cast<float>( nPanValue ) / 127.0;
	___INFOLOG( QString( "new value: [%1], ref: [%2]" )
					.arg( pInstrument->getPan() )
					.arg( fRef ) );
	CPPUNIT_ASSERT( std::abs( pInstrument->getPan() - fRef ) <= 0.01 );
	pInstrument->setPan( fOldValue );

	___INFOLOG( "done" );
}

void MidiActionTest::testPanRelativeAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nPanValue = 1;
	const int nInstrumentNumber = 2;
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::PanRelative );
	pAction->setValue( nPanValue );
	pAction->setInstrument( nInstrumentNumber );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	auto pInstrument =
		pSong->getDrumkit()->getInstruments()->get( nInstrumentNumber );
	CPPUNIT_ASSERT( pInstrument != nullptr );

	const float fOldValue = 0.82;
	pInstrument->setPan( fOldValue );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter,
		Midi::parameterFromInt( nPanValue ), Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pInstrument->getPan() != fOldValue );
	const float fRef = fOldValue + 0.1;
	___INFOLOG( QString( "new value: [%1], ref: [%2]" )
					.arg( pInstrument->getPan() )
					.arg( fRef ) );
	CPPUNIT_ASSERT( std::abs( pInstrument->getPan() - fRef ) <= 0.01 );
	pInstrument->setPan( fOldValue );

	___INFOLOG( "done" );
}

void MidiActionTest::testPauseAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pAudioEngine = pHydrogen->getAudioEngine();
	auto pPlayhead = pAudioEngine->getPlayhead();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	auto pDriver = std::dynamic_pointer_cast<SoftwareDriver>(
		pAudioEngine->getAudioDriver()
	);
	CPPUNIT_ASSERT( pDriver != nullptr );

	pTestHydrogen()->getCoreActionController()->activateSongMode( false );

	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction = std::make_shared<MidiAction>( MidiAction::Type::Pause );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	pAudioEngine->play();
	TestHelper::waitForAudioDriver();

	CPPUNIT_ASSERT( pAudioEngine->getState() == AudioEngine::State::Playing );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	TestHelper::waitForAudioDriver();
	CPPUNIT_ASSERT( pAudioEngine->getState() == AudioEngine::State::Ready );
	CPPUNIT_ASSERT( pPlayhead->getFrame() != 0 );

	pTestHydrogen()->getCoreActionController()->activateSongMode( true );

	___INFOLOG( "done" );
}

void MidiActionTest::testPitchLevelAbsoluteAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nPitchValue = 101;
	const int nInstrumentNumber = 3;
	const int nComponentId = 0;
	const int nLayerId = 0;
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::PitchLevelAbsolute );
	pAction->setValue( nPitchValue );
	pAction->setInstrument( nInstrumentNumber );
	pAction->setComponent( nComponentId );
	pAction->setLayer( nLayerId );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	auto pInstrument =
		pSong->getDrumkit()->getInstruments()->get( nInstrumentNumber );
	CPPUNIT_ASSERT( pInstrument != nullptr );
	auto pComponent = pInstrument->getComponent( nComponentId );
	CPPUNIT_ASSERT( pComponent != nullptr );
	auto pLayer = pComponent->getLayer( nLayerId );
	CPPUNIT_ASSERT( pLayer != nullptr );

	const float fOldValue = 0.92;
	pLayer->setPitchOffset( fOldValue );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter,
		Midi::parameterFromInt( nPitchValue ), Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pLayer->getPitchOffset() != fOldValue );

	const float fRef =
		( Instrument::fPitchOffsetMaximum - Instrument::fPitchOffsetMinimum ) *
			( static_cast<float>( nPitchValue ) / 127.0 ) +
		Instrument::fPitchOffsetMinimum;

	___INFOLOG( QString( "new value: [%1], ref: [%2]" )
					.arg( pLayer->getPitchOffset() )
					.arg( fRef ) );
	CPPUNIT_ASSERT( std::abs( pLayer->getPitchOffset() - fRef ) <= 0.01 );
	pLayer->setPitchOffset( fOldValue );

	___INFOLOG( "done" );
}

void MidiActionTest::testPlayAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pAudioEngine = pHydrogen->getAudioEngine();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	auto pDriver = std::dynamic_pointer_cast<SoftwareDriver>(
		pAudioEngine->getAudioDriver()
	);
	CPPUNIT_ASSERT( pDriver != nullptr );

	pTestHydrogen()->getCoreActionController()->activateSongMode( false );

	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction = std::make_shared<MidiAction>( MidiAction::Type::Play );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	pAudioEngine->stop();
	TestHelper::waitForAudioDriver();

	CPPUNIT_ASSERT( pAudioEngine->getState() == AudioEngine::State::Ready );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	TestHelper::waitForAudioDriver();
	CPPUNIT_ASSERT( pAudioEngine->getState() == AudioEngine::State::Playing );

	pAudioEngine->stop();
	pTestHydrogen()->getCoreActionController()->activateSongMode( true );

	___INFOLOG( "done" );
}

void MidiActionTest::testPlaylistNextSongAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pPreviousSong = pHydrogen->getSong();
	auto pPreviousPlaylist = pHydrogen->getPlaylist();

	auto pPlaylist = pTestHydrogen()->getCoreActionController()->loadPlaylist(
		H2TEST_FILE( "/playlist/test.h2playlist" )
	);
	CPPUNIT_ASSERT( pPlaylist != nullptr );
	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->setPlaylist( pPlaylist ) );
	const int nOldSongNumber = 0;
	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->loadSong(
		pPlaylist->getSongFileNameByNumber( nOldSongNumber )
	) );
	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->activatePlaylistSong( nOldSongNumber )
	);

	auto pOldSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pOldSong != nullptr );
	const auto sOldSongName = pOldSong->getName();

	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::PlaylistNextSong );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );

	auto pNewSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pNewSong != nullptr );
	CPPUNIT_ASSERT( pNewSong != pOldSong );
	const auto sNewSongName = pNewSong->getName();
	CPPUNIT_ASSERT( sNewSongName != sOldSongName );

	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->setPlaylist( pPreviousPlaylist ) );
	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->setSong( pPreviousSong ) );

	___INFOLOG( "done" );
}

void MidiActionTest::testPlaylistPrevSongAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pPreviousSong = pHydrogen->getSong();
	auto pPreviousPlaylist = pHydrogen->getPlaylist();

	auto pPlaylist = pTestHydrogen()->getCoreActionController()->loadPlaylist(
		H2TEST_FILE( "/playlist/test.h2playlist" )
	);
	CPPUNIT_ASSERT( pPlaylist != nullptr );
	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->setPlaylist( pPlaylist ) );
	const int nOldSongNumber = 1;
	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->loadSong(
		pPlaylist->getSongFileNameByNumber( nOldSongNumber )
	) );
	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->activatePlaylistSong( nOldSongNumber )
	);

	auto pOldSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pOldSong != nullptr );
	const auto sOldSongName = pOldSong->getName();

	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::PlaylistPrevSong );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );

	auto pNewSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pNewSong != nullptr );
	CPPUNIT_ASSERT( pNewSong != pOldSong );
	const auto sNewSongName = pNewSong->getName();
	CPPUNIT_ASSERT( sNewSongName != sOldSongName );

	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->setPlaylist( pPreviousPlaylist ) );
	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->setSong( pPreviousSong ) );

	___INFOLOG( "done" );
}

void MidiActionTest::testPlaylistSongAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pPreviousSong = pHydrogen->getSong();
	auto pPreviousPlaylist = pHydrogen->getPlaylist();

	auto pPlaylist = pTestHydrogen()->getCoreActionController()->loadPlaylist(
		H2TEST_FILE( "/playlist/test.h2playlist" )
	);
	CPPUNIT_ASSERT( pPlaylist != nullptr );
	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->setPlaylist( pPlaylist ) );
	const int nOldSongNumber = 0;
	const int nNewSongNumber = 1;
	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->loadSong(
		pPlaylist->getSongFileNameByNumber( nOldSongNumber )
	) );
	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->activatePlaylistSong( nOldSongNumber )
	);

	auto pOldSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pOldSong != nullptr );
	const auto sOldSongName = pOldSong->getName();

	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameterOldSong = Midi::parameterFromInt( 1 );
	auto pActionOldSong =
		std::make_shared<MidiAction>( MidiAction::Type::PlaylistSong );
	pActionOldSong->setSong( nOldSongNumber );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameterOldSong, pActionOldSong,
		Event::Trigger::Suppress,
		pTestHydrogen() );

	const auto parameterNewSong = Midi::parameterFromInt( 2 );
	auto pActionNewSong =
		std::make_shared<MidiAction>( MidiAction::Type::PlaylistSong );
	pActionNewSong->setSong( nNewSongNumber );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameterNewSong, pActionNewSong,
		Event::Trigger::Suppress,
		pTestHydrogen() );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameterNewSong,
		Midi::ParameterMinimum, Midi::ChannelDefault
	) );

	auto pNewSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pNewSong != nullptr );
	CPPUNIT_ASSERT( pNewSong != pOldSong );
	const auto sNewSongName = pNewSong->getName();
	___INFOLOG(
		QString( "[%1] -> [%2]" ).arg( sOldSongName ).arg( sNewSongName )
	);
	CPPUNIT_ASSERT( sNewSongName != sOldSongName );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameterOldSong,
		Midi::ParameterMinimum, Midi::ChannelDefault
	) );

	auto pNewSongRevert = pHydrogen->getSong();
	CPPUNIT_ASSERT( pNewSongRevert != nullptr );
	CPPUNIT_ASSERT( pNewSongRevert != pNewSong );
	CPPUNIT_ASSERT( pNewSongRevert != pOldSong );
	const auto sNewSongNameRevert = pNewSongRevert->getName();
	___INFOLOG(
		QString( "[%1] -> [%2]" ).arg( sNewSongName ).arg( sNewSongNameRevert )
	);
	CPPUNIT_ASSERT( sNewSongNameRevert != sNewSongName );
	CPPUNIT_ASSERT( sNewSongNameRevert != sOldSongName );

	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->setPlaylist( pPreviousPlaylist ) );
	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->setSong( pPreviousSong ) );

	___INFOLOG( "done" );
}

void MidiActionTest::testPlayPauseToggleAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pAudioEngine = pHydrogen->getAudioEngine();
	auto pPlayhead = pAudioEngine->getPlayhead();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	auto pDriver = std::dynamic_pointer_cast<SoftwareDriver>(
		pAudioEngine->getAudioDriver()
	);
	CPPUNIT_ASSERT( pDriver != nullptr );

	pTestHydrogen()->getCoreActionController()->activateSongMode( false );

	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::PlayPauseToggle );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	pAudioEngine->stop();
	TestHelper::waitForAudioDriver();

	CPPUNIT_ASSERT( pAudioEngine->getState() == AudioEngine::State::Ready );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	TestHelper::waitForAudioDriver();
	CPPUNIT_ASSERT( pAudioEngine->getState() == AudioEngine::State::Playing );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	TestHelper::waitForAudioDriver();
	CPPUNIT_ASSERT( pAudioEngine->getState() == AudioEngine::State::Ready );
	CPPUNIT_ASSERT( pPlayhead->getFrame() != 0 );

	pTestHydrogen()->getCoreActionController()->activateSongMode( true );

	___INFOLOG( "done" );
}

void MidiActionTest::testPlayStopToggleAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pAudioEngine = pHydrogen->getAudioEngine();
	auto pPlayhead = pAudioEngine->getPlayhead();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	auto pDriver = std::dynamic_pointer_cast<SoftwareDriver>(
		pAudioEngine->getAudioDriver()
	);
	CPPUNIT_ASSERT( pDriver != nullptr );

	pTestHydrogen()->getCoreActionController()->activateSongMode( false );

	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::PlayStopToggle );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	pAudioEngine->stop();
	TestHelper::waitForAudioDriver();

	CPPUNIT_ASSERT( pAudioEngine->getState() == AudioEngine::State::Ready );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	TestHelper::waitForAudioDriver();
	CPPUNIT_ASSERT( pAudioEngine->getState() == AudioEngine::State::Playing );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	TestHelper::waitForAudioDriver();
	CPPUNIT_ASSERT( pAudioEngine->getState() == AudioEngine::State::Ready );
	CPPUNIT_ASSERT( pPlayhead->getFrame() == 0 );

	pTestHydrogen()->getCoreActionController()->activateSongMode( true );

	___INFOLOG( "done" );
}

void MidiActionTest::testPreviousBarAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pAudioEngine = pHydrogen->getAudioEngine();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::PreviousBar );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	const auto pPreviousSong = pHydrogen->getSong();
	const auto pNewSong = Song::getEmptySong( pTestHydrogen() );
	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->setSong( pNewSong ) );

	const int nPatternNumber = 0;
	const int nColumn = 4;
	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->activateSongMode( true ) );
	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->toggleGridCell(
		GridPoint( nColumn, nPatternNumber )
	) );
	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	auto pPatternGroupVector = pSong->getPatternGroupVector();
	___INFOLOG(
		QString( "number of columns: [%1]" ).arg( pPatternGroupVector->size() )
	);
	CPPUNIT_ASSERT( pPatternGroupVector->size() == ( nColumn + 1 ) );

	const int nOldValue = 2;
	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->locateToColumn( nOldValue ) );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );

	pAudioEngine->lock( RIGHT_HERE );
	const int nNewValue = pAudioEngine->getPlayhead()->getColumn();
	pAudioEngine->unlock();

	___INFOLOG( QString( "new value: [%1], ref: [%2]" )
					.arg( nNewValue )
					.arg( nOldValue ) );
	CPPUNIT_ASSERT( nNewValue == nOldValue - 1 );

	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->toggleGridCell(
		GridPoint( nColumn, nPatternNumber )
	) );
	CPPUNIT_ASSERT( pTestHydrogen()->getCoreActionController()->setSong( pPreviousSong ) );

	___INFOLOG( "done" );
}

void MidiActionTest::testRecordExitAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	pHydrogen->setRecordEnabled( true );

	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction = std::make_shared<MidiAction>( MidiAction::Type::RecordExit );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( !pHydrogen->getRecordEnabled() );

	___INFOLOG( "done" );
}

void MidiActionTest::testRecordReadyAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pAudioEngine = pHydrogen->getAudioEngine();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	auto pDriver = std::dynamic_pointer_cast<SoftwareDriver>(
		pAudioEngine->getAudioDriver()
	);
	CPPUNIT_ASSERT( pDriver != nullptr );

	pHydrogen->setRecordEnabled( false );

	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::RecordReady );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pHydrogen->getRecordEnabled() );
	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( !pHydrogen->getRecordEnabled() );

	pHydrogen->sequencerPlay();
	TestHelper::waitForAudioDriver();

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( !pHydrogen->getRecordEnabled() );
	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( !pHydrogen->getRecordEnabled() );

	pHydrogen->sequencerStop();

	___INFOLOG( "done" );
}

void MidiActionTest::testRecordStrobeAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	pHydrogen->setRecordEnabled( false );

	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::RecordStrobe );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pHydrogen->getRecordEnabled() );

	pHydrogen->setRecordEnabled( false );

	___INFOLOG( "done" );
}

void MidiActionTest::testRecordStrobeToggleAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	pHydrogen->setRecordEnabled( false );

	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::RecordStrobeToggle );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pHydrogen->getRecordEnabled() );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( !pHydrogen->getRecordEnabled() );

	___INFOLOG( "done" );
}

void MidiActionTest::testRedoAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pEventQueue = pTestEventQueue();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	pHydrogen->setRecordEnabled( false );

	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction = std::make_shared<MidiAction>( MidiAction::Type::RedoAction );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	const int nMaxTries = 100;
	int nnTry = 0;
	while ( nnTry <= nMaxTries ) {
		const auto pEvent = pEventQueue->popEvent();
		if ( pEvent != nullptr ) {
			if ( pEvent->getType() == Event::Type::UndoRedo ) {
				break;
			}
		}
		else {
			++nnTry;
			std::this_thread::sleep_for( std::chrono::milliseconds( 5 ) );
		}
	}
	CPPUNIT_ASSERT( nnTry <= nMaxTries );

	___INFOLOG( "done" );
}

void MidiActionTest::testSelectAndPlayPatternAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pAudioEngine = pHydrogen->getAudioEngine();
	auto pPlayhead = pAudioEngine->getPlayhead();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	auto pDriver = std::dynamic_pointer_cast<SoftwareDriver>(
		pAudioEngine->getAudioDriver()
	);
	CPPUNIT_ASSERT( pDriver != nullptr );

	pTestHydrogen()->getCoreActionController()->activateSongMode( false );
	pHydrogen->setPatternMode( Song::PatternMode::Selected );

	const int nOldSelectedPatternNumber = 2;
	pHydrogen->setSelectedPatternNumber( nOldSelectedPatternNumber );

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nPatternNumber = 3;
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::SelectAndPlayPattern );
	pAction->setPattern( nPatternNumber );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	pHydrogen->sequencerStop();
	TestHelper::waitForAudioDriver();

	CPPUNIT_ASSERT( pAudioEngine->getState() == AudioEngine::State::Ready );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	TestHelper::waitForAudioDriver();
	CPPUNIT_ASSERT( pAudioEngine->getState() == AudioEngine::State::Playing );
	CPPUNIT_ASSERT( pPlayhead->getFrame() != 0 );
	CPPUNIT_ASSERT( pHydrogen->getSelectedPatternNumber() == nPatternNumber );

	pHydrogen->sequencerStop();

	pTestHydrogen()->getCoreActionController()->activateSongMode( true );

	___INFOLOG( "done" );
}

void MidiActionTest::testSelectInstrumentAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	pTestHydrogen()->getCoreActionController()->activateSongMode( false );
	pHydrogen->setPatternMode( Song::PatternMode::Selected );

	const int nOldSelectedInstrumentNumber = 2;
	pHydrogen->setSelectedInstrumentNumber( nOldSelectedInstrumentNumber );

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nInstrumentNumber = 3;
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::SelectInstrument );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter,
		Midi::parameterFromInt( nInstrumentNumber ), Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT(
		pHydrogen->getSelectedInstrumentNumber() == nInstrumentNumber
	);

	pTestHydrogen()->getCoreActionController()->activateSongMode( true );

	___INFOLOG( "done" );
}

void MidiActionTest::testSelectNextPatternAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	pTestHydrogen()->getCoreActionController()->activateSongMode( false );
	pHydrogen->setPatternMode( Song::PatternMode::Selected );

	const int nOldSelectedPatternNumber = 2;
	pHydrogen->setSelectedPatternNumber( nOldSelectedPatternNumber );

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nPatternNumber = 3;
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::SelectNextPattern );
	pAction->setPattern( nPatternNumber );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pHydrogen->getSelectedPatternNumber() == nPatternNumber );

	pTestHydrogen()->getCoreActionController()->activateSongMode( true );

	___INFOLOG( "done" );
}

void MidiActionTest::testSelectNextPatternCcAbsoluteAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	pTestHydrogen()->getCoreActionController()->activateSongMode( false );
	pHydrogen->setPatternMode( Song::PatternMode::Selected );

	const int nOldSelectedPatternNumber = 2;
	pHydrogen->setSelectedPatternNumber( nOldSelectedPatternNumber );

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nPatternNumber = 2;
	auto pAction = std::make_shared<MidiAction>(
		MidiAction::Type::SelectNextPatternCcAbsolute
	);
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter,
		Midi::parameterFromInt( nPatternNumber ), Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pHydrogen->getSelectedPatternNumber() == nPatternNumber );

	pTestHydrogen()->getCoreActionController()->activateSongMode( true );

	___INFOLOG( "done" );
}

void MidiActionTest::testSelectNextPatternRelativeAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	pTestHydrogen()->getCoreActionController()->activateSongMode( false );
	pHydrogen->setPatternMode( Song::PatternMode::Selected );

	const int nOldSelectedPatternNumber = 2;
	pHydrogen->setSelectedPatternNumber( nOldSelectedPatternNumber );

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nPatternNumber = 2;
	auto pAction = std::make_shared<MidiAction>(
		MidiAction::Type::SelectNextPatternRelative
	);
	pAction->setPattern( nPatternNumber );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT(
		pHydrogen->getSelectedPatternNumber() ==
		nOldSelectedPatternNumber + nPatternNumber
	);

	pTestHydrogen()->getCoreActionController()->activateSongMode( true );

	___INFOLOG( "done" );
}

void MidiActionTest::testSelectOnlyNextPatternAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	pTestHydrogen()->getCoreActionController()->activateSongMode( false );
	pHydrogen->setPatternMode( Song::PatternMode::Selected );

	const int nOldSelectedPatternNumber = 2;
	pHydrogen->setSelectedPatternNumber( nOldSelectedPatternNumber );

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nPatternNumber = 3;
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::SelectOnlyNextPattern );
	pAction->setPattern( nPatternNumber );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pHydrogen->getSelectedPatternNumber() == nPatternNumber );

	pTestHydrogen()->getCoreActionController()->activateSongMode( true );

	___INFOLOG( "done" );
}

void MidiActionTest::testSelectOnlyNextPatternCcAbsoluteAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	pTestHydrogen()->getCoreActionController()->activateSongMode( false );
	pHydrogen->setPatternMode( Song::PatternMode::Selected );

	const int nOldSelectedPatternNumber = 2;
	pHydrogen->setSelectedPatternNumber( nOldSelectedPatternNumber );

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nPatternNumber = 2;
	auto pAction = std::make_shared<MidiAction>(
		MidiAction::Type::SelectOnlyNextPatternCcAbsolute
	);
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter,
		Midi::parameterFromInt( nPatternNumber ), Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pHydrogen->getSelectedPatternNumber() == nPatternNumber );

	pTestHydrogen()->getCoreActionController()->activateSongMode( true );

	___INFOLOG( "done" );
}

void MidiActionTest::testStopAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pAudioEngine = pHydrogen->getAudioEngine();
	auto pPlayhead = pAudioEngine->getPlayhead();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	auto pDriver = std::dynamic_pointer_cast<SoftwareDriver>(
		pAudioEngine->getAudioDriver()
	);
	CPPUNIT_ASSERT( pDriver != nullptr );

	pTestHydrogen()->getCoreActionController()->activateSongMode( false );

	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction = std::make_shared<MidiAction>( MidiAction::Type::Stop );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	pAudioEngine->play();
	TestHelper::waitForAudioDriver();

	CPPUNIT_ASSERT( pAudioEngine->getState() == AudioEngine::State::Playing );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	TestHelper::waitForAudioDriver();
	CPPUNIT_ASSERT( pAudioEngine->getState() == AudioEngine::State::Ready );
	CPPUNIT_ASSERT( pPlayhead->getFrame() == 0 );

	pTestHydrogen()->getCoreActionController()->activateSongMode( true );

	___INFOLOG( "done" );
}

void MidiActionTest::testStripMuteToggleAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nInstrumentNumber = 3;
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::StripMuteToggle );
	pAction->setInstrument( nInstrumentNumber );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	auto pInstrument =
		pSong->getDrumkit()->getInstruments()->get( nInstrumentNumber );
	CPPUNIT_ASSERT( pInstrument != nullptr );

	const bool bOldValue = false;
	pInstrument->setMuted( bOldValue );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pInstrument->isMuted() != bOldValue );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pInstrument->isMuted() == bOldValue );

	___INFOLOG( "done" );
}

void MidiActionTest::testStripSoloToggleAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	const int nInstrumentNumber = 3;
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::StripSoloToggle );
	pAction->setInstrument( nInstrumentNumber );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	auto pInstrument =
		pSong->getDrumkit()->getInstruments()->get( nInstrumentNumber );
	CPPUNIT_ASSERT( pInstrument != nullptr );

	const bool bOldValue = false;
	pInstrument->setSoloed( bOldValue );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pInstrument->isSoloed() != bOldValue );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pInstrument->isSoloed() == bOldValue );

	___INFOLOG( "done" );
}

void MidiActionTest::testStripVolumeAbsoluteAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	const auto volumeValue = Midi::parameterFromInt( 101 );
	const int nInstrumentNumber = 3;
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::StripVolumeAbsolute );
	pAction->setValue( static_cast<int>( volumeValue ) );
	pAction->setInstrument( nInstrumentNumber );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	auto pInstrument =
		pSong->getDrumkit()->getInstruments()->get( nInstrumentNumber );
	CPPUNIT_ASSERT( pInstrument != nullptr );

	const float fOldValue = 0.92;
	pInstrument->setVolume( fOldValue );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, volumeValue,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pInstrument->getVolume() != fOldValue );
	const float fRef = 1.5 * static_cast<float>( volumeValue ) / 127.0;
	___INFOLOG( QString( "new value: [%1], ref: [%2]" )
					.arg( pInstrument->getVolume() )
					.arg( fRef ) );
	CPPUNIT_ASSERT( std::abs( pInstrument->getVolume() - fRef ) <= 0.01 );
	pInstrument->setVolume( fOldValue );

	___INFOLOG( "done" );
}

void MidiActionTest::testStripVolumeRelativeAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	const auto volumeValue = Midi::parameterFromInt( 1 );
	const int nInstrumentNumber = 3;
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::StripVolumeRelative );
	pAction->setValue( static_cast<int>( volumeValue ) );
	pAction->setInstrument( nInstrumentNumber );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	auto pInstrument =
		pSong->getDrumkit()->getInstruments()->get( nInstrumentNumber );
	CPPUNIT_ASSERT( pInstrument != nullptr );

	const float fOldValue = 0.92;
	pInstrument->setVolume( fOldValue );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, volumeValue,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pInstrument->getVolume() != fOldValue );
	const float fRef = fOldValue + 0.1;
	___INFOLOG( QString( "new value: [%1], ref: [%2]" )
					.arg( pInstrument->getVolume() )
					.arg( fRef ) );
	CPPUNIT_ASSERT( std::abs( pInstrument->getVolume() - fRef ) <= 0.01 );
	pInstrument->setVolume( fOldValue );

	___INFOLOG( "done" );
}

void MidiActionTest::testStripVolumeRelativeActionStaysInRange()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	// The value of the message decides: 1 increases the volume, all others
	// decrease it.
	const int nInstrumentNumber = 3;
	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction = std::make_shared<MidiAction>(
		MidiAction::Type::StripVolumeRelative
	);
	pAction->setValue( 1 );
	pAction->setInstrument( nInstrumentNumber );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen()
	);

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	auto pInstrument =
		pSong->getDrumkit()->getInstruments()->get( nInstrumentNumber );
	CPPUNIT_ASSERT( pInstrument != nullptr );
	const float fOldValue = pInstrument->getVolume();

	// Range of a mixer strip fader.
	const float fMax = 1.5;
	const std::vector<std::tuple<float, int, float>> cases{
		{ fMax, 1, fMax },
		{ fMax - 0.01, 1, fMax },
		{ 0, 2, 0 },
		{ 0.01, 2, 0 },
	};
	for ( const auto& [fStart, nValue, fExpected] : cases ) {
		pInstrument->setVolume( fStart );
		sendMessage( MidiMessage(
			MidiMessage::Type::ControlChange, parameter,
			Midi::parameterFromInt( nValue ), Midi::ChannelDefault
		) );
		___INFOLOG( QString( "start: [%1], new value: [%2], ref: [%3]" )
						.arg( fStart )
						.arg( pInstrument->getVolume() )
						.arg( fExpected ) );
		CPPUNIT_ASSERT( std::abs( pInstrument->getVolume() - fExpected ) <= 1e-4 );
	}
	pInstrument->setVolume( fOldValue );

	___INFOLOG( "passed" );
}

void MidiActionTest::testTapTempoAction()
{
	___INFOLOG( "" );
	// The taps must arrive on a millisecond grid. Wine's sleeps are not
	// accurate enough for that.
	if ( H2Core::runsUnderWine() ) {
		___WARNINGLOG( "Running in Wine. Unit test not applicable." );
		___INFOLOG( "skipped" );
		return;
	}

	auto pTestHelper = TestHelper::get_instance();
	auto pHydrogen = pTestHydrogen();
	auto pAudioEngine = pHydrogen->getAudioEngine();
	auto pPlayhead = pAudioEngine->getPlayhead();
	auto pPref = pTestPreferences();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::ParameterMinimum;
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter,
		std::make_shared<MidiAction>( MidiAction::Type::TapTempo ),
		Event::Trigger::Suppress,
		pTestHydrogen() );
	pPref->m_bpmTap = Preferences::BpmTap::TapTempo;
	pPref->m_beatCounter = Preferences::BeatCounter::Tap;

	// Since we do not have a proper audio driver here picking up the new BPM
	// during the next process cycle, we just check whether the next value did
	// change.
	pAudioEngine->lock( RIGHT_HERE );
	const auto fOldBpm = pPlayhead->getBpm();
	pAudioEngine->unlock();

	const float fTargetBpm = 378.4;
	const float fIntervalMs = 60000.0 / fTargetBpm;
	const auto interval =
		std::chrono::duration<float, std::milli>{ fIntervalMs };
	CPPUNIT_ASSERT( fTargetBpm < MAX_BPM );

	___DEBUGLOG( QString( "interval: %1" ).arg( fIntervalMs ) );

	const auto tapTempoMessage = MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	);

	// Tap on an absolute grid - like a steady hand - so neither the time
	// spent sending nor a late wake-up shifts the following taps.
	const auto start = Clock::now();
	for ( int nnMessage = 1; nnMessage <= 8; ++nnMessage ) {
		pHydrogen->getTimeHelper()->sleepUntil(
			start +
			std::chrono::duration_cast<Clock::duration>( nnMessage * interval )
		);
		sendMessage( tapTempoMessage );
	}

	// Wait for the audio engine to adopt the new tempo.
	TestHelper::waitForAudioDriver();

	pAudioEngine->lock( RIGHT_HERE );
	const auto fNewBpm = pPlayhead->getBpm();
	pAudioEngine->unlock();

	// Taps are placed on a fixed grid with sub-millisecond accuracy.
	const float fTolerance = 0.25;
	___INFOLOG( QString( "[%1] -> [%2] target [%3 +/- %4]" )
					.arg( fOldBpm )
					.arg( fNewBpm )
					.arg( fTargetBpm )
					.arg( fTolerance ) );
	CPPUNIT_ASSERT( fNewBpm != fOldBpm );
	if ( !pTestHelper->isAppveyor() ) {
		CPPUNIT_ASSERT( std::abs( fTargetBpm - fNewBpm ) < fTolerance );
	}

	___INFOLOG( "done" );
}

void MidiActionTest::testToggleMetronomeAction()
{
	___INFOLOG( "" );

	auto pPref = pTestPreferences();
	auto pMidiEventMap = pPref->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction =
		std::make_shared<MidiAction>( MidiAction::Type::ToggleMetronome );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	const bool bOldValue = false;
	pPref->m_bUseMetronome = bOldValue;

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pPref->m_bUseMetronome != bOldValue );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pPref->m_bUseMetronome == bOldValue );

	___INFOLOG( "done" );
}

void MidiActionTest::testUndoAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pEventQueue = pTestEventQueue();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	pHydrogen->setRecordEnabled( false );

	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction = std::make_shared<MidiAction>( MidiAction::Type::UndoAction );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	const int nMaxTries = 100;
	int nnTry = 0;
	while ( nnTry <= nMaxTries ) {
		const auto pEvent = pEventQueue->popEvent();
		if ( pEvent != nullptr ) {
			if ( pEvent->getType() == Event::Type::UndoRedo ) {
				break;
			}
		}
		else {
			++nnTry;
			std::this_thread::sleep_for( std::chrono::milliseconds( 5 ) );
		}
	}
	CPPUNIT_ASSERT( nnTry <= nMaxTries );

	___INFOLOG( "done" );
}

void MidiActionTest::testUnmuteAction()
{
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pMidiEventMap = pTestPreferences()->getMidiEventMap();
	pMidiEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction = std::make_shared<MidiAction>( MidiAction::Type::Unmute );
	pMidiEventMap->registerEvent(
		MidiEvent::Type::CC, parameter, pAction, Event::Trigger::Suppress,
		pTestHydrogen() );

	auto pSong = pHydrogen->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );

	const bool bOldValue = true;
	pSong->setIsMuted( bOldValue );

	sendMessage( MidiMessage(
		MidiMessage::Type::ControlChange, parameter, Midi::ParameterMinimum,
		Midi::ChannelDefault
	) );
	CPPUNIT_ASSERT( pSong->getIsMuted() != bOldValue );
	pSong->setIsMuted( false );

	___INFOLOG( "done" );
}

void MidiActionTest::sendMessage( const MidiMessage& msg )
{
	auto pHydrogen = pTestHydrogen();
	auto pAudioEngine = pHydrogen->getAudioEngine();

	CPPUNIT_ASSERT( pAudioEngine->getMidiDriver() != nullptr );

	auto pLoopBackDriver = std::dynamic_pointer_cast<LoopBackMidiDriver>(
		pAudioEngine->getMidiDriver()
	);
	CPPUNIT_ASSERT( pLoopBackDriver != nullptr );

	pLoopBackDriver->clearBacklogMessages();
	const auto nPreviousHandledInputMessages =
		pLoopBackDriver->getHandledInputs().size();
	const auto nPreviousHandledOutputMessages =
		pLoopBackDriver->getHandledOutputs().size();
	pLoopBackDriver->enqueueOutputMessage( msg );

	// Wait till the LoopBackMidiDriver did send, receive, and handle the
	// message.
	const int nMaxTries = 100;
	int nnTry = 0;
	while ( pLoopBackDriver->getMessageQueueSize() > 0 ||
			pLoopBackDriver->getHandledInputs().size() <=
				nPreviousHandledInputMessages ||
			pLoopBackDriver->getHandledOutputs().size() <=
				nPreviousHandledOutputMessages ) {
		CPPUNIT_ASSERT( nnTry < nMaxTries );

		++nnTry;
		std::this_thread::sleep_for( std::chrono::milliseconds( 5 ) );
	}
	TestHelper::waitForMidiActionManagerWorkerThread();
}
