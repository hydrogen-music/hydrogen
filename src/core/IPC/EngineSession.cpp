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

#include <core/IPC/EngineSession.h>

#include <core/AudioEngine/AudioEngine.h>
#include <core/AudioEngine/Transport.h>
#include <core/Basics/Drumkit.h>
#include <core/Basics/Event.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Pattern.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Song.h>
#include <core/EventQueue.h>
#include <core/Hydrogen.h>
#include <core/IPC/IpcChannel.h>
#include <core/IPC/IpcEngineBridge.h>
#include <core/IPC/IpcMessage.h>
#include <core/IPC/IpcServer.h>
#include <core/IPC/EngineEventSink.h>
#include <core/IPC/EngineTelemetry.h>
#include <core/IPC/EngineTelemetryShm.h>
#include <core/Logger.h>

#include <algorithm>
#include <chrono>
#include <thread>

#include <QtCore/QThread>

namespace H2Core {

EngineSession::EngineSession( Hydrogen* pEngine, const QString& sEndpoint )
	: m_pEngine( pEngine )
	, m_sEndpoint( sEndpoint )
	, m_bRunning( true )
	, m_pThread( nullptr )
	, m_pTelemetry( nullptr ) {
}

EngineSession::~EngineSession() {
	stop();
	delete m_pThread;
}

std::unique_ptr<EngineSession> EngineSession::start(
	Hydrogen* pEngine, const QString& sEndpoint, int nListenTimeoutMs ) {
	if ( pEngine == nullptr || sEndpoint.isEmpty() ) {
		return nullptr;
	}

	std::unique_ptr<EngineSession> pSession(
		new EngineSession( pEngine, sEndpoint ) );

	// The serve loop reports the listen outcome through this promise so start()
	// can fail fast (and synchronously) if the endpoint can't be bound.
	auto pListenResult = std::make_shared<std::promise<bool>>();
	auto listenFuture = pListenResult->get_future();

	EngineSession* pRaw = pSession.get();
	pSession->m_pThread = QThread::create(
		[pRaw, pListenResult]() { pRaw->serve( pListenResult ); } );
	pSession->m_pThread->start();

	if ( listenFuture.wait_for( std::chrono::milliseconds( nListenTimeoutMs ) ) !=
			 std::future_status::ready ||
		 ! listenFuture.get() ) {
		pSession->stop();
		return nullptr;
	}

	return pSession;
}

void EngineSession::stop() {
	m_bRunning.store( false );
	if ( m_pThread != nullptr ) {
		m_pThread->wait();
	}
}

void EngineSession::setEventSink( EngineEventSink* pEventSink ) {
	// Store first, then drain. The bridge bumps the in-flight counter
	// (seq_cst) BEFORE loading the sink pointer, so any bridge load
	// that still sees the old pointer is already counted here: the
	// drain observes it and waits for that call to finish. Once this
	// returns, no further callback targets the previous sink — the
	// caller may destroy it (unregister-before-destroy contract).
	m_pEventSink.store( pEventSink, std::memory_order_seq_cst );
	while ( m_nSinkInFlight.load( std::memory_order_seq_cst ) > 0 ) {
		std::this_thread::yield();
	}
}

void EngineSession::serve( std::shared_ptr<std::promise<bool>> pListenResult ) {
	// All IPC work on this thread (command dispatch, song/kit load,
	// telemetry) belongs to this engine instance: route its logging to the
	// instance logger (ADR 0015, T1.6).
	Logger::Scope loggerScope( m_pEngine->getLogger() );
	// IpcServer + accepted channel are created and used only on this thread - a
	// QLocalSocket/Server is thread-affine (its QSocketNotifier may only be pumped
	// on the Qt-managed thread that owns it).
	IpcServer server;
	const bool bListening = server.listen( m_sEndpoint );
	pListenResult->set_value( bListening );
	if ( ! bListening ) {
		return;
	}

	// Publish a telemetry block keyed off the endpoint so an editor that knows
	// only `--connect-via-ipc <endpoint>` can attach and follow the headless
	// engine's playhead (ADR 0018/0031). Lives on this bridge thread; failure
	// is non-fatal (the editor then falls back to events-only sync).
	m_pTelemetry = std::make_unique<EngineTelemetryShm>();
	if ( ! m_pTelemetry->create(
			 EngineTelemetryShm::keyForEndpoint( m_sEndpoint ) ) ) {
		m_pTelemetry.reset();
	}

	while ( m_bRunning.load() ) {
		IpcChannel* pConn = server.waitForChannel( m_nPollTimeoutMs );
		if ( pConn == nullptr ) {
			// No editor attached: keep the EventQueue from overflowing and
			// the recorded MIDI notes from piling up (nothing else consumes
			// them in the split). A registered sink still receives the
			// drained events and telemetry (ADR 0035 UI-3).
			drainEvents();
			discardMidiNotes();
			publishTelemetry();
			continue;
		}

		// An editor attached: prime its mirror with the current selection and
		// record state, then serve the connection until it drops (or we are
		// stopped). The runtime event pipeline only carries *changes* — a
		// selection made before the editor attached would otherwise never
		// reach it. GUI editors re-pull the full state (song first) via
		// HydrogenApp::syncViaIpc; this push gives every editor an immediate
		// baseline. (An instrument number beyond the mirror's local kit clamps
		// to "no selection" until the song syncs — syncViaIpc corrects it.)
		IPCLOG( QString( "Editor connected to endpoint [%1]" )
					.arg( m_sEndpoint ) );
		// Drain anything still queued first (bounded by the poll window since
		// the last discardEvents), so the priming below supersedes stale
		// events — e.g. one queued before a Suppress-writer clamped the
		// stored selection without pushing a new event.
		// Replay errors retained while no editor was attached first, so
		// the editor receives them in chronological order ahead of the
		// live queue (ADR 0026 point 9).
		flushPendingErrors( pConn );
		forwardEvents( pConn );
		// Plain unsynchronized reads on this bridge thread, like the telemetry
		// snapshot: word-sized values, benign tearing-wise.
		pConn->send( IpcMessage::fromEvent(
			Event::Type::SelectedPatternChanged,
			m_pEngine->getSelectedPatternNumber(), 0 ) );
		pConn->send( IpcMessage::fromEvent(
			Event::Type::SelectedInstrumentChanged,
			m_pEngine->getSelectedInstrumentNumber(), 0 ) );
		pConn->send( IpcMessage::fromEvent(
			Event::Type::RecordModeChanged,
			static_cast<int>( m_pEngine->getRecordEnabled() ), 0 ) );
		while ( m_bRunning.load() && pConn->isConnected() ) {
			IpcMessage msg;
			if ( pConn->receive( msg, m_nPollTimeoutMs, false ) ) {
				handleMessage( pConn, msg );
			}
			forwardEvents( pConn );
			forwardMidiNotes( pConn );
			publishTelemetry();
		}

		// The editor went away; drop our end and loop back to accept a respawn
		// (the engine survives editor disconnect/crash, ADR 0016).
		IPCLOG( "Editor disconnected" );
		delete pConn;
	}
}

void EngineSession::handleMessage( IpcChannel* pConn, const IpcMessage& msg ) {
	if ( pConn == nullptr ) {
		return;
	}
	if ( msg.getOpcode() == IpcOpcode::Hello ) {
		// The compatibility gate (ADR 0018): the editor's hello carries its
		// version identity, but only the wire-protocol tag decides. A
		// mismatched — or legacy/garbled — hello is refused: close without
		// answering. The serve loop then returns to accepting; the engine
		// itself keeps running.
		const IpcHelloVersion editorVersion = msg.helloVersion();
		if ( ! ipcHelloVersionsCompatible( editorVersion,
										   IpcHelloVersion::local() ) ) {
			WARNINGLOG( QString( "Refusing editor with incompatible IPC "
								 "protocol [%1]; this engine announces "
								 "[%2]" )
						 .arg( editorVersion.toQString() )
						 .arg( IpcHelloVersion::local().toQString() ) );
			pConn->close();
			return;
		}
		// Compatible: answer with our own identity, correlated to the
		// request id so the editor's request()-based handshake finds the
		// reply (ADR 0030).
		IpcMessage reply = IpcMessage::hello();
		reply.setRequestId( msg.getRequestId() );
		pConn->send( reply );
	}
	else if ( msg.getRequestId() != 0 ) {
		// Request/response tier (ADR 0030): answer with a correlated Reply.
		pConn->send( IpcEngineBridge::handleRequest( msg, m_pEngine ) );
	}
	else {
		// Fire-and-forget command.
		IpcEngineBridge::dispatchCommand( msg, m_pEngine );
	}
}

void EngineSession::fanOutToSink( const Event* pEvent ) {
	if ( pEvent == nullptr ) {
		return;
	}
	// The sink sees exactly the engine-origin stream the wire carries:
	// editor-internal events never reach it.
	if ( ! isEngineOriginEvent( pEvent->getType() ) ) {
		return;
	}
	// Fresh load per event: an unregister takes effect for every event
	// popped after it, even mid-burst (setEventSink contract). The
	// guard keeps the sink alive across the call (see SinkGuard).
	SinkGuard guard( m_nSinkInFlight );
	auto* pSink = m_pEventSink.load( std::memory_order_seq_cst );
	if ( pSink != nullptr ) {
		pSink->onEvent( pEvent->getType(), pEvent->getValue(),
						pEvent->getId() );
	}
}

void EngineSession::forwardEvents( IpcChannel* pConn ) {
	if ( m_pEngine == nullptr ) {
		return;
	}
	EventQueue* pQueue = m_pEngine->getEventQueue();
	if ( pQueue == nullptr ) {
		return;
	}
	std::unique_ptr<Event> pEvent;
	while ( ( pEvent = pQueue->popEvent() ) != nullptr ) {
		fanOutToSink( pEvent.get() );
		// forwardEvent() drops editor-internal events itself.
		IpcEngineBridge::forwardEvent( *pConn, pEvent->getType(),
									   pEvent->getValue(), pEvent->getId() );
	}
}

namespace {

/** Swap out the engine's pending recorded MIDI notes.
 * Hydrogen::addRealtimeNote() pushes on the audio thread; the queue's own
 * midi-note lock serializes that push against this swap. Both critical
 * sections are a single vector operation, so neither side can stall the
 * other — the audio engine lock is not involved at all (ADR 0030 batch
 * 2q). */
std::vector<EventQueue::AddMidiNoteVector> drainMidiNotes( Hydrogen* pEngine ) {
	std::vector<EventQueue::AddMidiNoteVector> notes;
	if ( pEngine == nullptr ) {
		return notes;
	}
	auto pQueue = pEngine->getEventQueue();
	if ( pQueue == nullptr ) {
		return notes;
	}
	return pQueue->drainMidiNoteActions();
}

}

void EngineSession::forwardMidiNotes( IpcChannel* pConn ) {
	if ( pConn == nullptr ) {
		return;
	}
	// Send outside the audio engine lock: a potentially blocking write
	// must never hold it.
	for ( const auto& noteAction : drainMidiNotes( m_pEngine ) ) {
		pConn->send( IpcMessage::fromMidiNote( noteAction ) );
	}
}

void EngineSession::discardMidiNotes() {
	drainMidiNotes( m_pEngine );
}

void EngineSession::drainEvents() {
	if ( m_pEngine == nullptr ) {
		return;
	}
	EventQueue* pQueue = m_pEngine->getEventQueue();
	if ( pQueue == nullptr ) {
		return;
	}
	std::unique_ptr<Event> pEvent;
	while ( ( pEvent = pQueue->popEvent() ) != nullptr ) {
		fanOutToSink( pEvent.get() );
		// Errors must survive the detached phase: the editor attaches
		// later and the user still needs to see e.g. the OSC port-busy
		// popup from engine boot (ADR 0026 point 9). Bounded so a
		// driver error storm can not grow the buffer unbounded.
		if ( pEvent->getType() == Event::Type::Error ) {
			if ( m_pendingErrorCodes.size() >=
				 static_cast<size_t>( nMaxPendingErrors ) ) {
				m_pendingErrorCodes.pop_front();
			}
			m_pendingErrorCodes.push_back( pEvent->getValue() );
		}
	}
}

void EngineSession::flushPendingErrors( IpcChannel* pConn ) {
	if ( pConn == nullptr ) {
		return;
	}
	for ( const int nErrorCode : m_pendingErrorCodes ) {
		// nInvalidId: the replay carries no engine-side event id (the
		// editor assigns a fresh one when re-queueing).
		IpcEngineBridge::forwardEvent(
			*pConn, Event::Type::Error, nErrorCode, Event::nInvalidId );
	}
	m_pendingErrorCodes.clear();
}

EngineTelemetrySnapshot EngineSession::buildTelemetrySnapshot( Hydrogen* pEngine ) {
	EngineTelemetrySnapshot snapshot;
	if ( pEngine == nullptr ) {
		return snapshot;
	}
	auto pAudioEngine = pEngine->getAudioEngine();
	if ( pAudioEngine == nullptr ) {
		return snapshot;
	}

	// The peaks are read consume-style (read + reset, ADR 0027): in the
	// headless engine process no GUI consumes them, so a plain read would
	// latch at the running maximum. The consume is a read-modify-write that
	// must not race the audio thread's max-hold, so take the engine lock with
	// a small budget (the audio thread itself only try-locks, so this can not
	// starve it). On contention the snapshot degrades to the transport-only
	// fields — meters blip for one cycle, which the lossy-tolerant telemetry
	// classification (ADR 0018) accepts.
	const bool bLocked = pAudioEngine->tryLockFor(
		std::chrono::microseconds( 2000 ), RIGHT_HERE );

	auto pPlayhead = pAudioEngine->getPlayhead();
	if ( pPlayhead != nullptr ) {
		snapshot.frame = pPlayhead->getFrame();
		snapshot.tick = static_cast<int32_t>( pPlayhead->getTick() );
		snapshot.bar = static_cast<int32_t>( pPlayhead->getBar() );
		snapshot.beat = static_cast<int32_t>( pPlayhead->getBeat() );
		snapshot.bpm = pPlayhead->getBpm();
	}
	// An export session rolls the engine's transport for a background
	// render, not for the user — the user-facing transport is parked
	// (Hydrogen::startExportSession stops it). Reporting the render as
	// playing would roll the editor's mirror via the telemetry
	// play-follow, and a stale in-flight snapshot re-arms it even
	// after the engine's final stop.
	if ( pEngine->getIsExportSessionActive() ) {
		snapshot.playing = 0;
	}
	else {
		snapshot.playing =
			( pAudioEngine->getState() == AudioEngine::State::Playing ) ? 1 : 0;
	}

	// Process time of the authoritative engine (plain reads; advisory).
	snapshot.procTimeCur = pAudioEngine->getProcessTime();
	snapshot.procTimeMax = pAudioEngine->getMaxProcessTime();

	if ( bLocked ) {
		pAudioEngine->consumeMasterPeaks( snapshot.masterPeakL,
										  snapshot.masterPeakR );

		auto pSong = pEngine->getSong();
		if ( pSong != nullptr && pSong->getDrumkit() != nullptr ) {
			// Per-instrument peaks in drumkit order — the same order the
			// editor's mirror applies them in. Instruments beyond the fixed
			// cap get no meter (ADR 0018).
			const auto pInstruments = pSong->getDrumkit()->getInstruments();
			const int nCount = std::min( static_cast<int>( pInstruments->size() ),
										 ENGINE_TELEMETRY_MAX_INSTRUMENTS );
			for ( int ii = 0; ii < nCount; ++ii ) {
				auto pInstrument = pInstruments->get( ii );
				if ( pInstrument == nullptr ) {
					continue;
				}
				pInstrument->consumePeaks( snapshot.peakL[ ii ],
										   snapshot.peakR[ ii ] );
			}
			snapshot.instPeakCount = static_cast<uint16_t>( nCount );

			// Playback-track peaks, consumed for the same latch reason as
			// above: without a GUI consumer in the headless process a plain
			// read would never fall.
			auto pPlaybackTrack = pSong->getPlaybackTrackInstrument();
			if ( pPlaybackTrack != nullptr ) {
				pPlaybackTrack->consumePeaks( snapshot.playbackTrackPeakL,
											  snapshot.playbackTrackPeakR );
			}
		}

		pAudioEngine->unlock();
	}

	return snapshot;
}

std::optional<EngineInfoSnapshot> EngineSession::buildInfoSnapshot(
	Hydrogen* pEngine )
{
	if ( pEngine == nullptr ) {
		return std::nullopt;
	}
	auto pAudioEngine = pEngine->getAudioEngine();
	if ( pAudioEngine == nullptr ) {
		return std::nullopt;
	}

	// The song's structure is read under the same small-budget try-lock
	// as the telemetry build (ADR 0018): the lock's invariant — all
	// song-structural mutations take it — is what makes these reads
	// safe on this thread, and the budget keeps a contended audio
	// thread from stalling. On contention the cycle degrades to "skip"
	// (nullopt): the consumer keeps its last snapshot instead of seeing
	// a blank one that would read as "no song".
	const bool bLocked = pAudioEngine->tryLockFor(
		std::chrono::microseconds( 2000 ), RIGHT_HERE );
	if ( ! bLocked ) {
		return std::nullopt;
	}

	EngineInfoSnapshot info;
	const auto pSong = pEngine->getSong();
	if ( pSong != nullptr ) {
		info.sSongName = pSong->getName();
		info.sSongPath = pSong->getPath();
		const auto pDrumkit = pSong->getDrumkit();
		if ( pDrumkit != nullptr ) {
			info.sDrumkitName = pDrumkit->getName();
		}
		info.mode = pSong->getMode();

		if ( info.mode == Song::Mode::Song ) {
			const auto pPatternList = pSong->getPatternList();
			if ( pPatternList != nullptr ) {
				int nPatterns = 0;
				for ( const auto& ppPattern : *pPatternList ) {
					if ( ppPattern != nullptr &&
						 ppPattern->getNotes()->size() > 0 ) {
						++nPatterns;
					}
				}
				info.nPatternCount = nPatterns;
			}
			const auto pColumns = pSong->getPatternGroupVector();
			if ( pColumns != nullptr ) {
				info.nColumnCount = static_cast<int>( pColumns->size() );
			}
			const auto pPlayhead = pAudioEngine->getPlayhead();
			if ( pPlayhead != nullptr ) {
				info.nCurrentColumn = pPlayhead->getColumn();
			}
			// The transport pre-populates its playing patterns for the
			// current position even while idle — the row shows what
			// actually sounds, so only the playing state gates the read.
			// An export session rolls the transport for a background
			// render, not for the user: it must not read as playback
			// (the telemetry build zeroes `playing` for the same
			// reason).
			if ( pAudioEngine->getState() == AudioEngine::State::Playing &&
				 ! pEngine->getIsExportSessionActive() ) {
				const auto pPlayingPatterns =
					pAudioEngine->getPlayingPatterns();
				if ( pPlayingPatterns != nullptr ) {
					for ( int ii = 0; ii < pPlayingPatterns->size(); ++ii ) {
						const auto pPattern = pPlayingPatterns->get( ii );
						if ( pPattern != nullptr ) {
							info.playingPatterns.push_back(
								pPattern->getName() );
						}
					}
				}
			}
		}
		else if ( info.mode == Song::Mode::Pattern ) {
			const auto pPatternList = pSong->getPatternList();
			const int nPattern = pEngine->getSelectedPatternNumber();
			if ( pPatternList != nullptr && nPattern >= 0 &&
				 nPattern < pPatternList->size() ) {
				const auto pPattern = pPatternList->get( nPattern );
				if ( pPattern != nullptr ) {
					info.sPatternName = pPattern->getName();
					info.nPatternLength = pPattern->getLength();
					info.nPatternNoteCount = static_cast<int>(
						pPattern->getNotes()->size() );
				}
			}
		}
	}

	pAudioEngine->unlock();
	return info;
}

void EngineSession::publishTelemetry() {
	// In-flight guard around the whole publish: setEventSink() drains
	// the counter before returning, so the registered sink outlives
	// both callbacks (unregister-before-destroy contract).
	SinkGuard guard( m_nSinkInFlight );
	auto* pSink = m_pEventSink.load( std::memory_order_seq_cst );
	if ( pSink == nullptr && m_pTelemetry == nullptr ) {
		return;
	}
	// Published from the bridge thread at the serve-loop cadence (~50 ms), not
	// from the audio thread per buffer (amendment to ADR 0018): 20 Hz covers
	// the editor's meter refresh while keeping the audio thread 100% IPC-free.
	// The seqlock store keeps the editor's copy tear-free; values the audio
	// thread races on (playhead, peaks) are advisory and lossy-tolerant.
	// Built once for both consumers: the sink callback and the SHM store see
	// the same snapshot, and the peaks are consumed exactly once.
	const EngineTelemetrySnapshot snapshot =
		buildTelemetrySnapshot( m_pEngine );
	if ( pSink != nullptr ) {
		pSink->onMeterSnapshot( snapshot );
	}
	if ( m_pTelemetry != nullptr ) {
		m_pTelemetry->store( snapshot );
	}
	// The info snapshot rides the same cycle (ADR 0035 UI-3): the
	// song-level state the embedded UI's info section shows, built
	// under the same small-budget lock. A degraded cycle skips
	// delivery — the consumer keeps its last snapshot.
	if ( pSink != nullptr ) {
		if ( const auto info = buildInfoSnapshot( m_pEngine ) ) {
			pSink->onInfoSnapshot( *info );
		}
	}
}

}
