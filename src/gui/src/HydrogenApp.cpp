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

#include "HydrogenApp.h"
#include "DialogProvider.h"


#include <core/Basics/Drumkit.h>
#include <core/Basics/Event.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentComponent.h>
#include <core/Basics/InstrumentLayer.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Playlist.h>
#include <core/config.h>
#include <core/EventQueue.h>
#include <core/IEngineAccess.h>
#include <core/IPC/EditorSession.h>
#include <core/IPC/EditorStateMirror.h>
#include <core/IPC/IpcChannel.h>
#include <core/IPC/IpcEngineAccess.h>
#include <core/IPC/IpcMessage.h>
#include <core/IO/AudioDriverInfo.h>
#include <core/IO/MidiDriverInfo.h>
#include <core/LocalEngineAccess.h>
#include <core/Helpers/Filesystem.h>
#include <core/Hydrogen.h>
#include <core/Preferences/Preferences.h>
#include <core/SoundLibrary/SoundLibraryDatabase.h>
#include <core/Version.h>

#include "AudioEngineInfoForm.h"
#include <core/CommonStrings.h>
#include "Director.h"
#include "Footer/Footer.h"
#include "FilesystemInfoForm.h"
#include "Rack/ComponentEditor/ComponentEditor.h"
#include "Rack/InstrumentEditor.h"
#include "Rack/Rack.h"
#include "MainForm.h"
#include "Mixer/Mixer.h"
#include "PatternEditor/PatternEditorPanel.h"
#include "PatternEditor/PatternEditorRuler.h"
#include "MainToolBar/MainToolBar.h"
#include "PlaylistEditor/PlaylistEditor.h"
#include "PreferencesDialog/PreferencesDialog.h"
#include "SongEditor/SongEditor.h"
#include "SongEditor/SongEditorPanel.h"
#include "SampleEditor/SampleEditor.h"
#include "ShortcutHandler.h"
#include "UndoActions.h"
#include "Widgets/AutomationPathView.h"
#include "Widgets/EditorDefs.h"
#include "Widgets/InfoBar.h"


#include <QtGui>
#include <QtWidgets>

#include <algorithm>

using namespace H2Core;

QString HydrogenApp::sMimeDragInstrument = "dragInstrument";
QString HydrogenApp::sMimeDragPattern = "dragPattern";
QString HydrogenApp::sMimeSeparator = "::";
QString HydrogenApp::sMimeSubSeparator = ":";

HydrogenApp* HydrogenApp::m_pInstance = nullptr;
H2Core::Hydrogen* HydrogenApp::m_pBootstrapHydrogen = nullptr;
std::shared_ptr<H2Core::Preferences> HydrogenApp::m_pBootstrapPreferences = nullptr;
std::unique_ptr<H2Core::IEngineAccess> HydrogenApp::m_pEngineAccess = nullptr;
std::unique_ptr<H2Core::IEngineAccess> HydrogenApp::m_pLocalFallback = nullptr;
std::unique_ptr<H2Core::EditorSession> HydrogenApp::m_pEditorSession = nullptr;
bool HydrogenApp::m_bConnectViaIpcMode = false;

HydrogenApp::HydrogenApp( MainForm *pMainForm, QUndoStack* pUndoStack )
 : m_pMainForm( pMainForm )
 , m_pMixer( nullptr )
 , m_pPatternEditorPanel( nullptr )
 , m_pAudioEngineInfoForm( nullptr )
 , m_pSongEditorPanel( nullptr )
 , m_pMainToolBar( nullptr )
 , m_pPlaylistEditor( nullptr )
 , m_pSampleEditor( nullptr )
 , m_pDirector( nullptr )
 , m_pShortcutHandler( nullptr )
 , m_nPreferencesUpdateTimeout( 100 )
 , m_bufferedChanges( H2Core::Preferences::Changes::None )
 , m_pMainScrollArea( new QScrollArea )
 , m_pUndoStack( pUndoStack )
 , m_pHydrogen( m_pBootstrapHydrogen )
{
	m_pInstance = this;

	// In IPC mode the session was already created by setEditorBootstrap()
	// in main(). Wire its disconnect signal so connection loss is surfaced.
	if ( m_pEditorSession != nullptr ) {
		m_sIpcEndpoint = m_pEditorSession->getEndpoint();
		wireIpcDisconnectSignal();
	}

	m_pEventQueueTimer = new QTimer(this);
	connect( m_pEventQueueTimer, SIGNAL( timeout() ), this, SLOT( onEventQueueTimer() ) );
	m_pEventQueueTimer->start( QUEUE_TIMER_PERIOD );

	// Wait for m_nPreferenceUpdateTimeout milliseconds of no update
	// signal before propagating the update. Else importing/resetting a
	// theme will slow down the GUI significantly.
	m_pPreferencesUpdateTimer = new QTimer( this );
	m_pPreferencesUpdateTimer->setSingleShot( true );
	connect( m_pPreferencesUpdateTimer, SIGNAL(timeout()),
			 this, SLOT(propagatePreferences()) );

	// Debounce for engine-origin SongIsModified echoes: coalesce bursts
	// of dirty flips (e.g. an OSC fader sweep) into few full re-pulls
	// (ADR 0026 point 14).
	m_pSongModifiedResyncTimer = new QTimer( this );
	m_pSongModifiedResyncTimer->setSingleShot( true );
	connect( m_pSongModifiedResyncTimer, SIGNAL( timeout() ),
			 this, SLOT( onSongModifiedResyncTimeout() ) );

	m_pCommonStrings = std::make_shared<CommonStrings>();

	// Menus bind their entries to it while being created.
	m_pShortcutHandler = new ShortcutHandler( this );
	connect( this, &HydrogenApp::preferencesChanged,
			 m_pShortcutHandler, &ShortcutHandler::onPreferencesChanged );

	updateWindowTitle();

	const auto pPref = m_pHydrogen->getPreferences();

	setupSinglePanedInterface();

	// restore audio engine form properties
	m_pAudioEngineInfoForm = new AudioEngineInfoForm( nullptr );
	WindowProperties audioEngineInfoProp = pPref->getAudioEngineInfoProperties();
	setWindowProperties( m_pAudioEngineInfoForm, audioEngineInfoProp, SetX + SetY );
	
	m_pFilesystemInfoForm = new FilesystemInfoForm( nullptr );

	// This must be done _after_ the creation of m_pCommonStrings.
	m_pPlaylistEditor = new PlaylistEditor( nullptr );
	WindowProperties playlistEditorProp = pPref->getPlaylistEditorProperties();
	setWindowProperties( m_pPlaylistEditor, playlistEditorProp, SetAll );

	m_pDirector = new Director( nullptr );
	WindowProperties directorProp = pPref->getDirectorProperties();
	setWindowProperties( m_pDirector, directorProp, SetAll );

	// Initially keyboard cursor is hidden.
	m_bHideKeyboardCursor = true;
	
	// Since HydrogenApp does implement some handler functions for
	// Events as well, it should be registered as an Eventlistener
	// itself.
	addEventListener( this );

	connect( this, &HydrogenApp::preferencesChanged,
			 m_pMainForm, &MainForm::onPreferencesChanged );
	connect( this, &HydrogenApp::preferencesChanged,
			 this, &HydrogenApp::onPreferencesChanged );
}

void HydrogenApp::setWindowProperties( QWidget *pWindow, WindowProperties& prop, unsigned flags ) {
	if ( flags & SetVisible ) {
		if ( prop.visible) {
			pWindow->show();
		} else {
			pWindow->hide();
		}
	}

	// Preserve the current values of anything we're not setting.
	QRect oldGeometry = pWindow->geometry();
	if ( prop.m_geometry.size() == 0 ) {
		// No geometry saved in preferences. Most likely an old preferences file. Set the size and shape
		pWindow->resize( prop.width, prop.height );
		pWindow->move( prop.x, prop.y );
		prop.m_geometry = pWindow->saveGeometry();
	}

	// restore geometry will also ensure things are visible if screen geometry has changed.
	pWindow->restoreGeometry( prop.m_geometry );

	// For anything that we're not setting, restore the previous values.
	QRect newGeometry = pWindow->geometry();
	if ( !( flags & SetX ) ) {
		newGeometry.setX( oldGeometry.x() );
	}
	if ( !( flags & SetY ) ) {
		newGeometry.setY( oldGeometry.y() );
	}
	if ( !( flags & SetWidth ) ) {
		newGeometry.setWidth( oldGeometry.width() );
	}
	if ( !( flags & SetHeight ) ) {
		newGeometry.setHeight( oldGeometry.height() );
	}

	// If a window is fixed-size, don't restore it full-screen (macOS sometimes does this, annoyingly)
	if ( pWindow->minimumSize() == pWindow->maximumSize() ) {
		if ( pWindow->isFullScreen()) {
			pWindow->showNormal();
		}
	}

	if ( oldGeometry != newGeometry ) {
		pWindow->setGeometry( newGeometry );
	}
}


WindowProperties HydrogenApp::getWindowProperties( QWidget *pWindow ) {
	WindowProperties prop;
	prop.x = pWindow->x();
	prop.y = pWindow->y();
	prop.height = pWindow->height();
	prop.width = pWindow->width();
	prop.visible = pWindow->isVisible();
	prop.m_geometry = pWindow->saveGeometry();

	return prop;
}


HydrogenApp::~HydrogenApp()
{
	INFOLOG( "[~HydrogenApp]" );
	m_pEventQueueTimer->stop();


	//delete the undo tmp directory
	cleanupTemporaryFiles();

	delete m_pAudioEngineInfoForm;
	delete m_pFilesystemInfoForm;
	delete m_pMixer;
	delete m_pPlaylistEditor;
	delete m_pDirector;
	delete m_pFooter;
    if ( m_pSampleEditor != nullptr ) {
        delete m_pSampleEditor;
    }

	if ( m_pTab ) {
		delete m_pTab;
	}
	if ( m_pSplitter ) {
		delete m_pSplitter;
	}

	if ( m_pHydrogen != nullptr ) {
		delete m_pHydrogen;
	}

	m_pInstance = nullptr;

	// Release the early-startup bootstrap handles. The shared_ptr must be reset
	// or it would keep the whole Preferences graph alive past teardown (ADR
	// 0015/0016); the raw engine pointer would otherwise dangle.
	m_pBootstrapHydrogen = nullptr;
	m_pBootstrapPreferences = nullptr;
	m_pEngineAccess = nullptr;
	m_pLocalFallback = nullptr;
	m_pEditorSession = nullptr;
}

std::shared_ptr<H2Core::Preferences> HydrogenApp::getPreferences() const {
	return m_pHydrogen->getPreferences();
}

H2Core::EventQueue* HydrogenApp::getEventQueue() const {
	return m_pHydrogen->getEventQueue();
}

void HydrogenApp::setBootstrap( H2Core::Hydrogen* pHydrogen,
							   std::shared_ptr<H2Core::Preferences> pPreferences ) {
	m_pBootstrapHydrogen = pHydrogen;
	m_pBootstrapPreferences = pPreferences;
	// Once the engine exists, wrap it in the access handle the GUI fans out
	// from (ADR 0016). The GUI being single-instance, one handle suffices.
	if ( pHydrogen != nullptr ) {
		m_pEngineAccess =
			std::make_unique<H2Core::LocalEngineAccess>( pHydrogen );
	}
}

void HydrogenApp::setEditorBootstrap(
	H2Core::Hydrogen* pMirror,
	std::unique_ptr<H2Core::EditorSession> pEditorSession,
	std::shared_ptr<H2Core::Preferences> pPreferences ) {
	// Editor mode: pHydrogen() resolves to the headless mirror and pEngine() to
	// the injected IPC-backed handle (ADR 0016). The mirror is owned like the
	// standalone engine (freed via ~HydrogenApp); the IPC transport behind the
	// access handle is owned by the EditorSession in main().
	m_pBootstrapHydrogen = pMirror;
	m_pBootstrapPreferences = pPreferences;
	m_pEditorSession = std::move( pEditorSession );
	m_pEngineAccess = std::move( m_pEditorSession->createEngineAccess() );
	m_bConnectViaIpcMode = true;
}

H2Core::IEngineAccess* HydrogenApp::pEngine() {
	if ( m_pEngineAccess != nullptr ) {
		return m_pEngineAccess.get();
	}
	// IPC handle absent (connection lost or reconnect in progress): fall back
	// to local access over the mirror engine so the GUI stays alive — reads
	// resolve to the same mirror, commands apply locally (degraded mode, no
	// audio; ADR 0016). The fallback is lazily created and reused.
	if ( m_pLocalFallback == nullptr ) {
		m_pLocalFallback = std::make_unique<H2Core::LocalEngineAccess>(
			pHydrogen() );
	}
	return m_pLocalFallback.get();
}

H2Core::Hydrogen* HydrogenApp::pHydrogen() {
	// Fall back to the bootstrap handle while HydrogenApp is still being
	// constructed (ADR 0015/0016).
	return m_pInstance != nullptr ? m_pInstance->m_pHydrogen
								   : m_pBootstrapHydrogen;
}

std::shared_ptr<H2Core::Preferences> HydrogenApp::pPreferences() {
	// Preferences exists independently of (and earlier than) the engine — the
	// GUI touches it during early startup (e.g. Skin::setPalette) before
	// Hydrogen is created. Fall back to the bootstrap Preferences directly, not
	// through pHydrogen() (ADR 0015/0016).
	return m_pInstance != nullptr ? m_pInstance->m_pHydrogen->getPreferences()
								   : m_pBootstrapPreferences;
}

H2Core::EventQueue* HydrogenApp::pEventQueue() {
	return pEngine()->getEventQueue();
}

bool HydrogenApp::isIpcConnected() {
	return m_pEditorSession != nullptr && m_pEditorSession->isConnected();
}

void HydrogenApp::wireIpcDisconnectSignal() {
	if ( m_pEditorSession == nullptr ) {
		return;
	}
	auto pChannel = m_pEditorSession->getChannel();
	if ( pChannel != nullptr ) {
		connect( pChannel, &H2Core::IpcChannel::disconnected,
				 this, &HydrogenApp::onIpcConnectionLost );
	}
}

void HydrogenApp::connectToIpcEngine( const QString& sEndpoint ) {
	if ( ! m_bConnectViaIpcMode ) {
		return;
	}

	m_sIpcEndpoint = sEndpoint;

	// Tear down any existing session first. The flag suppresses the
	// connection-loss dialog that the channel's disconnected() signal would
	// otherwise fire during destruction.
	m_bIpcDisconnectExpected = true;
	m_pEngineAccess = nullptr;
	m_pEditorSession = nullptr;
	m_bIpcDisconnectExpected = false;

	// Attempt a fresh connection. The flag also suppresses the dialog if the
	// connect fails and the channel is torn down immediately.
	m_bIpcDisconnectExpected = true;
	m_pEditorSession = H2Core::EditorSession::connect( sEndpoint, m_pHydrogen );
	m_bIpcDisconnectExpected = false;

	if ( m_pEditorSession == nullptr ) {
		ERRORLOG( QString( "Unable to connect to headless engine endpoint [%1]" )
				  .arg( sEndpoint ) );
		DialogProvider::warning(
			m_pMainForm, "Hydrogen",
			m_pCommonStrings->getIpcConnectionFailed() + "\n[" + sEndpoint + "]"
		);
		if ( m_pMainToolBar != nullptr ) {
			m_pMainToolBar->updateIpcConnectionState();
		}
		return;
	}

	m_pEngineAccess = m_pEditorSession->createEngineAccess();
	wireIpcDisconnectSignal();

	// Pull the full engine state so the mirror matches the headless engine.
	syncViaIpc();

	if ( m_pMainToolBar != nullptr ) {
		m_pMainToolBar->updateIpcConnectionState();
	}
	INFOLOG( QString( "Connected to headless engine endpoint [%1]" )
			 .arg( sEndpoint ) );
}

void HydrogenApp::disconnectFromIpcEngine() {
	if ( ! m_bConnectViaIpcMode || m_pEditorSession == nullptr ) {
		return;
	}

	m_bIpcDisconnectExpected = true;
	m_pEditorSession->disconnect();
	m_bIpcDisconnectExpected = false;

	// Drop the IPC-backed handle so pEngine() falls back to local access over
	// the mirror (degraded mode). The session itself stays alive (endpoint
	// preserved for reconnection).
	m_pEngineAccess = nullptr;

	if ( m_pMainToolBar != nullptr ) {
		m_pMainToolBar->updateIpcConnectionState();
	}
	INFOLOG( "Disconnected from headless engine." );
}

void HydrogenApp::syncViaIpc() {
	if ( m_pEditorSession == nullptr ) {
		return;
	}
	auto pChannel = m_pEditorSession->getChannel();
	if ( pChannel == nullptr ) {
		return;
	}
	auto pStateMirror = m_pEditorSession->getStateMirror();

	// Ordering is load-bearing: the song (step 1) must be in place before the
	// selection pulls (steps 3-5), because applying a selection clamps against
	// the mirror's drumkit — with an empty kit every value would collapse to
	// "no selection" (-1).
	// 1. Song — deserialize the reply XML and apply to the mirror. The attach
	// is a new document for the editor: on a re-attach the engine's song may
	// have changed while detached and the editor cannot know — reset the undo
	// history (a no-op on the first attach, where the stack is still empty)
	// (ADR 0026 point 15).
	ipcSyncSong( pChannel );
	m_pUndoStack->clear();

	// 2. Playlist
	ipcSyncPlaylist( pChannel );

	// 3. Selected pattern
	ipcSyncSelectedPattern( pChannel );

	// 4. Selected instrument
	ipcSyncSelectedInstrument( pChannel );

	// 5. Record enabled
	ipcSyncRecordEnabled( pChannel );

	// 6. Core preferences
	ipcSyncCorePreferences( pChannel );

	// 7. Sound library info — register the engine's custom drumkit folders and
	// paths, then rescan so the mirror's database matches the engine's.
	ipcSyncSoundLibraryInfo( pChannel );

	// 8. Force an immediate transport re-sync from telemetry.
	if ( pStateMirror != nullptr ) {
		pStateMirror->forceTransportSync();
	}

	// 9. Audio driver info — cache the engine's driver state so the mirror's
	// coreUsesJackDriver() / coreUsesJackTransport() / getJackTimebaseState()
	// work in editor mode (ADR 0029).
	refreshCachedAudioDriverInfo();

	// 10. MIDI driver info — cache the engine's driver state (ADR 0029).
	refreshCachedMidiDriverInfo();

	// 11. Session-management state — cache it so the mirror's
	// isUnderSessionManagement() works in editor mode (ADR 0029).
	ipcSyncSessionManagementState( pChannel );

	// 12. Plugin-host state — cache it so the mirror's isUnderPluginHost()
	// works in editor mode (ADR 0029).
	ipcSyncPluginHostState( pChannel );

	// 13. Transport-control gating — with the plugin-host predicate cached
	// in step 12, deactivate the transport controls the host owns
	// (ADR 0026). This is the authoritative refresh point: the widgets are
	// constructed before the initial sync runs, and reconnects re-run this
	// function.
	if ( m_pMainToolBar != nullptr ) {
		m_pMainToolBar->updatePluginHostGating();
	}
	if ( m_pPlaylistEditor != nullptr ) {
		m_pPlaylistEditor->updatePluginHostGating();
	}

	// 14. Update Audio and Midi Driver-related widgets
	ipcSyncDriverWidgets();

	INFOLOG( "State synced from headless engine via IPC." );
}

void HydrogenApp::ipcSyncSong( IpcChannel* pChannel ) {
	IpcMessage reply;
	if ( pChannel->request( IpcMessage( IpcOpcode::GetSong ), reply, 3000 ) &&
		 ! reply.getPayload().isEmpty() ) {
		auto pSong = Song::fromXmlBuffer(
			reply.getPayload(), Xml::Flag::Ipc, true, m_pHydrogen
		);
		if ( pSong != nullptr ) {
			m_pHydrogen->getCoreActionController()->setSong( pSong );
		}
	}
}

void HydrogenApp::ipcSyncPlaylist( IpcChannel* pChannel ) {
	IpcMessage reply;
	if ( pChannel->request( IpcMessage( IpcOpcode::GetPlaylist ), reply, 3000 ) &&
		 ! reply.getPayload().isEmpty() ) {
		auto pPlaylist = Playlist::fromXmlBuffer( reply.getPayload() );
		if ( pPlaylist != nullptr ) {
			m_pHydrogen->getCoreActionController()->setPlaylist( pPlaylist );
		}
	}
}

void HydrogenApp::ipcSyncSelectedPattern( IpcChannel* pChannel ) {
	IpcMessage reply;
	if ( pChannel->request( IpcMessage( IpcOpcode::GetSelectedPattern ),
							reply, 3000 ) ) {
		const auto& args = reply.getArgs();
		if ( ! args.isEmpty() ) {
			m_pHydrogen->setSelectedPatternNumber( args[0].toInt() );
		}
	}
}

void HydrogenApp::ipcSyncSelectedInstrument( IpcChannel* pChannel ) {
	IpcMessage reply;
	if ( pChannel->request( IpcMessage( IpcOpcode::GetSelectedInstrument ),
							reply, 3000 ) ) {
		const auto& args = reply.getArgs();
		if ( ! args.isEmpty() ) {
			m_pHydrogen->setSelectedInstrumentNumber( args[0].toInt() );
		}
	}
}

void HydrogenApp::ipcSyncRecordEnabled( IpcChannel* pChannel ) {
	IpcMessage reply;
	if ( pChannel->request( IpcMessage( IpcOpcode::GetRecordEnabled ),
							reply, 3000 ) ) {
		const auto& args = reply.getArgs();
		if ( ! args.isEmpty() ) {
			m_pHydrogen->getCoreActionController()->activateRecordMode(
				args[0].toBool()
			);
		}
	}
}

void HydrogenApp::ipcSyncCorePreferences( IpcChannel* pChannel ) {
	IpcMessage reply;
	if ( pChannel->request( IpcMessage( IpcOpcode::GetCorePreferences ),
							reply, 3000 ) &&
		 ! reply.getPayload().isEmpty() ) {
		auto pPref = m_pHydrogen->getPreferences();
		if ( pPref != nullptr ) {
			pPref->applyCorePropsFromXml( reply.getPayload() );
			m_pHydrogen->getEventQueue()->pushEvent(
				Event::Type::UpdatePreferences, 0 );
		}
	}
}

void HydrogenApp::ipcSyncSoundLibraryInfo( IpcChannel* pChannel ) {
	IpcMessage reply;
	if ( pChannel->request( IpcMessage( IpcOpcode::GetSoundLibraryInfo ),
							reply, 3000 ) ) {
		const auto& args = reply.getArgs();
		if ( args.size() >= 3 ) {
			auto pDb = m_pHydrogen->getSoundLibraryDatabase();
			if ( pDb != nullptr ) {
				for ( const auto& sFolder : args[1].toStringList() ) {
					pDb->registerDrumkitFolder( sFolder );
				}
				for ( const auto& sPath : args[2].toStringList() ) {
					pDb->registerCustomDrumkitPath( sPath );
				}
				pDb->update();
			}
		}
	}
}

void HydrogenApp::ipcSyncSessionManagementState( IpcChannel* pChannel ) {
	IpcMessage reply;
	if ( pChannel->request(
			IpcMessage( IpcOpcode::GetIsUnderSessionManagement ),
			reply, 3000 ) ) {
		const auto& args = reply.getArgs();
		if ( ! args.isEmpty() ) {
			m_pHydrogen->setCachedUnderSessionManagement(
				args[0].toBool() );
		}
	}
}

void HydrogenApp::ipcSyncPluginHostState( IpcChannel* pChannel ) {
	IpcMessage reply;
	if ( pChannel->request(
			IpcMessage( IpcOpcode::GetIsUnderPluginHost ),
			reply, 3000 ) ) {
		const auto& args = reply.getArgs();
		if ( ! args.isEmpty() ) {
			m_pHydrogen->setCachedUnderPluginHost(
				args[0].toBool() );
		}
	}
}

void HydrogenApp::ipcSyncDriverWidgets() {
	m_pHydrogen->getEventQueue()->pushEvent(
		Event::Type::AudioDriverChanged, 0 );
	m_pHydrogen->getEventQueue()->pushEvent(
		Event::Type::MidiDriverChanged, 0 );
}

void HydrogenApp::refreshCachedAudioDriverInfo() {
	if ( m_pEditorSession == nullptr ) {
		return;
	}
	auto pChannel = m_pEditorSession->getChannel();
	if ( pChannel == nullptr ) {
		return;
	}
	IpcMessage reply;
	if ( ! pChannel->request( IpcMessage( IpcOpcode::GetAudioDriverInfo ),
							  reply, 3000 ) ) {
		ERRORLOG( "Unable to fetch latest audio driver info" );
		return;
	}
	const auto& args = reply.getArgs();
	if ( args.size() < 9 ) {
		ERRORLOG( QString( "Ill-formatted reply [%1]" )
					  .arg( QString( reply.getPayload() ) ) );
		return;
	}

	AudioDriverInfo info;
	info.kind = static_cast<Preferences::AudioDriver>( args[0].toInt() );
	info.isPresent = args[1].toBool();
	info.isRunning = args[2].toBool();
	info.connectedDevice = args[3].toString();
	info.timebaseState = static_cast<JackDriver::Timebase>( args[4].toInt() );
	info.jackTransportEnabled = args[5].toBool();
	info.sampleRate = args[6].toInt();
	info.bufferSize = args[7].toInt();
	info.latencyFrames = args[8].toInt();
	// setCachedAudioDriverInfo() re-rates the mirror's clock driver to the
	// engine's sample rate (transport math must run on the engine's clock).
	m_pHydrogen->setCachedAudioDriverInfo( info );
}

void HydrogenApp::refreshCachedMidiDriverInfo() {
	if ( m_pEditorSession == nullptr ) {
		return;
	}
	auto pChannel = m_pEditorSession->getChannel();
	if ( pChannel == nullptr ) {
		return;
	}
	IpcMessage reply;
	if ( ! pChannel->request( IpcMessage( IpcOpcode::GetMidiDriverInfo ),
							  reply, 3000 ) ) {
		ERRORLOG( "Unable to fetch latest MIDI driver info" );
		return;
	}
	const auto& args = reply.getArgs();
	if ( args.size() < 3 ) {
		ERRORLOG( QString( "Ill-formatted reply [%1]" )
					  .arg( QString( reply.getPayload() ) ) );
		return;
	}

	MidiDriverInfo info;
	info.isPresent = args[0].toBool();
	info.isInputActive = args[1].toBool();
	info.isOutputActive = args[2].toBool();
	m_pHydrogen->setCachedMidiDriverInfo( info );
}

void HydrogenApp::onIpcConnectionLost() {
	// A pending debounced resync would block on the dead channel — drop
	// it; the next engine-origin echo after a reconnect starts a fresh
	// burst.
	m_pSongModifiedResyncTimer->stop();
	m_songModifiedResyncCapTimer.invalidate();

	if ( m_bIpcDisconnectExpected ) {
		return;
	}

	ERRORLOG( "IPC connection to headless engine was lost." );
	DialogProvider::warning(
		m_pMainForm, "Hydrogen",
		m_pCommonStrings->getIpcConnectionLost()
	);

	// Drop the dead IPC handle so pEngine() falls back to local access over
	// the mirror. This destroys the IpcEngineAccess and its
	// IpcCoreActionController, preventing further send() calls on the dead
	// channel. The session stays alive (endpoint preserved for reconnection).
	m_pEngineAccess = nullptr;

	if ( m_pMainToolBar != nullptr ) {
		m_pMainToolBar->updateIpcConnectionState();
	}
}



void HydrogenApp::setupSinglePanedInterface()
{
	const auto pPref = m_pHydrogen->getPreferences();
	InterfaceTheme::Layout layout = pPref->getInterfaceTheme()->m_layout;

	// MAINFORM
	WindowProperties mainFormProp = pPref->getMainFormProperties();
	setWindowProperties( m_pMainForm, mainFormProp, SetDefault & ~SetVisible );

	m_pSplitter = new QSplitter( m_pMainScrollArea );
	m_pSplitter->setOrientation( Qt::Vertical );
	m_pSplitter->setOpaqueResize( true );

	m_pTab = new QTabWidget( m_pMainScrollArea );
	m_pTab->setObjectName( "TabbedInterface" );

	// SONG EDITOR
	if( layout == InterfaceTheme::Layout::SinglePane ) {
		m_pSongEditorPanel = new SongEditorPanel( m_pSplitter );
	} else {
		m_pSongEditorPanel = new SongEditorPanel( m_pTab );
	}
	// trigger a relocation to sync the transport position of the
	// editors in the panel.
	m_pHydrogen->getCoreActionController()->locateToColumn( 0 );

	WindowProperties songEditorProp = pPref->getSongEditorProperties();
	setWindowProperties( m_pSongEditorPanel, songEditorProp, SetWidth + SetHeight );

	if( layout == InterfaceTheme::Layout::Tabbed ) {
		m_pTab->addTab( m_pSongEditorPanel, m_pCommonStrings->getSongEditorName() );
	}

	// this HBox will contain the Rack and the Pattern editor
	QWidget *pSouthPanel = new QWidget( m_pSplitter );
	pSouthPanel->setObjectName( "SouthPanel" );
	QHBoxLayout *pEditorHBox = new QHBoxLayout();
	pEditorHBox->setSpacing( 5 );
	pEditorHBox->setContentsMargins( 0, 0, 0, 0 );
	pSouthPanel->setLayout( pEditorHBox );

	// INSTRUMENT RACK
	m_pRack = new Rack( nullptr );
	m_pRack->getInstrumentEditor()->updateEditor();
	m_pRack->getComponentEditor()->updateEditor();
	WindowProperties rackProp = pPref->getRackProperties();
	m_pRack->setVisible( rackProp.visible );

	if( layout == InterfaceTheme::Layout::Tabbed ){
		m_pTab->setMovable( false );
		m_pTab->setTabsClosable( false );
		m_pTab->addTab( pSouthPanel, tr( "Instrument + Pattern") );
	}

	// PATTERN EDITOR
	m_pPatternEditorPanel = new PatternEditorPanel( nullptr );
	m_pPatternEditorPanel->createEditors();
	// Sync the playhead position in all editors all objects are available.
	m_pPatternEditorPanel->getPatternEditorRuler()->updatePosition( true );
	WindowProperties patternEditorProp = pPref->getPatternEditorProperties();
	setWindowProperties( pSouthPanel, patternEditorProp, SetHeight );

	pEditorHBox->addWidget( m_pPatternEditorPanel );
	pEditorHBox->addWidget( m_pRack );

	m_pMainToolBar = new MainToolBar( nullptr );

	m_pFooter = new Footer( nullptr );

	QWidget *mainArea = new QWidget( m_pMainForm );	// this is the main widget
	m_pMainForm->setCentralWidget( mainArea );

	// LAYOUT!!
	m_pMainVBox = new QVBoxLayout();
	m_pMainVBox->setSpacing( 1 );
	m_pMainVBox->setContentsMargins( 0, 0, 0, 0 );
	m_pMainVBox->addWidget( m_pMainToolBar );

	if( layout == InterfaceTheme::Layout::SinglePane ) {
		m_pMainVBox->addWidget( m_pSplitter );
	} else {
		m_pMainVBox->addWidget( m_pTab );
	}

	m_pMainVBox->addWidget( m_pFooter );

	mainArea->setLayout( m_pMainVBox );

	mainArea->setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Expanding );
	mainArea->setMinimumSize( HydrogenApp::nMinimumWidth,
							  180 + // menu bar, margins etc.
							  MainToolBar::nHeight +
							  2 * SongEditorPanel::nHeaderWidgetHeight +
							  Rack::m_nMinimumHeight +
							  Footer::nHeight +
							  AutomationPathView::m_nMinimumHeight );

	m_pMainScrollArea->setVerticalScrollBarPolicy( Qt::ScrollBarAsNeeded );
	m_pMainScrollArea->setHorizontalScrollBarPolicy( Qt::ScrollBarAsNeeded );
	m_pMainScrollArea->setFocusPolicy( Qt::ClickFocus );
	m_pMainScrollArea->setWidget( mainArea );
	m_pMainScrollArea->setWidgetResizable( true );

	m_pMainForm->setCentralWidget( m_pMainScrollArea );

	// MIXER
	m_pMixer = new Mixer(nullptr);
	m_pMixer->setObjectName( "Mixer" );
	WindowProperties mixerProp = pPref->getMixerProperties();

	if ( layout != InterfaceTheme::Layout::SinglePane ) {
		mixerProp.visible = false;
	}
	setWindowProperties( m_pMixer, mixerProp );

	if( layout == InterfaceTheme::Layout::Tabbed ){
		m_pTab->addTab( m_pMixer, m_pCommonStrings->getMixerTab() );
	}

	m_pMixer->updateMixer();

	if( layout == InterfaceTheme::Layout::Tabbed ){
		m_pTab->setCurrentIndex( pPref->getLastOpenTab() );
		QObject::connect(m_pTab, SIGNAL(currentChanged(int)),this,SLOT(currentTabChanged(int)));
	}
}


InfoBar *HydrogenApp::addInfoBar() {
	InfoBar *pInfoBar = new InfoBar();
	m_pMainVBox->insertWidget( 1, pInfoBar );
	return pInfoBar;
}

void HydrogenApp::pushUndoCommand( QUndoCommand* pCommand,
								   const QString& sContext ) {
	if ( pCommand == nullptr ) {
		return;
	}

	handleUndoContext( sContext, pCommand->text() );

	m_pUndoStack->push( pCommand );
}

void HydrogenApp::beginUndoMacro( const QString& sText, const QString& sContext ) {
	handleUndoContext( sContext, sText );

	if ( sContext.isEmpty() && m_pUndoStack->count() > 0 &&
		 ! m_pUndoStack->canUndo() && ! m_pUndoStack->canRedo() ) {
		// There is most probably already a macro which has not been ended yet.
		// We do not support nested marcos yet, because we a) do not need them
		// yet and b) want to ensure all beginMacro() and endMacro() are
		// properly balanced.
		WARNINGLOG( "There was already an unbalanced macro. Ending it first." );
		m_pUndoStack->endMacro();
	}

	m_pUndoStack->beginMacro( sText );
}

void HydrogenApp::endUndoMacro( const QString& sContext ) {
	handleUndoContext( sContext, "endUndoMacro" );

	m_pUndoStack->endMacro();
}

void HydrogenApp::endUndoContext() {
	handleUndoContext( "", "" );
}

void HydrogenApp::handleUndoContext( const QString& sContext,
									 const QString& sText ) {
	if ( sContext == m_sLastUndoContext ) {
		return;
	}

	// Close the previous batch of nested macros corresponding to an action.
	if ( sContext != m_sLastUndoContext && ! m_sLastUndoContext.isEmpty() &&
		 m_pUndoStack->count() > 0 ) {
		if ( m_pUndoStack->canUndo() || m_pUndoStack->canRedo() ) {
			WARNINGLOG( QString( "Undo stack does not seem to be in last context [%1]. Trying to end regardlessly." )
						.arg( m_sLastUndoContext ) );
		}
		m_pUndoStack->endMacro();

		if ( ! m_pUndoStack->canUndo() && ! m_pUndoStack->canRedo() ) {
			ERRORLOG( QString( "Undo stack was in nested macro while ending last context [%1]" )
					  .arg( m_sLastUndoContext ) );
			m_pUndoStack->endMacro();
		}
	}

	// Start a new macro for this context
	if ( ! sContext.isEmpty() ) {
		m_pUndoStack->beginMacro( sText );
	}

	m_sLastUndoContext = sContext;
}

void HydrogenApp::currentTabChanged(int index)
{
	m_pHydrogen->getPreferences()->setLastOpenTab( index );
	m_pMainToolBar->updateActions();
}

QString HydrogenApp::findAutoSaveFile( const Filesystem::Artifact& type,
									   const QString& sBaseFile ) {
	QString sExtension, sEmpty;
	switch ( type ) {
	case Filesystem::Artifact::Song:
		sExtension = Filesystem::sSongSuffix;
		/*: Object containing unsaved changes.*/
		sEmpty = tr( "New Song" );
		break;

	case Filesystem::Artifact::Playlist:
		sExtension = Filesystem::sPlaylistSuffix;
		/*: Object containing unsaved changes.*/
		sEmpty = tr( "New Playlist" );
		break;

	case Filesystem::Artifact::Project:
		// Projects are tar archives containing embedded samples. We do not
		// store snapshots for them.
		return "";

	default:
		ERRORLOG( QString( "Unsupported file type: [%1]" )
				  .arg( Filesystem::ArtifactToQString( type ) ) );
		return "";
	}

	// Check whether there is an autosave file next to it
	// containing newer content.
	QFileInfo fileInfo( sBaseFile );

	// In case the user did open a hidden file, the baseName()
	// will be an empty string.
	QString sBaseName( fileInfo.completeBaseName() );
	if ( sBaseName.startsWith( "." ) ) {
		sBaseName.remove( 0, 1 );
	}

	// Hidden autosave file (recent version)
	QFileInfo autoSaveFileRecent( QString( "%1/.%2.autosave%3" )
								  .arg( fileInfo.absoluteDir().absolutePath() )
								  .arg( sBaseName ).arg( sExtension ) );
	// Visible autosave file (older version)
	QFileInfo autoSaveFileOld( QString( "%1/%2.autosave%3" )
							   .arg( fileInfo.absoluteDir().absolutePath() )
							   .arg( sBaseName ).arg( sExtension ) );
	QString sRecoverFileName = "";
	if ( autoSaveFileRecent.exists() &&
		 autoSaveFileRecent.lastModified() > fileInfo.lastModified() ) {
		sRecoverFileName = autoSaveFileRecent.absoluteFilePath();
	}
	else if ( autoSaveFileOld.exists() &&
				autoSaveFileOld.lastModified() > fileInfo.lastModified() ) {
		sRecoverFileName = autoSaveFileOld.absoluteFilePath();
	}
	else if ( sBaseFile == Filesystem::emptyPath( type ) &&
			  autoSaveFileRecent.exists() ) {
		sRecoverFileName = autoSaveFileRecent.absoluteFilePath();
	}

	if ( sRecoverFileName.isEmpty() ) {
		return "";
	}

	QString sFile;
	if ( sBaseFile == Filesystem::emptyPath( type ) ) {
		sFile = sEmpty;
	} else {
		sFile = sBaseFile;
	}

	QMessageBox msgBox;
	// Not commonized in CommmonStrings as it is required before
	// HydrogenApp was instantiated.
	msgBox.setText( QString( "%1\n[%2]" )
					.arg( tr( "There are unsaved changes." ) ).arg( sFile ) );
	msgBox.setInformativeText( tr( "Do you want to recover them?" ) );
	msgBox.setStandardButtons( QMessageBox::Ok | QMessageBox::No );
	msgBox.setDefaultButton( QMessageBox::No );
	msgBox.setWindowTitle( "Hydrogen" );
	msgBox.setIcon( QMessageBox::Question );
	int nRet = DialogProvider::exec( &msgBox );

	if ( nRet == QMessageBox::Ok ) {
		return sRecoverFileName;
	}
	else {
		return "";
	}
}

bool HydrogenApp::openFile( const Filesystem::Artifact& type, const QString& sFileName, bool bOpenAsUnsaved ) {

	QString sText;
	switch( type ) {
	case Filesystem::Artifact::Song:
		sText = CommonStrings::getDialogSongLoadError();
		break;

	case Filesystem::Artifact::Project:
		sText = tr( "Error loading project." );
		break;

	case Filesystem::Artifact::Playlist:
		sText = tr( "Error loading playlist." );
		break;

	default:
		ERRORLOG( QString( "Unsupported type [%1]" )
				  .arg( Filesystem::ArtifactToQString( type ) ) );
		return false;
	}

	QString sPath;
	if ( sFileName.isEmpty() ) {
		sPath = H2Core::Filesystem::emptyPath( type );
	}
	else {
		sPath = H2Core::Filesystem::absolutePath( sFileName );
	}
	const auto sRecoverFileName = findAutoSaveFile( type, sPath );

	bool bRet;
	// Ensure the path to the file is not relative.
	if ( type == Filesystem::Artifact::Song ||
		 type == Filesystem::Artifact::Project ) {
		std::shared_ptr<Song> pSong;
		if ( sFileName.isEmpty() && sRecoverFileName.isEmpty() ) {
			pSong = Song::getEmptySong( HydrogenApp::pHydrogen() );
		} else {
			pSong = pEngine()->getCoreActionController()->loadSong( sPath, sRecoverFileName );
		}

		if ( bOpenAsUnsaved ) {
			// Demos are opened as a scratch copy: the song must not point at
			// the shipped file, or the first plain save would overwrite it.
			// Clearing the path on the payload before the crossing keeps
			// engine and mirror consistent in a single hop (batch 2t).
			pSong->setPath( "" );
		}

		bRet = pEngine()->getCoreActionController()->setSong( pSong );
	}
	else {
		std::shared_ptr<Playlist> pPlaylist;
		if ( sFileName.isEmpty() && sRecoverFileName.isEmpty() ) {
			pPlaylist = std::make_shared<Playlist>();
		} else {
			pPlaylist = pEngine()->getCoreActionController()->loadPlaylist( sPath, sRecoverFileName );
		}

		bRet = pEngine()->getCoreActionController()->setPlaylist( pPlaylist );
	}

	if ( ! bRet ) {
		QMessageBox msgBox;
		// Not commonized in CommmonStrings as it is required before
		// HydrogenApp was instantiated.
		msgBox.setText( QString( "%1\n[%2]" ).arg( sText ).arg( sPath ) );
		msgBox.setWindowTitle( "Hydrogen" );
		msgBox.setIcon( QMessageBox::Warning );
		DialogProvider::exec( &msgBox );
		return false;
	}

	return true;
}

bool HydrogenApp::openSong( std::shared_ptr<Song> pSong ) {

	if ( ! pEngine()->getCoreActionController()->setSong( pSong ) ) {
		QMessageBox msgBox;
		msgBox.setText( CommonStrings::getDialogSongLoadError() );
		msgBox.setWindowTitle( "Hydrogen" );
		msgBox.setIcon( QMessageBox::Warning );
		DialogProvider::exec( &msgBox );
		return false;
	}

	return true;
}

// Returns true if unsaved changes are successfully handled (saved, discarded, etc.)
// Returns false if not (i.e. Cancel)
bool HydrogenApp::handleUnsavedChanges( const H2Core::Filesystem::Artifact& type )
{
	auto pHydrogenApp = HydrogenApp::get_instance();
	auto pHydrogen = pHydrogenApp->getHydrogen();
	auto pSong = pHydrogen->getSong();
	auto pPlaylist = pHydrogen->getPlaylist();

	bool bIsModified = false;
	QString sText;

	switch( type ) {
	case Filesystem::Artifact::Song:
		if ( pSong != nullptr ) {
			bIsModified = pSong->getIsModified();
		}
		/*: The symbols `<b>` and `</b>` correspond to HTML code
		  printing the enclosed `Song` in bold letters. Please do not alter them
		  but translate the enclosed `Song` instead.*/
		sText = tr( "The current <b>Song</b> contains unsaved changes." );
		break;

	case Filesystem::Artifact::Playlist:
		if ( pPlaylist != nullptr ) {
			bIsModified = pPlaylist->getIsModified();
		}
		/*: The symbols `<b>` and `</b>` correspond to HTML code
		  printing the enclosed `Playlist` in bold letters. Please do not alter
		  them but translate the enclosed `Playlist` instead.*/
		sText = tr( "The current <b>Playlist</b> contains unsaved changes." );
		break;

	default:
		ERRORLOG( QString( "Unsupported type [%1]" )
				  .arg( Filesystem::ArtifactToQString( type ) ) );
		return false;
	}

	auto pCommonStrings = pHydrogenApp->getCommonStrings();
	auto newDialog = [=]( const QString& sText ) {
		QMessageBox msgBox;
		// Not commonized in CommmonStrings as it is required before
		// HydrogenApp was instantiated.
		msgBox.setText( sText );
		msgBox.setInformativeText( pCommonStrings->getSavingChanges() );
		msgBox.setStandardButtons( QMessageBox::Save | QMessageBox::No |
									QMessageBox::Cancel );
		msgBox.setDefaultButton( QMessageBox::Save );
		msgBox.setWindowTitle( "Hydrogen" );
		msgBox.setIcon( QMessageBox::Question );
		return DialogProvider::exec( &msgBox );
	};

	if ( bIsModified ) {
		const int nRet = newDialog( sText );

		switch( nRet ) {
		case QMessageBox::Save:
			bool bOk;

			if ( type == Filesystem::Artifact::Song ) {
				if ( ! pSong->getPath().isEmpty() ) {
					bOk = pHydrogenApp->getMainForm()->action_file_save();
				} else {
					// never been saved
					bOk = pHydrogenApp->getMainForm()->action_file_save_as();
				}
			}
			else {
				if ( ! pPlaylist->getPath().isEmpty() ) {
					bOk = pHydrogenApp->getPlaylistEditor()->savePlaylist();
				} else {
					// never been saved
					bOk = pHydrogenApp->getPlaylistEditor()->savePlaylistAs();
				}
			}

			if ( ! bOk ) {
				ERRORLOG( QString( "Unable to save current %1" )
						  .arg( Filesystem::ArtifactToQString( type ) ) );
				return false;
			}
			break;

		case QMessageBox::No:
			break;

		case QMessageBox::Cancel:
			INFOLOG( QString( "Writing unsave changes to %1 canceled." )
						  .arg( Filesystem::ArtifactToQString( type ) ) );
			return false;

		default:
			ERRORLOG( QString( "Unhandled return code for %1 [%2]" )
						  .arg( Filesystem::ArtifactToQString( type ) ).arg( nRet ) );
		}
	}

	return true;
}

void HydrogenApp::showMixer(bool show)
{
	/*
		 *   Switch to Mixer tab with alt+m in tabbed mode,
		 *   otherwise open mixer window
		 */

	auto layout = m_pHydrogen->getPreferences()->getInterfaceTheme()->m_layout;

	if ( layout == InterfaceTheme::Layout::Tabbed ) {
		m_pTab->setCurrentIndex( 2 );
	} else {
		m_pMixer->setVisible( show );
	}

	// Update visibility button.
	m_pMainToolBar->updateActions();
	m_pMainForm->updateMenuBar();
}

void HydrogenApp::showRack(bool show)
{
	/*
		 *   Switch to pattern editor/instrument tab in tabbed mode,
		 *   otherwise hide instrument panel
		 */
	auto layout = m_pHydrogen->getPreferences()->getInterfaceTheme()->m_layout;

	if ( layout == InterfaceTheme::Layout::Tabbed ) {
		m_pTab->setCurrentIndex( 1 );
		m_pRack->setVisible( show );
	}
	else {
		m_pRack->setVisible( show );
	}

	// Update visibility button.
	m_pMainToolBar->updateActions();
	m_pMainForm->updateMenuBar();
}

void HydrogenApp::showPreferencesDialog() {
	refreshCachedAudioDriverInfo();

	m_pMainToolBar->setPreferencesVisibilityState( true );

	PreferencesDialog preferencesDialog(m_pMainForm);
	DialogProvider::exec( &preferencesDialog );
}

void HydrogenApp::showStatusBarMessage( const QString& sMessage, const QString& sCaller )
{
	if ( m_pFooter != nullptr ) {
		m_pFooter->showStatusBarMessage( sMessage, sCaller );
	}
}

void HydrogenApp::XRunEvent() {
	if ( ! pEngine()->getAudioDriverInfo().isPresent ) {
		ERRORLOG( "AudioDriver is not ready!" );
		return;
	}
	showStatusBarMessage( QString( "XRUNS!!!" ), "HydrogenApp::XRunEvent" );
}

void HydrogenApp::updateWindowTitle()
{
	auto pSong = m_pHydrogen->getSong();
	if ( pSong == nullptr ) {
		ERRORLOG( "invalid song" );
		assert(pSong);
		return;
	}

	QString sTitle;

	QString sSongName( pSong->getName() );
	QString sFilePath( pSong->getPath() );

	if ( sFilePath == Filesystem::emptyPath( Filesystem::Artifact::Song ) ||
		 sFilePath.isEmpty() ) {
		// An empty song is _not_ associated with a file. Therefore,
		// we mustn't show the file name.
		if ( ! sSongName.isEmpty() ) {
			sTitle = sSongName;
		}
        else {
            sTitle = Song::sDefaultName;
        }
	} else {
		QFileInfo fileInfo( sFilePath );

		if ( sSongName == Song::sDefaultName ||
			 sSongName == fileInfo.completeBaseName() ) {
			// The user did not alter the default name of the song or
			// set the song name but also named the corresponding file
			// accordingly. We'll just show the file name to avoid
			// duplication.
			sTitle = fileInfo.fileName();

		} else {
			// The user did set the song name but used a different
			// name for the corresponding file. We'll show both to
			// make this mismatch transparent.
			sTitle = QString( "%1 [%2]" ).arg( sSongName )
				.arg( fileInfo.fileName() );
		}
	}

	if( pSong->getIsModified() ){
		sTitle.append( " (" + m_pCommonStrings->getIsModified() + ")" );
	}

	m_pMainForm->setWindowTitle( ( "Hydrogen " + QString( get_version().c_str()) +
								   QString( " - " ) + sTitle ) );
}


void HydrogenApp::showAudioEngineInfoForm()
{
	m_pAudioEngineInfoForm->hide();
	m_pAudioEngineInfoForm->show();
}

void HydrogenApp::showFilesystemInfoForm()
{
	m_pFilesystemInfoForm->hide();
	m_pFilesystemInfoForm->show();
}

void HydrogenApp::showPlaylistEditor()
{
	if ( m_pPlaylistEditor->isVisible() ) {
		m_pPlaylistEditor->hide();
	} else {
		m_pPlaylistEditor->show();
	}
	m_pMainForm->update_playlist_checkbox();

	// Update visibility button.
	m_pMainToolBar->updateActions();
}


void HydrogenApp::showDirector()
{
	auto pHydrogen = m_pHydrogen;

	if ( m_pDirector->isVisible() ) {
		m_pDirector->hide();
		pHydrogen->setSendBbtChangeEvents( false );
	}
	else {
		pHydrogen->setSendBbtChangeEvents( true );
		m_pDirector->show();
	}
	m_pMainForm->update_director_checkbox();

	// Update visibility button.
	m_pMainToolBar->updateActions();
}


void HydrogenApp::showSampleEditor(
	std::shared_ptr< H2Core::InstrumentLayer > pLayer,
	std::shared_ptr< H2Core::InstrumentComponent > pComponent,
	std::shared_ptr< H2Core::Instrument > pInstrument )
{

	if ( m_pSampleEditor != nullptr ){
		QApplication::setOverrideCursor(Qt::WaitCursor);
		m_pSampleEditor->close();
		delete m_pSampleEditor;
		m_pSampleEditor = nullptr;
		QApplication::restoreOverrideCursor();
	}

	m_pSampleEditor = new SampleEditor( nullptr, pLayer, pComponent, pInstrument );
	DialogProvider::exec( m_pSampleEditor );

    delete m_pSampleEditor;
    m_pSampleEditor = nullptr;
}

ComponentEditor* HydrogenApp::getComponentEditor() const
{
	if ( m_pRack == nullptr ) {
	  return nullptr;
	}

	return m_pRack->getComponentEditor();
}

InstrumentEditor* HydrogenApp::getInstrumentEditor() const
{
	if ( m_pRack == nullptr ) {
	  return nullptr;
	}

	return m_pRack->getInstrumentEditor();
}

SoundLibraryPanel* HydrogenApp::getSoundLibraryPanel() const
{
	if ( m_pRack == nullptr ) {
	  return nullptr;
	}

	return m_pRack->getSoundLibraryPanel();
}

void HydrogenApp::songIsModifiedEvent()
{
	updateWindowTitle();
}

void HydrogenApp::playlistLoadSongEvent() {
	showStatusBarMessage(
		tr( "Playlist: Set song No. %1" )
		.arg( m_pHydrogen->getPlaylist()->getActiveSongNumber() + 1 ) );
}

void HydrogenApp::onEventQueueTimer()
{
	// use the timer to do schedule instrument slaughter;
	EventQueue *pQueue = m_pHydrogen->getEventQueue();

	while ( true ) {
		auto pEvent = pQueue->popEvent();
		if ( pEvent == nullptr ) {
			break;
		}

		// Remote-origin events: the authoritative engine may have mutated state
		// during a operation (e.g. paths adjusted on save as) or due to an MIDI
		// / OSC action, so pull fresh state via IPC instead of trusting the
		// local mirror.
		if ( handleRemoteEvent( pEvent.get() ) ) {
			continue;
		}

		if ( m_eventListenersToAdd.size() > 0 ||
			 m_eventListenersToRemove.size() > 0 ) {
			updateEventListeners();
		}

		// Provide the event to all EventListeners registered to
		// HydrogenApp. By registering itself as EventListener and
		// implementing at least on the methods used below a
		// particular GUI component can react on specific events.
		for ( const auto& ppEventListener : m_eventListeners ) {
			if ( m_eventListenersToRemove.size() > 0 &&
				 m_eventListenersToRemove.find( ppEventListener ) !=
				 m_eventListenersToRemove.end() ) {
				// This listener was scheduled to be removed. Most probably the
				// corresponding object is already destructed and we would risk
				// a segfault when attempting to call its methods.
				continue;
			}

			if ( ppEventListener->isEventIdBlacklisted( pEvent->getId() ) ) {
				ppEventListener->dropBlacklistedEventId( pEvent->getId() );
				continue;
			}

			switch ( pEvent->getType() ) {
			case Event::Type::ActionModeChanged:
				ppEventListener->actionModeChangeEvent( pEvent->getValue() );
				break;

			case Event::Type::AudioDriverChanged:
				ppEventListener->audioDriverChangedEvent();
				break;

			case Event::Type::AudioExportProgress:
				ppEventListener->audioExportProgressEvent( pEvent->getValue() );
				break;

			case Event::Type::BbtChanged:
				ppEventListener->bbtChangedEvent();
				break;

			case Event::Type::BeatCounter:
				ppEventListener->beatCounterEvent();
				break;

			case Event::Type::DrumkitIsModified:
				ppEventListener->drumkitIsModifiedEvent();
				break;

			case Event::Type::DrumkitLoaded:
				ppEventListener->drumkitLoadedEvent();
				break;

			case Event::Type::Error:
				ppEventListener->errorEvent( pEvent->getValue() );
				break;

			case Event::Type::GridCellToggled:
				ppEventListener->gridCellToggledEvent();
				break;

			case Event::Type::InstrumentLayerChanged:
				ppEventListener->instrumentLayerChangedEvent( pEvent->getValue()
				);
				break;

			case Event::Type::InstrumentMuteSoloChanged:
				ppEventListener->instrumentMuteSoloChangedEvent( pEvent->getValue() );
				break;

			case Event::Type::InstrumentParametersChanged:
				ppEventListener->instrumentParametersChangedEvent( pEvent->getValue() );
				break;

			case Event::Type::JackTimebaseStateChanged:
				ppEventListener->jackTimebaseStateChangedEvent( pEvent->getValue() );
				break;

			case Event::Type::JackTransportActivation:
				ppEventListener->jackTransportActivationEvent();
				break;

			case Event::Type::LoopModeActivation:
				ppEventListener->loopModeActivationEvent();
				break;

			case Event::Type::Metronome:
				ppEventListener->metronomeEvent( pEvent->getValue() );
				break;

			case Event::Type::MidiClockActivation:
				ppEventListener->midiClockActivationEvent();
				break;

			case Event::Type::MidiControlSettingsChanged:
				ppEventListener->midiControlSettingsChangedEvent();
				break;

			case Event::Type::MidiDriverChanged:
				ppEventListener->midiDriverChangedEvent();
				break;

			case Event::Type::MidiInput:
				ppEventListener->midiInputEvent();
				break;

			case Event::Type::MidiEventMapChanged:
				ppEventListener->midiMapChangedEvent();
				break;

			case Event::Type::MidiInstrumentMapChanged:
				ppEventListener->midiInstrumentMapChangedEvent();
				break;

			case Event::Type::MidiOutput:
				ppEventListener->midiOutputEvent();
				break;

			case Event::Type::MixerSettingsChanged:
				ppEventListener->mixerSettingsChangedEvent();
				break;

			case Event::Type::NextPatternsChanged:
				ppEventListener->nextPatternsChangedEvent();
				break;

			case Event::Type::NextShot:
				ppEventListener->nextShotEvent();
				break;

			case Event::Type::NoteRender:
				ppEventListener->noteRenderEvent( pEvent->getValue() );
				break;

			case Event::Type::OnlineImportProgress:
				ppEventListener->onlineImportProgressEvent( pEvent->getValue() );
				break;

			case Event::Type::Quit:
				ppEventListener->quitEvent( pEvent->getValue() );
				break;

			case Event::Type::PatternChanged:
				ppEventListener->patternChangedEvent();
				break;

			case Event::Type::PatternEditorLocked:
				ppEventListener->patternEditorLockedEvent();
				break;

			case Event::Type::PatternIsModified:
				ppEventListener->patternIsModifiedEvent();
				break;

			case Event::Type::PlaybackTrackChanged:
				ppEventListener->playbackTrackChangedEvent();
				break;

			case Event::Type::PlaybackTrackParameterChanged:
				ppEventListener->playbackTrackParameterChangedEvent();
				break;

			case Event::Type::PlayingPatternsChanged:
				ppEventListener->playingPatternsChangedEvent();
				break;

			case Event::Type::PlaylistChanged:
				ppEventListener->playlistChangedEvent( pEvent->getValue() );
				break;

			case Event::Type::PlaylistLoadSong:
				ppEventListener->playlistLoadSongEvent();
				break;

			case Event::Type::RecordModeChanged:
				ppEventListener->recordingModeChangedEvent();
				break;

			case Event::Type::Relocation:
				ppEventListener->relocationEvent();
				break;

			case Event::Type::RequestPreferencesSave:
				ppEventListener->requestPreferencesSaveEvent();
				break;

			case Event::Type::SelectedPatternChanged:
				ppEventListener->selectedPatternChangedEvent();
				break;

			case Event::Type::SelectedInstrumentChanged:
				ppEventListener->selectedInstrumentChangedEvent();
				break;

			case Event::Type::SongModeActivation:
				ppEventListener->songModeActivationEvent();
				break;

			case Event::Type::SongIsModified:
				ppEventListener->songIsModifiedEvent();
				break;

			case Event::Type::SongSizeChanged:
				ppEventListener->songSizeChangedEvent();
				break;

			case Event::Type::State:
				ppEventListener->stateChangedEvent( static_cast<H2Core::AudioEngine::State>(pEvent->getValue()) );
				break;

			case Event::Type::StackedModeActivation:
				ppEventListener->stackedModeActivationEvent( pEvent->getValue() );
				break;

			case Event::Type::SoundLibraryChanged:
				ppEventListener->soundLibraryChangedEvent();
				break;

			case Event::Type::SoundLibraryScanProgress:
				ppEventListener->soundLibraryScanProgressEvent(
					pEvent->getValue() );
				break;

			case Event::Type::TempoChanged:
				ppEventListener->tempoChangedEvent( pEvent->getValue() );
				break;

			case Event::Type::TimelineActivation:
				ppEventListener->timelineActivationEvent();
				break;

			case Event::Type::UpdateTimeline:
				ppEventListener->timelineUpdateEvent( pEvent->getValue() );
				break;

			case Event::Type::UndoRedo:
				ppEventListener->undoRedoActionEvent( pEvent->getValue() );
				break;

			case Event::Type::UpdatePreferences:
				ppEventListener->updatePreferencesEvent( pEvent->getValue() );
				break;

			case Event::Type::UpdateSong:
				ppEventListener->updateSongEvent( pEvent->getValue() );
				break;

			case Event::Type::Xrun:
				ppEventListener->XRunEvent();
				break;

			default:
				ERRORLOG( QString("[onEventQueueTimer] Unhandled event: [%1]")
						  .arg( pEvent->toQString() ) );
			}
		}

	}

	// midi notes
	// Swap the whole batch out under the queue's lock: the vector is
	// pushed concurrently by the audio thread (standalone) or the IPC
	// reader thread (split), so it must not be inspected or erased in
	// place (ADR 0030 batch 2q).
	const auto midiNoteActions = pQueue->drainMidiNoteActions();
	for ( const auto& noteAction : midiNoteActions ) {
		auto pSong = m_pHydrogen->getSong();
		if ( pSong == nullptr ) {
			// Without a song the entries can not be integrated. The
			// remainder of the batch is dropped, not re-queued: these
			// notes were recorded against a song that is being replaced,
			// so retrying them against the next one would be wrong.
			WARNINGLOG( "No song set: dropping remaining recorded midi notes" );
			break;
		}

		// The core registers the ID of the instrument the note is associated
		// with. We have to correlate it to a specific row in the DB of the
		// pattern editor.
		bool bFound = false;
		int nRow = 0;
		DrumPatternRow row;
		for ( const auto& rrow : m_pPatternEditorPanel->getDB() ) {
			if ( rrow.id == noteAction.id ) {
				row = rrow;
				bFound = true;
				break;
			}
			++nRow;
		}

		if ( !bFound ) {
			ERRORLOG( QString( "Could not find row in Pattern Editor "
							   "corresponding to instrument ID [%1]" )
						  .arg( static_cast<int>( noteAction.id ) ) );
			// Drop the note: the instrument is not in the editor's DB, so
			// retrying can not succeed either.
			continue;
		}

		// find if a (pitch matching) note is already present
		const auto pOldNote = pSong->getPatternList()->
			get( noteAction.nPattern )->
			findNote( noteAction.nColumn,
					  row.id, row.sType,
					  noteAction.key,
					  noteAction.octave );

		if ( noteAction.bNoteOff ) {
			// A recorded note-off: the engine computed the hold length from
			// the authoritative playhead; the edit itself is editor-domain
			// — an undoable property edit on the single CAC-owned write
			// path (ADR 0027), which dual-applies to the engine in the
			// split.
			if ( pOldNote == nullptr ) {
				// The note-on was not integrated (yet) — nothing to resize.
				WARNINGLOG( QString( "Skipping note-off at column [%1] in "
									 "pattern [%2]: no matching note" )
								.arg( noteAction.nColumn )
								.arg( noteAction.nPattern ) );
			}
			else {
				pushUndoCommand( new SE_editNotePropertiesAction(
									 PatternEditor::Property::Length,
									 noteAction.nPattern,
									 pOldNote->getPosition(),
									 row.id, row.id,
									 row.sType, row.sType,
									 pOldNote->getVelocity(),
									 pOldNote->getVelocity(),
									 pOldNote->getPan(),
									 pOldNote->getPan(),
									 pOldNote->getLeadLag(),
									 pOldNote->getLeadLag(),
									 pOldNote->getProbability(),
									 pOldNote->getProbability(),
									 noteAction.nLength,
									 pOldNote->getLength(),
									 pOldNote->getKey(),
									 pOldNote->getKey(),
									 pOldNote->getOctave(),
									 pOldNote->getOctave() ) );
			}
			continue;
		}

		beginUndoMacro( tr( "Input Midi Note" ) );
		if ( pOldNote != nullptr ) { // note found => remove it
			pushUndoCommand( new SE_addOrRemoveNoteAction(
								 pOldNote->getPosition(),
								 pOldNote->getInstrumentId(),
								 pOldNote->getType(),
								 noteAction.nPattern,
								 pOldNote->getLength(),
								 pOldNote->getVelocity(),
								 pOldNote->getPan(),
								 pOldNote->getLeadLag(),
								 pOldNote->getKey(),
								 pOldNote->getOctave(),
								 pOldNote->getProbability(),
								 Editor::Action::Delete,
								 /*isNoteOff*/ false,
								 pOldNote->getInstrument() != nullptr,
								 Editor::ActionModifier::None ) );
		}
		
		// add the new note
		pushUndoCommand( new SE_addOrRemoveNoteAction(
							 noteAction.nColumn,
							 row.id,
							 row.sType,
							 noteAction.nPattern,
							 noteAction.nLength,
							 noteAction.fVelocity,
							 noteAction.fPan,
							 LEAD_LAG_DEFAULT,
							 noteAction.key,
							 noteAction.octave,
							 PROBABILITY_DEFAULT,
							 Editor::Action::Add,
							 /*isNoteOff*/ false,
							 row.bMappedToDrumkit,
							 Editor::ActionModifier::Playback ) );
		endUndoMacro();
	}
}


bool HydrogenApp::handleRemoteEvent( const H2Core::Event* pEvent ) {
	// Only relevant in editor mode where we have a remote authoritative engine.
	if ( ! m_bConnectViaIpcMode || m_pEditorSession == nullptr ) {
		return false;
	}

	// Only intercept events that originated from the remote headless engine.
	if ( pEvent == nullptr ||
		 pEvent->getOrigin() != H2Core::ProcessMode::Headless ) {
		return false;
	}

	auto pChannel = m_pEditorSession->getChannel();
	if ( pChannel == nullptr ) {
		return false;
	}

	switch ( pEvent->getType() ) {
	case Event::Type::PlaylistChanged: {
		if ( pEvent->getValue() == 2 ) {
			// With this additional event the core indicates that the playlist
			// is read-only. No need to load anew or enqueue it locally.
			return false;
		}
		// The authoritative engine changed core playlist — pull fresh state.
		ipcSyncPlaylist( pChannel );
		return true;
	}

	case Event::Type::UpdateSong: {
		// A full song sync supersedes any pending debounced dirty-resync.
		m_pSongModifiedResyncTimer->stop();
		m_songModifiedResyncCapTimer.invalidate();

		if ( pEvent->getValue() == 2 ) {
			// With this additional event the core indicates that the song is
			// read-only. No need to load anew or enqueue it locally.
			return false;
		}
		else if ( pEvent->getValue() == 1 ) {
			// The authoritative engine saved the song — pull fresh state (paths
			// may have been mutated during the operation).
			ipcSyncSong( pChannel );
		}
		else {
			// The authoritative engine loaded a song — a new document.
			// Reset the undo history here (its commands reference the
			// previous song); re-syncs of the same document must keep it
			// (ADR 0026 point 15).
			m_pUndoStack->clear();

			// Pull fresh state including all side-effects, which could
			// have been altered.
			pullSongStateFromEngine();
		}
		return true;
	}

	case Event::Type::SongIsModified: {
		// An engine-origin dirty flip (OSC/MIDI-driven edit, NSM open
		// re-mark): re-pull the song so the mirror's flag — and the
		// content the engine changed — follow the authoritative state
		// (ADR 0026 point 10). Editor-origin flips do not take this
		// path: the bridge applies their command with Trigger::Suppress
		// (no echo), and the mirror-local apply pushes an Editor-origin
		// event which the origin gate above filters out. The re-pull is
		// debounced: bursts of echoes (an OSC fader sweep fires one per
		// change) coalesce into few pulls, and the first echo of a
		// burst pulls immediately so single edits keep zero latency
		// (ADR 0026 point 14). Note: the re-pull runs the mirror's
		// setSong, whose local UpdateSong(0) no longer clears the undo
		// stack while attached — the reset is reserved for new
		// documents (ADR 0026 point 15) — and no longer resets the
		// pattern selection either (Hydrogen::setSong only resets on
		// document change — ADR 0026 point 16). The pull still re-syncs
		// both selections from the engine so engine-origin selection
		// changes surface (ADR 0026 point 13).
		scheduleSongModifiedResync();
		return true;
	}

	case Event::Type::UpdatePreferences: {
		// The authoritative engine changed core preferences — pull fresh state.
		ipcSyncCorePreferences( pChannel );
		return true;
	}

	case Event::Type::MidiControlSettingsChanged:
	case Event::Type::MidiInstrumentMapChanged: {
		// The authoritative engine's MIDI configuration changed — e.g.
		// through the plugin UI's in-process commands. Pull the fresh
		// core preferences (the scalar settings and the instrument map
		// are part of them) before the event fans out, so listeners
		// reloading their cache from the mirror — like the MIDI
		// control dialog — see the new state. Unlike UpdatePreferences
		// the event is not consumed: it carries no
		// full-preferences-reload semantics, and the dedicated
		// listeners are the whole point of the fan-out.
		ipcSyncCorePreferences( pChannel );
		return false;
	}

	case Event::Type::AudioDriverChanged:
	case Event::Type::JackTimebaseStateChanged: {
		refreshCachedAudioDriverInfo();
		// Now that GUI and mirror can work on correct data, retrigger the event
		// locally.
		m_pHydrogen->getEventQueue()->pushEvent(
			pEvent->getType(), pEvent->getValue()
		);
		return true;
	}

	case Event::Type::MidiDriverChanged: {
		refreshCachedMidiDriverInfo();
		// Now that GUI and mirror can work on correct data, retrigger the event
		// locally.
		m_pHydrogen->getEventQueue()->pushEvent(
			pEvent->getType(), pEvent->getValue()
		);
		return true;
	}

	default:
		return false;
	}
}


void HydrogenApp::scheduleSongModifiedResync() {
	// First echo of a burst (or cap reached during a continuous stream):
	// pull now — single edits keep zero-latency re-pulls and sweeps are
	// still re-anchored at least once per cap period.
	if ( ! m_songModifiedResyncCapTimer.isValid() ||
		 m_songModifiedResyncCapTimer.elapsed() >=
			 nSongModifiedResyncCapMs ) {
		m_pSongModifiedResyncTimer->stop();
		m_songModifiedResyncCapTimer.restart();
		pullSongStateFromEngine();
		return;
	}

	// Burst in progress: restart the debounce — the pull happens once
	// the stream stays quiet for the debounce period.
	m_pSongModifiedResyncTimer->start( nSongModifiedResyncDebounceMs );
}

void HydrogenApp::onSongModifiedResyncTimeout() {
	// The burst ended: no echo arrived for a whole debounce period.
	m_songModifiedResyncCapTimer.invalidate();
	pullSongStateFromEngine();
}

void HydrogenApp::pullSongStateFromEngine() {
	if ( ! m_bConnectViaIpcMode || m_pEditorSession == nullptr ) {
		return;
	}
	auto pChannel = m_pEditorSession->getChannel();
	if ( pChannel == nullptr ) {
		return;
	}

	ipcSyncSong( pChannel );
	// The re-pull preserves the selection for same-document installs
	// (ADR 0026 point 16) — the explicit re-sync below surfaces
	// engine-origin selection changes (ADR 0026 point 13).
	ipcSyncSelectedPattern( pChannel );
	ipcSyncSelectedInstrument( pChannel );
	// Engine-local edits can be tempo-affecting (setBpm) — re-sync the
	// mirror's transport instead of waiting for the periodic telemetry
	// resync.
	auto pStateMirror = m_pEditorSession->getStateMirror();
	if ( pStateMirror != nullptr ) {
		pStateMirror->forceTransportSync();
	}
}

void HydrogenApp::addEventListener( EventListener* pListener ) {
	if ( pListener != nullptr ) {
		m_eventListenersToAdd.insert( pListener );
	}

	if ( m_eventListenersToRemove.find( pListener ) !=
		 m_eventListenersToRemove.end() ) {
		// Listener was already scheduled to be removed. Last action wins.
		for ( auto it = m_eventListenersToRemove.begin();
			  it != m_eventListenersToRemove.end(); ) {
			if ( *it == pListener ) {
				it = m_eventListenersToRemove.erase( it );
				break;
			} else {
				++it;
			}
		}
	}
}

void HydrogenApp::removeEventListener( EventListener* pListener ) {
	if ( pListener != nullptr ) {
		m_eventListenersToRemove.insert( pListener );
	}

	if ( m_eventListenersToAdd.find( pListener ) !=
		 m_eventListenersToAdd.end() ) {
		for ( auto it = m_eventListenersToAdd.begin();
			  it != m_eventListenersToAdd.end(); ) {
			if ( *it == pListener ) {
				it = m_eventListenersToAdd.erase( it );
				break;
			} else {
				++it;
			}
		}
	}
}

void HydrogenApp::updateEventListeners() {
	for ( const auto& ppEventListener : m_eventListenersToRemove ) {
		for ( auto it = m_eventListeners.begin();
			  it != m_eventListeners.end(); ) {
			if ( *it == ppEventListener ) {
				it = m_eventListeners.erase( it );
				break;
			} else {
				++it;
			}
		}
	}
	m_eventListenersToRemove.clear();

	for ( const auto& ppEventListener : m_eventListenersToAdd ) {
		// A listener destroyed during event handling is still part of
		// #m_eventListeners if a new one was created at the same address. It
		// must not be added twice, else the removal of the new one would
		// leave a dangling pointer.
		if ( std::find( m_eventListeners.begin(), m_eventListeners.end(),
						ppEventListener ) == m_eventListeners.end() ) {
			m_eventListeners.push_back( ppEventListener );
		}
	}
	m_eventListenersToAdd.clear();
}

/**
 * Removes temporary files that were created
 * for undo'ing things.
 */
void HydrogenApp::cleanupTemporaryFiles()
{
	Filesystem::rm( Filesystem::tmpDir(), true );
}

void HydrogenApp::updatePreferencesEvent( int nValue ) {
	
	QString sPreferencesFileName;
	
	// Local path of the preferences used during session management.
	const QString sPreferencesOverwritePath = 
		H2Core::Filesystem::getPreferencesOverwritePath();
	if ( sPreferencesOverwritePath.isEmpty() ) {
		sPreferencesFileName = Filesystem::userConfigPath();
	} else {
		sPreferencesFileName = sPreferencesOverwritePath;
	}
		
	if ( nValue == 0 ) {
		showStatusBarMessage( tr("Preferences saved.") + 
							  QString(" Into: ") + sPreferencesFileName );
	} else if ( nValue == 1 ) {
		
		// Since the Preferences have changed, we also have to reflect
		// these changes in the GUI - its format, colors, fonts,
		// selections etc.
		// But we won't change the layout!
		const auto pPref = m_pHydrogen->getPreferences();
		auto layout = pPref->getInterfaceTheme()->m_layout;

		WindowProperties audioEngineInfoProp = pPref->getAudioEngineInfoProperties();
		setWindowProperties( m_pAudioEngineInfoForm, audioEngineInfoProp,
							 SetWidth + SetHeight );

		// MAINFORM
		WindowProperties mainFormProp = pPref->getMainFormProperties();
		setWindowProperties( m_pMainForm, mainFormProp );

		// SONG EDITOR
		WindowProperties songEditorProp = pPref->getSongEditorProperties();
 		WindowProperties patternEditorProp = pPref->getPatternEditorProperties();
		m_pSplitter->setSizes(
			QList<int>() << songEditorProp.height << patternEditorProp.height );

		WindowProperties rackProp = pPref->getRackProperties();
		m_pRack->setHidden( !rackProp.visible );

		WindowProperties mixerProp = pPref->getMixerProperties();
		if ( layout != InterfaceTheme::Layout::SinglePane ) {
			mixerProp.visible = false;
		}
		setWindowProperties( m_pMixer, mixerProp );

		m_pMixer->updateMixer();

		WindowProperties playlistEditorProp = pPref->getPlaylistEditorProperties();
		setWindowProperties( m_pPlaylistEditor, playlistEditorProp, SetAll );

		WindowProperties directorProp = pPref->getDirectorProperties();
		setWindowProperties( m_pDirector, directorProp, SetAll );

		m_pMainToolBar->updateActions();

		// Update all parts of the GUI wired to the PreferencesDialog.
		changePreferences(
			static_cast<Preferences::Changes>(
				Preferences::Changes::Font |
				Preferences::Changes::Colors |
				Preferences::Changes::AppearanceTab |
				Preferences::Changes::GeneralTab |
				Preferences::Changes::AudioTab |
				Preferences::Changes::MidiTab |
				Preferences::Changes::OscTab |
				Preferences::Changes::ShortcutTab ) );

		// Inform the user about which file was loaded.
		showStatusBarMessage( tr("Preferences loaded.") + 
							  QString(" From: ") + sPreferencesFileName );

	
	} else {
		ERRORLOG( QString( "Unknown event parameter [%1] in HydrogenApp::updatePreferencesEvent" )
				  .arg( nValue ) );
	}
	
}

void HydrogenApp::updateSongEvent( int nValue ) {

	auto pHydrogen = m_pHydrogen;
	auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		return;
	}
	
	if ( nValue == 0 ) {
		// While attached to the authoritative engine, local
		// UpdateSong(0) pushes stem from re-syncs of the same document
		// (dirty-echo and post-save pulls via the mirror's setSong) —
		// the undo history must survive those. New documents reset it
		// at their origin instead: the remote load in
		// handleRemoteEvent() and the attach in syncViaIpc() (ADR 0026
		// point 15). Standalone — and a detached editor, which falls
		// back to local loads — keeps the reset here: every
		// UpdateSong(0) there is the load/set of a new song.
		if ( ! isIpcConnected() ) {
			m_pUndoStack->clear();
		}

		// Ensure we show the read-only popup only once per song.
		if ( m_sLastSongPath != pSong->getPath() ) {
			m_bReadOnlySongPopupShown = false;
			m_sLastSongPath = pSong->getPath();
		}

		// Update GUI components
		updateWindowTitle();
		
	} else if ( nValue == 1 ) {
		// Song was saved.
		updateWindowTitle();
		
	}
	else if ( nValue == 2 ) {
		// Fired on every song (re-)install of a non-writable song: in the
		// editor split each debounced dirty-echo resync funnels the pulled song
		// through the mirror's setSong (ipcSyncSong) and thus pushes this event
		// again. The information does not change for this song within a session
		// — show the popup once, not on every edit.
		if ( ! m_bReadOnlySongPopupShown ) {
			m_bReadOnlySongPopupShown = true;
			DialogProvider::information(
				m_pMainForm, "Hydrogen", QString( "%1\n%2" )
				.arg( tr("Song is read-only." ) )
				.arg( m_pCommonStrings->getReadOnlyAdvice() ) );
		}
	}
}

void HydrogenApp::audioDriverChangedEvent() {
	// In editor mode, re-fetch cached AudioDriverInfo before dispatching
	// driver/timebase events so listeners read fresh state (ADR 0029).
	refreshCachedAudioDriverInfo();
}

void HydrogenApp::jackTimebaseStateChangedEvent( int nValue ) {
	// In editor mode, re-fetch cached AudioDriverInfo before dispatching
	// driver/timebase events so listeners read fresh state (ADR 0029).
	refreshCachedAudioDriverInfo();
}

void HydrogenApp::midiDriverChangedEvent() {
	// In editor mode, re-fetch cached MidiDriverInfo before dispatching
	// driver/timebase events so listeners read fresh state (ADR 0029).
	refreshCachedMidiDriverInfo();
}

void HydrogenApp::playlistChangedEvent( int nValue ) {
	auto pHydrogen = m_pHydrogen;
	auto pPlaylist = pHydrogen->getPlaylist();
	if ( pPlaylist == nullptr ) {
		return;
	}

	if ( nValue == 0 ) {
		// Ensure we show the read-only popup only once per playlist.
		if ( m_sLastPlaylistPath != pPlaylist->getPath() ) {
			m_bReadOnlyPlaylistPopupShown = false;
			m_sLastPlaylistPath = pPlaylist->getPath();
		}
	}
	else if ( nValue == 2 ) {
		DialogProvider::information(
			m_pMainForm, "Hydrogen", QString( "%1\n%2" )
			.arg( tr("Playlist is read-only." ) )
			.arg( m_pCommonStrings->getReadOnlyAdvice() ) );
	}
}

void HydrogenApp::changePreferences( const H2Core::Preferences::Changes& changes ) {
	if ( m_pPreferencesUpdateTimer->isActive() ) {
		m_pPreferencesUpdateTimer->stop();
	}
	m_pPreferencesUpdateTimer->start( m_nPreferencesUpdateTimeout );
	// Ensure the provided changes will be propagated too.

	if ( ! ( m_bufferedChanges & changes ) ) {
		m_bufferedChanges = static_cast<H2Core::Preferences::Changes>(m_bufferedChanges | changes);

	}
}

void HydrogenApp::propagatePreferences() {
	emit preferencesChanged( m_bufferedChanges );
	m_bufferedChanges = H2Core::Preferences::Changes::None;
}

bool HydrogenApp::checkDrumkitLicense( std::shared_ptr<H2Core::Drumkit> pDrumkit ) {

	const auto pPref = pPreferences();

	if ( ! pPref->m_bShowExportDrumkitLicenseWarning &&
		 ! pPref->m_bShowExportDrumkitCopyleftWarning &&
		 ! pPref->m_bShowExportDrumkitAttributionWarning ) {
		return true;
	}
	
	auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();

	auto drumkitLicense = pDrumkit->getLicense();
	auto contentVector = pDrumkit->summarizeContent();

	QStringList additionalLicenses;
	bool bCopyleftLicenseFound = drumkitLicense.isCopyleft();
	bool bAttributionRequired = drumkitLicense.hasAttribution();

	for ( const auto& ccontent : contentVector ) {
		QString sSampleLicense = QString( "%1 (by %2)" )
			.arg( ccontent->m_license.getLicenseString() )
			.arg( ccontent->m_license.getCopyrightHolder() );
		
		if ( ccontent->m_license != drumkitLicense &&
			 ! additionalLicenses.contains( sSampleLicense ) ) {
			additionalLicenses << sSampleLicense;

			bCopyleftLicenseFound = bCopyleftLicenseFound ||
				ccontent->m_license.isCopyleft();
			bAttributionRequired = bAttributionRequired ||
				ccontent->m_license.hasAttribution();
		}
	}

	if ( additionalLicenses.size() > 0 &&
		 pPref->m_bShowExportDrumkitLicenseWarning ) {

		QString sMsg = tr( "Some sample licenses deviate from the one assigned to the overall drumkit [%1] and will be overwritten. Are you sure?" )
			.arg( drumkitLicense.getLicenseString() );

		sMsg.append( "\n" );
		for ( const auto& sLicense : additionalLicenses ) {
			sMsg.append( QString( "\n- %1" ).arg( sLicense ) );
		}
		
		QMessageBox licenseWarning;
		licenseWarning.setWindowTitle( pCommonStrings->getLicenseWarningWindowTitle() );
		licenseWarning.setText( sMsg );
		licenseWarning.addButton( pCommonStrings->getButtonOk(),
								   QMessageBox::AcceptRole );
		auto pMuteButton =
			licenseWarning.addButton( pCommonStrings->getMutableDialog(),
									  QMessageBox::YesRole );
		auto pRejectButton =
			licenseWarning.addButton( pCommonStrings->getButtonCancel(),
									  QMessageBox::RejectRole );

		DialogProvider::exec( &licenseWarning );

		if ( licenseWarning.clickedButton() == pMuteButton ) {
			pPref->m_bShowExportDrumkitLicenseWarning = false;
		}
		else if ( licenseWarning.clickedButton() == pRejectButton ) {
			ERRORLOG( "Aborted on overwriting licenses" );
			return false;
		}
	}

	if ( bCopyleftLicenseFound &&
		 pPref->m_bShowExportDrumkitCopyleftWarning ) {
		QMessageBox copyleftWarning;
		copyleftWarning.setWindowTitle( pCommonStrings->getLicenseWarningWindowTitle() );
		copyleftWarning.setText( pCommonStrings->getLicenseCopyleftWarning() );
		copyleftWarning.addButton( pCommonStrings->getButtonOk(),
								   QMessageBox::AcceptRole );
		auto pMuteButton =
			copyleftWarning.addButton( pCommonStrings->getMutableDialog(),
									  QMessageBox::YesRole );
		auto pRejectButton =
			copyleftWarning.addButton( pCommonStrings->getButtonCancel(),
									  QMessageBox::RejectRole );

		DialogProvider::exec( &copyleftWarning );

		if ( copyleftWarning.clickedButton() == pMuteButton ) {
			pPref->m_bShowExportDrumkitCopyleftWarning = false;
		}
		else if ( copyleftWarning.clickedButton() == pRejectButton ) {
			ERRORLOG( "Aborted on copyleft licenses" );
			return false;
		}
	}

	if ( bAttributionRequired &&
		 pPref->m_bShowExportDrumkitAttributionWarning ) {
		QMessageBox attributionWarning;
		attributionWarning.setWindowTitle( pCommonStrings->getLicenseWarningWindowTitle() );
		attributionWarning.setText( pCommonStrings->getLicenseAttributionWarning() );
		attributionWarning.addButton( pCommonStrings->getButtonOk(),
								   QMessageBox::AcceptRole );
		auto pMuteButton =
			attributionWarning.addButton( pCommonStrings->getMutableDialog(),
									  QMessageBox::YesRole );
		auto pRejectButton =
			attributionWarning.addButton( pCommonStrings->getButtonCancel(),
									  QMessageBox::RejectRole );

		DialogProvider::exec( &attributionWarning );

		if ( attributionWarning.clickedButton() == pMuteButton ) {
			pPref->m_bShowExportDrumkitAttributionWarning = false;
		}
		else if ( attributionWarning.clickedButton() == pRejectButton ) {
			ERRORLOG( "Aborted on attribution licenses" );
			return false;
		}
	}
	
	return true;
}

void HydrogenApp::onPreferencesChanged( const H2Core::Preferences::Changes& changes ) {
	if ( changes & H2Core::Preferences::Changes::AudioTab ) {
		// Via the CAC so the authoritative engine applies it too — in the
		// split a direct poke would only hit the editor's mirror (ADR
		// 0030 batch 2r).
		m_pHydrogen->getCoreActionController()->setMetronomeVolume(
			m_pHydrogen->getPreferences()->m_fMetronomeVolume );
	}
}
