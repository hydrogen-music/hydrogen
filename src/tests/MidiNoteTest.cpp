/*
 * Hydrogen
 * Copyright(c) 2002-2008 by Alex >Comix< Cominu [comix@users.sourceforge.net]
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

#include <cppunit/extensions/HelperMacros.h>

#include <core/Hydrogen.h>
#include <core/AudioEngine/AudioEngine.h>
#include <core/Basics/Adsr.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentComponent.h>
#include <core/Basics/InstrumentLayer.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Note.h>
#include <core/Basics/Sample.h>
#include <core/Basics/Song.h>

#include <core/IO/MidiCommon.h>
#include <core/IO/FakeDriver.h>
#include <core/IO/MidiInput.h>
#include <core/Preferences/Preferences.h>
#include <core/Sampler/Sampler.h>

#include <QFileInfo>

#include "TestHelper.h"

#include <iostream>
#include <stdexcept>

using namespace H2Core;

#define ASSERT_INSTRUMENT_MIDI_NOTE(name, note, instr) checkInstrumentMidiNote(name, note, instr, CPPUNIT_SOURCELINE())

class MidiNoteTest : public CppUnit::TestCase {
	CPPUNIT_TEST_SUITE( MidiNoteTest );
	CPPUNIT_TEST( testDefaultValues );
	CPPUNIT_TEST( testLoadLegacySong );
	CPPUNIT_TEST( testLoadNewSong );
	CPPUNIT_TEST( testInstrumentModeNoteOff );
	CPPUNIT_TEST( testOtherMidiNoteOffPaths );
	CPPUNIT_TEST_SUITE_END();

	public:

	void setUp() override
	{
		Hydrogen::create_instance();
	}

	void testDefaultValues() {
		___INFOLOG( "" );
		CPPUNIT_ASSERT( ( OCTAVE_DEFAULT + OCTAVE_OFFSET ) * KEYS_PER_OCTAVE ==
						MidiMessage::instrumentOffset );
		___INFOLOG( "passed" );
	}

	void testLoadLegacySong()
	{
		return; // skip this test

		/* Read song created in previous version of Hydrogen.
		 * In that song, all instruments have MIDI note set to 60.
		 * Exporting that song to MIDI results in unusable track
		 * where all instruments play the same note.
		 * That confuses users, so after loading song, assign
		 * instruments sequential numbers starting from 36,
		 * preserving legacy behavior. */

		auto pSong = H2Core::Song::load( H2TEST_FILE( "song/legacy/test_song_0.9.6.h2song" ) );
		CPPUNIT_ASSERT( pSong != nullptr );

		auto instruments = pSong->getInstrumentList();
		CPPUNIT_ASSERT( instruments != nullptr );
		CPPUNIT_ASSERT_EQUAL( 16, instruments->size() );

		ASSERT_INSTRUMENT_MIDI_NOTE( "Kick",       36, instruments->get(0) );
		ASSERT_INSTRUMENT_MIDI_NOTE( "Stick",      37, instruments->get(1) );
		ASSERT_INSTRUMENT_MIDI_NOTE( "Snare Jazz", 38, instruments->get(2) );
		ASSERT_INSTRUMENT_MIDI_NOTE( "Hand Clap",  39, instruments->get(3) );
		ASSERT_INSTRUMENT_MIDI_NOTE( "Closed HH",  42, instruments->get(6) );
	}

	void testLoadNewSong()
	{
	___INFOLOG( "" );
		/* Read song with instruments that have assigned distinct
		 * MIDI notes. Check that loading that song does not
		 * change that mapping */

		auto pSong = H2Core::Song::load( H2TEST_FILE( "song/legacy/test_song_0.9.7.h2song" ) );
		CPPUNIT_ASSERT( pSong != nullptr );

		auto instruments = pSong->getInstrumentList();
		CPPUNIT_ASSERT( instruments != nullptr );
		CPPUNIT_ASSERT_EQUAL( 4, instruments->size() );

		ASSERT_INSTRUMENT_MIDI_NOTE( "Kick",       35, instruments->get(0) );
		ASSERT_INSTRUMENT_MIDI_NOTE( "Snare Rock", 40, instruments->get(1) );
		ASSERT_INSTRUMENT_MIDI_NOTE( "Crash",      49, instruments->get(2) );
		ASSERT_INSTRUMENT_MIDI_NOTE( "Ride Rock",  59, instruments->get(3) );
	___INFOLOG( "passed" );
	}

	void testInstrumentModeNoteOff()
	{
		auto pHydrogen = Hydrogen::get_instance();
		auto pAudioEngine = pHydrogen->getAudioEngine();
		auto pSampler = pAudioEngine->getSampler();
		auto pPreferences = Preferences::get_instance();

		// Restore shared state and remove test voices even if an assertion fails.
		struct RestoreState {
			Hydrogen* pHydrogen;
			Preferences* pPreferences;
			std::shared_ptr<Song> pSong;
			int nInstrument;
			int nPattern;
			bool bPlaySelectedInstrument;
			bool bRecordEvents;

			~RestoreState() {
				auto pAudioEngine = pHydrogen->getAudioEngine();
				pAudioEngine->lock( RIGHT_HERE );
				pAudioEngine->getSampler()->stopPlayingNotes();
				pAudioEngine->unlock();
				pPreferences->__playselectedinstrument = bPlaySelectedInstrument;
				pPreferences->setRecordEvents( bRecordEvents );
				pHydrogen->setSong( pSong );
				pHydrogen->setSelectedInstrumentNumber( nInstrument, false );
				pHydrogen->setSelectedPatternNumber( nPattern );
			}
		} restore{ pHydrogen, pPreferences, pHydrogen->getSong(),
				   pHydrogen->getSelectedInstrumentNumber(),
				   pHydrogen->getSelectedPatternNumber(),
				   pPreferences->__playselectedinstrument,
				   pPreferences->getRecordEvents() };

		// Give each instrument a sample and the same name to test object identity.
		auto pSong = Song::getEmptySong();
		auto pInstruments = std::make_shared<InstrumentList>();
		for ( int i = 0; i < 3; ++i ) {
			auto pInstrument = std::make_shared<Instrument>( i, "Same name" );
			auto pComponent = std::make_shared<InstrumentComponent>( 0 );
			auto pSample = std::make_shared<Sample>( "/test-midi-note.wav" );
			pComponent->set_layer( std::make_shared<InstrumentLayer>( pSample ), 0 );
			pInstrument->get_components()->push_back( pComponent );
			pInstruments->add( pInstrument );
		}
		pSong->setInstrumentList( pInstruments );
		pHydrogen->setSong( pSong );
		pPreferences->__playselectedinstrument = true;
		pPreferences->setRecordEvents( false );

		// Insert directly into the sampler so no note remains in the MIDI queue.
		auto addVoice = [pAudioEngine, pSampler]( std::shared_ptr<Instrument> pInstrument,
												 int nPitch ) {
			auto pNote = new Note( pInstrument );
			pNote->set_midi_info( Note::C, Note::P8, nPitch );
			auto pAdsr = pNote->get_adsr();
			pAudioEngine->lock( RIGHT_HERE );
			pSampler->noteOn( pNote );
			pAudioEngine->unlock();
			return pAdsr;
		};
		// Keep separate envelopes for two matching voices and two non-matches.
		auto pFirst = addVoice( pInstruments->get( 0 ), 60 );
		auto pSecond = addVoice( pInstruments->get( 0 ), 60 );
		auto pDifferentPitch = addVoice( pInstruments->get( 0 ), 61 );
		auto pOtherInstrument = addVoice( pInstruments->get( 1 ), 60 );

		// A note-off for an absent pitch leaves all voices active.
		pHydrogen->setSelectedInstrumentNumber( 0, false );
		CPPUNIT_ASSERT( pHydrogen->addRealtimeNote( 0, 0, true, 62 ) );
		CPPUNIT_ASSERT( pFirst->getState() == ADSR::State::Attack );
		CPPUNIT_ASSERT( pSecond->getState() == ADSR::State::Attack );
		CPPUNIT_ASSERT( pDifferentPitch->getState() == ADSR::State::Attack );
		CPPUNIT_ASSERT( pOtherInstrument->getState() == ADSR::State::Attack );

		// An instrument with no voices cannot release another instrument's voices.
		pHydrogen->setSelectedInstrumentNumber( 2, false );
		CPPUNIT_ASSERT( pHydrogen->addRealtimeNote( 0, 0, true, 60 ) );
		CPPUNIT_ASSERT( pFirst->getState() == ADSR::State::Attack );
		CPPUNIT_ASSERT( pSecond->getState() == ADSR::State::Attack );
		CPPUNIT_ASSERT( pDifferentPitch->getState() == ADSR::State::Attack );
		CPPUNIT_ASSERT( pOtherInstrument->getState() == ADSR::State::Attack );

		// Both matching voices release; the other pitch and instrument do not.
		pHydrogen->setSelectedInstrumentNumber( 0, false );
		CPPUNIT_ASSERT( pHydrogen->addRealtimeNote( 0, 0, true, 60 ) );
		CPPUNIT_ASSERT( pFirst->getState() == ADSR::State::Release );
		CPPUNIT_ASSERT( pSecond->getState() == ADSR::State::Release );
		CPPUNIT_ASSERT( pDifferentPitch->getState() == ADSR::State::Attack );
		CPPUNIT_ASSERT( pOtherInstrument->getState() == ADSR::State::Attack );

		// Changing the selection directs the next note-off to that instrument.
		pHydrogen->setSelectedInstrumentNumber( 1, false );
		CPPUNIT_ASSERT( pHydrogen->addRealtimeNote( 0, 0, true, 60 ) );
		CPPUNIT_ASSERT( pOtherInstrument->getState() == ADSR::State::Release );
		CPPUNIT_ASSERT( pDifferentPitch->getState() == ADSR::State::Attack );
	}

	void testOtherMidiNoteOffPaths()
	{
		auto pHydrogen = Hydrogen::get_instance();
		auto pAudioEngine = pHydrogen->getAudioEngine();
		auto pSampler = pAudioEngine->getSampler();
		auto pPreferences = Preferences::get_instance();

		// Restore shared song and preferences even if an assertion fails.
		struct RestoreState {
			Hydrogen* pHydrogen;
			Preferences* pPreferences;
			std::shared_ptr<Song> pSong;
			int nInstrument;
			int nPattern;
			int nChannelFilter;
			bool bPlaySelectedInstrument;
			bool bFixedMapping;
			bool bIgnoreNoteOff;
			bool bRecordEvents;
			~RestoreState() {
				pPreferences->__playselectedinstrument = bPlaySelectedInstrument;
				pPreferences->m_bMidiFixedMapping = bFixedMapping;
				pPreferences->m_bMidiNoteOffIgnore = bIgnoreNoteOff;
				pPreferences->m_nMidiChannelFilter = nChannelFilter;
				pPreferences->setRecordEvents( bRecordEvents );
				pHydrogen->setSong( pSong );
				pHydrogen->setSelectedInstrumentNumber( nInstrument, false );
				pHydrogen->setSelectedPatternNumber( nPattern );
			}
		} restore{ pHydrogen, pPreferences, pHydrogen->getSong(),
				   pHydrogen->getSelectedInstrumentNumber(),
				   pHydrogen->getSelectedPatternNumber(),
				   pPreferences->m_nMidiChannelFilter,
				   pPreferences->__playselectedinstrument,
				   pPreferences->m_bMidiFixedMapping,
				   pPreferences->m_bMidiNoteOffIgnore,
				   pPreferences->getRecordEvents() };

		// Use two independent instruments with long releases and distinct MIDI mappings.
		auto pSong = Song::getEmptySong();
		auto pInstruments = std::make_shared<InstrumentList>();
		auto pSample = Sample::load( H2TEST_FILE( "drumkits/baseKit/snare.wav" ) );
		CPPUNIT_ASSERT( pSample != nullptr );
		for ( int i = 0; i < 2; ++i ) {
			auto pInstrument = std::make_shared<Instrument>( i, QString::number( i ) );
			auto pComponent = std::make_shared<InstrumentComponent>( 0 );
			pComponent->set_layer( std::make_shared<InstrumentLayer>( pSample ), 0 );
			pInstrument->get_components()->push_back( pComponent );
			pInstrument->get_adsr()->setRelease( 100000 );
			pInstrument->set_midi_out_note( 70 + i );
			pInstruments->add( pInstrument );
		}
		pSong->setInstrumentList( pInstruments );
		pHydrogen->setSong( pSong );
		pHydrogen->setSelectedInstrumentNumber( 0, false );
		pPreferences->__playselectedinstrument = true;
		pPreferences->m_nMidiChannelFilter = -1;
		pPreferences->m_bMidiNoteOffIgnore = true;
		pPreferences->setRecordEvents( false );

		// Insert voices directly so their envelopes are observable before MIDI input.
		auto addVoice = [pAudioEngine, pSampler]( std::shared_ptr<Instrument> pInstrument,
												 int nPitch ) {
			auto pNote = new Note( pInstrument );
			pNote->set_midi_info( Note::C, Note::P8, nPitch );
			auto pAdsr = pNote->get_adsr();
			pAudioEngine->lock( RIGHT_HERE );
			pSampler->noteOn( pNote );
			pAudioEngine->unlock();
			return pAdsr;
		};
		class TestMidiInput : public MidiInput {
		public:
			void open() override {}
			void close() override {}
			std::vector<QString> getOutputPortList() override { return {}; }
		} input;
		MidiMessage msg;
		msg.m_nChannel = 0;
		msg.m_nData1 = 60;
		msg.m_nData2 = 0;
		auto pChoked = addVoice( pInstruments->get( 0 ), 60 );
		// Ignore both forms of note-off, but still allow a full-pressure choke.
		msg.m_type = MidiMessage::NOTE_OFF;
		input.handleMidiMessage( msg );
		msg.m_type = MidiMessage::NOTE_ON;
		input.handleMidiMessage( msg );
		CPPUNIT_ASSERT( pChoked->getState() == ADSR::State::Attack );
		msg.m_type = MidiMessage::POLYPHONIC_KEY_PRESSURE;
		msg.m_nData2 = 126;
		input.handleMidiMessage( msg );
		CPPUNIT_ASSERT( pChoked->getState() == ADSR::State::Attack );
		msg.m_nData2 = 127;
		input.handleMidiMessage( msg );
		CPPUNIT_ASSERT( pChoked->getState() == ADSR::State::Release );

		// With note-off enabled, both forms release the matching voice.
		pPreferences->m_bMidiNoteOffIgnore = false;
		auto pZeroVelocity = addVoice( pInstruments->get( 0 ), 61 );
		msg.m_type = MidiMessage::NOTE_ON;
		msg.m_nData1 = 61;
		msg.m_nData2 = 0;
		input.handleMidiMessage( msg );
		CPPUNIT_ASSERT( pZeroVelocity->getState() == ADSR::State::Release );
		auto pNoteOff = addVoice( pInstruments->get( 0 ), 62 );
		msg.m_type = MidiMessage::NOTE_OFF;
		msg.m_nData1 = 62;
		input.handleMidiMessage( msg );
		CPPUNIT_ASSERT( pNoteOff->getState() == ADSR::State::Release );

		// Start fresh voices and run the fake audio driver to process queued note-offs.
		pAudioEngine->lock( RIGHT_HERE );
		pSampler->stopPlayingNotes();
		pAudioEngine->unlock();
		CPPUNIT_ASSERT( dynamic_cast<FakeDriver*>( pAudioEngine->getAudioDriver() ) != nullptr );
		pAudioEngine->stop();
		pPreferences->__playselectedinstrument = false;
		auto pFirst = addVoice( pInstruments->get( 0 ), 60 );
		auto pSecond = addVoice( pInstruments->get( 0 ), 61 );
		auto pOther = addVoice( pInstruments->get( 1 ), 60 );
		CPPUNIT_ASSERT_EQUAL( 0, AudioEngine::audioEngine_process( 64, nullptr ) );
		CPPUNIT_ASSERT( pOther->getState() != ADSR::State::Idle );

		// List-position mapping releases instrument 1, leaving instrument 0 active.
		pPreferences->m_bMidiFixedMapping = false;
		msg.m_nData1 = MidiMessage::instrumentOffset + 1;
		input.handleMidiMessage( msg );
		CPPUNIT_ASSERT_EQUAL( 0, AudioEngine::audioEngine_process( 64, nullptr ) );
		CPPUNIT_ASSERT( pOther->getState() == ADSR::State::Release );
		CPPUNIT_ASSERT( pFirst->getState() != ADSR::State::Release );
		CPPUNIT_ASSERT( pSecond->getState() != ADSR::State::Release );
		CPPUNIT_ASSERT( pFirst->getState() != ADSR::State::Idle );
		CPPUNIT_ASSERT( pSecond->getState() != ADSR::State::Idle );

		// Fixed-note mapping releases both voices on instrument 0, not the selection.
		pPreferences->m_bMidiFixedMapping = true;
		pHydrogen->setSelectedInstrumentNumber( 1, false );
		msg.m_nData1 = 70;
		input.handleMidiMessage( msg );
		CPPUNIT_ASSERT_EQUAL( 0, AudioEngine::audioEngine_process( 64, nullptr ) );
		CPPUNIT_ASSERT( pFirst->getState() == ADSR::State::Release );
		CPPUNIT_ASSERT( pSecond->getState() == ADSR::State::Release );
	}

private:
	void checkInstrumentMidiNote(std::string name, int note, std::shared_ptr<Instrument> instr, CppUnit::SourceLine sl) {
		auto instrName = instr->get_name().toStdString();
		auto instrIdx = instr->get_id();
		auto instrNote = instr->get_midi_out_note();

		if (instrName != name) {
			std::string msg = "Bad instrument at index " + std::to_string(instrIdx);
			::CppUnit::Asserter::failNotEqual(name, instrName, sl, CppUnit::AdditionalMessage(), msg);
		}

		if (instrNote != note) {
			std::string msg = "Bad MIDI out note for instrument " + instrName;
			::CppUnit::Asserter::failNotEqual(std::to_string(note), std::to_string(instrNote), sl, CppUnit::AdditionalMessage(), msg);
		}
	}


	/* Find test file
	 *
	 * This function tries to find test files in several directories,
	 * so they can be found whether tests have been run from project
	 * root or build directory.
	 *
	 * Exception of class std::runtime_error is thrown when file
	 * can't be found.
	 */
	static QString get_test_file(const QString &name) {
		std::vector<QString> paths = { "./src", "../src" };
		for (auto const &path : paths) {
			QString fileName = path + "/tests/data/" + name;
			QFileInfo fi(fileName);
			if ( fi.exists() ) {
				return fileName;
			}
		}
		throw std::runtime_error(std::string("Can't find test file ") + name.toStdString());
	}
};

