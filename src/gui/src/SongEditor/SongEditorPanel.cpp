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
#include "SongEditorPanel.h"

#include "PlaybackTrackWaveDisplay.h"
#include "SongEditor.h"

#include "../AudioFileBrowser/AudioFileBrowser.h"
#include <core/CommonStrings.h>
#include "../HydrogenApp.h"
#include "../PatternPropertiesDialog.h"
#include "../DialogProvider.h"
#include "../MainForm.h"
#include "../MainToolBar/MainToolBar.h"
#include "../Skin.h"
#include "../UndoActions.h"
#include "../Widgets/AutomationPathView.h"
#include "../Widgets/Button.h"
#include "../Widgets/Fader.h"
#include "../Widgets/LCDCombo.h"
#include "../Widgets/MidiLearnableToolButton.h"
#include "../Widgets/MuteButton.h"
#include "../WidgetScrollArea.h"
#include "SongEditor/SongEditorPatternList.h"
#include "SongEditor/SongEditorPositionRuler.h"
#include "Widgets/ColoredButton.h"

#include <core/AudioEngine/AudioEngine.h>
#include <core/AudioEngine/Transport.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentComponent.h>
#include <core/Basics/InstrumentLayer.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Sample.h>
#include <core/Helpers/Filesystem.h>
#include <core/Hydrogen.h>
#include <core/Preferences/Preferences.h>
#include <core/Timeline.h>

#ifdef WIN32
#include <time.h>
#endif
using namespace H2Core;


SongEditorPanel::SongEditorPanel( QWidget *pParent ) : QWidget( pParent ) {
	const auto pPref = HydrogenApp::pPreferences();
	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();

	const bool bShowPlaybackTrack = pPref->getShowPlaybackTrack();

	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();

	assert( pSong );

	setWindowTitle( pCommonStrings->getSongEditorName() );

	auto createButton = [&]( QToolBar* pParent, const QString& sText,
							 bool bCheckable ) {
		auto pButton = new QToolButton( pParent );
		pButton->setCheckable( bCheckable );
		pButton->setToolTip( sText );
		pButton->setFocusPolicy( Qt::NoFocus );
		pButton->setFixedSize(
			SongEditorPanel::nButtonWidth, SongEditorPanel::nButtonToolHeight
		);
		pParent->addWidget( pButton );

		return pButton;
	};

	////////////////////////////////////////////////////////////////////////////

	m_pPlaybackTrackSidebar = new QWidget( this );
	m_pPlaybackTrackSidebar->setFixedSize(
		SongEditorPatternList::nWidth, SongEditorPanel::nHeaderWidgetHeight
	);
	m_pPlaybackTrackSidebar->setStyleSheet( "border-right: 1px solid #000" );
	auto pPlaybackTrackSidebarLayout = new QVBoxLayout();
	pPlaybackTrackSidebarLayout->setAlignment( Qt::AlignBottom );
	pPlaybackTrackSidebarLayout->setContentsMargins( 0, 0, 0, 0 );
	pPlaybackTrackSidebarLayout->setSpacing( 0 );
	m_pPlaybackTrackSidebar->setLayout( pPlaybackTrackSidebarLayout );

	// Playback Fader
	const auto pPlaybackTrackInstrument = pSong->getPlaybackTrackInstrument();
	m_pPlaybackTrackFader = new Fader(
		m_pPlaybackTrackSidebar,
		QSize(
			SongEditorPatternList::nWidth,
			SongEditorPanel::nHeaderWidgetHeight / 2
		),
		Fader::Type::Horizonal,
		pCommonStrings->getActionSetPlaybackTrackVolume(), false, false, 0.0,
		1.5
	);
	m_pPlaybackTrackFader->setModifierTarget( Modifier::Song );
	m_pPlaybackTrackFader->setObjectName( "SongEditorPlaybackTrackFader" );
	if ( pPlaybackTrackInstrument != nullptr ) {
		m_pPlaybackTrackFader->setValue( pPlaybackTrackInstrument->getVolume()
		);
	}
	connect(
		m_pPlaybackTrackFader, SIGNAL( valueChanged( WidgetWithInput* ) ), this,
		SLOT( faderChanged( WidgetWithInput* ) )
	);
	pPlaybackTrackSidebarLayout->addWidget( m_pPlaybackTrackFader );

	auto pPlaybackTrackToolBarContainer = new QWidget( m_pPlaybackTrackSidebar );
	pPlaybackTrackToolBarContainer->setObjectName(
		"PlaybackTrackToolBarContainer"
	);
	pPlaybackTrackSidebarLayout->addWidget( pPlaybackTrackToolBarContainer );
	auto pPlaybackTrackToolBarContainerLayout = new QHBoxLayout();
	pPlaybackTrackToolBarContainerLayout->setContentsMargins( 1, 1, 1, 1 );
	pPlaybackTrackToolBarContainerLayout->setSpacing( 0 );
	pPlaybackTrackToolBarContainer->setLayout(
		pPlaybackTrackToolBarContainerLayout
	);

	pPlaybackTrackToolBarContainerLayout->addStretch();

	m_pPlaybackTrackToolBar = new QToolBar( pPlaybackTrackToolBarContainer );
    m_pPlaybackTrackToolBar->setFocusPolicy( Qt::NoFocus );
	m_pPlaybackTrackToolBar->setFixedHeight(
		SongEditorPanel::nHeaderWidgetHeight / 2 - 2
	);
	pPlaybackTrackToolBarContainerLayout->addWidget( m_pPlaybackTrackToolBar );

	m_pLoadPlaybackTrackButton = createButton(
		m_pPlaybackTrackToolBar, pCommonStrings->getActionAddPlaybackTrack(),
		false
	);
	m_pLoadPlaybackTrackButton->setObjectName(
		"SongEditorPlaybackTrackEditButton"
	);
	connect(
		m_pLoadPlaybackTrackButton, &QToolButton::clicked,
		[=]() { loadPlaybackTrack(); }
	);

	m_pDeletePlaybackTrackButton = createButton(
		m_pPlaybackTrackToolBar, pCommonStrings->getActionDeletePlaybackTrack(),
		false
	);
	m_pDeletePlaybackTrackButton->setObjectName(
		"SongEditorPlaybackTrackDeleteButton"
	);
	connect(
		m_pDeletePlaybackTrackButton, &QToolButton::clicked,
		[=]() { deletePlaybackTrack(); }
	);

	m_pPlaybackTrackToolBar->addSeparator();

	m_pEditPlaybackTrackButton = createButton(
		m_pPlaybackTrackToolBar, pCommonStrings->getActionEditPlaybackTrack(),
		false
	);
	connect(
		m_pEditPlaybackTrackButton, &QToolButton::clicked,
		[=]() { editPlaybackTrack(); }
	);

	m_pPlaybackTrackToolBar->addSeparator();

	// mute playback track toggle button
	m_pMutePlaybackTrackButton = new MuteButton(
		m_pPlaybackTrackToolBar,
		QSize(
			SongEditorPanel::nButtonWidth, SongEditorPanel::nButtonToolHeight
		),
		pCommonStrings->getActionTogglePlaybackTrackMute(),
		ColoredButton::Flag::CustomRendering | ColoredButton::Flag::AsToolButton
	);
	m_pMutePlaybackTrackButton->setModifierTarget( Modifier::Song );
	m_pMutePlaybackTrackButton->setBorderless( true );
	m_pMutePlaybackTrackButton->setObjectName(
		"SongEditorPlaybackTrackMuteButton"
	);
	connect(
		m_pMutePlaybackTrackButton, &QPushButton::clicked,
		[=]() { togglePlaybackTrackMute(); }
	);
	m_pPlaybackTrackToolBar->addWidget( m_pMutePlaybackTrackButton );

	if ( pPlaybackTrackInstrument == nullptr ) {
		m_pPlaybackTrackFader->setIsActive( false );
		m_pMutePlaybackTrackButton->setChecked( true );
		m_pMutePlaybackTrackButton->setIsActive( false );
	}
	else {
		m_pMutePlaybackTrackButton->setChecked(
			pPlaybackTrackInstrument->isMuted()
		);
	}

	m_pPlaybackTrackSidebar->setVisible( bShowPlaybackTrack );

	////////////////////////////////////////////////////////////////////////////

	auto pToolBarContainer = new QWidget( this );
	auto pToolBarContainerLayout = new QVBoxLayout();
	pToolBarContainerLayout->setAlignment( Qt::AlignBottom );
	pToolBarContainerLayout->setContentsMargins( 0, 0, 0, 0 );
    pToolBarContainer->setFixedWidth( SongEditorPatternList::nWidth );
    pToolBarContainerLayout->setSpacing( 0 );
	pToolBarContainer->setLayout( pToolBarContainerLayout );
    pToolBarContainer->setStyleSheet( "border-right: 1px solid #000" );

	m_pTimelineToolBarContainer = new QWidget( pToolBarContainer );
    m_pTimelineToolBarContainer->setObjectName( "TimelineToolBarContainer" );
    pToolBarContainerLayout->addWidget( m_pTimelineToolBarContainer );
	auto pTimelineToolBarContainerLayout = new QHBoxLayout();
	pTimelineToolBarContainerLayout->setContentsMargins( 1, 1, 1, 1 );
    pTimelineToolBarContainerLayout->setSpacing( 0 );
	m_pTimelineToolBarContainer->setLayout( pTimelineToolBarContainerLayout );

    pTimelineToolBarContainerLayout->addStretch();

    m_pTimelineToolBar = new QToolBar( m_pTimelineToolBarContainer );
    m_pTimelineToolBar->setFocusPolicy( Qt::NoFocus );
	pTimelineToolBarContainerLayout->addWidget( m_pTimelineToolBar );
	m_pTimelineToolBar->setFixedHeight(
		SongEditorPanel::nHeaderWidgetHeight / 2 - 2
	);

	m_pEnableTimelineButton = createButton( m_pTimelineToolBar,
		pCommonStrings->getTimelineEnabled(), false
	);
	m_pEnableTimelineButton->setObjectName( "TimelineBtn" );
	m_pEnableTimelineButton->setChecked( pSong->getIsTimelineActivated() );
	connect(
		m_pEnableTimelineButton, &QToolButton::clicked,
		[=]() { toggleTimeline(); }
	);

    m_pTimelineToolBar->addSeparator();

	m_pTagButton = createButton(
		m_pTimelineToolBar, pCommonStrings->getActionEditTag(), false
	);
	m_pTagButton->setObjectName( "TagButton" );
	connect( m_pTagButton, &QToolButton::clicked, [=]() { editTag(); } );
	m_pTempoMarkerButton = createButton(
		m_pTimelineToolBar, pCommonStrings->getActionEditTempoMarker(), false
	);
	m_pTempoMarkerButton->setObjectName( "TempoMarkerButton" );
	connect( m_pTempoMarkerButton, &QToolButton::clicked, [=]() {
		editTempoMarker();
	} );

	////////////////////////////////////////////////////////////////////////////

	m_pSongEditorToolBarContainer = new QWidget( pToolBarContainer );
	m_pSongEditorToolBarContainer->setObjectName(
		"SongEditorToolBarContainer"
	);
	m_pSongEditorToolBarContainer->setFixedWidth( SongEditorPatternList::nWidth
	);
	pToolBarContainerLayout->addWidget( m_pSongEditorToolBarContainer );
	auto pSongEditorToolBarContainerLayout = new QHBoxLayout();
	pSongEditorToolBarContainerLayout->setContentsMargins( 1, 1, 1, 1 );
	pSongEditorToolBarContainerLayout->setSpacing( 0 );
	m_pSongEditorToolBarContainer->setLayout(
		pSongEditorToolBarContainerLayout
	);

	pSongEditorToolBarContainerLayout->addStretch();

	m_pSongEditorToolBar = new QToolBar( pToolBarContainer );
    m_pSongEditorToolBar->setFocusPolicy( Qt::NoFocus );
	pSongEditorToolBarContainerLayout->addWidget( m_pSongEditorToolBar );
	m_pSongEditorToolBar->setFixedHeight(
		SongEditorPanel::nHeaderWidgetHeight / 2
	);

	m_pClearButton = createButton(
		m_pSongEditorToolBar, pCommonStrings->getActionClearPatternSequence(),
		false
	);
	m_pClearButton->setObjectName( "ClearPatternSequenceButton" );
	m_pClearButton->setFixedSize(
		SongEditorPanel::nButtonWidth, SongEditorPanel::nButtonMainHeight
	);
	connect( m_pClearButton, &QToolButton::clicked, [=]() { clearSequence(); } );

	m_pSongEditorToolBar->addSeparator();

	m_pNewPatternButton =
		createButton( m_pSongEditorToolBar, tr( "Create new pattern" ), false );
	m_pNewPatternButton->setFixedSize(
		SongEditorPanel::nButtonWidth, SongEditorPanel::nButtonMainHeight
	);
	connect( m_pNewPatternButton, &QToolButton::clicked, [=]() {
		addNewPattern();
	} );

	m_pSongEditorToolBar->addSeparator();

	auto pPatternModeGroup = new QButtonGroup( m_pSongEditorToolBar );
	pPatternModeGroup->setExclusive( true );

	m_pSinglePatternModeButton = new MidiLearnableToolButton(
		m_pSongEditorToolBar, pCommonStrings->getSelectedPatternMode() );
	m_pSinglePatternModeButton->setObjectName( "SelectedPatternModeButton" );
	m_pSinglePatternModeButton->setCheckable( true );
	m_pSinglePatternModeButton->setFixedSize(
		SongEditorPanel::nButtonWidth, SongEditorPanel::nButtonMainHeight
	);
	connect( m_pSinglePatternModeButton, &QToolButton::clicked, [=]() {
		setPatternMode( Song::PatternMode::Selected );
	} );
	pPatternModeGroup->addButton( m_pSinglePatternModeButton );
	m_pSongEditorToolBar->addWidget( m_pSinglePatternModeButton );

	m_pStackedPatternModeButton = new MidiLearnableToolButton(
		m_pSongEditorToolBar, pCommonStrings->getStackedPatternMode() );
	m_pStackedPatternModeButton->setObjectName( "StackedPatternModeButton" );
	m_pStackedPatternModeButton->setCheckable( true );
	m_pStackedPatternModeButton->setFixedSize(
		SongEditorPanel::nButtonWidth, SongEditorPanel::nButtonMainHeight
	);
	connect( m_pStackedPatternModeButton, &QToolButton::clicked, [=]() {
		setPatternMode( Song::PatternMode::Stacked );
	} );
	pPatternModeGroup->addButton( m_pStackedPatternModeButton );
	m_pSongEditorToolBar->addWidget( m_pStackedPatternModeButton );

	m_pSongEditorToolBar->addSeparator();

	m_pPatternEditorLockedButton = new MidiLearnableToolButton(
		m_pSongEditorToolBar, pCommonStrings->getPatternEditorLocked() );
	m_pPatternEditorLockedButton->setCheckable( true );
	m_pPatternEditorLockedButton->setFixedSize(
		SongEditorPanel::nButtonWidth, SongEditorPanel::nButtonMainHeight
	);
	m_pPatternEditorLockedButton->setObjectName( "PatternEditorLockedButton" );
	connect( m_pPatternEditorLockedButton, &QToolButton::clicked, [=]() {
		togglePatternEditorLocked();
	} );
	m_pSongEditorToolBar->addWidget( m_pPatternEditorLockedButton );

// ZOOM
	m_pHScrollBar = new QScrollBar( Qt::Horizontal, nullptr );
	m_pHScrollBar->setObjectName( "SongEditorPanel HScrollBar" );
	connect( m_pHScrollBar, SIGNAL(valueChanged(int)), this, SLOT( hScrollTo(int) ) );

	Button* pZoomInBtn = new Button(
		nullptr, QSize( 19, 15 ), Button::Type::Push, "plus.svg", "",
		QSize( 9, 9 ), pCommonStrings->getZoomIn()
	);
	pZoomInBtn->setObjectName( "SongEditorZoomInButton" );
	connect( pZoomInBtn, &QPushButton::clicked, [=]() { zoomIn(); } );

	Button* pZoomOutBtn = new Button(
		nullptr, QSize( 19, 15 ), Button::Type::Push, "minus.svg", "",
		QSize( 9, 9 ), pCommonStrings->getZoomOut()
	);
	pZoomOutBtn->setObjectName( "SongEditorZoomOutButton" );
	connect( pZoomOutBtn, &QPushButton::clicked, [=]() { zoomOut(); } );

	QHBoxLayout *pHZoomLayout = new QHBoxLayout();
	pHZoomLayout->setSpacing( 0 );
	pHZoomLayout->setContentsMargins( 0, 0, 0, 0 );
	pHZoomLayout->addWidget( m_pHScrollBar );
	pHZoomLayout->addWidget( pZoomInBtn );
	pHZoomLayout->addWidget( pZoomOutBtn );

	QWidget *pHScrollbarPanel = new QWidget();
	pHScrollbarPanel->setLayout( pHZoomLayout );

	updatePatternEditorLocked();
	updatePatternMode();
	updateTimeline();

	// ~ ZOOM

	// PATTERN LIST
	m_pPatternListScrollView = new WidgetScrollArea( nullptr );
	m_pPatternListScrollView->setObjectName( "PatternListScrollView" );
	m_pPatternListScrollView->setFocusPolicy( Qt::ClickFocus );
	m_pPatternListScrollView->setFrameShape( QFrame::NoFrame );
	m_pPatternListScrollView->setFixedWidth( m_nPatternListWidth );
	m_pPatternListScrollView->setVerticalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	m_pPatternListScrollView->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	connect( m_pPatternListScrollView->verticalScrollBar(), SIGNAL( valueChanged(int) ), this, SLOT( vScrollTo(int) ) );

	m_pPatternList = new SongEditorPatternList( m_pPatternListScrollView->viewport() );
	m_pPatternList->setFocusPolicy( Qt::ClickFocus );
	m_pPatternListScrollView->setFocusPolicy( Qt::ClickFocus );
	m_pPatternListScrollView->setWidget( m_pPatternList );

	// EDITOR
	m_pEditorScrollView = new WidgetScrollArea( nullptr );
	m_pEditorScrollView->setObjectName( "EditorScrollView" );
	m_pEditorScrollView->setFocusPolicy( Qt::ClickFocus );
	m_pEditorScrollView->setFrameShape( QFrame::NoFrame );
	m_pEditorScrollView->setVerticalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	m_pEditorScrollView->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	m_pSongEditor = new SongEditor( m_pEditorScrollView->viewport(), m_pEditorScrollView, this );
	m_pEditorScrollView->setWidget( m_pSongEditor );
	m_pEditorScrollView->setFocusPolicy( Qt::ClickFocus );

	m_pPatternList->setFocusProxy( m_pSongEditor );

	connect( m_pEditorScrollView->horizontalScrollBar(), SIGNAL( valueChanged(int) ), this, SLOT( hScrollTo(int) ) );
	connect( m_pEditorScrollView->verticalScrollBar(), SIGNAL( valueChanged(int) ), this, SLOT( vScrollTo(int) ) );


	// POSITION RULER
	m_pPositionRulerScrollView = new WidgetScrollArea( nullptr );
	m_pPositionRulerScrollView->setObjectName( "PositionRulerScrollView" );
	m_pPositionRulerScrollView->setFocusPolicy( Qt::ClickFocus );
	m_pPositionRulerScrollView->setFrameShape( QFrame::NoFrame );
	m_pPositionRulerScrollView->setVerticalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	m_pPositionRulerScrollView->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	m_pPositionRulerScrollView->setFocusPolicy( Qt::NoFocus );
	m_pPositionRuler = new SongEditorPositionRuler( m_pPositionRulerScrollView->viewport() );
	m_pPositionRuler->setObjectName( "SongEditorPositionRuler" );
	m_pPositionRulerScrollView->setWidget( m_pPositionRuler );
	m_pPositionRulerScrollView->setFixedHeight( SongEditorPanel::nHeaderWidgetHeight );
	connect( m_pPositionRulerScrollView->horizontalScrollBar(), SIGNAL( valueChanged(int) ), this, SLOT( hScrollTo(int) ) );

	m_pPositionRuler->setFocusPolicy( Qt::ClickFocus );
	m_pPositionRuler->setFocusProxy( m_pSongEditor );

	m_pPlaybackTrackScrollView = new WidgetScrollArea( nullptr );
	m_pPlaybackTrackScrollView->setObjectName( "PlaybackTrackScrollView" );
	m_pPlaybackTrackScrollView->setFocusPolicy( Qt::ClickFocus );
	m_pPlaybackTrackScrollView->setFrameShape( QFrame::NoFrame );
	m_pPlaybackTrackScrollView->setVerticalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	m_pPlaybackTrackScrollView->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
    m_pPlaybackTrackScrollView->setContentsMargins( 0, 0, 0, 0);

	m_pPlaybackTrackWaveDisplay =
		new PlaybackTrackWaveDisplay( m_pPlaybackTrackScrollView->viewport() );
	m_pPlaybackTrackWaveDisplay->setSampleNameAlignment( Qt::AlignLeft );
	m_pPlaybackTrackWaveDisplay->resize(
		m_pPositionRuler->width(), SongEditorPanel::nHeaderWidgetHeight
	);
	m_pPlaybackTrackWaveDisplay->setAcceptDrops( true );

	m_pPlaybackTrackScrollView->setWidget( m_pPlaybackTrackWaveDisplay );
	m_pPlaybackTrackScrollView->setFixedHeight( SongEditorPanel::nHeaderWidgetHeight );
	m_pPlaybackTrackScrollView->setVisible( bShowPlaybackTrack );
	
	m_pAutomationPathScrollView = new WidgetScrollArea( nullptr );
	m_pAutomationPathScrollView->setObjectName( "AutomationPathScrollView" );
	m_pAutomationPathScrollView->setFocusPolicy( Qt::ClickFocus );
	m_pAutomationPathScrollView->setFrameShape( QFrame::NoFrame );
	m_pAutomationPathScrollView->setVerticalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	m_pAutomationPathScrollView->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	m_pAutomationPathView = new AutomationPathView( m_pAutomationPathScrollView->viewport() );
	m_pAutomationPathView->setObjectName( "SongEditorAutomationPathView" );
	m_pAutomationPathView->setGridWidth( m_pSongEditor->getGridWidth() );
	m_pAutomationPathScrollView->setWidget( m_pAutomationPathView );
	m_pAutomationPathScrollView->setFixedHeight(
		AutomationPathView::m_nMinimumHeight );

	m_pAutomationCombo = new LCDCombo( nullptr, QSize( m_nPatternListWidth, 18 ) );
	m_pAutomationCombo->setModifierTarget( Modifier::Song );
	m_pAutomationCombo->setToolTip( tr("Adjust parameter values in time") );
	m_pAutomationCombo->addItem( pCommonStrings->getNotePropertyVelocity() );
	m_pAutomationCombo->setCurrentIndex( 0 );

	m_pVScrollBar = new QScrollBar( Qt::Vertical, nullptr );
	m_pVScrollBar->setObjectName( "SongEditorPanel VScrollBar" );
	connect( m_pVScrollBar, SIGNAL(valueChanged(int)), this, SLOT( vScrollTo(int) ) );

	QWidget *pMainPanel = new QWidget();
	pMainPanel->setObjectName( "SongEditorPanel" );
	QGridLayout *pGridLayout = new QGridLayout();
	pGridLayout->setSpacing( 0 );
	pGridLayout->setContentsMargins( 0, 0, 0, 0 );

	pGridLayout->addWidget( m_pPlaybackTrackSidebar, 0, 0 );
	pGridLayout->addWidget( pToolBarContainer, 1, 0 );
	pGridLayout->addWidget( m_pPlaybackTrackScrollView, 0, 1, Qt::AlignTop );
	pGridLayout->addWidget( m_pPositionRulerScrollView, 1, 1, Qt::AlignTop );
	pGridLayout->addWidget( m_pPatternListScrollView, 3, 0 );
	pGridLayout->addWidget( m_pEditorScrollView, 3, 1 );
	pGridLayout->addWidget( m_pVScrollBar, 3, 2, 2, 1 );
	pGridLayout->addWidget( m_pAutomationPathScrollView, 4, 1);
	pGridLayout->addWidget( m_pAutomationCombo, 4, 0,
							Qt::AlignVCenter | Qt::AlignRight );
	pGridLayout->addWidget( pHScrollbarPanel, 5, 1 );
	if( !pPref->getShowAutomationArea() ){
		m_pAutomationPathScrollView->hide();
		m_pAutomationCombo->hide();
	}

	pMainPanel->setLayout( pGridLayout );

	QVBoxLayout *pVBox = new QVBoxLayout();
	pVBox->setSpacing( 0 );
	pVBox->setContentsMargins( 0, 0, 0, 0 );
	setLayout( pVBox );
	pVBox->addWidget( pMainPanel );

	updateIcons();
	updateStyleSheet();
	updateEditors( Editor::Update::Background );
	updateTimeline();
    updateWidth();

	HydrogenApp::get_instance()->addEventListener( this );

	m_pHighlightLockedTimer = new QTimer( this );
	m_pHighlightLockedTimer->setSingleShot( true );
	connect( m_pHighlightLockedTimer, &QTimer::timeout, [=](){
		m_pPatternEditorLockedButton->setStyleSheet( "" );
	});

	m_pTimer = new QTimer( this );
	
	connect( m_pTimer, SIGNAL(timeout()), this, SLOT( updatePlayHeadPosition() ) );
	connect( m_pTimer, SIGNAL(timeout()),
			 this, SLOT( updatePlaybackFaderPeaks() ) );
	connect( HydrogenApp::get_instance(), &HydrogenApp::preferencesChanged,
			 this, &SongEditorPanel::onPreferencesChanged );
	
	m_pTimer->start( 100 );
}

SongEditorPanel::~SongEditorPanel() {
	m_pTimer->stop();
}

void SongEditorPanel::updatePlayHeadPosition()
{
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pAudioEngine = pHydrogen->getAudioEngine();
	std::shared_ptr<Song> pSong = pHydrogen->getSong();

	if ( HydrogenApp::pPreferences()->m_bFollowPlayhead &&
		 pHydrogen->getMode() == Song::Mode::Song ) {
		if ( pAudioEngine->getState() != H2Core::AudioEngine::State::Playing ) {
			return;
		}

        const int nWidth = m_pPositionRulerScrollView->viewport()->width();

		QPoint pos = m_pPositionRuler->pos();
		int x = -pos.x();

		int nPlayHeadPosition = pAudioEngine->getPlayhead()->getColumn() *
			m_pSongEditor->getGridWidth();

		int value = m_pEditorScrollView->horizontalScrollBar()->value();

		// Distance the grid will be moved left or right.
		int nIncrement = 100;
		if ( nIncrement > std::round( static_cast<float>(nWidth) / 3 ) ) {
			nIncrement = std::round( static_cast<float>(nWidth) / 3 );
		} else if ( nIncrement < 2 * Skin::nPlayheadWidth ) {
			nIncrement = 2 * Skin::nPlayheadWidth;
		}
		
		if ( nPlayHeadPosition > ( x + nWidth - std::floor( static_cast<float>( nIncrement ) / 2 ) ) ) {
			hScrollTo( value + nIncrement );
		}
		else if ( nPlayHeadPosition < x ) {
			hScrollTo( value - nIncrement );
		}
	}
}

void SongEditorPanel::highlightPatternEditorLocked() {
	m_pPatternEditorLockedButton->setStyleSheet( QString( "\
#PatternEditorLockedButton {\
    background-color: %1;\
}" ).arg( HydrogenApp::pPreferences()->getColorTheme()->m_buttonRedColor.name() ) );

	m_pHighlightLockedTimer->start( 250 );
}

void SongEditorPanel::updatePlaybackFaderPeaks()
{
    auto pSong = HydrogenApp::pEngine()->getSong();
    if ( pSong == nullptr || pSong->getPlaybackTrackInstrument() == nullptr ) {
        return;
    }
	const auto pPref = HydrogenApp::pPreferences();
	auto pInstrument = pSong->getPlaybackTrackInstrument();

	
	bool bShowPeaks = pPref->showInstrumentPeaks();
	float fallOff = pPref->getInterfaceTheme()->m_fMixerFalloffSpeed;
	
	// fader
	float fOldPeak_L = m_pPlaybackTrackFader->getPeak_L();
	float fOldPeak_R = m_pPlaybackTrackFader->getPeak_R();

	// Read and reset the playback-track peak in one engine-owned step (ADR
	// 0027); the meter only applies its own fall-off below.
	float fNewPeak_L, fNewPeak_R;
	pInstrument->consumePeaks( fNewPeak_L, fNewPeak_R );

	if (!bShowPeaks) {
		fNewPeak_L = 0.0f;
		fNewPeak_R = 0.0f;
	}

	if ( fNewPeak_L >= fOldPeak_L) {	// LEFT peak
		m_pPlaybackTrackFader->setPeak_L( fNewPeak_L );
	}
	else {
		m_pPlaybackTrackFader->setPeak_L( fOldPeak_L / fallOff );
	}
	if ( fNewPeak_R >= fOldPeak_R) {	// Right peak
		m_pPlaybackTrackFader->setPeak_R( fNewPeak_R );
	}
	else {
		m_pPlaybackTrackFader->setPeak_R( fOldPeak_R / fallOff );
	}
}

void SongEditorPanel::vScrollTo( int value )
{
	static bool inside = false;
	if ( !inside ) {
		inside = true;
		m_pVScrollBar->setValue( value );
		m_pPatternListScrollView->verticalScrollBar()->setValue( value );
		m_pEditorScrollView->verticalScrollBar()->setValue( value );
		inside = false;
	}
}

void SongEditorPanel::hScrollTo( int value )
{
	static bool inside = false;
	if ( !inside ) {
		inside = true;
		m_pHScrollBar->setValue( value );
		m_pEditorScrollView->horizontalScrollBar()->setValue( value );
		m_pPlaybackTrackScrollView->horizontalScrollBar()->setValue( value );
		m_pPositionRulerScrollView->horizontalScrollBar()->setValue( value );
		m_pAutomationPathScrollView->horizontalScrollBar()->setValue( value );
		inside = false;
	}
}

void SongEditorPanel::ensureCursorIsVisible() {
	const int nSelectedPattern =
		HydrogenApp::pEngine()->getSelectedPatternNumber();

	// Make sure currently selected pattern is visible.
	if ( nSelectedPattern != -1 ) {
		const int nGridHeight = m_pPatternList->getGridHeight();
		m_pPatternListScrollView->ensureVisible(
			0, nSelectedPattern * nGridHeight + nGridHeight / 2, 0, nGridHeight );
	}
}

void SongEditorPanel::updateEditors( Editor::Update update )
{
	m_pPatternList->updateEditor();
	m_pSongEditor->updateEditor( update );
	m_pPositionRuler->updateEditor();
	m_pAutomationPathView->updateAutomationPath();
	updatePlaybackTrack();

	resyncExternalScrollBar();
}

void SongEditorPanel::updateAutomationPathVisibility() {
	if ( HydrogenApp::pPreferences()->getShowAutomationArea() ) {
		m_pAutomationPathScrollView->show();
		m_pAutomationCombo->show();
	}
	else {
		m_pAutomationPathScrollView->hide();
		m_pAutomationCombo->hide();
	}

	HydrogenApp::get_instance()->getMainForm()->updateAutomationPathVisibility();

	// Update visibility buttons.
	HydrogenApp::get_instance()->getMainToolBar()->updateActions();
}

void SongEditorPanel::updatePlaybackTrack()
{
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();

	if ( !HydrogenApp::pPreferences()->getShowPlaybackTrack() ) {
		return;
	}

	bool bEnabled = true;
    bool bTrackPresent = false;
	if ( pSong == nullptr || pSong->getPlaybackTrackInstrument() == nullptr ) {
		// No playback track chosen (stored in the current song).
		bEnabled = pSong == nullptr
					   ? false
					   : ( pSong->getMode() != Song::Mode::Pattern );
		bTrackPresent = false;

		m_pMutePlaybackTrackButton->setChecked( false );
		m_pPlaybackTrackWaveDisplay->setLayer( nullptr );
	}
	else {
		auto pInstrument = pSong->getPlaybackTrackInstrument();
		if ( pInstrument->getComponent( 0 ) != nullptr &&
			 pInstrument->getComponent( 0 )->getLayer( 0 ) != nullptr ) {
			m_pPlaybackTrackWaveDisplay->setLayer(
				pInstrument->getComponent( 0 )->getLayer( 0 )
			);
			m_pMutePlaybackTrackButton->setChecked( pInstrument->isMuted() );
			bTrackPresent = true;
		}
		else {
			bTrackPresent = false;
		}
		// Suppress so an event-driven resync during a volume drag does not feed
		// back into faderChanged() (which would re-push undo commands).
		m_pPlaybackTrackFader->setValue(
			pInstrument->getVolume(), false, Event::Trigger::Suppress );
		bEnabled = pSong->getMode() != Song::Mode::Pattern;
	}

	m_pLoadPlaybackTrackButton->setEnabled( bEnabled );
	m_pPlaybackTrackFader->setIsActive( bTrackPresent && bEnabled );
	m_pDeletePlaybackTrackButton->setEnabled( bTrackPresent && bEnabled );
	m_pEditPlaybackTrackButton->setEnabled( bTrackPresent && bEnabled );
	m_pMutePlaybackTrackButton->setIsActive( bTrackPresent && bEnabled );
	m_pPlaybackTrackWaveDisplay->setEnabled( bTrackPresent && bEnabled );

	updateIcons();
	// In case the mute state has changed.
	updateStyleSheet();
	m_pPlaybackTrackWaveDisplay->updateBackground();
}

///
/// Create a new pattern
///
void SongEditorPanel::addNewPattern()
{
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		return;
	}
	auto pPatternList = pSong->getPatternList();
	auto pNewPattern = std::make_shared<Pattern>();
    /*: Default name of a newly added pattern. A number separated by a white
     *  space will be appended. */
	pNewPattern->setName(
		tr( "Pattern" ).append( QString( " %1" ).arg( pPatternList->size() + 1 ) )
	);
	pNewPattern->setAuthor( pSong->getAuthor() );
	pNewPattern->setLicense( pSong->getLicense() );
	PatternPropertiesDialog dialog(
		nullptr, pNewPattern, 0, PatternPropertiesDialog::Action::None
	);

	if ( DialogProvider::exec( &dialog ) != QDialog::Accepted ) {
		return;
	}
	int nRow;
	if ( pHydrogen->getSelectedPatternNumber() == -1 ) {
		nRow = pPatternList->size();
	}
	else {
		nRow = pHydrogen->getSelectedPatternNumber() + 1;
	}
	HydrogenApp::get_instance()->pushUndoCommand( new SE_insertPatternAction(
		SE_insertPatternAction::Type::New, nRow,
		std::make_shared<Pattern>( pNewPattern ), nullptr
	) );
}

void SongEditorPanel::clearSequence()
{
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		return;
	}
	const auto pSongPatternList = pSong->getPatternList();

	if ( DialogProvider::information(
			 this, "Hydrogen",
			 tr( "Warning, this will erase your pattern sequence.\nAre you "
				 "sure?" ),
			 QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Cancel
		 ) == QMessageBox::Cancel ) {
		return;
	}
	auto pHydrogenApp = HydrogenApp::get_instance();
	pHydrogenApp->beginUndoMacro( tr( "Delete complete pattern-sequence" ) );

	const auto pPatternGroupVector = pSong->getPatternGroupVector();
	for ( int nnColumn = 0; nnColumn < pPatternGroupVector->size();
		  ++nnColumn ) {
		const auto ppPatternList = pPatternGroupVector->at( nnColumn );
		if ( ppPatternList == nullptr ) {
			continue;
		}
		std::vector<int> indices;
		for ( const auto& ppPattern : *ppPatternList ) {
			if ( ppPattern == nullptr ) {
				continue;
			}
			const int nIndex = pSongPatternList->index( ppPattern );
			if ( nIndex != -1 ) {
				indices.push_back( nIndex );
			}
		}

		for ( int ii = indices.size() - 1; ii >= 0; --ii ) {
			pHydrogenApp->pushUndoCommand( new SE_addOrRemovePatternCellAction(
				GridPoint( nnColumn, indices[ii] ), Editor::Action::Delete,
				Editor::ActionModifier::None
			) );
		}
	}

	pHydrogenApp->endUndoMacro();
}

bool SongEditorPanel::hasSongEditorFocus() const{
	return hasFocus() ||
		m_pEditorScrollView->hasFocus() ||
		m_pPatternListScrollView->hasFocus() ||
		m_pPositionRulerScrollView->hasFocus() ||
		m_pPlaybackTrackScrollView->hasFocus() ||
		m_pVScrollBar->hasFocus() ||
		m_pHScrollBar->hasFocus() ||
		m_pSongEditor->hasFocus() ||
		m_pPatternList->hasFocus() ||
		m_pPositionRuler->hasFocus() ||
		m_pPlaybackTrackWaveDisplay->hasFocus();
}

void SongEditorPanel::gridCellToggledEvent() {
	updateEditors( Editor::Update::Content );
}

void SongEditorPanel::jackTimebaseStateChangedEvent( int ) {
	updateJacktimebaseState();
	m_pPositionRuler->updateEditor();
}

void SongEditorPanel::midiClockActivationEvent() {
	updateTimeline();
}

void SongEditorPanel::nextPatternsChangedEvent() {
	m_pPatternList->updateEditor();
}

void SongEditorPanel::patternEditorLockedEvent() {
	updatePatternEditorLocked();

	if ( HydrogenApp::pEngine()->isPatternEditorLocked() ) {
		m_pPatternList->updateEditor();
	}
}

void SongEditorPanel::patternChangedEvent() {
	updateEditors( Editor::Update::Content );
}

void SongEditorPanel::patternIsModifiedEvent() {
	m_pPatternList->updateEditor();
}

void SongEditorPanel::playbackTrackChangedEvent() {
	updatePlaybackTrack();
}

void SongEditorPanel::playbackTrackParameterChangedEvent()
{
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr || pSong->getPlaybackTrackInstrument() == nullptr ) {
		return;
	}

	if ( !HydrogenApp::pPreferences()->getShowPlaybackTrack() ) {
		return;
	}

	auto pInstrument = pSong->getPlaybackTrackInstrument();
	if ( m_pMutePlaybackTrackButton->isChecked() != pInstrument->isMuted() ) {
		m_pMutePlaybackTrackButton->setChecked( pInstrument->isMuted() );
		updateStyleSheet();
		m_pPlaybackTrackWaveDisplay->updateBackground();
	}

	// Suppress so an event-driven resync during a volume drag does not feed
	// back into faderChanged() (which would re-push undo commands).
	m_pPlaybackTrackFader->setValue(
		pInstrument->getVolume(), false, Event::Trigger::Suppress );
}


void SongEditorPanel::playingPatternsChangedEvent() {
	// Triggered every time the column of the SongEditor grid
	// changed. Either by rolling transport or by relocation.
	// In Song mode, we may scroll to change position in the Song Editor.
	if ( HydrogenApp::pEngine()->getMode() == Song::Mode::Song ) {

		// Scroll vertically to keep currently playing patterns in view
		int nPatternInView = -1;
		int scroll = m_pSongEditor->yScrollTarget( m_pEditorScrollView, &nPatternInView );
		vScrollTo( scroll );
	}

	m_pPatternList->updateEditor();
	m_pPositionRuler->update();
}

void SongEditorPanel::relocationEvent() {
	if ( HydrogenApp::pEngine()->isPatternEditorLocked() ) {
		m_pSongEditor->updateEditor( Editor::Update::Background );
		m_pPatternList->updateEditor();
	}

	m_pPositionRuler->updatePosition();
}

void SongEditorPanel::selectedPatternChangedEvent() {
	ensureCursorIsVisible();
	updateEditors( Editor::Update::Background );
}

void SongEditorPanel::songModeActivationEvent() {
	updateTimeline();
	updatePatternEditorLocked();
	updatePatternMode();
	updatePlaybackTrack();
	updateStyleSheet();

	m_pPatternList->updateEditor();
	m_pPositionRuler->updatePosition();
	m_pPositionRuler->updateEditor();
}

void SongEditorPanel::songSizeChangedEvent() {
	m_pSongEditor->updateEditor( Editor::Update::Content );
	m_pPositionRuler->updateSongSize();
	m_pPositionRuler->updateEditor();
}

void SongEditorPanel::stackedModeActivationEvent( int ) {
	updatePatternMode();
	m_pPatternList->updateEditor();
}

void SongEditorPanel::stateChangedEvent( const H2Core::AudioEngine::State& ) {
	// The lock button is highlighted when transport is rolling.
	updatePatternEditorLocked();

	if ( HydrogenApp::pEngine()->isPatternEditorLocked() ) {
		m_pPatternList->updateEditor();
	}
}

void SongEditorPanel::tempoChangedEvent( int nValue ) {
    auto pSong = HydrogenApp::pEngine()->getSong();
    if ( pSong == nullptr ) {
        return;
    }

	updatePlaybackTrack();

	auto pTimeline = pSong->getTimeline();
	if ( ! pTimeline->isFirstTempoMarkerSpecial() ) {
		return;
	}

	// There is just the special tempo marker -> no tempo markers set
	// by the user. In this case the special marker isn't drawn and
	// doesn't need to be update.
	if ( pTimeline->getAllTempoMarkers().size() == 1 ) {
		return;
	}

	m_pPositionRuler->updateEditor();
}

void SongEditorPanel::timelineActivationEvent(){
	updateTimeline();
	m_pPositionRuler->updateEditor();
}

void SongEditorPanel::timelineUpdateEvent( int nValue ) {
	updateEditors( Editor::Update::Transient );
}

void SongEditorPanel::updatePreferencesEvent( int nValue ) {
	if ( nValue == 1 ) {
		// new preferences loaded within the core
		const auto pPref = HydrogenApp::pPreferences();
		auto pSongEditorPanel = HydrogenApp::get_instance()->getSongEditorPanel();
		if ( pPref->getShowAutomationArea() !=
			 pSongEditorPanel->getAutomationPathView()->isVisible() ) {
			pSongEditorPanel->updateAutomationPathVisibility();
		}

		const int nNewGridWidth = pPref->getSongEditorGridWidth();
		if ( m_pSongEditor->getGridWidth() != nNewGridWidth ) {
			m_pSongEditor->setGridWidth( nNewGridWidth );
			m_pPositionRuler->setGridWidth( nNewGridWidth );
			m_pAutomationPathView->setGridWidth( nNewGridWidth );
		}
		// MaxBars might have change.
		updateWidth();
		updateEditors( Editor::Update::Background );

		updatePlaybackTrack();
	}
}

void SongEditorPanel::updateSongEvent( int nValue ) {

	if ( nValue != 0 ) {
		return;
	}

	// Song loaded

	ensureCursorIsVisible();
	updatePatternMode();
	updateJacktimebaseState();
	updatePatternEditorLocked();
	updatePlaybackTrack();
	updateTimeline();
	updateStyleSheet();

	m_pPositionRuler->updatePosition();
	m_pPositionRuler->updateSongSize();
	updateEditors( Editor::Update::Background );
}

void SongEditorPanel::showPlaybackTrack( bool bVisible )
{
	m_pPlaybackTrackSidebar->setVisible( bVisible );
	m_pPlaybackTrackScrollView->setVisible( bVisible );

	HydrogenApp::pPreferences()->setShowPlaybackTrack( bVisible );

	updatePlaybackTrack();

	// Update visibility buttons.
	HydrogenApp::get_instance()->getMainToolBar()->updateActions();
	auto pMainForm = HydrogenApp::get_instance()->getMainForm();
	if ( pMainForm != nullptr ) {
		pMainForm->updateMenuBar();
	}
}

void SongEditorPanel::zoomIn()
{
	setGridWidth( m_pSongEditor->getGridWidth() + 1 );
}

void SongEditorPanel::zoomOut()
{
	setGridWidth( m_pSongEditor->getGridWidth() - 1 );
}

void SongEditorPanel::setGridWidth( int nWidth )
{
	// The song editor clamps the width. The others and the preference
	// follow it.
	m_pSongEditor->setGridWidth( nWidth );
	const int nClampedWidth = m_pSongEditor->getGridWidth();
	m_pPositionRuler->setGridWidth( nClampedWidth );
	m_pAutomationPathView->setGridWidth( nClampedWidth );

	auto pPref = HydrogenApp::pPreferences();
	pPref->setSongEditorGridWidth( nClampedWidth );
	pPref->setSongEditorGridHeight( m_pSongEditor->getGridHeight() );

	updateWidth();
	updateEditors( Editor::Update::Background );
}

void SongEditorPanel::editTag()
{
	if ( !m_pTagButton->isEnabled() ) {
		return;
	}
	m_pPositionRuler->showTagWidget(
		m_pSongEditor->getCursorPosition().getColumn()
	);
}

void SongEditorPanel::editTempoMarker()
{
	if ( !m_pTempoMarkerButton->isEnabled() ) {
		return;
	}
	m_pPositionRuler->showBpmWidget(
		m_pSongEditor->getCursorPosition().getColumn()
	);
}

void SongEditorPanel::setPatternMode( Song::PatternMode mode )
{
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr || !m_pSinglePatternModeButton->isEnabled() ||
		 pSong->getPatternMode() == mode ) {
		// The exclusive button group keeps the clicked button checked.
		updatePatternMode();
		return;
	}
	HydrogenApp::get_instance()->pushUndoCommand(
		new SE_setPatternModeAction( pSong->getPatternMode(), mode )
	);
}

void SongEditorPanel::togglePatternEditorLocked()
{
	if ( !m_pPatternEditorLockedButton->isEnabled() ) {
		return;
	}
	HydrogenApp::get_instance()->pushUndoCommand(
		new SE_setPatternEditorLockedAction(
			!HydrogenApp::pEngine()->isPatternEditorLocked()
		)
	);
}

void SongEditorPanel::loadPlaybackTrack()
{
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr || !m_pLoadPlaybackTrackButton->isEnabled() ) {
		return;
	}
	auto pPref = HydrogenApp::pPreferences();

	const auto pOldInstrument = pSong->getPlaybackTrackInstrument();
	QString sPath, sFileName;
	if ( pOldInstrument != nullptr &&
		 pOldInstrument->getComponent( 0 ) != nullptr &&
		 pOldInstrument->getComponent( 0 )->getLayer( 0 ) != nullptr &&
		 pOldInstrument->getComponent( 0 )->getLayer( 0 )->getSample() !=
			 nullptr ) {
		sFileName = pOldInstrument->getComponent( 0 )
						->getLayer( 0 )
						->getSample()
						->getFilePath();
		sPath = QFileInfo( sFileName ).absoluteDir().absolutePath();
	}
	else {
		sPath = pPref->getLastOpenPlaybackTrackDirectory();
	}

	if ( !Filesystem::dirReadable( sPath, false ) ) {
		sPath = QDir::homePath();
	}

	QStringList selectedFiles;
	// use AudioFileBrowser, but don't allow multi-select. Also, hide all no
	// necessary controls.
	auto pFileBrowser =
		new AudioFileBrowser( nullptr, false, false, sPath, sFileName );
	if ( DialogProvider::exec( pFileBrowser ) == QDialog::Accepted ) {
		// Only overwrite the default directory if we didn't start
		// from an existing file or the final directory differs from
		// the starting one.
		if ( sFileName.isEmpty() ||
			 sPath != pFileBrowser->getSelectedDirectory() ) {
			pPref->setLastOpenPlaybackTrackDirectory(
				pFileBrowser->getSelectedDirectory()
			);
		}
		selectedFiles = pFileBrowser->getSelectedFiles();
	}
	delete pFileBrowser;

	if ( selectedFiles.isEmpty() ) {
		return;
	}

	loadPlaybackTrackFile( selectedFiles[0] );
}

void SongEditorPanel::loadPlaybackTrackFile( const QString& sPath )
{
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr ) {
		return;
	}
	const auto pOldInstrument = pSong->getPlaybackTrackInstrument();

	const auto pSample = Sample::load( sPath );
	if ( pSample == nullptr ) {
		ERRORLOG( QString( "Failed to load [%1]. Could not update playback "
						   "track." )
					  .arg( sPath ) );
		return;
	}
	auto pNewInstrument =
		Instrument::createPlaybackTrack( pSample, HydrogenApp::pHydrogen() );
	if ( pNewInstrument == nullptr ) {
		ERRORLOG( "Unable to create playback track instrument" );
		return;
	}

	HydrogenApp::get_instance()->pushUndoCommand(
		new SE_replaceInstrumentAction(
			pNewInstrument, pOldInstrument,
			SE_replaceInstrumentAction::Type::AddPlaybackTrack,
			pSample->getFileName()
		)
	);
}

void SongEditorPanel::deletePlaybackTrack()
{
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr || !m_pDeletePlaybackTrackButton->isEnabled() ||
		 pSong->getPlaybackTrackInstrument() == nullptr ) {
		return;
	}
	HydrogenApp::get_instance()->pushUndoCommand(
		new SE_replaceInstrumentAction(
			nullptr, pSong->getPlaybackTrackInstrument(),
			SE_replaceInstrumentAction::Type::DeletePlaybackTrack, ""
		)
	);
}

void SongEditorPanel::editPlaybackTrack()
{
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr || !m_pEditPlaybackTrackButton->isEnabled() ) {
		return;
	}
	auto pInstrument = pSong->getPlaybackTrackInstrument();
	if ( pInstrument == nullptr ) {
		return;
	}
	auto pComponent = pInstrument->getComponent( 0 );
	if ( pComponent == nullptr || pComponent->getLayer( 0 ) == nullptr ) {
		return;
	}
	HydrogenApp::get_instance()->showSampleEditor(
		pComponent->getLayer( 0 ), pComponent, pInstrument
	);
}

void SongEditorPanel::togglePlaybackTrackMute()
{
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr || !m_pMutePlaybackTrackButton->getIsActive() ||
		 pSong->getPlaybackTrackInstrument() == nullptr ) {
		return;
	}
	// Routed through CoreActionController via an undo command (ADR
	// 0027); its redo() applies synchronously, then the
	// PlaybackTrackChanged event resyncs the widgets (incl. on undo).
	const bool bOld = pSong->getPlaybackTrackInstrument()->isMuted();
	HydrogenApp::get_instance()->pushUndoCommand(
		new SE_setPlaybackTrackPropertyAction(
			SE_setPlaybackTrackPropertyAction::Property::Mute,
			bOld ? 1.0f : 0.0f, bOld ? 0.0f : 1.0f
		)
	);
	m_pPlaybackTrackWaveDisplay->updateBackground();
	updateStyleSheet();
}

void SongEditorPanel::stepPlaybackTrackVolume( int nSteps )
{
	// Does nothing while the fader is inactive.
	m_pPlaybackTrackFader->stepValue( nSteps );
}

void SongEditorPanel::faderChanged( WidgetWithInput *pRef )
{
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();

	if ( pSong == nullptr || pSong->getPlaybackTrackInstrument() == nullptr ) {
		return;
	}

	auto pInstrument = pSong->getPlaybackTrackInstrument();

	auto pFader = dynamic_cast<Fader*>( pRef );
	const float fNewValue = std::round( pFader->getValue() * 100 ) / 100;

	if ( pInstrument->getVolume() != fNewValue ) {
		// Routed through CoreActionController via an undo command (ADR 0027); a
		// drag coalesces into one undo step via the "playbackTrack:volume"
		// context, closed by endUndoContext() in leaveEvent().
		HydrogenApp::get_instance()->pushUndoCommand(
			new SE_setPlaybackTrackPropertyAction(
				SE_setPlaybackTrackPropertyAction::Property::Volume,
				pInstrument->getVolume(), fNewValue ),
			"playbackTrack:volume" );
		HydrogenApp::get_instance()->showStatusBarMessage(
			tr( "Playback volume set to" )
				.append( QString( " [%1]" ).arg( fNewValue ) ),
			"SongEditorPanel:PlaybackTrackVolume"
		);
	}
}

void SongEditorPanel::toggleAutomationAreaVisibility() {
	auto pPref = HydrogenApp::pPreferences();
	
	if ( ! pPref->getShowAutomationArea() )	{
		pPref->setShowAutomationArea( true );
	}
	else {
		pPref->setShowAutomationArea( false );
	}

	updateAutomationPathVisibility();
}

void SongEditorPanel::onPreferencesChanged( const H2Core::Preferences::Changes& changes )
{
	const auto pPref = HydrogenApp::pPreferences();
	if ( changes & H2Core::Preferences::Changes::Colors ) {
		updateStyleSheet();
	}

	if ( changes & ( H2Core::Preferences::Changes::GeneralTab |
					 H2Core::Preferences::Changes::Colors |
					 H2Core::Preferences::Changes::Font |
					 H2Core::Preferences::Changes::AppearanceTab ) ) {

        updateIcons();
		updateWidth();
		updateEditors( Editor::Update::Background );
	}
}

void SongEditorPanel::resyncExternalScrollBar()
{
	m_pHScrollBar->setMinimum( m_pEditorScrollView->horizontalScrollBar()->minimum() );
	m_pHScrollBar->setMaximum( m_pEditorScrollView->horizontalScrollBar()->maximum() );
	m_pHScrollBar->setSingleStep( m_pEditorScrollView->horizontalScrollBar()->singleStep() );
	m_pHScrollBar->setPageStep( m_pEditorScrollView->horizontalScrollBar()->pageStep() );
	m_pHScrollBar->setValue( m_pEditorScrollView->horizontalScrollBar()->value() );

	m_pVScrollBar->setMinimum( m_pEditorScrollView->verticalScrollBar()->minimum() );
	m_pVScrollBar->setMaximum( m_pEditorScrollView->verticalScrollBar()->maximum() );
	m_pVScrollBar->setSingleStep( m_pEditorScrollView->verticalScrollBar()->singleStep() );
	m_pVScrollBar->setPageStep( m_pEditorScrollView->verticalScrollBar()->pageStep() );
	m_pVScrollBar->setValue( m_pEditorScrollView->verticalScrollBar()->value() );
}

void SongEditorPanel::resizeEvent( QResizeEvent *ev )
{
	UNUSED( ev );
	resyncExternalScrollBar();
}

void SongEditorPanel::leaveEvent( QEvent* ev )
{
	QWidget::leaveEvent( ev );
	// Close the playback-track volume-drag undo macro so consecutive drag
	// steps coalesce into a single undo step (ADR 0027 / T4.5).
	HydrogenApp::get_instance()->endUndoContext();
}

void SongEditorPanel::updateIcons() {
	QString sIconPath( Skin::getSvgImagePath() );
	if ( HydrogenApp::pPreferences()->getInterfaceTheme()->m_iconColor ==
		 InterfaceTheme::IconColor::White ) {
		sIconPath.append( "/icons/white/" );
	}
	else {
		sIconPath.append( "/icons/black/" );
	}
	const auto pColorTheme = HydrogenApp::pPreferences()->getColorTheme();
	const QColor colorSongEditorToolBarDisabled =
		Skin::makeBackgroundColorInactive(
			Skin::toQColor( pColorTheme->m_songEditor_alternateRowColor ).darker(
				SongEditorPositionRuler::nScalingRuler
			)
		);
	const QColor colorPlaybackTrackToolBarDisabled =
		Skin::makeBackgroundColorInactive( Skin::toQColor( pColorTheme->m_accentColor ).darker(
			SongEditorPanel::nScalingPlaybackTrack
		) );
	const QColor colorTimelineToolBarDisabled =
		Skin::makeBackgroundColorInactive(
			Skin::toQColor( pColorTheme->m_songEditor_alternateRowColor ).darker(
				SongEditorPositionRuler::nScalingTimeline
			)
		);

	Skin::setToolButtonIcon(
		m_pLoadPlaybackTrackButton, sIconPath + "folder.svg",
		colorPlaybackTrackToolBarDisabled
	);
	Skin::setToolButtonIcon(
		m_pDeletePlaybackTrackButton, sIconPath + "bin.svg",
		colorPlaybackTrackToolBarDisabled
	);
	Skin::setToolButtonIcon(
		m_pEditPlaybackTrackButton, sIconPath + "sample-editor.svg",
		colorPlaybackTrackToolBarDisabled
	);

	auto pSong = HydrogenApp::pEngine()->getSong();
	const bool bTimelineEnabled =
		pSong != nullptr ? pSong->getIsTimelineActivated() : false;

	if ( bTimelineEnabled ) {
		Skin::setToolButtonIcon(
			m_pEnableTimelineButton, sIconPath + "enabled.svg",
			colorTimelineToolBarDisabled
		);
	}
	else {
		Skin::setToolButtonIcon(
			m_pEnableTimelineButton, sIconPath + "disabled.svg",
			colorTimelineToolBarDisabled
		);
	}
	Skin::setToolButtonIcon(
		m_pTagButton, sIconPath + "tag.svg", colorTimelineToolBarDisabled
	);
	Skin::setToolButtonIcon(
		m_pTempoMarkerButton, sIconPath + "tempo-marker.svg",
		colorTimelineToolBarDisabled
	);

	Skin::setToolButtonIcon(
		m_pClearButton, sIconPath + "bin.svg", colorSongEditorToolBarDisabled
	);
	Skin::setToolButtonIcon(
		m_pNewPatternButton, sIconPath + "new.svg",
		colorSongEditorToolBarDisabled
	);
	Skin::setToolButtonIcon(
		m_pSinglePatternModeButton, sIconPath + "single_layer.svg",
		colorSongEditorToolBarDisabled
	);
	Skin::setToolButtonIcon(
		m_pStackedPatternModeButton, sIconPath + "multiple_layers.svg",
		colorSongEditorToolBarDisabled
	);

	updatePatternEditorLocked();
}

void SongEditorPanel::updateJacktimebaseState()
{
	updateTimeline();
}

void SongEditorPanel::updatePatternEditorLocked()
{
	QString sIconPath( Skin::getSvgImagePath() );
	if ( HydrogenApp::pPreferences()->getInterfaceTheme()->m_iconColor ==
		 InterfaceTheme::IconColor::White ) {
		sIconPath.append( "/icons/white/" );
	}
	else {
		sIconPath.append( "/icons/black/" );
	}

	const auto pColorTheme = HydrogenApp::pPreferences()->getColorTheme();
	const QColor colorSongEditorToolBarDisabled =
		Skin::makeBackgroundColorInactive(
			Skin::toQColor( pColorTheme->m_songEditor_alternateRowColor ).darker(
				SongEditorPositionRuler::nScalingRuler
			)
		);

	auto pHydrogen = HydrogenApp::pHydrogen();
	if ( pHydrogen->getMode() == Song::Mode::Song ) {
		m_pPatternEditorLockedButton->setEnabled( true );
	}

	if ( pHydrogen->isPatternEditorLocked() ) {
		Skin::setToolButtonIcon(
			m_pPatternEditorLockedButton, sIconPath + "lock_closed.svg",
			colorSongEditorToolBarDisabled
		);
		m_pPatternEditorLockedButton->setChecked(
			pHydrogen->getAudioEngine()->getState() ==
			AudioEngine::State::Playing
		);
	}
	else {
		Skin::setToolButtonIcon(
			m_pPatternEditorLockedButton, sIconPath + "lock_open.svg",
			colorSongEditorToolBarDisabled
		);
		m_pPatternEditorLockedButton->setChecked( false );
	}

	if ( pHydrogen->getMode() == Song::Mode::Pattern ) {
		m_pPatternEditorLockedButton->setEnabled( false );
	}
}

void SongEditorPanel::updatePatternMode() {
	auto pHydrogen = HydrogenApp::pHydrogen();

	// We access the raw variable in the song class since we do not
	// care whether Hydrogen is in song or pattern mode in here.
	if ( pHydrogen->getSong() == nullptr ||
		 pHydrogen->getSong()->getPatternMode() == Song::PatternMode::Selected ) {
		m_pSinglePatternModeButton->setChecked( true );
		m_pStackedPatternModeButton->setChecked( false );
	}
	else {
		m_pSinglePatternModeButton->setChecked( false );
		m_pStackedPatternModeButton->setChecked( true );
	}

	// Those buttons are only accessible in pattern mode.
	m_pSinglePatternModeButton->setDisabled(
		pHydrogen->getMode() == Song::Mode::Song );
	m_pStackedPatternModeButton->setDisabled(
		pHydrogen->getMode() == Song::Mode::Song );
}

void SongEditorPanel::updateStyleSheet() {
	const auto pColorTheme = HydrogenApp::pPreferences()->getColorTheme();
	const QColor colorSongEditorToolBar =
		Skin::toQColor( pColorTheme->m_songEditor_alternateRowColor ).darker(
			SongEditorPositionRuler::nScalingRuler
		);

	const auto pSong = HydrogenApp::pEngine()->getSong();

	QColor colorPlaybackTrackToolBar;
	if ( pSong != nullptr && pSong->getPlaybackTrackInstrument() != nullptr &&
		 pSong->getPlaybackTrackInstrument()->isMuted() ) {
		colorPlaybackTrackToolBar = Skin::toQColor( pColorTheme->m_muteColor );
	}
	else {
		colorPlaybackTrackToolBar = Skin::toQColor( pColorTheme->m_accentColor );
	}
	colorPlaybackTrackToolBar =
		colorPlaybackTrackToolBar.darker( SongEditorPanel::nScalingPlaybackTrack
		);

	const QColor colorTimelineToolBar =
		Skin::toQColor( pColorTheme->m_songEditor_alternateRowColor ).darker(
			SongEditorPositionRuler::nScalingTimeline
		);

	QColor backgroundInactiveColor;
	if ( HydrogenApp::pEngine()->getMode() == Song::Mode::Song ) {
		backgroundInactiveColor = Skin::toQColor( pColorTheme->m_windowColor ).lighter(
		 	Skin::nEditorActiveScaling );
	}
	else {
		backgroundInactiveColor = Skin::toQColor( pColorTheme->m_windowColor );
	}

	setStyleSheet( QString( "\
#PatternListScrollView, #EditorScrollView, #PositionRulerScrollView,\
#PlaybackTrackScrollView, #AutomationPathScrollView, #SongEditorPanel {\
     background-color: %1;\
}" )
				   .arg( backgroundInactiveColor.name() ) );

	m_pPlaybackTrackSidebar->setStyleSheet(
		QString( "\
QWidget {\
     background-color: %1;                      \
}                                               \
QWidget#PlaybackTrackToolBarContainer {\
     border: 1px solid #000; \
}                                               \
" )
			.arg( colorPlaybackTrackToolBar.name() )
	);

	m_pTimelineToolBarContainer->setStyleSheet(
		QString( "\
QWidget {\
     background-color: %1;                      \
}                                               \
QWidget#TimelineToolBarContainer {\
     border: 1px solid #000; \
}                                               \
" )
			.arg( colorTimelineToolBar.name() )
	);

	m_pSongEditorToolBarContainer->setStyleSheet(
		QString( "\
QWidget {\
     background-color: %1;                      \
}                                               \
QWidget#SongEditorToolBarContainer {\
     border: 1px solid #000; \
}                                               \
" )
			.arg( colorSongEditorToolBar.name() )
	);

	Skin::setToolBarStyle(
		m_pSongEditorToolBar, colorSongEditorToolBar, false
	);
	Skin::setToolBarStyle(
		m_pPlaybackTrackToolBar, colorPlaybackTrackToolBar, false
	);
	Skin::setToolBarStyle( m_pTimelineToolBar, colorTimelineToolBar, false );

	m_pMutePlaybackTrackButton->setDefaultBackgroundColor(
		colorPlaybackTrackToolBar
	);
	m_pMutePlaybackTrackButton->setCheckedBackgroundTextColor(
		Skin::toQColor( pColorTheme->m_muteTextColor )
	);
}

void SongEditorPanel::toggleTimeline()
{
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr || !m_pEnableTimelineButton->isEnabled() ) {
		return;
	}
	auto pHydrogenApp = HydrogenApp::get_instance();
	auto pCommonStrings = pHydrogenApp->getCommonStrings();
	const bool bActivate = !pSong->getIsTimelineActivated();
	const QString sMessage =
		QString( "%1 = %2" )
			.arg( pCommonStrings->getTimelineBigButton() )
			.arg(
				bActivate ? pCommonStrings->getStatusOn()
						  : pCommonStrings->getStatusOff()
			);
	pHydrogenApp->pushUndoCommand(
		new SE_activateTimelineAction( bActivate, sMessage )
	);
	updateTimeline();
	pHydrogenApp->showStatusBarMessage( sMessage );
}

void SongEditorPanel::updateTimeline() {
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr ) {
		return;
	}

	auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();
	const auto tempoSource = pHydrogen->getTempoSource( true );

	bool bEnabled, bTempoEnabled;
	if ( pHydrogen->getMode() == Song::Mode::Pattern ) {
		bEnabled = false;
		bTempoEnabled = false;
		m_pEnableTimelineButton->setToolTip(
			pCommonStrings->getTimelineDisabledPatternMode()
		);
	}
	else if ( tempoSource == Hydrogen::Tempo::Midi ) {
		bEnabled = true;
		bTempoEnabled = false;
		m_pEnableTimelineButton->setToolTip(
			pCommonStrings->getTimelineDisabledMidiClock()
		);
	}
	else if ( tempoSource == Hydrogen::Tempo::Jack ) {
		bEnabled = true;
		bTempoEnabled = false;
		m_pEnableTimelineButton->setToolTip(
			pCommonStrings->getTimelineDisabledTimebaseListener()
		);
	}
	else {
		bEnabled = true;
		bTempoEnabled = pSong->getIsTimelineActivated();
		m_pEnableTimelineButton->setToolTip( pCommonStrings->getTimelineEnabled(
		) );
	}

	m_pEnableTimelineButton->setEnabled( bEnabled );
	m_pTagButton->setEnabled( bEnabled );
	m_pTempoMarkerButton->setEnabled( bTempoEnabled );

	updateIcons();
}

void SongEditorPanel::updateWidth()
{
	const auto pPref = HydrogenApp::pPreferences();
	const int nNewWidth = SongEditor::nMargin +
						  pPref->getMaxBars() * m_pSongEditor->getGridWidth();
	m_pSongEditor->setFixedWidth( nNewWidth );
	m_pPositionRuler->setFixedWidth( nNewWidth );
	m_pPlaybackTrackWaveDisplay->setFixedWidth( nNewWidth );

	m_pSongEditor->updateWidth();

	updateEditors( Editor::Update::Background );
}
