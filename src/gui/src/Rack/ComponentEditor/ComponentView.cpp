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

#include "ComponentView.h"

#include <core/Basics/Drumkit.h>
#include <core/Basics/Event.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentComponent.h>
#include <core/Basics/InstrumentLayer.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Sample.h>
#include <core/Basics/Song.h>
#include <core/AudioEngine/AudioEngine.h>
#include <core/Hydrogen.h>

#include "LayerPreview.h"
#include "LayerWaveDisplay.h"
#include "../InstrumentEditor.h"
#include "../Rack.h"
#include "../../AudioFileBrowser/AudioFileBrowser.h"
#include <core/CommonStrings.h>
#include "../../Compatibility/MouseEvent.h"
#include "../../DialogProvider.h"
#include "../../HydrogenApp.h"
#include "../../Skin.h"
#include "../../UndoActions.h"
#include "../../Widgets/ClickableLabel.h"
#include "../../Widgets/InlineEdit.h"
#include "../../Widgets/LCDCombo.h"
#include "../../Widgets/LCDDisplay.h"
#include "../../Widgets/MuteButton.h"
#include "../../Widgets/SoloButton.h"
#include "../../Widgets/Rotary.h"
#include "Widgets/ColoredButton.h"

using namespace H2Core;

namespace {
/** Push an undoable component-property edit, grouped per
 * (instrument, component, property) so a gesture is one undo step. */
void pushComponentUndo( int nInstrument, int nComponent,
						SE_setComponentPropertyAction::Property property,
						const QString& sProperty, float fOldValue,
						float fNewValue )
{
	HydrogenApp::get_instance()->pushUndoCommand(
		new SE_setComponentPropertyAction(
			nInstrument, nComponent, property, fOldValue, fNewValue ),
		QString( "component:%1:%2:%3" ).arg( nInstrument ).arg( nComponent )
			.arg( sProperty ) );
}

/** Push an undoable layer-property edit, grouped per
 * (instrument, component, layer, property). */
void pushLayerUndo( int nInstrument, int nComponent, int nLayer,
					SE_setLayerPropertyAction::Property property,
					const QString& sProperty, float fOldValue, float fNewValue )
{
	HydrogenApp::get_instance()->pushUndoCommand(
		new SE_setLayerPropertyAction(
			nInstrument, nComponent, nLayer, property, fOldValue, fNewValue ),
		QString( "layer:%1:%2:%3:%4" ).arg( nInstrument ).arg( nComponent )
			.arg( nLayer ).arg( sProperty ) );
}
} // namespace

ComponentView::ComponentView( QWidget* pParent,
							  std::shared_ptr<InstrumentComponent> pComponent )
	: QWidget( pParent )
	, m_pComponent( pComponent )
	, m_nSelectedLayer( 0 )
	, m_bIsExpanded( true )
	, m_bIsCurrent( false )
{
	setMinimumHeight( ComponentView::nHeaderHeight );
	setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Preferred );

    auto pHydrogenApp = HydrogenApp::get_instance();
	auto pCommonStrings = pHydrogenApp->getCommonStrings();
	const auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();

	setObjectName( "ComponentProperties" );

	m_pVBoxMainLayout = new QVBoxLayout();
	m_pVBoxMainLayout->setSpacing( 0 );

	auto pHeaderWidget = new QWidget( this );
	pHeaderWidget->setFixedHeight( ComponentView::nHeaderHeight );
	pHeaderWidget->setObjectName( "HeaderWidget" );
	auto pHBoxHeaderLayout = new QHBoxLayout();
	pHBoxHeaderLayout->setSpacing( ComponentView::nHeaderSpacing );
	pHBoxHeaderLayout->setContentsMargins(
		ComponentView::nHeaderSpacing, ComponentView::nHeaderSpacing,
		ComponentView::nMargin, 0
	);
	pHeaderWidget->setLayout( pHBoxHeaderLayout );

	m_pShowLayersBtn = new QPushButton( pHeaderWidget );
	m_pShowLayersBtn->setObjectName( "ShowLayersBtn" );
	m_pShowLayersBtn->setFlat( true );
	m_pShowLayersBtn->setFixedSize(
		ComponentView::nHeaderHeight - 2, ComponentView::nHeaderHeight - 2
	);
	m_pShowLayersBtn->setToolTip( pCommonStrings->getActionShowHideLayers() );
	connect( m_pShowLayersBtn, &Button::clicked, [&]() {
		toggleExpanded();
	} );
	pHBoxHeaderLayout->addWidget( m_pShowLayersBtn );

	m_pInlineEdit = new InlineEdit( pHeaderWidget );
	m_pInlineEdit->hide();
	m_pInlineEdit->setAlignment( Qt::AlignCenter );
	m_pInlineEdit->setTextMargins( 0, 0, 0, 0 );
	m_pInlineEdit->setContentsMargins( 0, 0, 0, 0 );

	m_pComponentNameLbl = new ClickableLabel(
		pHeaderWidget, QSize( 0, 0 ), "", ClickableLabel::DefaultColor::Bright, true
	);
	m_pComponentNameLbl->setFixedHeight( ComponentView::nHeaderHeight - 2 ),
		m_pComponentNameLbl->setObjectName( "ComponentName" );
	pHBoxHeaderLayout->addWidget( m_pComponentNameLbl );

	connect(
		m_pComponentNameLbl, &ClickableLabel::labelDoubleClicked, this,
		[=]() { startRenaming(); }
	);

	connect( m_pInlineEdit, &InlineEdit::editAccepted, [=]() {
		if ( !m_pInlineEdit->isVisible() ) {
			// Already rejected
			return;
		}

		m_pComponentNameLbl->show();
		m_pInlineEdit->hide();

		auto pHydrogenApp = HydrogenApp::get_instance();
		const auto pCommonStrings = pHydrogenApp->getCommonStrings();

		auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
		if ( pInstrument == nullptr || m_pComponent == nullptr ) {
			return;
		}

		const QString sOldName = m_pComponent->getName();
		const QString sNewName = m_pInlineEdit->text();

		if ( sOldName != sNewName ) {
			int nInstrument, nComponent;
			if ( ! resolveIndices( nInstrument, nComponent ) ) {
				return;
			}
			pHydrogenApp->pushUndoCommand( new SE_renameComponentAction(
				sNewName, sOldName, nInstrument, nComponent
			) );
			pHydrogenApp->showStatusBarMessage(
				QString( "%1: [%2] -> [%3]" )
					.arg( pCommonStrings->getActionRenameComponent() )
					.arg( sOldName )
					.arg( sNewName )
			);
		}
	} );

	connect( m_pInlineEdit, &InlineEdit::editRejected, [=]() {
		m_pComponentNameLbl->show();
		m_pInlineEdit->hide();
	} );

	// Expanded elements

	m_pSeparatorComponent = new QWidget( pHeaderWidget );
	m_pSeparatorComponent->setObjectName( "SeparatorComponent" );
	m_pSeparatorComponent->setFixedSize(
		Rack::nWidth, ComponentView::nSeparatorHeight
	);
	m_pSeparatorLayout = new QVBoxLayout();
	m_pSeparatorLayout->setAlignment( Qt::AlignCenter );
	m_pSeparatorLayout->setContentsMargins( 0, 0, 0, 0 );
	m_pSeparatorComponent->setLayout( m_pSeparatorLayout );

	auto pSeparatorWidget = new QWidget( m_pSeparatorComponent );
	pSeparatorWidget->setObjectName( "SeparatorToolBarComponent" );
	pSeparatorWidget->setFixedSize(
		Rack::nWidth / 6, ComponentView::nSeparatorHeight
	);
	m_pSeparatorLayout->addWidget( pSeparatorWidget );

	m_pToolBarComponent = new QToolBar( this );
	m_pToolBarComponent->setObjectName( "CVToolBarComponent" );
	m_pToolBarComponent->setFixedHeight( ComponentView::nToolBarHeight );
	m_pToolBarComponent->setFocusPolicy( Qt::NoFocus );

	auto createButton = [&]( const QString& sText, bool bCheckable ) {
		auto pButton = new QToolButton( m_pToolBarComponent );
		pButton->setCheckable( bCheckable );
		pButton->setToolTip( sText );
		pButton->setFocusPolicy( Qt::NoFocus );
		pButton->setFixedSize(
			ComponentView::nButtonWidth, ComponentView::nButtonHeight
		);

		return pButton;
	};

	m_pNewComponentButton =
		createButton( pCommonStrings->getActionAddComponent(), false );
	connect( m_pNewComponentButton, &QToolButton::clicked, [=]() {
		HydrogenApp::get_instance()->getComponentEditor()->addComponent();
	} );
	m_pToolBarComponent->addWidget( m_pNewComponentButton );

	m_pToolBarComponent->addSeparator();

	m_pDuplicateComponentButton =
		createButton( pCommonStrings->getActionDuplicateComponent(), false );
	connect( m_pDuplicateComponentButton, &QToolButton::clicked, [=]() {
		duplicateComponent();
	} );
	m_pToolBarComponent->addWidget( m_pDuplicateComponentButton );

	m_pToolBarComponent->addSeparator();

	m_pDeleteComponentButton =
		createButton( pCommonStrings->getActionDeleteComponent(), false );
	m_pDeleteComponentButton->setEnabled(
		pInstrument != nullptr ? pInstrument->getComponents()->size() > 1
							   : false
	);
	connect( m_pDeleteComponentButton, &QToolButton::clicked, [=]() {
		deleteComponent();
	} );
	m_pToolBarComponent->addWidget( m_pDeleteComponentButton );

	auto pStretch = new QWidget();
	pStretch->setSizePolicy( QSizePolicy::Expanding, QSizePolicy::Preferred );
	m_pToolBarComponent->addWidget( pStretch );

	auto pComponentButtonContainer = new QWidget( this );
	pComponentButtonContainer->setObjectName( "ComponentButtonContainer" );
    pComponentButtonContainer->setFixedHeight( ComponentView::nButtonHeight + 2 );
	auto pComponentButtonContainerLayout = new QHBoxLayout( pComponentButtonContainer );
	pComponentButtonContainerLayout->setSpacing( 1 );
	pComponentButtonContainerLayout->setContentsMargins( 1, 0, 1, 0 );
	m_pToolBarComponent->addWidget( pComponentButtonContainer );

	m_pComponentMuteBtn = new MuteButton(
		pComponentButtonContainer,
		QSize( ComponentView::nButtonWidth, ComponentView::nButtonHeight ),
		tr( "Mute component" ), ColoredButton::Flag::None
	);
	m_pComponentMuteBtn->setModifierTarget( Modifier::Drumkit );
	m_pComponentMuteBtn->setChecked( pComponent->getIsMuted() );
	m_pComponentMuteBtn->setBorderless( true );
	m_pComponentMuteBtn->setObjectName( "ComponentMuteButton" );
	m_pComponentMuteBtn->setBaseToolTip(
		pCommonStrings->getActionToggleComponentMute() );
	connect( m_pComponentMuteBtn, &QPushButton::clicked, [&]() {
		int nInstrument, nComponent;
		if ( ! resolveIndices( nInstrument, nComponent ) ) {
			return;
		}
		pushComponentUndo( nInstrument, nComponent,
			SE_setComponentPropertyAction::Property::IsMuted, "mute",
			m_pComponent->getIsMuted() ? 1.0f : 0.0f,
			m_pComponentMuteBtn->isChecked() ? 1.0f : 0.0f );
		// Repaint since we indicate mute for all layers.
		m_pLayerPreview->update();
	} );
	pComponentButtonContainerLayout->addWidget( m_pComponentMuteBtn );

	m_pComponentSoloBtn = new SoloButton(
		pComponentButtonContainer,
		QSize( ComponentView::nButtonWidth, ComponentView::nButtonHeight ),
		tr( "Solo component" ), ColoredButton::Flag::None
	);
	m_pComponentSoloBtn->setModifierTarget( Modifier::Drumkit );
	m_pComponentSoloBtn->setChecked( pComponent->getIsSoloed() );
	m_pComponentSoloBtn->setBorderless( true );
	m_pComponentSoloBtn->setObjectName( "ComponentSoloButton" );
	m_pComponentSoloBtn->setBaseToolTip(
		pCommonStrings->getActionToggleComponentSolo() );
	connect( m_pComponentSoloBtn, &QPushButton::clicked, [&](){
		int nInstrument, nComponent;
		if ( ! resolveIndices( nInstrument, nComponent ) ) {
			return;
		}
		pushComponentUndo( nInstrument, nComponent,
			SE_setComponentPropertyAction::Property::IsSoloed, "solo",
			m_pComponent->getIsSoloed() ? 1.0f : 0.0f,
			m_pComponentSoloBtn->isChecked() ? 1.0f : 0.0f );
	});
	pComponentButtonContainerLayout->addWidget( m_pComponentSoloBtn );

	m_pComponentGainRotary = new Rotary(
		m_pToolBarComponent, Rotary::Type::Normal,
		pCommonStrings->getActionSetComponentGain(), false,
		0.0, 5.0 );
	m_pComponentGainRotary->setModifierTarget( Modifier::Drumkit );
	m_pComponentGainRotary->setObjectName( "ComponentGainRotary" );
	m_pComponentGainRotary->setDefaultValue( 1.0 );
	connect( m_pComponentGainRotary, &Rotary::valueChanged, [&]() {
		int nInstrument, nComponent;
		if ( ! resolveIndices( nInstrument, nComponent ) ) {
			return;
		}
		pushComponentUndo( nInstrument, nComponent,
			SE_setComponentPropertyAction::Property::Gain, "gain",
			m_pComponent->getGain(), m_pComponentGainRotary->getValue() );
	});
	m_pToolBarComponent->addWidget( m_pComponentGainRotary );

	// Layer specific stuff

	m_pComponentWidget = new QWidget( this );
	m_pComponentWidget->setObjectName( "ComponentWidget" );
	auto pVBoxComponentLayout = new QVBoxLayout( this );
	pVBoxComponentLayout->setSpacing( 0 );
	pVBoxComponentLayout->setContentsMargins(
		ComponentView::nMargin, 0,
		ComponentView::nMargin, 0 );
	m_pComponentWidget->setLayout( pVBoxComponentLayout );

	// Layer preview
	m_pLayerPreview = new LayerPreview( this );

    // Toolbar with buttons
	m_pToolBarLayer = new QToolBar( m_pComponentWidget );
	m_pToolBarLayer->setObjectName( "CVToolBarLayer" );
	m_pToolBarLayer->setFixedHeight( ComponentView::nToolBarHeight );
	m_pToolBarLayer->setFocusPolicy( Qt::NoFocus );

	m_pNewLayerButton =
		createButton( pCommonStrings->getActionAddInstrumentLayer(), false );
	connect( m_pNewLayerButton, &QToolButton::clicked, [=]() {
		addNewLayer();
	} );
	m_pToolBarLayer->addWidget( m_pNewLayerButton );

	m_pToolBarLayer->addSeparator();

	m_pReplaceLayerButton =
		createButton( pCommonStrings->getActionReplaceInstrumentLayer(), false );
	connect( m_pReplaceLayerButton, &QToolButton::clicked, [=]() {
		replaceLayer( m_nSelectedLayer, "" );
	} );
	m_pToolBarLayer->addWidget( m_pReplaceLayerButton );

	m_pDuplicateLayerButton = createButton(
		pCommonStrings->getActionDuplicateInstrumentLayer(), false
	);
	connect( m_pDuplicateLayerButton, &QToolButton::clicked, [=]() {
		duplicateLayer();
	} );
	m_pToolBarLayer->addWidget( m_pDuplicateLayerButton );

	m_pDeleteLayerButton =
		createButton( pCommonStrings->getActionDeleteInstrumentLayer(), false );
	connect( m_pDeleteLayerButton, &QToolButton::clicked, [=]() {
		removeLayerButtonClicked();
	} );
	m_pToolBarLayer->addWidget( m_pDeleteLayerButton );

	m_pToolBarLayer->addSeparator();

	m_pEditLayerButton =
		createButton( pCommonStrings->getActionEditInstrumentLayer(), false );
	connect( m_pEditLayerButton, &QToolButton::clicked, [=]() {
		showSampleEditor();
	} );
	m_pToolBarLayer->addWidget( m_pEditLayerButton );

	auto pStretchLayer = new QWidget();
	pStretchLayer->setSizePolicy(
		QSizePolicy::Expanding, QSizePolicy::Preferred
	);
	m_pToolBarLayer->addWidget( pStretchLayer );

	auto pLayerButtonContainer = new QWidget( this );
	pLayerButtonContainer->setObjectName( "LayerButtonContainer" );
    pLayerButtonContainer->setFixedHeight( ComponentView::nButtonHeight + 2 );
	auto pLayerButtonContainerLayout = new QHBoxLayout( pLayerButtonContainer );
	pLayerButtonContainerLayout->setSpacing( 1 );
	pLayerButtonContainerLayout->setContentsMargins( 1, 0, 1, 0 );
	m_pToolBarLayer->addWidget( pLayerButtonContainer );

	m_pLayerMuteBtn = new MuteButton(
		pLayerButtonContainer,
		QSize( ComponentView::nButtonWidth, ComponentView::nButtonHeight ),
		tr( "Mute layer" ),
		ColoredButton::Flag::None
	);
	m_pLayerMuteBtn->setModifierTarget( Modifier::Drumkit );
	m_pLayerMuteBtn->setObjectName( "LayerMuteButton" );
	m_pLayerMuteBtn->setBaseToolTip(
		pCommonStrings->getActionToggleLayerMute() );
	m_pLayerMuteBtn->setBorderless( true );
	connect( m_pLayerMuteBtn, &QPushButton::clicked, [&]() {
		int nInstrument, nComponent;
		if ( ! resolveIndices( nInstrument, nComponent ) ) {
			return;
		}
		auto pLayer = m_pComponent->getLayer( m_nSelectedLayer );
		if ( pLayer == nullptr ) {
			return;
		}
		pushLayerUndo( nInstrument, nComponent, m_nSelectedLayer,
			SE_setLayerPropertyAction::Property::IsMuted, "mute",
			pLayer->getIsMuted() ? 1.0f : 0.0f,
			m_pLayerMuteBtn->isChecked() ? 1.0f : 0.0f );
		updateView();  // WaveDisplay update
	} );
	pLayerButtonContainerLayout->addWidget( m_pLayerMuteBtn );

	m_pLayerSoloBtn = new SoloButton(
		m_pToolBarLayer,
		QSize( ComponentView::nButtonWidth, ComponentView::nButtonHeight ),
		tr( "Solo layer" ),
		ColoredButton::Flag::None
	);
	m_pLayerSoloBtn->setModifierTarget( Modifier::Drumkit );
	m_pLayerSoloBtn->setObjectName( "LayerSoloButton" );
	m_pLayerSoloBtn->setBaseToolTip(
		pCommonStrings->getActionToggleLayerSolo() );
	m_pLayerSoloBtn->setBorderless( true );
	connect( m_pLayerSoloBtn, &QPushButton::clicked, [&]() {
		int nInstrument, nComponent;
		if ( ! resolveIndices( nInstrument, nComponent ) ) {
			return;
		}
		auto pLayer = m_pComponent->getLayer( m_nSelectedLayer );
		if ( pLayer == nullptr ) {
			return;
		}
		pushLayerUndo( nInstrument, nComponent, m_nSelectedLayer,
			SE_setLayerPropertyAction::Property::IsSoloed, "solo",
			pLayer->getIsSoloed() ? 1.0f : 0.0f,
			m_pLayerSoloBtn->isChecked() ? 1.0f : 0.0f );
		updateView();  // WaveDisplay update
	} );
	pLayerButtonContainerLayout->addWidget( m_pLayerSoloBtn );

	m_pLayerGainRotary = new Rotary(
		m_pToolBarLayer, Rotary::Type::Normal,
		pCommonStrings->getActionSetLayerGain(), false,
		0.0, 5.0 );
	m_pLayerGainRotary->setModifierTarget( Modifier::Drumkit );
	m_pLayerGainRotary->setDefaultValue( 1.0 );
	m_pLayerGainRotary->setObjectName( "LayerGainRotary" );
	connect( m_pLayerGainRotary, &Rotary::valueChanged, [&]() {
		int nInstrument, nComponent;
		if ( ! resolveIndices( nInstrument, nComponent ) ) {
			return;
		}
		auto pLayer = m_pComponent->getLayer( m_nSelectedLayer );
		if ( pLayer == nullptr ) {
			return;
		}
		pushLayerUndo( nInstrument, nComponent, m_nSelectedLayer,
			SE_setLayerPropertyAction::Property::Gain, "gain",
			pLayer->getGain(), m_pLayerGainRotary->getValue() );
		updateView(); // WaveDisplay update
	});
	m_pToolBarLayer->addWidget( m_pLayerGainRotary );

	// Sample selection

	auto pSampleSelectionWidget = new QWidget( m_pComponentWidget );
	pSampleSelectionWidget->setFixedHeight(
		ComponentView::nSampleSelectionHeight );
	pSampleSelectionWidget->setObjectName( "SampleSelectionWidget" );
	auto pHBoxSampleSelectionLayout = new QHBoxLayout();
	pHBoxSampleSelectionLayout->setSpacing( 0 );
	pHBoxSampleSelectionLayout->setContentsMargins( 0, 0, 0, 0 );
	pHBoxSampleSelectionLayout->setAlignment( Qt::AlignVCenter );
	pSampleSelectionWidget->setLayout( pHBoxSampleSelectionLayout );

	m_pSampleSelectionLbl = new ClickableLabel(
		pSampleSelectionWidget, QSize( 70, 10 ),
		pCommonStrings->getSampleSelectionLabel() );
	m_pSampleSelectionLbl->setObjectName( "SampleSelectionLabel" );
	pHBoxSampleSelectionLayout->addWidget( m_pSampleSelectionLbl );

	m_pSampleSelectionCombo = new LCDCombo(
		pSampleSelectionWidget, QSize( 0, 0 ) );
	m_pSampleSelectionCombo->setModifierTarget( Modifier::Drumkit );
	m_pSampleSelectionCombo->setFixedHeight(
		ComponentView::nSampleSelectionHeight );
	m_pSampleSelectionCombo->setToolTip(
		pCommonStrings->getActionSetSampleSelection() );
	setupSampleSelectionCombo();
	connect( m_pSampleSelectionCombo, SIGNAL( activated( int ) ),
			 this, SLOT( sampleSelectionChanged( int ) ) );
	pHBoxSampleSelectionLayout->addWidget( m_pSampleSelectionCombo );

	// Layer-specific widgets

	m_pLayerWidget = new QWidget( this );
	m_pLayerWidget->setObjectName( "LayerWidget" );
	auto pVBoxLayerLayout = new QVBoxLayout( this );
	pVBoxLayerLayout->setSpacing( ComponentView::nVerticalSpacing );
	pVBoxLayerLayout->setContentsMargins(
		ComponentView::nMargin, ComponentView::nMargin,
		ComponentView::nMargin, ComponentView::nMargin );
	m_pLayerWidget->setLayout( pVBoxLayerLayout );

	// Waveform display

	m_pLayerWaveDisplay = new LayerWaveDisplay( this );
	m_pLayerWaveDisplay->setMinimumSize(
		ComponentView::nWidth - ComponentView::nMargin * 2,
		ComponentView::nWaveDisplayHeight );
	m_pLayerWaveDisplay->setLayer( nullptr );
	connect( m_pLayerWaveDisplay, SIGNAL( doubleClicked(QWidget*) ),
			 this, SLOT( waveDisplayDoubleClicked(QWidget*) ) );

	// Layer properties

	auto pLayerPropWidget = new QWidget( m_pLayerWidget );
	pLayerPropWidget->setFixedHeight(
		Rotary::nHeight + ComponentView::nLabelHeight
	);
	pLayerPropWidget->setObjectName( "LayerPropWidget" );
	auto pLayerPropLayout = new QHBoxLayout();
	pLayerPropLayout->setAlignment( Qt::AlignLeft );
	pLayerPropLayout->setSpacing( 3 );
	pLayerPropLayout->setContentsMargins( 0, 0, 0, 0 );
	pLayerPropWidget->setLayout( pLayerPropLayout );

	const int nVerticalPropSpacing = 1;
	auto pLayerPropDisplayWidget = new QWidget( pLayerPropWidget );
	pLayerPropDisplayWidget->setFixedWidth( 56 );
	pLayerPropLayout->addWidget( pLayerPropDisplayWidget );
	auto pLayerPropDisplayLayout = new QVBoxLayout();
	pLayerPropDisplayLayout->setAlignment( Qt::AlignCenter );
	pLayerPropDisplayLayout->setSpacing( nVerticalPropSpacing );
	pLayerPropDisplayLayout->setContentsMargins( 0, 0, 0, 0 );
	pLayerPropDisplayWidget->setLayout( pLayerPropDisplayLayout );

	pLayerPropDisplayLayout->addStretch();

	m_pLayerPitchLCD = new LCDDisplay(
		pLayerPropDisplayWidget, QSize( 56, 20 ), false, false
	);
	pLayerPropDisplayLayout->addWidget( m_pLayerPitchLCD );
	m_pLayerPitchLbl = new ClickableLabel(
		pLayerPropDisplayWidget, QSize( 56, ComponentView::nLabelHeight ),
		pCommonStrings->getPitchLabel()
	);
	m_pLayerPitchLbl->setObjectName( "LayerPitchLabel" );
	pLayerPropDisplayLayout->addWidget( m_pLayerPitchLbl );

	auto pLayerPropCoarseWidget = new QWidget( pLayerPropWidget );
	pLayerPropLayout->addWidget( pLayerPropCoarseWidget );
	auto pLayerPropCoarseLayout = new QVBoxLayout();
	pLayerPropCoarseLayout->setSpacing( nVerticalPropSpacing );
	pLayerPropCoarseLayout->setContentsMargins( 0, 0, 0, 0 );
	pLayerPropCoarseWidget->setLayout( pLayerPropCoarseLayout );

	m_pLayerPitchCoarseRotary = new Rotary(
		pLayerPropCoarseWidget, Rotary::Type::Center,
		pCommonStrings->getActionSetLayerPitch(), true,
		Instrument::fPitchOffsetMinimum + InstrumentEditor::nPitchFineControl,
		Instrument::fPitchOffsetMaximum - InstrumentEditor::nPitchFineControl
	);
	m_pLayerPitchCoarseRotary->setModifierTarget( Modifier::Drumkit );
	m_pLayerPitchCoarseRotary->setObjectName( "LayerPitchCoarseRotary" );
	connect( m_pLayerPitchCoarseRotary, &Rotary::valueChanged, [&]() {
		const float fNewPitch = round( m_pLayerPitchCoarseRotary->getValue() ) +
								m_pLayerPitchFineRotary->getValue() / 100.0;
		int nInstrument, nComponent;
		if ( ! resolveIndices( nInstrument, nComponent ) ) {
			return;
		}
		auto pLayer = m_pComponent->getLayer( m_nSelectedLayer );
		if ( pLayer == nullptr ) {
			return;
		}
		pushLayerUndo( nInstrument, nComponent, m_nSelectedLayer,
			SE_setLayerPropertyAction::Property::PitchOffset, "pitch",
			pLayer->getPitchOffset(), fNewPitch );
		updatePitchDisplay();
	} );
	pLayerPropCoarseLayout->addWidget( m_pLayerPitchCoarseRotary );
	m_pLayerPitchCoarseLbl = new ClickableLabel(
		pLayerPropCoarseWidget, QSize( 44, ComponentView::nLabelHeight ),
		pCommonStrings->getPitchCoarseLabel()
	);
	m_pLayerPitchCoarseLbl->setObjectName( "LayerPitchCoarseLabel" );
	pLayerPropCoarseLayout->addWidget( m_pLayerPitchCoarseLbl );

	auto pLayerPropFineWidget = new QWidget( pLayerPropWidget );
	pLayerPropLayout->addWidget( pLayerPropFineWidget );
	auto pLayerPropFineLayout = new QVBoxLayout();
	pLayerPropFineLayout->setSpacing( nVerticalPropSpacing );
	pLayerPropFineLayout->setContentsMargins( 0, 0, 0, 0 );
	pLayerPropFineWidget->setLayout( pLayerPropFineLayout );

	m_pLayerPitchFineRotary = new Rotary(
		pLayerPropFineWidget, Rotary::Type::Center,
		pCommonStrings->getActionSetLayerPitch(),
		true, -50.0, 50.0
	);
	m_pLayerPitchFineRotary->setModifierTarget( Modifier::Drumkit );
	m_pLayerPitchFineRotary->setObjectName( "LayerPitchFineRotary" );
	connect( m_pLayerPitchFineRotary, &Rotary::valueChanged, [&]() {
		const float fNewPitch = round( m_pLayerPitchCoarseRotary->getValue() ) +
								m_pLayerPitchFineRotary->getValue() / 100.0;
		int nInstrument, nComponent;
		if ( ! resolveIndices( nInstrument, nComponent ) ) {
			return;
		}
		auto pLayer = m_pComponent->getLayer( m_nSelectedLayer );
		if ( pLayer == nullptr ) {
			return;
		}
		pushLayerUndo( nInstrument, nComponent, m_nSelectedLayer,
			SE_setLayerPropertyAction::Property::PitchOffset, "pitch",
			pLayer->getPitchOffset(), fNewPitch );
		updatePitchDisplay();
	} );
	pLayerPropFineLayout->addWidget( m_pLayerPitchFineRotary );
	m_pLayerPitchFineLbl = new ClickableLabel(
		pLayerPropFineWidget, QSize( 44, ComponentView::nLabelHeight ),
		pCommonStrings->getPitchFineLabel()
	);
	m_pLayerPitchFineLbl->setObjectName( "LayerPitchFineLabel" );
	pLayerPropFineLayout->addWidget( m_pLayerPitchFineLbl );

	pLayerPropLayout->addStretch();

	// Putting everything together.

	pVBoxComponentLayout->addSpacing( ComponentView::nVerticalSpacing );
	pVBoxComponentLayout->addWidget( m_pLayerPreview );
    pVBoxComponentLayout->addWidget( m_pToolBarLayer );
    pVBoxComponentLayout->addSpacing( ComponentView::nVerticalSpacing );
	pVBoxComponentLayout->addWidget( pSampleSelectionWidget );
    pVBoxComponentLayout->addSpacing( ComponentView::nVerticalSpacing );

	pVBoxLayerLayout->addWidget( m_pLayerWaveDisplay );
	pVBoxLayerLayout->addWidget( pLayerPropWidget );

	m_pVBoxMainLayout->addWidget( pHeaderWidget );
	m_pVBoxMainLayout->addWidget( m_pSeparatorComponent );
    m_pVBoxMainLayout->addWidget( m_pToolBarComponent );
	m_pVBoxMainLayout->addWidget( m_pComponentWidget );
	m_pVBoxMainLayout->addWidget( m_pLayerWidget );
	setLayout( m_pVBoxMainLayout );

	updateColors();
    updateIcons();
	updateStyleSheet();

	// A press anywhere in the view makes its component the current one, even
	// if a child widget handles the press.
	for ( auto& ppChild : findChildren<QWidget*>() ) {
		ppChild->installEventFilter( this );
	}
}

ComponentView::~ComponentView() {
}

void ComponentView::toggleExpanded()
{
	if ( m_bIsExpanded ) {
		collapse();
	}
	else {
		expand();
	}
	emit expandedOrCollapsed();
}

void ComponentView::startRenaming()
{
	m_pInlineEdit->startEditing(
		m_pComponentNameLbl->geometry(), m_pComponentNameLbl->text()
	);
	m_pComponentNameLbl->hide();
}

void ComponentView::duplicateComponent()
{
	const auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
	if ( pInstrument == nullptr || m_pComponent == nullptr ) {
		return;
	}

	auto pHydrogenApp = HydrogenApp::get_instance();
	const auto pCommonStrings = pHydrogenApp->getCommonStrings();

	auto pNewInstrument = std::make_shared<Instrument>( pInstrument );

	const auto pNewComponent =
		std::make_shared<InstrumentComponent>( m_pComponent );
	pNewComponent->setName(
		Filesystem::appendNumberOrIncrement( m_pComponent->getName() )
	);
	pNewInstrument->addComponent( pNewComponent );

	pHydrogenApp->pushUndoCommand( new SE_replaceInstrumentAction(
		pNewInstrument, pInstrument,
		SE_replaceInstrumentAction::Type::DuplicateComponent,
		m_pComponent->getName()
	) );
	pHydrogenApp->showStatusBarMessage(
		QString( "%1 [%2]" )
			.arg( pCommonStrings->getActionDuplicateComponent() )
			.arg( m_pComponent->getName() )
	);
}

void ComponentView::toggleMute()
{
	// The button pushes the undo command and repaints the layers.
	m_pComponentMuteBtn->click();
}

void ComponentView::toggleSolo()
{
	m_pComponentSoloBtn->click();
}

void ComponentView::stepGain( int nSteps )
{
	m_pComponentGainRotary->stepValue( nSteps );
}

void ComponentView::cycleSampleSelection()
{
	const int nCount = m_pSampleSelectionCombo->count();
	if ( nCount == 0 || !m_pSampleSelectionCombo->isEnabled() ) {
		return;
	}
	const int nNext = ( m_pSampleSelectionCombo->currentIndex() + 1 ) % nCount;
	// Changing the index programmatically does not emit activated().
	m_pSampleSelectionCombo->setCurrentIndex( nNext );
	sampleSelectionChanged( nNext );
}

bool ComponentView::hasSelectedLayer() const
{
	return m_pComponent != nullptr && m_nSelectedLayer >= 0 &&
		   m_pComponent->getLayer( m_nSelectedLayer ) != nullptr;
}

void ComponentView::duplicateLayer()
{
	auto pHydrogenApp = HydrogenApp::get_instance();
	auto pHydrogen = HydrogenApp::pHydrogen();
	const auto pInstrument = pHydrogen->getSelectedInstrument();
	if ( m_pComponent == nullptr || pInstrument == nullptr ) {
		return;
	}
	auto pLayer = m_pComponent->getLayer( m_nSelectedLayer );
	if ( pLayer == nullptr ) {
		ERRORLOG( QString( "Unable to obtain selected layer [%1]" )
					  .arg( m_nSelectedLayer ) );
		return;
	}
	auto pNewInstrument = std::make_shared<Instrument>( pInstrument );
	auto pNewComponent =
		pNewInstrument->getComponent( pInstrument->index( m_pComponent ) );
	if ( pNewComponent == nullptr ) {
		ERRORLOG( "Hiccup while looking up component" );
		return;
	}

	++m_nSelectedLayer;

	auto pNewLayer = std::make_shared<InstrumentLayer>( pLayer );
	pNewInstrument->addLayer(
		pNewComponent, pNewLayer, m_nSelectedLayer, Event::Trigger::Suppress,
		HydrogenApp::pHydrogen()
	);

	pHydrogenApp->pushUndoCommand( new SE_replaceInstrumentAction(
		pNewInstrument, pInstrument,
		SE_replaceInstrumentAction::Type::DuplicateLayer, ""
	) );
}

void ComponentView::toggleLayerMute()
{
	// Without a layer the button is inactive but would still toggle.
	if ( !hasSelectedLayer() ) {
		return;
	}
	// The button pushes the undo command and repaints the wave display.
	m_pLayerMuteBtn->click();
}

void ComponentView::toggleLayerSolo()
{
	if ( !hasSelectedLayer() ) {
		return;
	}
	m_pLayerSoloBtn->click();
}

void ComponentView::stepLayerGain( int nSteps )
{
	m_pLayerGainRotary->stepValue( nSteps );
}

void ComponentView::stepLayerPitchCoarse( int nSteps )
{
	m_pLayerPitchCoarseRotary->stepValue( nSteps );
}

void ComponentView::stepLayerPitchFine( int nSteps )
{
	m_pLayerPitchFineRotary->stepValue( nSteps );
}

void ComponentView::setIsCurrent( bool bIsCurrent )
{
	if ( bIsCurrent == m_bIsCurrent ) {
		return;
	}
	m_bIsCurrent = bIsCurrent;
	updateStyleSheet();
}

bool ComponentView::eventFilter( QObject* pWatched, QEvent* pEvent )
{
	if ( pEvent->type() == QEvent::MouseButtonPress ) {
		emit pressed();
	}
	return QWidget::eventFilter( pWatched, pEvent );
}

void ComponentView::mousePressEvent( QMouseEvent* pEvent )
{
	emit pressed();
	QWidget::mousePressEvent( pEvent );
}

bool ComponentView::resolveIndices( int& nInstrument, int& nComponent ) const {
	auto pSong = HydrogenApp::pEngine()->getSong();
	auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
	if ( pSong == nullptr || pSong->getDrumkit() == nullptr ||
		 pInstrument == nullptr || m_pComponent == nullptr ) {
		return false;
	}
	nInstrument = pSong->getDrumkit()->getInstruments()->index( pInstrument );
	nComponent = pInstrument->index( m_pComponent );
	return nInstrument != -1 && nComponent != -1;
}

void ComponentView::leaveEvent( QEvent* ev ) {
	QWidget::leaveEvent( ev );
	// Close the per-property undo context opened by the component/layer
	// callbacks so a gesture collapses into one undo step and Undo/Redo re-enable
	// once the pointer leaves the view (mirrors Widgets/EditorBase.h).
	HydrogenApp::get_instance()->endUndoContext();
}

void ComponentView::updateColors() {
	const auto pColorTheme = HydrogenApp::pPreferences()->getColorTheme();

	m_pComponentMuteBtn->setCheckedBackgroundColor( Skin::toQColor( pColorTheme->m_muteColor ) );
	m_pComponentMuteBtn->setCheckedBackgroundTextColor(
		Skin::toQColor( pColorTheme->m_muteTextColor ) );
	m_pComponentSoloBtn->setCheckedBackgroundColor( Skin::toQColor( pColorTheme->m_soloColor ) );
	m_pComponentSoloBtn->setCheckedBackgroundTextColor(
		Skin::toQColor( pColorTheme->m_soloTextColor ) );

	m_pLayerMuteBtn->setCheckedBackgroundColor( Skin::toQColor( pColorTheme->m_muteColor ) );
	m_pLayerMuteBtn->setCheckedBackgroundTextColor(
		Skin::toQColor( pColorTheme->m_muteTextColor ) );
	m_pLayerSoloBtn->setCheckedBackgroundColor( Skin::toQColor( pColorTheme->m_soloColor ) );
	m_pLayerSoloBtn->setCheckedBackgroundTextColor(
		Skin::toQColor( pColorTheme->m_soloTextColor ) );
}

void ComponentView::updateIcons() {
	QString sIconPath( Skin::getSvgImagePath() );
	if ( HydrogenApp::pPreferences()->getInterfaceTheme()->m_iconColor ==
		 InterfaceTheme::IconColor::White ) {
		sIconPath.append( "/icons/white/" );
	} else {
		sIconPath.append( "/icons/black/" );
	}

	const auto pColorTheme = HydrogenApp::pPreferences()->getColorTheme();
	const QColor headerInactiveColor = Skin::makeBackgroundColorInactive(Skin::toQColor(pColorTheme->m_componentEditor_componentColor));
	const QColor layerInactiveColor = Skin::makeBackgroundColorInactive(Skin::toQColor(pColorTheme->m_componentEditor_layerColor));

	m_pShowLayersBtn->setIcon(
		QIcon( sIconPath + ( m_bIsExpanded ? "minus.svg" : "plus.svg" ) )
	);

	Skin::setToolButtonIcon(
		m_pNewComponentButton, sIconPath + "new.svg", headerInactiveColor
	);
	Skin::setToolButtonIcon(
		m_pDuplicateComponentButton, sIconPath + "duplicate.svg",
		headerInactiveColor
	);
	Skin::setToolButtonIcon(
		m_pDeleteComponentButton, sIconPath + "bin.svg", headerInactiveColor
	);

	Skin::setToolButtonIcon(
		m_pNewLayerButton, sIconPath + "new.svg", layerInactiveColor
	);
	Skin::setToolButtonIcon(
		m_pReplaceLayerButton, sIconPath + "folder.svg", layerInactiveColor
	);
	Skin::setToolButtonIcon(
		m_pDuplicateLayerButton, sIconPath + "duplicate.svg", layerInactiveColor
	);
	Skin::setToolButtonIcon(
		m_pDeleteLayerButton, sIconPath + "bin.svg", layerInactiveColor
	);
	Skin::setToolButtonIcon(
		m_pEditLayerButton, sIconPath + "sample-editor.svg", layerInactiveColor
	);
}

void ComponentView::updateStyleSheet() {
	const auto pColorTheme = HydrogenApp::pPreferences()->getColorTheme();

	QColor iconColor;
	if ( HydrogenApp::pPreferences()->getInterfaceTheme()->m_iconColor ==
		 InterfaceTheme::IconColor::White ) {
		iconColor = Qt::white;
	} else {
		iconColor = Qt::black;
	}

	const QColor headerColor = Skin::toQColor( pColorTheme->m_componentEditor_componentColor );
	const QColor headerColorHover =
		headerColor.darker( Skin::nToolButtonHoveredScaling );
	const QColor headerColorPressed =
		headerColor.darker( Skin::nToolButtonCheckedScaling );
	const QColor headerSeparator = headerColor.lighter( 115 );
	const QColor headerTextColor =
		Skin::toQColor( pColorTheme->m_componentEditor_componentTextColor );
	const QColor borderHeaderLightColor = headerColor.lighter(
		Skin::nListBackgroundLightBorderScaling );
	const QColor borderHeaderDarkColor = headerColor.darker(
		Skin::nListBackgroundDarkBorderScaling );

	const QColor layerColor = Skin::toQColor( pColorTheme->m_componentEditor_layerColor );
	const QColor layerTextColor = Skin::toQColor( pColorTheme->m_componentEditor_layerTextColor );
	const QColor borderLayerLightColor = layerColor.lighter(
		Skin::nListBackgroundLightBorderScaling );
	const QColor borderLayerDarkColor = layerColor.darker(
		Skin::nListBackgroundDarkBorderScaling );

	QString sStyleSheet;
	if ( m_bIsExpanded ) {
		sStyleSheet.append( QString(
			"\
QWidget#HeaderWidget { \
    background-color: %1; \
    border-top: 1px solid %2; \
    border-left: 1px solid %2; \
    border-right: 1px solid %3; \
    border-bottom: none; \
} \
QWidget#ComponentWidget, \
QWidget#LayerWidget { \
    background-color: %4; \
    border-left: 1px solid %5; \
    border-right: 1px solid %6; \
} \
QWidget#ComponentWidget { \
    border-bottom: 1px solid %6; \
} \
QWidget#LayerWidget { \
    border-top: 1px solid %5; \
    border-bottom: 2px solid %6; \
} \
QWidget#SeparatorComponent { \
    background-color: %1; \
    border-left: 1px solid %2; \
    border-right: 1px solid %3; \
} \
QWidget#SeparatorToolBarComponent { \
    border-top: 1px solid %7; \
} \
" )
								.arg( headerColor.name() )
								.arg( borderHeaderLightColor.name() )
								.arg( borderHeaderDarkColor.name() )
								.arg( layerColor.name() )
								.arg( borderLayerLightColor.name() )
								.arg( borderLayerDarkColor.name() )
								.arg( headerSeparator.name() ) );
}
	else {
		// LayerWidget won't be visible.
		sStyleSheet.append( QString( "\
QWidget#HeaderWidget { \
    background-color: %1; \
    border-top: 1px solid %2; \
    border-left: 1px solid %2; \
    border-right: 1px solid %3; \
    border-bottom: 1px solid %3; \
}" )
							.arg( headerColor.name() )
							.arg( borderHeaderLightColor.name() )
							.arg( borderHeaderDarkColor.name() ) );
	}

	sStyleSheet.append( QString( "\
ClickableLabel#ComponentName {	\
    background-color: %1; \
} \
QPushButton#ShowLayersBtn {\
    background-color: %1; \
} \
QPushButton#ShowLayersBtn:hover {\
    background-color: %3; \
    border: 1px solid %5; \
} \
QPushButton#ShowLayersBtn:pressed {\
    background-color: %4; \
    border: 1px solid %5; \
} \
QWidget#LayerButtonWidget, \
QWidget#LayerPropWidget, \
QWidget#SampleSelectionWidget { \
    background-color: %2; \
} \
ClickableLabel#LayerPitchLabel, \
ClickableLabel#LayerPitchCoarseLabel, \
ClickableLabel#LayerPitchFineLabel, \
ClickableLabel#LayerGainLabel, \
ClickableLabel#SampleSelectionLabel { \
    background-color: %2; \
} \
QWidget#LayerButtonContainer, QWidget#ComponentButtonContainer {\
    background: #000; \
    border-radius: 3px; \
} \
" )
							.arg( headerColor.name() )
							.arg( layerColor.name() )
							.arg( headerColorHover.name() )
							.arg( headerColorPressed.name() )
							.arg( iconColor.name() ) );

	if ( m_bIsCurrent ) {
		// Shortcuts of the component editor act on the current component.
		sStyleSheet.append(
			QString( "\
QWidget#HeaderWidget { \
    border: 1px solid %1; \
}" )
				.arg( Skin::toQColor( pColorTheme->m_highlightColor ).name() )
		);
	}

	setStyleSheet( sStyleSheet );

	m_pComponentNameLbl->setColor( headerTextColor );
	m_pSampleSelectionLbl->setColor( layerTextColor );
	m_pLayerPitchLbl->setColor( layerTextColor );
	m_pLayerPitchCoarseLbl->setColor( layerTextColor );
	m_pLayerPitchFineLbl->setColor( layerTextColor );

	m_pComponentMuteBtn->setDefaultBackgroundColor( headerColor );
	m_pComponentSoloBtn->setDefaultBackgroundColor( headerColor );
	m_pLayerMuteBtn->setDefaultBackgroundColor( layerColor );
	m_pLayerSoloBtn->setDefaultBackgroundColor( layerColor );

	Skin::setToolBarStyle( m_pToolBarComponent, headerColor, false );
	Skin::setToolBarStyle( m_pToolBarLayer, layerColor, false );
	m_pToolBarComponent->setStyleSheet(
		m_pToolBarComponent->styleSheet().append(
			QString( "\
QToolBar {\
    border-left: 1px solid %1; \
    border-right: 1px solid %2; \
    border-bottom: 1px solid %2; \
}" )
				.arg( borderHeaderLightColor.name() )
				.arg( borderHeaderDarkColor.name() )
		)
	);
}

void ComponentView::updateView()
{
	updateActivation();

	if ( m_pComponent != nullptr ) {
		m_pComponentNameLbl->setText( m_pComponent->getName() );
		m_pComponentMuteBtn->setChecked( m_pComponent->getIsMuted() );
		m_pComponentSoloBtn->setChecked( m_pComponent->getIsSoloed() );
		m_pComponentGainRotary->setValue(
			m_pComponent->getGain(), false, Event::Trigger::Suppress
		);

		switch ( m_pComponent->getSelection() ) {
			case InstrumentComponent::Selection::RoundRobin:
				m_pSampleSelectionCombo->setCurrentIndex( 1 );
				break;
			case InstrumentComponent::Selection::Random:
				m_pSampleSelectionCombo->setCurrentIndex( 2 );
				break;
			case InstrumentComponent::Selection::Velocity:
			default:
				m_pSampleSelectionCombo->setCurrentIndex( 0 );
				break;
		}

		if ( m_nSelectedLayer >= 0 ) {
			const auto pLayer = m_pComponent->getLayer( m_nSelectedLayer );

			if ( pLayer != nullptr ) {
				m_pLayerMuteBtn->setChecked( pLayer->getIsMuted() );
				m_pLayerSoloBtn->setChecked( pLayer->getIsSoloed() );

				// Layer GAIN
				m_pLayerGainRotary->setValue(
					pLayer->getGain(), false, Event::Trigger::Suppress
				);

				// Layer PITCH
				//
				// For most X.5 values we prefer to round the digit before
				// point up and set the fine value to -0.5. But this is not
				// possible for the maximum value and we have to ensure not
				// to introduce sudden jumps in the fine pitch rotary.
				float fCoarseLayerPitch;
				if ( ( m_pLayerPitchFineRotary->getValue() == 50 &&
					   pLayer->getPitchOffset() -
							   trunc( pLayer->getPitchOffset() ) ==
						   0.5 ) ||
					 pLayer->getPitchOffset() ==
						 Instrument::fPitchOffsetMaximum ) {
					fCoarseLayerPitch = trunc( pLayer->getPitchOffset() );
				}
				else if ( m_pLayerPitchFineRotary->getValue() == -50 &&
						  trunc( pLayer->getPitchOffset() ) -
						  pLayer->getPitchOffset() == 0.5 ) {
					fCoarseLayerPitch = ceil( pLayer->getPitchOffset() );
				}
				else {
					fCoarseLayerPitch = round( pLayer->getPitchOffset() );
				}

				const float fFineLayerPitch =
					pLayer->getPitchOffset() - fCoarseLayerPitch;
				m_pLayerPitchCoarseRotary->setValue(
					fCoarseLayerPitch, false, Event::Trigger::Suppress
				);
				m_pLayerPitchFineRotary->setValue(
					fFineLayerPitch * 100, false, Event::Trigger::Suppress
				);

				m_pLayerWaveDisplay->setLayer( pLayer );
			}
		}
	}

	updatePitchDisplay();
	m_pLayerPreview->update();
}

void ComponentView::accountForScrollbar( bool bScrollBarVisible )
{
	m_pVBoxMainLayout->setContentsMargins(
		0, 0, bScrollBarVisible ? Skin::nScrollBarWidth : 0, 0
	);
	m_pSeparatorLayout->setContentsMargins(
		0, 0, bScrollBarVisible ? Skin::nScrollBarWidth : 0, 0
	);

	// We have to adjust those widgets manually which render their whole content
	// and do not have a Qt child widget that could claim the available space.
	const int nNewWidth = Rack::nWidth - ComponentView::nMargin * 2 -
						  ( bScrollBarVisible ? Skin::nScrollBarWidth : 0 );
	m_pLayerPreview->setFixedWidth( nNewWidth );
}

int ComponentView::getExpandedHeight() const
{
    // We show at least one empty layer.
	int nLayers = 1;
	if ( m_pComponent != nullptr && m_pComponent->getLayers().size() > 1 ) {
        nLayers = m_pComponent->getLayers().size();
	};
	return ComponentView::nVerticalSpacing * 4 + ComponentView::nHeaderHeight +
		   ComponentView::nToolBarHeight * 2 + LayerPreview::nHeader +
		   LayerPreview::nBorder + LayerPreview::nLayerHeight * nLayers +
		   ComponentView::nWaveDisplayHeight + Rotary::nHeight +
           ComponentView::nSampleSelectionHeight +
		   ComponentView::nLabelHeight + ComponentView::nMargin * 2;
}

void ComponentView::expand() {
	if ( m_bIsExpanded ) {
		return;
	}

	m_bIsExpanded = true;
	updateIcons();
	updateVisibility();
}

void ComponentView::collapse() {
	if ( ! m_bIsExpanded ) {
		return;
	}

	m_bIsExpanded = false;
    updateIcons();
	updateVisibility();
}

void ComponentView::deleteComponent() {
	auto pHydrogenApp = HydrogenApp::get_instance();
	const auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
	if ( pInstrument == nullptr ) {
		return;
	}

	if ( pInstrument->getComponents()->size() <= 1 ) {
		ERRORLOG( "There is just a single component remaining. This one can not be deleted." );
		return;
	}

	if ( m_pComponent == nullptr ) {
		return;
	}
	const auto pCommonStrings = pHydrogenApp->getCommonStrings();

	const auto sName = m_pComponent->getName();

	auto pNewInstrument = std::make_shared<Instrument>( pInstrument );
	pNewInstrument->removeComponent( pInstrument->index( m_pComponent ) );

	pHydrogenApp->pushUndoCommand(
		new SE_replaceInstrumentAction(
			pNewInstrument, pInstrument,
			SE_replaceInstrumentAction::Type::DeleteComponent, sName ) );
	pHydrogenApp->showStatusBarMessage(
		QString( "%1 [%2]" ).arg( pCommonStrings->getActionDeleteComponent() )
		.arg( sName ) );
}

void ComponentView::replaceLayer( int nLayer, const QString& sInputSamplePath )
{
	auto pHydrogenApp = HydrogenApp::get_instance();
	auto pHydrogen = HydrogenApp::pHydrogen();
	const auto pInstrument = pHydrogen->getSelectedInstrument();
	if ( m_pComponent == nullptr || pInstrument == nullptr ) {
		return;
	}
	auto pLayer = m_pComponent->getLayer( nLayer );
	if ( pLayer == nullptr ) {
		ERRORLOG( QString( "Unable to obtain layer [%1]" ).arg( nLayer ) );
		return;
	}

	if ( !sInputSamplePath.isEmpty() &&
		 !Filesystem::fileExists( sInputSamplePath ) ) {
		ERRORLOG( QString( "Invalid input file [%1]" ).arg( sInputSamplePath )
		);
		return;
	}

	bool bAutoVelocity = false;
	bool bRenameComponent = false;
	bool bRenameInstrument = false;
    QString sNewSamplePath( sInputSamplePath );
    if ( sNewSamplePath.isEmpty() ) {
		QString sSamplePath;
		auto pSample = pLayer->getSample();
		if ( pSample != nullptr && !pSample->getFilePath().isEmpty() ) {
			sSamplePath = pSample->getFilePath();
		}
		else {
			sSamplePath = pLayer->getFallbackSampleFileName();
		}

		QFileInfo fileInfo( pSample->getFilePath() );
		const auto sDir = fileInfo.absoluteDir().absolutePath();
		const auto sFileName = fileInfo.absoluteFilePath();

		auto pFileBrowser =
			new AudioFileBrowser( nullptr, false, true, sDir, sFileName );
		// The first two elements of this list will indicate whether the user
		// has checked the additional options.
		QStringList selectedFiles;

		if ( DialogProvider::exec( pFileBrowser ) == QDialog::Accepted ) {
			selectedFiles = pFileBrowser->getSelectedFiles();

			if ( sDir != pFileBrowser->getSelectedDirectory() ) {
				HydrogenApp::pPreferences()->setLastOpenLayerDirectory(
					pFileBrowser->getSelectedDirectory()
				);
			}
		}

		bRenameComponent = pFileBrowser->useFileNameAsComponentName();
		bRenameInstrument = pFileBrowser->useFileNameAsInstrumentName();
		bAutoVelocity = pFileBrowser->useVelocityAdjustment();

		delete pFileBrowser;

		if ( selectedFiles.isEmpty() ) {
			return;
		}

		sNewSamplePath = selectedFiles[0];
	}

	auto pNewInstrument = std::make_shared<Instrument>( pInstrument );
	auto pNewComponent =
		pNewInstrument->getComponent( pInstrument->index( m_pComponent ) );
	if ( pNewComponent == nullptr ) {
		ERRORLOG( "Hiccup while looking up component" );
		return;
	}

	auto pNewSample = Sample::load( sNewSamplePath );
	auto pNewLayer = pNewComponent->getLayer( nLayer );
	if ( pNewLayer == nullptr ) {
		ERRORLOG( QString( "Unable to obtain new layer [%1]" ).arg( nLayer ) );
		return;
	}

	pNewInstrument->setSample(
		pNewComponent, pNewLayer, pNewSample, Event::Trigger::Default, HydrogenApp::pHydrogen() );

	auto sCleanedFileName = sNewSamplePath.section( '/', -1 );
	sCleanedFileName.replace( "." + sCleanedFileName.section( '.', -1 ), "" );

	// The user choose to rename the instrument according to the (last) filename
	// of the selected sample.
	if ( bRenameInstrument && !sCleanedFileName.isEmpty() ) {
		pNewInstrument->setName( sCleanedFileName );

		pHydrogenApp->showStatusBarMessage(
			QString( "%1 [%2] -> [%3]" )
				.arg( pHydrogenApp->getCommonStrings()
						  ->getActionRenameInstrument() )
				.arg( pInstrument->getName() )
				.arg( sCleanedFileName )
		);
	}
	if ( bRenameComponent ) {
		pNewComponent->setName( sCleanedFileName );

		pHydrogenApp->showStatusBarMessage(
			QString( "%1 [%2] -> [%3]" )
				.arg(
					pHydrogenApp->getCommonStrings()->getActionRenameComponent()
				)
				.arg( pNewComponent->getName() )
				.arg( sCleanedFileName )
		);
	}

	// set automatic velocity
	if ( bAutoVelocity ) {
		pNewComponent->setAutoVelocity();
	}

	setSelectedLayer( nLayer );

	pHydrogenApp->pushUndoCommand( new SE_replaceInstrumentAction(
		pNewInstrument, pInstrument,
		SE_replaceInstrumentAction::Type::ReplaceLayer, sNewSamplePath
	) );
}

void ComponentView::setComponent(
	std::shared_ptr<H2Core::InstrumentComponent> pComponent
)
{
	if ( m_pComponent != pComponent ) {
		m_pComponent = pComponent;
	}
	m_nSelectedLayer = std::clamp(
		m_nSelectedLayer, 0,
		static_cast<int>(
			m_pComponent != nullptr ? m_pComponent->getLayers().size() - 1 : 0
		)
	);

	m_pLayerPreview->updatePreview();

	// if there is just a single component left, we must not allow deleting it.
	const auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
	if ( pInstrument == nullptr ) {
		return;
	}
	m_pDeleteComponentButton->setEnabled(
		pInstrument->getComponents()->size() > 1
	);
}

void ComponentView::setLayers(
	QStringList filePaths,
	bool bRenameComponent,
	bool bRenameInstrument,
	bool bAutoVelocity
)
{
	if ( m_pComponent == nullptr ) {
        return;
	}

	const auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
	if ( pInstrument == nullptr ) {
		return;
	}
	QString sLastCleanedFileName;

	auto pNewInstrument = std::make_shared<Instrument>( pInstrument );
	auto pNewComponent =
		pNewInstrument->getComponent( pInstrument->index( m_pComponent ) );
	if ( pNewComponent == nullptr ) {
		ERRORLOG( "Hiccup while looking up component" );
		return;
	}

	if ( filePaths.size() == 0 ) {
		ERRORLOG( "No paths supplied" );
		return;
	}

	QStringList newLayersPaths;
	for ( const auto& ssPath : filePaths ) {
		auto pNewSample = Sample::load( ssPath );
		if ( pNewSample == nullptr ) {
			ERRORLOG( QString( "Failed to load [%1]" ).arg( ssPath ) );
			continue;
		}
		newLayersPaths << ssPath;

		if ( m_nSelectedLayer == -1 ||
             m_nSelectedLayer >= m_pComponent->getLayers().size() ) {
            // No layer selected or just an empty one is shown. Appending the
            // new one.
            m_nSelectedLayer = m_pComponent->getLayers().size() - 1;
		}
        else {
			++m_nSelectedLayer;
        }

		const auto pNewLayer =
			std::make_shared<H2Core::InstrumentLayer>( pNewSample );

		pNewInstrument->addLayer(
			pNewComponent, pNewLayer, m_nSelectedLayer, Event::Trigger::Default, HydrogenApp::pHydrogen() );

		if ( bRenameInstrument || bRenameComponent ) {
			sLastCleanedFileName = ssPath.section( '/', -1 );
			sLastCleanedFileName.replace(
				"." + sLastCleanedFileName.section( '.', -1 ), ""
			);
		}

		// set automatic velocity
		if ( bAutoVelocity ) {
			pNewComponent->setAutoVelocity();
		}
	}

    auto pHydrogenApp = HydrogenApp::get_instance();
	// The user choose to rename the instrument according to the (last) filename
	// of the selected sample.
	if ( bRenameInstrument && !sLastCleanedFileName.isEmpty() ) {
		pNewInstrument->setName( sLastCleanedFileName );

		pHydrogenApp->showStatusBarMessage(
			QString( "%1 [%2] -> [%3]" )
				.arg( pHydrogenApp->getCommonStrings()
						  ->getActionRenameInstrument() )
				.arg( pInstrument->getName() )
				.arg( sLastCleanedFileName )
		);
	}
	if ( bRenameComponent && !sLastCleanedFileName.isEmpty() ) {
		pNewComponent->setName( sLastCleanedFileName );

		pHydrogenApp->showStatusBarMessage(
			QString( "%1 [%2] -> [%3]" )
				.arg( pHydrogenApp->getCommonStrings()
						  ->getActionRenameComponent() )
				.arg( pInstrument->getName() )
				.arg( sLastCleanedFileName )
		);
	}

	pHydrogenApp->pushUndoCommand( new SE_replaceInstrumentAction(
		pNewInstrument, pInstrument, SE_replaceInstrumentAction::Type::AddLayer,
		newLayersPaths.join( " " )
	) );
}

void ComponentView::updateActivation() {
	if ( m_pComponent != nullptr ) {
		m_pComponentMuteBtn->setIsActive( true );
		m_pComponentSoloBtn->setIsActive( true );
		m_pComponentGainRotary->setIsActive( true );
	}
	else {
		m_pComponentNameLbl->setText( "" );
		m_pComponentMuteBtn->setIsActive( false );
		m_pComponentSoloBtn->setIsActive( false );
		m_pComponentGainRotary->setIsActive( false );
	}

	std::shared_ptr<InstrumentLayer> pLayer = nullptr;
	if ( m_pComponent != nullptr && m_nSelectedLayer >= 0 ) {
		pLayer = m_pComponent->getLayer( m_nSelectedLayer );
	}

	if ( pLayer != nullptr ) {
		m_pLayerMuteBtn->setIsActive( true );
		m_pLayerSoloBtn->setIsActive( true );
		m_pLayerGainRotary->setIsActive( true );
		m_pLayerPitchCoarseRotary->setIsActive( true );
		m_pLayerPitchFineRotary->setIsActive( true );

		m_pReplaceLayerButton->setEnabled( true );
		m_pDuplicateLayerButton->setEnabled( true );
		m_pDeleteLayerButton->setEnabled( true );
		m_pEditLayerButton->setEnabled( pLayer->getSample() != nullptr );

		m_pLayerWaveDisplay->setLayer( pLayer );
	}
	else {
		m_pLayerMuteBtn->setChecked( false );
		m_pLayerMuteBtn->setIsActive( false );
		m_pLayerSoloBtn->setChecked( false );
		m_pLayerSoloBtn->setIsActive( false );
		m_pLayerGainRotary->setIsActive( false );

		// Layer PITCH
		m_pLayerPitchCoarseRotary->setIsActive( false );
		m_pLayerPitchFineRotary->setIsActive( false );
		m_pLayerPitchLCD->setText( "" );

		m_pReplaceLayerButton->setEnabled( false );
		m_pDuplicateLayerButton->setEnabled( false );
		m_pDeleteLayerButton->setEnabled( false );
		m_pEditLayerButton->setEnabled( false );

		m_pLayerWaveDisplay->setLayer( nullptr );
	}
}

void ComponentView::updatePitchDisplay()
{
	if ( m_pComponent != nullptr && m_nSelectedLayer >= 0 &&
		 m_pComponent->getLayer( m_nSelectedLayer ) != nullptr ) {
		const QString sNewPitch = QString( "%1" ).arg(
			m_pComponent->getLayer( m_nSelectedLayer )->getPitchOffset(), -2, 'f', 2,
			'0'
		);
		if ( m_pLayerPitchLCD->text() != sNewPitch ) {
			m_pLayerPitchLCD->setText( sNewPitch );
		}
	}
	else {
		m_pLayerPitchLCD->setText( "" );
	}
}

void ComponentView::updateVisibility()
{
	m_pComponentWidget->setVisible( m_bIsExpanded );
	m_pLayerWidget->setVisible( m_bIsExpanded );
	m_pToolBarComponent->setVisible( m_bIsExpanded );
	updateStyleSheet();
}

void ComponentView::waveDisplayDoubleClicked( QWidget* pRef ) {
	if ( m_pComponent == nullptr ) {
		return;
	}
			
	auto pLayer = m_pComponent->getLayer( m_nSelectedLayer );
	if ( pLayer != nullptr ) {
		showSampleEditor();
	}
	else {
		addNewLayer();
	}
}

void ComponentView::showSampleEditor() {
	if ( m_pComponent == nullptr ) {
		return;
	}
	auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
	if ( pInstrument == nullptr ) {
		return;
	}

	auto pLayer = m_pComponent->getLayer( m_nSelectedLayer );
	if ( pLayer == nullptr || pLayer->getSample() == nullptr ) {
		return;
	}

	auto pHydrogenApp = HydrogenApp::get_instance();
	pHydrogenApp->showSampleEditor( pLayer, m_pComponent, pInstrument );
}

void ComponentView::removeLayerButtonClicked() {
	if ( m_pComponent == nullptr ) {
		return;
	}

	auto pHydrogenApp = HydrogenApp::get_instance();

	const auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
	if ( pInstrument == nullptr ) {
		return;
	}
	auto pNewInstrument = std::make_shared<Instrument>( pInstrument );
	auto pNewComponent = pNewInstrument->getComponent(
		pInstrument->index( m_pComponent ) );
	if ( pNewComponent == nullptr ) {
		ERRORLOG( "Hiccup while looking up component" );
		return;
	}

	auto pLayer = m_pComponent->getLayer( m_nSelectedLayer );
	if ( pLayer == nullptr ) {
		// Nothing to remove
		return;
	}
	const QString sLayerName = pLayer->getSample() != nullptr ?
		pLayer->getSample()->getFileName() : "nullptr";

	pNewInstrument->removeLayer(
		pNewComponent, m_nSelectedLayer, Event::Trigger::Default, HydrogenApp::pHydrogen() );

	pHydrogenApp->pushUndoCommand( new SE_replaceInstrumentAction(
		pNewInstrument, pInstrument,
		SE_replaceInstrumentAction::Type::DeleteLayer, sLayerName
	) );
}

void ComponentView::addNewLayer()
{
	if ( m_pComponent == nullptr ) {
		return;
	}

	auto pHydrogenApp = HydrogenApp::get_instance();

	QString sPath =
		HydrogenApp::pPreferences()->getLastOpenLayerDirectory();
	const QString sFileName = "";
	if ( !Filesystem::dirReadable( sPath, false ) ) {
		sPath = QDir::homePath();
	}

	auto pFileBrowser =
		new AudioFileBrowser( nullptr, true, true, sPath, sFileName );
	// The first two elements of this list will indicate whether the user has
	// checked the additional options.
	QStringList selectedFiles;

	if ( DialogProvider::exec( pFileBrowser ) == QDialog::Accepted ) {
		selectedFiles = pFileBrowser->getSelectedFiles();

		if ( sPath != pFileBrowser->getSelectedDirectory() ) {
			HydrogenApp::pPreferences()->setLastOpenLayerDirectory(
				pFileBrowser->getSelectedDirectory()
			);
		}
	}

	const auto bUseVelocityAdjustment = pFileBrowser->useVelocityAdjustment();
	const auto bRenameComponent = pFileBrowser->useFileNameAsComponentName();
	const auto bRenameInstrument = pFileBrowser->useFileNameAsInstrumentName();

	delete pFileBrowser;

	if ( selectedFiles.isEmpty() ) {
		return;
	}

	setLayers(
		selectedFiles, bRenameComponent, bRenameInstrument,
		bUseVelocityAdjustment
	);
}

void ComponentView::sampleSelectionChanged( int selected ) {
	 if ( m_pComponent == nullptr ) {
		 return;
	 }

	 if ( m_pSampleSelectionCombo->count() < 3 ) {
		 // We flushed the widget while disabling the ComponentView and are
		 // in the process of refilling it.
		 return;
	 }

	InstrumentComponent::Selection selection;
	if ( selected == 0 ) {
		selection = InstrumentComponent::Selection::Velocity;
	}
	else if ( selected == 1 ) {
		selection = InstrumentComponent::Selection::RoundRobin;
	}
	else if ( selected == 2 ) {
		selection = InstrumentComponent::Selection::Random;
	}
	else {
		return;
	}

	int nInstrument, nComponent;
	if ( ! resolveIndices( nInstrument, nComponent ) ) {
		return;
	}
	pushComponentUndo( nInstrument, nComponent,
		SE_setComponentPropertyAction::Property::Selection, "sampleSelection",
		static_cast<float>( static_cast<int>( m_pComponent->getSelection() ) ),
		static_cast<float>( static_cast<int>( selection ) ) );
}

void ComponentView::setupSampleSelectionCombo() {
	m_pSampleSelectionCombo->clear();
	/*: Sample selection algorithm available in the instrument editor */
	m_pSampleSelectionCombo->addItem( tr( "First in Velocity" ) );
	/*: Sample selection algorithm available in the instrument editor */
	m_pSampleSelectionCombo->addItem( tr( "Round Robin" ) );
	m_pSampleSelectionCombo->addItem(
		HydrogenApp::get_instance()->getCommonStrings()->getRandom() );
}
