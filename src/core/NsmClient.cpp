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

#include <core/CoreActionController.h>
#include "core/Helpers/Filesystem.h"
#include "core/Preferences/Preferences.h"
#include "core/EventQueue.h"
#include "core/Hydrogen.h"
#include "core/Basics/Event.h"
#include "core/Basics/Drumkit.h"
#include "core/Basics/Song.h"
#include "core/NsmClient.h"
#include <core/SoundLibrary/SoundLibraryDatabase.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <unistd.h>

#if defined(H2CORE_HAVE_OSC) || _DOXYGEN_

namespace H2Core {

std::atomic<bool> NsmClient::bNsmShutdown = false;
std::atomic<bool> NsmClient::bSessionOpenFailed = false;
std::atomic<bool> NsmClient::bOpenCallbackActive = false;
std::atomic<bool> NsmClient::bOpenCallbackRan = false;

NsmClient::NsmClient( H2Core::Hydrogen* pHydrogen )
	: m_pHydrogen( pHydrogen ),
	  m_pNsm( nullptr ),
	  m_bUnderSessionManagement( false ),
	  m_sSessionFolderPath( "" ),
	  m_bIsNewSession( false )
{
}

NsmClient::~NsmClient()
{
}

int NsmClient::OpenCallback( const char *name,
							 const char *displayName,
							 const char *clientID,
							 char **outMsg,
							 void *userData ) {

	// Static NSM callback: reach this NsmClient (and its owning Hydrogen)
	// through the user_data bound at registration (ADR 0015).
	//
	// Mark the callback as in-flight for its whole duration so that
	// the NSM client teardown in createInitialClient() waits for it
	// to finish before reverting the session state.
	OpenCallbackInFlight callbackInFlight;

	auto pNsmClient = static_cast<H2Core::NsmClient*>( userData );
	auto pHydrogen = pNsmClient->m_pHydrogen;
	auto pPref = pHydrogen->getPreferences();

	if ( !name ) {
		NsmClient::printError( "No `name` supplied in NSM open callback!" );
		bSessionOpenFailed = true;
		return ERR_LAUNCH_FAILED;
	}

	// Cause there is no newline in the output of nsmd shown
	// beforehand.
	std::cout << std::endl;
	
	// NSM sends a unique string, like - if the displayName ==
	// Hydrogen - "Hydrogen.nJKUV". In order to make the whole
	// Hydrogen session reproducible, a folder will be created, which
	// will contain the song file, a copy of the current preferences,
	// and a symbolic link to the drumkit.
	QDir sessionFolder( name );
	if ( !sessionFolder.exists() ) {
		if ( !sessionFolder.mkpath( name ) ) {
			NsmClient::printError( "Folder could not created." );
			bSessionOpenFailed = true;
			return ERR_LAUNCH_FAILED;
		}
	}

	pNsmClient->copyPreferences( name );

	pNsmClient->setSessionFolderPath( name );
	
	const QFileInfo sessionPath( name );
	const QString sSongPath = QString( "%1/%2%3" )
		.arg( name )
		.arg( sessionPath.fileName() )
		.arg( H2Core::Filesystem::sSongSuffix );
	
	const QFileInfo songFileInfo = QFileInfo( sSongPath );

	// When restarting the JACK client (during song loading) the
	// clientID will be used as the name of the freshly created
	// instance.
	if ( clientID ){
		// Required for JACK setup, client_id gets the JACK client name
		pNsmClient->setClientId( QString( clientID ) );
	}
	else {
		NsmClient::printError( "No `clientID` supplied in NSM open callback!" );
		bSessionOpenFailed = true;
		return ERR_LAUNCH_FAILED;
	}

	auto pSoundLibraryDatabase = pHydrogen->getSoundLibraryDatabase();
	pSoundLibraryDatabase->registerDrumkitFolder( sessionFolder.absolutePath() );
	pSoundLibraryDatabase->updateDrumkits( H2Core::Event::Trigger::Default );

	bool bEmptySongOpened = false;
	std::shared_ptr<H2Core::Song> pSong = nullptr;
	if ( songFileInfo.exists() ) {
		pSong = H2Core::Song::load( sSongPath, false, pHydrogen );
		if ( pSong == nullptr ) {
			NsmClient::printError( QString( "Unable to open existing Song [%1]." )
								   .arg( sSongPath ) );
			bSessionOpenFailed = true;
			return ERR_LAUNCH_FAILED;
		}
	}
	else {

		pSong = H2Core::Song::getEmptySong( pHydrogen );
		if ( pSong == nullptr ) {
			NsmClient::printError( "Unable to open new Song." );
			bSessionOpenFailed = true;
			return ERR_LAUNCH_FAILED;
		}
		pSong->setPath( sSongPath );
		bEmptySongOpened = true;

		// Mark empty song modified in order to emphasis that an
		// initial song save is required to generate the song file and
		// link the associated drumkit in the session folder.
		pHydrogen->setSongModified( true );
		pNsmClient->setIsNewSession( true );
	}

	if ( ! pHydrogen->getCoreActionController()->setSong( pSong ) ) {
			NsmClient::printError( "Unable to handle opening action!" );
			bSessionOpenFailed = true;
			return ERR_LAUNCH_FAILED;
	}

	// setSong() resets the fresh song's modified flag, which would
	// discard the marking above (it applied to the *outgoing* song).
	// Re-mark a new session's empty song so NSM — and the editor, which
	// pulls the flag with the song — sees that an initial save is
	// required. The standalone GUI bootstrap (gui/main.cpp) re-marks as
	// well; idempotent.
	if ( bEmptySongOpened ) {
		pHydrogen->setSongModified( true );
	}

	NsmClient::printMessage( "Song loaded!" );

	return ERR_OK;
}

void NsmClient::copyPreferences( const char* name ) {
	
	auto pPref = m_pHydrogen->getPreferences();
	auto pHydrogen = m_pHydrogen;

	QFile preferences( H2Core::Filesystem::userConfigPath() );
	if ( !preferences.exists() ) {
		preferences.setFileName( H2Core::Filesystem::systemConfigPath() );
	}
	
	const QString sNewPreferencesPath = QString( "%1/%2" )
		.arg( name )
		.arg( QFileInfo( H2Core::Filesystem::userConfigPath() )
			  .fileName() );
	
	// Store the path in a session variable of the Preferences
	// singleton, which allows overwriting the default path used
	// throughout the application.
	H2Core::Filesystem::setPreferencesOverwritePath( sNewPreferencesPath );

	const QFileInfo newPreferencesFileInfo( sNewPreferencesPath );
	if ( newPreferencesFileInfo.exists() ){
		// If there's already a preference file present from a
		// previous session, we load it instead of overwriting it.
		auto pPref =
			m_pHydrogen->getCoreActionController()->loadPreferences( sNewPreferencesPath );
		if ( pPref != nullptr ) {
			m_pHydrogen->getCoreActionController()->setPreferences( pPref );

			NsmClient::printMessage( "Preferences loaded!" );
		}
		else {
			ERRORLOG( QString( "Loading the previous session's config from [%1] failed!" )
					  .arg( sNewPreferencesPath ) );
		}
	}
	else {
		if ( ! preferences.copy( sNewPreferencesPath ) ) {
			NsmClient::printError( QString( "Unable to copy preferences to [%1]" )
								   .arg( sNewPreferencesPath ) );
		} else {
			NsmClient::printMessage( QString( "Preferences copied to [%1]" )
									 .arg( sNewPreferencesPath ) );
			// The copied preferences file is already loaded.
		}
	}
}

void NsmClient::printError( const QString& msg ) {
	const bool bLogColor = __logger->getLogColors();

	if ( bLogColor ) {
		std::cerr << "[\033[30mHydrogen\033[0m]\033[31m ";
	} else {
		std::cerr << "[Hydrogen] ";
	}

	std::cerr << "Error: " << msg.toLocal8Bit().data();

	if ( bLogColor ) {
		std::cerr << "\033[0m";
	}

	std::cerr << std::endl;
}

void NsmClient::printMessage( const QString& msg ) {
	const bool bLogColor = __logger->getLogColors();

	if ( bLogColor ) {
		std::cerr << "[\033[30mHydrogen\033[0m]\033[32m ";
	} else {
		std::cerr << "[Hydrogen] ";
	}

	std::cerr << msg.toLocal8Bit().data();

	if ( bLogColor ) {
		std::cerr << "\033[0m";
	}

	std::cerr << std::endl;
}

int NsmClient::SaveCallback( char** outMsg, void* userData ) {
	// Static NSM callback: reach the owning Hydrogen via user_data (ADR 0015).
	auto pHydrogen = static_cast<H2Core::NsmClient*>( userData )->m_pHydrogen;
	// Discarding missing samples and their corresponding instrument layer is an
	// operation with information loss. This is only allowed to be performed
	// explicitly via the GUI.
	if ( ! pHydrogen->getCoreActionController()->saveSong( /* bKeepMissingSamples */ true ) ) {
		NsmClient::printError( "Unable to save Song!" );
		return ERR_GENERAL;
	}
	pHydrogen->requestPreferencesSave();

	NsmClient::printMessage( "Song and Preferences saved!" );

	return ERR_OK;
}

void* NsmClient::ProcessEvent(void* data) {
	nsm_client_t* pNsm = (nsm_client_t*) data;

	while( !NsmClient::bNsmShutdown && pNsm ){
		nsm_check_wait( pNsm, 1000 );
	}

	return nullptr;
}

void NsmClient::shutdown()
{
	NsmClient::bNsmShutdown = true;
}

void NsmClient::createInitialClient( const QString& sProcessName ) {
	/*
	 * Make first contact with NSM server.
	 */

	ASSERT_NO_EDITOR_MODE( m_pHydrogen );
	nsm_client_t* pNsm = nullptr;

	// Preferences in place before the session gets opened. In case
	// opening fails, they are restored (see below).
	const auto pPreferencesBeforeSession = m_pHydrogen->getPreferences();
	QByteArray byteArray = sProcessName.toLatin1();

	const char *nsm_url = getenv( "NSM_URL" );

	if ( nsm_url )
	{
		pNsm = nsm_new();
		
		// Store the nsm client in a private member variable for later
		// access.
		m_pNsm = pNsm;

		if ( pNsm )
		{
			nsm_set_open_callback( pNsm, NsmClient::OpenCallback, (void*) this );
			nsm_set_save_callback( pNsm, NsmClient::SaveCallback, (void*) this );

			if ( nsm_init( pNsm, nsm_url ) == 0 )
			{
				// Technically Hydrogen will be under session
				// management after the nsm_send_announce and
				// nsm_check_wait function are called. But since the
				// NsmClient::OpenCallback() will be called by the NSM server
				// immediately after receiving the announce and some
				// of the functions called thereafter do check whether
				// H2 is under session management, the variable will
				// be set here.
				m_bUnderSessionManagement = true;

				nsm_send_announce( pNsm, "Hydrogen", ":dirty:switch:", byteArray.data() );

				// The NSM thread serves this instance for its whole life, so a
				// single scope at entry routes its logging to that instance's
				// logger (ADR 0015, T1.6). ProcessEvent is a static C-callback
				// without instance access, so the instance logger is captured
				// at spawn and passed to the wrapper. The thread is detached
				// right away: it runs till process end and is never joined.
				try {
					m_NsmThread = std::thread(
						[]( nsm_client_t* pNsm, Logger* pLogger ) {
							Logger::Scope loggerScope( pLogger );
							NsmClient::ProcessEvent( pNsm );
						},
						pNsm, Logger::currentLogger() );
					m_NsmThread.detach();
				}
				catch ( const std::system_error& ) {
					___ERRORLOG("Error creating NSM thread\n	");
					m_bUnderSessionManagement = false;
					return;
				}	
				
				// Wait until the NsmClient::OpenCallback() did run
				// (asynchronously dispatched by the NSM server via
				// the event thread spawned above).
				//
				// The engine is initialized with an empty Song
				// right away, so checking for a Song being present -
				// as this loop used to do - succeeds immediately
				// and would let startup continue before the open
				// callback had a chance to run. The
				// #bOpenCallbackRan marker set on every exit path of
				// the callback (including the error ones) is the
				// only reliable "session handled" signal.
				const int nNumberOfChecks = 15;
				int nCheck = 0;

				while ( true ) {
					// The NsmClient::OpenCallback() did run but
					// failed to open the session. There is no point
					// in waiting any longer.
					if ( bSessionOpenFailed ) {
						break;
					}
					// The NsmClient::OpenCallback() did run and
					// completed without failing. The session Song
					// (or a newly initialized empty one) is in
					// place.
					if ( bOpenCallbackRan ) {
						break;
					}
					// Don't wait indefinitely.
					if ( nCheck >= nNumberOfChecks ) {
						break;
					}
					// Startup can not be continued without the
					// session Song and the user might wonder what
					// Hydrogen is currently waiting for.
					___INFOLOG( QString( "Waiting for the NSM server to open the session [%1/%2]" )
								.arg( nCheck + 1 ).arg( nNumberOfChecks ) );
					nCheck++;
					sleep( 1 );
				}

				if ( bOpenCallbackRan && ! bSessionOpenFailed ) {
					___INFOLOG( "NSM session loaded successfully" );
				}
				else {
					// Either the NsmClient::OpenCallback() failed to
					// open the session - it informed the NSM server
					// via an error reply - or it did not run within
					// the timeout of the loop above. In both cases
					// Hydrogen must not pretend to be under session
					// management anymore. The NSM client will be
					// torn down and Hydrogen continues as a regular
					// standalone instance. Since no session Song was
					// loaded, the MainForm will fall back to the
					// last used or an empty Song. A Song delivered
					// by a callback still running at this point will
					// be replaced by the MainForm as well.
					___ERRORLOG( "NSM session could not be opened. Tearing down session management." );

					// Stop the NSM event thread. Since it is
					// detached by design (see #m_NsmThread), it can
					// neither be joined nor waited upon. But an
					// NsmClient::OpenCallback() dispatched by the
					// last nsm_check_wait() call may still be
					// running and would re-apply session state
					// behind our back. Wait for it to finish before
					// reverting anything. No new one can start: the
					// polling loop exited and the NSM server
					// dispatches open requests through it only.
					shutdown();
					int nWait = 0;
					while ( bOpenCallbackActive && nWait < 100 ) {
						usleep( 100000 );
						nWait++;
					}
					if ( bOpenCallbackActive ) {
						___WARNINGLOG( "The NSM open callback did not finish within 10 seconds. Continuing the teardown anyway." );
					}
					// Freeing the NSM client is not an option
					// either: the detached event thread may still
					// be inside its final nsm_check_wait() call
					// polling it. It is leaked instead and runs
					// till the process ends - just like the event
					// thread itself.
					m_pNsm = nullptr;
					m_bUnderSessionManagement = false;

					// Revert the session specific state applied by
					// NsmClient::OpenCallback() before it failed.
					// Files and folders already created in the
					// session folder are intentionally not removed;
					// the NSM server aborts the failed session
					// anyway.
					H2Core::Filesystem::setPreferencesOverwritePath( "" );
					// Activate the previous Preferences again in case
					// NsmClient::copyPreferences() replaced them by
					// the ones of the session. This also reapplies
					// them to the audio engine (e.g. the metronome
					// volume) and restarts the drivers. The previous
					// instance is used instead of re-loading the
					// config from disk in order to not lose changes
					// which were not persisted, like command line
					// overrides. If the Preferences were not
					// replaced - e.g. because the callback never ran
					// - there is nothing to revert and the drivers
					// must not be restarted needlessly.
					if ( m_pHydrogen->getPreferences() !=
						 pPreferencesBeforeSession ) {
						m_pHydrogen->getCoreActionController()->setPreferences(
							pPreferencesBeforeSession );
					}
					setClientId( "" );
					setSessionFolderPath( "" );
					setIsNewSession( false );

					// Inform the user about the fallback to a
					// regular standalone instance. The event will be
					// handled by the MainForm as soon as the GUI is
					// up and running.
					m_pHydrogen->getEventQueue()->pushEvent(
						H2Core::Event::Type::Error,
						H2Core::Hydrogen::NSM_CANNOT_OPEN_SESSION );
				}

			} else {
				___ERRORLOG("failed, freeing NSM client");
				nsm_free( pNsm );
				pNsm = nullptr;
				m_pNsm = nullptr;

				// Inform the user Hydrogen will continue without
				// session management.
				m_pHydrogen->getEventQueue()->pushEvent(
					H2Core::Event::Type::Error,
					H2Core::Hydrogen::NSM_CANNOT_OPEN_SESSION );
			}
		}
	}
	else
	{
		___WARNINGLOG("No NSM URL available: no NSM management\n");
	}
}

void NsmClient::sendDirtyState( const bool bIsDirty ) {

	if ( m_pNsm != nullptr ) {
		if ( bIsDirty ) {
			nsm_send_is_dirty( m_pNsm );
		} else {
			nsm_send_is_clean( m_pNsm );
		}
	}
}

} // namespace H2Core

#endif /* H2CORE_HAVE_OSC */

