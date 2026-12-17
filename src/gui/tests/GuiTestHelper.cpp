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
#include <core/Basics/Playlist.h>
#include <core/Basics/Song.h>
#include <core/CoreActionController.h>
#include <core/Helpers/Filesystem.h>
#include <core/Helpers/Xml.h>
#include <core/Hydrogen.h>
#include <core/Logger.h>
#include <core/Preferences/Preferences.h>
#include <core/config.h>

#include "AudioEngineInfoForm.h"
#include "Director.h"
#include "FilesystemInfoForm.h"
#include "GuiSession.h"
#include "HydrogenApp.h"
#include "MainForm.h"
#include "MainToolBar/MainToolBar.h"
#include "MainToolBar/MidiControlDialog.h"
#include "Mixer/Mixer.h"
#include "PlaylistEditor/PlaylistEditor.h"
#include "Rack/Rack.h"
#include "Rack/SoundLibrary/SoundLibraryPanel.h"
#include "Rack/SoundLibrary/SoundLibraryTree.h"
#include "ScriptedDialogProvider.h"
#include "ShortcutHandler.h"
#include "SongEditor/SongEditorPanel.h"
#include "UrlCatcher.h"
#include "Widgets/InputCaptureDialog.h"

#include <assertions/RoundTripAssertions.h>

#include <QAbstractButton>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QLineEdit>
#include <QTest>
#include <QThread>
#include <QUndoStack>
#include <QUndoView>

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
	: m_pSession( pSession ),
	  m_sTestSongPath( sTestSongPath ),
	  m_pUrlCatcher( std::make_unique<UrlCatcher>() )
{
	const auto pPref = HydrogenApp::pPreferences();
	// Copied so tests binding keys can not alter the reference.
	m_pInitialShortcuts =
		std::make_shared<H2Core::Shortcuts>( pPref->getShortcuts() );
	m_nInitialLogLevel = H2Core::Logger::bit_mask();
	m_bInitialUseMetronome = pPref->m_bUseMetronome;
	m_bInitialShowAutomationArea = pPref->getShowAutomationArea();
	m_bInitialShowPlaybackTrack = pPref->getShowPlaybackTrack();
	m_sInitialDefaultEditor = pPref->getDefaultEditor();
	auto pRack = getHydrogenApp()->getRack();
	m_nInitialRackTab = pRack->currentIndex();
	m_initialLibraryType =
		pRack->getSoundLibraryPanel()->getCurrentTree()->getType();
}

GuiTestHelper::~GuiTestHelper() = default;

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

	auto pPref = HydrogenApp::pPreferences();
	auto pController = HydrogenApp::pEngine()->getCoreActionController();

	pHydrogenApp->endUndoContext();
	getDialogs()->reset();
	m_pUrlCatcher->takeUrls();

	pPref->setShortcuts(
		std::make_shared<H2Core::Shortcuts>( m_pInitialShortcuts )
	);
	applyShortcutChanges();

	H2Core::Logger::set_bit_mask( m_nInitialLogLevel );
	pPref->setDefaultEditor( m_sInitialDefaultEditor );
	if ( pPref->m_bUseMetronome != m_bInitialUseMetronome ) {
		pController->setMetronomeIsActive( m_bInitialUseMetronome );
	}
	if ( pPref->getShowAutomationArea() != m_bInitialShowAutomationArea ) {
		pHydrogenApp->getSongEditorPanel()->toggleAutomationAreaVisibility();
	}
	if ( pPref->getShowPlaybackTrack() != m_bInitialShowPlaybackTrack ) {
		pHydrogenApp->getSongEditorPanel()->showPlaybackTrack(
			m_bInitialShowPlaybackTrack
		);
	}
	hideWindows();
	auto pRack = pHydrogenApp->getRack();
	pRack->setCurrentIndex( m_nInitialRackTab );
	pRack->getSoundLibraryPanel()->showTab( m_initialLibraryType );

	const auto state = pHydrogen->getAudioEngine()->getState();
	if ( state == H2Core::AudioEngine::State::Playing ||
		 state == H2Core::AudioEngine::State::CountIn ) {
		HydrogenApp::pEngine()->sequencerStop();
		waitUntil(
			[pHydrogen]() {
				const auto state = pHydrogen->getAudioEngine()->getState();
				return state != H2Core::AudioEngine::State::Playing &&
					   state != H2Core::AudioEngine::State::CountIn;
			},
			"transport did not stop"
		);
	}
	if ( pHydrogen->getRecordEnabled() ) {
		pController->activateRecordMode( false );
	}

	auto pPlaylist = std::make_shared<H2Core::Playlist>();
	pPlaylist->setPath(
		H2Core::Filesystem::emptyPath( H2Core::Filesystem::Artifact::Playlist )
	);
	pController->setPlaylist( pPlaylist );
	if ( auto pPlaylistUndo =
			 pHydrogenApp->getPlaylistEditor()->findChild<QUndoStack*>() ) {
		pPlaylistUndo->clear();
	}
	pHydrogen->setPlaylistIsModified( false );

	// A fresh copy undoes changes a test saved to disk.
	CPPUNIT_ASSERT( copyTestSong( m_sTestSongPath ) );
	CPPUNIT_ASSERT(
		HydrogenApp::openFile(
			H2Core::Filesystem::Artifact::Song, m_sTestSongPath
		)
	);
	waitForEvents();

	pController->locateToColumn( 0 );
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
	const auto coreKeySequence = ShortcutHandler::fromQKeySequence( keySequence );
	CPPUNIT_ASSERT( !coreKeySequence.isEmpty() );

	for ( const auto& otherAction :
		  pShortcuts->getActions( coreKeySequence ) ) {
		pShortcuts->deleteShortcut( coreKeySequence, otherAction );
	}
	pShortcuts->insertShortcut( coreKeySequence, action );

	const auto actions = pShortcuts->getActions( coreKeySequence );
	CPPUNIT_ASSERT( actions.size() == 1 && actions[0] == action );

	applyShortcutChanges();
}

void GuiTestHelper::applyShortcutChanges()
{
	// The Preferences dialog announces changes through a timer, which tests
	// do not wait for. Propagating directly has the same effect.
	auto pHydrogenApp = getHydrogenApp();
	pHydrogenApp->changePreferences( H2Core::Preferences::Changes::ShortcutTab
	);
	CPPUNIT_ASSERT( QMetaObject::invokeMethod(
		pHydrogenApp, "propagatePreferences", Qt::DirectConnection
	) );
	waitForEvents();
}

void GuiTestHelper::press( const QKeySequence& keySequence, QWidget* pTarget )
{
	CPPUNIT_ASSERT( !keySequence.isEmpty() );
	if ( pTarget == nullptr ) {
		pTarget = getMainForm();
	}
	auto pWindow = pTarget->window();
	CPPUNIT_ASSERT_MESSAGE(
		"key press target is not visible", pWindow->isVisible()
	);
	pWindow->activateWindow();
	CPPUNIT_ASSERT_MESSAGE(
		"window of key press target could not be activated",
		QTest::qWaitForWindowActive( pWindow )
	);

	QTest::keySequence( pTarget, keySequence );
	waitForEvents();
	checkDialogs( false );
}

QKeySequence GuiTestHelper::getTriggerKey()
{
	return QKeySequence( "Ctrl+Alt+Shift+F12" );
}

void GuiTestHelper::trigger(
	H2Core::Shortcuts::Action action,
	QWidget* pTarget
)
{
	bindShortcut( action, getTriggerKey() );
	press( getTriggerKey(), pTarget );
}

void GuiTestHelper::expectInputs( const QStringList& inputs )
{
	for ( const auto& sInput : inputs ) {
		getDialogs()->expectDialog<InputCaptureDialog>(
			[sInput]( InputCaptureDialog* pDialog ) {
				auto pLineEdit = pDialog->findChild<QLineEdit*>();
				if ( pLineEdit == nullptr ) {
					return static_cast<int>( QDialog::Rejected );
				}
				QTest::keyClicks( pLineEdit, sInput );
				// Sent to the dialog, which validates the input on Enter.
				QTest::keyClick( pDialog, Qt::Key_Return );
				return pDialog->result();
			}
		);
	}
}

void GuiTestHelper::expectFile( const QString& sPath )
{
	getDialogs()->expectDialog<QFileDialog>( [sPath]( QFileDialog* pDialog ) {
		pDialog->selectFile( sPath );
		// Public through QDialog. Dispatches to the overrides validating the
		// selection.
		static_cast<QDialog*>( pDialog )->accept();
		return pDialog->result();
	} );
}

void GuiTestHelper::expectButton( QMessageBox::ButtonRole role )
{
	getDialogs()->expectDialog<QMessageBox>( [role]( QMessageBox* pBox ) {
		for ( auto* pButton : pBox->buttons() ) {
			if ( pBox->buttonRole( pButton ) == role ) {
				pButton->click();
				return pBox->result();
			}
		}
		CPPUNIT_FAIL( "No button of the expected role" );
		return static_cast<int>( QDialog::Rejected );
	} );
}

std::shared_ptr<H2Core::Song> GuiTestHelper::snapshotSong() const
{
	auto pSong = getSong();
	CPPUNIT_ASSERT( pSong != nullptr );
	auto pCopy = H2Core::Song::fromXmlBuffer(
		pSong->toXmlBuffer(), H2Core::Xml::Flag::KeepMissingSamples |
		H2Core::Xml::Flag::Ipc, true, getHydrogen()
	);
	CPPUNIT_ASSERT( pCopy != nullptr );
	return pCopy;
}

int GuiTestHelper::undoAll()
{
	getHydrogenApp()->endUndoContext();
	auto pStack = getUndoStack();
	int nSteps = 0;
	while ( pStack->canUndo() ) {
		pStack->undo();
		waitForEvents();
		++nSteps;
	}
	return nSteps;
}

int GuiTestHelper::redoAll()
{
	auto pStack = getUndoStack();
	int nSteps = 0;
	while ( pStack->canRedo() ) {
		pStack->redo();
		waitForEvents();
		++nSteps;
	}
	return nSteps;
}

void GuiTestHelper::checkUndoRedo(
	int nSteps,
	std::shared_ptr<H2Core::Song> pBefore,
	std::shared_ptr<H2Core::Song> pAfter
)
{
	CPPUNIT_ASSERT_EQUAL( nSteps, getUndoStack()->count() );
	CPPUNIT_ASSERT_EQUAL( nSteps, undoAll() );
	assertSavedSongEqual( snapshotSong(), pBefore, "after undo" );
	CPPUNIT_ASSERT_EQUAL( nSteps, redoAll() );
	assertSavedSongEqual( snapshotSong(), pAfter, "after redo" );
}

void GuiTestHelper::assertSavedSongEqual(
	std::shared_ptr<H2Core::Song> pActual,
	std::shared_ptr<H2Core::Song> pExpected,
	const QString& sWhat
)
{
	// Without Xml::Flag::Ipc no runtime identifiers are written. Redo
	// recreates objects, like notes, with new ones.
	const auto flags = H2Core::Xml::Flag::KeepMissingSamples;
	const QStringList actual =
		QString::fromUtf8( pActual->toXmlBuffer( flags, true ) ).split( '\n' );
	const QStringList expected =
		QString::fromUtf8( pExpected->toXmlBuffer( flags, true ) ).split( '\n'
		);
	for ( int ii = 0; ii < std::max( actual.size(), expected.size() ); ++ii ) {
		const QString sActual = ii < actual.size() ? actual[ii] : "<missing>";
		const QString sExpected =
			ii < expected.size() ? expected[ii] : "<missing>";
		if ( sActual != sExpected ) {
			CPPUNIT_FAIL( QString( "Song differs %1 in line %2: expected [%3], "
								   "got [%4]" )
							  .arg( sWhat )
							  .arg( ii + 1 )
							  .arg( sExpected.trimmed() )
							  .arg( sActual.trimmed() )
							  .toStdString() );
		}
	}
}

UrlCatcher* GuiTestHelper::getUrls() const
{
	return m_pUrlCatcher.get();
}

void GuiTestHelper::hideWindows()
{
	auto pHydrogenApp = getHydrogenApp();
	auto pMainForm = getMainForm();

	if ( pMainForm->isFullScreen() ) {
		pMainForm->showNormal();
	}
	// Toggled through HydrogenApp, which keeps menu and toolbar in sync.
	if ( pHydrogenApp->getPlaylistEditor()->isVisible() ) {
		pHydrogenApp->showPlaylistEditor();
	}
	if ( pHydrogenApp->getDirector()->isVisible() ) {
		pHydrogenApp->showDirector();
	}
	if ( pHydrogenApp->getMixer()->isVisible() ) {
		pHydrogenApp->showMixer( false );
	}
	if ( pHydrogenApp->getRack()->isVisible() ) {
		pHydrogenApp->showRack( false );
	}
	// Through the toolbar, which keeps its button in sync.
	auto pMainToolBar = pHydrogenApp->getMainToolBar();
	if ( pMainToolBar->getMidiControlDialog()->isVisible() ) {
		pMainToolBar->setMidiControlDialogVisible( false );
	}
	// Info windows and undo histories have no toggle.
	for ( auto* pWidget : QApplication::topLevelWidgets() ) {
		if ( pWidget != pMainForm && pWidget->isVisible() &&
			 ( qobject_cast<QUndoView*>( pWidget ) != nullptr ||
			   qobject_cast<AudioEngineInfoForm*>( pWidget ) != nullptr ||
			   qobject_cast<FilesystemInfoForm*>( pWidget ) != nullptr ) ) {
			pWidget->hide();
		}
	}
	waitForEvents();
}
