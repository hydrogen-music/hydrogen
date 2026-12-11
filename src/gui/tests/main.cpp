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

/* Runner of the in-process GUI tests (ADR 0041). Starts one GUI through
 * GuiSession, the same startup path the shipped binary uses, and runs the
 * registered CppUnit suites against it. */

#include <cppunit/TestResult.h>
#include <cppunit/extensions/TestFactoryRegistry.h>
#include <cppunit/ui/text/TestRunner.h>

#include <core/Helpers/Filesystem.h>
#include <core/Logger.h>
#include <core/Object.h>
#include <core/Preferences/Preferences.h>
#include <core/config.h>

#include "DialogProvider.h"
#include "GuiSession.h"
#include "GuiTestHelper.h"
#include "HydrogenApp.h"
#include "ScriptedDialogProvider.h"
#include "registeredTests.h"
#include "utils/AppveyorRestClient.h"
#include "utils/AppveyorTestListener.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <iostream>
#include <memory>
#include <stdexcept>

int main( int argc, char** argv )
{
	// Headless by default. CTest sets the platform explicitly; this only
	// keeps a manual run from opening windows.
	if ( qEnvironmentVariableIsEmpty( "QT_QPA_PLATFORM" ) ) {
		qputenv( "QT_QPA_PLATFORM", "offscreen" );
	}

	QApplication app( argc, argv );
	app.setApplicationName( "hydrogen" );

	QCommandLineParser parser;
	QCommandLineOption verboseOption(
		QStringList() << "V" << "verbose",
		"Level, if present, may be None, Error, Warning, Info, Debug or "
		"0xHHHH",
		"Level"
	);
	QCommandLineOption appveyorOption(
		QStringList() << "appveyor", "Report test progress to AppVeyor build"
	);
	QCommandLineOption outputFileOption(
		QStringList() << "o" << "output-file",
		"Write the log to this file instead of the default "
		"[<tmp>/gui_tests.log].",
		"Output File", ""
	);
	parser.addHelpOption();
	parser.addOption( verboseOption );
	parser.addOption( appveyorOption );
	parser.addOption( outputFileOption );
	parser.addPositionalArgument(
		"test",
		"Only run the given suite (e.g. GuiSmokeTest) or test (e.g. "
		"GuiSmokeTest::testMainWindowIsUp). All tests are run if omitted.",
		"[test]"
	);
	parser.process( app );

	auto logLevel = H2Core::Logger::Error | H2Core::Logger::Warning |
					H2Core::Logger::Info | H2Core::Logger::Debug;
	if ( parser.isSet( verboseOption ) ) {
		logLevel = H2Core::Logger::parse_log_level(
			parser.value( verboseOption ).toLocal8Bit()
		);
	}

	QString sLogFilePath;
	if ( parser.isSet( outputFileOption ) ) {
		sLogFilePath =
			QFileInfo( parser.value( outputFileOption ) ).absoluteFilePath();
	}
	else {
		sLogFilePath =
			H2Core::Filesystem::tmpDir() + QDir::separator() + "gui_tests.log";
	}

	// Transient user data and config so the system the tests run on does
	// not leak into them and is not changed by them. Kept outside of
	// Hydrogen's tmp dir, which other Hydrogen processes (e.g. parallel CTest
	// entries) clean up.
	QTemporaryDir userDataDir(
		QDir::tempPath() + "/hydrogen-gui-tests-XXXXXX"
	);
	if ( !userDataDir.isValid() ) {
		std::cerr << "FATAL: Unable to create the transient user data dir"
				  << std::endl;
		return 1;
	}
	const QString sConfigPath = userDataDir.filePath( "hydrogen.conf" );
	if ( !QFile::copy(
			 QString( CMAKE_SOURCE_DIR ) +
				 "/src/tests/data/preferences/current.conf",
			 sConfigPath
		 ) ) {
		std::cerr << "FATAL: Unable to copy the test config" << std::endl;
		return 1;
	}
	// QFile::copy keeps the read-only permissions of a checked out file.
	QFile::setPermissions( sConfigPath, QFile::ReadOwner | QFile::WriteOwner );

	auto pLogger = H2Core::Logger::bootstrap(
		logLevel, sLogFilePath, H2Core::Logger::Option::Timestamps
	);
	H2Core::Base::bootstrap( pLogger, true );
	H2Core::Filesystem::bootstrap(
		pLogger, QString( CMAKE_SOURCE_DIR ) + "/data/", userDataDir.path(),
		sConfigPath, sLogFilePath
	);

	auto pPref = H2Core::Preferences::create_instance();
	if ( pPref == nullptr || !pPref->getLoadingSuccessful() ) {
		std::cerr << "FATAL: Unable to load the test config" << std::endl;
		return 1;
	}
	pPref->m_audioDriver = H2Core::Preferences::AudioDriver::Fake;
	pPref->setShowDevelWarning( false );
	// The test config points to files of another machine. Reopening them at
	// startup would fail with a modal error dialog.
	pPref->setLastSongPath( "" );
	pPref->setLastPlaylistPath( "" );
	// Suites run in parallel and would compete for the same port, which
	// shows a modal message.
	pPref->setOscServerEnabled( false );
	// The online import dialog fetches the indices of all repositories when
	// shown. Tests must not depend on the network.
	pPref->setOnlineRepos( {} );

	DialogProvider::setProvider( std::make_unique<ScriptedDialogProvider>() );
	// The provider owns a timer, which has to go before the QApplication,
	// on every return path.
	struct ProviderReset {
		~ProviderReset() { DialogProvider::setProvider( nullptr ); }
	} providerReset;

	HydrogenApp::setBootstrap( nullptr, pPref );
	GuiSession::setUpApplication( &app, pPref );

	bool bSuccessful = false;
	{
		const QString sTestSongPath = userDataDir.filePath( "test.h2song" );
		if ( !GuiTestHelper::copyTestSong( sTestSongPath ) ) {
			std::cerr << "FATAL: Unable to copy the test song" << std::endl;
			return 1;
		}
		GuiSession::Options options;
		options.sSongFileName = sTestSongPath;
		GuiSession session( &app, pPref, std::move( options ) );
		pPref = nullptr;
		if ( session.start() != GuiSession::StartResult::Ok ) {
			std::cerr << "FATAL: Unable to start the GUI" << std::endl;
			return 1;
		}
		GuiTestHelper::createInstance( &session, sTestSongPath );

		const auto startupFailures = dynamic_cast<ScriptedDialogProvider*>(
										 DialogProvider::getProvider()
		)
										 ->takeFailures();
		if ( !startupFailures.isEmpty() ) {
			std::cerr << "FATAL: Dialogs shown during startup:\n"
					  << startupFailures.join( "\n" ).toStdString()
					  << std::endl;
			return 1;
		}

		CppUnit::TextUi::TestRunner runner;
		runner.addTest(
			CppUnit::TestFactoryRegistry::getRegistry().makeTest()
		);

		std::unique_ptr<AppVeyor::BuildWorkerApiClient> pAppveyorClient;
		std::unique_ptr<AppVeyorTestListener> pAppveyorListener;
		if ( parser.isSet( appveyorOption ) ) {
			pAppveyorClient.reset( new AppVeyor::BuildWorkerApiClient() );
			pAppveyorListener.reset(
				new AppVeyorTestListener( *pAppveyorClient )
			);
			runner.eventManager().addListener( pAppveyorListener.get() );
		}

		// One suite per process (CTest) keeps a crash in one suite from
		// taking down the others.
		const QStringList positionalArgs = parser.positionalArguments();
		const std::string sTestPath =
			positionalArgs.isEmpty() ? ""
									 : positionalArgs.first().toStdString();
		try {
			bSuccessful = runner.run( sTestPath, false );
		} catch ( const std::invalid_argument& e ) {
			std::cerr << "Unknown test [" << sTestPath << "]: " << e.what()
					  << std::endl;
			bSuccessful = false;
		}

		GuiTestHelper::destroyInstance();
		session.stop();
	}

	pLogger->flush();
	delete H2Core::Logger::get_instance();

	return bSuccessful ? 0 : 1;
}
