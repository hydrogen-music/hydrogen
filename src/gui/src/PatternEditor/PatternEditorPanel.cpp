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

#include <algorithm>
#include <cmath>
#include <limits>

#include <core/Basics/Drumkit.h>
#include <core/Basics/GridPoint.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Pattern.h>
#include <core/Basics/PatternList.h>
#include <core/Basics/Song.h>
#include <core/EventQueue.h>
#include <core/Hydrogen.h>
#include <core/SoundLibrary/SoundLibraryDatabase.h>

#include "DrumPatternEditor.h"
#include "NotePropertiesRuler.h"
#include "PatternEditorSidebar.h"
#include "PatternEditorPanel.h"
#include "PatternEditorRuler.h"
#include "PianoRollEditor.h"

#include <core/CommonStrings.h>
#include "../HydrogenApp.h"
#include "../MainForm.h"
#include "../ShortcutHandler.h"
#include "../MainToolBar/MainToolBar.h"
#include "../PatternPropertiesDialog.h"
#include "../SongEditor/SongEditorPanel.h"
#include "../Skin.h"
#include "../Widgets/Button.h"
#include "../Widgets/ClickableLabel.h"
#include "../Widgets/LCDCombo.h"
#include "../Widgets/LCDSpinBox.h"
#include "../Widgets/MidiLearnableToolButton.h"
#include "../WidgetScrollArea.h"
#include "../UndoActions.h"

using namespace H2Core;

QString PatternEditorPanel::DragTypeToQString( DragType dragType )
{
	switch ( dragType ) {
		case PatternEditorPanel::DragType::Length:
			return "Length";
		case PatternEditorPanel::DragType::Property:
			return "Property";
		default:
			return QString( "Unknown type [%1]" )
				.arg( static_cast<int>( dragType ) );
	}
}

DrumPatternRow::DrumPatternRow() noexcept
	: id( Instrument::EmptyId ),
	  sType( "" ),
	  bAlternate( false ),
	  bMappedToDrumkit( false ),
	  bPlaysBackAudio( false )
{
}
DrumPatternRow::DrumPatternRow(
	Instrument::Id idIn,
	const Instrument::Type& sTypeString,
	bool bAlt,
	bool bMapped,
	bool bPlaysAudio
) noexcept
	: id( idIn ),
	  sType( sTypeString ),
	  bAlternate( bAlt ),
	  bMappedToDrumkit( bMapped ),
	  bPlaysBackAudio( bPlaysAudio )
{
}

bool DrumPatternRow::contains( std::shared_ptr<Note> pNote ) const
{
	if ( pNote == nullptr ) {
		return false;
	}

	// If mapped to a drumkit, the note will have a valid instrument assigned.
	if ( bMappedToDrumkit && pNote->getInstrument() != nullptr &&
		 pNote->getInstrumentId() == id ) {
		// For legacy kits we have no type to compare to. But there will
		// always be an unique instrument id.
		return true;
	}
	else if ( pNote->getInstrument() == nullptr &&
			  pNote->getType().isEmpty() && sType.isEmpty() &&
			  pNote->getInstrumentId() == id ) {
		return true;
	}
	else if ( pNote->getInstrument() == nullptr &&
			  pNote->getType() == sType && ! sType.isEmpty() ) {
		// When dealing with multiple different typed and untyped (or legacy)
		// drumkits, we can end up having notes with the same type but different
		// instrument IDs. In order to keep the number of rows concise and the
		// yield the best UX for typed kits, we will aggregate all those in a
		// single row baed on the type.
		return true;
	}

	return false;
}

QString DrumPatternRow::toQString( const QString& sPrefix, bool bShort ) const
{
	QString s = Base::sPrintIndention;
	QString sOutput;
	if ( !bShort ) {
		sOutput = QString( "%1[DrumPatternRow]\n" )
					  .arg( sPrefix )
					  .append( QString( "%1%2nInstrumentID: %3\n" )
								   .arg( sPrefix )
								   .arg( s )
								   .arg( static_cast<int>( id ) ) )
					  .append( QString( "%1%2sType: %3\n" )
								   .arg( sPrefix )
								   .arg( s )
								   .arg( sType ) )
					  .append( QString( "%1%2bAlternate: %3\n" )
								   .arg( sPrefix )
								   .arg( s )
								   .arg( bAlternate ) )
					  .append( QString( "%1%2bMappedToDrumkit: %3\n" )
								   .arg( sPrefix )
								   .arg( s )
								   .arg( bMappedToDrumkit ) )
					  .append( QString( "%1%2bPlaysBackAudio: %3\n" )
								   .arg( sPrefix )
								   .arg( s )
								   .arg( bPlaysBackAudio ) );
	}
	else {
		sOutput =
			QString( "[DrumPatternRow] " )
				.append(
					QString( "nInstrumentID: %1" ).arg( static_cast<int>( id ) )
				)
				.append( QString( ", sType: %1" ).arg( sType ) )
				.append( QString( ", bAlternate: %1" ).arg( bAlternate ) )
				.append(
					QString( ", bMappedToDrumkit: %1" ).arg( bMappedToDrumkit )
				)
				.append(
					QString( ", bPlaysBackAudio: %1" ).arg( bPlaysBackAudio )
				);
	}

	return sOutput;
}

PatternEditorPanel::PatternEditorPanel( QWidget* pParent )
	: QWidget( pParent ),
	  m_pPattern( nullptr ),
	  m_instance( Editor::Instance::DrumPattern ),
	  m_nCursorColumn( 0 ),
	  m_bPatternSelectedViaTab( false ),
	  m_bTypeLabelsMustBeVisible( false ),
	  m_dragType( DragType::None )
{
	setAcceptDrops( true );

	const auto pPref = HydrogenApp::pPreferences();
	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();
	const auto pHydrogen = HydrogenApp::pHydrogen();
	const auto pSong = pHydrogen->getSong();
	m_nSelectedRowDB = pHydrogen->getSelectedInstrumentNumber();

	m_nResolution = pPref->getPatternEditorGridResolution();
	m_bIsUsingTriplets = pPref->isPatternEditorUsingTriplets();
	m_bQuantized = pPref->getQuantizeEvents();

	QFont boldFont(
		pPref->getFontTheme()->m_sApplicationFontFamily,
		getPointSize( pPref->getFontTheme()->m_fontSize )
	);
	boldFont.setBold( true );

	////////////////////////////////////////////////////////////////////////////

	m_pTabBar = new QTabBar( this );
	m_pTabBar->setFocusPolicy( Qt::ClickFocus );
	m_pTabBar->setObjectName( "patternEditorTabBar" );
	// Select a different pattern
	connect( m_pTabBar, &QTabBar::tabBarClicked, [&]( int nIndex ) {
		if ( HydrogenApp::pEngine()->isPatternEditorLocked() &&
			 HydrogenApp::pEngine()->getAudioEngine()->getState() ==
				 AudioEngine::State::Playing ) {
			HydrogenApp::get_instance()
				->getSongEditorPanel()
				->highlightPatternEditorLocked();
		}
		else {
			// Select the pattern in case it is not already selected.
			const auto it = m_tabPatternMap.find( nIndex );
			if ( it != m_tabPatternMap.end() &&
				 it->second != m_nPatternNumber ) {
				m_bPatternSelectedViaTab = true;
				HydrogenApp::pEngine()
					->getCoreActionController()
					->selectPattern( it->second );
			}
		}
	} );
	// Open the properties dialog for a particular pattern.
	connect( m_pTabBar, &QTabBar::tabBarDoubleClicked, [&]( int nIndex ) {
		const int nPattern = m_tabPatternMap[nIndex];
		if ( HydrogenApp::pEngine()->getSong() != nullptr ) {
			const auto pPattern =
				HydrogenApp::pEngine()->getSong()->getPatternList()->get(
					nPattern
				);
			if ( pPattern != nullptr ) {
				PatternPropertiesDialog dialog(
					this, pPattern, nPattern,
					PatternPropertiesDialog::Action::ModifyViaUndo
				);
				dialog.exec();
			}
		}
	} );

	////////////////////////////////////////////////////////////////////////////
	// Sidebar toolbar containing all buttons
	m_pToolBar = new QToolBar( nullptr );
	m_pToolBar->setFixedHeight( PatternEditorPanel::nToolBarHeight );
	m_pToolBar->setFocusPolicy( Qt::ClickFocus );

	auto createButton = [&]( const QString& sText ) {
		auto pButton = new QToolButton( m_pToolBar );
		pButton->setCheckable( true );
		pButton->setFocusPolicy( Qt::NoFocus );
		pButton->setToolTip( sText );
		pButton->setFixedSize(
			PatternEditorPanel::nButtonWidth, PatternEditorPanel::nButtonHeight
		);

		return pButton;
	};

	auto createLearnableButton = [&]( const QString& sText ) {
		auto pLearnableButton =
			new MidiLearnableToolButton( m_pToolBar, sText );
		pLearnableButton->setCheckable( true );
		pLearnableButton->setFixedSize(
			PatternEditorPanel::nButtonWidth, PatternEditorPanel::nButtonHeight
		);

		return pLearnableButton;
	};

	////////////////////////////////////////////////////////////////////////////

	m_pEditButton = createLearnableButton( pCommonStrings->getEditModeButton() );
	m_pEditButton->setObjectName( "PatternEditorEditModeBtn" );
	m_pToolBar->addWidget( m_pEditButton );

	m_pToolBar->addSeparator();

	// Switching editor instances
	auto pInstanceGroup = new QButtonGroup( m_pToolBar );
	pInstanceGroup->setExclusive( true );

	m_pDrumPatternButton =
		createLearnableButton( pCommonStrings->getShowDrumkitEditorToolTip() );
	m_pDrumPatternButton->setObjectName( "ShowDrumBtn" );
	m_pDrumPatternButton->setChecked(
		m_instance == Editor::Instance::DrumPattern
	);
	connect( m_pDrumPatternButton, &QToolButton::clicked, [&]() {
		setInstance( Editor::Instance::DrumPattern );
	} );
	m_pToolBar->addWidget( m_pDrumPatternButton );
	pInstanceGroup->addButton( m_pDrumPatternButton );

	m_pPianoRollButton =
		createLearnableButton( pCommonStrings->getShowPianoRollEditorToolTip() );
	m_pPianoRollButton->setObjectName( "ShowPianoBtn" );
	m_pPianoRollButton->setChecked( m_instance == Editor::Instance::PianoRoll );
	connect( m_pPianoRollButton, &QToolButton::clicked, [&]() {
		setInstance( Editor::Instance::PianoRoll );
	} );
	m_pToolBar->addWidget( m_pPianoRollButton );
	pInstanceGroup->addButton( m_pPianoRollButton );

	m_pToolBar->addSeparator();

	m_pHearNotesButton = createButton( pCommonStrings->getHearNewNotes() );
	connect( m_pHearNotesButton, &QToolButton::clicked, [=]() {
		setHearNewNotes( m_pHearNotesButton->isChecked() );
	} );
	m_pHearNotesButton->setChecked( pPref->getHearNewNotes() );
	m_pHearNotesButton->setObjectName( "HearNotesBtn" );
	m_pToolBar->addWidget( m_pHearNotesButton );

	m_pToolBar->addSeparator();

	m_pQuantizeButton = createButton( pCommonStrings->getQuantizeEvents() );
	m_pQuantizeButton->setChecked( pPref->getQuantizeEvents() );
	m_pQuantizeButton->setObjectName( "QuantizeEventsBtn" );
	connect( m_pQuantizeButton, &QToolButton::clicked, [&]() {
		setQuantizeEvents( m_pQuantizeButton->isChecked() );
	} );
	m_pToolBar->addWidget( m_pQuantizeButton );

	m_pToolBar->addSeparator();

	////////////////////////////////////////////////////////////////////////////
	// Main toolbar containing the patter size and resolution widgets

	const int nWidgetHeight = PatternEditorPanel::nToolBarHeight -
							  2 * PatternEditorPanel::nToolBarMargin;

	m_pLCDSpinBoxNumerator = new LCDSpinBox(
		m_pToolBar, QSize( 62, nWidgetHeight ), LCDSpinBox::Type::Double, 0.1,
		std::numeric_limits<int>::max()
	);
	m_pLCDSpinBoxNumerator->setModifierTarget( Modifier::Pattern );
	m_pLCDSpinBoxNumerator->setKind( LCDSpinBox::Kind::PatternSizeNumerator );
	m_pLCDSpinBoxNumerator->setObjectName( "PatternSizeNumerator" );
	m_pLCDSpinBoxNumerator->setToolTip(
		pCommonStrings->getPatternSizeNumerator()
	);
	connect(
		m_pLCDSpinBoxNumerator, &LCDSpinBox::slashKeyPressed, this,
		&PatternEditorPanel::switchPatternSizeFocus
	);
	connect(
		m_pLCDSpinBoxNumerator, SIGNAL( valueChanged( double ) ), this,
		SLOT( patternSizeChanged( double ) )
	);
	m_pLCDSpinBoxNumerator->setKeyboardTracking( false );
	m_pLCDSpinBoxNumerator->setFocusPolicy( Qt::ClickFocus );
	m_pToolBar->addWidget( m_pLCDSpinBoxNumerator );

	m_pPatternSizeSeparatorLabel = new ClickableLabel(
		m_pToolBar, QSize( 9, nWidgetHeight ), "/",
		ClickableLabel::DefaultColor::Dark
	);
	m_pPatternSizeSeparatorLabel->setText( "/" );
	m_pPatternSizeSeparatorLabel->setFont( boldFont );
	m_pPatternSizeSeparatorLabel->setToolTip(
		tr( "You can use the '/' inside the pattern size spin boxes to switch "
			"back and forth." )
	);
	m_pToolBar->addWidget( m_pPatternSizeSeparatorLabel );

	m_pLCDSpinBoxDenominator = new LCDSpinBox(
		m_pToolBar, QSize( 48, nWidgetHeight ), LCDSpinBox::Type::Int, 1, 192
	);
	m_pLCDSpinBoxDenominator->setModifierTarget( Modifier::Pattern );
	m_pLCDSpinBoxDenominator->setKind( LCDSpinBox::Kind::PatternSizeDenominator
	);
	m_pLCDSpinBoxDenominator->setObjectName( "PatternSizeDenominator" );
	m_pLCDSpinBoxDenominator->setToolTip(
		pCommonStrings->getPatternSizeDenominator()
	);
	connect(
		m_pLCDSpinBoxDenominator, &LCDSpinBox::slashKeyPressed, this,
		&PatternEditorPanel::switchPatternSizeFocus
	);
	connect(
		m_pLCDSpinBoxDenominator, SIGNAL( valueChanged( double ) ), this,
		SLOT( patternSizeChanged( double ) )
	);
	m_pLCDSpinBoxDenominator->setKeyboardTracking( false );
	m_pLCDSpinBoxDenominator->setFocusPolicy( Qt::ClickFocus );
	m_pToolBar->addWidget( m_pLCDSpinBoxDenominator );

	m_pToolBar->addSeparator();

	// GRID resolution
	m_pResolutionCombo = new LCDCombo( m_pToolBar, QSize( 0, 0 ) );
	m_pResolutionCombo->setModifierTarget( Modifier::Song );
	m_pResolutionCombo->setFocusPolicy( Qt::ClickFocus );
	m_pResolutionCombo->setMinimumSize( QSize( 24, nWidgetHeight ) );
	m_pResolutionCombo->setMaximumSize( QSize( 500, nWidgetHeight ) );
	m_pResolutionCombo->setObjectName( "PatternEditorResolutionCombo" );
	m_pResolutionCombo->setToolTip( pCommonStrings->getSelectGridResolution() );
	m_pResolutionCombo->insertItem(
		0, QString( "1/4 - " ).append( tr( "quarter" ) )
	);
	m_pResolutionCombo->insertItem(
		1, QString( "1/8 - " ).append( tr( "eighth" ) )
	);
	m_pResolutionCombo->insertItem(
		2, QString( "1/16 - " ).append( tr( "sixteenth" ) )
	);
	m_pResolutionCombo->insertItem(
		3, QString( "1/32 - " ).append( tr( "thirty-second" ) )
	);
	m_pResolutionCombo->insertItem(
		4, QString( "1/64 - " ).append( tr( "sixty-fourth" ) )
	);
	m_pResolutionCombo->insertSeparator( 5 );
	m_pResolutionCombo->insertItem(
		6, QString( "1/4T - " ).append( tr( "quarter triplet" ) )
	);
	m_pResolutionCombo->insertItem(
		7, QString( "1/8T - " ).append( tr( "eighth triplet" ) )
	);
	m_pResolutionCombo->insertItem(
		8, QString( "1/16T - " ).append( tr( "sixteenth triplet" ) )
	);
	m_pResolutionCombo->insertItem(
		9, QString( "1/32T - " ).append( tr( "thirty-second triplet" ) )
	);
	m_pResolutionCombo->insertSeparator( 10 );
	m_pResolutionCombo->insertItem( 11, tr( "off" ) );

	connect(
		static_cast<QComboBox*>( m_pResolutionCombo ),
		QOverload<int>::of( &QComboBox::activated ),
		[&]( int nIndex ) {
			// Each selection is a step of its own.
			changeGridResolution( nIndex );
		}
	);
	m_pToolBar->addWidget( m_pResolutionCombo );

	////////////////////////////////////////////////////////////////////////////
	// Drumkit label
	m_pDrumkitLabel = new ClickableLabel(
		nullptr, QSize( 0, 0 ), "", ClickableLabel::DefaultColor::Bright, false
	);
	m_pDrumkitLabel->setFocusPolicy( Qt::ClickFocus );
	m_pDrumkitLabel->setFont( boldFont );
	m_pDrumkitLabel->setIndent( PatternEditorSidebar::m_nMargin );
	m_pDrumkitLabel->setToolTip( tr( "Drumkit used in the current song" ) );
	if ( pSong != nullptr && pSong->getDrumkit() != nullptr ) {
		m_pDrumkitLabel->setText( pSong->getDrumkit()->getName() );
	}
	connect( m_pDrumkitLabel, &ClickableLabel::labelDoubleClicked, [=]() {
		HydrogenApp::get_instance()->getMainForm()->action_drumkit_properties();
	} );

	////////////////////////////////////////////////////////////////////////////
	// Zoom buttons
	m_pZoomInBtn = new Button(
		nullptr, QSize( 19, 15 ), Button::Type::Push, "plus.svg", "",
		QSize( 9, 9 ), pCommonStrings->getZoomIn()
	);
	m_pZoomInBtn->setFocusPolicy( Qt::ClickFocus );
	m_pZoomInBtn->setObjectName( "PatternEditorZoomInButton" );
	connect( m_pZoomInBtn, &QPushButton::clicked, [=]() { zoomIn(); } );

	m_pZoomOutBtn = new Button(
		nullptr, QSize( 19, 15 ), Button::Type::Push, "minus.svg", "",
		QSize( 9, 9 ), pCommonStrings->getZoomOut()
	);
	m_pZoomOutBtn->setFocusPolicy( Qt::ClickFocus );
	m_pZoomOutBtn->setObjectName( "PatternEditorZoomOutButton" );
	connect( m_pZoomOutBtn, &QPushButton::clicked, [=]() { zoomOut(); } );

	////////////////////////////////////////////////////////////////////////////
	// Scrollbars

	// external horizontal scrollbar
	m_pPatternEditorHScrollBar = new QScrollBar( Qt::Horizontal, nullptr );
	m_pPatternEditorHScrollBar->setObjectName( "PatternEditorHScrollBar" );
	m_pPatternEditorHScrollBar->setFocusPolicy( Qt::ClickFocus );
	connect(
		m_pPatternEditorHScrollBar, SIGNAL( valueChanged( int ) ), this,
		SLOT( syncToExternalHorizontalScrollbar( int ) )
	);

	// external vertical scrollbar
	m_pPatternEditorVScrollBar = new QScrollBar( Qt::Vertical, nullptr );
	m_pPatternEditorVScrollBar->setObjectName( "PatternEditorVScrollBar" );
	m_pPatternEditorVScrollBar->setFocusPolicy( Qt::ClickFocus );
	connect(
		m_pPatternEditorVScrollBar, SIGNAL( valueChanged( int ) ), this,
		SLOT( syncToExternalHorizontalScrollbar( int ) )
	);

	QHBoxLayout* pPatternEditorHScrollBarLayout = new QHBoxLayout();
	pPatternEditorHScrollBarLayout->setSpacing( 0 );
	pPatternEditorHScrollBarLayout->setContentsMargins( 0, 0, 0, 0 );
	pPatternEditorHScrollBarLayout->addWidget( m_pPatternEditorHScrollBar );
	pPatternEditorHScrollBarLayout->addWidget( m_pZoomInBtn );
	pPatternEditorHScrollBarLayout->addWidget( m_pZoomOutBtn );

	m_pPatternEditorHScrollBarContainer = new QWidget();
	m_pPatternEditorHScrollBarContainer->setLayout(
		pPatternEditorHScrollBarLayout
	);

	updateResolutionCombo();
	updatePatternInfo();
	updateDB();
	updateIcons();

	// restore grid resolution
	m_nCursorIncrement = ( m_bIsUsingTriplets ? 4 : 3 ) * 4 *
						 H2Core::nTicksPerQuarter / ( m_nResolution * 3 );

	HydrogenApp::get_instance()->addEventListener( this );

	connect(
		HydrogenApp::get_instance(), &HydrogenApp::preferencesChanged, this,
		&PatternEditorPanel::onPreferencesChanged
	);
}

PatternEditorPanel::~PatternEditorPanel()
{
}

void PatternEditorPanel::createEditors()
{
	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();

	// Ruler ScrollView
	m_pRulerScrollView = new WidgetScrollArea( nullptr );
	m_pRulerScrollView->setObjectName( "RulerScrollView" );
	m_pRulerScrollView->setFocusPolicy( Qt::NoFocus );
	m_pRulerScrollView->setFrameShape( QFrame::NoFrame );
	m_pRulerScrollView->setVerticalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	m_pRulerScrollView->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	m_pRulerScrollView->setFixedHeight( 25 );
	// Ruler
	m_pPatternEditorRuler =
		new PatternEditorRuler( m_pRulerScrollView->viewport() );
	m_pPatternEditorRuler->setFocusPolicy( Qt::ClickFocus );

	m_pRulerScrollView->setWidget( m_pPatternEditorRuler );
	connect(
		m_pRulerScrollView->horizontalScrollBar(),
		SIGNAL( valueChanged( int ) ), this,
		SLOT( on_patternEditorHScroll( int ) )
	);

	// Drum Pattern
	m_pEditorScrollView = new WidgetScrollArea( nullptr );
	m_pEditorScrollView->setObjectName( "EditorScrollView" );
	m_pEditorScrollView->setFocusPolicy( Qt::NoFocus );
	m_pEditorScrollView->setFrameShape( QFrame::NoFrame );
	m_pEditorScrollView->setVerticalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	m_pEditorScrollView->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );

	m_pDrumPatternEditor =
		new DrumPatternEditor( m_pEditorScrollView->viewport() );

	m_pEditorScrollView->setWidget( m_pDrumPatternEditor );
	m_pEditorScrollView->setFocusPolicy( Qt::ClickFocus );
	m_pEditorScrollView->setFocusProxy( m_pDrumPatternEditor );

	m_pPatternEditorRuler->setFocusProxy( m_pEditorScrollView );

	connect(
		m_pPatternEditorVScrollBar, SIGNAL( valueChanged( int ) ),
		m_pDrumPatternEditor, SLOT( scrolled( int ) )
	);
	connect(
		m_pPatternEditorHScrollBar, SIGNAL( valueChanged( int ) ),
		m_pDrumPatternEditor, SLOT( scrolled( int ) )
	);
	connect(
		m_pEditorScrollView->verticalScrollBar(), SIGNAL( valueChanged( int ) ),
		this, SLOT( on_patternEditorVScroll( int ) )
	);
	connect(
		m_pEditorScrollView->horizontalScrollBar(),
		SIGNAL( valueChanged( int ) ), this,
		SLOT( on_patternEditorHScroll( int ) )
	);

	// PianoRollEditor
	m_pPianoRollScrollView = new WidgetScrollArea( nullptr );
	m_pPianoRollScrollView->setObjectName( "PianoRollScrollView" );
	m_pPianoRollScrollView->setFocusPolicy( Qt::NoFocus );
	m_pPianoRollScrollView->setFrameShape( QFrame::NoFrame );
	m_pPianoRollScrollView->setVerticalScrollBarPolicy( Qt::ScrollBarAsNeeded );
	m_pPianoRollScrollView->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff
	);
	m_pPianoRollEditor =
		new PianoRollEditor( m_pPianoRollScrollView->viewport() );
	m_pPianoRollScrollView->setWidget( m_pPianoRollEditor );
	connect(
		m_pPianoRollScrollView->horizontalScrollBar(),
		SIGNAL( valueChanged( int ) ), this,
		SLOT( on_patternEditorHScroll( int ) )
	);
	connect(
		m_pPianoRollScrollView->horizontalScrollBar(),
		SIGNAL( valueChanged( int ) ), m_pPianoRollEditor,
		SLOT( scrolled( int ) )
	);
	connect(
		m_pPianoRollScrollView->verticalScrollBar(),
		SIGNAL( valueChanged( int ) ), m_pPianoRollEditor,
		SLOT( scrolled( int ) )
	);

	m_pPianoRollScrollView->hide();
	m_pPianoRollScrollView->setFocusProxy( m_pPianoRollEditor );

	m_pPianoRollEditor->mergeSelectionGroups( m_pDrumPatternEditor );

	// Instrument list
	m_pSidebarScrollView = new WidgetScrollArea( nullptr );
	m_pSidebarScrollView->setObjectName( "SidebarScrollView" );
	m_pSidebarScrollView->setFocusPolicy( Qt::ClickFocus );
	m_pSidebarScrollView->setFrameShape( QFrame::NoFrame );
	m_pSidebarScrollView->setVerticalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	m_pSidebarScrollView->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff
	);

	m_pSidebar = new PatternEditorSidebar( m_pSidebarScrollView->viewport() );
	m_pSidebarScrollView->setWidget( m_pSidebar );
	m_pSidebarScrollView->setFixedWidth( m_pSidebar->width() );
	m_pSidebar->setFocusPolicy( Qt::ClickFocus );
	m_pSidebar->setFocusProxy( m_pEditorScrollView );

	connect(
		m_pSidebarScrollView->verticalScrollBar(),
		SIGNAL( valueChanged( int ) ), this,
		SLOT( on_patternEditorVScroll( int ) )
	);
	m_pSidebarScrollView->setFocusProxy( m_pSidebar );

	// NOTE_VELOCITY EDITOR
	m_pNoteVelocityScrollView = new WidgetScrollArea( nullptr );
	m_pNoteVelocityScrollView->setObjectName( "NoteVelocityScrollView" );
	m_pNoteVelocityScrollView->setFocusPolicy( Qt::NoFocus );
	m_pNoteVelocityScrollView->setFrameShape( QFrame::NoFrame );
	m_pNoteVelocityScrollView->setVerticalScrollBarPolicy(
		Qt::ScrollBarAlwaysOff
	);
	m_pNoteVelocityScrollView->setHorizontalScrollBarPolicy(
		Qt::ScrollBarAlwaysOff
	);
	m_pNoteVelocityEditor = new NotePropertiesRuler(
		m_pNoteVelocityScrollView->viewport(),
		NotePropertiesRuler::Property::Velocity,
		NotePropertiesRuler::Layout::Normalized
	);
	m_pNoteVelocityScrollView->setWidget( m_pNoteVelocityEditor );
	m_pNoteVelocityScrollView->setFixedHeight( 100 );
	connect(
		m_pNoteVelocityScrollView->horizontalScrollBar(),
		SIGNAL( valueChanged( int ) ), this,
		SLOT( on_patternEditorHScroll( int ) )
	);
	connect(
		m_pNoteVelocityScrollView->horizontalScrollBar(),
		SIGNAL( valueChanged( int ) ), m_pNoteVelocityEditor,
		SLOT( scrolled( int ) )
	);

	m_pNoteVelocityEditor->mergeSelectionGroups( m_pDrumPatternEditor );

	// NOTE_PAN EDITOR
	m_pNotePanScrollView = new WidgetScrollArea( nullptr );
	m_pNotePanScrollView->setObjectName( "NotePanScrollView" );
	m_pNotePanScrollView->setFocusPolicy( Qt::NoFocus );
	m_pNotePanScrollView->setFrameShape( QFrame::NoFrame );
	m_pNotePanScrollView->setVerticalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
	m_pNotePanScrollView->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff
	);
	m_pNotePanEditor = new NotePropertiesRuler(
		m_pNotePanScrollView->viewport(), NotePropertiesRuler::Property::Pan,
		NotePropertiesRuler::Layout::Centered
	);
	m_pNotePanScrollView->setWidget( m_pNotePanEditor );
	m_pNotePanScrollView->setFixedHeight( 100 );

	connect(
		m_pNotePanScrollView->horizontalScrollBar(),
		SIGNAL( valueChanged( int ) ), this,
		SLOT( on_patternEditorHScroll( int ) )
	);
	connect(
		m_pNotePanScrollView->horizontalScrollBar(),
		SIGNAL( valueChanged( int ) ), m_pNotePanEditor, SLOT( scrolled( int ) )
	);

	m_pNotePanEditor->mergeSelectionGroups( m_pDrumPatternEditor );

	// NOTE_LEADLAG EDITOR
	m_pNoteLeadLagScrollView = new WidgetScrollArea( nullptr );
	m_pNoteLeadLagScrollView->setObjectName( "NoteLeadLagScrollView" );
	m_pNoteLeadLagScrollView->setFocusPolicy( Qt::NoFocus );
	m_pNoteLeadLagScrollView->setFrameShape( QFrame::NoFrame );
	m_pNoteLeadLagScrollView->setVerticalScrollBarPolicy( Qt::ScrollBarAlwaysOff
	);
	m_pNoteLeadLagScrollView->setHorizontalScrollBarPolicy(
		Qt::ScrollBarAlwaysOff
	);
	m_pNoteLeadLagEditor = new NotePropertiesRuler(
		m_pNoteLeadLagScrollView->viewport(),
		NotePropertiesRuler::Property::LeadLag,
		NotePropertiesRuler::Layout::Centered
	);
	m_pNoteLeadLagScrollView->setWidget( m_pNoteLeadLagEditor );
	m_pNoteLeadLagScrollView->setFixedHeight( 100 );

	connect(
		m_pNoteLeadLagScrollView->horizontalScrollBar(),
		SIGNAL( valueChanged( int ) ), this,
		SLOT( on_patternEditorHScroll( int ) )
	);
	connect(
		m_pNoteLeadLagScrollView->horizontalScrollBar(),
		SIGNAL( valueChanged( int ) ), m_pNoteLeadLagEditor,
		SLOT( scrolled( int ) )
	);

	m_pNoteLeadLagEditor->mergeSelectionGroups( m_pDrumPatternEditor );

	// NOTE_NOTEKEY EDITOR
	m_pNoteKeyOctaveScrollView = new WidgetScrollArea( nullptr );
	m_pNoteKeyOctaveScrollView->setObjectName( "NoteNoteKeyScrollView" );
	m_pNoteKeyOctaveScrollView->setFocusPolicy( Qt::NoFocus );
	m_pNoteKeyOctaveScrollView->setFrameShape( QFrame::NoFrame );
	m_pNoteKeyOctaveScrollView->setVerticalScrollBarPolicy(
		Qt::ScrollBarAlwaysOff
	);
	m_pNoteKeyOctaveScrollView->setHorizontalScrollBarPolicy(
		Qt::ScrollBarAlwaysOff
	);
	m_pNoteKeyOctaveEditor = new NotePropertiesRuler(
		m_pNoteKeyOctaveScrollView->viewport(),
		NotePropertiesRuler::Property::KeyOctave,
		NotePropertiesRuler::Layout::KeyOctave
	);
	m_pNoteKeyOctaveScrollView->setWidget( m_pNoteKeyOctaveEditor );
	m_pNoteKeyOctaveScrollView->setFixedHeight(
		NotePropertiesRuler::nKeyOctaveHeight
	);
	connect(
		m_pNoteKeyOctaveScrollView->horizontalScrollBar(),
		SIGNAL( valueChanged( int ) ), this,
		SLOT( on_patternEditorHScroll( int ) )
	);
	connect(
		m_pNoteKeyOctaveScrollView->horizontalScrollBar(),
		SIGNAL( valueChanged( int ) ), m_pNoteKeyOctaveEditor,
		SLOT( scrolled( int ) )
	);

	m_pNoteKeyOctaveEditor->mergeSelectionGroups( m_pDrumPatternEditor );

	// NOTE_PROBABILITY EDITOR
	m_pNoteProbabilityScrollView = new WidgetScrollArea( nullptr );
	m_pNoteProbabilityScrollView->setObjectName( "NoteProbabilityScrollView" );
	m_pNoteProbabilityScrollView->setFocusPolicy( Qt::NoFocus );
	m_pNoteProbabilityScrollView->setFrameShape( QFrame::NoFrame );
	m_pNoteProbabilityScrollView->setVerticalScrollBarPolicy(
		Qt::ScrollBarAlwaysOff
	);
	m_pNoteProbabilityScrollView->setHorizontalScrollBarPolicy(
		Qt::ScrollBarAlwaysOff
	);
	m_pNoteProbabilityEditor = new NotePropertiesRuler(
		m_pNoteProbabilityScrollView->viewport(),
		NotePropertiesRuler::Property::Probability,
		NotePropertiesRuler::Layout::Normalized
	);
	m_pNoteProbabilityScrollView->setWidget( m_pNoteProbabilityEditor );
	m_pNoteProbabilityScrollView->setFixedHeight( 100 );
	connect(
		m_pNoteProbabilityScrollView->horizontalScrollBar(),
		SIGNAL( valueChanged( int ) ), this,
		SLOT( on_patternEditorHScroll( int ) )
	);
	connect(
		m_pNoteProbabilityScrollView->horizontalScrollBar(),
		SIGNAL( valueChanged( int ) ), m_pNoteProbabilityEditor,
		SLOT( scrolled( int ) )
	);

	m_pNoteProbabilityEditor->mergeSelectionGroups( m_pDrumPatternEditor );

	m_pPropertiesPanel = new QWidget( nullptr );
	m_pPropertiesPanel->setObjectName( "PropertiesPanel" );
	m_pPropertiesPanel->setFixedHeight( 100 );
	m_pPropertiesPanel->setMaximumWidth( PatternEditorSidebar::m_nWidth );

	QVBoxLayout* pPropertiesVBox = new QVBoxLayout( m_pPropertiesPanel );
	pPropertiesVBox->setSpacing( 0 );
	pPropertiesVBox->setContentsMargins( 0, 0, 0, 0 );

	m_pPropertiesCombo = new LCDCombo( nullptr, QSize( 0, 0 ) );
	m_pPropertiesCombo->setFixedHeight( 18 );
	m_pPropertiesCombo->setMaximumWidth( PatternEditorSidebar::m_nWidth );
	m_pPropertiesCombo->setFocusPolicy( Qt::ClickFocus );
	m_pPropertiesCombo->setToolTip( pCommonStrings->getSelectNoteProperties() );
	m_pPropertiesCombo->addItem( pCommonStrings->getNotePropertyVelocity() );
	m_pPropertiesCombo->addItem( pCommonStrings->getNotePropertyPan() );
	m_pPropertiesCombo->addItem( pCommonStrings->getNotePropertyLeadLag() );
	m_pPropertiesCombo->addItem( pCommonStrings->getNotePropertyKeyOctave() );
	m_pPropertiesCombo->addItem( pCommonStrings->getNotePropertyProbability() );
	// is triggered here below
	m_pPropertiesCombo->setObjectName( "PropertiesCombo" );
	connect(
		m_pPropertiesCombo, SIGNAL( currentIndexChanged( int ) ), this,
		SLOT( propertiesComboChanged( int ) )
	);
	m_pPropertiesCombo->setCurrentIndex( 0 );
	propertiesComboChanged( 0 );

	pPropertiesVBox->addWidget( m_pPropertiesCombo );

	// Layout
	QWidget* pMainPanel = new QWidget();
	pMainPanel->setObjectName( "MainPanel" );
	QGridLayout* pGrid = new QGridLayout();
	pGrid->setSpacing( 0 );
	pGrid->setContentsMargins( 0, 0, 0, 0 );

	pGrid->addWidget( m_pTabBar, 0, 1, 1, 2 );
	pGrid->addWidget( m_pToolBar, 1, 1, 1, 2 );
	pGrid->addWidget( m_pDrumkitLabel, 2, 0 );
	pGrid->addWidget( m_pRulerScrollView, 2, 1, 1, 2 );

	pGrid->addWidget( m_pSidebarScrollView, 3, 0 );

	pGrid->addWidget( m_pEditorScrollView, 3, 1 );
	pGrid->addWidget( m_pPianoRollScrollView, 3, 1 );

	pGrid->addWidget( m_pPatternEditorVScrollBar, 3, 2 );
	pGrid->addWidget( m_pPatternEditorHScrollBarContainer, 10, 1 );
	pGrid->addWidget( m_pNoteVelocityScrollView, 5, 1 );
	pGrid->addWidget( m_pNotePanScrollView, 5, 1 );
	pGrid->addWidget( m_pNoteLeadLagScrollView, 5, 1 );
	pGrid->addWidget( m_pNoteKeyOctaveScrollView, 5, 1 );
	pGrid->addWidget( m_pNoteProbabilityScrollView, 5, 1 );

	pGrid->addWidget( m_pPropertiesPanel, 5, 0 );
	pGrid->setRowStretch( 3, 100 );
	pMainPanel->setLayout( pGrid );

	QVBoxLayout* pVBox = new QVBoxLayout();
	pVBox->setSpacing( 0 );
	pVBox->setContentsMargins( 0, 0, 0, 0 );
	this->setLayout( pVBox );

	pVBox->addWidget( pMainPanel );

	updateStyleSheet();
	updateTypeLabelVisibility();
}

void PatternEditorPanel::updateDrumkitLabel()
{
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr || pSong->getDrumkit() == nullptr ) {
		return;
	}

	const auto pFontTheme = HydrogenApp::pPreferences()->getFontTheme();

	QFont font(
		pFontTheme->m_sApplicationFontFamily,
		getPointSize( pFontTheme->m_fontSize )
	);
	font.setBold( true );
	m_pDrumkitLabel->setFont( font );

	QString sName( pSong->getDrumkit()->getName() );
	if ( pSong->getDrumkit()->getIsModified() ) {
		sName.append( "*" );
	}
	m_pDrumkitLabel->setText( sName );
}

void PatternEditorPanel::drumkitLoadedEvent()
{
	updateDrumkitLabel();

	const int nPreviousRows = m_db.size();

	updateDB();
	updateEditors( Editor::Update::Background );
	m_pSidebar->updateRows();

	if ( nPreviousRows != m_db.size() ) {
		resizeEvent( nullptr );
	}
}

void PatternEditorPanel::drumkitIsModifiedEvent()
{
	updateDrumkitLabel();
}

void PatternEditorPanel::syncToExternalHorizontalScrollbar( int )
{
	// INFOLOG( "[syncToExternalHorizontalScrollbar]" );

	// drum Editor
	m_pEditorScrollView->horizontalScrollBar()->setValue(
		m_pPatternEditorHScrollBar->value()
	);
	m_pEditorScrollView->verticalScrollBar()->setValue(
		m_pPatternEditorVScrollBar->value()
	);

	// piano roll Editor
	m_pPianoRollScrollView->horizontalScrollBar()->setValue(
		m_pPatternEditorHScrollBar->value()
	);

	// Ruler
	m_pRulerScrollView->horizontalScrollBar()->setValue(
		m_pPatternEditorHScrollBar->value()
	);

	// Instrument list
	m_pSidebarScrollView->verticalScrollBar()->setValue(
		m_pPatternEditorVScrollBar->value()
	);

	// Velocity ruler
	m_pNoteVelocityScrollView->horizontalScrollBar()->setValue(
		m_pPatternEditorHScrollBar->value()
	);

	// pan ruler
	m_pNotePanScrollView->horizontalScrollBar()->setValue(
		m_pPatternEditorHScrollBar->value()
	);

	// leadlag ruler
	m_pNoteLeadLagScrollView->horizontalScrollBar()->setValue(
		m_pPatternEditorHScrollBar->value()
	);

	// notekey ruler
	m_pNoteKeyOctaveScrollView->horizontalScrollBar()->setValue(
		m_pPatternEditorHScrollBar->value()
	);

	// Probability ruler
	m_pNoteProbabilityScrollView->horizontalScrollBar()->setValue(
		m_pPatternEditorHScrollBar->value()
	);
}

void PatternEditorPanel::on_patternEditorVScroll( int nValue )
{
	// INFOLOG( "[on_patternEditorVScroll] " + QString::number(nValue)  );
	m_pPatternEditorVScrollBar->setValue( nValue );
	resizeEvent( nullptr );
}

void PatternEditorPanel::on_patternEditorHScroll( int nValue )
{
	// INFOLOG( "[on_patternEditorHScroll] " + QString::number(nValue)  );
	m_pPatternEditorHScrollBar->setValue( nValue );
	resizeEvent( nullptr );
}

void PatternEditorPanel::changeGridResolution( int nIndex )
{
	const int nOldIndex = gridResolutionIndex();
	if ( nIndex == nOldIndex ) {
		// The combo box may show an entry not applied yet.
		m_pResolutionCombo->setCurrentIndex( nIndex );
		return;
	}
	HydrogenApp::get_instance()->pushUndoCommand(
		new SE_setGridResolutionAction(
			nOldIndex, nIndex,
			QString( "%1: %2" )
				.arg( HydrogenApp::get_instance()
						  ->getCommonStrings()
						  ->getSelectGridResolution() )
				.arg( m_pResolutionCombo->itemText( nIndex ) )
		),
		"PatternEditorPanel:gridResolution"
	);
}

void PatternEditorPanel::setGridResolutionIndex( int nSelected )
{
	switch ( nSelected ) {
		case 0:
			// 1/4
			m_nResolution = 4;
			m_bIsUsingTriplets = false;
			break;
		case 1:
			// 1/8
			m_nResolution = 8;
			m_bIsUsingTriplets = false;
			break;
		case 2:
			// 1/16
			m_nResolution = 16;
			m_bIsUsingTriplets = false;
			break;
		case 3:
			// 1/32
			m_nResolution = 32;
			m_bIsUsingTriplets = false;
			break;
		case 4:
			// 1/64
			m_nResolution = 64;
			m_bIsUsingTriplets = false;
			break;
		case 6:
			// 1/4T
			m_nResolution = 8;
			m_bIsUsingTriplets = true;
			break;
		case 7:
			// 1/8T
			m_nResolution = 16;
			m_bIsUsingTriplets = true;
			break;
		case 8:
			// 1/16T
			m_nResolution = 32;
			m_bIsUsingTriplets = true;
			break;
		case 9:
			// 1/32T
			m_nResolution = 64;
			m_bIsUsingTriplets = true;
			break;
		case 11:
			// off
			m_nResolution = 4 * H2Core::nTicksPerQuarter;
			m_bIsUsingTriplets = false;
			break;
		default:
			ERRORLOG(
				QString( "Invalid resolution selection [%1]" ).arg( nSelected )
			);
			return;
	}
	if ( m_pResolutionCombo->currentIndex() != nSelected ) {
		// Unlike a selection by the user, this does not emit activated().
		m_pResolutionCombo->setCurrentIndex( nSelected );
	}

	// The grid feeds the engine's realtime note quantization
	// (addRealtimeNote): the pair crosses as one command so the
	// authoritative engine never quantizes on a half-updated grid. The
	// dual-apply installs it on the mirror's preferences too.
	HydrogenApp::pEngine()->getCoreActionController()->setPatternEditorGrid(
		m_nResolution, m_bIsUsingTriplets );

	m_nCursorIncrement = ( m_bIsUsingTriplets ? 4 : 3 ) * 4 *
						 H2Core::nTicksPerQuarter / ( m_nResolution * 3 );
	setCursorColumn(
		m_nCursorIncrement * ( m_nCursorColumn / m_nCursorIncrement ), false
	);

	updateEditors( Editor::Update::Background );
}

void PatternEditorPanel::selectedPatternChangedEvent()
{
	updatePatternInfo();
	updateDB();
	updateEditors( Editor::Update::Background );

	resizeEvent( nullptr );	 // force an update of the scrollbars
}

void PatternEditorPanel::toggleEditMode()
{
	m_pEditButton->toggle();
}

void PatternEditorPanel::stepGridResolution( int nSteps )
{
	int nIndex = m_pResolutionCombo->currentIndex();
	const int nDirection = nSteps > 0 ? 1 : -1;
	for ( int nn = 0; nn < std::abs( nSteps ); ++nn ) {
		// Separators have no text.
		int nNext = nIndex + nDirection;
		while ( nNext >= 0 && nNext < m_pResolutionCombo->count() &&
				m_pResolutionCombo->itemText( nNext ).isEmpty() ) {
			nNext += nDirection;
		}
		if ( nNext < 0 || nNext >= m_pResolutionCombo->count() ) {
			break;
		}
		nIndex = nNext;
	}
	if ( nIndex == m_pResolutionCombo->currentIndex() ) {
		return;
	}
	changeGridResolution( nIndex );
}

void PatternEditorPanel::stepNoteProperty( int nSteps )
{
	// Changing the index emits currentIndexChanged(), which shows the
	// property.
	m_pPropertiesCombo->setCurrentIndex( std::clamp(
		m_pPropertiesCombo->currentIndex() + nSteps, 0,
		m_pPropertiesCombo->count() - 1
	) );
}

void PatternEditorPanel::setHearNewNotes( bool bHear )
{
	HydrogenApp::pPreferences()->setHearNewNotes( bHear );
	m_pHearNotesButton->setChecked( bHear );

	if ( bHear ) {
		( HydrogenApp::get_instance() )
			->showStatusBarMessage( tr( "Hear new notes = On" ) );
	}
	else {
		( HydrogenApp::get_instance() )
			->showStatusBarMessage( tr( "Hear new notes = Off" ) );
	}
}

void PatternEditorPanel::setQuantizeEvents( bool bQuantize )
{
	// The flag feeds the engine's realtime note quantization
	// (addRealtimeNote): the command crosses it to the authoritative
	// engine and the dual-apply installs it on the mirror's
	// preferences.
	HydrogenApp::pEngine()->getCoreActionController()->setQuantizeEvents(
		bQuantize );
	m_pQuantizeButton->setChecked( bQuantize );

	updateQuantization( nullptr );

	if ( bQuantize ) {
		( HydrogenApp::get_instance() )
			->showStatusBarMessage(
				tr( "Quantize incoming keyboard/midi events = On" )
			);
	}
	else {
		( HydrogenApp::get_instance() )
			->showStatusBarMessage(
				tr( "Quantize incoming keyboard/midi events = Off" )
			);
	}
}

static void syncScrollBarSize( QScrollBar* pDest, QScrollBar* pSrc )
{
	pDest->setMinimum( pSrc->minimum() );
	pDest->setMaximum( pSrc->maximum() );
	pDest->setSingleStep( pSrc->singleStep() );
	pDest->setPageStep( pSrc->pageStep() );
}

void PatternEditorPanel::resizeEvent( QResizeEvent* ev )
{
	UNUSED( ev );
	QScrollArea* pScrollArea = m_pEditorScrollView;

	syncScrollBarSize(
		m_pPatternEditorHScrollBar, pScrollArea->horizontalScrollBar()
	);
	syncScrollBarSize(
		m_pPatternEditorVScrollBar, pScrollArea->verticalScrollBar()
	);

	syncScrollBarSize(
		m_pRulerScrollView->horizontalScrollBar(),
		pScrollArea->horizontalScrollBar()
	);
	syncScrollBarSize(
		m_pNoteVelocityScrollView->horizontalScrollBar(),
		pScrollArea->horizontalScrollBar()
	);
	syncScrollBarSize(
		m_pNotePanScrollView->horizontalScrollBar(),
		pScrollArea->horizontalScrollBar()
	);
	syncScrollBarSize(
		m_pNoteLeadLagScrollView->horizontalScrollBar(),
		pScrollArea->horizontalScrollBar()
	);
	syncScrollBarSize(
		m_pNoteKeyOctaveScrollView->horizontalScrollBar(),
		pScrollArea->horizontalScrollBar()
	);
	syncScrollBarSize(
		m_pNoteProbabilityScrollView->horizontalScrollBar(),
		pScrollArea->horizontalScrollBar()
	);
}

/// richiamato dall'uso dello scroll del mouse
void PatternEditorPanel::contentsMoving( int dummy )
{
	UNUSED( dummy );
	// INFOLOG( "contentsMoving" );
	syncToExternalHorizontalScrollbar( 0 );
}

void PatternEditorPanel::selectedInstrumentChangedEvent()
{
	const int nInstrument =
		HydrogenApp::pEngine()->getSelectedInstrumentNumber();
	if ( nInstrument != -1 ) {
		m_nSelectedRowDB = nInstrument;
	}

	ensureCursorIsVisible();
	updateEditors( Editor::Update::Background );
	resizeEvent( nullptr );	 // force a scrollbar update
}

bool PatternEditorPanel::hasPatternEditorFocus() const
{
	return hasFocus() || m_pPatternEditorRuler->hasFocus() ||
		   m_pDrumPatternEditor->hasFocus() || m_pPianoRollEditor->hasFocus() ||
		   m_pNoteVelocityEditor->hasFocus() || m_pNotePanEditor->hasFocus() ||
		   m_pNoteLeadLagEditor->hasFocus() ||
		   m_pNoteKeyOctaveEditor->hasFocus() ||
		   m_pNoteProbabilityEditor->hasFocus() || m_pZoomInBtn->hasFocus() ||
		   m_pZoomOutBtn->hasFocus() ||
		   m_pPatternEditorHScrollBar->hasFocus() ||
		   m_pPatternEditorVScrollBar->hasFocus() ||
		   m_pPianoRollScrollView->hasFocus() ||
		   m_pResolutionCombo->hasFocus() ||
		   m_pLCDSpinBoxNumerator->hasFocus() ||
		   m_pLCDSpinBoxDenominator->hasFocus() ||
		   m_pPropertiesCombo->hasFocus() || m_pDrumkitLabel->hasFocus() ||
		   m_pTabBar->hasFocus() || m_pToolBar->hasFocus();
}

Editor::Input PatternEditorPanel::getInput() const
{
	return m_pEditButton->isChecked()
			   ? Editor::Input::Edit
			   : HydrogenApp::get_instance()->getMainToolBar()->getInput();
}

void PatternEditorPanel::setInstance( Editor::Instance instance )
{
	if ( m_instance != instance &&
		 ( instance == Editor::Instance::DrumPattern ||
		   instance == Editor::Instance::PianoRoll ) ) {
		m_instance = instance;
	}
	// Always update button state to ensure the proper one remains toggled.
	updateInstance();
}

PatternEditor* PatternEditorPanel::getVisibleEditor() const
{
	if ( m_instance == Editor::Instance::PianoRoll ) {
		return m_pPianoRollEditor;
	}
	return m_pDrumPatternEditor;
}

NotePropertiesRuler* PatternEditorPanel::getVisiblePropertiesRuler() const
{
	if ( m_pNoteVelocityEditor->isVisible() ) {
		return m_pNoteVelocityEditor;
	}
	else if ( m_pNotePanEditor->isVisible() ) {
		return m_pNotePanEditor;
	}
	else if ( m_pNoteLeadLagEditor->isVisible() ) {
		return m_pNoteLeadLagEditor;
	}
	else if ( m_pNoteKeyOctaveEditor->isVisible() ) {
		return m_pNoteKeyOctaveEditor;
	}
	else {
		return m_pNoteProbabilityEditor;
	}
}

void PatternEditorPanel::zoomIn()
{
	const float fOldGridWidth = m_pPatternEditorRuler->getGridWidth();

	if ( fOldGridWidth >= 24 ) {
		return;
	}

	m_pPatternEditorRuler->zoomIn();
	m_pDrumPatternEditor->zoomIn();
	m_pNoteVelocityEditor->zoomIn();
	m_pNoteLeadLagEditor->zoomIn();
	m_pNoteKeyOctaveEditor->zoomIn();
	m_pNoteProbabilityEditor->zoomIn();
	m_pNotePanEditor->zoomIn();
	m_pPianoRollEditor->zoomIn();

	auto pPref = HydrogenApp::pPreferences();
	pPref->setPatternEditorGridWidth( m_pPatternEditorRuler->getGridWidth() );
	pPref->setPatternEditorGridHeight( m_pDrumPatternEditor->getGridHeight() );

	getVisiblePropertiesRuler()->zoomLasso( fOldGridWidth );
	getVisibleEditor()->zoomLasso( fOldGridWidth );

	ensureCursorIsVisible();

	updateEditors( Editor::Update::Background );
	resizeEvent( nullptr );
}

void PatternEditorPanel::zoomOut()
{
	const float fOldGridWidth = m_pPatternEditorRuler->getGridWidth();

	m_pPatternEditorRuler->zoomOut();
	m_pDrumPatternEditor->zoomOut();
	m_pNoteVelocityEditor->zoomOut();
	m_pNoteLeadLagEditor->zoomOut();
	m_pNoteKeyOctaveEditor->zoomOut();
	m_pNoteProbabilityEditor->zoomOut();
	m_pNotePanEditor->zoomOut();
	m_pPianoRollEditor->zoomOut();

	auto pPref = HydrogenApp::pPreferences();
	pPref->setPatternEditorGridWidth( m_pPatternEditorRuler->getGridWidth() );
	pPref->setPatternEditorGridHeight( m_pDrumPatternEditor->getGridHeight() );

	getVisiblePropertiesRuler()->zoomLasso( fOldGridWidth );
	getVisibleEditor()->zoomLasso( fOldGridWidth );

	ensureCursorIsVisible();

	updateEditors( Editor::Update::Background );
	resizeEvent( nullptr );
}

void PatternEditorPanel::updateIcons()
{
	const auto pColorTheme =
		HydrogenApp::pPreferences()->getColorTheme();
	const QColor colorToolBarInactive = Skin::makeBackgroundColorInactive(
		Skin::toQColor( pColorTheme->m_patternEditor_selectedRowColor ).darker(
			PatternEditorPanel::nToolBarScaling
		)
	);
	QColor color;
	QString sIconPath( Skin::getSvgImagePath() );
	if ( HydrogenApp::pPreferences()->getInterfaceTheme()->m_iconColor ==
		 InterfaceTheme::IconColor::White ) {
		sIconPath.append( "/icons/white/" );
		color = Qt::white;
	}
	else {
		sIconPath.append( "/icons/black/" );
		color = Qt::black;
	}

	Skin::setToolButtonIcon(
		m_pEditButton, sIconPath + "edit.svg", colorToolBarInactive
	);
	Skin::setToolButtonIcon(
		m_pHearNotesButton, sIconPath + "speaker.svg", colorToolBarInactive
	);
	Skin::setToolButtonIcon(
		m_pQuantizeButton, sIconPath + "quantization.svg", colorToolBarInactive
	);
	Skin::setToolButtonIcon(
		m_pDrumPatternButton, sIconPath + "drum.svg", colorToolBarInactive
	);
	Skin::setToolButtonIcon(
		m_pPianoRollButton, sIconPath + "piano.svg", colorToolBarInactive
	);

	m_pPatternSizeSeparatorLabel->setStyleSheet( QString( "\
ClickableLabel {\
    color: %1;\
    font-size: 17px;\
}" )
													 .arg( color.name() ) );
}

void PatternEditorPanel::updateInstance()
{
	if ( m_instance == Editor::Instance::DrumPattern ) {
		m_pDrumPatternButton->setChecked( true );
		m_pPianoRollButton->setChecked( false );

		m_pPianoRollScrollView->hide();
		m_pEditorScrollView->show();

		m_pEditorScrollView->setFocus();
		m_pPatternEditorRuler->setFocusProxy( m_pEditorScrollView );
		m_pSidebar->setFocusProxy( m_pEditorScrollView );
		m_pSidebar->dimRows( false );

		m_pDrumPatternEditor->updateEditor( Editor::Update::Background );
	}
	else if ( m_instance == Editor::Instance::PianoRoll ) {
		m_pDrumPatternButton->setChecked( false );
		m_pPianoRollButton->setChecked( true );

		m_pPianoRollScrollView->show();
		m_pPianoRollScrollView->verticalScrollBar()->setValue( 250 );
		m_pEditorScrollView->hide();

		m_pPianoRollScrollView->setFocus();
		m_pPatternEditorRuler->setFocusProxy( m_pPianoRollScrollView );
		m_pSidebar->setFocusProxy( m_pPianoRollScrollView );
		m_pSidebar->dimRows( true );

		m_pPianoRollEditor->updateEditor( Editor::Update::Background );
	}
	else {
		ERRORLOG( QString( "Unhandled instance [%1]" )
					  .arg( Editor::instanceToQString( m_instance ) ) );
	}

	ensureCursorIsVisible();

	getVisiblePropertiesRuler()->syncLasso();

	// force a re-sync of extern scrollbars
	resizeEvent( nullptr );
}

void PatternEditorPanel::updatePatternInfo()
{
	Hydrogen* pHydrogen = HydrogenApp::pHydrogen();
	const auto pSong = pHydrogen->getSong();
	m_hoveredNotes.clear();

	m_pPattern = nullptr;
	if ( pSong != nullptr ) {
		m_nPatternNumber = pHydrogen->getSelectedPatternNumber();
		const auto pPatternList = pSong->getPatternList();
		if ( m_nPatternNumber != -1 &&
			 m_nPatternNumber < pPatternList->size() ) {
			m_pPattern = pPatternList->get( m_nPatternNumber );
		}
	}

	auto labelFromName = [&]( std::shared_ptr<Pattern> pPattern ) {
		QString sText( pPattern->getName() );
		if ( pPattern->getIsModified() ) {
			sText.append( "*" );
		}
		return sText;
	};

	if ( m_pPattern == nullptr ) {
		this->setWindowTitle( tr( "Pattern editor - No pattern selected" ) );

		for ( int ii = m_pTabBar->count(); ii >= 0; --ii ) {
			m_pTabBar->removeTab( ii );
		}
		m_tabPatternMap.clear();

		m_pTabBar->addTab( tr( "No pattern selected" ) );
		m_pTabBar->setTabEnabled( 0, false );

		m_pLCDSpinBoxDenominator->setIsActive( false );
		m_pLCDSpinBoxNumerator->setIsActive( false );

		return;
	}
	else {
		m_pLCDSpinBoxDenominator->setIsActive( true );
		m_pLCDSpinBoxNumerator->setIsActive( true );
	}

	if ( !m_bPatternSelectedViaTab ) {
		// Reset the tab bar
		for ( int ii = m_pTabBar->count(); ii >= 0; --ii ) {
			m_pTabBar->removeTab( ii );
		}
		m_tabPatternMap.clear();

		updatePatternsToShow();

		// Update pattern tabs
		m_pTabBar->addTab( labelFromName( m_pPattern ) );
		m_tabPatternMap[0] = pSong->getPatternList()->index( m_pPattern );

		auto patterns = getPatternsToShow();
		int nnCount = 1;
		const bool bTabsEnabled =
			!( pHydrogen->isPatternEditorLocked() &&
			   pHydrogen->getAudioEngine()->getState() ==
				   AudioEngine::State::Playing &&
			   pHydrogen->getMode() == Song::Mode::Song );
		for ( const auto& ppPattern : patterns ) {
			if ( ppPattern != nullptr && ppPattern != m_pPattern ) {
				m_tabPatternMap[nnCount] =
					pSong->getPatternList()->index( ppPattern );
				m_pTabBar->addTab( labelFromName( ppPattern ) );
				m_pTabBar->setTabEnabled( nnCount, bTabsEnabled );
				++nnCount;
			}
		}
	}
	else {
		// But not if triggered via the tab bar. Then, we just switch the
		// selected tab.
		int nTabIndex = -1;
		const auto pPatternList = pSong->getPatternList();
		const int nPatternIndex = pPatternList->index( m_pPattern );
		for ( const auto& [nnTab, nnPattern] : m_tabPatternMap ) {
			// We also need to assure the pattern name is still valid, since it
			// might have changed in a previous action.
			const auto ppPattern = pPatternList->get( nnPattern );
			if ( ppPattern != nullptr &&
				 ppPattern->getName() != m_pTabBar->tabText( nnTab ) ) {
				m_pTabBar->setTabText( nnTab, labelFromName( ppPattern ) );
			}

			if ( nnPattern == nPatternIndex ) {
				nTabIndex = nnTab;
			}
		}

		if ( nTabIndex != -1 ) {
			m_pTabBar->setCurrentIndex( nTabIndex );
		}
		else {
			ERRORLOG( "Unable to find pattern" );
		}

		m_bPatternSelectedViaTab = false;
	}

	// update pattern size LCD
	const double fNewDenominator =
		static_cast<double>( m_pPattern->getDenominator() );
	if ( fNewDenominator != m_pLCDSpinBoxDenominator->value() &&
		 !m_pLCDSpinBoxNumerator->hasFocus() ) {
		m_pLCDSpinBoxDenominator->setValue(
			fNewDenominator, Event::Trigger::Suppress
		);
	}

	const double fNewNumerator = static_cast<double>( m_pPattern->numerator() );
	if ( fNewNumerator != m_pLCDSpinBoxNumerator->value() &&
		 !m_pLCDSpinBoxNumerator->hasFocus() ) {
		m_pLCDSpinBoxNumerator->setValue(
			fNewNumerator, Event::Trigger::Suppress
		);
	}
	if ( m_pPatternEditorRuler != nullptr ) {
		m_pPatternEditorRuler->updateRulerWidth();
	}
}

void PatternEditorPanel::updatePatternsToShow()
{
	Hydrogen* pHydrogen = HydrogenApp::pHydrogen();
	auto pAudioEngine = pHydrogen->getAudioEngine();

	m_patternsToShow.clear();

	// When using song mode without the pattern editor being locked
	// only the current pattern will be shown. In every other case the
	// remaining playing patterns not selected by the user are added
	// as well.
	if ( !( pHydrogen->getMode() == Song::Mode::Song &&
			!pHydrogen->isPatternEditorLocked() ) ) {
		pAudioEngine->lock( RIGHT_HERE );
		if ( pAudioEngine->getPlayingPatterns()->size() > 0 ) {
			std::set<std::shared_ptr<Pattern> > patternSet;

			std::vector<std::shared_ptr<PatternList> > patternLists;
			patternLists.push_back( pAudioEngine->getPlayingPatterns() );
			if ( pHydrogen->getPatternMode() == Song::PatternMode::Stacked ) {
				patternLists.push_back( pAudioEngine->getNextPatterns() );
			}

			for ( const auto& pPatternList : patternLists ) {
				for ( int i = 0; i < pPatternList->size(); i++ ) {
					auto ppPattern = pPatternList->get( i );
					if ( ppPattern != m_pPattern ) {
						patternSet.insert( ppPattern );
					}
				}
			}
			for ( const auto& ppPattern : patternSet ) {
				m_patternsToShow.push_back( ppPattern );
			}
		}
		pAudioEngine->unlock();
	}
	else if ( m_pPattern != nullptr &&
			  pHydrogen->getMode() == Song::Mode::Song &&
			  m_pPattern->getVirtualPatterns()->size() > 0 ) {
		// A virtual pattern was selected in song mode without the pattern
		// editor being locked. Virtual patterns in selected pattern mode are
		// handled using the playing pattern above.
		for ( const auto ppVirtualPattern : *m_pPattern ) {
			m_patternsToShow.push_back( ppVirtualPattern );
		}
	}

	if ( m_pPattern != nullptr ) {
		m_patternsToShow.push_back( m_pPattern );
	}
}

void PatternEditorPanel::updateEditors( Editor::Update update )
{
	// Changes of pattern may leave the cursor out of bounds.
	setCursorColumn( getCursorColumn(), false );

	m_pPatternEditorRuler->updateEditor( true );
	m_pNoteVelocityEditor->updateEditor( update );
	m_pNotePanEditor->updateEditor( update );
	m_pNoteLeadLagEditor->updateEditor( update );
	m_pNoteKeyOctaveEditor->updateEditor( update );
	m_pNoteProbabilityEditor->updateEditor( update );
	m_pPianoRollEditor->updateEditor( update );
	m_pDrumPatternEditor->updateEditor( update );
	m_pSidebar->updateEditor();
	updateTypeLabelVisibility();
}

void PatternEditorPanel::patternChangedEvent()
{
	updatePatternInfo();
	updateEditors( Editor::Update::Background );
	resizeEvent( nullptr );
}

void PatternEditorPanel::patternIsModifiedEvent() {
	updatePatternInfo();
}

void PatternEditorPanel::playingPatternsChangedEvent()
{
	if ( PatternEditorPanel::isUsingAdditionalPatterns( m_pPattern ) ) {
		updatePatternInfo();
		updateEditors( Editor::Update::Content );
	}
}

void PatternEditorPanel::songModeActivationEvent()
{
	updatePatternInfo();
	updateDB();
	updateStyleSheet();
	updateEditors( Editor::Update::Content );

	resizeEvent( nullptr );
}

void PatternEditorPanel::stackedModeActivationEvent( int )
{
	updatePatternInfo();
	updateDB();
	updateEditors( Editor::Update::Content );

	resizeEvent( nullptr );
}

void PatternEditorPanel::songSizeChangedEvent()
{
	if ( PatternEditorPanel::isUsingAdditionalPatterns( m_pPattern ) ) {
		updateEditors( Editor::Update::Content );
	}
}

void PatternEditorPanel::patternEditorLockedEvent()
{
	updatePatternInfo();
	updateDB();
	updateEditors( Editor::Update::Content );
}

void PatternEditorPanel::stateChangedEvent(
	const H2Core::AudioEngine::State& state
)
{
	auto pHydrogen = HydrogenApp::pHydrogen();
	const bool bLocked = pHydrogen->isPatternEditorLocked();
	if ( bLocked ) {
		const bool bEnable =
			!( bLocked &&
			   pHydrogen->getAudioEngine()->getState() ==
				   AudioEngine::State::Playing &&
			   pHydrogen->getMode() == Song::Mode::Song );
		for ( int ii = 0; ii < m_pTabBar->count(); ++ii ) {
			m_pTabBar->setTabEnabled( ii, bEnable );
		}
	}
}

void PatternEditorPanel::relocationEvent()
{
	if ( HydrogenApp::pEngine()->isPatternEditorLocked() ) {
		updatePatternInfo();
		updateDB();
		updateEditors( Editor::Update::Content );
	}
}

void PatternEditorPanel::instrumentLayerChangedEvent( int )
{
	// The missing sample icons may have to be updated.
	m_pSidebar->updateEditor();
}

void PatternEditorPanel::instrumentMuteSoloChangedEvent( int )
{
	updateDB();
	updateEditors( Editor::Update::Content );
}

void PatternEditorPanel::patternSizeChanged( double fValue )
{
	if ( m_pPattern == nullptr ) {
		return;
	}

	double fNewNumerator = m_pLCDSpinBoxNumerator->value();
	double fNewDenominator = m_pLCDSpinBoxDenominator->value();

	/* Note: user can input a non integer numerator and this feature
	   is very powerful because it allows to set really any possible
	   pattern size (in ticks) using ANY arbitrary denominator.
	   e.g. pattern size of 38 ticks will result from both inputs 1/5
	   (quintuplet) and 0.79/4 of a whole note, since both are rounded
	   and BOTH are UNSUPPORTED, but the first notation looks more
	   meaningful */

	int nNewLength = std::round(
		static_cast<double>( 4 * H2Core::nTicksPerQuarter ) / fNewDenominator *
		fNewNumerator
	);

	if ( nNewLength == m_pPattern->getLength() ) {
		return;
	}

	auto pAction = new SE_patternSizeChangedAction(
		nNewLength, m_pPattern->getLength(), fNewDenominator,
		m_pPattern->getDenominator(), m_nPatternNumber
	);
	pAction->setText( tr( "Change pattern size to %1/%2" )
						  .arg( fNewNumerator )
						  .arg( fNewDenominator ) );
	// Successive changes, by hand and by the actions alike, are merged into
	// one undo step.
	HydrogenApp::get_instance()->pushUndoCommand(
		pAction, "PatternEditorPanel:patternSize"
	);
}

void PatternEditorPanel::stepPatternSizeNumerator( int nSteps )
{
	// The change reaches patternSizeChanged() via valueChanged(), like one
	// made in the spin box.
	m_pLCDSpinBoxNumerator->stepValue( nSteps );
}

void PatternEditorPanel::stepPatternSizeDenominator( int nSteps )
{
	m_pLCDSpinBoxDenominator->stepValue( nSteps );
}

void PatternEditorPanel::selectInstrument( int nInstrument )
{
	const auto pSong = HydrogenApp::pHydrogen()->getSong();
	if ( pSong == nullptr || pSong->getDrumkit() == nullptr ||
		 pSong->getDrumkit()->getInstruments()->size() == 0 ) {
		return;
	}
	// The instruments of the kit are the first rows, in the same order.
	setSelectedRowDB( std::clamp(
		nInstrument, 0, pSong->getDrumkit()->getInstruments()->size() - 1
	) );
}

void PatternEditorPanel::patternSizeChangedAction(
	int nLength,
	double fDenominator,
	int nSelectedPatternNumber
)
{
	// The engine edit (lock, length/denominator, song-size refresh,
	// PatternChanged event) is owned by CoreActionController (ADR 0027).
	if ( ! HydrogenApp::pEngine()->getCoreActionController()->setPatternSize(
			 nLength, static_cast<int>( fDenominator ),
			 nSelectedPatternNumber ) ) {
		return;
	}

	// GUI-local view state: ensure the cursor stays within the accessible
	// region of the current pattern (not part of the engine edit).
	auto pSong = HydrogenApp::pHydrogen()->getSong();
	std::shared_ptr<H2Core::Pattern> pEdited = nullptr;
	if ( pSong != nullptr && nSelectedPatternNumber >= 0 &&
		 nSelectedPatternNumber < pSong->getPatternList()->size() ) {
		pEdited = pSong->getPatternList()->get( nSelectedPatternNumber );
	}

	if ( pEdited != nullptr && sameObject( pEdited, m_pPattern ) &&
		 m_nCursorColumn >= nLength ) {
		int nNewColumn =
			std::floor( m_pPattern->getLength() / m_nCursorIncrement ) *
			m_nCursorIncrement;
		if ( m_pPattern->getLength() % m_nCursorIncrement == 0 ) {
			nNewColumn -= m_nCursorIncrement;
		}
		setCursorColumn( nNewColumn );
	}
}

void PatternEditorPanel::addInstrument(
	const QString& sDrumkitPath,
	const QString& sInstrumentName,
	int nTargetRow
)
{
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr || pSong->getDrumkit() == nullptr ) {
		return;
	}

	auto pInstrumentList = pSong->getDrumkit()->getInstruments();
	auto pHydrogenApp = HydrogenApp::get_instance();
	const auto pCommonStrings = pHydrogenApp->getCommonStrings();

	const auto pNewDrumkit =
		pHydrogen->getSoundLibraryDatabase()->getDrumkit(
			sDrumkitPath
		);
	if ( pNewDrumkit == nullptr ) {
		ERRORLOG( QString( "Unable to retrieve kit [%1] for instrument [%2]" )
					  .arg( sDrumkitPath )
					  .arg( sInstrumentName ) );
		QMessageBox::critical(
			this, "Hydrogen", pCommonStrings->getInstrumentLoadError()
		);
		return;
	}
	const auto pTargetInstrument =
		pNewDrumkit->getInstruments()->find( sInstrumentName );
	if ( pTargetInstrument == nullptr ) {
		ERRORLOG( QString( "Unable to retrieve instrument [%1] from kit [%2]" )
					  .arg( sInstrumentName )
					  .arg( sDrumkitPath ) );
		QMessageBox::critical(
			this, "Hydrogen", pCommonStrings->getInstrumentLoadError()
		);
		return;
	}

	// Appending in this action is done by setting the target row to -1.
	const int nTargetRowSE =
		nTargetRow == ( pInstrumentList->size() - 1 ) ? -1 : nTargetRow;

	// We do not wait for the DB to be updated asynchronously but do so right
	// away. This ensures we select the right row when appending an instrument.
	long nEventId = HydrogenApp::pEventQueue()->createEventId();

	// We provide a copy of the instrument in order to not leak any changes
	// into the original kit.
	pHydrogenApp->pushUndoCommand(
		new SE_addInstrumentAction(
			std::make_shared<Instrument>( pTargetInstrument ), nTargetRowSE,
			SE_addInstrumentAction::Type::DropInstrument, nEventId
		),
		"PatternEditorPanel::AddInstrumentAction"
	);
	// Ensure we do not act on the queued event ourselves.
	blacklistEventId( nEventId );

	pHydrogenApp->showStatusBarMessage(
		QString( "%1 [%2]" )
			.arg( pCommonStrings->getActionDropInstrument() )
			.arg( pTargetInstrument->getName() )
	);

	drumkitLoadedEvent();

	if ( nTargetRowSE == -1 ) {
		setSelectedRowDB( m_db.size() - 1 );
	}
	else {
		setSelectedRowDB( nTargetRow );
	}
}

void PatternEditorPanel::dragEnterEvent( QDragEnterEvent* event )
{
	m_pSidebar->dragEnterEvent( event );
}

void PatternEditorPanel::dropEvent( QDropEvent* event )
{
	m_pSidebar->dropEvent( event );
}

void PatternEditorPanel::updatePreferencesEvent( int nValue )
{
	if ( nValue == 1 ) {
		// new preferences loaded within the core
		const auto pPref = HydrogenApp::pPreferences();
		const auto fGridWidth = pPref->getPatternEditorGridWidth();
		if ( m_pDrumPatternEditor->getGridWidth() != fGridWidth ) {
			m_pDrumPatternEditor->setGridWidth( fGridWidth );
			m_pPianoRollEditor->setGridWidth( fGridWidth );
			m_pNoteVelocityEditor->setGridWidth( fGridWidth );
			m_pNoteLeadLagEditor->setGridWidth( fGridWidth );
			m_pNoteKeyOctaveEditor->setGridWidth( fGridWidth );
			m_pNoteProbabilityEditor->setGridWidth( fGridWidth );
			m_pNotePanEditor->setGridWidth( fGridWidth );
			m_pPatternEditorRuler->setGridWidth( fGridWidth );

			updateEditors( Editor::Update::Background );
		}

		m_pHearNotesButton->setChecked( pPref->getHearNewNotes() );
		m_pQuantizeButton->setChecked( pPref->getQuantizeEvents() );
		updateTypeLabelVisibility();
		updateResolutionCombo();
	}
}

void PatternEditorPanel::updateSongEvent( int nValue )
{
	// A new song got loaded
	if ( nValue == 0 ) {
		// Performs an editor update with updateEditor() (and no argument).
		updateDrumkitLabel();
		updatePatternInfo();
		updateDB();
		updateStyleSheet();
		updateEditors( Editor::Update::Background );
		m_pPatternEditorRuler->updatePosition();
		m_pSidebar->updateRows();
		resizeEvent( nullptr );
	}
}

void PatternEditorPanel::propertiesComboChanged( int nSelected )
{
	if ( nSelected == 0 ) {	 // Velocity
		m_pNotePanScrollView->hide();
		m_pNoteLeadLagScrollView->hide();
		m_pNoteKeyOctaveScrollView->hide();
		m_pNoteVelocityScrollView->show();
		m_pNoteProbabilityScrollView->hide();

		m_pNoteVelocityEditor->updateEditor( Editor::Update::Background );
	}
	else if ( nSelected == 1 ) {  // Pan
		m_pNoteVelocityScrollView->hide();
		m_pNoteLeadLagScrollView->hide();
		m_pNoteKeyOctaveScrollView->hide();
		m_pNotePanScrollView->show();
		m_pNoteProbabilityScrollView->hide();

		m_pNotePanEditor->updateEditor( Editor::Update::Background );
	}
	else if ( nSelected == 2 ) {  // Lead and Lag
		m_pNoteVelocityScrollView->hide();
		m_pNotePanScrollView->hide();
		m_pNoteKeyOctaveScrollView->hide();
		m_pNoteLeadLagScrollView->show();
		m_pNoteProbabilityScrollView->hide();

		m_pNoteLeadLagEditor->updateEditor( Editor::Update::Background );
	}
	else if ( nSelected == 3 ) {  // KeyOctave
		m_pNoteVelocityScrollView->hide();
		m_pNotePanScrollView->hide();
		m_pNoteLeadLagScrollView->hide();
		m_pNoteKeyOctaveScrollView->show();
		m_pNoteProbabilityScrollView->hide();

		m_pNoteKeyOctaveEditor->updateEditor( Editor::Update::Background );
	}
	else if ( nSelected == 4 ) {  // Probability
		m_pNotePanScrollView->hide();
		m_pNoteLeadLagScrollView->hide();
		m_pNoteKeyOctaveScrollView->hide();
		m_pNoteVelocityScrollView->hide();
		m_pNoteProbabilityScrollView->show();

		m_pNoteProbabilityEditor->updateEditor( Editor::Update::Background );
	}
	/*
	else if ( nSelected == 5 ) {		// Cutoff
	}
	else if ( nSelected == 6 ) {		// Resonance
	}
	*/
	else {
		ERRORLOG( QString( "unhandled value : %1" ).arg( nSelected ) );
	}
}

int PatternEditorPanel::getCursorColumn() const
{
	return m_nCursorColumn;
}

int PatternEditorPanel::getCursorIncrement() const
{
	return m_nCursorIncrement;
}

void PatternEditorPanel::ensureCursorIsVisible()
{
	if ( m_instance == Editor::Instance::DrumPattern ) {
		const auto pos = m_pDrumPatternEditor->gridPointToPoint(
			m_pDrumPatternEditor->getCursorPosition()
		);
		m_pEditorScrollView->ensureVisible( pos.x(), pos.y() );
	}
	else {
		const auto pos = m_pPianoRollEditor->gridPointToPoint(
			m_pPianoRollEditor->getCursorPosition()
		);
		m_pPianoRollScrollView->ensureVisible( pos.x(), pos.y() );
	}
}

void PatternEditorPanel::setCursorColumn(
	int nCursorColumn,
	bool bUpdateEditors
)
{
	if ( nCursorColumn < 0 ) {
		nCursorColumn = 0;
	}
	else if ( m_pPattern != nullptr && nCursorColumn >= m_pPattern->getLength() ) {
		return;
	}

	if ( nCursorColumn == m_nCursorColumn ) {
		return;
	}

	m_nCursorColumn = nCursorColumn;

	if ( bUpdateEditors &&
		 !HydrogenApp::get_instance()->hideKeyboardCursor() ) {
		ensureCursorIsVisible();
		m_pSidebar->updateEditor();
		m_pPatternEditorRuler->updateEditor( true );
		getVisibleEditor()->updateEditor( Editor::Update::Transient );
		getVisiblePropertiesRuler()->updateEditor( Editor::Update::Transient );
	}
}

// Ensure updateModifiers() was called on the provided event first.
void PatternEditorPanel::moveCursorLeft( QKeyEvent* pEvent, Editor::Step step )
{
	int nStep;
	switch ( step ) {
		case Editor::Step::None:
			nStep = 0;
			break;
		case Editor::Step::Character:
		case Editor::Step::Tiny:
			nStep = 1;
			break;
		case Editor::Step::Word:
			nStep = Editor::nWordSize;
			break;
		case Editor::Step::Page:
			nStep = Editor::nPageSize;
			break;
		case Editor::Step::Document:
			setCursorColumn( 0 );
			return;
	}

	int nNewColumn;
	if ( !m_bQuantized ) {
		nNewColumn = m_nCursorColumn - nStep;
	}
	else {
		if ( m_nCursorColumn % m_nCursorIncrement == 0 ) {
			nNewColumn = m_nCursorColumn - m_nCursorIncrement * nStep;
		}
		else {
			nNewColumn = m_nCursorColumn -
						 m_nCursorColumn % m_nCursorIncrement -
						 m_nCursorIncrement * std::max( nStep - 1, 0 );
		}
	}

	setCursorColumn( std::max( nNewColumn, 0 ) );
}

// Ensure updateModifiers() was called on the provided event first.
void PatternEditorPanel::moveCursorRight( QKeyEvent* pEvent, Editor::Step step )
{
	if ( m_pPattern == nullptr ) {
		return;
	}

	int nStep;
	switch ( step ) {
		case Editor::Step::None:
			nStep = 0;
			break;
		case Editor::Step::Character:
		case Editor::Step::Tiny:
			nStep = 1;
			break;
		case Editor::Step::Word:
			nStep = Editor::nWordSize;
			break;
		case Editor::Step::Page:
			nStep = Editor::nPageSize;
			break;
		case Editor::Step::Document:
			setCursorColumn(
				std::floor( m_pPattern->getLength() / m_nCursorIncrement ) *
					m_nCursorIncrement -
				m_nCursorIncrement
			);
			return;
	}

	int nNewColumn;
	// By pressing the Alt button the user can bypass quantization.
	if ( !m_bQuantized ) {
		nNewColumn = m_nCursorColumn + nStep;
	}
	else {
		if ( m_nCursorColumn % m_nCursorIncrement == 0 ) {
			nNewColumn = m_nCursorColumn + m_nCursorIncrement * nStep;
		}
		else {
			nNewColumn = m_nCursorColumn + m_nCursorIncrement -
						 m_nCursorColumn % m_nCursorIncrement +
						 m_nCursorIncrement * std::max( nStep - 1, 0 );
		}

		// If a jump would be positioned beyond the end of the pattern, we move
		// to the last possible position instead.
		if ( nNewColumn >= m_pPattern->getLength() ) {
			nNewColumn =
				std::floor( m_pPattern->getLength() / m_nCursorIncrement ) *
				m_nCursorIncrement;
			if ( m_pPattern->getLength() % m_nCursorIncrement == 0 ) {
				nNewColumn -= m_nCursorIncrement;
			}
		}
	}

	setCursorColumn( nNewColumn );
}

void PatternEditorPanel::onPreferencesChanged(
	const H2Core::Preferences::Changes& changes
)
{
	const auto pPref = HydrogenApp::pPreferences();

	if ( changes & H2Core::Preferences::Changes::Font ) {
		// It's sufficient to check the properties of just one label
		// because they will always carry the same.
		QFont boldFont(
			pPref->getFontTheme()->m_sApplicationFontFamily,
			getPointSize( pPref->getFontTheme()->m_fontSize )
		);
		boldFont.setBold( true );
		m_pDrumkitLabel->setFont( boldFont );
		m_pTabBar->setFont( boldFont );

		m_pPianoRollEditor->updateFont();
		m_pNoteKeyOctaveEditor->updateFont();
		m_pSidebar->updateFont();
		updateEditors( Editor::Update::Background );
	}

	if ( changes & ( H2Core::Preferences::Changes::Colors ) ) {
		m_pSidebar->updateColors();
		updateStyleSheet();
		updateEditors( Editor::Update::Background );
	}
	else if ( changes & H2Core::Preferences::Changes::AppearanceTab ) {
		updateEditors( Editor::Update::Content );
		updateIcons();
	}
}

void PatternEditorPanel::updateStyleSheet()
{
	const auto pColorTheme =
		HydrogenApp::pPreferences()->getColorTheme();

	const QColor colorDrumkit =
		Skin::toQColor( pColorTheme->m_patternEditor_instrumentAlternateRowColor ).darker( 120 );
	const QColor colorDrumkitText =
		Skin::toQColor( pColorTheme->m_patternEditor_instrumentRowTextColor );
	const QColor colorPatternLabel =
		Skin::toQColor( pColorTheme->m_patternEditor_alternateRowColor ).darker( 120 );
	const QColor colorToolBar =
		Skin::toQColor( pColorTheme->m_patternEditor_selectedRowColor ).darker(
			PatternEditorPanel::nToolBarScaling
		);
	const QColor colorPatternText = Skin::toQColor( pColorTheme->m_patternEditor_textColor );

	QColor backgroundInactiveColor;
	if ( HydrogenApp::pEngine()->getMode() == Song::Mode::Pattern ) {
		backgroundInactiveColor =
			Skin::toQColor( pColorTheme->m_windowColor ).lighter( Skin::nEditorActiveScaling );
	}
	else {
		backgroundInactiveColor = Skin::toQColor( pColorTheme->m_windowColor );
	}

	setStyleSheet( QString( "\
#MainPanel, #EditorScrollView, #RulerScrollView, #PianoRollScrollView, \
#SidebarScrollView, #NoteVelocityScrollView, #NotePanScrollView, \
#NoteLeadLagScrollView, #NoteNoteKeyScrollView, #NoteProbabilityScrollView {\
     background-color: %1;\
}" )
					   .arg( backgroundInactiveColor.name() ) );

	Skin::setToolBarStyle( m_pToolBar, colorToolBar, true );

	m_pTabBar->setStyleSheet( QString( "\
QWidget#patternEditorTabBar {\
     background-color: %1; \
     color: %2; \
     font-weight: bold; \
}" )
								  .arg( colorPatternLabel.name() )
								  .arg( colorPatternText.name() ) );

	m_pDrumkitLabel->setStyleSheet( QString( "\
QLabel {\
     background-color: %1; \
     color: %2; \
     border: 1px solid #000;\
}" )
										.arg( colorDrumkit.name() )
										.arg( colorDrumkitText.name() ) );

	m_pPianoRollEditor->updateStyleSheet();
	m_pNoteKeyOctaveEditor->updateColors();
	m_pSidebar->updateStyleSheet();
}

void PatternEditorPanel::switchPatternSizeFocus()
{
	if ( !m_pLCDSpinBoxDenominator->hasFocus() ) {
		m_pLCDSpinBoxDenominator->setFocus();
	}
	else {
		m_pLCDSpinBoxNumerator->setFocus();
	}
}

NotePropertiesRuler::Property PatternEditorPanel::getSelectedNoteProperty(
) const
{
	NotePropertiesRuler::Property property;

	switch ( m_pPropertiesCombo->currentIndex() ) {
		case 0:
			property = NotePropertiesRuler::Property::Velocity;
			break;
		case 1:
			property = NotePropertiesRuler::Property::Pan;
			break;
		case 2:
			property = NotePropertiesRuler::Property::LeadLag;
			break;
		case 3:
			property = NotePropertiesRuler::Property::KeyOctave;
			break;
		case 4:
			property = NotePropertiesRuler::Property::Probability;
			break;
		default:
			ERRORLOG( QString( "Unsupported m_pPropertiesCombo index [%1]" )
						  .arg( m_pPropertiesCombo->currentIndex() ) );
	}

	return property;
}

const DrumPatternRow PatternEditorPanel::getRowDB( int nRow ) const
{
	if ( nRow < 0 || nRow >= m_db.size() ) {
		return DrumPatternRow();
	}
	else {
		return m_db.at( nRow );
	}
}

void PatternEditorPanel::setSelectedRowDB( int nNewRow )
{
	if ( nNewRow == m_nSelectedRowDB ) {
		return;
	}

	if ( nNewRow < 0 || nNewRow >= m_db.size() ) {
		ERRORLOG( QString( "Provided row [%1] is out of DB bound [0,%2]" )
					  .arg( nNewRow )
					  .arg( m_db.size() ) );
		return;
	}

	m_nSelectedRowDB = nNewRow;

	auto pHydrogen = HydrogenApp::pHydrogen();
	const auto pSong = pHydrogen->getSong();
	if ( pSong != nullptr && pSong->getDrumkit() != nullptr &&
		 nNewRow < pSong->getDrumkit()->getInstruments()->size() ) {
		// Within the kit, rows/ids are unique. Routed through pEngine() so the
		// change also reaches the authoritative engine (MIDI-to-selected
		// routing runs there, ADR 0018).
		HydrogenApp::pEngine()->setSelectedInstrumentNumber(
			nNewRow, Event::Trigger::Default
		);
	}
	else {
		// For all other lines the cached instrument number does not change. But
		// we still want to handle the update using the same event.
		HydrogenApp::pEngine()->setSelectedInstrumentNumber(
			-1, Event::Trigger::Force );
	}
}

int PatternEditorPanel::getRowIndexDB( const DrumPatternRow& row )
{
	for ( int ii = 0; ii <= m_db.size(); ++ii ) {
		if ( m_db[ii].id == row.id && m_db[ii].sType == row.sType &&
			 m_db[ii].bAlternate == row.bAlternate &&
			 m_db[ii].bMappedToDrumkit == row.bMappedToDrumkit &&
			 m_db[ii].bPlaysBackAudio == row.bPlaysBackAudio ) {
			return ii;
		}
	}

	ERRORLOG(
		QString( "Row [%1] could not be found in DB" ).arg( row.toQString() )
	);
	printDB();

	return 0;
}

int PatternEditorPanel::getRowNumberDB() const
{
	return m_db.size();
}

int PatternEditorPanel::findRowDB( std::shared_ptr<Note> pNote, bool bSilent )
	const
{
	if ( pNote != nullptr ) {
		for ( int ii = 0; ii < m_db.size(); ++ii ) {
			if ( m_db[ii].contains( pNote ) ) {
				return ii;
			}
		}

		if ( !bSilent ) {
			ERRORLOG( QString( "Note [%1] is not contained in DB" )
						  .arg( pNote->toQString() ) );
			printDB();
		}
	}

	return -1;
}

void PatternEditorPanel::updateDB()
{
	m_db.clear();

	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr || pSong->getDrumkit() == nullptr ) {
		ERRORLOG( "song not ready yet" );
		return;
	}

	const auto pInstrumentList = pSong->getDrumkit()->getInstruments();

	int nnRow = 0;

	std::set<Instrument::Id> kitIds;
	bool bInstrumentWithoutType = false;
	// First we add all instruments of the current drumkit in the order author
	// of the kit intended.
	for ( const auto& ppInstrument : *pInstrumentList ) {
		if ( ppInstrument != nullptr ) {
			const bool bNoPlayback =
				!ppInstrument->hasSamples() || ppInstrument->isMuted() ||
				( pInstrumentList->isAnyInstrumentSoloed() &&
				  !ppInstrument->isSoloed() );

			if ( ppInstrument->getType().isEmpty() ) {
				bInstrumentWithoutType = true;
			}

			m_db.push_back( DrumPatternRow(
				ppInstrument->getId(), ppInstrument->getType(), nnRow % 2 != 0,
				true, !bNoPlayback
			) );
			kitIds.insert( ppInstrument->getId() );
			++nnRow;
		}
	}

	// Next we add rows for all notes in the selected pattern not covered by any
	// of the instruments above.
	const auto kitTypes = pSong->getDrumkit()->getAllTypes();
	QStringList additionalTypes;
	// Use a map for automated sorting of the types by instrument id (key).
	std::multimap<Instrument::Id, Instrument::Type> additionalTypesMap;
	std::vector<Instrument::Id> additionalIds;

	for ( const auto& ppPattern : getPatternsToShow() ) {
		for ( const auto& [_, ppNote] : *ppPattern->getNotes() ) {
			if ( ppNote != nullptr && !ppNote->getType().isEmpty() &&
				 kitTypes.find( ppNote->getType() ) == kitTypes.end() &&
				 ppNote->getInstrument() == nullptr ) {
				// We just have an instrument type. The note was created
				// with a recent kit for an instrument type not contained in
				// the current drumkit.
				if ( !additionalTypes.contains( ppNote->getType() ) ) {
					additionalTypes << ppNote->getType();
					additionalTypesMap.insert( std::make_pair(
						ppNote->getInstrumentId(), ppNote->getType()
					) );
				}
			}
			else if ( ppNote != nullptr && ppNote->getType().isEmpty() && ppNote->getInstrument() == nullptr && ppNote->getInstrumentId() != Instrument::EmptyId ) {
				// We just have an instrument id. The note was created with a
				// legacy kit or a newly created custom one not featuring (all)
				// instrument types and the id of the instrument the note was
				// created for is not used in the current drumkit.
				if ( std::find(
						 additionalIds.begin(), additionalIds.end(),
						 ppNote->getInstrumentId()
					 ) == additionalIds.end() ) {
					additionalIds.push_back( ppNote->getInstrumentId() );
				}
			}
		}
	}

	// First we will insert all type-only rows. Note that the corresponding
	// notes will probably have different instrument IDs. Mapped to a legacy kit
	// they might end up in different rows. Mapped to a current drumkit they
	// might end up in the same row. We will opt for the latter.
	for ( const auto& [_, ssType] : additionalTypesMap ) {
		m_db.push_back( DrumPatternRow(
			Instrument::EmptyId, ssType, nnRow % 2 != 0, false, false
		) );
		++nnRow;
	}

	std::sort( additionalIds.begin(), additionalIds.end() );
	for ( const auto& iid : additionalIds ) {
		m_db.push_back( DrumPatternRow( iid, "", nnRow % 2 != 0, false, false )
		);
		++nnRow;
	}

	const int nSelectedInstrument =
		HydrogenApp::pEngine()->getSelectedInstrumentNumber();
	if ( nSelectedInstrument != -1 ) {
		m_nSelectedRowDB = nSelectedInstrument;
	}
	else if ( m_nSelectedRowDB >= m_db.size() ) {
		// Previously, a type-only row was selected. But we seem to have jumped
		// to a pattern in which there are no notes not associated to a
		// instrument -> no type-only rows. We selected the bottom-most
		// instrument instead.
		setSelectedRowDB( m_db.size() - 1 );
	}

	if ( additionalIds.size() > 0 || additionalTypes.size() > 0 ||
		 bInstrumentWithoutType ) {
		m_bTypeLabelsMustBeVisible = true;
	}
	else {
		m_bTypeLabelsMustBeVisible = false;
	}
}

void PatternEditorPanel::updateQuantization( QInputEvent* pEvent )
{
	bool bQuantized = HydrogenApp::pPreferences()->getQuantizeEvents();

	if ( pEvent != nullptr ) {
		if ( QKeyEvent* pKeyEvent = dynamic_cast<QKeyEvent*>( pEvent ) ) {
			// Keyboard events for press and release of modifier keys don't have
			// those keys in the modifiers set, so explicitly update these.
			if ( ( pEvent->type() == QEvent::KeyPress &&
				   pKeyEvent->key() == Qt::Key_Alt ) ||
				 pEvent->modifiers() & Qt::AltModifier ) {
				bQuantized = false;
			}
		}
		else if ( pEvent->modifiers() & Qt::AltModifier ) {
			bQuantized = false;
		}
	}

	if ( bQuantized != m_bQuantized ) {
		m_bQuantized = bQuantized;

		getVisibleEditor()->updateEditor( Editor::Update::Background );
		getVisiblePropertiesRuler()->updateEditor( Editor::Update::Background );
	}
}

void PatternEditorPanel::updateResolutionCombo()
{
	const auto pPref = HydrogenApp::pPreferences();
	m_nResolution = pPref->getPatternEditorGridResolution();
	m_bIsUsingTriplets = pPref->isPatternEditorUsingTriplets();

	m_pResolutionCombo->setCurrentIndex( gridResolutionIndex() );
}

int PatternEditorPanel::gridResolutionIndex() const
{
	int nIndex;
	if ( m_nResolution == 4 * H2Core::nTicksPerQuarter ) {
		nIndex = 11;
	}
	else if ( !m_bIsUsingTriplets ) {
		switch ( m_nResolution ) {
			case 4:
				nIndex = 0;
				break;
			case 8:
				nIndex = 1;
				break;
			case 16:
				nIndex = 2;
				break;
			case 32:
				nIndex = 3;
				break;
			case 64:
				nIndex = 4;
				break;
			default:
				nIndex = 0;
				ERRORLOG(
					QString( "Wrong grid resolution: %1" ).arg( m_nResolution )
				);
		}
	}
	else {
		switch ( m_nResolution ) {
			case 8:
				nIndex = 6;
				break;
			case 16:
				nIndex = 7;
				break;
			case 32:
				nIndex = 8;
				break;
			case 64:
				nIndex = 9;
				break;
			default:
				nIndex = 6;
				ERRORLOG(
					QString( "Wrong grid resolution: %1" ).arg( m_nResolution )
				);
		}
	}
	return nIndex;
}

void PatternEditorPanel::updateTypeLabelVisibility()
{
	if ( m_pSidebar == nullptr ) {
		return;
	}

	// Update visibility
	bool bVisible;
	if ( HydrogenApp::pPreferences()->getPatternEditorAlwaysShowTypeLabels() ) {
		bVisible = true;
	}
	else {
		bVisible = m_bTypeLabelsMustBeVisible;
	}

	// Update the width of the sidebar.
	int nWidth;
	if ( !bVisible ) {
		nWidth = PatternEditorSidebar::m_nWidth - SidebarRow::m_nTypeLblWidth -
				 /* avoid showing border of buttom container and row */ 1;
	}
	else {
		nWidth = PatternEditorSidebar::m_nWidth;
	}

	m_pDrumkitLabel->setFixedWidth( nWidth );
	m_pSidebar->setFixedWidth( nWidth );
	m_pSidebarScrollView->setFixedWidth( nWidth );
	m_pPropertiesPanel->setFixedWidth( nWidth );
	m_pPropertiesCombo->setFixedWidth( nWidth );

	m_pSidebar->updateTypeLabelVisibility( bVisible );
}

bool PatternEditorPanel::setHoveredNotesMouse(
	std::vector<std::pair<
		std::shared_ptr<H2Core::Pattern>,
		std::vector<std::shared_ptr<H2Core::Note> > > > hoveredNotes
)
{
	if ( hoveredNotes == m_hoveredNotesMouse ) {
		return false;
	}

	m_hoveredNotesMouse = hoveredNotes;
	updateHoveredNotes();

	return true;
}

bool PatternEditorPanel::setHoveredNotesKeyboard(
	std::vector<std::pair<
		std::shared_ptr<H2Core::Pattern>,
		std::vector<std::shared_ptr<H2Core::Note> > > > hoveredNotes
)
{
	if ( hoveredNotes == m_hoveredNotesKeyboard ) {
		return false;
	}

	m_hoveredNotesKeyboard = hoveredNotes;
	updateHoveredNotes();

	return true;
}

void PatternEditorPanel::updateHoveredNotes()
{
	m_hoveredNotes.clear();

	std::map<std::shared_ptr<Pattern>, std::vector<std::shared_ptr<Note> > >
		hoveredMap;

	// We collect notes of the current pattern separately in order to ensure
	// they are added last (and painted on top of the background ones).
	std::vector<std::shared_ptr<H2Core::Note> > notesForeground;
	for ( const auto& [ppPattern, nnotes] : m_hoveredNotesKeyboard ) {
		if ( ppPattern == m_pPattern ) {
			notesForeground = nnotes;
		}
		else {
			hoveredMap[ppPattern] = nnotes;
		}
	}

	for ( const auto& [ppPattern, nnotes] : m_hoveredNotesMouse ) {
		if ( ppPattern == m_pPattern ) {
			for ( const auto& ppNoteMouse : nnotes ) {
				notesForeground.push_back( ppNoteMouse );
			}
		}
		else if ( hoveredMap.find( ppPattern ) != hoveredMap.end() ) {
			// Pattern is already present. Merge it.
			for ( const auto& ppNoteMouse : nnotes ) {
				bool bPresent = false;
				for ( const auto& ppNoteHovered : hoveredMap[ppPattern] ) {
					if ( ppNoteHovered == ppNoteMouse ) {
						bPresent = true;
						break;
					}
				}

				if ( !bPresent ) {
					hoveredMap[ppPattern].push_back( ppNoteMouse );
				}
			}
		}
		else {
			// Pattern is not present yet.
			hoveredMap[ppPattern] = nnotes;
		}
	}

	for ( const auto& [ppPattern, nnotes] : hoveredMap ) {
		m_hoveredNotes.push_back( std::make_pair( ppPattern, nnotes ) );
	}

	if ( notesForeground.size() > 0 ) {
		m_hoveredNotes.push_back( std::make_pair( m_pPattern, notesForeground )
		);
	}

	for ( auto& [_, nnotes] : m_hoveredNotes ) {
		std::sort( nnotes.begin(), nnotes.end(), Note::compare );
	}
}

void PatternEditorPanel::printDB() const
{
	QString sMsg = "PatternEditorPanel database:";
	for ( int ii = 0; ii < m_db.size(); ++ii ) {
		sMsg.append(
			QString( "\n\t[%1] %2" ).arg( ii ).arg( m_db[ii].toQString() )
		);
	}

	DEBUGLOG( sMsg );
}

void PatternEditorPanel::addOrRemoveNotes(
	GridPoint gridPoint,
	Note::Key key,
	Note::Octave octave,
	bool bIsNoteOff,
	float fYValue,
	PatternEditor::Property property,
	Editor::Action action,
	Editor::ActionModifier modifier,
	const QString& sUndoContext
)
{
	auto pHydrogenApp = HydrogenApp::get_instance();
	const auto pCommonStrings = pHydrogenApp->getCommonStrings();
	if ( m_pPattern == nullptr ) {
		// No pattern selected.
		return;
	}

	const auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr || pSong->getDrumkit() == nullptr ) {
		return;
	}

	if ( gridPoint.getColumn() >= m_pPattern->getLength() ) {
		// Note would be beyond the active region of the current pattern.
		return;
	}

	auto row = getRowDB( gridPoint.getRow() );
	if ( row.id == Instrument::EmptyId && row.sType.isEmpty() ) {
		DEBUGLOG( QString( "Empty row [%1]" ).arg( gridPoint.getRow() ) );
		return;
	}

	std::vector<std::shared_ptr<Note> > oldNotes;
	auto newKey = key;
	auto newOctave = octave;
	if ( key == Note::Key::Invalid || octave == Note::Octave::Invalid ) {
		oldNotes =
			m_pPattern->findNotes( gridPoint.getColumn(), row.id, row.sType );
		newKey = Note::KeyDefault;
		newOctave = Note::OctaveDefault;
	}
	else {
		auto pOldNote = m_pPattern->findNote(
			gridPoint.getColumn(), row.id, row.sType, key, octave
		);
		if ( pOldNote != nullptr ) {
			oldNotes.push_back( pOldNote );
		}
	}

	if ( oldNotes.size() > 0 && action == Editor::Action::Add ) {
		// Found an old note, but we don't want to delete, so just return.
		return;
	}
	else if ( oldNotes.size() == 0 && action == Editor::Action::Delete ) {
		// No note there, but we don't want to add a new one, so return.
		return;
	}

	if ( oldNotes.size() == 0 ) {
		// Play back added notes.
		if ( HydrogenApp::pPreferences()->getHearNewNotes() &&
			 row.bMappedToDrumkit &&
			 ( static_cast<char>( modifier ) &
			   static_cast<char>( Editor::ActionModifier::Playback ) ) ) {
			auto pInstrument =
				pSong->getDrumkit()->getInstruments()->find( row.id );
			if ( pInstrument != nullptr && pInstrument->hasSamples() ) {
				auto pNotePreview = std::make_shared<Note>( pInstrument );
				if ( key != Note::Key::Invalid ) {
					pNotePreview->setKey( key );
				}
				if ( octave != Note::Octave::Invalid ) {
					pNotePreview->setOctave( octave );
				}
				pNotePreview->setNoteOff( bIsNoteOff );

				if ( std::abs( fYValue - PatternEditorPanel::fInvalidValue ) >
					 0.01 ) {
					NotePropertiesRuler::applyProperty(
						pNotePreview, property, fYValue
					);
				}

				HydrogenApp::pEngine()
					->getCoreActionController()
					->noteOn( pNotePreview );
			}
		}

		// Check whether the note was created in the NotePropertiesRuler and we
		// need to set some custom property.
		float fVelocity = VELOCITY_DEFAULT;
		float fPan = PAN_DEFAULT;
		float fLeadLag = LEAD_LAG_DEFAULT;
		float fProbability = PROBABILITY_DEFAULT;
		if ( std::abs( fYValue - PatternEditorPanel::fInvalidValue ) > 0.01 ) {
			// We use a dummy note to retrieve the value.
			auto pDummyNote = std::make_shared<Note>(
				static_cast<std::shared_ptr<Instrument> >( nullptr )
			);
			NotePropertiesRuler::applyProperty( pDummyNote, property, fYValue );

			if ( property == PatternEditor::Property::Velocity ) {
				fVelocity = pDummyNote->getVelocity();
			}
			else if ( property == PatternEditor::Property::Pan ) {
				fPan = pDummyNote->getPan();
			}
			else if ( property == PatternEditor::Property::LeadLag ) {
				fLeadLag = pDummyNote->getLeadLag();
			}
			else if ( property == PatternEditor::Property::KeyOctave ) {
				if ( pDummyNote->getKey() != Note::Key::Invalid ) {
					newKey = pDummyNote->getKey();
				}
				if ( pDummyNote->getOctave() != Note::Octave::Invalid ) {
					newOctave = pDummyNote->getOctave();
				}
			}
			else if ( property == PatternEditor::Property::Probability ) {
				fProbability = pDummyNote->getProbability();
			}
		}

		pHydrogenApp->pushUndoCommand(
			new SE_addOrRemoveNoteAction(
				gridPoint.getColumn(), row.id, row.sType, m_nPatternNumber,
				LENGTH_ENTIRE_SAMPLE, fVelocity, fPan, fLeadLag, newKey,
				newOctave, fProbability, Editor::Action::Add, bIsNoteOff,
				row.bMappedToDrumkit, modifier
			),
			sUndoContext
		);
	}
	else {
		// delete notes
		pHydrogenApp->beginUndoMacro(
			pCommonStrings->getActionDeleteNotes(), sUndoContext
		);
		for ( const auto& ppNote : oldNotes ) {
			pHydrogenApp->pushUndoCommand(
				new SE_addOrRemoveNoteAction(
					gridPoint.getColumn(), ppNote->getInstrumentId(),
					ppNote->getType(), m_nPatternNumber, ppNote->getLength(),
					ppNote->getVelocity(), ppNote->getPan(),
					ppNote->getLeadLag(), ppNote->getKey(), ppNote->getOctave(),
					ppNote->getProbability(), Editor::Action::Delete,
					ppNote->getNoteOff(), ppNote->getInstrument() != nullptr,
					modifier
				),
				sUndoContext
			);
		}
		pHydrogenApp->endUndoMacro( sUndoContext );
	}
}

bool PatternEditorPanel::isUsingAdditionalPatterns(
	const std::shared_ptr<H2Core::Pattern> pPattern
)
{
	auto pHydrogen = HydrogenApp::pHydrogen();

	if ( pHydrogen->getPatternMode() == Song::PatternMode::Stacked ||
		 ( pPattern != nullptr && pPattern->isVirtual() ) ||
		 ( pHydrogen->getMode() == Song::Mode::Song &&
		   pHydrogen->isPatternEditorLocked() ) ) {
		return true;
	}

	return false;
}

void PatternEditorPanel::clearNotesInRow(
	int nRow,
	int nPattern,
	Note::Pitch pitch,
	bool bCut
)
{
	if ( m_pPattern == nullptr ) {
		return;
	}

	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr ) {
		return;
	}
	std::shared_ptr<PatternList> pPatternList = nullptr;
	if ( nPattern != -1 ) {
		auto pPattern = pSong->getPatternList()->get( nPattern );
		if ( pPattern == nullptr ) {
			ERRORLOG(
				QString( "Unable to retrieve pattern [%1]" ).arg( nPattern )
			);
			return;
		}
		pPatternList = std::make_shared<PatternList>();
		pPatternList->add( pPattern );
	}
	else {
		pPatternList = pSong->getPatternList();
	}

	const auto row = getRowDB( nRow );

	auto pHydrogenApp = HydrogenApp::get_instance();
	const auto pCommonStrings = pHydrogenApp->getCommonStrings();

	if ( bCut ) {
		pHydrogenApp->beginUndoMacro( pCommonStrings->getActionCutAllNotes() );
	}
	else if ( nRow != -1 ) {
		pHydrogenApp->beginUndoMacro(
			QString( "%1 [%2]" )
				.arg( pCommonStrings->getActionClearAllNotesInRow() )
				.arg( nRow )
		);
	}
	else {
		pHydrogenApp->beginUndoMacro( pCommonStrings->getActionClearAllNotes()
		);
	}

	for ( const auto& ppPattern : *pPatternList ) {
		if ( ppPattern != nullptr ) {
			std::vector<std::shared_ptr<Note> > notes;
			for ( const auto& [_, ppNote] : *ppPattern->getNotes() ) {
				if ( ppNote != nullptr && row.contains( ppNote ) &&
					 ( pitch == Note::Pitch::Invalid ||
					   ppNote->toPitch() == pitch ) ) {
					notes.push_back( ppNote );
				}
			}

			for ( const auto& ppNote : notes ) {
				pHydrogenApp->pushUndoCommand( new SE_addOrRemoveNoteAction(
					ppNote->getPosition(), ppNote->getInstrumentId(),
					ppNote->getType(),
					pSong->getPatternList()->index( ppPattern ),
					ppNote->getLength(), ppNote->getVelocity(),
					ppNote->getPan(), ppNote->getLeadLag(), ppNote->getKey(),
					ppNote->getOctave(), ppNote->getProbability(),
					Editor::Action::Delete, ppNote->getNoteOff(),
					ppNote->getInstrument() != nullptr,
					Editor::ActionModifier::None
				) );
			}
		}
	}
	pHydrogenApp->endUndoMacro();
}

QString PatternEditorPanel::FillNotesToQString( const FillNotes& fillNotes )
{
	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();
	switch ( fillNotes ) {
		case FillNotes::All:
			return pCommonStrings->getActionFillAllNotes();
		case FillNotes::EverySecond:
			return pCommonStrings->getActionFillEverySecondNote();
		case FillNotes::EveryThird:
			return pCommonStrings->getActionFillEveryThirdNote();
		case FillNotes::EveryFourth:
			return pCommonStrings->getActionFillEveryFourthNote();
		case FillNotes::EverySixth:
			return pCommonStrings->getActionFillEverySixthNote();
		case FillNotes::EveryEighth:
			return pCommonStrings->getActionFillEveryEighthNote();
		case FillNotes::EveryTwelfth:
			return pCommonStrings->getActionFillEveryTwelfthNote();
		case FillNotes::EverySixteenth:
			return pCommonStrings->getActionFillEverySixteenthNote();
		default:
			return QString( "Unknown fill option [%1]" )
				.arg( static_cast<int>( fillNotes ) );
	}
}

void PatternEditorPanel::fillNotesInRow(
	int nRow,
	FillNotes every,
	Note::Pitch pitch
)
{
	if ( m_pPattern == nullptr ) {
		return;
	}

	int nBase;
	if ( m_bIsUsingTriplets ) {
		nBase = 3;
	}
	else {
		nBase = 4;
	}
	const int nResolution = 4 * 4 * H2Core::nTicksPerQuarter *
							static_cast<int>( every ) /
							( nBase * m_nResolution );

	const auto row = getRowDB( nRow );

	const auto notePositions = m_pPattern->findFreePositions(
		nResolution,
		[&]( std::shared_ptr<Note> pNote ) {
			return row.contains( pNote ) &&
				   ( pitch == Note::Pitch::Invalid ||
					 pNote->toPitch() == pitch );
		}
	);

	if ( notePositions.size() > 0 ) {
		auto pHydrogenApp = HydrogenApp::get_instance();
		const auto pCommonStrings = pHydrogenApp->getCommonStrings();

		auto key = Note::KeyDefault;
		auto octave = Note::OctaveDefault;
		if ( pitch != Note::Pitch::Invalid ) {
			key = pitch.toKey();
			octave = pitch.toOctave();
		}

		pHydrogenApp->beginUndoMacro( FillNotesToQString( every ) );
		for ( int nnPosition : notePositions ) {
			addOrRemoveNotes(
				GridPoint( nnPosition, nRow ), key, octave,
				false /* bIsNoteOff */, PatternEditorPanel::fInvalidValue,
				PatternEditor::Property::None, Editor::Action::Add,
				Editor::ActionModifier::None
			);
		}
		pHydrogenApp->endUndoMacro();
	}
}

void PatternEditorPanel::setTypeInRow( int nRow )
{
	const auto row = getRowDB( nRow );
	if ( row.bMappedToDrumkit ) {
		ERRORLOG( QString( "Row [%1] is mapped to the current drumkit. Please "
						   "edit the drumkit to change types instead!" )
					  .arg( nRow ) );
		return;
	}

	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();

	// Get all notes in line nRow.
	std::vector<std::shared_ptr<Note> > notes;
	for ( const auto& [_, ppNote] : *m_pPattern->getNotes() ) {
		if ( ppNote != nullptr && row.contains( ppNote ) ) {
			notes.push_back( ppNote );
		}
	}

	if ( notes.size() == 0 ) {
		// Nothing to do. All notes seem to have been deleted before triggering
		// this action.
		updateDB();
		updateEditors( Editor::Update::Background );
		return;
	}

	bool bIsOkPressed;
	const QString sNewType = QInputDialog::getText(
		nullptr, "Hydrogen",
		QString( "%1 [%2]" )
			.arg( pCommonStrings->getActionEditTypes() )
			.arg( nRow ),
		QLineEdit::Normal, row.sType, &bIsOkPressed
	);
	if ( !bIsOkPressed ) {
		// Cancelled by the user.
		return;
	}

	if ( sNewType.isEmpty() ) {
		QMessageBox::critical(
			this, "Hydrogen", pCommonStrings->getErrorEmptyType()
		);
		return;
	}

	// Changing a type is effectively moving the note to another row of the
	// DrumPatternEditor. This could result in overlapping notes at the same
	// position. To guard against this, select all adjusted notes to harness the
	// checkDeselectElements capabilities.
	getVisibleEditor()->clearSelection();

	auto pHydrogenApp = HydrogenApp::get_instance();
	pHydrogenApp->beginUndoMacro(
		QString( "%1 [%2]" )
			.arg( pHydrogenApp->getCommonStrings()->getActionEditTypes() )
			.arg( nRow )
	);

	for ( const auto& ppNote : notes ) {
		pHydrogenApp->pushUndoCommand( new SE_editNotePropertiesAction(
			PatternEditor::Property::Type, getPatternNumber(),
			ppNote->getPosition(), Instrument::EmptyId,
			ppNote->getInstrumentId(), sNewType, ppNote->getType(),
			ppNote->getVelocity(), ppNote->getVelocity(), ppNote->getPan(),
			ppNote->getPan(), ppNote->getLeadLag(), ppNote->getLeadLag(),
			ppNote->getProbability(), ppNote->getProbability(),
			ppNote->getLength(), ppNote->getLength(), ppNote->getKey(),
			ppNote->getKey(), ppNote->getOctave(), ppNote->getOctave()
		) );
	}

	pHydrogenApp->endUndoMacro();

	updateDB();
	updateEditors( Editor::Update::Background );

	getVisibleEditor()->triggerStatusMessage(
		notes, PatternEditor::Property::Type
	);
}

void PatternEditorPanel::copyNotesFromRowOfAllPatterns(
	int nRow,
	Note::Pitch pitch
)
{
	const auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr || pSong->getDrumkit() == nullptr ) {
		ERRORLOG( "Song not ready" );
		return;
	}

	const auto row = getRowDB( nRow );

	// Serialize & put to clipboard
	H2Core::XMLDoc doc;
	auto rootNode = doc.set_root( "serializedPatternList" );
	pSong->getPatternList()->saveTo(
		rootNode, row.id, row.sType, pitch, Xml::Flag::None );

	const QString sSerialized = doc.toString();
	if ( sSerialized.isEmpty() ) {
		ERRORLOG( QString( "Unable to serialize pattern editor line [%1]" )
					  .arg( nRow ) );
		return;
	}

	QClipboard* clipboard = QApplication::clipboard();
	clipboard->setText( sSerialized );
}

void PatternEditorPanel::cutNotesFromRowOfAllPatterns(
	int nRow,
	Note::Pitch pitch
)
{
	auto pHydrogenApp = HydrogenApp::get_instance();
	const auto pCommonStrings = pHydrogenApp->getCommonStrings();

	copyNotesFromRowOfAllPatterns( nRow, pitch );

	clearNotesInRow( nRow, -1, pitch, true );
}

void PatternEditorPanel::applyRowAction(
	RowAction action,
	int nRow,
	Note::Pitch pitch
)
{
	if ( HydrogenApp::pEngine()->getSong() == nullptr ||
		 m_pPattern == nullptr ) {
		return;
	}
	const auto row = getRowDB( nRow );
	if ( nRow < 0 || nRow >= getRowNumberDB() ||
		 ( row.id == Instrument::EmptyId && row.sType.isEmpty() ) ) {
		ERRORLOG( QString( "Invalid row [%1]" ).arg( nRow ) );
		return;
	}
	// Rows of notes whose type is not part of the drumkit hold no instrument
	// to act on. The popup disables these entries for them.
	const bool bHasInstrument = row.id != Instrument::EmptyId;

	auto fill = [&]( FillNotes every ) {
		fillNotesInRow( nRow, every, pitch );
	};

	switch ( action ) {
	case RowAction::ClearNotes:
		clearNotesInRow( nRow, getPatternNumber(), pitch );
		break;
	case RowAction::FillAllNotes:
		fill( FillNotes::All );
		break;
	case RowAction::FillEverySecondNote:
		fill( FillNotes::EverySecond );
		break;
	case RowAction::FillEveryThirdNote:
		fill( FillNotes::EveryThird );
		break;
	case RowAction::FillEveryFourthNote:
		fill( FillNotes::EveryFourth );
		break;
	case RowAction::FillEverySixthNote:
		fill( FillNotes::EverySixth );
		break;
	case RowAction::FillEveryEighthNote:
		fill( FillNotes::EveryEighth );
		break;
	case RowAction::FillEveryTwelfthNote:
		fill( FillNotes::EveryTwelfth );
		break;
	case RowAction::FillEverySixteenthNote:
		fill( FillNotes::EverySixteenth );
		break;
	case RowAction::SelectNotes:
		getVisibleEditor()->selectAllNotesInRow( nRow, pitch );
		break;
	case RowAction::CutNotesAllPatterns:
		cutNotesFromRowOfAllPatterns( nRow, pitch );
		break;
	case RowAction::CopyNotesAllPatterns:
		copyNotesFromRowOfAllPatterns( nRow, pitch );
		break;
	case RowAction::PasteNotesAllPatterns:
		pasteNotesToRowOfAllPatterns( nRow, pitch );
		break;
	case RowAction::ClearNotesAllPatterns:
		clearNotesInRow( nRow, -1, pitch );
		break;
	case RowAction::DuplicateInstrument:
		if ( bHasInstrument ) {
			MainForm::action_drumkit_duplicateInstrument( nRow );
		}
		break;
	case RowAction::RenameInstrument:
		if ( bHasInstrument ) {
			m_pSidebar->editInstrumentName( nRow );
		}
		break;
	case RowAction::DeleteInstrument:
		if ( bHasInstrument ) {
			MainForm::action_drumkit_deleteInstrument( nRow );
		}
		break;
	}
}

void PatternEditorPanel::bindRowAction( QAction* pEntry, RowAction action )
{
	auto toShortcut = []( RowAction action ) {
		switch ( action ) {
		case RowAction::ClearNotes:
			return Shortcuts::Action::ClearNotesInRow;
		case RowAction::FillAllNotes:
			return Shortcuts::Action::FillNotesInRowAll;
		case RowAction::FillEverySecondNote:
			return Shortcuts::Action::FillNotesInRowEvery2nd;
		case RowAction::FillEveryThirdNote:
			return Shortcuts::Action::FillNotesInRowEvery3rd;
		case RowAction::FillEveryFourthNote:
			return Shortcuts::Action::FillNotesInRowEvery4th;
		case RowAction::FillEverySixthNote:
			return Shortcuts::Action::FillNotesInRowEvery6th;
		case RowAction::FillEveryEighthNote:
			return Shortcuts::Action::FillNotesInRowEvery8th;
		case RowAction::FillEveryTwelfthNote:
			return Shortcuts::Action::FillNotesInRowEvery12th;
		case RowAction::FillEverySixteenthNote:
			return Shortcuts::Action::FillNotesInRowEvery16th;
		case RowAction::SelectNotes:
			return Shortcuts::Action::SelectNotesInRow;
		case RowAction::CutNotesAllPatterns:
			return Shortcuts::Action::CutNotesInRowAllPatterns;
		case RowAction::CopyNotesAllPatterns:
			return Shortcuts::Action::CopyNotesInRowAllPatterns;
		case RowAction::PasteNotesAllPatterns:
			return Shortcuts::Action::PasteNotesInRowAllPatterns;
		case RowAction::ClearNotesAllPatterns:
			return Shortcuts::Action::ClearNotesInRowAllPatterns;
		case RowAction::DuplicateInstrument:
			return Shortcuts::Action::DuplicateInstrument;
		case RowAction::RenameInstrument:
			return Shortcuts::Action::RenameInstrument;
		case RowAction::DeleteInstrument:
			return Shortcuts::Action::DeleteInstrument;
		}
		return Shortcuts::Action::Null;
	};
	HydrogenApp::get_instance()->getShortcutHandler()->bind(
		pEntry, toShortcut( action ), ShortcutHandler::Scope::ContextMenu
	);
}

void PatternEditorPanel::pasteNotesToRowOfAllPatterns(
	int nRow,
	Note::Pitch pitch
)
{
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr || pSong->getDrumkit() == nullptr ) {
		return;
	}

	const auto row = getRowDB( nRow );
	if ( row.id == Instrument::EmptyId && row.sType.isEmpty() ) {
		return;
	}

	// Get from clipboard & deserialize
	QClipboard* clipboard = QApplication::clipboard();
	const QString sSerialized = clipboard->text();
	if ( sSerialized.isEmpty() ) {
		INFOLOG( "Serialized pattern list is empty" );
		return;
	}

	const auto doc = H2Core::XMLDoc( sSerialized );
	const auto rootNode = doc.firstChildElement( "serializedPatternList" );
	if ( rootNode.isNull() ) {
		ERRORLOG( QString( "Unable to parse serialized pattern list [%1]" )
					  .arg( sSerialized ) );
		return;
	}

	const auto pPatternList = PatternList::loadFrom(
		rootNode, "", pSong->getDrumkit(), Xml::Flag::None, false,
		HydrogenApp::pHydrogen()->getSoundLibraryDatabase()
	);
	if ( pPatternList == nullptr ) {
		ERRORLOG( QString( "Unable to deserialized pattern list [%1]" )
					  .arg( sSerialized ) );
		return;
	}

	auto pHydrogenApp = HydrogenApp::get_instance();
	const auto pCommonStrings = pHydrogenApp->getCommonStrings();

	// Those patterns contain only notes of a single row.
	pHydrogenApp->beginUndoMacro( pCommonStrings->getActionPasteAllNotes() );
	for ( auto& ppPattern : *pPatternList ) {
		if ( ppPattern != nullptr ) {
			for ( auto& [_, ppNote] : *ppPattern->getNotes() ) {
				if ( ppNote != nullptr ) {
					pHydrogenApp->pushUndoCommand( new SE_addOrRemoveNoteAction(
						ppNote->getPosition(), row.id, row.sType,
						pPatternList->index( ppPattern ), ppNote->getLength(),
						ppNote->getVelocity(), ppNote->getPan(),
						ppNote->getLeadLag(),
						pitch == Note::Pitch::Invalid ? ppNote->getKey()
													  : pitch.toKey(),
						pitch == Note::Pitch::Invalid ? ppNote->getOctave()
													  : pitch.toOctave(),
						ppNote->getProbability(), Editor::Action::Add,
						ppNote->getNoteOff(), row.bMappedToDrumkit,
						Editor::ActionModifier::None
					) );
				}
			}
		}
	}
	pHydrogenApp->endUndoMacro();
}
