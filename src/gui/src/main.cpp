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
#include <core/Basics/Drumkit.h>
#include <core/Basics/Playlist.h>
#include <core/config.h>
#include <core/EventQueue.h>
#include <core/Globals.h>
#include <core/H2Exception.h>
#include <core/Helpers/Filesystem.h>
#include <core/Helpers/Translations.h>
#include <core/Hydrogen.h>
#include <core/Logger.h>
#include <core/Preferences/Preferences.h>
#include <core/Preferences/Theme.h>
#include <core/Version.h>

#include "GuiSession.h"
#include "HydrogenApp.h"
#include "MainForm.h"
#include "Parser.h"
#include "Reporter.h"
#include "ShotList.h"
#include "Skin.h"
#include "SplashScreen.h"
#include "SplashStartupVerifier.h"
#include "StartupTestModes.h"

#ifdef HAVE_EXECINFO_H
  #include <execinfo.h>
#endif
#include <getopt.h>
#include <iostream>
#include <map>
#include <memory>
#include <set>
#include <signal.h>
#ifdef WIN32
  #include <stdio.h>
  #include <windows.h>
#endif

#include <QLibraryInfo>
#include <QProcess>
#include <QSslSocket>
#include <QThread>
#include <QWindow>
#ifndef H2CORE_HAVE_QT6
  #include <QTextCodec>
#endif
#include <QtGui>
#include <QtWidgets>

namespace H2Core {
	void init_gui_object_map();
};

// Handle a fatal signal, allowing the logger to complete any outstanding messages before re-raising the
// signal to allow normal termination.
static void handleFatalSignal( int nSignal )
{
	// First disable signal handler to allow normal termination
	signal( nSignal, SIG_DFL );

	// Report current context to the crash reporter
	Reporter::report();

	___ERRORLOG( QString( "Fatal signal %1" ).arg( nSignal ) );

#ifdef HAVE_EXECINFO_H
	// Print out stack backtrace if we can
	const int nMaxFrames = 128;
	void *frames[ nMaxFrames ];
	int nFrames = backtrace( frames, nMaxFrames );
	char **symbols = backtrace_symbols( frames, nFrames );
	for ( int i = 0; i < nFrames; i++ ) {
		___ERRORLOG( QString("%1").arg( symbols[i] ) );
	}
#endif

	// Allow logger to complete
	H2Core::Logger* pLogger = H2Core::Logger::get_instance();
	if ( pLogger ) {
		delete pLogger;
	}

	raise( nSignal );
}

static int setup_unix_signal_handlers()
{
#ifndef WIN32
	struct sigaction usr1;

	usr1.sa_handler = MainForm::usr1SignalHandler;
	sigemptyset(&usr1.sa_mask);
	usr1.sa_flags = 0;
	usr1.sa_flags |= SA_RESTART;

	if (sigaction(SIGUSR1, &usr1, nullptr) > 0) {
		return 1;
	}

#endif

	for ( int nSignal : { SIGSEGV, SIGILL, SIGFPE, SIGABRT,
#ifndef WIN32
						 SIGBUS, SIGTRAP
#endif
		} ) {
		signal( nSignal, handleFatalSignal );
	}

	return 0;
}

// QApplication class.
class H2QApplication : public QApplication {

	QString m_sInitialFileOpen;
	QWidget *m_pMainForm;

public:
	H2QApplication( int &argc, char **argv )
		: QApplication(argc, argv) {
		m_pMainForm = nullptr;
	}

	bool event( QEvent *e ) override
	{
		if ( e->type() == QEvent::FileOpen ) {
			QFileOpenEvent *fe = dynamic_cast<QFileOpenEvent*>( e );
			assert( fe != nullptr );

			if ( m_pMainForm ) {
				// Forward to MainForm if it's initialised and ready to handle a FileOpenEvent.
				QApplication::sendEvent( m_pMainForm, e );
			} else  {
				// Keep requested file until ready
				m_sInitialFileOpen = fe->file();
			}
			return true;
		}
		return QApplication::event( e );
	}

	// Set the MainForm pointer and forward any requested open event.
	void setMainForm( QWidget *pMainForm )
	{
		m_pMainForm = pMainForm;
		if ( !m_sInitialFileOpen.isEmpty() ) {
			QFileOpenEvent ev( m_sInitialFileOpen );
			QApplication::sendEvent( m_pMainForm, &ev );

		}
	}
};




int main(int argc, char *argv[])
{

#ifdef WIN32
	// In case Hydrogen was started using a CLI attach its output to
	// the latter. 
	if ( AttachConsole(ATTACH_PARENT_PROCESS)) {
		// Only rebind the standard channels when they are no capture
		// channel of the calling process: redirecting a pipe (e.g. the
		// QProcess-based unit tests reading our output) or a file
		// redirection to the attached console would leave the caller
		// with an empty capture.
		const DWORD stdoutType =
			GetFileType( GetStdHandle( STD_OUTPUT_HANDLE ) );
		if ( stdoutType != FILE_TYPE_PIPE &&
			 stdoutType != FILE_TYPE_DISK ) {
			freopen("CONOUT$", "w", stdout);
		}
		const DWORD stderrType =
			GetFileType( GetStdHandle( STD_ERROR_HANDLE ) );
		if ( stderrType != FILE_TYPE_PIPE &&
			 stderrType != FILE_TYPE_DISK ) {
			freopen("CONOUT$", "w", stderr);
		}
		const DWORD stdinType =
			GetFileType( GetStdHandle( STD_INPUT_HANDLE ) );
		if ( stdinType != FILE_TYPE_PIPE &&
			 stdinType != FILE_TYPE_DISK ) {
			freopen("CONIN$", "w", stdin);
		}
	}
#endif
	Reporter::spawn( argc, argv );

	// The event loop's exit code is the verdict channel for the
	// out-of-process verification modes (e.g. --verify-plugin-transport-
	// gating, ADR 0026), which signal a mismatch via
	// QCoreApplication::exit(1). Regular shutdowns go through quit() (=
	// exit(0)), so propagating the result does not change standalone
	// behavior.
	int nExecResult = 0;
	try {
#ifndef H2CORE_HAVE_QT6
  #if QT_VERSION >= QT_VERSION_CHECK(5, 6, 0)
		QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
		QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
  #endif
#endif
		// Create bootstrap QApplication to get H2 Core set up with correct Filesystem paths before starting GUI application.
		QCoreApplication *pBootStrApp = new QCoreApplication( argc, argv );
		pBootStrApp->setApplicationName( "hydrogen" );

		Parser parser;
		if ( ! parser.parse( argc, argv ) ) {
			std::cerr << "Error: Unable to parse CLI arguments. Abort..."
					  << std::endl;
			exit( 1 );
		}

		QString sSongFileName;
		if ( ! parser.getConnectViaIpcEndpoint().isEmpty() &&
			 ! parser.getSongFileName().isEmpty() ) {
			___WARNINGLOG( "A song can not be provided when connecting via IPC!" );
		}
		else {
			sSongFileName = parser.getSongFileName();
		}

		QString sPlaylistFileName;
		if ( ! parser.getConnectViaIpcEndpoint().isEmpty() &&
			 ! parser.getPlaylistFileName().isEmpty() ) {
			___WARNINGLOG( "A playlist can not be provided when connecting via IPC!" );
		}
		else {
			sPlaylistFileName = parser.getPlaylistFileName();
		}

		std::cout << H2Core::getAboutText().toStdString();
		
		setup_unix_signal_handlers();
		QString sInitialisingCrashContext( "Initialising Hydrogen" );
		H2Core::Logger::setCrashContext( &sInitialisingCrashContext );

		// Man your battle stations... this is not a drill.
		H2Core::Logger::Options logOptions =
			H2Core::Logger::Option::UseStdout;
		if ( parser.getLogTimestamps() ) {
			logOptions |= H2Core::Logger::Option::Timestamps;
		}
		if ( parser.getLogColors() ) {
			logOptions |= H2Core::Logger::Option::Colors;
		}
		auto pLogger = H2Core::Logger::bootstrap(
			parser.getLogLevel(), parser.getLogFile(), logOptions );
		H2Core::Base::bootstrap(
			pLogger, pLogger->should_log( H2Core::Logger::Debug ) );

		H2Core::Filesystem::bootstrap(
			pLogger, parser.getSysDataPath(), parser.getUsrDataPath(),
			parser.getConfigFilePath(), parser.getLogFile() );
		auto pPref = H2Core::Preferences::create_instance();
		// The GUI touches Preferences during early startup (e.g. Skin::setPalette)
		// before the engine exists; inject the bootstrap handle so the static
		// HydrogenApp accessors resolve to it (ADR 0015/0016).
		HydrogenApp::setBootstrap( nullptr, pPref );
		// See below for H2Core::Hydrogen.

		___INFOLOG( QString("Using QT version ") + QString( qVersion() ) );
#ifdef H2CORE_HAVE_QT6
		const QString sEncoding = QLocale::system().name();
#else
		const QString sEncoding = QTextCodec::codecForLocale()->name();
#endif
		___INFOLOG( QString( "System encoding: [%1]" ).arg( sEncoding ) );
		___INFOLOG( "Using data path: " + H2Core::Filesystem::systemDataPath() );

		// pPref obtained above from create_instance().

#if QT_VERSION >= QT_VERSION_CHECK( 5, 14, 0)
		/* Apply user-specified rounding policy. This is mostly to handle non-integral factors on Windows. */
		Qt::HighDpiScaleFactorRoundingPolicy policy;

		switch ( pPref->getInterfaceTheme()->m_uiScalingPolicy ) {
		case H2Core::InterfaceTheme::ScalingPolicy::Smaller:
			policy = Qt::HighDpiScaleFactorRoundingPolicy::RoundPreferFloor;
			break;
		case H2Core::InterfaceTheme::ScalingPolicy::System:
			policy = Qt::HighDpiScaleFactorRoundingPolicy::PassThrough;
			break;
		case H2Core::InterfaceTheme::ScalingPolicy::Larger:
			policy = Qt::HighDpiScaleFactorRoundingPolicy::Ceil;
			break;
		}
		QGuiApplication::setHighDpiScaleFactorRoundingPolicy( policy );
#endif

		// Force layout
		if ( ! parser.getUiLayout().isEmpty() ) {
			if ( parser.getUiLayout() == "tabbed" ) {
				pPref->getThemeWritable()->m_pInterface->m_layout =
					H2Core::InterfaceTheme::Layout::Tabbed;
			} else {
				pPref->getThemeWritable()->m_pInterface->m_layout =
					H2Core::InterfaceTheme::Layout::SinglePane;
			}
		}

		if( ! parser.getInstallDrumkitPath().isEmpty() ){
			if ( ! H2Core::Drumkit::install( parser.getInstallDrumkitPath() ) ) {
				___ERRORLOG( QString( "Unable to install drumkit [%1]" )
							 .arg( parser.getInstallDrumkitPath() ) );
				exit( 1  );
			}
			exit( 0 );
		}

		if ( ! parser.getAudioDriver().isEmpty() ) {
			if ( ! parser.getConnectViaIpcEndpoint().isEmpty() ) {
				___WARNINGLOG( "An audio driver can not be specific in when connecting via IPC!" );
			}
			else {
				pPref->m_audioDriver = H2Core::Preferences::parseAudioDriver(
					parser.getAudioDriver()
				);
			}
		}

		delete pBootStrApp;
		H2QApplication* pQApp = new H2QApplication( argc, argv );
		pQApp->setApplicationName( "Hydrogen" );
		pQApp->setApplicationVersion( QString::fromStdString( H2Core::get_version() ) );
		pQApp->setDesktopFileName( "org.hydrogenmusic.Hydrogen" );

		// Process any pending events before showing splash screen. This allows macOS to show previous-crash
		// warning dialogs before they are covered by the splash screen.
		pQApp->processEvents();

		QTranslator qttor( nullptr );
		QTranslator tor( nullptr );
		QLocale locale = QLocale::system();
		if ( locale != QLocale::c() ) {
			QStringList languages;
			QString sPreferredLanguage = pPref->getPreferredLanguage();
			if ( !sPreferredLanguage.isNull() ) {
				languages << sPreferredLanguage;
			}
			languages << locale.uiLanguages();
			if ( H2Core::Translations::loadTranslation( languages, qttor, QString( "qt" ),
#ifdef H2CORE_HAVE_QT6
														QLibraryInfo::path(QLibraryInfo::TranslationsPath) ) ) {
#else
														QLibraryInfo::location(QLibraryInfo::TranslationsPath) ) ) {
#endif
				pQApp->installTranslator( &qttor );
			} else {
				___INFOLOG( QString("Warning: No Qt translation for locale %1 found.").arg(locale.name()));
			}
			
			QString sTranslationPath = H2Core::Filesystem::systemInternationalizationDir();
			QString sTranslationFile( "hydrogen" );
			bool bTransOk = H2Core::Translations::loadTranslation( languages, tor, sTranslationFile, sTranslationPath );
			if (bTransOk) {
				___INFOLOG( "Using locale: " + sTranslationPath );
			} else {
				___INFOLOG( "Warning: no locale found: " + sTranslationPath );
			}
			if (tor.isEmpty()) {
				___INFOLOG( "Warning: error loading locale: " + sTranslationPath );
			}
		}
		pQApp->installTranslator( &tor );

		// Must be done after creating the QApplication instance and
		// setting its locale.
		GuiSession::setUpApplication( pQApp, pPref );

		if ( ! pPref->getLoadingSuccessful() ) {
			QMessageBox::critical(
				nullptr, "Hydrogen",
				QString( QT_TRANSLATE_NOOP(
					"Startup",
					"No [hydrogen.conf] file found. Hydrogen was not installed "
					"properly. Aborting..."
				) )
			);

			// Neither the Preferences on system level nor the ones at
			// user level could be loaded successfully. Hydrogen was
			// most probably not installed properly. Abort.
			delete pQApp;

			___ERRORLOG( "No preferences file found. Aborting..." );
			delete H2Core::Logger::get_instance();

			exit( 1 );
		}

#ifdef H2CORE_HAVE_APPIMAGE
		// Within an AppImage we provide our own version of Qt. But we
		// also have to ensure to provide an OpenSSL shared object
		// compatible with that particular version. As shipping
		// `libssl.so` and `libcrypto.so` is discouraged and
		// blacklisted by `linuxdeploy-qt`, we manually put them in
		// the application folder. This way Qt tries to load the
		// system's libraries first and only falls back to the ones we
		// provide in case it couldn't find it.
		//
		// With the following logs we can determine if a fallback did
		// happen.
		
		QString sCurrentDir = QDir::currentPath();
		QDir::setCurrent( QCoreApplication::applicationDirPath() );
		QProcess process;
		process.start( "openssl", QStringList( "version" ));
		process.waitForFinished(-1);
		QString sStdout = process.readAllStandardOutput();
		___INFOLOG( QString( "current: %1, application: %2" ).arg( sCurrentDir )
					.arg( QCoreApplication::applicationDirPath() ) );
		___INFOLOG( QString( "OpenSSL supported: [%1], version OS: [%2], Qt runtime: [%3], Qt build: [%4]" )
					.arg( QSslSocket::supportsSsl() )
					.arg( sStdout.trimmed() )
					.arg( QSslSocket::sslLibraryVersionString() )
					.arg( QSslSocket::sslLibraryBuildVersionString() ) );
		QDir::setCurrent( sCurrentDir );
#endif

		SplashScreen *pSplash = new SplashScreen();
#ifdef H2CORE_HAVE_OSC
		// Check for being under session management without the
		// NsmClient class available yet.
		if ( parser.getNoSplashScreen() ||  getenv( "NSM_URL" ) ) {
			pSplash->hide();
		}
		else {
			pSplash->show();
		}
#else
		pSplash->show();
#endif

		// Hidden test mode (SplashStartup CTest): arm the sentinel
		// before the splash exposure pump below. It fires on the next
		// event pass, so its delivery proves events were processed
		// while the splash was up.
		if ( parser.getVerifySplashShown() && pSplash->isVisible() ) {
			SplashStartupVerifier::armSplashSentinel();
		}

		// The splash screen only becomes visible once the window system
		// has processed the show request and the surface has been
		// exposed — on Wayland the compositor only displays it after the
		// first buffer commit, i.e. after the first paint.
		// QSplashScreen::show() does not paint synchronously, and the
		// startup work below (engine, drumkit, MainForm) runs for
		// seconds without an event pass. Without pumping here the
		// splash would only appear together with the main window, or
		// never at all when finish() closes it first.
		//
		// The first pass is unconditional so pending show-side events
		// (including the splash's own paint) are handled even on
		// platforms that report exposure synchronously; the loop then
		// waits for the compositor's expose, bounded so a window system
		// that never configures the surface cannot stall startup.
		if ( pSplash->isVisible() ) {
			pQApp->processEvents();
			QWindow* pSplashWindow = pSplash->windowHandle();
			for ( int ii = 0;
				  ii < 100 && ( pSplashWindow == nullptr ||
								! pSplashWindow->isExposed() ); ++ii ) {
				QThread::msleep( 10 );
				pQApp->processEvents();
				pSplashWindow = pSplash->windowHandle();
			}
		}

		// Hidden test mode: freeze the verdict right after the pump
		// (before the heavy startup work and exec(), which would
		// deliver the sentinel regardless of the defect).
		if ( parser.getVerifySplashShown() ) {
			SplashStartupVerifier::captureSplashVerdict();
		}

		// Hidden test-mode options (ADR 0015/0016, ADR 0026): non-interactive
		// startup preferences. The mode logic lives in StartupTestModes.
		StartupTestModes::applyNonInteractivePreferences( parser, pPref );

		GuiSession::Options sessionOptions;
		sessionOptions.sSongFileName = sSongFileName;
		sessionOptions.sPlaylistFileName = sPlaylistFileName;
		sessionOptions.sConnectViaIpcEndpoint =
			parser.getConnectViaIpcEndpoint();
		sessionOptions.sDrumkitToLoad = parser.getDrumkitToLoad();
		sessionOptions.nOscPort = parser.getOscPort();
		sessionOptions.sProcessName = QString( argv[ 0 ] );
		sessionOptions.onMainFormShown = [&]( MainForm* pMainForm ) {
			pSplash->finish( pMainForm );
			pQApp->setMainForm( pMainForm );
		};
		sessionOptions.onGuiReady = [&]( MainForm* ) {
			if ( ! parser.getShotList().isEmpty() ) {
				ShotList* sl = new ShotList( parser.getShotList() );
				sl->shoot();
			}
		};

		GuiSession session( pQApp, pPref, std::move( sessionOptions ) );
		if ( session.start() ==
			 GuiSession::StartResult::IpcConnectionFailed ) {
			delete pQApp;
			delete H2Core::Logger::get_instance();
			// Clean, already-reported failure (not a crash): exit with the
			// dedicated code so the Reporter does not pop the crash dialog.
			exit( Reporter::EXIT_CODE_CLEAN_FAILURE );
		}
		auto pMainForm = session.getMainForm();
		auto pHydrogen = session.getHydrogen();

		H2Core::Logger::setCrashContext( nullptr );

		// The Preferences is provided as a shared pointer. We discard our local
		// reference in order to not prevent cleanup to the old instance in case
		// it is replaced while Hydrogen is running.
		pPref = nullptr;

		// Hidden test-mode options (ADR 0015/0016, 0033, 0026): schedule the
		// smoke-test quit, the editor-path exerciser, or the transport-gating
		// verifier. The mode logic lives in StartupTestModes.
		StartupTestModes::schedulePostStartupWork( parser, pQApp, pMainForm );

		nExecResult = pQApp->exec();

		QString sShutdownCrashContext( "Shutting down Hydrogen" );
		H2Core::Logger::setCrashContext( &sShutdownCrashContext );

		// When cancelling the PreferencesDialog, Hydrogen will revert to the
		// previous state of Preferences by reading the user-level hydrogen.conf
		// file again and creating a new instance.
		pPref = pHydrogen->getPreferences();

		pPref->save( false );
		delete pSplash;
		session.stop();
		delete pQApp;

		___INFOLOG( "Quitting..." );
		std::cout << "\nBye..." << std::endl;

		// There is no particular need to clean up the Preferences ourselves.
		pPref = nullptr;

		delete H2Core::Logger::get_instance();

		// objects_count() is the number of alive objects (count_active()
		// only tells whether counting is enabled at all).
		if (H2Core::Base::objects_count() > 0) {
			H2Core::Base::write_objects_map_to_cerr();
		}

	}
	catch ( const H2Core::H2Exception& ex ) {
		std::cerr << "[main] Exception: " << ex.what() << std::endl;
		return 1;
	}
	catch (...) {
		std::cerr << "[main] Unknown exception X-(" << std::endl;
		return 1;
	}

	return nExecResult;
}

