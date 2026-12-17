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

#ifndef H2C_SHORTCUT_HANDLER_H
#define H2C_SHORTCUT_HANDLER_H

#include <core/Object.h>
#include <core/Preferences/KeySequence.h>
#include <core/Preferences/Preferences.h>
#include <core/Preferences/Shortcuts.h>

#include <QKeySequence>
#include <QObject>
#include <QPointer>
#include <QString>

#include <vector>

class ComponentView;

QT_BEGIN_NAMESPACE
class QAction;
class QKeyEvent;
QT_END_NAMESPACE

/** Pre-supplied arguments for a shortcut action (ADR 0033).
 *
 * Empty strings for 0-arg actions. The production path fills these from
 * InputCaptureDialog; the test path (EditorPathExerciser) fills them from
 * predefined safe values. */
struct ShortcutArgs {
	QString sArg1;
	QString sArg2;
	QString sArg3;
	QString sArg4;
};

/** Maps key presses to #H2Core::Shortcuts::Action and executes them
 * (proposal 0007, Phase 0a). Owned by #HydrogenApp.
 *
 * It also shows the keys bound to actions in menus, see bind().
 *
 * \ingroup docGUI */
class ShortcutHandler : public QObject,
						public H2Core::Object<ShortcutHandler> {
	H2_OBJECT( ShortcutHandler )
	Q_OBJECT

   public:
	/** Where a #QAction passed to bind() is shown. */
	enum class Scope {
		/** Menu bar entry. Qt fires it while its window is active. */
		Window,
		/** Entry of a context menu. While the menu is open, the key
		 * triggers the entry like a click, acting on what the menu was
		 * opened on. Elsewhere, handleKeyEvent() dispatches it. */
		ContextMenu
	};

	explicit ShortcutHandler( QObject* pParent );
	~ShortcutHandler();

	/**
	 * Maps an incoming @a pKeyEvent to actions via #H2Core::Shortcuts and
	 * executes them. Arguments are asked for using InputCaptureDialog.
	 *
	 * @param pQObject Object the key event was sent to.
	 * @return Indicates whether or not key event was consumed. If
	 *   not, it will be passed on to other widgets.
	 */
	bool handleKeyEvent( QObject* pQObject, QKeyEvent* pKeyEvent );

	/** Executes a shortcut action with pre-supplied arguments (ADR 0033).
	 *
	 * This is the action-execution half of handleKeyEvent, so the
	 * EditorPathExerciser can dispatch actions without popping
	 * InputCaptureDialog. The production path (handleKeyEvent) fills
	 * \a args from the dialog, then calls this; the test path fills \a args
	 * from predefined safe values. */
	void executeShortcut( H2Core::Shortcuts::Action action,
						  const ShortcutArgs& args,
						  QObject* pQObject = nullptr );

	/** Shows the key sequence of @a action on @a pAction and keeps it up to
	 * date when the shortcuts change. @a pAction may be deleted at any
	 * time. */
	void bind( QAction* pAction, H2Core::Shortcuts::Action action,
			   Scope scope = Scope::Window );

	/** Converts a core key sequence into a QKeySequence at the GUI
	 * boundary. */
	static QKeySequence toQKeySequence(
		const H2Core::KeySequence& keySequence ) {
		return QKeySequence( keySequence[ 0 ], keySequence[ 1 ],
							 keySequence[ 2 ], keySequence[ 3 ] );
	}

	/** Converts a QKeySequence into a core key sequence at the GUI
	 * boundary. */
	static H2Core::KeySequence fromQKeySequence(
		const QKeySequence& keySequence ) {
		H2Core::KeySequence core;
		for ( int ii = 0; ii < keySequence.count(); ++ii ) {
#if QT_VERSION >= QT_VERSION_CHECK( 6, 0, 0 )
			// Qt 6 returns QKeyCombination from operator[].
			core.setKey( ii, keySequence[ ii ].toCombined() );
#else
			core.setKey( ii, keySequence[ ii ] );
#endif
		}
		return core;
	}

   public slots:
	void onPreferencesChanged( const H2Core::Preferences::Changes& changes );

   protected:
	/** Triggers context menu entries passed to bind() by their keys while
	 * their menu is open. */
	bool eventFilter( QObject* pWatched, QEvent* pEvent ) override;

   private:
	struct Binding {
		QPointer<QAction> pAction;
		H2Core::Shortcuts::Action action;
	};

	static void applyKeySequence( QAction* pAction,
								  H2Core::Shortcuts::Action action );
	static H2Core::KeySequence keySequenceOf( const QKeyEvent* pKeyEvent );
	/** Drops bindings of deleted actions. */
	void pruneBindings();

	/** Asks the user for the arguments of @a action.
	 *
	 * @return `false` in case the user canceled or the arguments do not
	 *   address an existing element. */
	bool captureArgs( H2Core::Shortcuts::Action action,
					  const H2Core::Shortcuts::ActionInfo& info,
					  ShortcutArgs* pArgs );

	// One per #H2Core::Shortcuts::Category.

	/** Transport, tempo and the toolbar buttons, as well as transport
	 * actions without a widget of their own. */
	void executeMainToolBar( H2Core::Shortcuts::Action action );
	void executeMixer( H2Core::Shortcuts::Action action );
	void executeSoundLibrary( H2Core::Shortcuts::Action action );
	/** Settings of the BeatCounter in the main toolbar. */
	void stepBeatCounter( H2Core::Shortcuts::Action action );
	void executeCommand1Args( H2Core::Shortcuts::Action action,
							  const ShortcutArgs& args );
	void executeCommand2Args( H2Core::Shortcuts::Action action,
							  const ShortcutArgs& args );
	void executeCommandManyArgs( H2Core::Shortcuts::Action action,
								 const ShortcutArgs& args );
	void executeVirtualKeyboard( H2Core::Shortcuts::Action action );
	void executeMainMenu( H2Core::Shortcuts::Action action );
	void executePlaylistEditor( H2Core::Shortcuts::Action action );
	/** Acts on the selection of the visible editor or, if there is none,
	 * on the note at its keyboard cursor. */
	void executePatternEditor( H2Core::Shortcuts::Action action );
	/** The pattern list actions act on the selected pattern, as the popup
	 * of the pattern list does on the pattern it was opened on.
	 * @a pQObject received the key event. */
	void executeSongEditor( H2Core::Shortcuts::Action action,
							QObject* pQObject );
	/** Acts on the current component of the component editor. */
	void executeComponentEditor( H2Core::Shortcuts::Action action );
	/** Properties of the selected instrument. */
	void executeInstrumentEditor( H2Core::Shortcuts::Action action );
	/** Toolbar actions of the view of the current component. */
	void executeComponentView( H2Core::Shortcuts::Action action,
							   ComponentView* pView );

	/**
	 * Relocates to current position of the cursor and starts
	 * playback if the transport isn't rolling yet.
	 *
	 * If triggered while focusing the song editor, the song will
	 * be set to H2Core::Song::SONE_MODE. Similarly,
	 * H2Core::Song::PATTERN_MODE will be activated if triggered
	 * in the pattern editor of note properties ruler.
	 *
	 * \param pObject Used to determine the focused part of the
	 * application.
	 */
	static void startPlaybackAtCursor( QObject* pObject );

	std::vector<Binding> m_bindings;
};

#endif	// H2C_SHORTCUT_HANDLER_H
