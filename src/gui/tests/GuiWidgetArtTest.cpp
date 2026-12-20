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
#include "GuiWidgetArtTest.h"

#include <core/Basics/Drumkit.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentComponent.h>
#include <core/Basics/InstrumentLayer.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Song.h>
#include <core/Hydrogen.h>
#include <core/Object.h>
#include <core/Preferences/Preferences.h>
#include <core/Preferences/Theme.h>

#include "HydrogenApp.h"
#include "Rack/ComponentEditor/ComponentEditor.h"
#include "Rack/ComponentEditor/ComponentView.h"
#include "Rack/ComponentEditor/LayerPreview.h"
#include "Skin.h"
#include "Widgets/Fader.h"
#include "Widgets/LED.h"
#include "Widgets/Rotary.h"

#include <QApplication>
#include <QImage>
#include <QToolButton>
#include <QSvgRenderer>

#include <set>

namespace {
template <typename T>
std::vector<T*> allWidgetsOf()
{
	std::vector<T*> widgets;
	for ( auto* pWidget : QApplication::allWidgets() ) {
		if ( auto* pCast = dynamic_cast<T*>( pWidget ) ) {
			widgets.push_back( pCast );
		}
	}
	return widgets;
}

std::string toString( const QSizeF& size )
{
	return QString( "%1x%2" )
		.arg( size.width() )
		.arg( size.height() )
		.toStdString();
}

std::string toString( const QRectF& rect )
{
	return QString( "(%1, %2) %3x%4" )
		.arg( rect.x() )
		.arg( rect.y() )
		.arg( rect.width() )
		.arg( rect.height() )
		.toStdString();
}

std::vector<Fader*> allFaders()
{
	const auto faders = allWidgetsOf<Fader>();
	std::set<Fader::Type> types;
	for ( const auto* pFader : faders ) {
		types.insert( pFader->getType() );
	}
	// Without all three kinds the tests below would pass vacuously.
	CPPUNIT_ASSERT_EQUAL( std::size_t( 3 ), types.size() );
	return faders;
}
}  // namespace

void GuiWidgetArtTest::testFaderImagesHaveWidgetSize()
{
	___INFOLOG( "" );

	for ( const auto* pFader : allFaders() ) {
		const QString sBackground = Fader::backgroundPath( pFader->getType() );
		QSvgRenderer background( sBackground );
		CPPUNIT_ASSERT_MESSAGE(
			sBackground.toStdString(), background.isValid()
		);
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sBackground.toStdString(), toString( QSizeF( pFader->size() ) ),
			toString( QSizeF( background.defaultSize() ) )
		);

		const QString sKnob = Fader::knobPath( pFader->getType() );
		QSvgRenderer knob( sKnob );
		CPPUNIT_ASSERT_MESSAGE( sKnob.toStdString(), knob.isValid() );
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sKnob.toStdString(), toString( pFader->knobRect( 0 ).size() ),
			toString( QSizeF( knob.defaultSize() ) )
		);
	}

	___INFOLOG( "passed" );
}

void GuiWidgetArtTest::testFaderKnobStaysInsideWidget()
{
	___INFOLOG( "" );

	for ( const auto* pFader : allFaders() ) {
		const QRectF widgetRect( pFader->rect() );
		for ( const float fValue : { 0.0f, 0.5f, 1.0f } ) {
			const QRectF knobRect = pFader->knobRect( fValue );
			CPPUNIT_ASSERT_MESSAGE(
				toString( knobRect ) + " outside of " + toString( widgetRect ),
				widgetRect.contains( knobRect )
			);
		}
	}

	___INFOLOG( "passed" );
}

void GuiWidgetArtTest::testMasterFaderKnobIsCentredOnTrack()
{
	___INFOLOG( "" );

	int nMasterFaders = 0;
	for ( const auto* pFader : allFaders() ) {
		if ( pFader->getType() != Fader::Type::Master ) {
			continue;
		}
		++nMasterFaders;
		CPPUNIT_ASSERT_DOUBLES_EQUAL(
			28.5, pFader->knobRect( 0.5 ).center().x(), 1e-6
		);
	}
	CPPUNIT_ASSERT_EQUAL( 1, nMasterFaders );

	___INFOLOG( "passed" );
}

void GuiWidgetArtTest::testRotaryImagesHaveWidgetSize()
{
	___INFOLOG( "" );

	CPPUNIT_ASSERT( !allWidgetsOf<Rotary>().empty() );

	QSvgRenderer background( Rotary::backgroundPath() );
	CPPUNIT_ASSERT( background.isValid() );
	CPPUNIT_ASSERT_EQUAL(
		toString( QSizeF( Rotary::nWidth, Rotary::nHeight ) ),
		toString( QSizeF( background.defaultSize() ) )
	);

	QSvgRenderer knob( Rotary::knobPath() );
	CPPUNIT_ASSERT( knob.isValid() );
	CPPUNIT_ASSERT( knob.elementExists( "layer2" ) );
	const QRectF knobBounds = knob.boundsOnElement( "layer2" );
	CPPUNIT_ASSERT_DOUBLES_EQUAL(
		knobBounds.width(), knobBounds.height(), 1e-6
	);

	___INFOLOG( "passed" );
}

void GuiWidgetArtTest::testLedLayersCoverWidget()
{
	___INFOLOG( "" );

	const auto leds = allWidgetsOf<LED>();
	CPPUNIT_ASSERT( !leds.empty() );

	for ( const auto* pLed : leds ) {
		const QString sPath = LED::backgroundPath( pLed->size() );
		QSvgRenderer renderer( sPath );
		CPPUNIT_ASSERT_MESSAGE( sPath.toStdString(), renderer.isValid() );
		CPPUNIT_ASSERT_EQUAL_MESSAGE(
			sPath.toStdString(), toString( QSizeF( pLed->size() ) ),
			toString( QSizeF( renderer.defaultSize() ) )
		);
		for ( const QString& sLayer : { "layer1", "layer2" } ) {
			CPPUNIT_ASSERT_MESSAGE(
				sPath.toStdString() + " " + sLayer.toStdString(),
				renderer.elementExists( sLayer )
			);
			CPPUNIT_ASSERT_EQUAL_MESSAGE(
				sPath.toStdString() + " " + sLayer.toStdString(),
				toString( renderer.viewBoxF() ),
				toString( renderer.boundsOnElement( sLayer ) )
			);
		}
	}

	___INFOLOG( "passed" );
}

void GuiWidgetArtTest::testToolButtonIconsAreSharp()
{
	___INFOLOG( "" );

	const QString sIcon = Skin::getSvgImagePath() + "/icons/black/drum.svg";
	struct Case {
		QSize buttonSize;
		int nIconLength;
	};
	// The pattern editor's buttons have room for 22 px; the song editor's
	// lower ones do not, and get the largest icon that fits.
	for ( const auto& c : { Case{ QSize( 32, 26 ), 22 },
							Case{ QSize( 32, 23 ), 21 } } ) {
		QToolButton button;
		button.setFixedSize( c.buttonSize );
		Skin::setToolButtonIcon( &button, sIcon, Qt::gray );

		const QSize iconSize( c.nIconLength, c.nIconLength );
		CPPUNIT_ASSERT_EQUAL(
			toString( QSizeF( iconSize ) ),
			toString( QSizeF( button.iconSize() ) )
		);
		for ( const auto mode : { QIcon::Normal, QIcon::Disabled } ) {
			const auto sizes = button.icon().availableSizes( mode );
			for ( const int nScale : { 1, 2 } ) {
				CPPUNIT_ASSERT_MESSAGE(
					toString( QSizeF( iconSize * nScale ) ) + " missing",
					sizes.contains( iconSize * nScale )
				);
			}
		}
	}

	___INFOLOG( "passed" );
}

void GuiWidgetArtTest::testLayerPreviewHeaderHasNoGaps()
{
	___INFOLOG( "" );

	// The first component of the test song's first instrument holds several
	// layers which together cover the whole velocity range.
	const auto pComponent = helper()
								->getSong()
								->getDrumkit()
								->getInstruments()
								->get( 0 )
								->getComponents()
								->at( 0 );
	int nLayers = 0;
	float fCovered = 0;
	for ( const auto& pLayer : pComponent->getLayers() ) {
		if ( pLayer != nullptr ) {
			++nLayers;
			fCovered = std::max( fCovered, pLayer->getEndVelocity() );
		}
	}
	CPPUNIT_ASSERT( nLayers > 1 );
	CPPUNIT_ASSERT_DOUBLES_EQUAL( 1.0, fCovered, 1e-6 );

	HydrogenApp::pEngine()->setSelectedInstrumentNumber(
		0, H2Core::Event::Trigger::Default
	);
	helper()->waitForEvents();
	auto pEditor = helper()->getHydrogenApp()->getComponentEditor();
	pEditor->setCurrentComponent( 0 );
	auto pView = pEditor->getComponentViews()[ 0 ];
	auto pPreview = pView->getLayerPreview();

	const QColor missingLayerColor = Skin::toQColor(
		HydrogenApp::pPreferences()->getColorTheme()->m_buttonRedColor
	);

	for ( int nLayer = 0; nLayer < nLayers; ++nLayer ) {
		pView->setSelectedLayer( nLayer );
		helper()->waitForEvents();
		for ( const int nScale : { 1, 2 } ) {
			QImage image( pPreview->size() * nScale, QImage::Format_ARGB32 );
			image.setDevicePixelRatio( nScale );
			image.fill( Qt::transparent );
			pPreview->render( &image );

			int nMissing = 0;
			QPoint first;
			for ( int y = 0; y < LayerPreview::nHeader * nScale; ++y ) {
				for ( int x = 0; x < image.width(); ++x ) {
					if ( image.pixelColor( x, y ) == missingLayerColor ) {
						if ( nMissing == 0 ) {
							first = QPoint( x, y );
						}
						++nMissing;
					}
				}
			}
			CPPUNIT_ASSERT_EQUAL_MESSAGE(
				QString( "layer %1 selected, %2x, first device pixel at "
						 "(%3, %4) of %5x%6" )
					.arg( nLayer )
					.arg( nScale )
					.arg( first.x() )
					.arg( first.y() )
					.arg( image.width() )
					.arg( image.height() )
					.toStdString(),
				0, nMissing
			);
		}
	}

	___INFOLOG( "passed" );
}
