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

#ifndef H2C_NSM_CLIENT_H
#define H2C_NSM_CLIENT_H

// Pull in H2CORE_HAVE_OSC before the guard below so the class is defined
// regardless of include order (the guard relied on the includer defining it).
#include <core/config.h>

#if defined(H2CORE_HAVE_OSC) || _DOXYGEN_

#include <core/Object.h>
#include <atomic>
#include <cassert>
#include <thread>

#include "core/Nsm.h"

namespace H2Core {
	class Hydrogen;

/**
* @class NsmClient
*
* @brief Non session manager client implementation
*
* Non session management (NSM) is the name for both a standard/API
* allowing for a reproducible, multi-application session handling in
* Linux systems as well as for the actual application - the
* non-session-manager - implementing it.
*
* Hydrogen tries to be compliant with the standard, sends dirty flag to the NSM
* server to indicate unsaved changes, and is able to switch between different
* sessions without restarting the entire application. However, Hydrogen does use
* several files to store all options the user is able to customize and not all
* of them are stored inside the folder provided by the NSM server. Both the song
* and a custom copy of the preferences will be stored in the session folder.
*
* But the all samples of the sessions song's drumkit are not part of the session
* folder per default. However, the user is present an option in the main menu to
* store the current kit in the session folder. If one is encountered there, it
* will be loaded as a session kit.
*
* @author Sebastian Moors, Philipp Müller
*
*/
/** \ingroup docCore docAutomation*/
class NsmClient : public H2Core::Object<NsmClient>
{
	H2_OBJECT(NsmClient)
	public:
		/**
		 * Owning Hydrogen instance (ADR 0015). Per-instance: each Hydrogen owns
		 * its own NsmClient. The static NSM callbacks reach the engine through
		 * the NsmClient passed to them as liblo/NSM user_data.
		 */
		H2Core::Hydrogen* m_pHydrogen;
		/** Constructs an NsmClient owned by @a pHydrogen (ADR 0015). */
		NsmClient( H2Core::Hydrogen* pHydrogen );
		/** Destructor*/
		~NsmClient();
		/** Thread the NSM client will run in. Detached at spawn: it
		 * runs till process end and is never joined.*/
		std::thread m_NsmThread;

		/**
		 * Informs the NSM server whether the current H2Core::Song is
		 * modified or not.
		 *
		 * \param isDirty true, if the current H2Core::Song was
		 * modified, and false if it wasn't
		 */
		void sendDirtyState( const bool isDirty );
		/**
		 * Actual setup, initialization, and registration of the NSM
		 * client.
		 *
		 * It create a new NSM client, sets the callback functions
		 * nsm_open_cb() and nsm_save_cb(), and registers the newly
		 * created client with the NSM server. It also indicates that
		 * Hydrogen does support the two NSM options "dirty" and
		 * "switch", allowing the server to notice whenever there are
		 * unsaved changes and to switch between Songs without
		 * restarting the whole application.
		 *
	 * This function will performs action if a NSM server is
	 * already running. This will be indicated by a set
	 * environmental variable called "NSM_URL". However, this is
	 * condition is not sufficient and only after receiving a
	 * certain response - handled by the NSM API inside the
	 * nsm_free() function - to the announce message sent by
	 * Hydrogen, the client can truly be considered under session
	 * management. This particular state will be indicated by
	 * setting #m_bUnderSessionManagement to true.
	 *
	 * If NsmClient::OpenCallback() fails to open the session or does
	 * not run within 15 seconds, the NSM client will be torn down
	 * again, #m_bUnderSessionManagement reset to false, and Hydrogen
	 * continues as a regular standalone instance. In this case - as
	 * well as when the registration with the NSM server failed in
	 * the first place - an #H2Core::Event::Type::Error with
	 * #H2Core::Hydrogen::NSM_CANNOT_OPEN_SESSION is queued in the
	 * H2Core::EventQueue and the GUI will present a corresponding
	 * status message.
	 */
	void createInitialClient( const QString& sProcessName );

		/** Causes the NSM client to not process events anymore.
		 *
		 * Sets #bNsmShutdown to true.*/
		void shutdown();

	/** Custom function to print a colored error message.
	 *
	 * Since the OpenCallback() and SaveCallback() functions will be
	 * invoked by the NSM server and not by Hydrogen itself, we can
	 * not use our usual log macros in there.
	 *
	 * \param msg String to print to std::cerr.
	 */
	static void printError( const QString& msg );
	/** Custom function to print a colored message.
	 *
	 * Since the OpenCallback() and SaveCallback() functions will be
	 * invoked by the NSM server and not by Hydrogen itself, we can
	 * not use our usual log macros in there.
	 *
	 * \param msg String to print to std::cout.
	 */
	static void printMessage( const QString& msg );

	/** \return m_bUnderSessionManagement*/
	bool getUnderSessionManagement() const;

	const QString& getSessionFolderPath() const;
	void setSessionFolderPath( const QString& sPath );

	bool getIsNewSession() const;
	void setIsNewSession( bool bNew );

		const QString& getClientId() const;
		void setClientId( const QString& sId );

	private:
	
		/**
		 * Stores the current instance of the NSM client.
		 */
		nsm_client_t* m_pNsm;
	
		/**
		 * To determine whether Hydrogen is under NON session management,
		 * it is not sufficient to check whether the NSM_URL environmental
		 * variable is set but also whether the NSM server did respond
		 * to the announce message appropriately. Therefore,
		 * createInitialClient() has to be called first.
		 */
		bool m_bUnderSessionManagement;

		/** Folder all the content of the current session will be
		 * stored in.
		 *
		 * Set at the beginning of each session in
		 * NsmClient::OpenCallback().
		 */
		QString m_sSessionFolderPath;

	/**
	 * Indicates whether a song file was already found in the session
	 * folder and successfully loaded or the session was initialized
	 * with an empty song.
	 */
	bool m_bIsNewSession;

		QString m_sClientId;
	
	/**
	 * Callback function for the NSM server to tell Hydrogen to open a
	 * H2Core::Song.
	 *
	 * It also handles the switching between sessions by loading the
	 * H2Core::Song, the H2Core::Preferences, and the H2Core::Drumkit
	 * of the new session without the need to restart the whole
	 * application.
	 *
	 * It is important to know that the
	 * core part of H2Core::Hydrogen is already initialized when this
	 * function is called, but the GUI isn't.
	 *
	 * All files will be stored in a folder created by this function and named
	 * according to @a name.
	 *
	 * \param name Unique name corresponding to the current session. A
	 *   folder using this particular \a name will be created, which will
	 *   contain the H2Core::Song - using \a name appended by ".h2song" as
	 *   file name -, the local H2Core::Preferences, and - optionally - one or
	 *   many H2Core::Drumkit.
	 * \param displayName Name the application will be presented with by
	 *   the NSM server. It is determined in
	 *   NsmClient::createInitialClient() and set to "Hydrogen".
	 * \param clientID Unique prefix also present in \a name, "nJKUV". It
	 *   will be stored in H2Core::Preferences::m_sNsmClientId to provide it
	 *   as a suffix when creating a JACK client in
	 *   H2Core::JackDriver::init().
	 * \param outMsg Unused argument. Kept for API compatibility.
	 * \param userData Unused argument. Kept for API compatibility.
	 *
	 * On every error path #bSessionOpenFailed will be set to true in
	 * order to inform NsmClient::createInitialClient() that the
	 * session could not be opened.
	 *
	 *  \return 
	 * - ERR_OK (0): indicating that everything worked fine.
	 * - ERR_LAUNCH_FAILED (-4): If no \a clientID provided, the H2Core::Song
	 *   corresponding to the file path of a concatenation of \a name and
	 *   ".h2song" could not be loaded, or the Action could not be provided
	 *   to MidiActionManager::handleAction().
	 * - ERR_NOT_NOW (-8): If the H2Core::Preferences instance was
	 *   not initialized.
	 *
	 * \see copyPreferences()
	 * \see linkDrumkit()
	 */
	static int OpenCallback( const char* name, const char* displayName,
							 const char* clientID, char** outMsg,
							 void* userData );
							   
	/**
	 * Callback function for the NSM server to tell Hydrogen to save the
	 * current session.
	 *
	 * \param outMsg Unused argument. Kept for API compatibility.
	 * \param userData Unused argument. Kept for API compatibility.
	 *
	 *  \return 0 - actually ERR_OK defined in the NSM API - indicating
	 *  that everything worked fine.
	 */
	static int SaveCallback( char** outMsg, void* userData );
	
	/**
	 * Event handling function of the NSM client.
	 *
	 * The event handling can be deactivated by calling
	 * NsmClient::shutdown() which is setting #bNsmShutdown to true.
	 *
	 * \param data NSM client created in NsmClient::createInitialClient().
	 */
	static void* ProcessEvent( void* data );
	
	/**
	 * Part of OpenCallback() responsible for copying the current user-level
	 * preference file or loading an existing one.
	 *
	 * \param name Absolute path to the session folder.
	 */
	void copyPreferences( const char* name );
	
	/** Indicates whether the NsmClient::NsmProcessEvent() function
	 * should continue processing events.
	 *
	 * Set to true in NsmClient::shutdown(). Since it is written by
	 * the main thread but read by the NSM event one (see
	 * #m_NsmThread), it is atomic.
	 */
	static std::atomic<bool> bNsmShutdown;

	/** Indicates whether NsmClient::OpenCallback() failed to open
	 * the session.
	 *
	 * It is set on every error path of the callback and consumed by
	 * createInitialClient() during startup in order to tear down the
	 * NSM client and to continue as a regular standalone instance
	 * instead. Since the callback runs in a separate thread (see
	 * #m_NsmThread), it is atomic.
	 *
	 * It is never reset as the initial session open happens only
	 * once per process.
	 */
	static std::atomic<bool> bSessionOpenFailed;

	/** Indicates whether NsmClient::OpenCallback() is currently
	 * executing.
	 *
	 * Since the NSM event thread is detached and can not be joined
	 * (see #m_NsmThread), NsmClient::createInitialClient() uses
	 * this marker to wait for an in-flight OpenCallback() to finish
	 * before reverting the session state during the NSM client
	 * teardown. It is held for the whole duration of the callback by
	 * #OpenCallbackInFlight.
	 */
	static std::atomic<bool> bOpenCallbackActive;

	/** Indicates whether NsmClient::OpenCallback() did already run
	 * (and completed).
	 *
	 * NsmClient::createInitialClient() waits on this marker during
	 * startup instead of checking for a H2Core::Song being present:
	 * the engine is initialized with an empty Song right away, so a
	 * null check can not serve as the "session delivered" sentinel.
	 * It is set by #OpenCallbackInFlight when the callback finishes -
	 * on every exit path, including the error ones.
	 *
	 * Since the callback runs in a separate thread (see
	 * #m_NsmThread), it is atomic.
	 *
	 * It is never reset as the initial session open happens only
	 * once per process.
	 */
	static std::atomic<bool> bOpenCallbackRan;

	/** RAII helper keeping #bOpenCallbackActive set for the whole
	 * duration of NsmClient::OpenCallback() and marking the callback
	 * as having run (#bOpenCallbackRan) once it finished - on every
	 * exit path. */
	struct OpenCallbackInFlight {
		OpenCallbackInFlight() { bOpenCallbackActive = true; }
		~OpenCallbackInFlight() {
			bOpenCallbackActive = false;
			bOpenCallbackRan = true;
		}
	};
};

} // namespace H2Core

inline bool H2Core::NsmClient::getUnderSessionManagement() const {
	return m_bUnderSessionManagement;
}

inline const QString& H2Core::NsmClient::getSessionFolderPath() const {
	return m_sSessionFolderPath;
}
inline void H2Core::NsmClient::setSessionFolderPath( const QString& sPath ) {
	m_sSessionFolderPath = sPath;
}

inline bool H2Core::NsmClient::getIsNewSession() const {
	return m_bIsNewSession;
}
inline void H2Core::NsmClient::setIsNewSession( bool bNew ) {
	m_bIsNewSession = bNew;
}
inline const QString& H2Core::NsmClient::getClientId() const {
	return m_sClientId;
}
inline void H2Core::NsmClient::setClientId( const QString& sId ) {
	m_sClientId = sId;
}
#endif /* H2CORE_HAVE_OSC */

#endif // H2C_NSM_CLIENT_H
