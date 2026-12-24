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
 * along with this program. If not, see 
https://www.gnu.org/licenses
 *
 */

#include "MainToolBar.h"

#include "BpmSpinBox.h"
#include "BpmTap.h"
#include "MidiControlButton.h"
#include "MidiControlDialog.h"
#include <core/CommonStrings.h>
#include "../Director.h"
#include "../HydrogenApp.h"
#include "../Rack/Rack.h"
#include "../Mixer/Mixer.h"
#include "../PlaylistEditor/PlaylistEditor.h"
#include "../Skin.h"
#include "../SongEditor/PlaybackTrackWaveDisplay.h"
#include "../SongEditor/SongEditorPanel.h"
#include "../DialogProvider.h"
#include "../Widgets/AutomationPathView.h"
#include "../Widgets/LCDDisplay.h"
#include "../Widgets/LCDSpinBox.h"
#include "../Widgets/MidiLearnableToolButton.h"
#include "../UndoActions.h"

#include <core/AudioEngine/AudioEngine.h>
#include <core/AudioEngine/Transport.h>
#include <core/Basics/Drumkit.h>
#include <core/Basics/Event.h>
#include <core/Basics/Song.h>
#include <core/CoreActionController.h>
#include <core/EventQueue.h>
#include <core/IO/JackDriver.h>
#include <core/Midi/MidiAction.h>
#include <core/Hydrogen.h>

using namespace H2Core;

MainToolBar::MainToolBar( QWidget* pParent )
	: QToolBar( pParent ), m_input( Editor::Input::Select )
{
	const auto pPref = HydrogenApp::pPreferences();
	const auto pSong = HydrogenApp::pEngine()->getSong();
	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();

	setFixedHeight( MainToolBar::nHeight );
	setMinimumWidth( HydrogenApp::nMinimumWidth );
	setFocusPolicy( Qt::ClickFocus );
	setObjectName( "MainToolBar" );

	const int nButtonHeight = MainToolBar::nWidgetHeight - 2;
	const auto buttonSize = QSize(
		static_cast<int>(
			std::round( nButtonHeight * Skin::fButtonWidthHeightRatio )
		),
		nButtonHeight
	);

	auto createAction = [&]( const QString& sText ) {
		auto pAction = new QAction( this );
		pAction->setCheckable( true );
		pAction->setIconText( sText );
		pAction->setToolTip( sText );

		addAction( pAction );

		auto pButton = dynamic_cast<QToolButton*>( widgetForAction( pAction ) );
		if ( pButton != nullptr ) {
			pButton->setFixedSize( buttonSize );
		}

		return pAction;
	};

	auto createButton = [&]( const QString& sText ) {
		auto pButton = new QToolButton( this );
		pButton->setCheckable( true );
		pButton->setToolTip( sText );
		pButton->setFixedSize( buttonSize );
		pButton->setFocusPolicy( Qt::NoFocus );

		return pButton;
	};

	auto addCustomSeparator = [&]() {
		auto pContainer = new QWidget( this );
		pContainer->setFixedSize(
			MainToolBar::nSeparatorWidth + 2 * MainToolBar::nSeparatorMargin,
			MainToolBar::nHeight
		);
		auto pContainerLayout = new QHBoxLayout();
		pContainerLayout->setContentsMargins(
			MainToolBar::nSeparatorMargin, 0, MainToolBar::nSeparatorMargin, 0
		);
		pContainer->setLayout( pContainerLayout );

		auto pLine = new QWidget( pContainer );
		pLine->setFixedSize(
			MainToolBar::nSeparatorWidth, MainToolBar::nSeparatorHeight
		);
		pLine->setObjectName( "MainToolBarSeparator" );
		pContainerLayout->addWidget( pLine );

		return addWidget( pContainer );
	};

	auto createLearnableButton = [&]( const QString& sText, bool bCheckable ) {
		auto pButton = new MidiLearnableToolButton( this, sText );
		pButton->setFixedSize( buttonSize );
		pButton->setCheckable( bCheckable );

		return pButton;
	};
	////////////////////////////////////////////////////////////////////////////

	if ( HydrogenApp::isConnectViaIpcMode() ) {
		m_pIpcConnectionButton =
			createButton( tr( "Connection state to headless engine" ) );
		m_pIpcConnectionButton->setObjectName( "IpcConnectionButton" );
		connect( m_pIpcConnectionButton, &QToolButton::clicked, [&]() {
			toggleIpcConnection();
		} );
		addWidget( m_pIpcConnectionButton );

		addCustomSeparator();
	}

	////////////////////////////////////////////////////////////////////////////

	auto pInputModeGroup = new QActionGroup( this );
	pInputModeGroup->setExclusive( true );

	m_pSelectAction = createAction( pCommonStrings->getSelectModeButton() );
	m_pSelectAction->setObjectName( "PatternEditorSelectModeBtn" );
	connect( m_pSelectAction, &QAction::triggered, [&]() {
		setInput( Editor::Input::Select );
	} );
	pInputModeGroup->addAction( m_pSelectAction );

	m_pDrawAction = createAction( pCommonStrings->getDrawModeButton() );
	m_pDrawAction->setObjectName( "PatternEditorDrawModeBtn" );
	connect( m_pDrawAction, &QAction::triggered, [&]() {
		setInput( Editor::Input::Draw );
	} );
	pInputModeGroup->addAction( m_pDrawAction );

	addCustomSeparator();

	////////////////////////////////////////////////////////////////////////////
	auto pEditorGroup = new QActionGroup( this );
	pEditorGroup->setExclusive( true );

	m_pPatternModeAction = createAction( pCommonStrings->getPatternMode() );
	m_pPatternModeAction->setObjectName( "MainToolBarPatternModeButton" );
	connect( m_pPatternModeAction, &QAction::triggered, [=]() {
		setSongMode( Song::Mode::Pattern );
	} );
	pEditorGroup->addAction( m_pPatternModeAction );

	m_pSongModeAction = createAction( pCommonStrings->getSongMode() );
	m_pSongModeAction->setObjectName( "MainToolBarSongModeButton" );
	connect( m_pSongModeAction, &QAction::triggered, [=]() {
		setSongMode( Song::Mode::Song );
	} );
	pEditorGroup->addAction( m_pSongModeAction );

	addCustomSeparator();

	////////////////////////////////////////////////////////////////////////////
	// The time display ticks at 10 fps. In a proportional font every
	// digit swap changes the advance width of the string, making the
	// centered text pump (shift and breathe). The tabular digit mode
	// renders each digit centered in a fixed-width cell — sized to the
	// widest digit of the "Item font" selected in the Preferences — so
	// the rendered block stays rock-steady while keeping the user's
	// font.
	m_pTimeDisplay = new LCDDisplay(
		nullptr, QSize( MainToolBar::nTimeDisplayMinWidth,
						MainToolBar::nWidgetHeight ),
		true, false
	);
	QFont timeFont = m_pTimeDisplay->font();
	timeFont.setPixelSize( MainToolBar::nFontSize );
	m_pTimeDisplay->setFont( timeFont );
	// The pixel size is set on the QFont itself: the tabular mode takes
	// ownership of it (and pins it in its own stylesheet), while the
	// family follows the "Item font" selected in the Preferences.
	m_pTimeDisplay->setTabularDigits( true );
	// 3 px margin around the timestamp — the tabular painting honors
	// the text margins instead of the style's (wider) frame inset.
	m_pTimeDisplay->setTextMargins( 0, 0, 0, 0 );
	m_pTimeDisplay->setText( "00:00:00.000" );
	addWidget( m_pTimeDisplay );

	////////////////////////////////////////////////////////////////////////////
	// Rewind button
	m_pRwdButton = createLearnableButton( tr( "Rewind" ), false );
	m_pRwdButton->setObjectName( "MainToolBarRewindButton" );
	connect( m_pRwdButton, &QToolButton::clicked, [&]() {
		jumpBarBackward();
	} );
	m_pRwdButton->setMidiAction(
		std::make_shared<MidiAction>( MidiAction::Type::PreviousBar )
	);
	addWidget( m_pRwdButton );

	// Record button
	m_pRecButton = createLearnableButton( tr( "Record" ), true );
	m_pRecButton->setObjectName( "MainToolBarRecordButton" );
	connect( m_pRecButton, &QToolButton::clicked, [&]() {
		setRecordMode( m_pRecButton->isChecked() );
	} );
	m_pRecButton->setMidiAction(
		std::make_shared<MidiAction>( MidiAction::Type::RecordReady )
	);
	addWidget( m_pRecButton );

	// Play button
	m_pPlayButton = createLearnableButton( tr( "Play/ Pause" ), true );
	m_pPlayButton->setObjectName( "MainToolBarPlayButton" );
	connect( m_pPlayButton, &QToolButton::clicked, [&]() {
		playBtnClicked();
	} );

	m_pPlayMidiAction =
		std::make_shared<MidiAction>( MidiAction::Type::PlayPauseToggle );
	m_pPlayAction = new QAction( this );
	m_pPlayAction->setCheckable( true );
	m_pPlayAction->setText( tr( "Play/ Pause" ) );
	connect( m_pPlayAction, &QAction::triggered, [=]() {
		auto pPref = HydrogenApp::pPreferences();
		if ( pPref->getCountIn() ) {
			pPref->setCountIn( false );
		}
		if ( m_pPlayButton->defaultAction() != m_pPlayAction ) {
			m_pPlayButton->setDefaultAction( m_pPlayAction );
		}
		m_pPlayButton->setMidiAction( m_pPlayMidiAction );
		updateTransportControl();
	} );
	m_pCountInMidiAction =
		std::make_shared<MidiAction>( MidiAction::Type::PlayPauseToggle );
	m_pCountInAction = new QAction( this );
	m_pCountInAction->setCheckable( true );
	m_pCountInAction->setText( tr( "Count in and play/ Pause" ) );
	connect( m_pCountInAction, &QAction::triggered, [=]() {
		auto pPref = HydrogenApp::pPreferences();
		if ( !pPref->getCountIn() ) {
			pPref->setCountIn( true );
		}
		if ( m_pPlayButton->defaultAction() != m_pCountInAction ) {
			m_pPlayButton->setDefaultAction( m_pCountInAction );
		}
		m_pPlayButton->setMidiAction( m_pCountInMidiAction );
		updateTransportControl();
	} );

	m_pPlayButton->addAction( m_pPlayAction );
	m_pPlayButton->addAction( m_pCountInAction );
	m_pPlayButton->setDefaultAction(
		pPref->getCountIn() ? m_pCountInAction : m_pPlayAction
	);
	m_pPlayButton->setMidiAction(
		pPref->getCountIn() ? m_pCountInMidiAction : m_pPlayMidiAction
	);
	addWidget( m_pPlayButton );

	// Stop button
	m_pStopButton = createLearnableButton( tr( "Stop" ), false );
	m_pStopButton->setObjectName( "MainToolBarStopButton" );
	connect( m_pStopButton, &QToolButton::clicked, [&]() {
		stopPlayback();
	} );
	m_pStopButton->setMidiAction(
		std::make_shared<MidiAction>( MidiAction::Type::Stop )
	);
	addWidget( m_pStopButton );

	// Fast forward button
	m_pFfwdButton = createLearnableButton( tr( "Fast Forward" ), false );
	m_pFfwdButton->setObjectName( "MainToolBarForwardButton" );
	connect( m_pFfwdButton, &QToolButton::clicked, [&]() {
		jumpBarForward();
	} );
	m_pFfwdButton->setMidiAction(
		std::make_shared<MidiAction>( MidiAction::Type::NextBar )
	);
	addWidget( m_pFfwdButton );

	// Loop song button button
	m_pSongLoopButton = createButton( tr( "Loop song" ) );
	m_pSongLoopButton->setObjectName( "MainToolBarLoopButton" );
	connect( m_pSongLoopButton, &QToolButton::clicked, [&]( bool bChecked ) {
		setLoopMode( bChecked );
	} );
	addWidget( m_pSongLoopButton );

	addCustomSeparator();

	////////////////////////////////////////////////////////////////////////////
	m_pMetronomeButton =
		createLearnableButton( tr( "Switch metronome on/off" ), true );
	m_pMetronomeButton->setObjectName( "MetronomeButton" );
	connect( m_pMetronomeButton, &QToolButton::clicked, [&]( bool bChecked ) {
		setMetronome( bChecked );
	} );
	m_pMetronomeButton->setMidiAction(
		std::make_shared<MidiAction>( MidiAction::Type::ToggleMetronome )
	);
	addWidget( m_pMetronomeButton );

	m_sLCDBPMSpinboxToolTip = pCommonStrings->getTempoChangeAction();
	m_sLCDBPMSpinboxTimelineToolTip =
		tr( "While the Timeline is active this widget is in read-only mode and "
			"just displays the tempo set using the current Timeline position" );
	m_sLCDBPMSpinboxJackTimebaseToolTip =
		tr( "In the presence of an external JACK Timebase controller this "
			"widget just displays the tempo broadcasted by JACK" );

	m_pBpmSpinBox =
		new BpmSpinBox( this, QSize( 95, MainToolBar::nWidgetHeight ) );
	m_pBpmSpinBox->setStyleSheet( m_pBpmSpinBox->styleSheet().append(
		QString( " QAbstractSpinBox {font-size: %1px;}" )
			.arg( MainToolBar::nFontSize )
	) );
	connect(
		m_pBpmSpinBox, SIGNAL( valueChanged( double ) ), this,
		SLOT( bpmChanged( double ) )
	);
	addWidget( m_pBpmSpinBox );

	m_pBpmTap = new BpmTap( this );
	addWidget( m_pBpmTap );

	addCustomSeparator();

	////////////////////////////////////////////////////////////////////////////

	m_pMidiControlDialog = new MidiControlDialog( this );

	m_pMidiControlButton = new MidiControlButton( this );
	m_pMidiControlButton->setFixedHeight( buttonSize.height() );
	connect( m_pMidiControlButton, &QToolButton::clicked, [&]() {
		m_pMidiControlDialog->setVisible( m_pMidiControlButton->isChecked() );
	} );
	addWidget( m_pMidiControlButton );

	addCustomSeparator();

	////////////////////////////////////////////////////////////////////////////
	m_pJackTransportAction = createAction( tr( "JACK transport on/off" ) );
	m_pJackTransportAction->setObjectName( "MainToolBarJackTransportButton" );
	connect( m_pJackTransportAction, &QAction::triggered, [&]() {
		toggleJackTransport();
	} );

	m_pJackTimebaseButton =
		createLearnableButton( pCommonStrings->getJackTimebaseToolTip(), true );
	m_pJackTimebaseButton->setObjectName( "JackTimebaseButton" );
	connect( m_pJackTimebaseButton, &QToolButton::clicked, [&]() {
		toggleJackTimebase();
	} );
	m_pJackTimebaseAction = addWidget( m_pJackTimebaseButton );

	m_pJackSeparator = addCustomSeparator();

	////////////////////////////////////////////////////////////////////////////
	m_pRubberBandAction =
		createAction( pCommonStrings->getRubberBandBatchMode() );
	m_pRubberBandAction->setObjectName( "MainToolBarRubberbandButton" );
	m_pRubberBandAction->setChecked( pPref->getRubberBandBatchMode() );
	connect( m_pRubberBandAction, &QAction::triggered, [&]( bool bChecked ) {
		setRubberBandBatchMode( bChecked );
	} );

	m_pRubberBandSeparator = addCustomSeparator();

	if ( !isRubberBandAvailable() ) {
		m_pRubberBandAction->setVisible( false );
		m_pRubberBandSeparator->setVisible( false );
	}

	////////////////////////////////////////////////////////////////////////////
	m_pShowPlaylistEditorAction = createAction( tr( "Show Playlist Editor" ) );
	connect( m_pShowPlaylistEditorAction, &QAction::triggered, []() {
		HydrogenApp::get_instance()->showPlaylistEditor();
	} );

	m_pShowDirectorAction = createAction( tr( "Show Director" ) );
	connect( m_pShowDirectorAction, &QAction::triggered, [&]() {
		HydrogenApp::get_instance()->showDirector();
	} );

	m_pShowMixerAction = createAction( tr( "Show mixer" ) );
	connect( m_pShowMixerAction, &QAction::triggered, [&]() {
		HydrogenApp::get_instance()->showMixer( m_pShowMixerAction->isChecked()
		);
	} );

	m_pShowRackAction = createAction( tr( "Show Rack" ) );
	connect( m_pShowRackAction, &QAction::triggered, [&]() {
		HydrogenApp::get_instance()->showRack( m_pShowRackAction->isChecked() );
	} );

	m_pShowAutomationAction = createAction( tr( "Show Automation" ) );
	connect( m_pShowAutomationAction, &QAction::triggered, [&]() {
		HydrogenApp::get_instance()
			->getSongEditorPanel()
			->toggleAutomationAreaVisibility();
	} );

	m_pShowPlaybackTrackAction = createAction( tr( "Show Playback Track" ) );
	connect( m_pShowPlaybackTrackAction, &QAction::triggered, [=]() {
		HydrogenApp::get_instance()->getSongEditorPanel()->showPlaybackTrack(
			m_pShowPlaybackTrackAction->isChecked()
		);
	} );

	m_pShowPreferencesAction = createAction( tr( "Show Preferences" ) );
	connect( m_pShowPreferencesAction, &QAction::triggered, [&]() {
		HydrogenApp::get_instance()->showPreferencesDialog();
	} );

	////////////////////////////////////////////////////////////////////////////

	QTimer* timer = new QTimer( this );
	connect( timer, SIGNAL( timeout() ), this, SLOT( updateTime() ) );
	timer->start( 100 );  // update at 10 fps
	connect(
		HydrogenApp::get_instance(), &HydrogenApp::preferencesChanged, this,
		&MainToolBar::onPreferencesChanged
	);

	////////////////////////////////////////////////////////////////////////////
	m_pTimer = new QTimer();
	connect( m_pTimer, &QTimer::timeout, [=]() {
		m_pMetronomeButton->setStyleSheet( "" );
		m_pTimer->stop();
	} );

	updateBpmSpinBox();
	updateInput();
	updateJackTimebase();
	updateJackTransport();
	updateLoopMode();
	updateRecordMode();
	updateSongMode();
	updateIcons();
	updateStyleSheet();
	m_pBpmTap->updateBpmTap();

	HydrogenApp::get_instance()->addEventListener( this );
}

MainToolBar::~MainToolBar()
{
}

void MainToolBar::setMidiControlDialogVisible( bool bVisible )
{
	m_pMidiControlDialog->setVisible( bVisible );
	updateActions();
}

void MainToolBar::setPreferencesVisibilityState( bool bChecked )
{
	m_pShowPreferencesAction->setChecked( bChecked );
}

void MainToolBar::updateActions()
{
	const auto pPref = HydrogenApp::pPreferences();
	const auto pHydrogenApp = HydrogenApp::get_instance();
	const auto pHydrogen = HydrogenApp::pHydrogen();
	if ( pHydrogenApp == nullptr ) {
		return;
	}

	m_pMidiControlButton->setChecked( m_pMidiControlDialog->isVisible() );

	if ( pHydrogenApp->getPlaylistEditor() != nullptr ) {
		m_pShowPlaylistEditorAction->setChecked(
			pHydrogenApp->getPlaylistEditor()->isVisible()
		);
	}
	if ( pHydrogenApp->getDirector() != nullptr ) {
		m_pShowDirectorAction->setChecked(
			pHydrogenApp->getDirector()->isVisible()
		);
	}
	if ( pHydrogenApp->getMixer() != nullptr ) {
		m_pShowMixerAction->setChecked( pHydrogenApp->getMixer()->isVisible() );
	}
	if ( pHydrogenApp->getRack() != nullptr ) {
		m_pShowRackAction->setChecked( pHydrogenApp->getRack()->isVisible() );
	}
	if ( pHydrogenApp->getSongEditorPanel() != nullptr ) {
		m_pShowAutomationAction->setChecked( pHydrogenApp->getSongEditorPanel()
												 ->getAutomationPathView()
												 ->isVisible() );
		m_pShowPlaybackTrackAction->setChecked(
			pHydrogenApp->getSongEditorPanel()
				->getPlaybackTrackWaveDisplay()
				->isVisible()
		);
	}

	m_pMetronomeButton->setChecked( pPref->m_bUseMetronome );

	// Rubberband
	if ( m_pRubberBandAction->isChecked() != pPref->getRubberBandBatchMode() ) {
		m_pRubberBandAction->setChecked( pPref->getRubberBandBatchMode() );
	}
}

void MainToolBar::updateInput()
{
	m_pSelectAction->setChecked( m_input == Editor::Input::Select );
	m_pDrawAction->setChecked( m_input == Editor::Input::Draw );
}

void MainToolBar::setInput( Editor::Input input )
{
	if ( m_input != input ) {
		m_input = input;
		updateInput();
	}
}

void MainToolBar::audioDriverChangedEvent()
{
	updateJackTransport();
	updateJackTimebase();
	updateTransportControl();
}

void MainToolBar::jackTransportActivationEvent()
{
	updateJackTransport();
	updateJackTimebase();
}

void MainToolBar::jackTimebaseStateChangedEvent( int nState )
{
	updateJackTransport();
	updateJackTimebase();

	if ( !HydrogenApp::pPreferences()->m_bJackTimebaseEnabled ) {
		return;
	}

	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();

	// Since this event can be caused by an external application we handle the
	// corresponding statue message differently and allow it to be triggered by
	// the event itself.
	QString sMessage = tr( "JACK Timebase mode" ) + QString( " = " );

	switch ( HydrogenApp::pEngine()->getJackTimebaseState() ) {
		case JackDriver::Timebase::Controller:
			sMessage.append( "Controller" );
			break;

		case JackDriver::Timebase::Listener:
			sMessage.append( "Listener" );
			break;

		default:
			sMessage.append( pCommonStrings->getStatusOff() );
	}
	HydrogenApp::get_instance()->showStatusBarMessage( sMessage );

	m_pBpmTap->updateBpmTap();
	updateBpmSpinBox();
}

void MainToolBar::loopModeActivationEvent()
{
	updateLoopMode();
}

void MainToolBar::midiClockActivationEvent()
{
	updateBpmSpinBox();
	m_pBpmTap->updateBpmTap();
}

void MainToolBar::metronomeEvent( int nValue )
{
	const auto pPref = HydrogenApp::pPreferences();

	// Value 2 corresponds to the metronome being turned on or off.
	if ( nValue == 2 ) {
		updateActions();
		return;
	}

	if ( !pPref->m_bUseMetronome &&
		 HydrogenApp::pEngine()->getAudioEngine()->getState() !=
			 AudioEngine::State::CountIn ) {
		return;
	}

	if ( nValue == 0 ) {
		m_pMetronomeButton->setStyleSheet(
			QString( "\
#MetronomeButton {				 \
   background-color: %1;\
}" )
				.arg( pPref->getColorTheme()->m_highlightColor.name() )
		);
	}
	else {
		m_pMetronomeButton->setStyleSheet(
			QString( "\
#MetronomeButton {\
   background-color: %1;\
}" )
				.arg( pPref->getColorTheme()->m_accentColor.name() )
		);
	}

	// Percentage [0,1] the button stays highlighted over the duration of a
	// beat. We make this one tempo-dependent so it works for both small and
	// high tempi as well.
	const float fPercentage = 0.5;
	const auto fBpm = HydrogenApp::pHydrogen()
						  ->getAudioEngine()
						  ->getPlayhead()
						  ->getBpm();
	const std::chrono::milliseconds duration{
		static_cast<int>( std::round( 60 * 1000 / fBpm * fPercentage ) ) };
	m_pTimer->start( duration );
}

void MainToolBar::recordingModeChangedEvent()
{
	updateRecordMode();
}

void MainToolBar::songModeActivationEvent()
{
	updateSongMode();
	updateBpmSpinBox();
	m_pBpmTap->updateBpmTap();
	updateTransportControl();
}

void MainToolBar::stateChangedEvent( const H2Core::AudioEngine::State& )
{
	updateTransportControl();
}

void MainToolBar::tempoChangedEvent( int nValue )
{
	updateBpmSpinBox();
	if ( nValue == -1 ) {
		// Value was changed via API commands and not by the
		// AudioEngine.
		auto pHydrogen = HydrogenApp::pHydrogen();
		if ( pHydrogen->getTempoSource( true ) ==
			 H2Core::Hydrogen::Tempo::Timeline ) {
			QMessageBox::warning(
				this, "Hydrogen",
				tr( "A tempo change via MIDI, OSC, BeatCounter, or TapTempo "
					"was detected. It will only be used after deactivating the "
					"Timeline and left of the first Tempo Marker when "
					"activating it again." )
			);
		}
		else if ( pHydrogen->getTempoSource( true ) == H2Core::Hydrogen::Tempo::Jack ) {
			QMessageBox::warning(
				this, "Hydrogen",
				tr( "A tempo change via MIDI, OSC, BeatCounter, or TapTempo "
					"was detected. It will only take effect when deactivating "
					"JACK Timebase support or making Hydrogen take Timebase "
					"control." )
			);
		}

		// Discard all pending tempo change events in order to not create a
		// flood of popups. Only after this method returns, the next event will
		// be handled.
		HydrogenApp::pEventQueue()->dropEvents( Event::Type::TempoChanged );
	}
}

void MainToolBar::timelineActivationEvent()
{
	updateBpmSpinBox();
	m_pBpmTap->updateBpmTap();
}

void MainToolBar::updateSongEvent( int nValue )
{
	// A new song got loaded
	if ( nValue == 0 ) {
		updateSongMode();
		updateBpmSpinBox();
		m_pBpmTap->updateBpmTap();
		updateLoopMode();
		updateJackTransport();
		updateJackTimebase();
		updateActions();
		updateTransportControl();
	}
}

/// Toggle record mode
void MainToolBar::setRecordMode( bool bActivate )
{
	if ( HydrogenApp::pEngine()->getAudioEngine()->getState() ==
		 H2Core::AudioEngine::State::Playing ) {
		// A click checks the button anyway.
		updateRecordMode();
		return;
	}

	HydrogenApp::pEngine()->getCoreActionController()->activateRecordMode(
		bActivate
	);
	if ( bActivate ) {
		( HydrogenApp::get_instance() )
			->showStatusBarMessage( tr( "Record midi events = On" ) );
	}
	else {
		( HydrogenApp::get_instance() )
			->showStatusBarMessage( tr( "Record midi events = Off" ) );
	}
}

void MainToolBar::playBtnClicked()
{
	if ( HydrogenApp::pHydrogen()->getAudioEngine()->getState() !=
		 AudioEngine::State::Playing ) {
		startPlayback( HydrogenApp::pPreferences()->getCountIn() );
	}
	else {
		pausePlayback();
	}
}

void MainToolBar::startPlayback( bool bCountIn )
{
	if ( HydrogenApp::pHydrogen()->getAudioEngine()->getState() ==
		 AudioEngine::State::Playing ) {
		return;
	}

	auto pHydrogenApp = HydrogenApp::get_instance();
	if ( bCountIn ) {
		HydrogenApp::pEngine()->getCoreActionController()->startCountIn();
		pHydrogenApp->showStatusBarMessage( tr( "Counting in" ) );
	}
	else {
		HydrogenApp::pEngine()->sequencerPlay();
		pHydrogenApp->showStatusBarMessage( tr( "Playing." ) );
	}
}

void MainToolBar::pausePlayback()
{
	HydrogenApp::pEngine()->sequencerStop();
	HydrogenApp::get_instance()->showStatusBarMessage( tr( "Pause." ) );
}

void MainToolBar::stopPlayback()
{
	HydrogenApp::pEngine()->sequencerStop();
	jumpToStart();
	( HydrogenApp::get_instance() )->showStatusBarMessage( tr( "Stopped." ) );
}

void MainToolBar::jumpToStart()
{
	HydrogenApp::pEngine()->getCoreActionController()->locateToColumn( 0 );
}

void MainToolBar::updateTime()
{
	const float fSeconds =
		HydrogenApp::pEngine()->getAudioEngine()->getElapsedTime();

	const int nMSec = (int) ( ( fSeconds - (int) fSeconds ) * 1000.0 );
	const int nSeconds = ( (int) fSeconds ) % 60;
	const int nMins = (int) ( fSeconds / 60.0 ) % 60;
	const int nHours = (int) ( fSeconds / 3600.0 );

	QString const sTime = QString( "%1:%2:%3.%4" )
							  .arg( nHours, 2, 10, QLatin1Char( '0' ) )
							  .arg( nMins, 2, 10, QLatin1Char( '0' ) )
							  .arg( nSeconds, 2, 10, QLatin1Char( '0' ) )
							  .arg( nMSec, 3, 10, QLatin1Char( '0' ) );

	if ( m_pTimeDisplay->text() != sTime ) {
		m_pTimeDisplay->setText( sTime );
	}
}

void MainToolBar::setSongMode( Song::Mode mode )
{
	if ( mode == Song::Mode::None ) {
		ERRORLOG( "Invalid mode" );
		return;
	}
	auto pHydrogenApp = HydrogenApp::get_instance();
	auto pHydrogen = HydrogenApp::pHydrogen();
	if ( pHydrogen->getSong() == nullptr ) {
		ERRORLOG( "no song set" );
		return;
	}

	if ( pHydrogen->getMode() != mode ) {
		pHydrogenApp->pushUndoCommand( new SE_setSongModeAction( mode ) );
	}
	// Immediate update and prevent buttons from being inchecked when clicked
	// twice.
	updateSongMode();
	if ( mode == Song::Mode::Song ) {
		pHydrogenApp->showStatusBarMessage( tr( "Song mode selected." ) );
	}
	else {
		pHydrogenApp->showStatusBarMessage( tr( "Pattern mode selected." ) );
	}
}

void MainToolBar::setBpm( double fBpm )
{
	// The spin box pushes the undo step. It is read-only while the
	// Timeline or a JACK Timebase controller sets the tempo.
	if ( !m_pBpmSpinBox->getIsActive() ) {
		return;
	}
	m_pBpmSpinBox->setValue( fBpm );
}

void MainToolBar::stepBpm( double fDelta )
{
	setBpm( m_pBpmSpinBox->value() + fDelta );
}

void MainToolBar::setMetronome( bool bActive )
{
	HydrogenApp::pEngine()->getCoreActionController()->setMetronomeIsActive(
		bActive
	);
}

void MainToolBar::setLoopMode( bool bActivate )
{
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr ) {
		ERRORLOG( "no song set" );
		return;
	}

	const QString sText =
		bActivate ? tr( "Loop song = On" ) : tr( "Loop song = Off" );
	if ( ( pSong->getLoopMode() == Song::LoopMode::Enabled ) != bActivate ) {
		HydrogenApp::get_instance()->pushUndoCommand(
			new SE_setLoopModeAction( bActivate, sText )
		);
	}
	// Immediate update and keeps the button in sync if nothing changed.
	updateLoopMode();
	HydrogenApp::get_instance()->showStatusBarMessage( sText );
}

void MainToolBar::bpmChanged( double fNewBpm )
{
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();
	if ( ( pHydrogen->getTempoSource( true ) == Hydrogen::Tempo::Song ) &&
		 pSong != nullptr && m_pBpmSpinBox->getIsActive() ) {
		const float fOldBpm = pSong->getBpm();

		if ( std::abs( fOldBpm - static_cast<float>( fNewBpm ) ) > 0.00001 ) {
			HydrogenApp::get_instance()->pushUndoCommand(
				new SE_tempoChangeAction(
					static_cast<float>( fNewBpm ), fOldBpm
				),
				"MainToolBar::tempoChange"
			);
		}
	}
}

bool MainToolBar::isRubberBandAvailable()
{
	return QFile( HydrogenApp::pPreferences()->m_sRubberBandCLIexecutable )
		.exists();
}

void MainToolBar::toggleRubberBandBatchMode()
{
	if ( !isRubberBandAvailable() ) {
		return;
	}
	setRubberBandBatchMode(
		HydrogenApp::pPreferences()->getRubberBandBatchMode() == 0
	);
}

void MainToolBar::setRubberBandBatchMode( bool bActivate )
{
	auto pController = HydrogenApp::pEngine()->getCoreActionController();
	if ( bActivate ) {
		pController->setRubberBandBatchMode( 1 );

		// Recalculate all samples ones just to be safe since the
		// recalculation is just triggered if there is a tempo change in
		// the audio engine.
		pController->recalculateRubberband();

		HydrogenApp::get_instance()->showStatusBarMessage(
			tr( "Recalculate all samples using Rubberband ON" )
		);
	}
	else {
		pController->setRubberBandBatchMode( 0 );
		HydrogenApp::get_instance()->showStatusBarMessage(
			tr( "Recalculate all samples using Rubberband OFF" )
		);
	}

	updateActions();
}

void MainToolBar::toggleIpcConnection()
{
	if ( !HydrogenApp::isConnectViaIpcMode() ) {
		return;
	}
	auto pApp = HydrogenApp::get_instance();
	if ( HydrogenApp::isIpcConnected() ) {
		pApp->disconnectFromIpcEngine();
	}
	else {
		pApp->connectToIpcEngine( pApp->getIpcEndpoint() );
	}
}

void MainToolBar::beatCounterEvent()
{
	m_pBpmTap->updateBpmTap();
}

void MainToolBar::toggleJackTransport()
{
	if ( !HydrogenApp::pEngine()->coreUsesJackDriver() ) {
		DialogProvider::warning(
			this, "Hydrogen",
			tr( "JACK-transport will work only with JACK driver." )
		);
		return;
	}

	const auto pPref = HydrogenApp::pPreferences();
	auto pHydrogenApp = HydrogenApp::get_instance();
	if ( pPref->m_nJackTransportMode == Preferences::USE_JACK_TRANSPORT ) {
		HydrogenApp::pEngine()->getCoreActionController()->activateJackTransport( false );
		pHydrogenApp->showStatusBarMessage( tr( "JACK transport mode = Off" ) );
	}
	else {
		HydrogenApp::pEngine()->getCoreActionController()->activateJackTransport( true );
		pHydrogenApp->showStatusBarMessage( tr( "JACK transport mode = On" ) );
	}
}

void MainToolBar::toggleJackTimebase()
{
#ifdef H2CORE_HAVE_JACK
	if ( !HydrogenApp::pEngine()->coreUsesJackTransport() ) {
		DialogProvider::warning(
			this, "Hydrogen",
			tr( "JACK transport will work only with JACK driver." )
		);
		return;
	}

	auto pPref = HydrogenApp::pPreferences();

	if ( pPref->m_bJackTimebaseMode ==
		 Preferences::USE_JACK_TIMEBASE_CONTROL ) {
		HydrogenApp::pEngine()->getCoreActionController()->activateJackTimebaseControl( false );
	}
	else {
		HydrogenApp::pEngine()->getCoreActionController()->activateJackTimebaseControl( true );
	}
#endif
}

void MainToolBar::jumpBarForward()
{
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		return;
	}

	if ( pHydrogen->getMode() == Song::Mode::Song ) {
		// Before transport entered the song, the column is -1. Compared as
		// signed values, so it does not count as beyond the last column.
		const int nCurrentColumn = std::max(
			pHydrogen->getAudioEngine()->getPlayhead()->getColumn(), 0
		);
		const int nColumns =
			static_cast<int>( pSong->getPatternGroupVector()->size() );
		if ( nCurrentColumn < nColumns - 1 ) {
			// Not within the last column
			HydrogenApp::pEngine()->getCoreActionController()->locateToColumn(
				nCurrentColumn + 1
			);
		}
		else {
			// Last one. If looping is enabled, we jump to the first column. If
			// not, we "reach" the end of the song by stopping.
			if ( pSong->getLoopMode() == Song::LoopMode::Enabled ) {
				HydrogenApp::pEngine()->getCoreActionController()->locateToColumn( 0 );
			}
			else {
				stopPlayback();
			}
		}
	}
}

void MainToolBar::jumpBarBackward()
{
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		return;
	}

	if ( pHydrogen->getMode() == Song::Mode::Song ) {
		const int nCurrentColumn =
			pHydrogen->getAudioEngine()->getPlayhead()->getColumn();
		int nNewColumn;
		if ( nCurrentColumn > 0 ) {
			nNewColumn = std::max( nCurrentColumn - 1, 0 );
		}
		else {
			// Within the first column we either jump to the last one if loop
			// mode is enabled, or to the beginning of the song.
			if ( pSong->getLoopMode() == Song::LoopMode::Enabled ) {
				nNewColumn = pSong->getPatternGroupVector()->size() - 1;
			}
			else {
				nNewColumn = 0;
			}
		}
		HydrogenApp::pEngine()->getCoreActionController()->locateToColumn( nNewColumn );
	}
}

void MainToolBar::updateBpmSpinBox()
{
	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();
	auto pHydrogen = HydrogenApp::pHydrogen();

	m_pBpmSpinBox->setIsActive(
		pHydrogen->getTempoSource( true ) == H2Core::Hydrogen::Tempo::Song
	);
	// The playhead picks up a new tempo only in the next process cycle. Showing
	// the former one would make the next step start from it.
	const auto pAudioEngine = pHydrogen->getAudioEngine();
	m_pBpmSpinBox->setValue(
		pHydrogen->getTempoSource( true ) == H2Core::Hydrogen::Tempo::Song
			? pAudioEngine->getNextBpm()
			: pAudioEngine->getPlayhead()->getBpm(),
		H2Core::Event::Trigger::Suppress
	);

	switch ( pHydrogen->getTempoSource( true ) ) {
		case H2Core::Hydrogen::Tempo::Jack:
			m_pBpmSpinBox->setToolTip( m_sLCDBPMSpinboxJackTimebaseToolTip );
			break;
		case H2Core::Hydrogen::Tempo::Midi:
			m_pBpmSpinBox->setToolTip(
				pCommonStrings->getTimelineDisabledMidiClock()
			);
			break;
		default:
			if ( pHydrogen->isTimelineEnabled() ) {
				m_pBpmSpinBox->setToolTip( m_sLCDBPMSpinboxTimelineToolTip );
			}
			else {
				m_pBpmSpinBox->setToolTip( m_sLCDBPMSpinboxToolTip );
			}
	}
}

void MainToolBar::updateIpcConnectionState() {
	if ( ! HydrogenApp::isConnectViaIpcMode() ) {
		return;
	}
	const bool bConnected = HydrogenApp::isIpcConnected();
	m_pIpcConnectionButton->setChecked( bConnected );

	const auto pColorTheme = HydrogenApp::pPreferences()->getColorTheme();
	const QColor color = bConnected
		? Skin::toQColor( pColorTheme->m_accentColor )
		: Skin::toQColor( pColorTheme->m_buttonRedColor );
	m_pIpcConnectionButton->setStyleSheet( QString( "\
#IpcConnectionButton {									 \
   background-color: %1;								 \
   border: 1px solid #000;								 \
}" )
											   .arg( color.name() ) );
}

void MainToolBar::updateJackTransport()
{
	auto pHydrogen = HydrogenApp::pHydrogen();
	const bool bVisible = pHydrogen->coreUsesJackDriver();
	m_pJackTimebaseAction->setVisible(
		bVisible && HydrogenApp::pPreferences()->m_bJackTimebaseEnabled
	);
	m_pJackTransportAction->setVisible( bVisible );
	m_pJackSeparator->setVisible( bVisible );

	if ( pHydrogen->coreUsesJackTransport() ) {
		m_pJackTransportAction->setChecked( true );
	}
	else {
		m_pJackTransportAction->setChecked( false );
	}
}

void MainToolBar::updateJackTimebase()
{
	const auto pColorTheme = HydrogenApp::pPreferences()->getColorTheme();
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();
	const bool bVisible = pHydrogen->coreUsesJackDriver();
	m_pJackTimebaseAction->setVisible(
		bVisible && HydrogenApp::pPreferences()->m_bJackTimebaseEnabled
	);
	m_pJackTransportAction->setVisible( bVisible );
	m_pJackSeparator->setVisible( bVisible );

	if ( !m_pJackTimebaseAction->isVisible() ) {
		return;
	}

	m_pJackTimebaseButton->setStyleSheet( "" );
	if ( pHydrogen->coreUsesJackTransport() ) {
		switch ( pHydrogen->getJackTimebaseState() ) {
			case JackDriver::Timebase::Controller:
				m_pJackTimebaseButton->setChecked( true );
				m_pJackTimebaseButton->setStyleSheet(
					QString( "\
#JackTimebaseButton {\
    background-color: %1;\
}" )
						.arg( pColorTheme->m_highlightColor.name() )
				);
				m_pJackTimebaseButton->setToolTip(
					pCommonStrings->getJackTimebaseControllerToolTip()
				);
				break;

			case JackDriver::Timebase::Listener:
				m_pJackTimebaseButton->setChecked( true );
				m_pJackTimebaseButton->setStyleSheet(
					QString( "\
#JackTimebaseButton {\
    background-color: %1;\
}" )
						.arg( pColorTheme->m_buttonRedColor.name() )
				);
				m_pJackTimebaseButton->setToolTip(
					pCommonStrings->getJackTimebaseListenerToolTip()
				);
				break;

			default:
				m_pJackTimebaseButton->setToolTip(
					pCommonStrings->getJackTimebaseToolTip()
				);
		}
	}
}

void MainToolBar::updateLoopMode()
{
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr ) {
		return;
	}

	if ( pSong->getLoopMode() == Song::LoopMode::Enabled ) {
		m_pSongLoopButton->setChecked( true );
	}
	else {
		m_pSongLoopButton->setChecked( false );
	}
}

void MainToolBar::updateRecordMode()
{
	auto pHydrogen = HydrogenApp::pHydrogen();
	m_pRecButton->setChecked( pHydrogen->getRecordEnabled() );
}

void MainToolBar::updateSongMode()
{
	auto pHydrogen = HydrogenApp::pHydrogen();

	const bool bSongMode = pHydrogen->getMode() == Song::Mode::Song;
	m_pSongModeAction->setChecked( bSongMode );
	m_pPatternModeAction->setChecked( !bSongMode );
	// Under a plugin host the host owns transport (ADR 0026): the seek
	// buttons stay deactivated even in song mode. This runs on song-mode
	// events, so the AND-gate also re-applies the gating after such an
	// event re-enabled the buttons.
	const bool bTransportControl = ! pHydrogen->isUnderPluginHost();
	m_pRwdButton->setEnabled( bSongMode && bTransportControl );
	m_pFfwdButton->setEnabled( bSongMode && bTransportControl );
	m_pSongLoopButton->setEnabled( bSongMode );
}

void MainToolBar::updatePluginHostGating()
{
	// ADR 0026: under a plugin host the host owns transport — play/stop
	// are deactivated while record stays available (the editor still
	// drives the record state). updateSongMode() applies the matching
	// gating to the seek buttons. Called whenever the plugin-host
	// predicate may have changed (HydrogenApp::syncViaIpc).
	auto pHydrogen = HydrogenApp::pHydrogen();
	const bool bTransportControl = ! pHydrogen->isUnderPluginHost();
	m_pPlayButton->setEnabled( bTransportControl );
	m_pStopButton->setEnabled( bTransportControl );
	updateSongMode();
}

void MainToolBar::updateTransportControl()
{
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pPref = HydrogenApp::pPreferences();

	m_pPlayButton->setChecked(
		pHydrogen->getAudioEngine()->getState() == AudioEngine::State::Playing
	);
	m_pRecButton->setChecked( pHydrogen->getRecordEnabled() );
}

void MainToolBar::onPreferencesChanged(
	const H2Core::Preferences::Changes& changes
)
{
	if ( changes & H2Core::Preferences::Changes::AudioTab ) {
		updateJackTransport();
		updateJackTimebase();
	}
	if ( changes & H2Core::Preferences::Changes::Colors ) {
		updateStyleSheet();
	}
	if ( changes & H2Core::Preferences::Changes::AppearanceTab ) {
		updateIcons();
	}
	if ( changes & H2Core::Preferences::Changes::Font ) {
		// The tabular time display re-measures its digit cells in the
		// new "Item font" — re-reserve the width so wider cells do not
		// clip.
		m_pTimeDisplay->setFixedSize(
			std::max( MainToolBar::nTimeDisplayMinWidth,
					  m_pTimeDisplay->sizeHint().width() ),
			MainToolBar::nWidgetHeight
		);
	}
}

void MainToolBar::updateIcons()
{
	QString sIconPath( Skin::getSvgImagePath() );
	if ( HydrogenApp::pPreferences()->getInterfaceTheme()->m_iconColor ==
		 InterfaceTheme::IconColor::White ) {
		sIconPath.append( "/icons/white/" );
	}
	else {
		sIconPath.append( "/icons/black/" );
	}
	const auto pColorTheme =
		HydrogenApp::pPreferences()->getColorTheme();

	const QColor colorBackgroundInactive = Skin::makeBackgroundColorInactive(
		Skin::toQColor( pColorTheme->m_songEditor_backgroundColor ).darker( 110 )
	);

	if ( HydrogenApp::isConnectViaIpcMode() ) {
		Skin::setToolButtonIcon(
			m_pIpcConnectionButton, sIconPath + "remote-connected.svg", colorBackgroundInactive
		);
	}
	Skin::setToolButtonIcon(
		m_pRwdButton, sIconPath + "rewind.svg", colorBackgroundInactive
	);
	Skin::setToolButtonIcon(
		m_pFfwdButton, sIconPath + "fast_forward.svg", colorBackgroundInactive
	);
	Skin::setToolButtonIcon(
		m_pSongLoopButton, sIconPath + "loop.svg", colorBackgroundInactive
	);

	m_pSelectAction->setIcon( QIcon( sIconPath + "select.svg" ) );
	m_pDrawAction->setIcon( QIcon( sIconPath + "draw.svg" ) );
	m_pRecButton->setIcon( QIcon( sIconPath + "record.svg" ) );
	m_pPlayAction->setIcon( QIcon( sIconPath + "play.svg" ) );
	m_pCountInAction->setIcon( QIcon( sIconPath + "play_count_in.svg" ) );
	m_pStopButton->setIcon( QIcon( sIconPath + "stop.svg" ) );
	m_pPatternModeAction->setIcon( QIcon( sIconPath + "pattern-editor.svg" ) );
	m_pSongModeAction->setIcon( QIcon( sIconPath + "song-editor.svg" ) );
	m_pMetronomeButton->setIcon( QIcon( sIconPath + "metronome.svg" ) );
	m_pRubberBandAction->setIcon( QIcon( sIconPath + "rubberband.svg" ) );
	m_pJackTransportAction->setIcon( QIcon( sIconPath + "jack.svg" ) );
	m_pJackTimebaseButton->setIcon( QIcon( sIconPath + "jack-timebase.svg" ) );
	m_pShowPlaylistEditorAction->setIcon( QIcon( sIconPath + "playlist.svg" ) );
	m_pShowDirectorAction->setIcon( QIcon( sIconPath + "director.svg" ) );
	m_pShowMixerAction->setIcon( QIcon( sIconPath + "mixer.svg" ) );
	m_pShowRackAction->setIcon( QIcon( sIconPath + "rack.svg" ) );
	m_pShowAutomationAction->setIcon( QIcon( sIconPath + "automation.svg" ) );
	m_pShowPlaybackTrackAction->setIcon(
		QIcon( sIconPath + "playback-track.svg" )
	);
	m_pShowPreferencesAction->setIcon( QIcon( sIconPath + "cog.svg" ) );

	m_pBpmTap->updateIcons();
	m_pMidiControlButton->updateIcons();
}

void MainToolBar::updateStyleSheet()
{
	const auto pPref = HydrogenApp::pPreferences();
	QColor iconColor;
	if ( pPref->getInterfaceTheme()->m_iconColor ==
		 H2Core::InterfaceTheme::IconColor::White ) {
		iconColor = Qt::white;
	}
	else {
		iconColor = Qt::black;
	}

	const auto pColorTheme = pPref->getColorTheme();

	const QColor colorBackground =
		Skin::toQColor( pColorTheme->m_songEditor_backgroundColor ).darker( 110 );

	Skin::setToolBarStyle( this, colorBackground, false );
	setStyleSheet( styleSheet().append( QString( "\
QToolBar {                                        \
    spacing: %1px;                                \
}                                                 \
QWidget#MainToolBarSeparator {                    \
    background-color: %2;                         \
}" )
											.arg( MainToolBar::nSpacing )
											.arg( iconColor.name() ) ) );

	m_pBpmTap->setBackgroundColor( colorBackground );
	m_pBpmTap->updateStyleSheet();
	updateIpcConnectionState();
}
