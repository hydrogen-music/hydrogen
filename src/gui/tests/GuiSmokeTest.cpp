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

#include "GuiSmokeTest.h"

#include <core/Basics/Drumkit.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Song.h>
#include <core/EventQueue.h>
#include <core/Helpers/Filesystem.h>
#include <core/Hydrogen.h>
#include <core/Object.h>
#include <core/Preferences/Preferences.h>

#include "EventListener.h"
#include "HydrogenApp.h"
#include "MainForm.h"
#include "ShortcutHandler.h"

#include <QUndoStack>

using namespace H2Core;

namespace {
int instrumentCount()
{
	return GuiTestHelper::get_instance()
		->getSong()
		->getDrumkit()
		->getInstruments()
		->size();
}

// Keys no default shortcut uses, so the tests do not depend on the defaults
// of the platform they run on.
const QKeySequence addInstrumentKey( "Ctrl+Alt+Shift+F9" );
const QKeySequence undoKey( "Ctrl+Alt+Shift+F10" );
const QKeySequence redoKey( "Ctrl+Alt+Shift+F11" );

class CountingListener : public EventListener {
   public:
	void beatCounterEvent() override { ++m_nCalls; }
	int m_nCalls = 0;
};
}  // namespace

void GuiSmokeTest::testMainWindowIsUp()
{
	___INFOLOG( "" );

	CPPUNIT_ASSERT( helper()->getMainForm() != nullptr );
	CPPUNIT_ASSERT( helper()->getMainForm()->isVisible() );
	CPPUNIT_ASSERT( helper()->getHydrogenApp() != nullptr );
	CPPUNIT_ASSERT( helper()->getHydrogen()->getAudioDriver() != nullptr );

	___INFOLOG( "passed" );
}

void GuiSmokeTest::testFixtureLoadsTestSong()
{
	___INFOLOG( "" );

	auto pSong = helper()->getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	CPPUNIT_ASSERT( pSong->getDrumkit() != nullptr );
	CPPUNIT_ASSERT( instrumentCount() > 0 );
	// A copy, so tests can not overwrite the fixture in the source tree.
	CPPUNIT_ASSERT( pSong->getPath() == helper()->getTestSongPath() );
	CPPUNIT_ASSERT( !pSong->getIsModified() );
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	CPPUNIT_ASSERT_EQUAL(
		0, helper()->getHydrogen()->getSelectedInstrumentNumber()
	);

	___INFOLOG( "passed" );
}

void GuiSmokeTest::testShortcutAddInstrumentUndoRedo()
{
	___INFOLOG( "" );

	helper()->bindShortcut(
		Shortcuts::Action::AddInstrument, addInstrumentKey
	);
	helper()->bindShortcut( Shortcuts::Action::Undo, undoKey );
	helper()->bindShortcut( Shortcuts::Action::Redo, redoKey );

	const int nInstruments = instrumentCount();

	helper()->press( addInstrumentKey );
	CPPUNIT_ASSERT_EQUAL( nInstruments + 1, instrumentCount() );
	CPPUNIT_ASSERT_EQUAL( 1, helper()->getUndoStack()->count() );

	helper()->press( undoKey );
	CPPUNIT_ASSERT_EQUAL( nInstruments, instrumentCount() );

	helper()->press( redoKey );
	CPPUNIT_ASSERT_EQUAL( nInstruments + 1, instrumentCount() );

	___INFOLOG( "passed" );
}

void GuiSmokeTest::testResetStateRevertsChanges()
{
	___INFOLOG( "" );

	const int nInstruments = instrumentCount();
	helper()->bindShortcut(
		Shortcuts::Action::AddInstrument, addInstrumentKey
	);
	helper()->press( addInstrumentKey );
	CPPUNIT_ASSERT_EQUAL( nInstruments + 1, instrumentCount() );

	helper()->resetState();

	CPPUNIT_ASSERT_EQUAL( nInstruments, instrumentCount() );
	CPPUNIT_ASSERT_EQUAL( 0, helper()->getUndoStack()->count() );
	CPPUNIT_ASSERT(
		HydrogenApp::pPreferences()
			->getShortcuts()
			->getActions( ShortcutHandler::fromQKeySequence( addInstrumentKey ) )
			.empty()
	);

	___INFOLOG( "passed" );
}

void GuiSmokeTest::testListenerReaddedAtSameAddress()
{
	___INFOLOG( "" );
	auto pApp = helper()->getHydrogenApp();
	// Static, so a stale registration can not point to a destroyed object
	// in later tests.
	static CountingListener listener;
	listener.m_nCalls = 0;
	auto dispatch = [&]() {
		pApp->getEventQueue()->pushEvent( Event::Type::BeatCounter, 0 );
		helper()->waitForEvents();
	};

	pApp->addEventListener( &listener );
	dispatch();
	CPPUNIT_ASSERT_EQUAL( 1, listener.m_nCalls );

	// What happens when a listener is destroyed and a new one is created at
	// the same address before the next event is handled.
	pApp->removeEventListener( &listener );
	pApp->addEventListener( &listener );
	dispatch();
	CPPUNIT_ASSERT_EQUAL( 2, listener.m_nCalls );

	pApp->removeEventListener( &listener );
	dispatch();
	CPPUNIT_ASSERT_EQUAL( 2, listener.m_nCalls );

	___INFOLOG( "passed" );
}
