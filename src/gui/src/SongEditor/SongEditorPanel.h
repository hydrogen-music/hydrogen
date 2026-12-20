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

#ifndef H2C_SONG_EDITOR_PANEL_H
#define H2C_SONG_EDITOR_PANEL_H


#include "../EventListener.h"
#include <core/Object.h>
#include <core/Basics/Pattern.h>

#include <QtGui>
#include <QtWidgets>

#include "Widgets/Button.h"
#include "Widgets/EditorDefs.h"

class AutomationPathView;
class Button;
class Fader;
class LCDCombo;
class MidiLearnableToolButton;
class MuteButton;
class PlaybackTrackWaveDisplay;
class SongEditor;
class SongEditorPatternList;
class SongEditorPositionRuler;
class WidgetWithInput;

/** \ingroup docGUI*/
class SongEditorPanel : public QWidget,
						public EventListener,
						public H2Core::Object<SongEditorPanel>
{
	H2_OBJECT(SongEditorPanel)
	Q_OBJECT

	public:
	 static constexpr int nButtonMainHeight = 25;
	 static constexpr int nButtonToolHeight = 23;
	 static constexpr int nButtonWidth = 32;
	 static constexpr int nHeaderWidgetHeight = 50;
	 static constexpr int nScalingPlaybackTrack = 85;

	 explicit SongEditorPanel( QWidget* parent );
	 ~SongEditorPanel();

	 SongEditor* getSongEditor() const { return m_pSongEditor; }
	 SongEditorPatternList* getSongEditorPatternList() const
	 {
		 return m_pPatternList; }
		SongEditorPositionRuler* getSongEditorPositionRuler() const { return m_pPositionRuler; }
		AutomationPathView* getAutomationPathView() const { return m_pAutomationPathView; }
	PlaybackTrackWaveDisplay* getPlaybackTrackWaveDisplay() const { return m_pPlaybackTrackWaveDisplay; }

		void ensureCursorIsVisible();
		void updateEditors( Editor::Update update );

		void showPlaybackTrack( bool bVisible );
		void updateAutomationPathVisibility();
		void updatePlaybackTrack();

		/**
		 * Turns the background color of #m_pPatternEditorLockedBtn red
		 * temporarily to signal the user her last action was not permitted.
		 */
		void highlightPatternEditorLocked();

		/** Activates or deactivates the Timeline as one undo step, as its
		 * button does. Nothing happens while the button is disabled, e.g.
		 * in pattern mode. */
		void toggleTimeline();

		/** Act like the widgets of the playback track. Nothing happens
		 * while a widget is disabled, e.g. in pattern mode or without a
		 * playback track. Loading, deleting, muting and changing the
		 * volume are undoable. */
		void loadPlaybackTrack();
		/** Replaces the playback track by the sample @a sPath as one undo
		 * step. Used after the file browser and by dropping a file. */
		void loadPlaybackTrackFile( const QString& sPath );
		void deletePlaybackTrack();
		void editPlaybackTrack();
		void togglePlaybackTrackMute();
		/** Consecutive steps are merged into one undo step, like dragging
		 * the fader. */
		void stepPlaybackTrackVolume( int nSteps );

		/** Open the tag / tempo marker dialog at the column of the cursor,
		 * as their buttons do. Nothing happens while a button is
		 * disabled. */
		void editTag();
		void editTempoMarker();
		/** Asks for confirmation and removes all patterns from the song as
		 * one undo step. */
		void clearSequence();
		/** Switches the pattern mode as one undo step, as its buttons do.
		 * Nothing happens in song mode or if @a mode is already active. */
		void setPatternMode( H2Core::Song::PatternMode mode );
		/** Locks or unlocks the pattern editor as one undo step, as its
		 * button does. Nothing happens in pattern mode. */
		void togglePatternEditorLocked();
		/** Widens / narrows the cells of the song editor grid within its
		 * limits, as the zoom buttons do. */
		void zoomIn();
		void zoomOut();

		/** @returns `true` in case any of the child editors or sidebar has
		 * focus.*/
		bool hasSongEditorFocus() const;

	static void addNewPattern();

		// Implements EventListener interface
		/** Updates the associated buttons if the action mode was
		 * changed within the core.
		 *
		 * \param nValue 0 - select mode and 1 - draw mode.
		 */
		virtual void gridCellToggledEvent() override;
		virtual void jackTimebaseStateChangedEvent( int nState ) override;
		virtual void midiClockActivationEvent() override;
		virtual void nextPatternsChangedEvent() override;
		virtual void patternEditorLockedEvent() override;
		virtual void patternChangedEvent() override;
		virtual void patternIsModifiedEvent() override;
		virtual void playbackTrackChangedEvent() override;
		virtual void playbackTrackParameterChangedEvent() override;
		virtual void playingPatternsChangedEvent() override;
		virtual void relocationEvent() override;
		virtual void selectedPatternChangedEvent() override;
		virtual void songModeActivationEvent() override;
		virtual void songSizeChangedEvent() override;
		virtual void stackedModeActivationEvent( int ) override;
		virtual void stateChangedEvent( const H2Core::AudioEngine::State& ) override;
		virtual void tempoChangedEvent( int ) override;
		virtual void timelineActivationEvent() override;
		virtual void timelineUpdateEvent( int ) override;
		void updatePreferencesEvent( int ) override;
		virtual void updateSongEvent( int ) override;

	public slots:
		void onPreferencesChanged( const H2Core::Preferences::Changes& changes );
		void toggleAutomationAreaVisibility();


	private slots:
		void vScrollTo( int value );
		void hScrollTo( int value );

		void updatePlaybackFaderPeaks();
		void updatePlayHeadPosition();

		void faderChanged( WidgetWithInput* pRef );

	private:
		virtual void resizeEvent( QResizeEvent *ev ) override;
		void setGridWidth( int nWidth );
		/** Closes the playback-track volume-drag undo context (ADR 0027 /
		 * T4.5) when the pointer leaves the panel. */
		virtual void leaveEvent( QEvent* ev ) override;

		void resyncExternalScrollBar();

		void updateIcons();
		void updateJacktimebaseState();
		void updatePatternEditorLocked();
		void updatePatternMode();
		void updateStyleSheet();
		void updateTimeline();
        void updateWidth();

		static const int			m_nPatternListWidth = 200;
									
		QScrollArea*				m_pEditorScrollView;
		QScrollArea*				m_pPatternListScrollView;
		QScrollArea*				m_pPositionRulerScrollView;
		QScrollArea*				m_pPlaybackTrackScrollView;
									
		QScrollBar *				m_pVScrollBar;
		QScrollBar *				m_pHScrollBar;
									
		QScrollArea*				m_pAutomationPathScrollView;
									
		SongEditor*					m_pSongEditor;
		SongEditorPatternList *		m_pPatternList;
		SongEditorPositionRuler *	m_pPositionRuler;
		PlaybackTrackWaveDisplay*	m_pPlaybackTrackWaveDisplay;

		QWidget* m_pTimelineToolBarContainer;
        QToolBar* m_pTimelineToolBar;
		QToolButton* m_pEnableTimelineButton;
        QToolButton* m_pTagButton;
        QToolButton* m_pTempoMarkerButton;

		QWidget* m_pPlaybackTrackSidebar;
        QToolBar* m_pPlaybackTrackToolBar;
		Fader* m_pPlaybackTrackFader;
		QToolButton* m_pLoadPlaybackTrackButton;
		QToolButton* m_pDeletePlaybackTrackButton;
		QToolButton* m_pEditPlaybackTrackButton;
		MuteButton* m_pMutePlaybackTrackButton;

        QWidget* m_pSongEditorToolBarContainer;
		QToolBar*					m_pSongEditorToolBar;
		QToolButton*					m_pClearButton;
		QToolButton*					m_pNewPatternButton;
		MidiLearnableToolButton*	m_pSinglePatternModeButton;
		MidiLearnableToolButton*	m_pStackedPatternModeButton;
		MidiLearnableToolButton*	m_pPatternEditorLockedButton;

		QTimer*						m_pHighlightLockedTimer;
		QTimer*						m_pTimer;
		
		AutomationPathView *		m_pAutomationPathView;
		LCDCombo*					m_pAutomationCombo;
};

#endif
