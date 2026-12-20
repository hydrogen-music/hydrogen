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

#ifndef H2C_GUI_SESSION_H
#define H2C_GUI_SESSION_H

#include <functional>
#include <memory>

#include <QString>
#include <QtGlobal>

class MainForm;

QT_BEGIN_NAMESPACE
class QApplication;
QT_END_NAMESPACE

namespace H2Core {
class Hydrogen;
class Preferences;
}  // namespace H2Core

/** Builds and tears down the engine and the main window (ADR 0041).
 *
 * Shared by `main()` and the in-process GUI tests so both run the same
 * startup sequence. Bootstrapping the logger, the filesystem and the
 * Preferences as well as creating the QApplication is left to the caller,
 * since the shipped binary and the tests need different setups there
 * (command line, translations and splash screen vs. transient data
 * folders). */
class GuiSession {
   public:
	struct Options {
		QString sSongFileName;
		QString sPlaylistFileName;
		/** Empty: standalone. Otherwise the IPC endpoint of the headless
		 * engine the GUI mirrors (ADR 0016). */
		QString sConnectViaIpcEndpoint;
		/** Drumkit applied once the GUI is fully set up. Ignored when
		 * connecting via IPC. */
		QString sDrumkitToLoad;
		/** -1 disables OSC. */
		int nOscPort = -1;
		/** Process name passed to the NSM client. */
		QString sProcessName;
		/** Called right after the main window was shown and before the
		 * engine is marked fully operational (splash screen, forwarding of
		 * pending file open events). */
		std::function<void( MainForm* )> onMainFormShown;
		/** Called once the drumkit from #sDrumkitToLoad was applied and
		 * before the song modification flag is reset (shot lists). */
		std::function<void( MainForm* )> onGuiReady;
	};

	enum class StartResult {
		Ok,
		/** The headless engine at Options::sConnectViaIpcEndpoint could not
		 * be reached. The error is already logged and nothing has to be
		 * torn down. */
		IpcConnectionFailed
	};

	/** Applies the Preferences to the application (font, style, palette,
	 * icon) and injects the platform-dependent default shortcuts. Must be
	 * called after the QApplication was created and before start(). */
	static void setUpApplication(
		QApplication* pApp,
		const std::shared_ptr<H2Core::Preferences>& pPref
	);

	GuiSession(
		QApplication* pApp,
		std::shared_ptr<H2Core::Preferences> pPref,
		Options options
	);
	/** Calls stop(). */
	~GuiSession();

	GuiSession( const GuiSession& ) = delete;
	GuiSession& operator=( const GuiSession& ) = delete;

	/** Creates the engine (standalone or IPC mirror), `HydrogenApp` and
	 * `MainForm` and shows the latter. Must only be called once. */
	StartResult start();

	/** Deletes `MainForm`, which in turn deletes `HydrogenApp` and the
	 * engine. Does nothing if start() did not succeed or stop() was already
	 * called. The Preferences are not saved. */
	void stop();

	MainForm* getMainForm() const { return m_pMainForm; }
	H2Core::Hydrogen* getHydrogen() const { return m_pHydrogen; }

   private:
	void loadDrumkit();
	void resetSongModified();

	QApplication* m_pApp;
	std::shared_ptr<H2Core::Preferences> m_pPref;
	Options m_options;
	bool m_bStarted;
	H2Core::Hydrogen* m_pHydrogen;
	MainForm* m_pMainForm;
};

#endif	// H2C_GUI_SESSION_H
