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

#include <cppunit/extensions/TestFactoryRegistry.h>
#include <cppunit/ui/text/TestRunner.h>
#include <cppunit/TestResult.h>

#include <core/Helpers/Filesystem.h>
#include <core/Preferences/Preferences.h>
#include <core/SoundLibrary/SoundLibraryDatabase.h>
#include <core/Hydrogen.h>
#include <core/config.h>

#include <QCoreApplication>
#include <QTemporaryDir>

#include "registeredTests.h"
#include "TestHelper.h"
#include "utils/AppveyorTestListener.h"
#include "utils/AppveyorRestClient.h"
#include "AudioBenchmark.h"
#include <chrono>
#include <iostream>
#include <stdexcept>

#ifdef HAVE_EXECINFO_H
#include <execinfo.h>
#include <signal.h>
#include <string.h>
#endif

void setupEnvironment(unsigned log_level, const QString& sLogFilePath,
					  const QString& sUserDataFolder, bool bUseLogColor )
{
	/* Logger */
	H2Core::Logger::Options logOptions = H2Core::Logger::Option::Timestamps;
	if ( bUseLogColor ) {
		logOptions |= H2Core::Logger::Option::Colors;
	}
	H2Core::Logger* pLogger = nullptr;
	if ( !sLogFilePath.isEmpty() ) {
		pLogger = H2Core::Logger::bootstrap( log_level, sLogFilePath,
											 logOptions );
	}
	else {
		pLogger = H2Core::Logger::bootstrap(
			log_level, "", logOptions | H2Core::Logger::Option::UseStdout );
	}
	/* Test helper */
	auto pTestHelper = TestHelper::get_instance();
	/* Base */
	H2Core::Base::bootstrap( pLogger, true );
	/* Filesystem */
	H2Core::Filesystem::bootstrap(
		pLogger, pTestHelper->getDataDir(), sUserDataFolder,
		pTestHelper->getTestDataDir().append( "/preferences/current.conf" ),
		sLogFilePath );
	H2Core::Filesystem::info();
	
	/* Use fake audio driver */
	auto pPref = H2Core::Preferences::create_instance();
	pPref->m_audioDriver = H2Core::Preferences::AudioDriver::Fake;
	pPref->m_midiDriver = H2Core::Preferences::MidiDriver::LoopBack;
	pPref->m_nBufferSize = 1024;
	pPref->setUseRelativeFileNamesForPlaylists( true );

	// Use a dedicated OSC port to not cause conflicts with (JACK) integration
	// tests running in a different shell.
	auto pHydrogen = H2Core::Hydrogen::create_instance(
		4563, pPref, H2Core::ProcessMode::Headless
	);
	pHydrogen->setFullyOperational( true );

	// Prevent the EventQueue from flooding the log since we will push
	// more events in a short period of time than it is able to handle.
	pHydrogen->getEventQueue()->setSilent( true );
	// Hand the suite's instance to the test fixture so tests reach it via
	// pTestHydrogen()/… instead of the get_instance() shim (ADR 0015, T1.5).
	TestHelper::get_instance()->setHydrogen( pHydrogen );

	// The suite instance's initial sound library scan runs in the
	// background; many tests read its database content right away, so
	// wait for its completion here once (fresh helper engines of the
	// IPC tests are not waited for — they rescan synchronously when
	// needed).
	pHydrogen->getSoundLibraryDatabase()->waitForInitialScan();
}

// Child mode of the cross-process config hammer
// (ConfigConcurrencyTest::testMultiProcessHammerNoCorruption): a lean
// headless process - no test environment, no Hydrogen instance - about as
// close to a real h2cli footprint as the test binary can get. Loads the
// shared config, persists a per-field change repeatedly, and reports the
// number of saves the bounded retry budget dropped via the exit code
// (253/254 mark setup failures).
int hammerConfig( const QString& sConfigPath, int nField )
{
	H2Core::Filesystem::setPreferencesOverwritePath( sConfigPath );

	auto pPref = H2Core::Preferences::load( sConfigPath, true, nullptr );
	if ( pPref == nullptr ) {
		return 254;
	}

	switch ( nField ) {
	case 0:
		pPref->setMaxBars( 42 );
		break;
	case 1:
		pPref->setPreferredLanguage( "zz" );
		break;
	case 2:
		pPref->setMaxBars( 99 );
		break;
	default:
		return 253;
	}

	const int nIterations = 50;
	int nDroppedSaves = 0;
	for ( int ii = 0; ii < nIterations; ++ii ) {
		if ( ! pPref->save( true ) ) {
			++nDroppedSaves;
		}
	}
	return nDroppedSaves;
}

#ifdef HAVE_EXECINFO_H
void fatal_signal( int sig )
{
	void *frames[ BUFSIZ ];
	signal( sig, SIG_DFL );

	fprintf( stderr, "Caught fatal signal (%s)\n", strsignal( sig ) );
	int nFrames = backtrace( frames, BUFSIZ );
	backtrace_symbols_fd( frames, nFrames, fileno( stderr ) );

	exit(1);
}
#endif

int main( int argc, char **argv)
{
	auto start = std::chrono::high_resolution_clock::now();
	
	QCoreApplication app(argc, argv);

	QCommandLineParser parser;
	QCommandLineOption verboseOption( QStringList() << "V" << "verbose", "Level, if present, may be None, Error, Warning, Info, Debug or 0xHHHH","Level");
	QCommandLineOption appveyorOption( QStringList() << "appveyor", "Report test progress to AppVeyor build" );
	QCommandLineOption childOption( QStringList() << "child", "Child process (no backtrace)" );
	QCommandLineOption benchmarkOption( QStringList() << "b" << "benchmark", "Run audio system benchmark" );
	QCommandLineOption outputFileOption( QStringList() << "o" << "output-file", "If specified the output of the logger will not be directed to stdout but instead stored in a file (either plain file name or with relative of absolute path)",
										 "Output File", "");
	QCommandLineOption noLogColorsOption(
		QStringList() << "no-log-colors",
		"Suppress ANSI colors in log messages" );
	QCommandLineOption hammerOption(
		QStringList() << "config-hammer",
		"Re-execute as a cross-process config hammer child "
		"(ConfigConcurrencyTest): load the config at PATH, persist a field "
		"change repeatedly, report dropped saves via the exit code.",
		"PATH" );
	QCommandLineOption hammerFieldOption(
		QStringList() << "hammer-field",
		"Field the config hammer child writes: 0 = maxBars 42, "
		"1 = preferredLanguage zz, 2 = maxBars 99.",
		"FIELD" );
	parser.addHelpOption();
	parser.addOption( verboseOption );
	parser.addOption( appveyorOption );
	parser.addOption( childOption );
	parser.addOption( benchmarkOption );
	parser.addOption( outputFileOption );
	parser.addOption( noLogColorsOption );
	parser.addOption( hammerOption );
	parser.addOption( hammerFieldOption );
	parser.addPositionalArgument(
		"test", "Only run the given suite (e.g. AssertionTest) or test (e.g. "
		"AssertionTest::testAssertions). All tests are run if omitted.",
		"[test]" );
	parser.process(app);
	QString sVerbosityString = parser.value( verboseOption );

	const QString sLogFile = parser.value( outputFileOption );
	QString sLogFilePath = "";
	if ( parser.isSet( outputFileOption ) ) {
		if ( ! sLogFile.contains( QDir::separator() ) ) {
			// A plain filename was provided. It will be placed in the
			// current working directory.
			sLogFilePath = QDir::currentPath() + QDir::separator() + sLogFile;
		} else {
			QFileInfo fi( sLogFile );
			sLogFilePath = fi.absoluteFilePath();
		}
	}
	else {
		sLogFilePath = QString( "%1%2test.log" )
			.arg( H2Core::Filesystem::tmpDir() ).arg( QDir::separator() );
	}
	
	auto logLevelOpt = H2Core::Logger::Error | H2Core::Logger::Warning |
		H2Core::Logger::Info | H2Core::Logger::Debug ;
	if ( ! sVerbosityString.isEmpty() ) {
		logLevelOpt =  H2Core::Logger::parse_log_level(
			sVerbosityString.toLocal8Bit() );
	}

	// Cross-process config hammer child (ConfigConcurrencyTest): branch off
	// before any test environment is created. Only the logger is
	// bootstrapped, so the child stays a lean headless process.
	if ( parser.isSet( hammerOption ) ) {
		H2Core::Logger::bootstrap( H2Core::Logger::Error |
									   H2Core::Logger::Warning,
								   "", H2Core::Logger::Option::UseStdout );
		return hammerConfig( parser.value( hammerOption ),
							 parser.value( hammerFieldOption ).toInt() );
	}

	// Transient user-level data to ensure no data of the system the unit tests
	// are run on does leak into the test setup. The tmp scratch dir has to
	// exist before QTemporaryDir can create the transient dir inside it (it
	// does not create missing parents): on a cleaned /tmp it would otherwise
	// silently end up empty and the suite would run against the real user
	// data folder.
	if ( ! H2Core::Filesystem::mkdir( H2Core::Filesystem::tmpDir() ) ) {
		qCritical() << "FATAL: Unable to create the tmp dir ["
					<< H2Core::Filesystem::tmpDir() << "]";
		return 1;
	}
	QTemporaryDir userDataDir( H2Core::Filesystem::tmpDir() + "-user-data-XXXXX" );
	userDataDir.setAutoRemove( false );
	if ( ! userDataDir.isValid() ) {
		qCritical() << "FATAL: Unable to create the transient user data dir";
		return 1;
	}

	qDebug() << "Using transient data dir: [" << userDataDir.path() << "]";

	TestHelper::createInstance( parser.isSet( appveyorOption ) );
	setupEnvironment(
		logLevelOpt, sLogFilePath, userDataDir.path(),
		! parser.isSet( noLogColorsOption )
	);

#ifdef HAVE_EXECINFO_H
	if ( ! parser.isSet( childOption ) ) {
		signal( SIGSEGV, fatal_signal );
		signal( SIGILL, fatal_signal );
		signal( SIGABRT, fatal_signal );
		signal( SIGFPE, fatal_signal );
		signal( SIGBUS, fatal_signal );
	}
#endif

	// Enable the audio benchmark
	if ( parser.isSet( benchmarkOption ) ) {
		AudioBenchmark::enable();
	}
	
	CppUnit::TextUi::TestRunner runner;
	CppUnit::TestFactoryRegistry &registry = CppUnit::TestFactoryRegistry::getRegistry();
	runner.addTest( registry.makeTest() );
	
	std::unique_ptr<AppVeyor::BuildWorkerApiClient> appveyorApiClient;
	std::unique_ptr<AppVeyorTestListener> avtl;
	if( parser.isSet( appveyorOption )) {
		appveyorApiClient.reset( new AppVeyor::BuildWorkerApiClient() );
		avtl.reset( new AppVeyorTestListener( *appveyorApiClient ));
		runner.eventManager().addListener( avtl.get() );
	}
	// Running a subset allows bisecting failures in environments in which a
	// single test takes down the whole process (e.g. crashes under Wine).
	const QStringList positionalArgs = parser.positionalArguments();
	const std::string sTestPath =
		positionalArgs.isEmpty() ? "" : positionalArgs.first().toStdString();
	bool wasSuccessful;
	try {
		wasSuccessful = runner.run( sTestPath, false );
	}
	catch ( const std::invalid_argument& e ) {
		// Thrown by CppUnit for unknown test paths (or ones not registered on
		// this platform). Not using qCritical(): the message handler of the
		// test environment redirects it into the log file.
		std::cerr << "Unknown test [" << sTestPath << "]: " << e.what()
				  << std::endl;
		wasSuccessful = false;
	}
	auto stop = std::chrono::high_resolution_clock::now();

	// Ensure the log is written properly
	auto pLogger = H2Core::Logger::get_instance();
	pLogger->flush();

	H2Core::Filesystem::rm( userDataDir.path(), true, true );

	auto durationSeconds = std::chrono::duration_cast<std::chrono::seconds>( stop - start );
	auto durationMilliSeconds =
		std::chrono::duration_cast<std::chrono::milliseconds>( stop - start ) -
		std::chrono::duration_cast<std::chrono::milliseconds>( std::chrono::seconds( durationSeconds.count() ) );

	qDebug().noquote() << QString( "Tests required %1.%2s to complete\n\n" )
		.arg( durationSeconds.count() ).arg( durationMilliSeconds.count() );

	// Hydrogen owns its Preferences and EventQueue and frees them in ~Hydrogen
	// (ADR 0015).
	delete pTestHydrogen();
    delete H2Core::Logger::get_instance();

	return wasSuccessful ? 0 : 1;
}
