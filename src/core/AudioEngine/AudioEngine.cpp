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

#include <core/AudioEngine/AudioEngine.h>

#include <limits>
#include <sstream>

#include <core/AudioEngine/Transport.h>
#include <core/Basics/AutomationPath.h>
#include <core/Basics/Drumkit.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentComponent.h>
#include <core/Basics/InstrumentLayer.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Pattern.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Sample.h>
#include <core/Basics/Song.h>
#include <core/EventQueue.h>
#include <core/Helpers/Filesystem.h>
#include <core/Helpers/Random.h>
#include <core/Helpers/Time.h>
#include <core/IO/AlsaAudioDriver.h>
#include <core/IO/AlsaMidiDriver.h>
#include <core/IO/CoreAudioDriver.h>
#include <core/IO/CoreMidiDriver.h>
#include <core/IO/LoopBackMidiDriver.h>
#include <core/IO/MidiBaseDriver.h>
#include <core/IO/StubAudioDriver.h>
#include <core/IO/OssDriver.h>
#include <core/IO/PluginAudioDriver.h>
#include <core/IO/PluginMidiDriver.h>
#include <core/IO/PortAudioDriver.h>
#include <core/IO/PortMidiDriver.h>
#include <core/IO/SoftwareDriver.h>
#include <core/IO/PulseAudioDriver.h>
#include <core/Midi/Midi.h>
#include <core/Timeline.h>

#define AUDIO_ENGINE_DEBUG 0

namespace H2Core
{

// ADR 0015 (T1.5): these logging macros are expanded only within AudioEngine
// member functions, so the owning engine's driver names are reached via
// getDriverNames() on `this` — no process-wide singleton required. (The static
// audioEngine_process() does not use them; it logs through its pAudioEngine.)
#define AE_INFOLOG(x) INFOLOG( QString( "[%1] %2" ) \
	.arg( getDriverNames() ).arg( x ) );
#define AE_WARNINGLOG(x) WARNINGLOG( QString( "[%1] %2" ) \
	.arg( getDriverNames() ).arg( x ) );
#define AE_ERRORLOG(x) ERRORLOG( QString( "[%1] %2" ) \
	.arg( getDriverNames() ).arg( x ) );
#define AE_DEBUGLOG(x) if ( Logger::currentLogger()->should_log( Logger::Debug ) ) { \
		Logger::currentLogger()->log( Logger::Debug, _class_name(), __FUNCTION__, \
					   QString( "%1" ).arg( x ), "\033[34;1m" ); }

thread_local AudioEngine* AudioEngine::tls_pLockedEngine = nullptr;

AudioEngine* AudioEngine::lockedEngineForThread() {
	return tls_pLockedEngine;
}

AudioEngine::AudioEngine( Hydrogen* pHydrogen )
	: m_pHydrogen( pHydrogen ),
	  m_pSampler( nullptr ),
	  m_pAudioDriver( nullptr ),
	  m_pMidiDriver( nullptr ),
	  m_state( State::Initialized ),
	  m_pMetronomeInstrument( nullptr ),
	  m_fSongSizeInTicks( 4 * H2Core::nTicksPerQuarter ),
	  m_nRealtimeFrame( 0 ),
	  m_nRealtimeFrameScaled( 0 ),
	  m_fMasterPeak_L( 0.0f ),
	  m_fMasterPeak_R( 0.0f ),
	  m_nextState( State::Ready ),
	  m_fProcessTime( 0.0f ),
	  m_fMaxProcessTime( 0.0f ),
	  m_fNextBpm( 120 ),
	  m_pLocker( { nullptr, 0, nullptr, false } ),
	  m_fLastTickEnd( 0 ),
	  m_bLookaheadApplied( false ),
	  m_nLoopsDone( 0 ),
	  m_nLastLoopFrame( 0 ),
	  m_nCountInMetronomeTicks( 0 ),
	  m_nCountInStartTick( 0 ),
	  m_nCountInEndTick( 0 ),
	  m_fCountInTickInterval( 0 ),
	  m_fCountInTickSizeStart( 0 ),
	  m_nCountInFrameOffset( 0 ),
	  m_nCountInEndFrame( 0 )
{
	m_pPlayhead = std::make_shared<Transport>( Transport::Type::Playhead,
											   m_pHydrogen );
	m_pQueuing = std::make_shared<Transport>( Transport::Type::Queuing,
											  m_pHydrogen );

	m_pSampler = new Sampler( m_pHydrogen );

	srand( time( nullptr ) );

	m_pMetronomeInstrument =
		Instrument::from( Sample::load( Filesystem::clickFilePath() ),
						  m_pHydrogen );
	if ( m_pMetronomeInstrument != nullptr ) {
		m_pMetronomeInstrument->setId( Instrument::MetronomeId );
		m_pMetronomeInstrument->setName( "metronome" );
		m_pMetronomeInstrument->setVolume(
			m_pHydrogen->getPreferences()->m_fMetronomeVolume
		);
	}

	m_AudioProcessCallback = &audioEngine_process;
}

AudioEngine::~AudioEngine()
{
	stopAudioDriver( Event::Trigger::Suppress );
	stopMidiDriver( Event::Trigger::Suppress );
	if ( getState() != State::Initialized ) {
		AE_ERRORLOG( "Error the audio engine is not in State::Initialized" );
		return;
	}
	m_pSampler->stopPlayingNotes();

	this->lock( RIGHT_HERE );
	AE_INFOLOG( "*** Hydrogen audio engine shutdown ***" );

	clearNoteQueues();

	setState( State::Uninitialized );

	m_pPlayhead->reset();
	m_pPlayhead = nullptr;
	m_pQueuing->reset();
	m_pQueuing = nullptr;

	m_pMetronomeInstrument = nullptr;

	this->unlock();

	delete m_pSampler;
}

Sampler* AudioEngine::getSampler() const
{
	assert(m_pSampler);
	return m_pSampler;
}

void AudioEngine::lock( const char* file, unsigned int line, const char* function )
{
#ifdef H2CORE_HAVE_DEBUG
	// Is there a more convenient way to convert the thread id to QSTring?
	std::stringstream tmpStream;
	tmpStream << std::this_thread::get_id();
	if (__logger->should_log(Logger::Locks)) {
		__logger->log( Logger::Locks, _class_name(), __FUNCTION__,
					   QString( "[thread id: %1] : %2 : [line: %3] : %4" )
					   .arg( QString::fromStdString( tmpStream.str() ) )
					   .arg( function ).arg( line ).arg( file ) );
	}
#endif

	m_EngineMutex.lock();
	m_pLocker.file = file;
	m_pLocker.line = line;
	m_pLocker.function = function;
	m_pLocker.isLocked = true;
	m_LockingThread = std::this_thread::get_id();
	tls_pLockedEngine = this;

#ifdef H2CORE_HAVE_DEBUG
	if ( __logger->should_log( Logger::Locks ) ) {
		__logger->log( Logger::Locks, _class_name(), __FUNCTION__,
					   QString( "[thread id: %1] locked" )
					   .arg( QString::fromStdString( tmpStream.str() ) ) );
	}
#endif
}

bool AudioEngine::tryLock( const char* file, unsigned int line, const char* function )
{
#ifdef H2CORE_HAVE_DEBUG
	std::stringstream tmpStream;
	tmpStream << std::this_thread::get_id();
	if ( __logger->should_log( Logger::Locks ) ) {
		__logger->log( Logger::Locks, _class_name(), __FUNCTION__,
					   QString( "[thread id: %1] : %2 : [line: %3] : %4" )
					   .arg( QString::fromStdString( tmpStream.str() ) )
					   .arg( function ).arg( line ).arg( file ) );
	}
#endif
	bool res = m_EngineMutex.try_lock();
	if ( !res ) {
		// Lock not obtained
		return false;
	}
	m_pLocker.file = file;
	m_pLocker.line = line;
	m_pLocker.function = function;
	m_pLocker.isLocked = true;
	m_LockingThread = std::this_thread::get_id();
	tls_pLockedEngine = this;

#ifdef H2CORE_HAVE_DEBUG
	if ( __logger->should_log( Logger::Locks ) ) {
		__logger->log( Logger::Locks, _class_name(), __FUNCTION__,
					   QString( "[thread id: %1] locked" )
					   .arg( QString::fromStdString( tmpStream.str() ) ) );
	}
#endif

	return true;
}

bool AudioEngine::tryLockFor( const std::chrono::microseconds& duration, const char* file, unsigned int line, const char* function )
{
#ifdef H2CORE_HAVE_DEBUG
	std::stringstream tmpStream;
	tmpStream << std::this_thread::get_id();
	if ( __logger->should_log( Logger::Locks ) ) {
		__logger->log( Logger::Locks, _class_name(), __FUNCTION__,
					   QString( "[thread id: %1] : %2 : [line: %3] : %4" )
					   .arg( QString::fromStdString( tmpStream.str() ) )
					   .arg( function ).arg( line ).arg( file ) );
	}
#endif

	bool res = m_EngineMutex.try_lock_for( duration );
	if ( !res ) {
		// Lock not obtained. The thread id is stringified here and not
		// above on purpose: the first std::stringstream use in a process
		// lazily boots libstdc++'s locale machinery through pthread_once,
		// whose completion performs an unconditional futex wake - a
		// syscall in the calling (realtime) context. RT checkers like
		// lv2lint's Plugin Syscall test flag exactly that, so the common
		// lock-acquired path must not touch a stringstream at all.
		QString sThreadId;
		{
			std::stringstream timeoutStream;
			timeoutStream << std::this_thread::get_id();
			sThreadId = QString::fromStdString( timeoutStream.str() );
		}
		AE_WARNINGLOG( QString( "[thread id: %1] : Lock timeout: lock timeout %2:%3:%4, lock held by %5:%6:%7" )
					   .arg( sThreadId )
					   .arg( file ).arg( function ).arg( line )
					   .arg( m_pLocker.file ).arg( m_pLocker.function )
					   .arg( m_pLocker.line ));
		return false;
	}
	m_pLocker.file = file;
	m_pLocker.line = line;
	m_pLocker.function = function;
	m_pLocker.isLocked = true;
	m_LockingThread = std::this_thread::get_id();
	tls_pLockedEngine = this;

#ifdef H2CORE_HAVE_DEBUG
	if ( __logger->should_log( Logger::Locks ) ) {
		__logger->log( Logger::Locks, _class_name(), __FUNCTION__,
					   QString( "[thread id: %1] locked" )
					   .arg( QString::fromStdString( tmpStream.str() ) ) );
	}
#endif

	return true;
}

void AudioEngine::unlock()
{
	// Leave "__locker" dirty as it indicated the function which
	// locked the audio engine.
	m_pLocker.isLocked = false;

	m_LockingThread = std::thread::id();
	tls_pLockedEngine = nullptr;
	m_EngineMutex.unlock();

#ifdef H2CORE_HAVE_DEBUG
	std::stringstream tmpStream;
	tmpStream << std::this_thread::get_id();
	if ( __logger->should_log( Logger::Locks ) ) {
		__logger->log( Logger::Locks, _class_name(), __FUNCTION__,
					   QString( "[thread id: %1]" )
					   .arg( QString::fromStdString( tmpStream.str() ) ) );
	}
#endif
}

void AudioEngine::startPlayback()
{
	AE_INFOLOG( "" );

	if ( getState() == State::Playing ) {
		return;
	}
	else if ( getState() != State::Ready && getState() != State::CountIn ) {
		AE_ERRORLOG( "Error the audio engine is not ready" );
		return;
	}

	setState( State::Playing );

	const auto pPref = m_pHydrogen->getPreferences();
	if ( pPref->getMidiTransportOutputSend() && m_pMidiDriver != nullptr &&
		 pPref->getMidiFeedbackChannel() != Midi::ChannelOff &&
         pPref->getMidiFeedbackChannel() != Midi::ChannelInvalid ) {
		MidiMessage midiMessage;
		if ( m_pPlayhead->getTick() > 0 ) {
			midiMessage.setType( MidiMessage::Type::Continue );
		}
		else {
			midiMessage.setType( MidiMessage::Type::Start );
		}
		m_pMidiDriver->enqueueOutputMessage( midiMessage );
	}

	handleSelectedPattern();
}

void AudioEngine::stopPlayback( Event::Trigger trigger )
{
	AE_INFOLOG( "" );

	if ( getState() != State::Playing ) {
		AE_ERRORLOG( QString( "Error the audio engine is not in State::Playing but [%1]" )
				  .arg( AudioEngine::StateToQString( getState() ) ) );
		return;
	}

	setState( State::Ready, trigger );

	const auto pPref = m_pHydrogen->getPreferences();
	if ( pPref->getMidiTransportOutputSend() && m_pMidiDriver != nullptr &&
		 pPref->getMidiFeedbackChannel() != Midi::ChannelOff &&
		 pPref->getMidiFeedbackChannel() != Midi::ChannelInvalid ) {
		MidiMessage midiMessage;
		midiMessage.setType( MidiMessage::Type::Stop );
		m_pMidiDriver->enqueueOutputMessage( midiMessage );
	}
}

void AudioEngine::reset( bool bWithJackBroadcast, Event::Trigger trigger ) {
#if AUDIO_ENGINE_DEBUG
		AE_DEBUGLOG( "" );
#endif

	if ( getState() == State::CountIn ) {
		setState( State::Ready );
	}
	
	clearNoteQueues();
	
	m_fMasterPeak_L = 0.0f;
	m_fMasterPeak_R = 0.0f;

	m_fLastTickEnd = 0;
	m_nLoopsDone = 0;
	m_nLastLoopFrame = 0;
	m_bLookaheadApplied = false;

	setNextBpm( 120 );

	m_pPlayhead->reset();
	m_pQueuing->reset();

	updateBpmAndTickSize( m_pPlayhead, trigger );
	updateBpmAndTickSize( m_pQueuing, trigger );

	updatePlayingPatterns( trigger );
	
#ifdef H2CORE_HAVE_JACK
	if ( m_pHydrogen->hasJackTransport() && bWithJackBroadcast ) {
		// Tell the JACK server to locate to the beginning as well
		// (done in the next run of audioEngine_process()).
		std::dynamic_pointer_cast<JackDriver>( m_pAudioDriver )
			->locateTransport( 0 );
	}
#endif
}

float AudioEngine::computeTickSize( const int nSampleRate, const float fBpm )
{
	float fTickSize = nSampleRate * 60.0 / fBpm / H2Core::nTicksPerQuarter;
	
	return fTickSize;
}

double AudioEngine::computeDoubleTickSize( const int nSampleRate, const float fBpm )
{
	double fTickSize = static_cast<double>(nSampleRate) * 60.0 /
		static_cast<double>(fBpm) /
		static_cast<double>(H2Core::nTicksPerQuarter);
	
	return fTickSize;
}

float AudioEngine::getElapsedTime() const {
	
	const auto pHydrogen = m_pHydrogen;
	const auto pDriver = pHydrogen->getAudioDriver();
	
	if ( pDriver == nullptr || pDriver->getSampleRate() == 0 ) {
		return 0;
	}

	return ( m_pPlayhead->getFrame() -
			 m_pPlayhead->getFrameOffsetTempo() )/
		static_cast<float>(pDriver->getSampleRate());
}

void AudioEngine::locate( const double fTick, bool bWithJackBroadcast,
						  Event::Trigger trigger ) {
	const auto pHydrogen = m_pHydrogen;

	// We stop counting in right away in case the user interact with the audio
	// engine.
	if ( getState() == State::CountIn ) {
		setNextState( State::Ready );
	}

#ifdef H2CORE_HAVE_JACK
	// In case Hydrogen is using the JACK server to sync transport, it
	// is up to the server to relocate to a different position. It
	// does so after the current cycle of audioEngine_process() and we
	// will pick it up at the beginning of the next one.
	if ( pHydrogen->hasJackTransport() && bWithJackBroadcast ) {
		double fNewTick = fTick;
		// As the tick mismatch is lost when converting a sought location from
		// ticks into frames, sending it to the JACK server, receiving it in a
		// callback, and providing it here, we will use a heuristic in order to
		// not experience any glitches upon relocation.
		if ( std::fmod( fTick, std::floor( fTick ) ) >= 0.97 ) {
			fNewTick = std::round( fTick );
			AE_INFOLOG( QString( "Tick [%1] will be rounded to [%2] in order to avoid glitches" )
						.arg( fTick, 0, 'E', -1 ).arg( fNewTick ) );
		}

		double fTickMismatch;
		const long long nNewFrame =	Transport::computeFrameFromTick(
			fNewTick, &fTickMismatch, 0, m_pHydrogen );

#if AUDIO_ENGINE_DEBUG
		AE_DEBUGLOG( QString( "[Locate via JACK server] fTick: %1, fNewTick: %2, nNewFrame: %3" )
					 .arg( fTick ).arg( fNewTick ) .arg( nNewFrame ) );
#endif

		std::dynamic_pointer_cast<JackDriver>( m_pAudioDriver )->
			locateTransport( nNewFrame );
		return;
	}
#endif

	resetOffsets();
	m_fLastTickEnd = fTick;
	const long long nNewFrame = Transport::computeFrameFromTick(
		fTick, &m_pPlayhead->m_fTickMismatch, 0, m_pHydrogen );

#if AUDIO_ENGINE_DEBUG
	AE_DEBUGLOG( QString( "fTick: %1, nNewFrame: %2" )
				 .arg( fTick ).arg( nNewFrame ) );
#endif

	updateTransport( fTick, nNewFrame, m_pPlayhead, trigger );
	m_pQueuing->set( m_pPlayhead );
	m_nLastLoopFrame = 0;

	handleTempoChange();
}

void AudioEngine::locateToFrame( const long long nFrame ) {

#if AUDIO_ENGINE_DEBUG
	AE_DEBUGLOG( QString( "nFrame: %1" ).arg( nFrame ) );
#endif

	resetOffsets();

	const double fNewTick = Transport::computeTickFromFrame( nFrame, 0,
															 m_pHydrogen );
	m_fLastTickEnd = fNewTick;

	// Assure tick<->frame can be converted properly using mismatch.
	const long long nNewFrame = Transport::computeFrameFromTick(
		fNewTick, &m_pPlayhead->m_fTickMismatch, 0, m_pHydrogen );

	updateTransport( fNewTick, nNewFrame, m_pPlayhead );
	m_pQueuing->set( m_pPlayhead );

	m_nLastLoopFrame = 0;

	handleTempoChange();

	// While the locate() function is wrapped by a caller in the
	// CoreActionController - which takes care of queuing the
	// relocation event - this function is only meant to be used in
	// very specific circumstances and has to queue it itself.
	m_pHydrogen->getEventQueue()->pushEvent( Event::Type::Relocation, 0 );
}

void AudioEngine::resetOffsets() {
#if AUDIO_ENGINE_DEBUG
		AE_DEBUGLOG( "" );
#endif

	clearNoteQueues();

	m_fLastTickEnd = 0;
	m_nLoopsDone = 0;
	m_nLastLoopFrame = 0;
	m_bLookaheadApplied = false;

	m_pPlayhead->setFrameOffsetTempo( 0 );
	m_pPlayhead->setTickOffsetQueuing( 0 );
	m_pPlayhead->setTickOffsetSongSize( 0 );
	m_pPlayhead->setLastLeadLagFactor( 0 );
	m_pQueuing->setFrameOffsetTempo( 0 );
	m_pQueuing->setTickOffsetQueuing( 0 );
	m_pQueuing->setTickOffsetSongSize( 0 );
	m_pQueuing->setLastLeadLagFactor( 0 );
}

void AudioEngine::incrementPlayhead( uint32_t nFrames ) {
	const long long nNewFrame = m_pPlayhead->getFrame() + nFrames;
	const double fNewTick = Transport::computeTickFromFrame( nNewFrame, 0,
															 m_pHydrogen );
	m_pPlayhead->m_fTickMismatch = 0;

#if AUDIO_ENGINE_DEBUG
	AE_DEBUGLOG( QString( "nFrames: %1, old frame: %2, new frame: %3, old tick: %4, new tick: %5, ticksize: %6" )
			  .arg( nFrames )
			  .arg( m_pPlayhead->getFrame() )
			  .arg( nNewFrame )
			  .arg( m_pPlayhead->getDoubleTick(), 0, 'f' )
			  .arg( fNewTick, 0, 'f' )
			  .arg( m_pPlayhead->getTickSize(), 0, 'f' ) );
#endif

	updateTransport( fNewTick, nNewFrame, m_pPlayhead );

	// We are not updating the queuing position in here. This will be
	// done in updateNoteQueue().
}

void AudioEngine::followHostTransport() {
	auto pPluginDriver =
		std::dynamic_pointer_cast<PluginAudioDriver>( m_pAudioDriver );
	if ( pPluginDriver == nullptr ) {
		return;
	}

	const auto& host = pPluginDriver->getHostTransport();
	if ( ! host.bValid ) {
		// The host has not published transport yet; free-run from our own state.
		return;
	}

	// The host owns the transport (ADR 0013): its rolling state drives the
	// engine's play state, the way the JACK transport does via
	// JackDriver::updateTransport(). While the host rolls, playback is on -
	// also over a user-initiated stop() queued in between blocks, which would
	// otherwise cost a block of silence. While it is stopped, the engine is
	// parked - including over a user play() queued against the host's
	// stationary clock, which would free-run and fight the relocate below. A
	// count-in is Hydrogen-internal, not coupled to the host transport (as
	// under JACK), and keeps running.
	if ( host.bRolling ) {
		if ( m_nextState != State::Playing ) {
			setNextState( State::Playing );
		}
	}
	else if ( getState() != State::CountIn ) {
		setNextState( State::Ready );
	}

	// Follow host relocates and host loops. When the host rolls contiguously its
	// frame equals the position incrementPlayhead() already advanced us to, so
	// the common case costs nothing. Any divergence - a relocate while stopped,
	// a seek, or a loop wrap (frame jumps backwards) - is honoured by jumping to
	// the host frame. locateToFrame() reuses the existing frame<->tick math,
	// resyncs the queuing position, and emits the Relocation event.
	//
	// Tempo changes do not count as divergence. On a tempo change
	// calculateTransportOffsetOnBpmChange() moves the playhead's frame to
	// the one the current tick has at the new tempo and records the shift in
	// the tempo offset. Without it, the playhead frame is the host's
	// continuous one (like in JackDriver::updateTransport()). A tempo ramp
	// counted as relocation would recompute the tick from the host frame at
	// the current tempo only, making the playhead jump.
	if ( getState() == State::Playing || getState() == State::Ready ) {
		if ( host.nFrame !=
			 m_pPlayhead->getFrame() - m_pPlayhead->getFrameOffsetTempo() ) {
			locateToFrame( host.nFrame );
		}
	}
}

bool AudioEngine::isEndOfSongReached( std::shared_ptr<Transport> pPos ) const {
	// Under a plugin host transport never ends on its own: the host drives
	// position and looping, so loop is effectively forced on (ADR 0026). We
	// never auto-stop at the song end.
	if ( m_pHydrogen->isUnderPluginHost() ) {
		return false;
	}

	const auto pSong = m_pHydrogen->getSong();
	if ( pSong != nullptr && pSong->getMode() == Song::Mode::Song &&
		 ( pSong->getLoopMode() == Song::LoopMode::Disabled &&
		   pPos->getDoubleTick() >= m_fSongSizeInTicks ||
		   pSong->getLoopMode() == Song::LoopMode::Finishing &&
		   pPos->getDoubleTick() >= m_fSongSizeInTicks *
		   (1 + static_cast<double>(m_nLoopsDone)) ) ) {
		return true;
	}

	return false;
}

void AudioEngine::createPerTrackJackAudioPorts( std::shared_ptr<Song> pSong,
								  std::shared_ptr<Drumkit> pOldDrumkit ) {

#ifdef H2CORE_HAVE_JACK
	if ( m_pAudioDriver == nullptr ||
		 m_pHydrogen->getProcessMode() == H2Core::ProcessMode::Editor ) {
        return;
	}

	auto pJackDriver = std::dynamic_pointer_cast<JackDriver>( m_pAudioDriver );
	if ( pJackDriver != nullptr ) {
		// We have to guard this call using the special output buffer mutex to
		// avoid `JackDriver::createPerTrackAudioPorts` being called in parallel
		// to `JackDriver::clearPerTrackAudioBuffers` (called without an
		// AudioEngine lock).
		m_MutexOutputPointer.lock();

		pJackDriver->createPerTrackAudioPorts( pSong, pOldDrumkit );

		m_MutexOutputPointer.unlock();
	}
#endif
}

void AudioEngine::updateTransport( double fTick, long long nFrame,
										   std::shared_ptr<Transport> pPos,
										   Event::Trigger trigger ) {

	const auto pHydrogen = m_pHydrogen;

#if AUDIO_ENGINE_DEBUG
	AE_DEBUGLOG( QString( "[Before] fTick: %1, nFrame: %2, pos: %3" )
				.arg( fTick, 0, 'f' )
				.arg( nFrame )
				.arg( pPos->toQString( "", true ) ) );
#endif

	if ( pHydrogen->getMode() == Song::Mode::Song ) {
		updateSongTransport( fTick, nFrame, pPos, trigger );
	}
	else {  // Song::Mode::Pattern
		updatePatternTransport( fTick, nFrame, pPos, trigger );
	}

	updateBpmAndTickSize( pPos, trigger );


	// Beat - Bar (- Tick) information is a coarse grained position
	// information and might not change on small position increments.
	bool bBBTChanged = false;
	const int nBar = std::max( pPos->getColumn(), 0 ) + 1;
	if ( nBar != pPos->getBar() ) {
		pPos->setBar( nBar );
		bBBTChanged = true;
	}

	const int nBeat = static_cast<int>(
		std::floor(static_cast<float>(pPos->getPatternTickPosition()) /
				   H2Core::nTicksPerQuarter )) + 1;
	if ( pPos->getBeat() != nBeat ) {
		pPos->setBeat( nBeat );
		bBBTChanged = true;
	}

	if ( pHydrogen->getSendBbtChangeEvents() &&
		 pPos->getType() == Transport::Type::Playhead && bBBTChanged &&
		 trigger != Event::Trigger::Suppress ) {
		m_pHydrogen->getEventQueue()->pushEvent( Event::Type::BbtChanged, 0 );
	}

#if AUDIO_ENGINE_DEBUG
	AE_DEBUGLOG( QString( "[After] fTick: %1, nFrame: %2, pos: %3, frame: %4" )
				.arg( fTick, 0, 'f' )
				.arg( nFrame )
				.arg( pPos->toQString( "", true ) )
				.arg( pPos->getFrame() ) );
#endif

}

void AudioEngine::updatePatternTransport( double fTick, long long nFrame,
												  std::shared_ptr<Transport> pPos,
												  Event::Trigger trigger ) {

	auto pHydrogen = m_pHydrogen;

	pPos->setTick( fTick );
	pPos->setFrame( nFrame );
	
	const double fPatternStartTick =
		static_cast<double>(pPos->getPatternStartTick());
	const int nPatternSize = pPos->getPatternSize();

	if ( fTick == 0 && fPatternStartTick > 0 && m_state != State::Playing ) {
		// Transport was just stopped.
		pPos->setPatternStartTick( 0 );

		if ( pHydrogen->getPatternMode() == Song::PatternMode::Stacked ) {
			updatePlayingPatternsPos( pPos, trigger );
		}
	}
	else if ( fTick >= fPatternStartTick + static_cast<double>(nPatternSize) ||
			  fTick < fPatternStartTick ) {
		// Transport went past the end of the pattern or Pattern mode
		// was just activated.
		pPos->setPatternStartTick(
			pPos->getPatternStartTick() +
			static_cast<long>(std::floor( ( fTick - fPatternStartTick ) /
										  static_cast<double>(nPatternSize) )) *
			nPatternSize );

		// In stacked pattern mode we will only update the playing
		// patterns if the transport of the original pattern is looped
		// back to the beginning. This way all patterns start fresh.
		//
		// In selected pattern mode pattern change does occur
		// asynchonically by user interaction.
		if ( pHydrogen->getPatternMode() == Song::PatternMode::Stacked ) {
			updatePlayingPatternsPos( pPos, trigger );
		}
	}

	long nPatternTickPosition = static_cast<long>(std::floor( fTick )) -
		pPos->getPatternStartTick();
	if ( nPatternTickPosition > nPatternSize ) {
		nPatternTickPosition = ( static_cast<long>(std::floor( fTick ))
								 - pPos->getPatternStartTick() ) %
			nPatternSize;
	}
	pPos->setPatternTickPosition( nPatternTickPosition );
}

void AudioEngine::updateSongTransport( double fTick, long long nFrame,
											   std::shared_ptr<Transport> pPos,
											   Event::Trigger trigger ) {

#if AUDIO_ENGINE_DEBUG
	AE_DEBUGLOG( QString( "[Before] fTick: %1, nFrame: %2, m_fSongSizeInTicks: %3, pos: %4" )
				.arg( fTick, 0, 'f' )
				.arg( nFrame )
				.arg( m_fSongSizeInTicks, 0, 'f' )
				.arg( pPos->toQString( "", true ) ) );
#endif

	const auto pHydrogen = m_pHydrogen;
	const auto pSong = pHydrogen->getSong();

	pPos->setTick( fTick );
	pPos->setFrame( nFrame );

	if ( fTick < 0 ) {
		AE_ERRORLOG( QString( "[%1] Provided tick [%2] is negative!" )
				  .arg( Transport::TypeToQString( pPos->getType() ) )
				  .arg( fTick, 0, 'f' ) );
		return;
	}

	const auto nOldPatternTickPosition = pPos->getPatternTickPosition();
	int nNewColumn;
	if ( pSong == nullptr || pSong->getPatternGroupVector()->size() == 0 ) {
		// There are no patterns in song.
		pPos->setPatternStartTick( 0 );
		pPos->setPatternTickPosition( 0 );
		nNewColumn = 0;
	}
	else {
		long nPatternStartTick;
		nNewColumn = pHydrogen->getColumnForTick(
			std::floor( fTick ), pSong->isLoopEnabled(), &nPatternStartTick );
		pPos->setPatternStartTick( nPatternStartTick );

		// While the current tick position is constantly increasing,
		// m_nPatternStartTick is only defined between 0 and
		// m_fSongSizeInTicks. We will take care of the looping next.
		if ( nNewColumn == -1 ) {
			// Loop mode is not activated and the new position lies beyond the
			// end of the song. We jump to the beginning to indicated transport
			// is "finished".
			pPos->setPatternTickPosition( 0 );
		}
		else if ( fTick >= m_fSongSizeInTicks && m_fSongSizeInTicks != 0 ) {
			pPos->setPatternTickPosition(
				std::fmod( std::floor( fTick ) - nPatternStartTick,
						   m_fSongSizeInTicks ) );
		}
		else {
			pPos->setPatternTickPosition( std::floor( fTick ) - nPatternStartTick );
		}
	}

	// Check whether transport was looped
	if ( pPos->getType() == Transport::Type::Playhead &&
		 pSong->getLoopMode() == Song::LoopMode::Enabled &&
		 ( pPos->getColumn() > nNewColumn ||
		   ( pPos->getColumn() == nNewColumn && nNewColumn == 0 &&
			 nOldPatternTickPosition > pPos->getPatternTickPosition() ) ) ) {
		m_nLastLoopFrame =
			nFrame - Transport::computeFrame(
				pPos->getPatternTickPosition(), pPos->getTickSize() ) -
			pPos->getFrameOffsetTempo();
	}

	// Update pattern
	if ( pPos->getColumn() != nNewColumn ) {
		pPos->setColumn( nNewColumn );

		updatePlayingPatternsPos( pPos, trigger );

		if ( pPos->getType() == Transport::Type::Playhead ) {
			if ( trigger == Event::Trigger::Suppress ) {
				handleSelectedPattern( trigger  );
			}
			else {
				handleSelectedPattern( Event::Trigger::Force );
			}
				}
	}

#if AUDIO_ENGINE_DEBUG
	AE_DEBUGLOG( QString( "[After] fTick: %1, nFrame: %2, m_fSongSizeInTicks: %3, pos: %4, frame: %5" )
				.arg( fTick, 0, 'f' )
				.arg( nFrame )
				.arg( m_fSongSizeInTicks, 0, 'f' )
				.arg( pPos->toQString( "", true ) )
				.arg( pPos->getFrame() ) );
#endif

}

void AudioEngine::startCountIn() {
	setState( State::CountIn );
	setNextState( State::CountIn );

	m_nCountInMetronomeTicks = -1;
	m_nCountInFrameOffset = 0;
	m_nRealtimeFrameScaled = m_nRealtimeFrame;
	m_fCountInTickSizeStart = m_pPlayhead->getTickSize();

	// Count in as many frames as the longest active pattern.
	if ( m_pPlayhead->getPlayingPatterns() != nullptr &&
		 m_pPlayhead->getPlayingPatterns()->size() > 0 ) {
		m_fCountInTickInterval = m_pPlayhead->getPlayingPatterns()
			->longestPatternLength();
	}
	else {
		m_fCountInTickInterval = 4 * H2Core::nTicksPerQuarter;
	}
}

void AudioEngine::updateBpmAndTickSize( std::shared_ptr<Transport> pPos,
										Event::Trigger trigger ) {
	if ( ! ( m_state == State::Playing ||
			 m_state == State::Ready ||
			 m_state == State::CountIn ||
			 m_state == State::Testing ) ) {
		return;
	}
	
	auto pHydrogen = m_pHydrogen;
	auto pSong = pHydrogen->getSong();
	
	const float fOldBpm = pPos->getBpm();
	
	float fNewBpm = getBpmAtColumn( pPos->getColumn() );
	// If we are in Pattern mode or Timeline is not activated in Song Mode +
	// there is no external application controling tempo of Hydrogen, we are
	// free to apply a new tempo. This was set by the user either via UI or
	// MIDI/OSC message.
	const auto tempoSource = pHydrogen->getTempoSource();
	if ( ( tempoSource == Hydrogen::Tempo::Midi ||
		   tempoSource == Hydrogen::Tempo::Remote ||
		   tempoSource == Hydrogen::Tempo::Song ) &&
		 fNewBpm != m_fNextBpm ) {
		fNewBpm = m_fNextBpm;
	}

	if ( fNewBpm != fOldBpm ) {
		pPos->setBpm( fNewBpm );
		if ( pPos->getType() == Transport::Type::Playhead ) {
			if ( trigger != Event::Trigger::Suppress ) {
				m_pHydrogen->getEventQueue()->pushEvent(
					Event::Type::TempoChanged, 0
				);
			}

			if ( m_pHydrogen->getPreferences()->getMidiClockOutputSend() &&
				 m_pHydrogen->getProcessMode() != H2Core::ProcessMode::Editor &&
				 m_pMidiDriver != nullptr &&
				 ! m_pHydrogen->isUnderPluginHost() ) {
				// No MIDI clock out under a plugin host (ADR 0026).
				m_pMidiDriver->startMidiClockStream( fNewBpm );
			}
		}
	}

	const float fOldTickSize = pPos->getTickSize();
	const float fNewTickSize = AudioEngine::computeTickSize(
		static_cast<float>(m_pAudioDriver->getSampleRate()), fNewBpm );

	// Nothing changed - avoid recomputing
#if defined(WIN32) and !defined(WIN64)
	// For some reason two identical numbers (according to their
	// values when printing them) are not equal to each other in 32bit
	// Windows. Course graining the tick change in here will do no
	// harm except of for preventing tiny tempo changes. Integer value
	// changes should not be affected.
	if ( std::abs( fNewTickSize - fOldTickSize ) < 1e-2 ) {
#else
	if ( fNewTickSize == fOldTickSize ) {
#endif
		return;
	}

	if ( fNewTickSize == 0 ) {
		AE_ERRORLOG( QString( "[%1] Something went wrong while calculating the tick size. [oldTS: %2, newTS: %3]" )
				  .arg( Transport::TypeToQString( pPos->getType() ) )
				  .arg( fOldTickSize, 0, 'f' ).arg( fNewTickSize, 0, 'f' ) );
		return;
	}

	// The lookahead in updateNoteQueue is tempo dependent (since it
	// contains both tick and frame components). By resetting this
	// variable we allow that the next one calculated to have
	// arbitrary values.
	pPos->setLastLeadLagFactor( 0 );

#if AUDIO_ENGINE_DEBUG
	AE_DEBUGLOG(QString( "[%1] [%7,%8] sample rate: %2, tick size: %3 -> %4, bpm: %5 -> %6" )
			 .arg( Transport::TypeToQString( pPos->getType() ) )
			 .arg( static_cast<float>(m_pAudioDriver->getSampleRate()))
			 .arg( fOldTickSize, 0, 'f' )
			 .arg( fNewTickSize, 0, 'f' )
			 .arg( fOldBpm, 0, 'f' )
			 .arg( pPos->getBpm(), 0, 'f' )
			 .arg( pPos->getFrame() )
			 .arg( pPos->getDoubleTick(), 0, 'f' ) );
#endif
	
	pPos->setTickSize( fNewTickSize );
	
	calculateTransportOffsetOnBpmChange( pPos, fOldTickSize, fNewTickSize );
}

void AudioEngine::calculateTransportOffsetOnBpmChange(
	std::shared_ptr<Transport> pPos,
	float fTickSizeOld,
	float fTickSizeNew
 ) {

	// If we deal with a single speed for the whole song, the frames
	// since the beginning of the song are tempo-dependent and have to
	// be recalculated.
	const long long nNewFrame =
		Transport::computeFrameFromTick( pPos->getDoubleTick(),
												 &pPos->m_fTickMismatch, 0,
												 m_pHydrogen );
	pPos->setFrameOffsetTempo( nNewFrame - pPos->getFrame() +
							   pPos->getFrameOffsetTempo() );

	if ( m_bLookaheadApplied ) {
			// if ( m_fLastTickEnd != 0 ) {
		const long long nNewLookahead = AudioEngine::getLeadLagInFrames(
			pPos->getDoubleTick(), m_pHydrogen ) + AudioEngine::nMaxTimeHumanize + 1;
		const double fNewTickEnd = Transport::computeTickFromFrame(
			nNewFrame + nNewLookahead, 0, m_pHydrogen ) +
			pPos->getTickMismatch();
		pPos->setTickOffsetQueuing( fNewTickEnd - m_fLastTickEnd );

#if AUDIO_ENGINE_DEBUG
		AE_DEBUGLOG( QString( "[%1 : [%2] timeline] old frame: %3, new frame: %4, tick: %5, nNewLookahead: %6, pPos->getFrameOffsetTempo(): %7, pPos->getTickOffsetQueuing(): %8, fNewTickEnd: %9, m_fLastTickEnd: %10" )
				  .arg( Transport::TypeToQString( pPos->getType() ) )
				  .arg( m_pHydrogen->isTimelineEnabled() )
				  .arg( pPos->getFrame() )
				  .arg( nNewFrame )
				  .arg( pPos->getDoubleTick(), 0, 'f' )
				  .arg( nNewLookahead )
				  .arg( pPos->getFrameOffsetTempo() )
				  .arg( pPos->getTickOffsetQueuing(), 0, 'f' )
				  .arg( fNewTickEnd, 0, 'f' )
				  .arg( m_fLastTickEnd, 0, 'f' )
				  );
#endif
		
	}

	// Happens when the Timeline was either toggled or tempo
	// changed while the former was deactivated.
	if ( pPos->getFrame() != nNewFrame ) {
		pPos->setFrame( nNewFrame );
	}

	if ( pPos->getType() == Transport::Type::Playhead ) {
		if ( getState() == State::CountIn &&
			 std::abs( fTickSizeOld - fTickSizeNew ) > 1e-2 ) {
			m_nRealtimeFrameScaled *= fTickSizeNew / fTickSizeOld;
			m_nCountInEndFrame *= fTickSizeNew / fTickSizeOld;
		}

		handleTempoChange();
	}
}

void AudioEngine::clearAudioBuffers( uint32_t nFrames )
{
	if ( m_pHydrogen->getProcessMode() == H2Core::ProcessMode::Editor ) {
		// For the mirror engine this is a no-op as neither the peaks nor the
		// audio buffer would ever be used.
		return;
	}
	m_MutexOutputPointer.lock();
	float *pBuffer_L, *pBuffer_R;

	// clear main out Left and Right
	if ( m_pAudioDriver != nullptr ) {
		pBuffer_L = m_pAudioDriver->getOut_L();
		pBuffer_R = m_pAudioDriver->getOut_R();
		assert( pBuffer_L != nullptr && pBuffer_R != nullptr );
		memset( pBuffer_L, 0, nFrames * sizeof( float ) );
		memset( pBuffer_R, 0, nFrames * sizeof( float ) );
	}
	
#ifdef H2CORE_HAVE_JACK
	auto pJackDriver =
		std::dynamic_pointer_cast<JackDriver>( m_pAudioDriver );
	if ( pJackDriver != nullptr ) {
		pJackDriver->clearPerTrackAudioBuffers( nFrames );
	}
#endif

	// Plugin output buses are host-owned and mixed into additively by the
	// sampler, so they must be zeroed each block too (ADR 0019).
	{
		auto pPluginDriver =
			std::dynamic_pointer_cast<PluginAudioDriver>( m_pAudioDriver );
		if ( pPluginDriver != nullptr ) {
			pPluginDriver->clearBusBuffers( nFrames );
		}
	}

	m_MutexOutputPointer.unlock();
}

std::shared_ptr<AudioDriver> AudioEngine::createAudioDriver(
	const Preferences::AudioDriver& driver,
	Event::Trigger trigger
)
{
	auto driverSane = driver;
	if ( m_pHydrogen->getProcessMode() == H2Core::ProcessMode::Editor &&
		 driver != Preferences::AudioDriver::Disk ) {
		driverSane = Preferences::AudioDriver::Null;
		AE_INFOLOG( "Creating Software driver" );
	}
	else {
		AE_INFOLOG( QString( "Creating driver [%1]" )
					.arg( Preferences::audioDriverToQString( driver ) ) );
	}


	const auto pPref = m_pHydrogen->getPreferences();
	auto pHydrogen = m_pHydrogen;
	auto pSong = pHydrogen->getSong();
	std::shared_ptr<AudioDriver> pAudioDriver = nullptr;

	if ( driverSane == Preferences::AudioDriver::Oss ) {
		pAudioDriver = std::make_shared<OssDriver>( m_pHydrogen, m_AudioProcessCallback );
	}
	else if ( driverSane == Preferences::AudioDriver::Jack ) {
#ifdef H2CORE_HAVE_JACK
		auto pJackDriver =
			std::dynamic_pointer_cast<JackDriver>( m_pMidiDriver );
		if ( pJackDriver != nullptr &&
			 pJackDriver->getMode() == JackDriver::Mode::Combined &&
			 pJackDriver->isActive() ) {
			INFOLOG( "Reusing JACK MIDI driver as audio driver." );
			return std::static_pointer_cast<AudioDriver>( pJackDriver );
		}
		else {
			pAudioDriver = std::make_shared<JackDriver>(
				m_pHydrogen,
				m_AudioProcessCallback,
				pPref->m_midiDriver == Preferences::MidiDriver::Jack
					? JackDriver::Mode::Combined
					: JackDriver::Mode::Audio
			);
		}
#else
		pAudioDriver = std::make_shared<JackDriver>(
			m_pHydrogen, m_AudioProcessCallback, JackDriver::Mode::Audio
		);
#endif
	}
	else if ( driverSane == Preferences::AudioDriver::Alsa ) {
		pAudioDriver =
			std::make_shared<AlsaAudioDriver>( m_pHydrogen, m_AudioProcessCallback );
	}
	else if ( driverSane == Preferences::AudioDriver::PortAudio ) {
		pAudioDriver =
			std::make_shared<PortAudioDriver>( m_pHydrogen, m_AudioProcessCallback );
	}
	else if ( driverSane == Preferences::AudioDriver::CoreAudio ) {
		pAudioDriver =
			std::make_shared<CoreAudioDriver>( m_pHydrogen, m_AudioProcessCallback );
	}
	else if ( driverSane == Preferences::AudioDriver::PulseAudio ) {
		pAudioDriver =
			std::make_shared<PulseAudioDriver>( m_pHydrogen, m_AudioProcessCallback );
	}
	else if ( driverSane == Preferences::AudioDriver::Fake ) {
		// Self-clocked software driver with scratch output (ADR 0031; the former
		// FakeAudioDriver) — profiling and unit tests.
		pAudioDriver = std::make_shared<SoftwareDriver>(
			m_pHydrogen, m_AudioProcessCallback, /*bProducesAudio=*/true );
	}
	else if ( driverSane == Preferences::AudioDriver::Disk ) {
		pAudioDriver =
			std::make_shared<DiskWriterDriver>( m_pHydrogen, m_AudioProcessCallback );
	}
	else if ( driverSane == Preferences::AudioDriver::Plugin ) {
		pAudioDriver =
			std::make_shared<PluginAudioDriver>( m_pHydrogen, m_AudioProcessCallback );
	}
	else {
		AE_WARNINGLOG( "Falling back to pure software driverUnknown driver" );
		// Headless software driver (ADR 0031): clocks the engine (transport, notes,
		// MIDI) but delivers no audio to a real sink. The former inert StubAudioDriver;
		// also the audio-device-failure fallback (below) and the editor mirror.
		pAudioDriver = std::make_shared<SoftwareDriver>(
			m_pHydrogen, m_AudioProcessCallback, /*bProducesAudio=*/false );
	}

	if ( pAudioDriver == nullptr ) {
		AE_INFOLOG( QString( "Unable to create driver [%1]" )
				.arg( Preferences::audioDriverToQString( driverSane ) ) );
		return nullptr;
	}

	// Initialize the audio driver
	int nRes = pAudioDriver->init( pPref->m_nBufferSize );
	if ( nRes != 0 ) {
		AE_ERRORLOG(
			QString( "Error code [%2] while initializing audio driver [%1]." )
				.arg( Preferences::audioDriverToQString( driverSane ) )
				.arg( nRes )
		);
		return nullptr;
	}

	this->lock( RIGHT_HERE );
	m_MutexOutputPointer.lock();

	// Some audio drivers require to be already registered in the
	// AudioEngine while being connected.
	m_pAudioDriver = pAudioDriver;

	if ( pSong != nullptr ) {
		setState( State::Ready );
	} else {
		setState( State::Prepared );
	}

	// Unlocking earlier might execute the jack process() callback before we
	// are fully initialized.
	m_MutexOutputPointer.unlock();
	this->unlock();
	
	nRes = m_pAudioDriver->connect();
	if ( nRes != 0 ) {
		raiseError( Hydrogen::ERROR_STARTING_DRIVER );
		AE_ERRORLOG(
			QString( "Error code [%2] while connecting audio driver [%1]." )
				.arg( Preferences::audioDriverToQString( driverSane ) )
				.arg( nRes )
		);

		this->lock( RIGHT_HERE );
		m_MutexOutputPointer.lock();
		
		m_pAudioDriver = nullptr;
		
		m_MutexOutputPointer.unlock();
		this->unlock();

		return nullptr;
	}

	auto pJackDriver = std::dynamic_pointer_cast<JackDriver>( m_pAudioDriver );
	if ( pSong != nullptr && pJackDriver != nullptr ) {
		pHydrogen->renamePerTrackJackAudioPorts( pSong, nullptr );
	}

	lock( RIGHT_HERE );

#ifdef H2CORE_HAVE_JACK
	if ( pJackDriver != nullptr &&
		 pJackDriver->getMode() == JackDriver::Mode::Combined ) {
		INFOLOG( "Reusing JACK audio driver as MIDI driver." );
		if ( m_pMidiDriver != nullptr ) {
			WARNINGLOG(
				"MIDI driver still active. Replacing it with combined "
				"JackDriver."
			);
			m_pMidiDriver->stopMidiClockStream();
			m_pMidiDriver->close();
		}
		m_pMidiDriver = pJackDriver;

        // trigger is not checked on purpose.
		m_pHydrogen->getEventQueue()->pushEvent(
			Event::Type::MidiDriverChanged, 0
		);
	}
#endif

	if ( pSong != nullptr ) {
		handleDriverChange();
	}
	unlock();

	if ( trigger != Event::Trigger::Suppress ) {
		m_pHydrogen->getEventQueue()->pushEvent( Event::Type::AudioDriverChanged, 0 );
	}

	return pAudioDriver;
}

void AudioEngine::startAudioDriver( Event::Trigger trigger ) {
	AE_INFOLOG("");
	const auto pPref = m_pHydrogen->getPreferences();
	
	if ( getState() != State::Initialized ) {
		AE_ERRORLOG( QString( "Audio engine is not in State::Initialized but [%1]" )
				  .arg( AudioEngine::StateToQString( getState() ) ) );
		return;
	}

#ifdef H2CORE_HAVE_JACK
	auto pJackDriver = std::dynamic_pointer_cast<JackDriver>( m_pMidiDriver );
	if ( pJackDriver != nullptr &&
		 pJackDriver->getMode() == JackDriver::Mode::Combined &&
		 pJackDriver->isActive() ) {
		INFOLOG( "Reusing JACK MIDI driver as audio driver." );
		m_pAudioDriver = std::static_pointer_cast<AudioDriver>( pJackDriver );

		if ( trigger != Event::Trigger::Suppress ) {
			m_pHydrogen->getEventQueue()->pushEvent(
				Event::Type::AudioDriverChanged, 0
			);
		}
		return;
	}
	else
#endif
		if ( m_pAudioDriver !=
			 nullptr ) {  // check if audio driver is still alive
		AE_ERRORLOG( "The audio driver is still alive" );
	}

	const auto audioDriver = pPref->m_audioDriver;

	if ( audioDriver != Preferences::AudioDriver::Auto ) {
		createAudioDriver( audioDriver, Event::Trigger::Suppress );
	}
	else {
		std::shared_ptr<AudioDriver> pAudioDriver;
		for ( const auto& ddriver : Preferences::getSupportedAudioDrivers() ) {
			if ( ( pAudioDriver =
					   createAudioDriver( ddriver, Event::Trigger::Suppress )
				 ) != nullptr ) {
				break;
			}
		}
	}

	if ( m_pAudioDriver == nullptr ) {
		AE_ERRORLOG( QString( "Couldn't start audio driver [%1], falling back to pure software driver" )
				  .arg( Preferences::audioDriverToQString( audioDriver ) ) );
		createAudioDriver( Preferences::AudioDriver::Null,
						   Event::Trigger::Suppress );
	}

	if ( trigger != Event::Trigger::Suppress ) {
		m_pHydrogen->getEventQueue()->pushEvent( Event::Type::AudioDriverChanged, 0 );
	}

	AE_INFOLOG("done");
}

void AudioEngine::stopAudioDriver( Event::Trigger trigger )
{
	AE_INFOLOG( "" );

	this->lock( RIGHT_HERE );

	if ( m_state == State::Playing ) {
		this->stopPlayback();
	}

	if ( m_state != State::Prepared &&
		 m_state != State::Ready &&
		 m_state != State::CountIn ) {
		AE_ERRORLOG( QString( "Audio engine is not in unsupported [%1]" )
				  .arg( AudioEngine::StateToQString( m_state ) ) );
		this->unlock();
		return;
	}

	setState( State::Initialized );

	bool bCombinedDriver = false;
	if ( m_pAudioDriver != nullptr ) {
#ifdef H2CORE_HAVE_JACK
		auto pJackDriver =
			std::dynamic_pointer_cast<JackDriver>( m_pAudioDriver );
		if ( pJackDriver != nullptr &&
			 pJackDriver->getMode() == JackDriver::Mode::Combined ) {
			bCombinedDriver = true;
		}
#endif
		m_pAudioDriver->disconnect();
		m_MutexOutputPointer.lock();
		m_pAudioDriver = nullptr;
		if ( bCombinedDriver ) {
			m_pMidiDriver = nullptr;
		}
		m_MutexOutputPointer.unlock();
	}

	this->unlock();

	if ( trigger != Event::Trigger::Suppress ) {
		m_pHydrogen->getEventQueue()->pushEvent(
			Event::Type::AudioDriverChanged, 0
		);

		if ( bCombinedDriver ) {
			m_pHydrogen->getEventQueue()->pushEvent(
				Event::Type::MidiDriverChanged, 0
			);
		}
	}

	AE_INFOLOG( "done" );
}

void AudioEngine::startMidiDriver( Event::Trigger trigger ) {
	AE_INFOLOG("");
	const auto pPref = m_pHydrogen->getPreferences();

#ifdef H2CORE_HAVE_JACK
	auto pJackDriver = std::dynamic_pointer_cast<JackDriver>( m_pAudioDriver );
	if ( pJackDriver != nullptr &&
		 pJackDriver->getMode() == JackDriver::Mode::Combined &&
		 pJackDriver->isActive() ) {
		INFOLOG( "Reusing JACK audio driver as MIDI driver." );
		m_pMidiDriver = std::static_pointer_cast<MidiBaseDriver>( pJackDriver );

		if ( trigger != Event::Trigger::Suppress ) {
			m_pHydrogen->getEventQueue()->pushEvent(
				Event::Type::MidiDriverChanged, 0
			);
		}

		return;
	}
	else
#endif
		if ( m_pMidiDriver != nullptr ) {
		AE_ERRORLOG( "The MIDI driver is still active" );
	}

	this->lock( RIGHT_HERE );

	auto driverSane = pPref->m_midiDriver;
	if ( m_pHydrogen->getProcessMode() == H2Core::ProcessMode::Editor ) {
		driverSane = Preferences::MidiDriver::None;
	}

	if ( driverSane == Preferences::MidiDriver::Alsa ) {
#ifdef H2CORE_HAVE_ALSA
		m_pMidiDriver = std::make_shared<AlsaMidiDriver>( m_pHydrogen );
		m_pMidiDriver->open();
#endif
	}
	else if ( driverSane == Preferences::MidiDriver::PortMidi ) {
#ifdef H2CORE_HAVE_PORTMIDI
		m_pMidiDriver = std::make_shared<PortMidiDriver>( m_pHydrogen );
		m_pMidiDriver->open();
#endif
	}
	else if ( driverSane == Preferences::MidiDriver::CoreMidi ) {
#ifdef H2CORE_HAVE_COREMIDI
		m_pMidiDriver = std::make_shared<CoreMidiDriver>( m_pHydrogen );
		m_pMidiDriver->open();
#endif
	}
	else if ( driverSane == Preferences::MidiDriver::Jack ) {
#ifdef H2CORE_HAVE_JACK
		if ( pPref->m_audioDriver == Preferences::AudioDriver::Jack ) {
			auto pJackDriver = std::make_shared<JackDriver>(
				m_pHydrogen, m_AudioProcessCallback, JackDriver::Mode::Combined
			);
			pJackDriver->open();
			m_pMidiDriver = pJackDriver;

			INFOLOG( "Reusing JACK MIDI driver as audio driver." );
			if ( m_pAudioDriver != nullptr ) {
				WARNINGLOG(
					"Audio driver still active. Replacing it with combined "
					"JackDriver."
				);
				m_pAudioDriver->disconnect();
				m_pAudioDriver = nullptr;
			}
			m_MutexOutputPointer.lock();
			m_pAudioDriver = pJackDriver;
			m_MutexOutputPointer.unlock();
			if ( m_pHydrogen->getSong() != nullptr ) {
				setState( State::Ready );
			}
			else {
				setState( State::Prepared );
			}

			if ( trigger != Event::Trigger::Suppress ) {
				m_pHydrogen->getEventQueue()->pushEvent(
					Event::Type::AudioDriverChanged, 0
				);
			}
		}
		else {
			ERRORLOG(
				"JACK-MIDI can only be used when selecting JACK audio as well!"
			)
		}
#endif
	}
	else if ( driverSane == Preferences::MidiDriver::LoopBack ) {
		// Seldomly the very slow AppVeyor blocked forever when switching
		// drivers. We did introduce a timeout in open() and make several
		// attempts to start the loop back driver.
		for ( int ii = 0; ii < 3; ++ii ) {
			m_pMidiDriver = std::make_shared<LoopBackMidiDriver>( m_pHydrogen );
			m_pMidiDriver->open();
			if ( m_pMidiDriver->isInputActive() ) {
				// Driver did start successfully.
				break;
			}
			// There was a problem. Start over or make the driver creation fail.
			m_pMidiDriver = nullptr;
		}
	}
	else if ( driverSane == Preferences::MidiDriver::Plugin ) {
		// Host-driven MIDI: events are injected per process block (ADR 0013).
		m_pMidiDriver = std::make_shared<PluginMidiDriver>( m_pHydrogen );
		m_pMidiDriver->open();
	}

	this->unlock();

	if ( trigger != Event::Trigger::Suppress ) {
		m_pHydrogen->getEventQueue()->pushEvent( Event::Type::MidiDriverChanged, 0 );
	}

	AE_INFOLOG("done");
}

void AudioEngine::stopMidiDriver( Event::Trigger trigger )
{
	AE_INFOLOG( "" );

	this->lock( RIGHT_HERE );

	bool bCombinedDriver = false;
	if ( m_pMidiDriver != nullptr ) {
#ifdef H2CORE_HAVE_JACK
		auto pJackDriver =
			std::dynamic_pointer_cast<JackDriver>( m_pAudioDriver );
		if ( pJackDriver != nullptr &&
			 pJackDriver->getMode() == JackDriver::Mode::Combined ) {
			bCombinedDriver = true;
		}
#endif
		m_pMidiDriver->stopMidiClockStream();
		m_pMidiDriver->close();
		m_MutexOutputPointer.lock();
		m_pMidiDriver = nullptr;
		if ( bCombinedDriver ) {
            setState( State::Initialized );
			m_pAudioDriver = nullptr;
		}
		m_MutexOutputPointer.unlock();
	}

	this->unlock();

	if ( trigger != Event::Trigger::Suppress ) {
		m_pHydrogen->getEventQueue()->pushEvent( Event::Type::MidiDriverChanged, 0 );
        if ( bCombinedDriver ) {
			m_pHydrogen->getEventQueue()->pushEvent(
				Event::Type::AudioDriverChanged, 0
			);
        }
	}

	AE_INFOLOG("done");
}

void AudioEngine::handleLoopModeChanged() {
	auto pSong = m_pHydrogen->getSong();
	if ( pSong != nullptr &&
		 pSong->getLoopMode() == Song::LoopMode::Finishing ) {
		m_nLoopsDone = static_cast<int>(std::floor(
			m_pPlayhead->getDoubleTick() / m_fSongSizeInTicks ));

		double f;
		const auto nSongSizeInFrames = Transport::computeFrameFromTick(
			m_fSongSizeInTicks, &f, 0, m_pHydrogen );
		m_nLastLoopFrame = m_nLoopsDone * nSongSizeInFrames;
	}
}

void AudioEngine::handleDriverChange() {

	if ( m_pHydrogen->getSong() == nullptr ) {
		AE_WARNINGLOG( "no song set yet" );
		return;
	}
	
	handleTimelineChange();
}

float AudioEngine::getBpmAtColumn( int nColumn ) {

	auto pHydrogen = m_pHydrogen;
	auto pAudioEngine = this;
	auto pSong = pHydrogen->getSong();

	if ( pSong == nullptr ) {
		AE_WARNINGLOG( "no song set yet" );
		return MIN_BPM;
	}

	if ( pHydrogen->getProcessMode() == H2Core::ProcessMode::Editor ) {
		// The mirror engine does not own any audio/MIDI drivers or external
		// tempo sources. The playhead BPM was set from the authoritative
		// engine's telemetry by EditorStateMirror::applyTransportSnapshot()
		// (ADR 0016/0030). No per-cycle IPC — just a local read.
		return pAudioEngine->getPlayhead()->getBpm();
	}

	float fBpm = pAudioEngine->getPlayhead()->getBpm();

	if ( pHydrogen->isUnderPluginHost() ) {
		// Hydrogen runs as a plugin: the host transport broadcasts tempo, which
		// takes precedence over everything else - including the Timeline (ADR
		// 0013). Until the host has provided a tempo we keep the current one.
		auto pPluginDriver = std::dynamic_pointer_cast<PluginAudioDriver>(
			pAudioEngine->getAudioDriver() );
		if ( pPluginDriver != nullptr ) {
			const auto& host = pPluginDriver->getHostTransport();
			if ( host.bValid && host.fBpm > 0 ) {
				fBpm = static_cast<float>( host.fBpm );
			}
		}
		return fBpm;
	}

	if ( pHydrogen->getJackTimebaseState() == JackDriver::Timebase::Listener ) {
#ifdef H2CORE_HAVE_JACK
		// Hydrogen is using the BPM broadcasted by the JACK
		// server. This one does solely depend on external
		// applications and will NOT be stored in the Song.
		auto pJackDriver = std::dynamic_pointer_cast<JackDriver>(
			pAudioEngine->getAudioDriver()
		);
		if ( pJackDriver != nullptr &&
			 pJackDriver->getMode() != JackDriver::Mode::None ) {
			const float fJackTimebaseBpm =
				pJackDriver->getTimebaseControllerBpm();
			if ( fBpm != fJackTimebaseBpm ) {
#if AUDIO_ENGINE_DEBUG
				AE_DEBUGLOG( QString( "Tempo update by the JACK server [%1]" )
								 .arg( fJackTimebaseBpm ) );
#endif
				fBpm = fJackTimebaseBpm;
			}
		}
		else
#endif
		{
			AE_ERRORLOG( "Unable to retrieve tempo from JACK server" );
		}
	}
	else if ( pHydrogen->getPreferences()->getMidiClockInputHandling() ) {
		// Change in speed due to incoming MIDI clock messages.
		if ( pAudioEngine->getNextBpm() != fBpm ) {
#if AUDIO_ENGINE_DEBUG
			AE_DEBUGLOG( QString( "BPM changed via MIDI clock [%1] -> [%2]." )
					  .arg( fBpm ).arg( pAudioEngine->getNextBpm() ) );
			// We do not return AudioEngine::m_fNextBpm since it is considered
			// transient until applied in updateBpmAndTickSize(). It's not the
			// current tempo.
#endif
		}
	}
	else if ( pSong->getIsTimelineActivated() &&
			  pHydrogen->getMode() == Song::Mode::Song ) {

		const float fTimelineBpm = pSong->getTimeline()->getTempoAtColumn( nColumn, pHydrogen );
		if ( fTimelineBpm != fBpm ) {
#if AUDIO_ENGINE_DEBUG
			AE_DEBUGLOG( QString( "Set tempo to timeline value [%1]")
						 .arg( fTimelineBpm ) );
#endif
			fBpm = fTimelineBpm;
		}
	}
	else {
		// Change in speed due to user interaction with the BPM widget
		// or corresponding MIDI or OSC events.
		if ( pAudioEngine->getNextBpm() != fBpm ) {
#if AUDIO_ENGINE_DEBUG
			AE_DEBUGLOG( QString( "BPM changed via Widget, OSC, or MIDI from [%1] to [%2]." )
					  .arg( fBpm ).arg( pAudioEngine->getNextBpm() ) );
			// We do not return AudioEngine::m_fNextBpm since it is considered
			// transient until applied in updateBpmAndTickSize(). It's not the
			// current tempo.
#endif
		}
	}
	return fBpm;
}

void AudioEngine::raiseError( unsigned nErrorCode )
{
	m_pHydrogen->getEventQueue()->pushEvent( Event::Type::Error, nErrorCode );
}

void AudioEngine::handleSelectedPattern( Event::Trigger trigger ) {
	
	const auto pHydrogen = m_pHydrogen;
	const auto pSong = pHydrogen->getSong();
	
	if ( pSong != nullptr && pHydrogen->isPatternEditorLocked() ) {

		// Default value is used to deselect the current pattern in
		// case none was found.
		int nPatternNumber = -1;

		const int nColumn = std::max( m_pPlayhead->getColumn(), 0 );
		if ( nColumn < (*pSong->getPatternGroupVector()).size() ) {

			const auto pPatternList = pSong->getPatternList();
			if ( pPatternList != nullptr ) {

				const auto pColumn = ( *pSong->getPatternGroupVector() )[ nColumn ];

				int nIndex;
				for ( const auto& pattern : *pColumn ) {
					nIndex = pPatternList->index( pattern );

					if ( nIndex > nPatternNumber ) {
						nPatternNumber = nIndex;
					}
				}
			}
		}

		pHydrogen->setSelectedPatternNumber( nPatternNumber, true, trigger );
	}
}

void AudioEngine::handleSongModeChanged( Event::Trigger trigger ) {
	const auto pSong = m_pHydrogen->getSong();
	if ( pSong == nullptr ) {
		AE_ERRORLOG( "no song set" );
		return;
	}

	m_fSongSizeInTicks = pSong->lengthInTicks();
	reset( true, trigger );
	setNextBpm( pSong->getBpm() );
}

void AudioEngine::processPlayNotes( unsigned long nframes )
{
	ASSERT_NO_EDITOR_MODE( m_pHydrogen );

	Hydrogen* pHydrogen = m_pHydrogen;
	std::shared_ptr<Song> pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		return;
	}

	const long long nFrame = getCurrentFrame();

	while ( !m_songNoteQueue.empty() ) {
		auto pNote = m_songNoteQueue.top();
		if ( pNote == nullptr || pNote->getInstrument() == nullptr ) {
			m_songNoteQueue.pop();
			continue;
		}

		const long long nNoteStartInFrames = pNote->getNoteStart();

#if AUDIO_ENGINE_DEBUG
		AE_DEBUGLOG( QString( "m_pPlayhead->getDoubleTick(): %1, m_pPlayhead->getFrame(): %2, nframes: %3, " )
				  .arg( m_pPlayhead->getDoubleTick() )
				  .arg( m_pPlayhead->getFrame() )
				  .arg( nframes )
				  .append( pNote->toQString( "", true ) ) );
#endif

		if ( nNoteStartInFrames < nFrame + static_cast<long long>(nframes) ) {

			float fNoteProbability = pNote->getProbability();
			if ( fNoteProbability != 1. ) {
				// Current note is skipped with a certain probability.
				if ( fNoteProbability < (float) rand() / (float) RAND_MAX ) {
					m_songNoteQueue.pop();
					pNote->getInstrument()->dequeue( pNote );
					continue;
				}
			}

			/*
			 * Check if the current instrument has the property "Stop-Note" set.
			 * If yes, a NoteOff note is generated automatically after each note.
			 */
			auto pNoteInstrument = pNote->getInstrument();
			if ( pNoteInstrument->isStopNotes() ){
				auto pOffNote = std::make_shared<Note>( pNoteInstrument );
				pOffNote->setNoteOff( true );
				m_pSampler->noteOn( pOffNote );
			}

			if ( sameObject( pNoteInstrument, m_pMetronomeInstrument ) ) {
				m_pHydrogen->getEventQueue()->pushEvent(
					Event::Type::Metronome,
					pNote->getKey() == Note::KeyDefault ? 1 : 0
				);
			}

			if ( m_pSampler->noteOn( pNote ) ) {
				// Check whether the instrument is part of the current drumkit
				// (and shown in the Mixer).
				const int nInstrument =
					pSong->getDrumkit()->getInstruments()->index(
						pNote->getInstrument()
					);

				if ( nInstrument != -1 ) {
					m_pHydrogen->getEventQueue()->pushEvent(
						Event::Type::NoteRender, nInstrument
					);
				}
			}
			m_songNoteQueue.pop();
			pNote->getInstrument()->dequeue( pNote );

			continue;
		} else {
			// this note will not be played
			break;
		}
	}
}

void AudioEngine::clearNoteQueues( std::shared_ptr<Instrument> pInstrument )
{
	// notes in the song queue. Attention: their instruments are enqueued.
	if ( pInstrument == nullptr ) {
		// delete all copied notes in the note queues
		while ( !m_songNoteQueue.empty() ) {
			auto pNote = m_songNoteQueue.top();
			if ( pNote != nullptr ) {
				if ( pNote->getInstrument() != nullptr ) {
					pNote->getInstrument()->dequeue( pNote );
				}
			}
			m_songNoteQueue.pop();
		}
	}
	else {
		// delete just notes of a particular instrument
		//
		// AFAICS we can not erase from m_songNoteQueue since it is a priority
		// queue. Instead, we construct it anew.
		std::vector<std::shared_ptr<Note>> notes;
		for ( ; ! m_songNoteQueue.empty(); m_songNoteQueue.pop() ) {
			auto ppNote = m_songNoteQueue.top();
			if ( ppNote == nullptr || ppNote->getInstrument() == nullptr ||
				 sameObject( ppNote->getInstrument(), pInstrument ) ) {
				if ( ppNote->getInstrument() != nullptr ) {
					ppNote->getInstrument()->dequeue( ppNote );
				}
			}
			else {
				// We keep this one
				notes.push_back( ppNote );
			}
		}
		for ( auto& ppNote : notes ) {
			m_songNoteQueue.push( ppNote );
		}

	}

	// Notes of MIDI note queue (no instrument enqueued in here).
	for ( auto it = m_midiNoteQueue.begin(); it != m_midiNoteQueue.end(); ) {
		auto ppNote = *it;
		if ( ppNote == nullptr || ppNote->getInstrument() == nullptr ||
			 ( pInstrument == nullptr ||
			   sameObject( ppNote->getInstrument(), pInstrument ) ) ) {
			it = m_midiNoteQueue.erase( it );
		}
		else {
			++it;
		}
	}
}

int AudioEngine::audioEngine_process( uint32_t nframes, void* arg )
{
	// P3 host seam (ADR 0015): the owning Hydrogen is threaded through the
	// driver's process-callback arg, so each instance's callback drives its own
	// engine. Every driver that invokes the callback (JACK/ALSA/PortAudio/Pulse/
	// CoreAudio/OSS/Fake/DiskWriter) passes its instance.
	assert( arg != nullptr );
	auto pHydrogen = static_cast<Hydrogen*>( arg );
	// T1.6 (ADR 0015): route all logging emitted during this instance's audio
	// callback to its own per-instance Logger for the duration of the cycle.
	Logger::Scope loggerScope( pHydrogen->getLogger() );
	AudioEngine* pAudioEngine = pHydrogen->getAudioEngine();
	// For the JACK driver it is very important (#1867) to not do anything while
	// the JACK client is stopped/closed. Otherwise it will segfault on mutex
	// locking or message logging.
	if ( pAudioEngine->m_pAudioDriver == nullptr ||
		 ( !( pAudioEngine->getState() == AudioEngine::State::Ready ||
			  pAudioEngine->getState() == AudioEngine::State::CountIn ||
			  pAudioEngine->getState() == AudioEngine::State::Playing ) &&
		   std::dynamic_pointer_cast<JackDriver>( pAudioEngine->m_pAudioDriver
		   ) != nullptr ) ) {
		return 0;
	}

	const auto startTimePoint = Clock::now();
	const auto sDrivers = pAudioEngine->getDriverNames();

	pAudioEngine->clearAudioBuffers( nframes );

	// Calculate maximum time to wait for audio engine lock. Using the
	// last calculated processing time as an estimate of the expected
	// processing time for this frame.
	float sampleRate = static_cast<float>(pAudioEngine->m_pAudioDriver->getSampleRate());
	pAudioEngine->m_fMaxProcessTime = 1000.0 / ( sampleRate / nframes );
	float fSlackTime = pAudioEngine->m_fMaxProcessTime - pAudioEngine->m_fProcessTime;

	// If we expect to take longer than the available time to process,
	// require immediate locking or not at all: we're bound to drop a
	// buffer anyway.
	if ( fSlackTime < 0.0 ) {
		fSlackTime = 0.0;
	}

	/*
	 * The "try_lock" was introduced for Bug #164 (Deadlock after during
	 * alsa driver shutdown). The try_lock *should* only fail in rare circumstances
	 * (like shutting down drivers). In such cases, it seems to be ok to interrupt
	 * audio processing.
	 */
	if ( !pAudioEngine->tryLockFor( std::chrono::microseconds( (int)(1000.0*fSlackTime) ),
							  RIGHT_HERE ) ) {
		___ERRORLOG( QString( "[%1] Failed to lock audioEngine in allowed %2 ms, missed buffer" )
					 .arg( sDrivers ).arg( fSlackTime ) );

		if ( pAudioEngine->m_pAudioDriver != nullptr &&
			 std::dynamic_pointer_cast<DiskWriterDriver>(
				 pAudioEngine->m_pAudioDriver
			 ) != nullptr ) {
			// Returning the special return value "2" enables the disk
			// writer driver - which does not require running in
			// realtime - to repeat the processing of the current data.
			return 2;
		}

		return 0;
	}

	// Now that the engine is locked we properly check its state.
	if ( ! ( pAudioEngine->getState() == AudioEngine::State::Ready ||
			 pAudioEngine->getState() == AudioEngine::State::CountIn ||
			 pAudioEngine->getState() == AudioEngine::State::Playing ) ) {
		pAudioEngine->unlock();
		return 0;
	}

	// Sync transport with server (in case the current audio driver is
	// designed that way)
#ifdef H2CORE_HAVE_JACK
	auto pJackDriver =
		std::dynamic_pointer_cast<JackDriver>( pAudioEngine->m_pAudioDriver );
	if ( pJackDriver != nullptr ) {
		if ( pHydrogen->hasJackTransport() ) {
			pJackDriver->updateTransport();
		}

		// We separate JACK transport+audio from handling MIDI events via JACK
		// MIDI (but in production the latter will most probably be used very
		// rarely without the former).
		if ( nframes > 0 &&
			 pJackDriver->getMode() == JackDriver::Mode::Combined &&
			 pJackDriver->isActive() ) {
			pJackDriver->handleJackMidiOutput( nframes );
			pJackDriver->handleJackMidiInput( nframes );
		}
	}
#endif

	// Follow the plugin host's transport (relocate / loop) before computing this
	// block's tempo and note queue (ADR 0013, T3.3). No-op unless this instance
	// runs under a plugin host.
	if ( pHydrogen->isUnderPluginHost() ) {
		pAudioEngine->followHostTransport();
	}

	// Check whether the tempo was changed.
	pAudioEngine->updateBpmAndTickSize( pAudioEngine->m_pPlayhead );
	pAudioEngine->updateBpmAndTickSize( pAudioEngine->m_pQueuing );

	// Update the state of the audio engine depending on whether it
	// was started or stopped by the user.
	if ( pAudioEngine->m_nextState == State::Playing ) {
		if ( pAudioEngine->getState() == State::Ready ||
			 pAudioEngine->getState() == State::CountIn ) {
			if ( pHydrogen->getPreferences()->getMidiClockOutputSend() ) {
				pAudioEngine->m_pMidiDriver->waitForNextMidiClockTick();
			}
			pAudioEngine->startPlayback();
		}
		
		pAudioEngine->setRealtimeFrame(
			pAudioEngine->m_pPlayhead->getFrame() );
		pAudioEngine->m_nRealtimeFrameScaled +=
			pAudioEngine->m_pPlayhead->getFrame();
	}
	else {
		if ( pAudioEngine->getState() == State::Playing ) {
			pAudioEngine->stopPlayback();
		}
		else if ( pAudioEngine->getState() == State::CountIn &&
				  pAudioEngine->m_nextState == State::Ready ) {
			// We only move from CountIn -> Ready in here. The reverse is only
			// allowed within startCountIn().
			pAudioEngine->setState( State::Ready );
		}
		
		// go ahead and increment the realtimeframes by nFrames
		// to support our realtime keyboard and midi event timing
		pAudioEngine->setRealtimeFrame( pAudioEngine->getRealtimeFrame() +
										 static_cast<long long>(nframes) );
		pAudioEngine->m_nRealtimeFrameScaled += static_cast<long long>(nframes);
	}

	// In editor mode the mirror engine performs the overall transport
	// processing for smooth GUI updates. The the actual audio processing and
	// peak calculation is done by the authoritative engine.
	if ( pHydrogen->getProcessMode() != H2Core::ProcessMode::Editor	) {
		// always update note queue.. could come from pattern or realtime input
		// (midi, keyboard)
		pAudioEngine->updateNoteQueue( nframes );
		pAudioEngine->processAudio( nframes );
	}

	if ( pAudioEngine->getState() == AudioEngine::State::Playing ) {

		// Check whether the end of the song has been reached.
		if ( pAudioEngine->isEndOfSongReached(
				 pAudioEngine->m_pPlayhead ) ) {

			___INFOLOG( QString( "[%1] End of song received" ).arg( sDrivers ) );

			pAudioEngine->stop();
			pAudioEngine->stopPlayback();
			pAudioEngine->locate( 0 );

			// Tell GUI to move the playhead position to the beginning of
			// the song again since it only updates it in case transport
			// is rolling.
			pHydrogen->getEventQueue()->pushEvent( Event::Type::Relocation, 0 );
		}
		else {
			// We are not at the end of the song, keep rolling.
			pAudioEngine->incrementPlayhead( nframes );
		}
	}
	else if ( pAudioEngine->getState() == AudioEngine::State::CountIn ) {

		// We are done counting in.
		if ( pAudioEngine->m_nRealtimeFrameScaled > pAudioEngine->m_nCountInEndFrame ) {

			// Advance the current transport position by the number of frames
			// exceeding the end of the count in. We do this in order to provide
			// a seemless and frame-accurate count in regardless of the buffer
			// size.
			pAudioEngine->m_nCountInFrameOffset = pAudioEngine->m_nRealtimeFrameScaled -
				pAudioEngine->m_nCountInEndFrame;
			const auto nNewTransportFrame =
				pAudioEngine->getPlayhead()->getFrame() +
				pAudioEngine->m_nCountInFrameOffset;
			const auto fNewTransportTick = Transport::computeTickFromFrame(
				nNewTransportFrame, 0, pAudioEngine->m_pHydrogen );

#if AUDIO_ENGINE_DEBUG
			AE_DEBUGLOG( QString( "transport update frame: %1 -> %2, tick: %3 -> %4, m_nCountInFrameOffset: %5" )
						.arg( pAudioEngine->getPlayhead()->getFrame() )
						.arg( nNewTransportFrame )
						 .arg( pAudioEngine->getPlayhead()->getTick() )
						 .arg( fNewTransportTick )
						.arg( pAudioEngine->m_nCountInFrameOffset ) );
#endif

			// The queuing position will be left as is in order to not loose any
			// notes. (It will be behind the transport posution and only move
			// infront of it during the next processing cycle.)

#ifdef H2CORE_HAVE_JACK
			if ( pJackDriver != nullptr && pHydrogen->hasJackTransport() ) {
				// It takes a full processing cycle till JACK informs us about
				// the state change to Playing. We reset the current state in
				// here to Ready in order to ensure this section is only entered
				// once at the end of the count in.
				pAudioEngine->setState( State::Ready );
				// Tell all other JACK clients to start as well and wait for
				// the JACK server to give the signal.
				pJackDriver->locateTransport( nNewTransportFrame );
				pJackDriver->startTransport();
			}
			else
#endif
			{
				pAudioEngine->updateTransport(
					fNewTransportTick, nNewTransportFrame,
					pAudioEngine->getPlayhead(),
					Event::Trigger::Default );
				pAudioEngine->setNextState( State::Playing );
			}
		}
	}

	const auto finishTimePoint = Clock::now();
	pAudioEngine->m_fProcessTime =
		std::chrono::duration_cast< std::chrono::milliseconds >(
			finishTimePoint - startTimePoint).count();

#ifdef CONFIG_DEBUG
	if ( pAudioEngine->m_fProcessTime > pAudioEngine->m_fMaxProcessTime ) {
		___WARNINGLOG( "" );
		___WARNINGLOG( "----XRUN----" );
		___WARNINGLOG( QString( "[%1] XRUN of %2 msec (%3 > %4)" )
					   .arg( sDrivers )
					   .arg( ( pAudioEngine->m_fProcessTime - pAudioEngine->m_fMaxProcessTime ) )
					   .arg( pAudioEngine->m_fProcessTime )
					   .arg( pAudioEngine->m_fMaxProcessTime ) );
		___WARNINGLOG( "------------" );
		___WARNINGLOG( "" );
		
		pHydrogen->getEventQueue()->pushEvent( Event::Type::Xrun, -1 );
	}
#endif

	pAudioEngine->unlock();

	return 0;
}

void AudioEngine::processAudio( uint32_t nFrames ) {
	ASSERT_NO_EDITOR_MODE( m_pHydrogen );

	auto pSong = m_pHydrogen->getSong();
	if ( pSong == nullptr ) {
		return;
	}

	processPlayNotes( nFrames );

	float *pBuffer_L = m_pAudioDriver->getOut_L(),
		*pBuffer_R = m_pAudioDriver->getOut_R();
	assert( pBuffer_L != nullptr && pBuffer_R != nullptr );

	getSampler()->process( nFrames );
	float* out_L = getSampler()->m_pMainOut_L;
	float* out_R = getSampler()->m_pMainOut_R;
	for ( unsigned i = 0; i < nFrames; ++i ) {
		pBuffer_L[ i ] += out_L[ i ];
		pBuffer_R[ i ] += out_R[ i ];
	}

	float fPeak_L = m_fMasterPeak_L, fPeak_R = m_fMasterPeak_R;
	for ( unsigned i = 0; i < nFrames; ++i ) {
		fPeak_L = std::max( fPeak_L, pBuffer_L[i] );
		fPeak_R = std::max( fPeak_R, pBuffer_R[i] );
	}

	m_fMasterPeak_L = fPeak_L;
	m_fMasterPeak_R = fPeak_R;
}

void AudioEngine::setState( const AudioEngine::State& state,
							Event::Trigger trigger ) {
	if ( m_state == state ) {
		if ( trigger == Event::Trigger::Force ) {
			m_pHydrogen->getEventQueue()->pushEvent( Event::Type::State,
													static_cast<int>(state) );
		}
		return;
	}

	m_state = state;
	if ( trigger != Event::Trigger::Suppress ) {
		m_pHydrogen->getEventQueue()->pushEvent( Event::Type::State,
												static_cast<int>(state) );
	}
}

void AudioEngine::setNextBpm( float fNextBpm ) {
	if ( fNextBpm > MAX_BPM ) {
		m_fNextBpm = MAX_BPM;
		AE_WARNINGLOG( QString( "Provided bpm %1 is too high. Assigning upper bound %2 instead" )
					.arg( fNextBpm ).arg( MAX_BPM ) );
	}
	else if ( fNextBpm < MIN_BPM ) {
		m_fNextBpm = MIN_BPM;
		AE_WARNINGLOG( QString( "Provided bpm %1 is too low. Assigning lower bound %2 instead" )
					.arg( fNextBpm ).arg( MIN_BPM ) );
	}
	
	m_fNextBpm = fNextBpm;
}

void AudioEngine::setSong( std::shared_ptr<Song> pNewSong )
{
	auto pHydrogen = m_pHydrogen;
	
	AE_INFOLOG( QString( "Set song: %1" )
				.arg( pNewSong != nullptr ? pNewSong->getName() : "nullptr" ) );
	
	if ( getState() != State::Prepared ) {
		AE_ERRORLOG( QString( "Error the audio engine is not in State::Prepared but [%1]" )
				  .arg( AudioEngine::StateToQString( getState() ) ) );
	}

	float fNextBpm;
	if ( pNewSong != nullptr ) {
		fNextBpm = pNewSong->getBpm();
		m_fSongSizeInTicks = static_cast<double>( pNewSong->lengthInTicks() );
	}
	else {
		fNextBpm = MIN_BPM;
		m_fSongSizeInTicks = 4 * H2Core::nTicksPerQuarter;
	}
	// Reset (among other things) the transport position. This causes
	// the locate() call below to update the playing patterns.
	reset( false, Event::Trigger::Suppress );
	setNextBpm( fNextBpm );

	setState( State::Ready, Event::Trigger::Suppress );
	// Will also adapt the audio engine to the new song's BPM.
	locate( 0 );

	if ( pNewSong != nullptr && pNewSong->getTimeline() != nullptr &&
		 ! pNewSong->getTimeline()->hasDefaultBpmSet() ) {
		// Disk-loaded songs carry no runtime capture of the special first
		// marker's tempo — recover it from the song BPM. Songs crossing the
		// IPC buffer do carry it (`ipc-defaultBpm`) and must keep it:
		// re-capturing would stomp the engine's captured tempo with the
		// (possibly since-changed) song BPM.
		pNewSong->getTimeline()->activate( m_pHydrogen );
	}

	updateSongSize( Event::Trigger::Suppress );
}

void AudioEngine::prepare( Event::Trigger trigger ) {
	if ( getState() == State::Playing ) {
		stop();
		this->stopPlayback( trigger );
	}

	if ( getState() != State::Ready && getState() != State::CountIn ) {
		AE_ERRORLOG( QString( "Error the audio engine is not in ready [%1]" )
				  .arg( AudioEngine::StateToQString( getState() ) ) );
		return;
	}

	m_pSampler->stopPlayingNotes();
	reset( true, trigger );
	m_fSongSizeInTicks = 4 * H2Core::nTicksPerQuarter;

	setState( State::Prepared, trigger );
}

void AudioEngine::updateSongSize( Event::Trigger trigger ) {
	
	auto pHydrogen = m_pHydrogen;
	auto pSong = pHydrogen->getSong();

	if ( pSong == nullptr ) {
		AE_ERRORLOG( "No song set yet" );
		return;
	}

	auto updatePatternSize = []( std::shared_ptr<Transport> pPos ) {
		if ( pPos->getPlayingPatterns()->size() > 0 ) {
			// No virtual pattern resolution in here
			pPos->setPatternSize( pPos->getPlayingPatterns()->longestPatternLength( false ) );
		} else {
			pPos->setPatternSize( 4 * H2Core::nTicksPerQuarter );
		}
	};
	updatePatternSize( m_pPlayhead );
	updatePatternSize( m_pQueuing );

	if ( pHydrogen->getMode() == Song::Mode::Pattern ) {
		if ( m_fSongSizeInTicks ==
			 static_cast<double>( pSong->lengthInTicks() ) ) {
			// Nothing to do
			if ( trigger == Event::Trigger::Force ) {
				m_pHydrogen->getEventQueue()->pushEvent(
					Event::Type::SongSizeChanged, 0 );
			}
		}
		else {
			AE_INFOLOG( QString( "[Pattern] Size update: [%1] -> [%2]" )
						.arg( m_fSongSizeInTicks )
						.arg( static_cast<double>( pSong->lengthInTicks() ) ) );
			m_fSongSizeInTicks = static_cast<double>( pSong->lengthInTicks() );

			if ( trigger != Event::Trigger::Suppress ) {
				m_pHydrogen->getEventQueue()->pushEvent(
					Event::Type::SongSizeChanged, 0 );
			}
		}
		return;
	}

	// Expected behavior:
	// - changing any part of the song except of the pattern currently
	//   playing shouldn't affect transport position
	// - the current transport position is defined as current column +
	//   current pattern tick position
	// - there shouldn't be a difference in behavior whether the song
	//   was already looped or not
	const double fNewSongSizeInTicks =
		static_cast<double>( pSong->lengthInTicks() );

	// Indicates that the song contains no patterns (before or after
	// song size did change). 
	const bool bEmptySong =
		m_fSongSizeInTicks == 0 || fNewSongSizeInTicks == 0;

	double fNewStrippedTick, fRepetitions;
	if ( m_fSongSizeInTicks != 0 ) {
		// Strip away all repetitions when in loop mode but keep their
		// number. nPatternStartTick and nColumn are only defined
		// between 0 and fSongSizeInTicks.
		fNewStrippedTick = std::fmod( m_pPlayhead->getDoubleTick(),
									  m_fSongSizeInTicks );
		fRepetitions =
			std::floor( m_pPlayhead->getDoubleTick() / m_fSongSizeInTicks );
	}
	else {
		// No patterns in song prior to song size change.
		fNewStrippedTick = m_pPlayhead->getDoubleTick();
		fRepetitions = 0;
	}
	
	const int nOldColumn = m_pPlayhead->getColumn();

#if AUDIO_ENGINE_DEBUG
	AE_DEBUGLOG( QString( "[Before] fNewStrippedTick: %1, fRepetitions: %2, m_fSongSizeInTicks: %3, fNewSongSizeInTicks: %4, transport: %5, queuing: %6" )
				.arg( fNewStrippedTick, 0, 'f' )
				.arg( fRepetitions )
				.arg( m_fSongSizeInTicks )
				.arg( fNewSongSizeInTicks )
				.arg( m_pPlayhead->toQString( "", true ) )
				.arg( m_pQueuing->toQString( "", true ) )
				);
#endif

	if ( m_fSongSizeInTicks == fNewSongSizeInTicks ) {
		// Nothing to do
		if ( trigger == Event::Trigger::Force ) {
			m_pHydrogen->getEventQueue()->pushEvent(
				Event::Type::SongSizeChanged, 0 );
		}
		return;
	}

	AE_INFOLOG( QString( "[Song] Size update: [%1] -> [%2]" )
				.arg( m_fSongSizeInTicks ).arg( fNewSongSizeInTicks ) );

	m_fSongSizeInTicks = fNewSongSizeInTicks;

	auto endOfSongReached = [&](){
		if ( getState() == State::Playing ) {
			stop();
			stopPlayback( trigger );
		}
		locate( 0, true, trigger );

#if AUDIO_ENGINE_DEBUG
		AE_DEBUGLOG( QString( "[End of song reached] fNewStrippedTick: %1, fRepetitions: %2, m_fSongSizeInTicks: %3, fNewSongSizeInTicks: %4, transport: %5, queuing: %6" )
					.arg( fNewStrippedTick, 0, 'f' )
					.arg( fRepetitions )
					.arg( m_fSongSizeInTicks )
					.arg( fNewSongSizeInTicks )
					.arg( m_pPlayhead->toQString( "", true ) )
					.arg( m_pQueuing->toQString( "", true ) )
					);
#endif

		if ( trigger != Event::Trigger::Suppress ) {
			m_pHydrogen->getEventQueue()->pushEvent( Event::Type::SongSizeChanged, 0 );
		}
	};

	if ( nOldColumn >= pSong->getPatternGroupVector()->size() &&
		pSong->getLoopMode() != Song::LoopMode::Enabled ) {
		// Old column exceeds the new song size.
		endOfSongReached();
		return;
	}
		

	const long nNewPatternStartTick = pHydrogen->getTickForColumn( nOldColumn );

	if ( nNewPatternStartTick == -1 &&
		pSong->getLoopMode() != Song::LoopMode::Enabled ) {
		// Failsave in case old column exceeds the new song size.
		endOfSongReached();
		return;
	}
	
	if ( nNewPatternStartTick != m_pPlayhead->getPatternStartTick() &&
		 ! bEmptySong ) {
		// A pattern prior to the current position was toggled,
		// enlarged, or shrunk. We need to compensate this in order to
		// keep the current pattern tick position constant.

#if AUDIO_ENGINE_DEBUG
		AE_DEBUGLOG( QString( "[nPatternStartTick mismatch] old: %1, new: %2" )
				  .arg( m_pPlayhead->getPatternStartTick() )
				  .arg( nNewPatternStartTick ) );
#endif
		
		fNewStrippedTick +=
			static_cast<double>(nNewPatternStartTick -
								m_pPlayhead->getPatternStartTick());
	}
	
#ifdef H2CORE_HAVE_DEBUG
	const long nNewPatternTickPosition =
		static_cast<long>(std::floor( fNewStrippedTick )) - nNewPatternStartTick;
	if ( nNewPatternTickPosition != m_pPlayhead->getPatternTickPosition() &&
		 ! bEmptySong ) {
		AE_ERRORLOG( QString( "[nPatternTickPosition mismatch] old: %1, new: %2" )
				  .arg( m_pPlayhead->getPatternTickPosition() )
				  .arg( nNewPatternTickPosition ) );
	}
#endif

	// Incorporate the looped transport again
	const double fNewTick = fNewStrippedTick + fRepetitions * fNewSongSizeInTicks;
	const long long nNewFrame = Transport::computeFrameFromTick(
		fNewTick, &m_pPlayhead->m_fTickMismatch, 0, m_pHydrogen );

	double fTickOffset = fNewTick - m_pPlayhead->getDoubleTick();

	// The tick interval end covered in updateNoteQueue() is stored as
	// double and needs to be more precise (hence updated before
	// rounding).
	m_fLastTickEnd += fTickOffset;

	// Small rounding noise introduced in the calculation does spoil
	// things as we floor the resulting tick offset later on. Hence,
	// we round it to a specific precision.
	fTickOffset *= 1e8;
	fTickOffset = std::round( fTickOffset );
	fTickOffset *= 1e-8;
	m_pPlayhead->setTickOffsetSongSize( fTickOffset );

	// Moves all notes currently processed by Hydrogen with respect to
	// the offsets calculated above.
	handleSongSizeChange();

	m_pPlayhead->setFrameOffsetTempo(
		nNewFrame - m_pPlayhead->getFrame() +
		m_pPlayhead->getFrameOffsetTempo() );

#if AUDIO_ENGINE_DEBUG
	AE_DEBUGLOG(QString( "[update] nNewFrame: %1, m_pPlayhead->getFrame() (old): %2, m_pPlayhead->getFrameOffsetTempo(): %3, fNewTick: %4, m_pPlayhead->getDoubleTick() (old): %5, m_pPlayhead->getTickOffsetSongSize() : %6, tick offset (without rounding): %7, fNewSongSizeInTicks: %8, fRepetitions: %9, fNewStrippedTick: %10, nNewPatternStartTick: %11")
			.arg( nNewFrame )
			.arg( m_pPlayhead->getFrame() )
			.arg( m_pPlayhead->getFrameOffsetTempo() )
			.arg( fNewTick, 0, 'g', 30 )
			.arg( m_pPlayhead->getDoubleTick(), 0, 'g', 30 )
			.arg( m_pPlayhead->getTickOffsetSongSize(), 0, 'g', 30 )
			.arg( fNewTick - m_pPlayhead->getDoubleTick(), 0, 'g', 30 )
			.arg( fNewSongSizeInTicks, 0, 'g', 30 )
			.arg( fRepetitions, 0, 'f' )
			.arg( fNewStrippedTick, 0, 'f' )
			.arg( nNewPatternStartTick )
			);
#endif

	const auto fOldTickSize = m_pPlayhead->getTickSize();
	updateTransport( fNewTick, nNewFrame, m_pPlayhead, trigger );
	
    // Ensure the tick offset is calculated as well (we do not expect
    // the tempo to change hence the following call is most likely not
    // executed during updateTransport()).
#if defined(WIN32) and !defined(WIN64)
	// For some reason two identical numbers (according to their
	// values when printing them) are not equal to each other in 32bit
	// Windows. Course graining the tick change in here will do no
	// harm except of for preventing tiny tempo changes. Integer value
	// changes should not be affected.
	if ( std::abs( m_pPlayhead->getTickSize() - fOldTickSize ) < 1e-2 ) {
#else
	if ( fOldTickSize == m_pPlayhead->getTickSize() ) {
#endif
		calculateTransportOffsetOnBpmChange(
			m_pPlayhead, fOldTickSize,
			m_pPlayhead->getTickSize() );
	}
	
	// Updating the queuing position by the same offset to keep them
	// approximately in sync.
	const double fNewTickQueuing = m_pQueuing->getDoubleTick() +
		fTickOffset;
	const long long nNewFrameQueuing = Transport::computeFrameFromTick(
		fNewTickQueuing, &m_pQueuing->m_fTickMismatch, 0, m_pHydrogen );
	// Use offsets calculated above.
	m_pQueuing->set( m_pPlayhead );
	updateTransport( fNewTickQueuing, nNewFrameQueuing,
							 m_pQueuing, trigger );

	updatePlayingPatterns( trigger );
	
#ifdef H2CORE_HAVE_DEBUG
	if ( nOldColumn != m_pPlayhead->getColumn() && ! bEmptySong &&
		 nOldColumn != -1 && m_pPlayhead->getColumn() != -1 ) {
		AE_ERRORLOG( QString( "[nColumn mismatch] old: %1, new: %2" )
				  .arg( nOldColumn )
				  .arg( m_pPlayhead->getColumn() ) );
	}
#endif

	if ( m_pQueuing->getColumn() == -1 &&
		pSong->getLoopMode() != Song::LoopMode::Enabled ) {
		endOfSongReached();
		return;
	}

#if AUDIO_ENGINE_DEBUG
	AE_DEBUGLOG( QString( "[After] fNewTick: %1, fRepetitions: %2, m_fSongSizeInTicks: %3, fNewSongSizeInTicks: %4, transport: %5, queuing: %6" )
				.arg( fNewTick, 0, 'g', 30 )
				.arg( fRepetitions, 0, 'f' )
				.arg( m_fSongSizeInTicks )
				.arg( fNewSongSizeInTicks )
				.arg( m_pPlayhead->toQString( "", true ) )
				.arg( m_pQueuing->toQString( "", true ) )
				);
#endif

	if ( trigger != Event::Trigger::Suppress ) {
		m_pHydrogen->getEventQueue()->pushEvent( Event::Type::SongSizeChanged, 0 );
	}
}

void AudioEngine::removePlayingPattern( std::shared_ptr<Pattern> pPattern ) {
	auto removePattern = [&]( std::shared_ptr<Transport> pPos ) {
		auto pPlayingPatterns = pPos->getPlayingPatterns();
		
		for ( int ii = 0; ii < pPlayingPatterns->size(); ++ii ) {
			if ( pPlayingPatterns->get( ii ) == pPattern ) {
				pPlayingPatterns->del( ii );
				break;
			}
		}
	};

	removePattern( m_pPlayhead );
	removePattern( m_pQueuing );
}

void AudioEngine::updatePlayingPatterns( Event::Trigger trigger ) {
	updatePlayingPatternsPos( m_pPlayhead, trigger );
	updatePlayingPatternsPos( m_pQueuing, trigger );
}
	
void AudioEngine::updatePlayingPatternsPos( std::shared_ptr<Transport> pPos,
											Event::Trigger trigger ) {
	auto pHydrogen = m_pHydrogen;
	auto pSong = pHydrogen->getSong();
	auto pPlayingPatterns = pPos->getPlayingPatterns();

#if AUDIO_ENGINE_DEBUG
	AE_DEBUGLOG( QString( "[pre] mode: %1%2, %3" )
				 .arg( Song::ModeToQString( pHydrogen->getMode() ) )
				 .arg( pHydrogen->getMode() == Song::Mode::Pattern ?
					   ":" + Song::PatternModeToQString( pHydrogen->getPatternMode() ) :
					   "" )
				 .arg( pPos->toQString() ) );
#endif

	if ( pSong == nullptr ) {
		pPlayingPatterns->clear();
		pPos->setPatternSize( 4 * H2Core::nTicksPerQuarter );
		return;
	}

	if ( pHydrogen->getMode() == Song::Mode::Song ) {

		const auto nPrevPatternNumber = pPlayingPatterns->size();

		pPlayingPatterns->clear();

		if ( pSong->getPatternGroupVector()->size() == 0 ) {
			// No patterns in current song.

			pPos->setPatternSize( 4 * H2Core::nTicksPerQuarter );

			if ( pPos->getType() == Transport::Type::Playhead &&
				 nPrevPatternNumber > 0 &&
				 trigger != Event::Trigger::Suppress ) {
				m_pHydrogen->getEventQueue()->pushEvent( Event::Type::PlayingPatternsChanged, 0 );
			}
			return;
		}

		auto nColumn = std::max( pPos->getColumn(), 0 );
		if ( nColumn >= pSong->getPatternGroupVector()->size() ) {
			AE_ERRORLOG( QString( "Provided column [%1] exceeds allowed range [0,%2]. Using 0 as fallback." )
						 .arg( nColumn )
						 .arg( pSong->getPatternGroupVector()->size() - 1 ) );
			nColumn = 0;
		}

		for ( const auto& ppattern : *( *( pSong->getPatternGroupVector() ) )[ nColumn ] ) {
			if ( ppattern != nullptr ) {
				pPlayingPatterns->add( ppattern, true );
			}
		}

		// GUI does not care about the internals of the audio engine
		// and just moves along the transport position.
		// We omit the event when passing from one empty column to the
		// next.
		if ( pPos == m_pPlayhead &&
			 trigger != Event::Trigger::Suppress &&
			 ( nPrevPatternNumber != 0 || pPlayingPatterns->size() != 0 ) ) {
			m_pHydrogen->getEventQueue()->pushEvent(
				Event::Type::PlayingPatternsChanged, 0 );
		}
	}
	else if ( pHydrogen->getPatternMode() == Song::PatternMode::Selected ) {
		
		auto pSelectedPattern =
			pSong->getPatternList()->get( pHydrogen->getSelectedPatternNumber() );

		if ( pSelectedPattern != nullptr &&
			 ! ( pPlayingPatterns->size() == 1 &&
				 pPlayingPatterns->get( 0 ) == pSelectedPattern ) ) {
			pPlayingPatterns->clear();
			pPlayingPatterns->add( pSelectedPattern, true );

			// GUI does not care about the internals of the audio
			// engine and just moves along the transport position.
			if ( pPos == m_pPlayhead &&
				 trigger != Event::Trigger::Suppress ) {
				m_pHydrogen->getEventQueue()->pushEvent( Event::Type::PlayingPatternsChanged, 0 );
			}
		}
	}
	else if ( pHydrogen->getPatternMode() == Song::PatternMode::Stacked ) {

		auto pNextPatterns = pPos->getNextPatterns();
		
		if ( pNextPatterns->size() > 0 ) {
			for ( const auto& ppattern : *pNextPatterns ) {
				if ( ppattern == nullptr ) {
					continue;
				}

				if ( ( pPlayingPatterns->del( ppattern ) ) == nullptr ) {
					// pPattern was not present yet. It will
					// be added
					pPlayingPatterns->add( ppattern, true );
				} else {
					// pPattern was already present. It will
					// be deleted.
					ppattern->removeFlattenedVirtualPatterns( pPlayingPatterns );
				}

				// GUI does not care about the internals of the audio
				// engine and just moves along the transport position.
				if ( pPos->getType() == Transport::Type::Playhead &&
					 trigger != Event::Trigger::Suppress ) {
					m_pHydrogen->getEventQueue()->pushEvent( Event::Type::PlayingPatternsChanged, 0 );
				}
			}
			pNextPatterns->clear();
		}
	}

	if ( pPlayingPatterns->size() > 0 ) {
		// No virtual pattern resolution in here
		pPos->setPatternSize( pPlayingPatterns->longestPatternLength( false ) );
	} else {
		pPos->setPatternSize( 4 * H2Core::nTicksPerQuarter );
	}

#if AUDIO_ENGINE_DEBUG
	AE_DEBUGLOG( QString( "[post] mode: %1%2, %3" )
				 .arg( Song::ModeToQString( pHydrogen->getMode() ) )
				 .arg( pHydrogen->getMode() == Song::Mode::Pattern ?
					   ":" + Song::PatternModeToQString( pHydrogen->getPatternMode() ) :
					   "" )
				 .arg( pPos->toQString() ) );
#endif
	
}

void AudioEngine::toggleNextPattern( int nPatternNumber ) {
	auto pHydrogen = m_pHydrogen;
	auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		return;
	}
	auto pPatternList = pSong->getPatternList();
	auto pPattern = pPatternList->get( nPatternNumber );
	if ( pPattern == nullptr ) {
		return;
	}
	
	if ( m_pPlayhead->getNextPatterns()->del( pPattern ) == nullptr ) {
		m_pPlayhead->getNextPatterns()->add( pPattern );
	}
	if ( m_pQueuing->getNextPatterns()->del( pPattern ) == nullptr ) {
		m_pQueuing->getNextPatterns()->add( pPattern );
	}
}

void AudioEngine::clearNextPatterns() {
	m_pPlayhead->getNextPatterns()->clear();
	m_pQueuing->getNextPatterns()->clear();
}

void AudioEngine::flushAndAddNextPattern( int nPatternNumber ) {
	auto pHydrogen = m_pHydrogen;
	auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		return;
	}
	auto pPatternList = pSong->getPatternList();

	bool bAlreadyPlaying = false;
	
	// Note: we will not perform a bound check on the provided pattern
	// number. This way the user can use the SELECT_ONLY_NEXT_PATTERN
	// MIDI or OSC command to flush all playing patterns.
	auto pRequestedPattern = pPatternList->get( nPatternNumber );

	auto flushAndAddNext = [&]( std::shared_ptr<Transport> pPos ) {

		auto pNextPatterns = pPos->getNextPatterns();
		auto pPlayingPatterns = pPos->getPlayingPatterns();
		
		pNextPatterns->clear();
		for ( int ii = 0; ii < pPlayingPatterns->size(); ++ii ) {

			auto pPlayingPattern = pPlayingPatterns->get( ii );
			if ( ! sameObject( pPlayingPattern, pRequestedPattern ) ) {
				pNextPatterns->add( pPlayingPattern );
			}
			else if ( pRequestedPattern != nullptr ) {
				bAlreadyPlaying = true;
			}
		}
	
		// Appending the requested pattern.
		if ( ! bAlreadyPlaying && pRequestedPattern != nullptr ) {
			pNextPatterns->add( pRequestedPattern );
		}
	};

	flushAndAddNext( m_pPlayhead );
	flushAndAddNext( m_pQueuing );
}

void AudioEngine::updateVirtualPatterns() {

	if ( m_pHydrogen->getPatternMode() == Song::PatternMode::Stacked ) {
		auto copyPlayingPatterns = [&]( std::shared_ptr<Transport> pPos ) {
			auto pPlayingPatterns = pPos->getPlayingPatterns();
			auto pNextPatterns = pPos->getNextPatterns();

			for ( const auto& ppPattern : *pPlayingPatterns ) {
				pNextPatterns->add( ppPattern );
			}
		};
		copyPlayingPatterns( m_pPlayhead );
		copyPlayingPatterns( m_pQueuing );
	}

	m_pPlayhead->getPlayingPatterns()->clear();
	m_pQueuing->getPlayingPatterns()->clear();

	updatePlayingPatterns( Event::Trigger::Default );
	updateSongSize();
}

void AudioEngine::handleTimelineChange() {

#if AUDIO_ENGINE_DEBUG
	AE_DEBUGLOG( QString( "before:\n%1\n%2" )
			 .arg( m_pPlayhead->toQString() )
			 .arg( m_pQueuing->toQString() ) );
#endif

	const auto fOldTickSize = m_pPlayhead->getTickSize();
	updateBpmAndTickSize( m_pPlayhead );
	updateBpmAndTickSize( m_pQueuing );

#if defined(WIN32) and !defined(WIN64)
	// For some reason two identical numbers (according to their
	// values when printing them) are not equal to each other in 32bit
	// Windows. Course graining the tick change in here will do no
	// harm except of for preventing tiny tempo changes. Integer value
	// changes should not be affected.
	if ( std::abs( m_pPlayhead->getTickSize() - fOldTickSize ) < 1e-2 ) {
#else
	if ( fOldTickSize == m_pPlayhead->getTickSize() ) {
#endif
		// As tempo did not change during the Timeline activation, no
		// update of the offsets took place. This, however, is not
		// good, as it makes a significant difference to be located at
		// tick X with e.g. 120 bpm tempo and at X with a 120 bpm
		// tempo marker active but several others located prior to X. 
		calculateTransportOffsetOnBpmChange(
			m_pPlayhead, fOldTickSize,
			m_pPlayhead->getTickSize() );
	}

#if AUDIO_ENGINE_DEBUG
	AE_DEBUGLOG( QString( "after:\n%1\n%2" )
			 .arg( m_pPlayhead->toQString() )
			 .arg( m_pQueuing->toQString() ) );
#endif
}

void AudioEngine::handleTempoChange() {
	if ( m_songNoteQueue.size() != 0 ) {

		std::vector<std::shared_ptr<Note>> notes;
		for ( ; ! m_songNoteQueue.empty(); m_songNoteQueue.pop() ) {
			notes.push_back( m_songNoteQueue.top() );
		}

		if ( notes.size() > 0 ) {
			for ( auto nnote : notes ) {
				nnote->computeNoteStart( m_pHydrogen );
				m_songNoteQueue.push( nnote );
			}
		}

		notes.clear();
		while ( m_midiNoteQueue.size() > 0 ) {
			notes.push_back( m_midiNoteQueue[ 0 ] );
			m_midiNoteQueue.pop_front();
		}

		if ( notes.size() > 0 ) {
			for ( auto nnote : notes ) {
				nnote->computeNoteStart( m_pHydrogen );
				m_midiNoteQueue.push_back( nnote );
			}
		}
	}
	
	getSampler()->handleTimelineOrTempoChange();
}

void AudioEngine::handleSongSizeChange() {
	if ( m_songNoteQueue.size() != 0 ) {

		std::vector<std::shared_ptr<Note>> notes;
		for ( ; ! m_songNoteQueue.empty(); m_songNoteQueue.pop() ) {
			notes.push_back( m_songNoteQueue.top() );
		}

		const long nTickOffset =
			static_cast<long>(std::floor(m_pPlayhead->getTickOffsetSongSize()));

		if ( notes.size() > 0 ) {
			for ( auto ppNote : notes ) {

#if AUDIO_ENGINE_DEBUG
				AE_DEBUGLOG( QString( "[song queue] name: %1, pos: %2 -> %3, tick offset: %4, tick offset floored: %5" )
							 .arg( ppNote->getInstrument() != nullptr ?
								   ppNote->getInstrument()->getName() :
								   "nullptr" )
						  .arg( ppNote->getPosition() )
						  .arg( std::max( ppNote->getPosition() + nTickOffset,
										  static_cast<long>(0) ) )
						  .arg( m_pPlayhead->getTickOffsetSongSize(), 0, 'f' )
						  .arg( nTickOffset ) );
#endif
	
				ppNote->setPosition( std::max( ppNote->getPosition() + nTickOffset,
											   static_cast<long>(0) ) );
				ppNote->computeNoteStart( m_pHydrogen );
				m_songNoteQueue.push( ppNote );
			}
		}

		notes.clear();
		while ( m_midiNoteQueue.size() > 0 ) {
			notes.push_back( m_midiNoteQueue[ 0 ] );
			m_midiNoteQueue.pop_front();
		}

		if ( notes.size() > 0 ) {
			for ( auto ppNote : notes ) {

#if AUDIO_ENGINE_DEBUG
				AE_DEBUGLOG( QString( "[midi queue] name: %1, pos: %2 -> %3, tick offset: %4, tick offset floored: %5" )
							 .arg( ppNote->getInstrument() != nullptr ?
								   ppNote->getInstrument()->getName() :
								   "nullptr" )
						  .arg( ppNote->getPosition() )
						  .arg( std::max( ppNote->getPosition() + nTickOffset,
										  static_cast<long>(0) ) )
						  .arg( m_pPlayhead->getTickOffsetSongSize(), 0, 'f' )
						  .arg( nTickOffset ) );
#endif
		
				ppNote->setPosition( std::max( ppNote->getPosition() + nTickOffset,
											   static_cast<long>(0) ) );
				ppNote->computeNoteStart( m_pHydrogen );
				m_midiNoteQueue.push_back( ppNote );
			}
		}
	}
	
	getSampler()->handleSongSizeChange();
}

long long AudioEngine::computeTickInterval( double* fTickStart, double* fTickEnd, unsigned nIntervalLengthInFrames ) {

	const auto pHydrogen = m_pHydrogen;
	auto pPos = m_pPlayhead;

	long long nFrameEnd;
    long long nFrameStart = getCurrentFrame();

	long long nLeadLagFactor = AudioEngine::getLeadLagInFrames(
		pPos->getDoubleTick(), m_pHydrogen );

	// Timeline disabled: 
	// Due to rounding errors in tick<->frame conversions the leadlag
	// factor in frames can differ by +/-1 even if the corresponding
	// lead lag in ticks is exactly the same.
	//
	// Timeline enabled:
	// With Tempo markers being present the lookahead is not constant
	// anymore. As it determines the position X frames and Y ticks
	// into the future, imagine it being process cycle after cycle
	// moved across a marker. The amount of frames covered by the
	// first and the second tick size will always change and so does
	// the resulting lookahead.
	//
	// This, however, would result in holes and overlaps in tick
	// coverage for the queuing position and note enqueuing in
	// updateNoteQueue(). That's why we stick to a single lead lag
	// factor invalidated each time the tempo of the song does change.
    if ( pPos->getLastLeadLagFactor() != 0 ) {
		if ( pPos->getLastLeadLagFactor() != nLeadLagFactor ) {
			nLeadLagFactor = pPos->getLastLeadLagFactor();
		}
	} else {
		pPos->setLastLeadLagFactor( nLeadLagFactor );
	}
	
	const long long nLookahead = nLeadLagFactor +
		AudioEngine::nMaxTimeHumanize + 1;

	nFrameEnd = nFrameStart + nLookahead +
		static_cast<long long>(nIntervalLengthInFrames);

	// Checking whether transport and queuing position are identical
	// is not enough in here. For specific audio driver parameters and
	// very tiny buffersizes used by drivers with dynamic buffer sizes
	// they both can be identical.
	if ( m_bLookaheadApplied ) {
		nFrameStart += nLookahead;
	}

	if ( m_nCountInFrameOffset != 0 && getState() == State::Playing ) {
		nFrameStart -= m_nCountInFrameOffset;
		m_nCountInFrameOffset = 0;
	}

	*fTickStart = ( Transport::computeTickFromFrame( nFrameStart, 0, m_pHydrogen ) +
					pPos->getTickMismatch() ) - pPos->getTickOffsetQueuing() ;
	*fTickEnd = Transport::computeTickFromFrame( nFrameEnd, 0, m_pHydrogen ) -
		pPos->getTickOffsetQueuing();

#if AUDIO_ENGINE_DEBUG
	AE_DEBUGLOG( QString( "nFrame: [%1,%2], fTick: [%3, %4], fTick (without offset): [%5,%6], m_pPlayhead->getTickOffsetQueuing(): %7, nLookahead: %8, nIntervalLengthInFrames: %9, m_pPlayhead: %10, m_pQueuing: %11, m_bLookaheadApplied: %12, m_state: %13, m_nCountInFrameOffset: %14" )
			 .arg( nFrameStart )
			 .arg( nFrameEnd )
			 .arg( *fTickStart, 0, 'f' )
			 .arg( *fTickEnd, 0, 'f' )
			 .arg( Transport::computeTickFromFrame( nFrameStart, 0, m_pHydrogen ), 0, 'f' )
			 .arg( Transport::computeTickFromFrame( nFrameEnd, 0, m_pHydrogen ), 0, 'f' )
			 .arg( pPos->getTickOffsetQueuing(), 0, 'f' )
			 .arg( nLookahead )
			 .arg( nIntervalLengthInFrames )
			 .arg( pPos->toQString() )
			 .arg( m_pQueuing->toQString() )
				 .arg( m_bLookaheadApplied )
				 .arg( StateToQString( m_state ) )
				 .arg( m_nCountInFrameOffset )
			 );
#endif

	return nLeadLagFactor;
}

	// Ideally we just floor the provided tick. When relocating to
	// a specific tick, it's converted counterpart is stored as the
	// transport position in frames, which is then used to calculate
	// the tick start again. These conversions back and forth can
	// introduce rounding error that get larger for larger tick
	// numbers and could result in a computed start tick of
	// 86753.999999934 when transport was relocated to 86754. As we do
	// not want to cover notes prior to our current transport
	// position, we have to account for such rounding errors.
double AudioEngine::coarseGrainTick( double fTick ) {
		if ( std::ceil( fTick ) - fTick > 0 &&
			 std::ceil( fTick ) - fTick < 1E-6 ) {
			return std::floor( fTick ) + 1;
		}
		else {
			return std::floor( fTick );
		}
	}

void AudioEngine::updateNoteQueue( unsigned nIntervalLengthInFrames )
{
	ASSERT_NO_EDITOR_MODE( m_pHydrogen );

	Hydrogen* pHydrogen = m_pHydrogen;
	std::shared_ptr<Song> pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		return;
	}

	double fTickStartComp, fTickEndComp;

	long long nLeadLagFactor = computeTickInterval(
		&fTickStartComp, &fTickEndComp, nIntervalLengthInFrames );

	// MIDI events get put into the `m_songNoteQueue` as well.
	while ( m_midiNoteQueue.size() > 0 ) {
		auto pNote = m_midiNoteQueue[0];
		if ( pNote == nullptr || pNote->getInstrument() == nullptr ) {
			m_midiNoteQueue.pop_front();
		}
		else {

			if ( pNote->getPosition() >
				 static_cast<int>(coarseGrainTick( fTickEndComp )) ) {
				break;
			}

			m_midiNoteQueue.pop_front();
			pNote->getInstrument()->enqueue( pNote );
			pNote->computeNoteStart( m_pHydrogen );
			pNote->humanize( m_pHydrogen->getSong() );
			m_songNoteQueue.push( pNote );
		}
	}

	// Counting is done without the audio engine rolling. Therefore, triggering
	// metronome notes have to be handled separately.
	if ( getState() == State::CountIn ) {

		// We do not calculate the ticks to cover in the count in within
		// startCountIn(). On higher speeds the realtime frames would have
		// already moved to the next tick when first arriving in here and we
		// would miss the first metronome hit.
		if ( m_nCountInMetronomeTicks == -1 ) {
			m_nCountInMetronomeTicks = 0;

			// We do not start the count in at the very frame this method was
			// called on but on the next proper (integer) tick.
			m_nCountInStartTick = static_cast<long>(
				std::ceil( Transport::computeTick(
							   m_nRealtimeFrameScaled,
							   m_pPlayhead->getTickSize() ) ) );
			m_nCountInEndTick = m_nCountInStartTick +
				static_cast<long>( std::floor( m_fCountInTickInterval ) );
			double fMismatch;
			m_nCountInEndFrame = Transport::computeFrame(
				m_nCountInEndTick, m_pPlayhead->getTickSize() );

#if AUDIO_ENGINE_DEBUG
			AE_DEBUGLOG( QString( "m_fCountInTickInterval: %1, tick start: %2 (%3), tick end: %4, rt frame: %5, end frame: %6, ts: %7, transport tick: %8" )
						 .arg( m_fCountInTickInterval ).arg( m_nCountInStartTick )
						 .arg( Transport::computeTickFromFrame( m_nRealtimeFrame, 0,
															m_pHydrogen ) )
						 .arg( m_nCountInEndTick )
						 .arg( m_nRealtimeFrame ).arg( m_nCountInEndFrame )
						 .arg( m_fCountInTickSizeStart )
						 .arg( m_pPlayhead->getTick() ));
#endif
		}

		// We use the scaled version of the realtime frame to keep the tick
		// interval processed in here aligned in case of tempo changes.
		const long nTickIntervalStart = static_cast<long>(
			coarseGrainTick( Transport::computeTick(
								m_nRealtimeFrameScaled,
								m_pPlayhead->getTickSize() ) ) );
		const long nTickIntervalEnd = std::min( static_cast<long>(
			coarseGrainTick( Transport::computeTick(
								m_nRealtimeFrameScaled +
								static_cast<long long>( nIntervalLengthInFrames ),
							 m_pPlayhead->getTickSize() ) ) ),
											   m_nCountInEndTick );
#if AUDIO_ENGINE_DEBUG
		AE_DEBUGLOG( QString( "m_nRealtimeFrameScale: %1, tick interval: [%2:%3]" )
					 .arg( m_nRealtimeFrameScaled )
					 .arg( nTickIntervalStart ).arg( nTickIntervalEnd ) );
#endif

		for ( long nnTick = H2Core::nTicksPerQuarter *
				  std::ceil( static_cast<float>(
								 nTickIntervalStart - m_nCountInStartTick) /
							 static_cast<float>(H2Core::nTicksPerQuarter) ) +
				  m_nCountInStartTick;
			  nnTick < nTickIntervalEnd;
			  nnTick += H2Core::nTicksPerQuarter ) {

			// We do not check whether the metronome is enabled or not as the
			// user explicitly requested to count in.
			float fVelocity = VELOCITY_DEFAULT;

			if ( m_nCountInMetronomeTicks == 0 ) {
				fVelocity = VELOCITY_MAX;
			}

			// Since note processing will be done based on m_nRealtimeFrame we
			// have to use this value when setting the note position. Otherwise,
			// it will be located in the future or past on tempo changes.
			auto pMetronomeNote = std::make_shared<Note>(
				m_pMetronomeInstrument,
				Transport::computeTickFromFrame(
					m_nRealtimeFrame, 0, m_pHydrogen ),
				fVelocity,
				PAN_DEFAULT, // pan
				LENGTH_ENTIRE_SAMPLE );

			if ( m_nCountInMetronomeTicks == 0 ) {
				pMetronomeNote->setKey( Note::keyFromIntClamp(
					static_cast<int>( Note::KeyDefault ) + 3
				) );
			}
			++m_nCountInMetronomeTicks;

			m_pMetronomeInstrument->enqueue( pMetronomeNote );
			pMetronomeNote->computeNoteStart( m_pHydrogen );
			m_songNoteQueue.push( pMetronomeNote );
#if AUDIO_ENGINE_DEBUG
			AE_DEBUGLOG( QString( "Enqueue count in tick at position: %1, note start: %2" )
					  .arg( pMetronomeNote->getPosition() )
					  .arg( pMetronomeNote->getNoteStart() ) );
#endif
		}
	}

	if ( getState() != State::Playing && getState() != State::Testing ) {
		return;
	}

	const long nTickStart = static_cast<long>(coarseGrainTick( fTickStartComp ));
	const long nTickEnd = static_cast<long>(coarseGrainTick( fTickEndComp ));

	auto pAutomationPath = pSong->getAutomationPath();

	// computeTickInterval() is always called regardless whether
	// transport is rolling or not. But we only mark the lookahead
	// consumed if the associated tick interval was actually traversed
	// by the queuing position.
	if ( ! m_bLookaheadApplied ) {
		m_bLookaheadApplied = true;
	}

	// Only store the last tick interval end if transport is
	// rolling. Else the realtime frame processing will mess things
	// up.
	m_fLastTickEnd = fTickEndComp;

#if AUDIO_ENGINE_DEBUG
	AE_DEBUGLOG( QString( "tick interval (floor): [%1,%2], tick interval (computed): [%3,%4], nLeadLagFactor: %5, m_fSongSizeInTicks: %6, m_pPlayhead: %7, m_pQueuing: %8")
				.arg( nTickStart ).arg( nTickEnd )
				.arg( fTickStartComp, 0, 'f' ).arg( fTickEndComp, 0, 'f' )
				.arg( nLeadLagFactor )
				.arg( m_fSongSizeInTicks, 0, 'f' )
				.arg( m_pPlayhead->toQString() )
				.arg( m_pQueuing->toQString() ) );
#endif

	// We loop over integer ticks to ensure that all notes encountered
	// between two iterations belong to the same pattern.
	for ( long nnTick = nTickStart; nnTick < nTickEnd; ++nnTick ) {

		//////////////////////////////////////////////////////////////
		// Update queuing position and playing patterns.
		if ( pHydrogen->getMode() == Song::Mode::Song ) {

			const long nPreviousPosition = m_pQueuing->getPatternStartTick() +
				m_pQueuing->getPatternTickPosition();

			const long long nNewFrame = Transport::computeFrameFromTick(
				static_cast<double>(nnTick),
				&m_pQueuing->m_fTickMismatch, 0, m_pHydrogen );
			updateSongTransport( static_cast<double>(nnTick),
										 nNewFrame, m_pQueuing );

			if ( isEndOfSongReached( m_pQueuing ) ) {
				// Queueing reached end of the song.
				return;
			}
		}
		else if ( pHydrogen->getMode() == Song::Mode::Pattern )	{

			const long long nNewFrame = Transport::computeFrameFromTick(
				static_cast<double>(nnTick),
				&m_pQueuing->m_fTickMismatch, 0, m_pHydrogen );
			updatePatternTransport( static_cast<double>(nnTick),
											nNewFrame, m_pQueuing );
		}
		
		//////////////////////////////////////////////////////////////
		// Metronome
		// Only trigger the metronome at a predefined rate.
		int nMetronomeTickPosition;
		if ( pSong->getPatternGroupVector()->size() == 0 ) {
			nMetronomeTickPosition = nnTick;
		} else {
			nMetronomeTickPosition = m_pQueuing->getPatternTickPosition();
		}

		if ( nMetronomeTickPosition % H2Core::nTicksPerQuarter == 0 ) {
			float fVelocity;
			
			// Depending on whether the metronome beat will be issued
			// at the beginning or in the remainder of the pattern,
			// two different sounds and events will be used.
			if ( nMetronomeTickPosition == 0 ) {
				fVelocity = VELOCITY_MAX;
			} else {
				fVelocity = VELOCITY_DEFAULT;
			}

			// Only trigger the sounds if the user enabled the
			// metronome.
			if ( m_pHydrogen->getPreferences()->m_bUseMetronome ) {
				auto pMetronomeNote = std::make_shared<Note>(
					m_pMetronomeInstrument, nnTick, fVelocity,
					PAN_DEFAULT,  // pan
					LENGTH_ENTIRE_SAMPLE
				);
				if ( nMetronomeTickPosition == 0 ) {
					pMetronomeNote->setKey( Note::keyFromIntClamp(
						static_cast<int>( Note::KeyDefault ) + 3
					) );
				}
				m_pMetronomeInstrument->enqueue( pMetronomeNote );
				pMetronomeNote->computeNoteStart( m_pHydrogen );
				m_songNoteQueue.push( pMetronomeNote );
			}
		}
			
		if ( pHydrogen->getMode() == Song::Mode::Song &&
			 pSong->getPatternGroupVector()->size() == 0 ) {
			// No patterns in song. We let transport roll in case
			// patterns will be added again and still use metronome.
			if ( m_pHydrogen->getPreferences()->m_bUseMetronome ) {
				continue;
			} else {
				return;
			}
		}
		//////////////////////////////////////////////////////////////
		// Update the notes queue.
		//
		// Supporting ticks with float precision:
		// - make FOREACH_NOTE_CST_IT_BOUND loop over all notes
		// `(_it)->first >= (_bound) && (_it)->first < (_bound + 1)`
		// - add remainder of pNote->getPosition() % 1 when setting
		// nnTick as new position.
		//
		const auto pPlayingPatterns = m_pQueuing->getPlayingPatterns();
		if ( pPlayingPatterns->size() != 0 ) {
			for ( auto nPat = 0; nPat < pPlayingPatterns->size(); ++nPat ) {
				auto pPattern = pPlayingPatterns->get( nPat );
				assert( pPattern != nullptr );
				Pattern::notes_t* notes = (Pattern::notes_t*)pPattern->getNotes();

				// Loop over all notes at tick nPatternTickPosition
				// (associated tick is determined by Note::__position
				// at the time of insertion into the Pattern).
				FOREACH_NOTE_CST_IT_BOUND_LENGTH(notes, it,
												 m_pQueuing->getPatternTickPosition(),
												 pPattern ) {
					auto pNote = it->second;
					if ( pNote != nullptr &&
						 pNote->getInstrument() != nullptr ) {
						auto pCopiedNote = std::make_shared<Note>( pNote );

						// Lead or Lag.
						// This property is set within the
						// NotePropertiesRuler and only applies to
						// notes picked up from patterns within
						// Hydrogen during transport.
						pCopiedNote->setHumanizeDelay(
							pCopiedNote->getHumanizeDelay() +
							static_cast<int>(
								static_cast<float>(pNote->getLeadLag()) *
								static_cast<float>(nLeadLagFactor) ));
						
						pCopiedNote->setPosition( nnTick );
						pCopiedNote->humanize( m_pHydrogen->getSong() );

					   /** Swing 16ths
						* delay the upbeat 16th-notes by a constant
						* (manual) offset.
						*
						* This must done _after_ setting the position
						* of the note.
						*/
						if ( ( ( m_pQueuing->getPatternTickPosition() %
								 ( H2Core::nTicksPerQuarter / 4 ) ) == 0 ) &&
							 ( ( m_pQueuing->getPatternTickPosition() %
								 ( H2Core::nTicksPerQuarter / 2 ) ) != 0 ) ) {
							pCopiedNote->swing( m_pHydrogen );
						}
						
						// This must be done _after_ setting the
						// position, humanization, and swing.
						pCopiedNote->computeNoteStart( m_pHydrogen );
						
						if ( pHydrogen->getMode() == Song::Mode::Song ) {
							// Onset of the current column + the percentage by
							// which the current column was already passed. For
							// large patterns the cursor will move slower and
							// for shorter faster within a column.
							const float fPos =
								static_cast<float>( m_pQueuing->getColumn() ) +
								( ( pCopiedNote->getPosition() -
									m_pQueuing->getPatternStartTick() ) %
								  m_pQueuing->getPatternSize() ) /
								static_cast<float>(m_pQueuing->getPatternSize());

							pCopiedNote->setVelocity( pCopiedNote->getVelocity() *
													   pAutomationPath->getValue( fPos ) );
						}

#if AUDIO_ENGINE_DEBUG
						AE_DEBUGLOG( QString( "m_pQueuing: %1, new note: %2" )
								  .arg( m_pQueuing->toQString() )
								  .arg( pCopiedNote->toQString() ) );
#endif

						pCopiedNote->getInstrument()->enqueue( pCopiedNote );
						m_songNoteQueue.push( pCopiedNote );
					}
				}
			}
		}
	}

	return;
}

void AudioEngine::noteOn( std::shared_ptr<Note> pNote )
{
	ASSERT_NO_EDITOR_MODE( m_pHydrogen );

	if ( ! ( getState() == State::Playing ||
			 getState() == State::CountIn ||
			 getState() == State::Ready ||
			 getState() == State::Testing ) ) {
		AE_ERRORLOG( QString( "Error the audio engine is not in unsupported state [%1]" )
					 .arg( AudioEngine::StateToQString( getState() ) ) );
		return;
	}

	m_midiNoteQueue.push_back( pNote );
}

void AudioEngine::play() {
	
	assert( m_pAudioDriver );

#ifdef H2CORE_HAVE_JACK
	if ( m_pHydrogen->hasJackTransport() ) {
		// Tell all other JACK clients to start as well and wait for
		// the JACK server to give the signal.
		std::dynamic_pointer_cast<JackDriver>( m_pAudioDriver )->startTransport();
		return;
	}
#endif

	setNextState( State::Playing );
}

void AudioEngine::stop() {
	assert( m_pAudioDriver );
	
#ifdef H2CORE_HAVE_JACK
	if ( m_pHydrogen->hasJackTransport() ) {

#if AUDIO_ENGINE_DEBUG
		AE_DEBUGLOG( "Stopping engine via JACK server" );
#endif

		// The Count In is done within Hydrogen directly and not coupled to JACK
		// transport.
		if ( getState() == State::CountIn ) {
			setNextState( State::Ready );
		}

		// Tell all other JACK clients to stop as well and wait for
		// the JACK server to give the signal.
		std::dynamic_pointer_cast<JackDriver>( m_pAudioDriver )->stopTransport();
		return;
	}
#endif

#if AUDIO_ENGINE_DEBUG
	AE_DEBUGLOG( "Mark audio engine to be stop" );
#endif
	
	setNextState( State::Ready );
}

double AudioEngine::getLeadLagInTicks() {
	return 5;
}

long long AudioEngine::getLeadLagInFrames( double fTick, Hydrogen* pHydrogen ) {
	double fTmp;
	const long long nFrameStart = Transport::computeFrameFromTick(
		fTick, &fTmp, 0, pHydrogen );
	const long long nFrameEnd = Transport::computeFrameFromTick(
		fTick + AudioEngine::getLeadLagInTicks(), &fTmp, 0, pHydrogen );

#if AUDIO_ENGINE_DEBUG
	AE_DEBUGLOG( QString( "nFrameStart: %1, nFrameEnd: %2, diff: %3, fTick: %4" )
				.arg( nFrameStart ).arg( nFrameEnd )
				.arg( nFrameEnd - nFrameStart ).arg( fTick, 0, 'f' ) );
#endif

	return nFrameEnd - nFrameStart;
}

const std::shared_ptr<PatternList> AudioEngine::getPlayingPatterns() const {
	if ( m_pPlayhead != nullptr ) {
		return m_pPlayhead->getPlayingPatterns();
	}
	return nullptr;
}

const std::shared_ptr<PatternList> AudioEngine::getNextPatterns() const {
	if ( m_pPlayhead != nullptr ) {
		return m_pPlayhead->getNextPatterns();
	}
	return nullptr;
}

long long AudioEngine::getCurrentFrame() const
{
	if ( m_state == AudioEngine::State::Playing ||
		 m_state == AudioEngine::State::Testing ) {
		// Current transport position.
		return m_pPlayhead->getFrame();
	}

	// In case the playback is stopped we pretend it is still
	// rolling using the realtime ticks while disregarding tempo
	// changes in the Timeline. This is important as we want to
	// continue playing back notes in the sampler and process
	// realtime events, by e.g. MIDI or Hydrogen's virtual
	// keyboard.
	return m_nRealtimeFrame;
}

QString AudioEngine::toQString( const QString& sPrefix, bool bShort ) const {
	QString s = Base::sPrintIndention;

	std::stringstream threadIdStream;
		threadIdStream << m_LockingThread;

	QString sOutput;
	if ( ! bShort ) {
		sOutput = QString( "%1[AudioEngine]\n" ).arg( sPrefix )
			.append( QString( "%1%2m_pSampler: %3\n" ).arg( sPrefix ).arg( s )
					 .arg( m_pSampler == nullptr ? "nullptr" :
						   m_pSampler->toQString( sPrefix + s, bShort ) ) )
			.append( QString( "%1%2m_pAudioDriver: %3\n" ).arg( sPrefix ).arg( s )
					 .arg( m_pAudioDriver == nullptr ? "nullptr" :
						   m_pAudioDriver->toQString( sPrefix + s, bShort ) ) )
			.append( QString( "%1%2m_pMidiDriver: %3\n" ).arg( sPrefix ).arg( s )
					 .arg( m_pMidiDriver == nullptr ? "nullptr" :
						   m_pMidiDriver->toQString( sPrefix + s, bShort ) ) );
		sOutput.append( QString( "%1%2m_fMasterPeak_L: %3\n" ).arg( sPrefix ).arg( s )
					 .arg( m_fMasterPeak_L ) )
			.append( QString( "%1%2m_fMasterPeak_R: %3\n" ).arg( sPrefix ).arg( s )
					 .arg( m_fMasterPeak_R ) )
			.append( QString( "%1%2m_LockingThread: %3\n" ).arg( sPrefix ).arg( s )
					 .arg( QString::fromStdString( threadIdStream.str() ) ) );
		sOutput.append( QString( "%1%2m_pLocker: " ).arg( sPrefix ).arg( s ) );
		if ( m_pLocker.file == nullptr || m_pLocker.function == nullptr ){
			sOutput.append( "was not locked yet\n" );
		}
		else {
			if ( m_pLocker.isLocked ) {
				sOutput.append( "is currently locked by: " );
			} else {
				sOutput.append( "was last locked by: " );
			}
			sOutput.append( QString( "[function: %1, line: %2, file: %3]\n" )
							.arg( m_pLocker.function ).arg( m_pLocker.line )
							.arg( m_pLocker.file ) );
		}
		sOutput.append( QString( "%1%2m_fProcessTime: %3\n" ).arg( sPrefix ).arg( s )
					 .arg( m_fProcessTime ) )
			.append( QString( "%1%2m_fMaxProcessTime: %3\n" ).arg( sPrefix ).arg( s )
					 .arg( m_fMaxProcessTime ) )
			.append( QString( "%1%2m_pPlayhead:\n").arg( sPrefix ).arg( s ) );
		if ( m_pPlayhead != nullptr ) {
			sOutput.append( QString( "%1" )
							.arg( m_pPlayhead->toQString( sPrefix + s, bShort ) ) );
		} else {
			sOutput.append( QString( "nullptr\n" ) );
		}
		sOutput.append( QString( "%1%2m_pQueuing:\n").arg( sPrefix ).arg( s ) );
		if ( m_pQueuing != nullptr ) {
			sOutput.append( QString( "%1" )
							.arg( m_pQueuing->toQString( sPrefix + s, bShort ) ) );
		} else {
			sOutput.append( QString( "nullptr\n" ) );
		}
		sOutput.append( QString( "%1%2m_fSongSizeInTicks: %3\n" ).arg( sPrefix ).arg( s )
					 .arg( m_fSongSizeInTicks, 0, 'f' ) )
			.append( QString( "%1%2m_nRealtimeFrame: %3\n" ).arg( sPrefix ).arg( s )
					 .arg( m_nRealtimeFrame ) )
			.append( QString( "%1%2m_state: %3\n" ).arg( sPrefix ).arg( s )
					 .arg( StateToQString( m_state ) ) )
			.append( QString( "%1%2m_nextState: %3\n" ).arg( sPrefix ).arg( s )
					 .arg( StateToQString( m_nextState ) ) )
			.append( QString( "%1%2m_songNoteQueue: length = %3\n" ).arg( sPrefix ).arg( s )
					 .arg( m_songNoteQueue.size() ) )
			.append( QString( "%1%2m_midiNoteQueue: [" ).arg( sPrefix ).arg( s ) );
		for ( const auto& nn : m_midiNoteQueue ) {
			if ( nn != nullptr ) {
				sOutput.append( nn->toQString( sPrefix + s, bShort ) ).append( "\n" );
			}
		}
		sOutput.append( QString( "]\n%1%2m_pMetronomeInstrument: %3\n" ).arg( sPrefix ).arg( s )
					 .arg( m_pMetronomeInstrument == nullptr ? "nullptr" :
						   m_pMetronomeInstrument->toQString( sPrefix + s, bShort ) ) )
			.append( QString( "%1%2m_fNextBpm: %3\n" ).arg( sPrefix ).arg( s )
					 .arg( m_fNextBpm, 0, 'f' ) )
			.append( QString( "%1%2m_fLastTickEnd: %3\n" ).arg( sPrefix ).arg( s )
					 .arg( m_fLastTickEnd, 0, 'f' ) )
			.append( QString( "%1%2m_bLookaheadApplied: %3\n" ).arg( sPrefix ).arg( s )
					 .arg( m_bLookaheadApplied ) )
			.append( QString( "%1%2m_nLoopsDone: %3\n" ).arg( sPrefix ).arg( s )
					 .arg( m_nLoopsDone ) )
			.append( QString( "%1%2m_nLastLoopFrame: %3\n" ).arg( sPrefix ).arg( s )
					 .arg( m_nLastLoopFrame ) )
			.append( QString( "%1%2nMaxTimeHumanize: %3\n" ).arg( sPrefix ).arg( s )
					 .arg( AudioEngine::nMaxTimeHumanize ) )
			.append( QString( "%1%2fHumanizeVelocitySD: %3\n" ).arg( sPrefix ).arg( s )
					 .arg( AudioEngine::fHumanizeVelocitySD ) )
			.append( QString( "%1%2fHumanizePitchSD: %3\n" ).arg( sPrefix ).arg( s )
					 .arg( AudioEngine::fHumanizePitchSD ) )
			.append( QString( "%1%2fHumanizeTimingSD: %3\n" ).arg( sPrefix ).arg( s )
					 .arg( AudioEngine::fHumanizeTimingSD ) );
	}
	else {
		sOutput = QString( "[AudioEngine] " )
			.append( QString( "m_pSampler: %1" )
					 .arg( m_pSampler == nullptr ? "nullptr" :
						   m_pSampler->toQString( "", bShort ) ) )
			.append( QString( ", m_pAudioDriver: %1" )
					 .arg( m_pAudioDriver == nullptr ? "nullptr" :
						   m_pAudioDriver->toQString( "", bShort ) ) )
			.append( QString( ", m_pMidiDriver: %1" )
					 .arg( m_pMidiDriver == nullptr ? "nullptr" :
						   m_pMidiDriver->toQString( "", bShort ) ) );
		sOutput.append( QString( ", m_fMasterPeak_L: %1" )
					 .arg( m_fMasterPeak_L ) )
			.append( QString( ", m_fMasterPeak_R: %1" )
					 .arg( m_fMasterPeak_R ) )
			.append( QString( ", m_LockingThread: %1" )
					 .arg( QString::fromStdString( threadIdStream.str() ) ) );
		sOutput.append( ", m_pLocker: " );
		if ( m_pLocker.file == nullptr || m_pLocker.function == nullptr ){
			sOutput.append( "was not locked yet" );
		}
		else {
			if ( m_pLocker.isLocked ) {
				sOutput.append( "is currently locked by: " );
			} else {
				sOutput.append( "was last locked by: " );
			}
			sOutput.append( QString( "[function: %1, line: %2, file: %3]" )
							.arg( m_pLocker.function ).arg( m_pLocker.line )
							.arg( m_pLocker.file ) );
		}
		sOutput.append( QString( ", m_fProcessTime: %1" )
					 .arg( m_fProcessTime ) )
			.append( QString( ", m_fMaxProcessTime: %1" )
					 .arg( m_fMaxProcessTime ) )
			.append( ", m_pPlayhead: ");
		if ( m_pPlayhead != nullptr ) {
			sOutput.append( QString( "%1" )
							.arg( m_pPlayhead->toQString( sPrefix + s, bShort ) ) );
		} else {
			sOutput.append( "nullptr" );
		}
		sOutput.append( ", m_pQueuing: " );
		if ( m_pQueuing != nullptr ) {
			sOutput.append( QString( "%1" )
							.arg( m_pQueuing->toQString( sPrefix + s, bShort ) ) );
		} else {
			sOutput.append( "nullptr" );
		}
		sOutput.append( QString( ", m_fSongSizeInTicks: %1" )
					 .arg( m_fSongSizeInTicks, 0, 'f' ) )
			.append( QString( ", m_nRealtimeFrame: %1" )
					 .arg( m_nRealtimeFrame ) )
			.append( QString( ", m_state: %1" )
					 .arg( StateToQString( m_state ) ) )
			.append( QString( ", m_nextState: %1" )
					 .arg( StateToQString( m_nextState ) ) )
			.append( QString( ", m_songNoteQueue: length = %1" )
					 .arg( m_songNoteQueue.size() ) )
			.append( ", m_midiNoteQueue: [" );
		for ( const auto& nn : m_midiNoteQueue ) {
			if ( nn != nullptr ) {
				sOutput.append( QString( "[%1], " ).arg( nn->prettyName() ) );
			}
		}
		sOutput.append( QString( "], m_pMetronomeInstrument: %1" )
					 .arg( m_pMetronomeInstrument == nullptr ? "nullptr" :
						   m_pMetronomeInstrument->toQString( sPrefix + s, bShort ) ) )
			.append( QString( ", m_fNextBpm: %1" )
					 .arg( m_fNextBpm, 0, 'f' ) )
			.append( QString( ", m_fLastTickEnd: %1" )
					 .arg( m_fLastTickEnd, 0, 'f' ) )
			.append( QString( ", m_bLookaheadApplied: %1" )
					 .arg( m_bLookaheadApplied ) )
			.append( QString( ", m_nLoopsDone: %1" )
					 .arg( m_nLoopsDone ) )
			.append( QString( ", m_nLastLoopFrame: %1" )
					 .arg( m_nLastLoopFrame ) )
			.append( QString( ", nMaxTimeHumanize: %1" )
					 .arg( AudioEngine::nMaxTimeHumanize ) )
			.append( QString( ", fHumanizeVelocitySD: %1" )
					 .arg( AudioEngine::fHumanizeVelocitySD ) )
			.append( QString( ", fHumanizePitchSD: %1" )
					 .arg( AudioEngine::fHumanizePitchSD ) )
			.append( QString( ", fHumanizeTimingSD: %1" )
					 .arg( AudioEngine::fHumanizeTimingSD ) );
	}
	
	return sOutput;
}

QString AudioEngine::StateToQString( const State& state ) {
	switch( state ) {
	case State::Uninitialized:
		return "Uninitialized";
	case State::Initialized:
		return "Initialized";
	case State::Prepared:
		return "Prepared";
	case State::Ready:
		return "Ready";
	case State::CountIn:
		return "CountIn";
	case State::Playing:
		return "Playing";
	case State::Testing:
		return "Testing";
	default:
		return QString( "Unknown state [%1]" )
			.arg( static_cast<int>(state) );
	}
}

QString AudioEngine::getDriverNames() const {
	Preferences::AudioDriver audioDriver = Preferences::AudioDriver::Null;
	QString sMidiDriver( "unknown" );

	if ( m_pAudioDriver == nullptr ) {
		audioDriver = Preferences::AudioDriver::None;
	}
	else if ( std::dynamic_pointer_cast<JackDriver>( m_pAudioDriver ) !=
			  nullptr ) {
		audioDriver = Preferences::AudioDriver::Jack;
	}
	else if ( std::dynamic_pointer_cast<PortAudioDriver>( m_pAudioDriver ) !=
			  nullptr ) {
		audioDriver = Preferences::AudioDriver::PortAudio;
	}
	else if ( std::dynamic_pointer_cast<CoreAudioDriver>( m_pAudioDriver ) !=
			  nullptr ) {
		audioDriver = Preferences::AudioDriver::CoreAudio;
	}
	else if ( std::dynamic_pointer_cast<PulseAudioDriver>( m_pAudioDriver ) !=
			  nullptr ) {
		audioDriver = Preferences::AudioDriver::PulseAudio;
	}
	else if ( std::dynamic_pointer_cast<OssDriver>( m_pAudioDriver ) !=
			  nullptr ) {
		audioDriver = Preferences::AudioDriver::Oss;
	}
	else if ( std::dynamic_pointer_cast<AlsaAudioDriver>( m_pAudioDriver ) !=
			  nullptr ) {
		audioDriver = Preferences::AudioDriver::Alsa;
	}
	else if ( const auto pSw =
				  std::dynamic_pointer_cast<SoftwareDriver>( m_pAudioDriver ) ) {
		// One software driver (ADR 0031): producesAudio == the former Fake,
		// otherwise the former (now clocked) Null/headless.
		audioDriver = pSw->getProducesAudio() ?
			Preferences::AudioDriver::Fake : Preferences::AudioDriver::Null;
	}
	// StubAudioDriver is no longer instantiated as a fallback (→ SoftwareDriver), but it
	// remains the base of not-compiled backend stubs (Alsa/Jack/… without their
	// libs), which a real instance would surface here as their own kind above.
	else if ( std::dynamic_pointer_cast<StubAudioDriver>( m_pAudioDriver ) !=
			  nullptr ) {
		audioDriver = Preferences::AudioDriver::Null;
	}
	else if ( std::dynamic_pointer_cast<DiskWriterDriver>( m_pAudioDriver ) !=
			  nullptr ) {
		audioDriver = Preferences::AudioDriver::Disk;
	}
	else if ( std::dynamic_pointer_cast<PluginAudioDriver>( m_pAudioDriver ) !=
			  nullptr ) {
		audioDriver = Preferences::AudioDriver::Plugin;
	}

	if ( m_pMidiDriver == nullptr ) {
		sMidiDriver = "nullptr";
#ifdef H2CORE_HAVE_ALSA
	}
	else if ( std::dynamic_pointer_cast<AlsaMidiDriver>( m_pMidiDriver ) !=
			  nullptr ) {
		sMidiDriver = "ALSA";
#endif
#ifdef H2CORE_HAVE_PORTMIDI
	}
	else if ( std::dynamic_pointer_cast<PortMidiDriver>( m_pMidiDriver ) !=
			  nullptr ) {
		sMidiDriver = "PortMidi";
#endif
#ifdef H2CORE_HAVE_COREMIDI
	}
	else if ( std::dynamic_pointer_cast<CoreMidiDriver>( m_pMidiDriver ) !=
			  nullptr ) {
		sMidiDriver = "CoreMidi";
#endif
#ifdef H2CORE_HAVE_JACK
	}
	else if ( std::dynamic_pointer_cast<JackDriver>( m_pMidiDriver ) !=
			  nullptr ) {
		sMidiDriver = "JACK";
#endif
	}
	else if ( std::dynamic_pointer_cast<LoopBackMidiDriver>( m_pMidiDriver ) !=
			  nullptr ) {
		sMidiDriver = "LoopBack";
	}
	else if ( std::dynamic_pointer_cast<PluginMidiDriver>( m_pMidiDriver ) !=
			  nullptr ) {
		sMidiDriver = "Plugin";
	}

	QString sAudioDriver( Preferences::audioDriverToQString( audioDriver ) );
	if ( audioDriver == Preferences::AudioDriver::Null ||
		 audioDriver == Preferences::AudioDriver::Fake ) {
		sAudioDriver = "Soft";
	}

	auto res = QString( "%1|%2" ).arg( sAudioDriver ).arg( sMidiDriver );

	return std::move( res );
}


void AudioEngine::assertLocked( const QString& sClass, const char* sFunction,
								const QString& sMsg ) {
#ifndef NDEBUG
	if ( m_LockingThread != std::this_thread::get_id() ) {
		// Is there a more convenient way to convert the thread id to QSTring?
		std::stringstream tmpStream;
		tmpStream << std::this_thread::get_id();
		ERRORLOG( QString( "[thread id: %1] [%2::%3] %4" )
				  .arg( QString::fromStdString( tmpStream.str() ) )
				  .arg( sClass ).arg( sFunction ).arg( sMsg ) );
		__logger->flush();
		assert( false );
	}
#endif
}

void AudioEngineLocking::assertAudioEngineLocked( const QString& sClass,
												  const char* sFunction,
												  const QString& sMsg ) const
{
#ifndef NDEBUG
		if ( m_bNeedsLock ) {
			// AudioEngineLocking is a standalone locking mixin with no back-pointer
			// to an engine. Rather than reach for a process-wide singleton, consult
			// the AudioEngine the calling thread has locked (ADR 0015): if it holds
			// none, the data structure is being touched without the required lock.
			AudioEngine* pEngine = AudioEngine::lockedEngineForThread();
			if ( pEngine != nullptr ) {
				pEngine->assertLocked( sClass, sFunction, sMsg );
			}
			else {
				assert( false );
			}
		}
#endif
}

}; // namespace H2Core
