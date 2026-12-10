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

#include <QKeySequence>
#include <QString>

#include <core/Preferences/Shortcuts.h>

class GuiSession;
class HydrogenApp;
class MainForm;
class ScriptedDialogProvider;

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
	 * reset before each test. */
	void bindShortcut(
		H2Core::Shortcuts::Action action,
		const QKeySequence& keySequence
	);

	/** Sends @a keySequence to the main window the way a user would type
	 * it, so it passes the same event filters and shortcut handling as a
	 * real key press, and calls waitForEvents() afterwards. Fails if an
	 * unexpected dialog was shown meanwhile. */
	void press( const QKeySequence& keySequence );

   private:
	GuiTestHelper( GuiSession* pSession, const QString& sTestSongPath );

	static GuiTestHelper* m_pInstance;

	GuiSession* m_pSession;
	QString m_sTestSongPath;
	/** Shortcuts as configured right after startup. */
	std::shared_ptr<H2Core::Shortcuts> m_pInitialShortcuts;
};

#endif	// H2C_GUI_TEST_HELPER_H
