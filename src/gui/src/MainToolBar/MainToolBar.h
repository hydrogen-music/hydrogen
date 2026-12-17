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

#ifndef H2C_MAIN_TOOL_BAR_H
#define H2C_MAIN_TOOL_BAR_H

#include <memory>
#include <QtGui>
#include <QtWidgets>

#include <core/Basics/Song.h>
#include <core/Object.h>
#include <core/Preferences/Preferences.h>

#include "../EventListener.h"
#include "../Widgets/EditorDefs.h"
#include "../Widgets/WidgetWithScalableFont.h"

class BpmSpinBox;
class BpmTap;
class Button;
class ClickableLabel;
class LCDSpinBox;
class LCDDisplay;
class LED;
class MidiControlButton;
class MidiControlDialog;
class MidiLearnableToolButton;

namespace H2Core {
	class MidiAction;
}

/** \ingroup docGUI*/
class MainToolBar : public QToolBar,
					protected WidgetWithScalableFont<5, 6, 7>,
					public EventListener,
					public H2Core::Object<MainToolBar> {
	H2_OBJECT( MainToolBar )
	Q_OBJECT
   public:
	static constexpr int nBorder = 1;
	static constexpr int nFontSize = 20;
	static constexpr int nHeight = 40;
	static constexpr int nMargin = 3;
	static constexpr int nSpacing = 2;
	static constexpr int nSeparatorHeight = 30;
	static constexpr int nSeparatorMargin = 3;
	static constexpr int nSeparatorWidth = 1;
	/** Minimum width reserved for the time display; it grows with the
	 *	digit cells of the "Item font" selected in the Preferences. */
	static constexpr int nTimeDisplayMinWidth = 146;
	static constexpr int nWidgetHeight =
		MainToolBar::nHeight - MainToolBar::nMargin * 2;

	explicit MainToolBar( QWidget* parent );
	~MainToolBar();

	MidiControlDialog* getMidiControlDialog() const;

	void setMidiControlDialogVisible( bool bVisible );
	/** Unlike all other widgets we have provide visibility buttons for,
	 * #PreferencesDialog is a transient widget we can not check visibility
	 * on. */
	void setPreferencesVisibilityState( bool bChecked );
	void updateActions();
	void updateInput();
	void updateIpcConnectionState();
	/** Deactivates the transport controls the host owns when the editor
	 * is attached to a plugin-host engine (ADR 0026). */
	void updatePluginHostGating();

	Editor::Input getInput() const;
	void setInput( Editor::Input input );

	BpmTap* getBpmTap() const;

	/** Pushes an undo step changing the mode, unless @a mode is already
	 * active. */
	void setSongMode( H2Core::Song::Mode mode );
	/** Does nothing while the Rubber Band CLI is not found. Its button is
	 * hidden then. */
	void toggleRubberBandBatchMode();
	/** Does nothing unless Hydrogen runs in connect-via-IPC mode. */
	void toggleIpcConnection();

	/** Starts playback, after a count-in for @a bCountIn, like the play
	 * button. Does nothing while playing. */
	void startPlayback( bool bCountIn );
	/** Stops playback at the current position, like the play button while
	 * playing. Aborts a count-in. */
	void pausePlayback();
	/** Stops playback and returns to the start, like the stop button. */
	void stopPlayback();
	/** Returns to the start without stopping. */
	void jumpToStart();
	/** Like the fast forward and rewind buttons, only in song mode. Beyond
	 * the last bar, the song wraps with loop mode and stops without. */
	void jumpBarForward();
	void jumpBarBackward();
	/** Like the record button: does nothing while playing. */
	void setRecordMode( bool bActivate );
	/** Through the BPM spin box, which pushes the undo step. Consecutive
	 * changes are merged. Does nothing while the spin box is read-only. */
	void setBpm( double fBpm );
	void stepBpm( double fDelta );
	void setMetronome( bool bActive );
	/** Pushes an undo step, unless the loop mode is already set. Unlike its
	 * button, this works in pattern mode as well. */
	void setLoopMode( bool bActivate );
	/** Warn without JACK, like their buttons. */
	void toggleJackTransport();
	void toggleJackTimebase();

	void audioDriverChangedEvent() override;
	void beatCounterEvent() override;
	void jackTimebaseStateChangedEvent( int nState ) override;
	void jackTransportActivationEvent() override;
	void loopModeActivationEvent() override;
	void midiClockActivationEvent() override;
	void metronomeEvent( int ) override;
	void recordingModeChangedEvent() override;
	void songModeActivationEvent() override;
	void stateChangedEvent( const H2Core::AudioEngine::State& ) override;
	void tempoChangedEvent( int nValue ) override;
	void timelineActivationEvent() override;
	void updateSongEvent( int nValue ) override;

   public slots:
	void onPreferencesChanged( const H2Core::Preferences::Changes& changes );

   private slots:
	void playBtnClicked();
	void bpmChanged( double );

	void updateTime();

   private:
	static bool isRubberBandAvailable();
	void setRubberBandBatchMode( bool bActivate );
	void updateIcons();
	void updateStyleSheet();

	QAction* m_pSelectAction;
	QAction* m_pDrawAction;

	LCDDisplay* m_pTimeDisplay;

	QToolButton* m_pIpcConnectionButton;
	MidiLearnableToolButton* m_pRwdButton;
	MidiLearnableToolButton* m_pRecButton;
	MidiLearnableToolButton* m_pPlayButton;
	QAction* m_pPlayAction;
	std::shared_ptr<H2Core::MidiAction> m_pPlayMidiAction;
	std::shared_ptr<H2Core::MidiAction> m_pCountInMidiAction;
	QAction* m_pCountInAction;
	MidiLearnableToolButton* m_pStopButton;
	MidiLearnableToolButton* m_pFfwdButton;
	QToolButton* m_pSongLoopButton;

	QAction* m_pSongModeAction;
	QAction* m_pPatternModeAction;

	MidiLearnableToolButton* m_pMetronomeButton;
	BpmSpinBox* m_pBpmSpinBox;

	BpmTap* m_pBpmTap;

	QAction* m_pRubberBandAction;
	QAction* m_pRubberBandSeparator;

	QAction* m_pJackTransportAction;
	QAction* m_pJackTimebaseAction;
	MidiLearnableToolButton* m_pJackTimebaseButton;
	MidiControlDialog* m_pMidiControlDialog;
	QAction* m_pJackSeparator;

	MidiControlButton* m_pMidiControlButton;

	QAction* m_pShowPlaylistEditorAction;
	QAction* m_pShowDirectorAction;
	QAction* m_pShowMixerAction;
	QAction* m_pShowRackAction;
	QAction* m_pShowPreferencesAction;
	QAction* m_pShowAutomationAction;
	QAction* m_pShowPlaybackTrackAction;

	QTimer* m_pTimer;

	void updateBpmSpinBox();
	void updateJackTransport();
	void updateJackTimebase();
	void updateLoopMode();
	void updateRecordMode();
	void updateSongMode();
	void updateTransportControl();

	QString m_sLCDBPMSpinboxToolTip;
	QString m_sLCDBPMSpinboxTimelineToolTip;
	QString m_sLCDBPMSpinboxJackTimebaseToolTip;

	Editor::Input m_input;
};

inline MidiControlDialog* MainToolBar::getMidiControlDialog() const
{
	return m_pMidiControlDialog;
}

inline BpmTap* MainToolBar::getBpmTap() const
{
	return m_pBpmTap;
}

inline Editor::Input MainToolBar::getInput() const
{
	return m_input;
}

#endif
