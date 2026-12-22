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

#include "PluginMidiTest.h"

#include "utils/FakePluginHost.h"

#include <core/Basics/Drumkit.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Song.h>
#include <core/Hydrogen.h>
#include <core/IO/MidiInput.h>
#include <core/IO/PluginMidiDriver.h>
#include <core/Midi/Midi.h>
#include <core/Midi/MidiAction.h>
#include <core/Midi/MidiEvent.h>
#include <core/Midi/MidiEventMap.h>
#include <core/Midi/MidiInstrumentMap.h>
#include <core/Midi/MidiMessage.h>
#include <core/Object.h>
#include <core/Preferences/Preferences.h>
#include <plugin/HydrogenPlugin.h>

#include <atomic>
#include <thread>
#include <vector>

using namespace H2Core;

// A host Note-On injected for this block must run the full input pipeline and
// map to an instrument of the loaded kit. With the instrument map in "Order"
// mode, note NoteOffset (36) maps to the first instrument.
void PluginMidiTest::testNoteOnMapsToInstrument() {
	___INFOLOG( "" );

	FakePluginHost host( 44100, 256 );
	auto* pDriver = host.getMidiDriver();
	CPPUNIT_ASSERT( pDriver != nullptr );

	// "Order" mode maps incoming notes to instruments by their position in the
	// kit (note NoteOffset → instrument 0). Pin the input channel so the test is
	// independent of the loaded preferences' default channel.
	auto pMap = host.getHydrogen()->getPreferences()->getMidiInstrumentMap();
	pMap->setInput( MidiInstrumentMap::Input::Order );
	pMap->setUseGlobalInputChannel( true );
	pMap->setGlobalInputChannel( Midi::ChannelDefault );
	pDriver->clearHandledInput();

	const int nKey = static_cast<int>( Midi::NoteOffset );
	host.addNoteOn( 0, nKey, 100 );
	host.process( 256 );

	const auto handled = pDriver->getHandledInputs();
	bool bFound = false;
	for ( const auto& pInput : handled ) {
		if ( pInput != nullptr &&
			 pInput->type == MidiMessage::Type::NoteOn &&
			 static_cast<int>( pInput->data1 ) == nKey ) {
			bFound = true;
			// The note reached the engine and triggered an instrument.
			CPPUNIT_ASSERT( ! pInput->mappedInstruments.isEmpty() );
		}
	}
	CPPUNIT_ASSERT( bFound );

	___INFOLOG( "passed" );
}

// The velocity carried by a host Note-On must survive into the handled input.
void PluginMidiTest::testNoteVelocity() {
	___INFOLOG( "" );

	FakePluginHost host( 44100, 256 );
	auto* pDriver = host.getMidiDriver();
	pDriver->clearHandledInput();

	const int nKey = static_cast<int>( Midi::NoteOffset );
	const int nVelocity = 77;
	host.addNoteOn( 0, nKey, nVelocity );
	host.process( 256 );

	bool bFound = false;
	for ( const auto& pInput : pDriver->getHandledInputs() ) {
		if ( pInput != nullptr &&
			 pInput->type == MidiMessage::Type::NoteOn &&
			 static_cast<int>( pInput->data1 ) == nKey ) {
			CPPUNIT_ASSERT_EQUAL( nVelocity, static_cast<int>( pInput->data2 ) );
			bFound = true;
		}
	}
	CPPUNIT_ASSERT( bFound );

	___INFOLOG( "passed" );
}

// A host Control-Change mapped to a MIDI action must trigger that action.
void PluginMidiTest::testControlChangeAction() {
	___INFOLOG( "" );

	FakePluginHost host( 44100, 256 );
	auto* pDriver = host.getMidiDriver();

	auto pEventMap = host.getHydrogen()->getPreferences()->getMidiEventMap();
	pEventMap->reset();

	const auto parameter = Midi::parameterFromInt( 1 );
	auto pAction = std::make_shared<MidiAction>( MidiAction::Type::BpmIncr );
	pEventMap->registerEvent( MidiEvent::Type::CC, parameter, pAction,
							  Event::Trigger::Suppress, host.getHydrogen() );

	pDriver->clearHandledInput();
	host.addControlChange( 0, 1, 64 );
	host.process( 256 );

	bool bActionSeen = false;
	for ( const auto& pInput : pDriver->getHandledInputs() ) {
		if ( pInput != nullptr &&
			 pInput->type == MidiMessage::Type::ControlChange ) {
			for ( const auto& actionType : pInput->actionTypes ) {
				if ( actionType == MidiAction::Type::BpmIncr ) {
					bActionSeen = true;
				}
			}
		}
	}
	CPPUNIT_ASSERT( bActionSeen );

	pEventMap->reset();

	___INFOLOG( "passed" );
}

// Events queued in arbitrary order must be dispatched in ascending sample-offset
// order within the block.
void PluginMidiTest::testEventsDispatchInOffsetOrder() {
	___INFOLOG( "" );

	FakePluginHost host( 44100, 256 );
	auto* pDriver = host.getMidiDriver();

	host.getHydrogen()->getPreferences()->getMidiInstrumentMap()->setInput(
		MidiInstrumentMap::Input::Order );
	pDriver->clearHandledInput();

	// Enqueue out of order; expected dispatch order by offset is 36, 37, 38.
	host.addNoteOn( 200, 38, 100 );
	host.addNoteOn( 10, 36, 100 );
	host.addNoteOn( 100, 37, 100 );
	host.process( 256 );

	std::vector<int> noteOrder;
	for ( const auto& pInput : pDriver->getHandledInputs() ) {
		if ( pInput != nullptr && pInput->type == MidiMessage::Type::NoteOn ) {
			noteOrder.push_back( static_cast<int>( pInput->data1 ) );
		}
	}

	CPPUNIT_ASSERT_EQUAL( (size_t)3, noteOrder.size() );
	CPPUNIT_ASSERT_EQUAL( 36, noteOrder[0] );
	CPPUNIT_ASSERT_EQUAL( 37, noteOrder[1] );
	CPPUNIT_ASSERT_EQUAL( 38, noteOrder[2] );

	___INFOLOG( "passed" );
}

// process() must drain the host event queue: events apply to exactly one block.
void PluginMidiTest::testQueueDrainedAfterProcess() {
	___INFOLOG( "" );

	FakePluginHost host( 44100, 256 );
	auto* pDriver = host.getMidiDriver();

	host.addNoteOn( 0, 36, 100 );
	host.addNoteOn( 0, 38, 100 );
	CPPUNIT_ASSERT_EQUAL( (size_t)2, pDriver->getHostEventCount() );
	CPPUNIT_ASSERT_EQUAL( (size_t)2, host.getMidiEvents().size() );

	host.process( 256 );

	CPPUNIT_ASSERT_EQUAL( (size_t)0, pDriver->getHostEventCount() );
	CPPUNIT_ASSERT( host.getMidiEvents().empty() );

	___INFOLOG( "passed" );
}

namespace {
using HostOutputEvent = PluginMidiDriver::HostOutputEvent;

MidiMessage outputMessage( MidiMessage::Type type, int nData1, int nData2,
						   int nChannel, int nFrameOffset )
{
	MidiMessage msg( type, Midi::parameterFromIntClamp( nData1 ),
					 Midi::parameterFromIntClamp( nData2 ),
					 static_cast<Midi::Channel>( nChannel ) );
	msg.setFrameOffset( nFrameOffset );
	return msg;
}

void checkEvent( const HostOutputEvent& event, int nOffset, int nStatus,
				 int nData1, int nData2 )
{
	CPPUNIT_ASSERT_EQUAL( nOffset, event.nSampleOffset );
	CPPUNIT_ASSERT_EQUAL( nStatus, static_cast<int>( event.data[0] ) );
	CPPUNIT_ASSERT_EQUAL( nData1, static_cast<int>( event.data[1] ) );
	CPPUNIT_ASSERT_EQUAL( nData2, static_cast<int>( event.data[2] ) );
}
}  // namespace

void PluginMidiTest::testOutputReachesHostInOffsetOrder() {
	___INFOLOG( "" );

	FakePluginHost host( 44100, 256 );
	auto* pDriver = host.getMidiDriver();
	host.getHydrogen()->getPreferences()->setMidiSendNoteOff(
		Preferences::MidiSendNoteOff::Always );
	pDriver->clearHandledOutput();

	pDriver->enqueueOutputMessage(
		outputMessage( MidiMessage::Type::NoteOn, 40, 100, 3, 120 ) );
	pDriver->enqueueOutputMessage(
		outputMessage( MidiMessage::Type::NoteOff, 40, 0, 3, 200 ) );
	pDriver->enqueueOutputMessage(
		outputMessage( MidiMessage::Type::ControlChange, 7, 64, 16, 30 ) );

	// Sent right away, so the MIDI monitor of the GUI shows them as well.
	CPPUNIT_ASSERT_EQUAL( (size_t)3, pDriver->getHandledOutputs().size() );

	host.process( 256 );

	const auto& output = host.getMidiOutput();
	CPPUNIT_ASSERT_EQUAL( (size_t)3, output.size() );
	checkEvent( output[0], 30, 0xBF, 7, 64 );
	checkEvent( output[1], 120, 0x92, 40, 100 );
	checkEvent( output[2], 200, 0x82, 40, 0 );

	host.process( 256 );
	CPPUNIT_ASSERT( host.getMidiOutput().empty() );

	___INFOLOG( "passed" );
}

void PluginMidiTest::testOutputBeyondBlockCarriesOver() {
	___INFOLOG( "" );

	FakePluginHost host( 44100, 256 );
	auto* pDriver = host.getMidiDriver();

	pDriver->enqueueOutputMessage(
		outputMessage( MidiMessage::Type::NoteOn, 41, 90, 1, 300 ) );
	pDriver->enqueueOutputMessage(
		outputMessage( MidiMessage::Type::NoteOn, 42, 90, 1, 10 ) );
	pDriver->enqueueOutputMessage(
		outputMessage( MidiMessage::Type::NoteOn, 43, 90, 1, -5 ) );

	host.process( 256 );
	CPPUNIT_ASSERT_EQUAL( (size_t)2, host.getMidiOutput().size() );
	checkEvent( host.getMidiOutput()[0], 0, 0x90, 43, 90 );
	checkEvent( host.getMidiOutput()[1], 10, 0x90, 42, 90 );

	host.process( 256 );
	CPPUNIT_ASSERT_EQUAL( (size_t)1, host.getMidiOutput().size() );
	checkEvent( host.getMidiOutput()[0], 44, 0x90, 41, 90 );

	___INFOLOG( "passed" );
}

void PluginMidiTest::testOutputDropsUnsupportedMessages() {
	___INFOLOG( "" );

	FakePluginHost host( 44100, 256 );
	auto* pDriver = host.getMidiDriver();

	for ( const auto type :
		  { MidiMessage::Type::Start, MidiMessage::Type::Continue,
			MidiMessage::Type::Stop, MidiMessage::Type::TimingClock } ) {
		pDriver->enqueueOutputMessage( outputMessage( type, 0, 0, 1, 0 ) );
	}
	for ( const auto channel :
		  { Midi::ChannelOff, Midi::ChannelAll, Midi::ChannelInvalid } ) {
		pDriver->enqueueOutputMessage( outputMessage(
			MidiMessage::Type::NoteOn, 40, 100, static_cast<int>( channel ),
			0 ) );
	}
	pDriver->enqueueOutputMessage(
		outputMessage( MidiMessage::Type::NoteOn, 40, 100, 10, 5 ) );

	host.process( 256 );

	CPPUNIT_ASSERT_EQUAL( (size_t)1, host.getMidiOutput().size() );
	checkEvent( host.getMidiOutput()[0], 5, 0x99, 40, 100 );

	___INFOLOG( "passed" );
}

void PluginMidiTest::testOutputQueueIsBounded() {
	___INFOLOG( "" );

	FakePluginHost host( 44100, 256 );
	auto* pDriver = host.getMidiDriver();

	const size_t nSent = PluginMidiDriver::nMaxHostOutputEvents + 10;
	for ( size_t ii = 0; ii < nSent; ++ii ) {
		pDriver->enqueueOutputMessage( outputMessage(
			MidiMessage::Type::ControlChange, 1, ii % 128, 1, 0 ) );
	}

	host.process( 256 );
	CPPUNIT_ASSERT_EQUAL( PluginMidiDriver::nMaxHostOutputEvents,
						  host.getMidiOutput().size() );

	// Once taken, there is room again.
	pDriver->enqueueOutputMessage(
		outputMessage( MidiMessage::Type::ControlChange, 1, 1, 1, 0 ) );
	host.process( 256 );
	CPPUNIT_ASSERT_EQUAL( (size_t)1, host.getMidiOutput().size() );

	___INFOLOG( "passed" );
}

void PluginMidiTest::testOutputFromOtherThreads() {
	___INFOLOG( "" );

	FakePluginHost host( 44100, 256 );
	auto* pDriver = host.getMidiDriver();

	const int nSent = 500;
	std::atomic<bool> bDone( false );
	std::thread sender( [&]() {
		for ( int ii = 0; ii < nSent; ++ii ) {
			pDriver->enqueueOutputMessage( outputMessage(
				MidiMessage::Type::ControlChange, 2, ii % 128, 1, 0 ) );
		}
		bDone = true;
	} );

	size_t nReceived = 0;
	while ( !bDone ) {
		host.process( 256 );
		nReceived += host.getMidiOutput().size();
	}
	sender.join();
	host.process( 256 );
	nReceived += host.getMidiOutput().size();

	CPPUNIT_ASSERT_EQUAL( static_cast<size_t>( nSent ), nReceived );

	___INFOLOG( "passed" );
}

void PluginMidiTest::testPlayedNoteIsSentToHost() {
	___INFOLOG( "" );

	FakePluginHost host( 44100, 256 );
	auto pHydrogen = host.getHydrogen();

	auto pMap = pHydrogen->getPreferences()->getMidiInstrumentMap();
	pMap->setInput( MidiInstrumentMap::Input::Order );
	pMap->setUseGlobalInputChannel( true );
	pMap->setGlobalInputChannel( Midi::ChannelDefault );
	pMap->setOutput( MidiInstrumentMap::Output::Constant );

	auto pInstrument =
		pHydrogen->getSong()->getDrumkit()->getInstruments()->get( 0 );
	CPPUNIT_ASSERT( pInstrument != nullptr );
	pInstrument->setMidiOutChannel( static_cast<Midi::Channel>( 5 ) );
	pInstrument->setMidiOutNote( Midi::noteFromIntClamp( 45 ) );

	host.addNoteOn( 0, static_cast<int>( Midi::NoteOffset ), 100 );

	// The note may start in a later block, depending on the lookahead.
	bool bFound = false;
	for ( int nBlock = 0; nBlock < 8 && !bFound; ++nBlock ) {
		host.process( 256 );
		for ( const auto& event : host.getMidiOutput() ) {
			if ( event.data[0] == 0x94 && event.data[1] == 45 ) {
				CPPUNIT_ASSERT( event.data[2] > 0 );
				CPPUNIT_ASSERT( event.nSampleOffset >= 0 &&
								event.nSampleOffset < 256 );
				bFound = true;
			}
		}
	}
	CPPUNIT_ASSERT( bFound );

	___INFOLOG( "passed" );
}

void PluginMidiTest::testPluginExposesMidiOutputPerBlock() {
	___INFOLOG( "" );

	const unsigned nFrames = 256;
	HydrogenPlugin plugin( 44100, nFrames, 0 );
	auto pHydrogen = plugin.getHydrogen();
	pHydrogen->getPreferences()->getMidiInstrumentMap()->setOutput(
		MidiInstrumentMap::Output::Constant );
	auto pInstrument =
		pHydrogen->getSong()->getDrumkit()->getInstruments()->get( 0 );
	CPPUNIT_ASSERT( pInstrument != nullptr );
	pInstrument->setMidiOutChannel( static_cast<Midi::Channel>( 2 ) );
	pInstrument->setMidiOutNote( Midi::noteFromIntClamp( 50 ) );

	std::vector<float> masterL( nFrames, 0.0f ), masterR( nFrames, 0.0f );
	const std::vector<float*> noBuses;
	const auto process = [&]() {
		plugin.process( nFrames, masterL.data(), masterR.data(), noBuses,
						noBuses, HostTransportReading{} );
	};

	CPPUNIT_ASSERT( plugin.getMidiOutput().empty() );

	// The plugin's default input mapping triggers the first instrument with
	// the lowest note of the default channel.
	auto pMap = pHydrogen->getPreferences()->getMidiInstrumentMap();
	pMap->setInput( MidiInstrumentMap::Input::Order );
	pMap->setUseGlobalInputChannel( true );
	pMap->setGlobalInputChannel( Midi::ChannelDefault );
	plugin.noteOn( static_cast<int>( Midi::NoteOffset ), 100,
				   static_cast<int>( Midi::ChannelDefault ) );

	int nBlocksWithNote = 0;
	for ( int nBlock = 0; nBlock < 8; ++nBlock ) {
		process();
		for ( const auto& event : plugin.getMidiOutput() ) {
			if ( event.data[0] == 0x91 && event.data[1] == 50 ) {
				++nBlocksWithNote;
			}
		}
	}
	// Delivered in exactly one block, not repeated afterwards.
	CPPUNIT_ASSERT_EQUAL( 1, nBlocksWithNote );

	___INFOLOG( "passed" );
}
