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

#include "GuiSession.h"

#include <core/Basics/Song.h>
#include <core/CoreActionController.h>
#include <core/Helpers/Filesystem.h>
#include <core/Hydrogen.h>
#include <core/IPC/EditorSession.h>
#include <core/Logger.h>
#ifdef H2CORE_HAVE_OSC
#include <core/NsmClient.h>
#endif
#include <core/Preferences/Preferences.h>
#include <core/Preferences/Shortcuts.h>
#include <core/Preferences/Theme.h>
#include <core/SoundLibrary/SoundLibraryDatabase.h>

#include "FontUtils.h"
#include "HydrogenApp.h"
#include "MainForm.h"
#include "MainToolBar/MainToolBar.h"
#include "ShortcutHandler.h"
#include "Skin.h"

#include <QApplication>
#include <QIcon>
#include <QKeySequence>

namespace {
void setApplicationIcon( QApplication* pApp )
{
	QIcon icon;
	icon.addFile( Skin::getImagePath() + "/icon16.png", QSize( 16, 16 ) );
	icon.addFile( Skin::getImagePath() + "/icon24.png", QSize( 24, 24 ) );
	icon.addFile( Skin::getImagePath() + "/icon32.png", QSize( 32, 32 ) );
	icon.addFile( Skin::getImagePath() + "/icon48.png", QSize( 48, 48 ) );
	icon.addFile( Skin::getImagePath() + "/icon64.png", QSize( 64, 64 ) );
	pApp->setWindowIcon( icon );
}
}  // namespace

void GuiSession::setUpApplication(
	QApplication* pApp,
	const std::shared_ptr<H2Core::Preferences>& pPref
)
{
	// Font families from the config file are untrusted input. They are
	// sanitized once here — after the QApplication exists (font database
	// queries require it) and before the first font is used.
	FontUtils::sanitizeFontTheme( pPref->getThemeWritable()->m_pFont );

	const QString sFamily = pPref->getFontTheme()->m_sApplicationFontFamily;
	pApp->setFont( QFont( sFamily, 10 ) );

	const QString sStyle = pPref->getInterfaceTheme()->m_sQTStyle;
	if ( !sStyle.isEmpty() ) {
		pApp->setStyle( sStyle );
	}

	Skin::setPalette( pApp );
	setApplicationIcon( pApp );

	// The Undo/Redo defaults are platform-dependent
	// (QKeySequence::keyBindings() requires a QGuiApplication) and are
	// therefore injected from the GUI side.
	if ( pPref->getShortcuts()->requiresDefaults() ) {
		pPref->getShortcuts()->createDefaultShortcuts(
			ShortcutHandler::fromQKeySequence(
				QKeySequence( QKeySequence::StandardKey::Undo )
			),
			ShortcutHandler::fromQKeySequence(
				QKeySequence( QKeySequence::StandardKey::Redo )
			)
		);
	}
}

GuiSession::GuiSession(
	QApplication* pApp,
	std::shared_ptr<H2Core::Preferences> pPref,
	Options options
)
	: m_pApp( pApp ),
	  m_pPref( std::move( pPref ) ),
	  m_options( std::move( options ) ),
	  m_bStarted( false ),
	  m_pHydrogen( nullptr ),
	  m_pMainForm( nullptr )
{
}

GuiSession::~GuiSession()
{
	stop();
}

GuiSession::StartResult GuiSession::start()
{
	assert( !m_bStarted );
	m_bStarted = true;

	// Connect-to-headless-engine mode (ADR 0016/0018/0032): the GUI connects
	// to a headless engine at this IPC endpoint instead of creating its own
	// authoritative engine + audio driver. No local driver, no NSM (the
	// headless engine owns the session).
	const bool bConnectViaIpc = !m_options.sConnectViaIpcEndpoint.isEmpty();

	if ( bConnectViaIpc ) {
		// Local headless mirror: clocked but output-less (Null) driver
		// (ADR 0031) — it rolls the mirror's own transport for a smooth
		// playhead while the headless engine we connect to owns audio. No
		// MIDI, no OSC.
		//
		// The mirror GUI only owns the GUI rows of the shared config; the
		// authoritative headless engine owns the core rows (ADR 0022/0023).
		m_pPref->setFieldOwnership(
			H2Core::Preferences::FieldOwnership::GuiOwned
		);
		H2Core::EditorSession::configureMirrorPreferences( m_pPref );
		m_pHydrogen = H2Core::Hydrogen::create_instance(
			m_options.nOscPort, m_pPref, H2Core::ProcessMode::Editor
		);
		auto pEditorSession = H2Core::EditorSession::connect(
			m_options.sConnectViaIpcEndpoint, m_pHydrogen
		);
		if ( pEditorSession == nullptr ) {
			___ERRORLOG( QString(
							 "Unable to connect to headless engine "
							 "endpoint [%1]. Aborting..."
			)
							 .arg( m_options.sConnectViaIpcEndpoint ) );
			// Stops the engine (joins any driver threads) before the caller
			// tears down the QApplication and the Logger those threads log
			// through.
			delete m_pHydrogen;
			m_pHydrogen = nullptr;
			m_pPref = nullptr;
			return StartResult::IpcConnectionFailed;
		}
		HydrogenApp::setEditorBootstrap(
			m_pHydrogen, std::move( pEditorSession ), m_pPref
		);
	}
	else {
		// Standalone owns everything (ADR 0022/0023). The GUI process never
		// runs in-DAW (its UI is out-of-process), so a leftover `Plugin`
		// audio driver in the config must not mask the override rows here -
		// that would make the stuck value unrepairable.
		m_pPref->setFieldOwnership( H2Core::Preferences::FieldOwnership::All );
		m_pHydrogen = H2Core::Hydrogen::create_instance(
			m_options.nOscPort, m_pPref, H2Core::ProcessMode::Full
		);
		HydrogenApp::setBootstrap( m_pHydrogen, m_pPref );

#ifdef H2CORE_HAVE_OSC
		auto pNsmClient = m_pHydrogen->getNsmClient();
		if ( pNsmClient != nullptr ) {
			pNsmClient->createInitialClient( m_options.sProcessName );
		}
#endif

		// If the NSM_URL variable is present, Hydrogen will not initialize
		// the audio driver and leaves this to the callback function
		// nsm_open_cb of the NSM client (which will be called by now).
		// However, the presence of the environmental variable does not
		// guarantee for a session management and if no audio driver is
		// initialized yet, we will do it here.
		if ( m_pHydrogen->getAudioDriver() == nullptr ) {
			// Starting drivers can take some time, so show the wait cursor
			// to let the user know that, yes, we're definitely busy.
			QApplication::setOverrideCursor( Qt::WaitCursor );
			m_pHydrogen->restartAudioDriver();
			QApplication::restoreOverrideCursor();
		}
	}

	m_pMainForm = new MainForm(
		m_pApp, m_options.sSongFileName, m_options.sPlaylistFileName
	);
	auto pHydrogenApp = HydrogenApp::get_instance();
	m_pMainForm->show();
	// Update visibility button states.
	pHydrogenApp->getMainToolBar()->updateActions();

	if ( m_options.onMainFormShown ) {
		m_options.onMainFormShown( m_pMainForm );
	}

	// Tell the core that the GUI is now fully loaded and ready.
	m_pHydrogen->setFullyOperational( true );

	// In IPC mode the song/playlist were not loaded from disk. Pull the full
	// engine state from the headless engine so the mirror is in sync before
	// the GUI is shown.
	if ( bConnectViaIpc ) {
		pHydrogenApp->syncViaIpc();
	}

	loadDrumkit();

	if ( m_options.onGuiReady ) {
		m_options.onGuiReady( m_pMainForm );
	}

	resetSongModified();

	// The Preferences can be replaced while Hydrogen is running (e.g. when
	// cancelling the PreferencesDialog). Holding on to the initial instance
	// would keep it alive needlessly.
	m_pPref = nullptr;

	return StartResult::Ok;
}

void GuiSession::loadDrumkit()
{
	// The drumkit must be applied _after_ the GUI is fully set up. We rely
	// on our core events to reflect changes during loading and those have
	// to be fully wired.
	if ( m_options.sDrumkitToLoad.isEmpty() ) {
		return;
	}
	if ( !m_options.sConnectViaIpcEndpoint.isEmpty() ) {
		___WARNINGLOG(
			"A drumkit can not be provided when connecting via IPC!"
		);
		return;
	}

	auto pDB = m_pHydrogen->getSoundLibraryDatabase();
	auto pDrumkit = pDB->getDrumkit( pDB->findArtifact(
		H2Core::Filesystem::Artifact::DrumkitExtracted,
		H2Core::Filesystem::Context::User, m_options.sDrumkitToLoad, true
	) );
	if ( pDrumkit != nullptr ) {
		m_pHydrogen->getCoreActionController()->setDrumkit( pDrumkit );
	}
	else {
		___ERRORLOG( QString( "Unable to retrieve drumkit called [%1]" )
						 .arg( m_options.sDrumkitToLoad ) );
	}
}

void GuiSession::resetSongModified()
{
	// All GUI setup is complete, any spurious widget-driven flagging of song
	// modified state will be complete, so clear the modification flag. This
	// does not apply in case we are restoring unsaved changes applied to an
	// empty song during the previous session.
	//
	// In the editor split this reset is skipped entirely: the flag pulled
	// with the song is authoritative (the engine re-marks a new NSM
	// session's fresh song in its open callback), and a local reset would
	// clobber it — the GUI title would say clean while the engine's
	// NsmClient reports dirty. Spurious widget-driven flagging never
	// survives the song pull, and post-sync flips forward through
	// IEngineAccess.
	if ( !m_options.sConnectViaIpcEndpoint.isEmpty() ||
		 m_pHydrogen->getSong()->getPath() ==
			 H2Core::Filesystem::emptyPath(
				 H2Core::Filesystem::Artifact::Song
			 ) ) {
		return;
	}

#ifdef H2CORE_HAVE_OSC
	// Mark empty song created in a new NSM session modified in order to
	// emphasis that an initial song save is required to generate the song
	// file and link the associated drumkit in the session folder. The
	// engine's NSM open callback re-marks the fresh song as well
	// (NsmClient.cpp); this standalone-only branch is the belt to those
	// braces.
	auto pNsmClient = m_pHydrogen->getNsmClient();
	if ( pNsmClient != nullptr && pNsmClient->getIsNewSession() ) {
		pNsmClient->sendDirtyState( true );
		m_pHydrogen->setSongModified( true );
	}
	else {
		if ( pNsmClient != nullptr ) {
			pNsmClient->sendDirtyState( false );
		}
		m_pHydrogen->setSongModified( false );
	}
#else
	m_pHydrogen->setSongModified( false );
#endif
}

void GuiSession::stop()
{
	if ( m_pMainForm == nullptr ) {
		return;
	}
	// Hydrogen (deleted via ~HydrogenApp) owns its EventQueue and frees it
	// in ~Hydrogen (ADR 0015).
	delete m_pMainForm;
	m_pMainForm = nullptr;
	m_pHydrogen = nullptr;
}
