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

#include "GuiTestHelper.h"

#include <core/AudioEngine/AudioEngine.h>
#include <core/Basics/Song.h>
#include <core/Helpers/Filesystem.h>
#include <core/Hydrogen.h>
#include <core/Preferences/Preferences.h>
#include <core/config.h>

#include "GuiSession.h"
#include "HydrogenApp.h"
#include "MainForm.h"
#include "ScriptedDialogProvider.h"
#include "Skin.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QTest>
#include <QThread>
#include <QUndoStack>

#include <cppunit/extensions/HelperMacros.h>

GuiTestHelper* GuiTestHelper::m_pInstance = nullptr;

void GuiTestHelper::createInstance(
	GuiSession* pSession,
	const QString& sTestSongPath
)
{
	assert( m_pInstance == nullptr );
	m_pInstance = new GuiTestHelper( pSession, sTestSongPath );
}

GuiTestHelper* GuiTestHelper::get_instance()
{
	assert( m_pInstance != nullptr );
	return m_pInstance;
}

void GuiTestHelper::destroyInstance()
{
	delete m_pInstance;
	m_pInstance = nullptr;
}

GuiTestHelper::GuiTestHelper(
	GuiSession* pSession,
	const QString& sTestSongPath
)
	: m_pSession( pSession ), m_sTestSongPath( sTestSongPath )
{
	// Copied so tests binding keys can not alter the reference.
	m_pInitialShortcuts = std::make_shared<H2Core::Shortcuts>(
		HydrogenApp::pPreferences()->getShortcuts()
	);
}

MainForm* GuiTestHelper::getMainForm() const
{
	return m_pSession->getMainForm();
}

HydrogenApp* GuiTestHelper::getHydrogenApp() const
{
	return HydrogenApp::get_instance();
}

H2Core::Hydrogen* GuiTestHelper::getHydrogen() const
{
	return m_pSession->getHydrogen();
}

std::shared_ptr<H2Core::Song> GuiTestHelper::getSong() const
{
	return getHydrogen()->getSong();
}

QUndoStack* GuiTestHelper::getUndoStack() const
{
	return getHydrogenApp()->getUndoStack();
}

ScriptedDialogProvider* GuiTestHelper::getDialogs() const
{
	auto pDialogs =
		dynamic_cast<ScriptedDialogProvider*>( DialogProvider::getProvider() );
	CPPUNIT_ASSERT( pDialogs != nullptr );
	return pDialogs;
}

void GuiTestHelper::checkDialogs( bool bRequireAllShown )
{
	auto pDialogs = getDialogs();
	QStringList failures = pDialogs->takeFailures();
	if ( bRequireAllShown && pDialogs->getPendingExpectations() > 0 ) {
		failures << QString( "%1 expected dialog(s) not shown" )
						.arg( pDialogs->getPendingExpectations() );
	}
	if ( !failures.isEmpty() ) {
		pDialogs->reset();
		CPPUNIT_FAIL( failures.join( "\n" ).toStdString() );
	}
	if ( bRequireAllShown ) {
		pDialogs->reset();
	}
}

QString GuiTestHelper::getTestSongSource()
{
	return QString( CMAKE_SOURCE_DIR ) + "/src/tests/data/song/current.h2song";
}

QString GuiTestHelper::getTestSongPath() const
{
	return m_sTestSongPath;
}

bool GuiTestHelper::copyTestSong( const QString& sTargetPath )
{
	if ( QFile::exists( sTargetPath ) && !QFile::remove( sTargetPath ) ) {
		return false;
	}
	if ( !QFile::copy( getTestSongSource(), sTargetPath ) ) {
		return false;
	}
	// QFile::copy keeps the permissions of the source, which may be
	// read-only. A read-only song makes the GUI show a modal popup.
	return QFile::setPermissions(
		sTargetPath, QFile::ReadOwner | QFile::WriteOwner
	);
}

void GuiTestHelper::resetState()
{
	auto pHydrogen = getHydrogen();
	auto pHydrogenApp = getHydrogenApp();

	pHydrogenApp->endUndoContext();
	getDialogs()->reset();

	HydrogenApp::pPreferences()->setShortcuts(
		std::make_shared<H2Core::Shortcuts>( m_pInitialShortcuts )
	);

	if ( pHydrogen->getAudioEngine()->getState() ==
		 H2Core::AudioEngine::State::Playing ) {
		HydrogenApp::pEngine()->sequencerStop();
		waitUntil(
			[pHydrogen]() {
				return pHydrogen->getAudioEngine()->getState() !=
					   H2Core::AudioEngine::State::Playing;
			},
			"transport did not stop"
		);
	}

	// A fresh copy undoes changes a test saved to disk.
	CPPUNIT_ASSERT( copyTestSong( m_sTestSongPath ) );
	CPPUNIT_ASSERT(
		HydrogenApp::openFile(
			H2Core::Filesystem::Artifact::Song, m_sTestSongPath
		)
	);
	waitForEvents();

	pHydrogen->setSelectedPatternNumber( 0 );
	pHydrogen->setSelectedInstrumentNumber( 0 );
	waitForEvents();

	// Cleared last: loading and selecting must not leave undo steps behind.
	pHydrogenApp->endUndoContext();
	getUndoStack()->clear();
	pHydrogen->setSongModified( false );
	waitForEvents();

	// Resetting must not show dialogs.
	checkDialogs( true );
}

void GuiTestHelper::waitForEvents()
{
	// Handling a Qt event can push core events and handling a core event
	// can post Qt events. A few passes settle both chains the GUI triggers
	// synchronously.
	for ( int ii = 0; ii < 3; ++ii ) {
		QCoreApplication::sendPostedEvents( nullptr, QEvent::DeferredDelete );
		QCoreApplication::processEvents( QEventLoop::AllEvents );
		getHydrogenApp()->onEventQueueTimer();
	}
	QCoreApplication::processEvents( QEventLoop::AllEvents );
}

void GuiTestHelper::waitUntil(
	const std::function<bool()>& predicate,
	const QString& sWhat,
	int nTimeoutMs
)
{
	QElapsedTimer timer;
	timer.start();
	while ( !predicate() ) {
		if ( timer.elapsed() > nTimeoutMs ) {
			CPPUNIT_FAIL( QString( "Timeout after %1 ms: %2" )
							  .arg( nTimeoutMs )
							  .arg( sWhat )
							  .toStdString() );
		}
		waitForEvents();
		QThread::msleep( 5 );
	}
}

void GuiTestHelper::bindShortcut(
	H2Core::Shortcuts::Action action,
	const QKeySequence& keySequence
)
{
	auto pShortcuts = HydrogenApp::pPreferences()->getShortcuts();
	const auto coreKeySequence = Skin::fromQKeySequence( keySequence );
	CPPUNIT_ASSERT( !coreKeySequence.isEmpty() );

	for ( const auto& otherAction :
		  pShortcuts->getActions( coreKeySequence ) ) {
		pShortcuts->deleteShortcut( coreKeySequence, otherAction );
	}
	pShortcuts->insertShortcut( coreKeySequence, action );

	const auto actions = pShortcuts->getActions( coreKeySequence );
	CPPUNIT_ASSERT( actions.size() == 1 && actions[0] == action );
}

void GuiTestHelper::press( const QKeySequence& keySequence )
{
	CPPUNIT_ASSERT( !keySequence.isEmpty() );
	QTest::keySequence( getMainForm(), keySequence );
	waitForEvents();
	checkDialogs( false );
}
