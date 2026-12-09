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
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, see https://www.gnu.org/licenses/
 *
 */

#include <core/config.h>

#ifdef H2CORE_HAVE_OSC

#include "NsmClientTest.h"

#include "TestHelper.h"

#include <core/Hydrogen.h>
#include <core/NsmClient.h>
#include <core/EventQueue.h>

#include <QByteArray>

using namespace H2Core;

void NsmClientTest::testAnnounceFailureEnqueuesErrorEvent() {
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pQueue = pHydrogen->getEventQueue();

	// Drain events left over from earlier tests so the assertions below
	// inspect exactly what createInitialClient() enqueued.
	while ( pQueue->popEvent() != nullptr ) {
	}

	auto pNsmClient = pHydrogen->getNsmClient();
	CPPUNIT_ASSERT( pNsmClient != nullptr );

	// A malformed NSM URL makes nsm_init() fail right away. The
	// announce-failure branch of createInitialClient() must then inform
	// the user via an Error event - the GUI presents it as a modal as
	// soon as its event queue timer polls. This is the same reporting
	// path the NSM open-failure teardown takes when the server announces
	// fine but the session open fails.
	qputenv( "NSM_URL", "not-an-osc-url" );
	pNsmClient->createInitialClient( "tests" );
	qunsetenv( "NSM_URL" );

	auto pEvent = pQueue->popEvent();
	CPPUNIT_ASSERT( pEvent != nullptr );
	CPPUNIT_ASSERT( pEvent->getType() == Event::Type::Error );
	CPPUNIT_ASSERT( pEvent->getValue() == Hydrogen::NSM_CANNOT_OPEN_SESSION );

	// The announce-failure branch must not enqueue anything else.
	CPPUNIT_ASSERT( pQueue->popEvent() == nullptr );

	___INFOLOG( "passed" );
}

void NsmClientTest::testCreateInitialClientWaitsForOpenCallback() {
	___INFOLOG( "" );

	auto pHydrogen = pTestHydrogen();
	auto pQueue = pHydrogen->getEventQueue();

	// Drain events left over from earlier tests so the assertions below
	// inspect exactly what createInitialClient() enqueued.
	while ( pQueue->popEvent() != nullptr ) {
	}

	auto pNsmClient = pHydrogen->getNsmClient();
	CPPUNIT_ASSERT( pNsmClient != nullptr );

	// A well-formed NSM_URL pointing at a port nothing listens on:
	// nsm_init() succeeds (UDP is connectionless) but no NSM server
	// will ever answer the announce, so the OpenCallback() never
	// runs.
	//
	// Hydrogen::m_pSong is initialized with an empty Song on startup
	// (it used to be a null pointer in the past). A wait loop in
	// createInitialClient() keyed on the Song being present therefore
	// succeeded immediately - before the open callback had a chance to
	// run - and the session teardown (plus its Error event) became
	// unreachable. This test pins the corrected behavior: the client
	// must actually wait for the open callback, time out after 15
	// seconds, tear down session management, and inform the user.
	//
	// Note: the test takes ~15 seconds (the loop timeout).
	//
	// Also note: the teardown stops the NSM event thread via a
	// process-global shutdown marker which is never reset. This test
	// must therefore be the last one touching the NsmClient.
	const auto pPreferencesBefore = pHydrogen->getPreferences();
	const bool bUseRelativeFileNamesForPlaylists =
		pPreferencesBefore->getUseRelativeFileNamesForPlaylists();

	qputenv( "NSM_URL", "osc.udp://localhost:1/" );
	pNsmClient->createInitialClient( "tests" );
	qunsetenv( "NSM_URL" );

	// The session was not opened: Hydrogen must not pretend to be
	// under session management anymore.
	CPPUNIT_ASSERT( ! pNsmClient->getUnderSessionManagement() );

	// The open callback never ran, so no session preferences were
	// applied and there is nothing to revert. The teardown must keep
	// the Preferences in place. Replacing them - e.g. by re-loading
	// the config file from disk - would drop settings which were not
	// persisted (like command line overrides or, here, the setup of
	// the test suite) and restart the audio driver.
	CPPUNIT_ASSERT( pHydrogen->getPreferences() == pPreferencesBefore );
	CPPUNIT_ASSERT( pHydrogen->getPreferences()
						->getUseRelativeFileNamesForPlaylists() ==
					bUseRelativeFileNamesForPlaylists );

	// The NSM contract pinned here: exactly one Error event with the
	// NSM_CANNOT_OPEN_SESSION value. Events not related to errors,
	// which might be enqueued asynchronously by other parts of the
	// engine, are ignored.
	bool bErrorEventFound = false;
	while ( auto pEvent = pQueue->popEvent() ) {
		if ( pEvent->getType() == Event::Type::Error ) {
			CPPUNIT_ASSERT( ! bErrorEventFound );
			bErrorEventFound = true;
			CPPUNIT_ASSERT( pEvent->getValue() ==
							Hydrogen::NSM_CANNOT_OPEN_SESSION );
		}
	}
	CPPUNIT_ASSERT( bErrorEventFound );

	___INFOLOG( "passed" );
}

#endif // H2CORE_HAVE_OSC
