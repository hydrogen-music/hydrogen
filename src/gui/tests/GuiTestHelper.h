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

#ifndef H2C_GUI_TEST_HELPER_H
#define H2C_GUI_TEST_HELPER_H

#include <functional>
#include <memory>

#include <QApplication>
#include <QKeySequence>
#include <QMessageBox>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <core/Preferences/Shortcuts.h>
#include <core/SoundLibrary/SoundLibraryInfo.h>

#include "ScriptedDialogProvider.h"

class GuiSession;
class HydrogenApp;
class MainForm;
class ScriptedDialogProvider;
class UrlCatcher;

QT_BEGIN_NAMESPACE
class QUndoStack;
QT_END_NAMESPACE

namespace H2Core {
class Hydrogen;
class Song;
}  // namespace H2Core

/** Access to the GUI under test and the helpers shared by all in-process GUI
 * test suites (ADR 0041).
 *
 * There is a single GUI per test process. It is created by the runner in
 * `main.cpp` and returned to a known state before each test by
 * GuiTestFixture. */
class GuiTestHelper {
   public:
	/** Default timeout of waitUntil() in milliseconds. */
	static constexpr int nDefaultTimeoutMs = 5000;

	/** @a sTestSongPath is a writable copy of #getTestSongSource() the GUI
	 * was started with. */
	static void
	createInstance( GuiSession* pSession, const QString& sTestSongPath );
	static GuiTestHelper* get_instance();
	static void destroyInstance();
	~GuiTestHelper();

	MainForm* getMainForm() const;
	HydrogenApp* getHydrogenApp() const;
	H2Core::Hydrogen* getHydrogen() const;
	std::shared_ptr<H2Core::Song> getSong() const;
	QUndoStack* getUndoStack() const;
	/** Answers the modal dialogs shown during a test. */
	ScriptedDialogProvider* getDialogs() const;

	/** Fails the current test if a dialog was not expected or was not
	 * answered as expected. With @a bRequireAllShown, expected dialogs that
	 * were not shown fail it as well. Clears the dialog state either way so
	 * a failure does not spill into the next test. */
	void checkDialogs( bool bRequireAllShown );

	/** Song in the source tree the tests start from. */
	static QString getTestSongSource();
	/** Writable copy of #getTestSongSource() loaded before each test.
	 * Tests may save it without touching the source tree. */
	QString getTestSongPath() const;

	/** Copies #getTestSongSource() to @a sTargetPath, replacing an existing
	 * file. */
	static bool copyTestSong( const QString& sTargetPath );

	/** Returns the GUI to its initial state: default shortcuts, stopped
	 * transport, a fresh copy of the test song, first pattern and
	 * instrument selected, empty undo stack. */
	void resetState();

	/** Processes pending Qt events, deferred deletions, and the events of
	 * the core EventQueue, which the GUI otherwise only reads on a timer.
	 * Use it after each synchronous interaction. For effects that complete
	 * on other threads, use waitUntil(). */
	void waitForEvents();

	/** Calls waitForEvents() until @a predicate holds. Fails the current
	 * test with @a sWhat if it does not within @a nTimeoutMs. */
	void waitUntil(
		const std::function<bool()>& predicate,
		const QString& sWhat,
		int nTimeoutMs = nDefaultTimeoutMs
	);

	/** Binds @a keySequence to @a action and to nothing else. Bindings are
	 * reset before each test.
	 *
	 * The change is announced the way the Preferences dialog does, so menu
	 * entries showing the key are updated as well. */
	void bindShortcut(
		H2Core::Shortcuts::Action action,
		const QKeySequence& keySequence
	);

	/** Announces changes made to the shortcuts of the Preferences, the way
	 * the Preferences dialog does, so the GUI picks them up. */
	void applyShortcutChanges();

	/** Sends @a keySequence to @a pTarget (the main window by default) the
	 * way a user would type it, so it passes the same event filters and
	 * shortcut handling as a real key press, and calls waitForEvents()
	 * afterwards. The window of @a pTarget is activated first, since
	 * shortcuts of menu entries only fire in the active window. Fails if an
	 * unexpected dialog was shown meanwhile. */
	void press( const QKeySequence& keySequence, QWidget* pTarget = nullptr );

	/** Key used by trigger(). No default shortcut uses it. */
	static QKeySequence getTriggerKey();
	/** Binds @a action to #getTriggerKey() and presses it in @a pTarget. */
	void trigger( H2Core::Shortcuts::Action action, QWidget* pTarget = nullptr );

	/** Expects one input dialog per entry of @a inputs, in order, as shown
	 * for shortcuts taking arguments. Each entry is typed into its dialog
	 * and confirmed with Enter, so the dialog's own input validation
	 * decides whether it is accepted. */
	void expectInputs( const QStringList& inputs );
	/** Expects a file dialog and accepts it with @a sPath selected. */
	void expectFile( const QString& sPath );
	/** Expects a dialog of type @a T and rejects it. */
	template <typename T>
	void expectCanceled();
	/** Expects a message box with custom buttons and clicks the one of
	 * @a role. Fails if there is none. */
	void expectButton( QMessageBox::ButtonRole role );

	/** Independent copy of the current song, for comparing a state before
	 * and after an action. */
	std::shared_ptr<H2Core::Song> snapshotSong() const;

	/** Undoes all steps on the undo stack and returns their number. */
	int undoAll();
	/** Redoes all undone steps and returns their number. */
	int redoAll();
	/** Checks that the undo stack holds @a nSteps steps, that undoing them
	 * restores @a pBefore and that redoing them restores @a pAfter, as
	 * compared by assertSavedSongEqual(). */
	void checkUndoRedo(
		int nSteps,
		std::shared_ptr<H2Core::Song> pBefore,
		std::shared_ptr<H2Core::Song> pAfter
	);
	/** Fails unless both songs would be saved to the same file. Unlike
	 * RoundTripAssertions, this ignores runtime identifiers, which undo and
	 * redo do not keep. */
	static void assertSavedSongEqual(
		std::shared_ptr<H2Core::Song> pActual,
		std::shared_ptr<H2Core::Song> pExpected,
		const QString& sWhat
	);

	/** Catches URLs the GUI opens. Installed for the whole test run. */
	UrlCatcher* getUrls() const;

	/** Returns the only top-level widget of type @a T, or nullptr. */
	template <typename T>
	T* findTopLevel() const;

   private:
	GuiTestHelper( GuiSession* pSession, const QString& sTestSongPath );

	static GuiTestHelper* m_pInstance;

	GuiSession* m_pSession;
	QString m_sTestSongPath;
	/** Hides all windows a test may have shown. */
	void hideWindows();

	/** Shortcuts as configured right after startup. */
	std::shared_ptr<H2Core::Shortcuts> m_pInitialShortcuts;
	unsigned m_nInitialLogLevel;
	bool m_bInitialUseMetronome;
	bool m_bInitialShowAutomationArea;
	bool m_bInitialShowPlaybackTrack;
	QString m_sInitialDefaultEditor;
	/** Shortcuts bring tabs of the Rack and the sound library to the
	 * front. */
	int m_nInitialRackTab;
	H2Core::SoundLibraryInfo::Type m_initialLibraryType;
	std::unique_ptr<UrlCatcher> m_pUrlCatcher;
};

template <typename T>
void GuiTestHelper::expectCanceled()
{
	getDialogs()->expectDialog<T>( []( T* pDialog ) {
		pDialog->reject();
		return static_cast<int>( QDialog::Rejected );
	} );
}

template <typename T>
T* GuiTestHelper::findTopLevel() const
{
	T* pFound = nullptr;
	for ( auto* pWidget : QApplication::topLevelWidgets() ) {
		if ( auto* pTyped = qobject_cast<T*>( pWidget ) ) {
			if ( pFound != nullptr ) {
				return nullptr;
			}
			pFound = pTyped;
		}
	}
	return pFound;
}

#endif	// H2C_GUI_TEST_HELPER_H
