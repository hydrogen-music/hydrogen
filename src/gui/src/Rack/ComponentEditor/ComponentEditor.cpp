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

#include "ComponentEditor.h"

#include <core/Basics/Drumkit.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentComponent.h>
#include <core/Basics/InstrumentLayer.h>
#include <core/Basics/Sample.h>
#include <core/Basics/Song.h>
#include <core/Hydrogen.h>

#include "ComponentView.h"
#include "../Rack.h"
#include "../../AudioFileBrowser/AudioFileBrowser.h"
#include <core/CommonStrings.h>
#include "../../Compatibility/MouseEvent.h"
#include "../../DialogProvider.h"
#include "../../HydrogenApp.h"
#include "../../UndoActions.h"

#include <algorithm>

using namespace H2Core;

ComponentEditor::ComponentEditor( QWidget* pParent )
	: QWidget( pParent )
	, m_nCurrentComponent( -1 )
	, m_currentInstrumentId( Instrument::EmptyId )
{
	setMinimumSize( Rack::nWidth,
					ComponentView::nHeaderHeight );
	setSizePolicy( QSizePolicy::Fixed, QSizePolicy::Preferred );
	setObjectName( "ComponentEditor" );

    auto pHydrogenApp = HydrogenApp::get_instance();
 	const auto pCommonStrings = pHydrogenApp->getCommonStrings();

	m_pComponentsWidget = new QWidget( this );
	m_pComponentsWidget->setSizePolicy(
		QSizePolicy::Fixed, QSizePolicy::Preferred );
	m_pComponentsWidget->setMinimumSize(
		Rack::nWidth, ComponentView::nHeaderHeight );
	m_pComponentsLayout = new QVBoxLayout();
	m_pComponentsLayout->setSpacing( 0 );
	m_pComponentsLayout->setContentsMargins( 0, 0, 0, 0 );
	m_pComponentsWidget->setLayout( m_pComponentsLayout );

	m_pScrollArea = new WidgetScrollArea( this );
	m_pScrollArea->setFocusPolicy( Qt::ClickFocus );
	m_pScrollArea->setFrameShape( QFrame::NoFrame );
	m_pScrollArea->setFixedWidth( Rack::nWidth );
	m_pScrollArea->setVerticalScrollBarPolicy( Qt::ScrollBarAsNeeded );
	m_pScrollArea->setHorizontalScrollBarPolicy(
		Qt::ScrollBarAlwaysOff);
	m_pScrollArea->setWidget( m_pComponentsWidget );
	m_pComponentsWidget->show();

	auto pMainLayout = new QVBoxLayout();
	pMainLayout->setSpacing( 0 );
	pMainLayout->setContentsMargins( 0, 0, 0, 0 );
	pMainLayout->addWidget( m_pScrollArea );
	setLayout( pMainLayout );

	updateComponents();
	updateStyleSheet();

    pHydrogenApp->addEventListener( this );
	connect( pHydrogenApp, &HydrogenApp::preferencesChanged,
			 this, &ComponentEditor::onPreferencesChanged );
}

ComponentEditor::~ComponentEditor() {
}

void ComponentEditor::updateColors() {
	for ( auto& ppComponentView : m_componentViews ) {
		ppComponentView->updateColors();
	}
}

void ComponentEditor::updateComponents() {
	auto pSong = HydrogenApp::pEngine()->getSong();
	const auto pDrumkit = pSong != nullptr ? pSong->getDrumkit() : nullptr;
	const auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
	const auto pCurrentDrumkit = m_pCurrentDrumkit.lock();
	const bool bSameInstrument =
		pInstrument != nullptr && pDrumkit != nullptr &&
		pCurrentDrumkit == pDrumkit &&
		pInstrument->getId() == m_currentInstrumentId;
	const auto nOldViews = m_componentViews.size();

	updateComponentViews();

	m_pCurrentDrumkit = pDrumkit;
	m_currentInstrumentId =
		pInstrument != nullptr ? pInstrument->getId() : Instrument::EmptyId;

	// Start over at the first component for another instrument and once
	// components were removed. We can not tell which one was removed.
	if ( !bSameInstrument || m_componentViews.size() < nOldViews ) {
		m_nCurrentComponent = 0;
	}
	setCurrentComponent( m_nCurrentComponent );
}

void ComponentEditor::updateComponentViews() {

	// We add a stretchable spacer item of zero height at the bottom. When
	// appending another widget we have to take remove it first and add another
	// one later on.
	bool bRequiresNewStretch = m_componentViews.size() == 0;
	auto handleStretch = [=]() {
		// In here we assume that there is just one stretch present.
		for ( int ii = 0; ii < m_pComponentsLayout->count(); ++ii ){
			if ( dynamic_cast<QSpacerItem*>(m_pComponentsLayout->itemAt( ii )) !=
				 nullptr ) {
				// Found the stretch
				m_pComponentsLayout->removeItem( m_pComponentsLayout->itemAt( ii ) );
				return true;
			}
		}
		return false;
	};

	const auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
	if ( pInstrument == nullptr || pInstrument->getComponents()->size() == 0 ) {
		// No components at all
		for ( auto& ppComponentView : m_componentViews ) {
			delete ppComponentView;
		}
		m_componentViews.clear();
		return;
	}

	int nnCount = 0;
	for ( const auto& ppComponent : *pInstrument ) {
		if ( ppComponent == nullptr ) {
			continue;
		}
		if ( nnCount < m_componentViews.size() ) {
			// Ensure the correct component is assigned to the view.
			m_componentViews[nnCount]->setComponent( ppComponent );
		}
		else {
			// Create a new view
			auto pNewView = new ComponentView( this, ppComponent );
			connect( pNewView, &ComponentView::expandedOrCollapsed, [=]() {
				updateSize();
			} );
			connect( pNewView, &ComponentView::pressed, [=]() {
				// Views are reused for other components. Their position
				// tells which one is pressed.
				const auto it = std::find(
					m_componentViews.begin(), m_componentViews.end(), pNewView
				);
				if ( it != m_componentViews.end() ) {
					setCurrentComponent(
						static_cast<int>( it - m_componentViews.begin() ) );
				}
			} );
			m_pComponentsLayout->addWidget( pNewView );
			m_componentViews.push_back( pNewView );
			if ( !bRequiresNewStretch ) {
				bRequiresNewStretch = handleStretch();
			}
		}
		++nnCount;
	}

	// Remove superfluous views
	while ( nnCount < m_componentViews.size() ) {
		delete m_componentViews[ m_componentViews.size() - 1 ];
		m_componentViews.pop_back();
	}

	if ( bRequiresNewStretch ) {
		m_pComponentsLayout->addStretch();
	}

	updateSize();
}

void ComponentEditor::updateIcons() {
	for ( auto& ppComponentView : m_componentViews ) {
		ppComponentView->updateIcons();
	}
}

void ComponentEditor::updateEditor() {
	for ( const auto& ppComponentView : m_componentViews ) {
		ppComponentView->updateView();
	}
}

void ComponentEditor::drumkitLoadedEvent() {
	updateComponents();
	updateEditor();
}

void ComponentEditor::instrumentLayerChangedEvent( int nId )
{
	const auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
	if ( pInstrument != nullptr &&
		 pInstrument->getId() == static_cast<Instrument::Id>( nId ) ) {
		updateComponents();
	}
}

void ComponentEditor::instrumentParametersChangedEvent(
	int nInstrumentNumber
)
{
	auto pSong = HydrogenApp::pEngine()->getSong();
	const auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();

	// Check if either this particular line or all lines should be updated.
	if ( pSong != nullptr && pSong->getDrumkit() != nullptr &&
		 pInstrument != nullptr && nInstrumentNumber != -1 &&
		 pInstrument !=
		 pSong->getDrumkit()->getInstruments()->get( nInstrumentNumber ) ) {
		// In case nInstrumentNumber does not belong to the currently
		// selected instrument we don't have to do anything.
	}
	else {
		updateEditor();
	}
}

void ComponentEditor::selectedInstrumentChangedEvent() {
	updateComponents();
	updateEditor();
}

void ComponentEditor::updateSongEvent( int nValue ) {
	// A new song got loaded
	if ( nValue == 0 ) {
		updateComponents();
		updateEditor();
	}
}

void ComponentEditor::updateStyleSheet() {
	setStyleSheet( QString( "QWidget#ComponentEditor {background-color: %1;}" )
				   .arg( HydrogenApp::pPreferences()->
						 getColorTheme()->m_windowColor.name() ) );

	for ( auto& ppComponentView : m_componentViews ) {
		ppComponentView->updateStyleSheet();
	}
}

ComponentView* ComponentEditor::getCurrentView() const {
	if ( m_nCurrentComponent < 0 ||
		 m_nCurrentComponent >= static_cast<int>( m_componentViews.size() ) ) {
		return nullptr;
	}
	return m_componentViews[ m_nCurrentComponent ];
}

void ComponentEditor::setCurrentComponent( int nComponent ) {
	const int nViews = static_cast<int>( m_componentViews.size() );
	m_nCurrentComponent =
		nViews > 0 ? std::clamp( nComponent, 0, nViews - 1 ) : -1;

	for ( int ii = 0; ii < nViews; ++ii ) {
		if ( m_componentViews[ ii ] != nullptr ) {
			m_componentViews[ ii ]->setIsCurrent( ii == m_nCurrentComponent );
		}
	}
}

void ComponentEditor::moveCurrentComponent( int nDelta ) {
	if ( m_nCurrentComponent < 0 ) {
		return;
	}
	setCurrentComponent( m_nCurrentComponent + nDelta );
	showCurrentView();
}

void ComponentEditor::showCurrentView() {
	auto pView = getCurrentView();
	if ( pView == nullptr ) {
		return;
	}
	if ( !pView->getIsExpanded() ) {
		pView->expand();
		updateSize();
	}
	m_pScrollArea->ensureWidgetVisible( pView );
}

void ComponentEditor::showLayer( int nComponent, int nLayer ) {
	// Another instrument selected reaches the editor by event only.
	updateComponents();
	setCurrentComponent( nComponent );
	showCurrentView();

	auto pView = getCurrentView();
	if ( pView == nullptr ) {
		return;
	}
	pView->setSelectedLayer( nLayer );
	pView->updateView();
}

void ComponentEditor::moveSelectedLayer( int nDelta ) {
	auto pView = getCurrentView();
	if ( pView == nullptr || pView->getComponent() == nullptr ) {
		return;
	}
	const int nLayers =
		static_cast<int>( pView->getComponent()->getLayers().size() );
	if ( nLayers == 0 ) {
		return;
	}
	const int nLayer =
		std::clamp( pView->getSelectedLayer() + nDelta, 0, nLayers - 1 );
	if ( nLayer != pView->getSelectedLayer() ) {
		pView->setSelectedLayer( nLayer );
		pView->updateView();
	}
}

void ComponentEditor::setVisible( bool bVisible )
{
    QWidget::setVisible( bVisible );
	updateSize();
}

void ComponentEditor::addComponent() {
	const auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
	if ( pInstrument == nullptr ) {
		return;
	}

	// Get initial set of layers for the new component.
	QString sPath = HydrogenApp::pPreferences()->getLastOpenLayerDirectory();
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

	auto pHydrogenApp = HydrogenApp::get_instance();
	const auto pCommonStrings = pHydrogenApp->getCommonStrings();

	auto pNewInstrument = std::make_shared<Instrument>( pInstrument );

	const auto pNewComponent = std::make_shared<InstrumentComponent>( "" );
	pNewInstrument->addComponent( pNewComponent );

	QStringList newLayersPaths;
	QString sLastCleanedFileName;
	for ( const auto& ssPath : selectedFiles ) {
		auto pNewSample = Sample::load( ssPath );
		if ( pNewSample == nullptr ) {
			ERRORLOG( QString( "Failed to load [%1]" ).arg( ssPath ) );
			continue;
		}
		newLayersPaths << ssPath;

		const auto pNewLayer =
			std::make_shared<H2Core::InstrumentLayer>( pNewSample );

		pNewInstrument->addLayer(
			pNewComponent, pNewLayer, -1, Event::Trigger::Default, HydrogenApp::pHydrogen() );

		if ( bRenameInstrument || bRenameComponent ) {
			sLastCleanedFileName = ssPath.section( '/', -1 );
			sLastCleanedFileName.replace(
				"." + sLastCleanedFileName.section( '.', -1 ), ""
			);
		}

		// set automatic velocity
		if ( bUseVelocityAdjustment ) {
			pNewComponent->setAutoVelocity();
		}
	}

	/*: Default name for a newly created instrument component. */
	const QString sNewComponentName =
		bRenameComponent ? sLastCleanedFileName : tr( "New Component" ) ;
	pNewComponent->setName( sNewComponentName );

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

	pHydrogenApp->pushUndoCommand( new SE_replaceInstrumentAction(
		pNewInstrument, pInstrument,
		SE_replaceInstrumentAction::Type::AddComponent, sNewComponentName
	) );
	pHydrogenApp->showStatusBarMessage(
		QString( "%1 [%2]" )
			.arg( pCommonStrings->getActionAddComponent() )
			.arg( sNewComponentName )
	);

	// Instant feedback
	updateEditor();
}

void ComponentEditor::onPreferencesChanged(
	const H2Core::Preferences::Changes& changes
)
{
	auto pPref = HydrogenApp::pPreferences();

	if ( changes & H2Core::Preferences::Changes::Colors ) {
		updateColors();
		updateStyleSheet();
	}
	if ( changes & H2Core::Preferences::Changes::AppearanceTab ) {
		updateIcons();
	}
	if ( changes & ( H2Core::Preferences::Changes::Font |
					 H2Core::Preferences::Changes::Colors ) ) {
		updateEditor();
	}
}

void ComponentEditor::updateSize() {
	int nNewHeight = 0;
	for ( const auto& ppView : m_componentViews ) {
		if ( ppView->getIsExpanded() ) {
			nNewHeight += ppView->getExpandedHeight();
		}
		else {
			nNewHeight += ComponentView::nHeaderHeight;
		}
	}

    m_pComponentsWidget->resize( width(), nNewHeight );

	int nMaxHeight;
	if ( ! HydrogenApp::pEngine()->isFullyOperational() ) {
        nMaxHeight = HydrogenApp::pPreferences()->getRackProperties().height - 30;
	}
	else {
        const auto pRack = HydrogenApp::get_instance()->getRack();
        nMaxHeight = pRack->height() - pRack->tabBar()->height();
	}

	resize( width(), std::min( nNewHeight, nMaxHeight ) );

    // Handle scroll bar visibility and width componensation programmatically
    // (in order to make the two show consistent behavior).
    const auto bShowScrollBar = nNewHeight > nMaxHeight;
	m_pScrollArea->setVerticalScrollBarPolicy(
		bShowScrollBar ? Qt::ScrollBarAlwaysOn : Qt::ScrollBarAlwaysOff
	);
	for ( auto& ppView : m_componentViews ) {
        ppView->accountForScrollbar( bShowScrollBar );
	}
}
