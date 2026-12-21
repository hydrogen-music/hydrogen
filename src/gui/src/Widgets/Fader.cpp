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

#include "Fader.h"

#include "../Compatibility/MouseEvent.h"
#include "../Skin.h"
#include "../HydrogenApp.h"
#include "../MainForm.h"
#include "MidiSenseWidget.h"

#include <QtGui>
#include <QtWidgets>

#include <core/Globals.h>
#include <core/Hydrogen.h>
#include <core/Preferences/Preferences.h>

Fader::Fader(
	QWidget* pParent,
	const QSize& size,
	const Type& type,
	const QString& sBaseToolTip,
	bool bUseIntSteps,
	bool bWithoutKnob,
	float fMin,
	float fMax
)
	: WidgetWithInput(
		  pParent,
		  bUseIntSteps,
		  sBaseToolTip,
		  1,  // nScrollSpeed
		  5,  // nScrollSpeedFast
		  fMin,
		  fMax
	  ),
	  m_type( type ),
	  m_bWithoutKnob( bWithoutKnob ),
	  m_fPeakValue_L( 0.01f ),
	  m_fPeakValue_R( 0.01f ),
	  m_fMinPeak( 0.01f ),
	  m_fMaxPeak( 1.0 )
{
	m_fDefaultValue = m_fMax;
	m_fValue = m_fDefaultValue;

	if ( !size.isEmpty() ) {
		adjustSize();
		setFixedSize( size );
	}
	else if ( type == Type::Horizonal ) {
		setMinimumSize( 60, 10 );
	}
	else {
		setMinimumSize( 10, 60 );
	}

	// Background image
	const QString sBackgroundPath = backgroundPath( type );
	const QString sKnobPath = knobPath( type );
		
	QFile fileBackground( sBackgroundPath );
	if ( fileBackground.exists() ) {
		m_pBackground = new QSvgRenderer( sBackgroundPath, this );
	} else {
		m_pBackground = nullptr;
		ERRORLOG( QString( "Unable to load background image [%1]" ).arg( sBackgroundPath ) );
	}

	QFile fileKnob( sKnobPath );
	if ( fileKnob.exists() ) {
		m_pKnob = new QSvgRenderer( sKnobPath, this );
	} else {
		m_pKnob = nullptr;
		ERRORLOG( QString( "Unable to load knob image [%1]" ).arg( sKnobPath ) );
	}

	connect( HydrogenApp::get_instance(), &HydrogenApp::preferencesChanged, this, &Fader::onPreferencesChanged );
	
	if ( type == Type::Horizonal ) {
		QTransform transform;
		transform.rotate(90);
	}
}

Fader::~Fader() {
}

QString Fader::backgroundPath( Type type )
{
	switch ( type ) {
		case Type::Master:
			return Skin::getSvgImagePath() + "/fader_master.svg";
		case Type::Horizonal:
			return Skin::getSvgImagePath() + "/fader_vertical.svg";
		case Type::Vertical:
			break;
	}
	return Skin::getSvgImagePath() + "/fader.svg";
}

QString Fader::knobPath( Type type )
{
	switch ( type ) {
		case Type::Master:
			return Skin::getSvgImagePath() + "/fader_knob_master.svg";
		case Type::Horizonal:
			return Skin::getSvgImagePath() + "/fader_knob_vertical.svg";
		case Type::Vertical:
			break;
	}
	return Skin::getSvgImagePath() + "/fader_knob.svg";
}

QRectF Fader::knobRect( float fValue ) const
{
	// The knob travels with a margin of 1 px to both ends of the widget.
	const float fWidth = width();
	const float fHeight = height();

	if ( m_type == Type::Horizonal ) {
		const float fKnobWidth = 29;
		const float fKnobHeight = 15;
		return QRectF(
			1 + ( fWidth - 2 - fKnobWidth ) * fValue, 4, fKnobWidth,
			fKnobHeight
		);
	}

	const float fKnobHeight = 29;
	const float fKnobY = 1 + ( fHeight - 2 - fKnobHeight ) * ( 1 - fValue );
	if ( m_type == Type::Master ) {
		// Centred on the track at x 27-30, which lies between the highlight
		// strips drawn in paintEvent().
		return QRectF( 23, fKnobY, 11, fKnobHeight );
	}
	return QRectF( 4, fKnobY, 15, fKnobHeight );
}

void Fader::onPreferencesChanged( const H2Core::Preferences::Changes& changes )
{
	if ( changes & ( H2Core::Preferences::Changes::Colors ) ) {
		update();
	}
}

void Fader::mouseMoveEvent( QMouseEvent *ev )
{
	if ( m_bIgnoreMouseMove || ! m_bIsActive ) {
		return;
	}

	auto pEv = static_cast<MouseEvent*>( ev );

	float fValue;
	if ( m_type == Type::Horizonal ) {
		fValue = static_cast<float>( pEv->position().x() ) /
				 static_cast<float>( width() );
	}
	else {
		fValue = static_cast<float>( height() - pEv->position().y() ) /
				 static_cast<float>( height() );
	}

	setValue(
		std::clamp( fValue, static_cast<float>( 0 ), static_cast<float>( 1 ) ) *
				( m_fMax - m_fMin ) +
			m_fMin,
		true
	);

	QToolTip::showText( pEv->globalPosition().toPoint(),
						QString( "%1" ).arg( m_fValue, 0, 'f', 2 ) , this );
}


void Fader::mousePressEvent(QMouseEvent *ev)
{
	if ( ! m_bIsActive ) {
		return;
	}

	auto pEv = static_cast<MouseEvent*>( ev );
	
	if ( ev->button() == Qt::LeftButton && ev->modifiers() == Qt::ControlModifier ) {
		resetValueToDefault();
		m_bIgnoreMouseMove = true;
	}
	else if ( ev->button() == Qt::LeftButton && ev->modifiers() == Qt::ShiftModifier ) {
		MidiSenseWidget midiSense( this, true, this->getMidiAction() );
		midiSense.exec();
		m_bIgnoreMouseMove = true;
	}
	else {
		setCursor( QCursor( Qt::SizeVerCursor ) );

		m_fMousePressValue = m_fValue;
		m_fMousePressY = pEv->position().y();
		mouseMoveEvent( ev );
	}
	
	QToolTip::showText( pEv->globalPosition().toPoint(),
						QString( "%1" ).arg( m_fValue, 0, 'f', 2 ) , this );
}

void Fader::paintEvent( QPaintEvent *ev)
{
	const auto pColorTheme = HydrogenApp::pPreferences()->getColorTheme();

	QPainter painter(this);
	
	QColor colorHighlightActive;
	if ( m_bIsActive ) {
		colorHighlightActive = Skin::toQColor( pColorTheme->m_highlightColor );
	} else {
		colorHighlightActive = Skin::toQColor( pColorTheme->m_lightColor );
	}
	QColor colorGradientNormal( Qt::green );
	QColor colorGradientWarning( Qt::yellow );
	QColor colorGradientDanger( Qt::red );

	// If the mouse is placed on the widget but the user hasn't
	// clicked it yet, the highlight will be done more transparent to
	// indicate that keyboard inputs are not accepted yet.
	if ( ! hasFocus() ) {
		colorHighlightActive.setAlpha( 150 );
	}

    const int nWidth = width();
    const int nHeight = height();

	if ( m_bEntered || hasFocus() ) {
		if ( m_type == Type::Master ) {
			painter.fillRect( 0, 0, 19, 2, colorHighlightActive );
			painter.fillRect(
				nWidth / 2 - 10, 2, 3, nHeight - 2, colorHighlightActive
			);
			painter.fillRect(
				nWidth / 2 + 8, 2, 2, nHeight - 4, colorHighlightActive
			);
			painter.fillRect(
				nWidth / 2 + 13, 2, 2, nHeight - 4, colorHighlightActive
			);
			painter.fillRect( 0, nHeight - 2, 19, 2, colorHighlightActive );
			painter.fillRect( nWidth / 2 + 7, 0, 9, 2, colorHighlightActive );
			painter.fillRect(
				nWidth / 2 + 7, nHeight - 2, 9, 2, colorHighlightActive
			);
		}
		else if ( m_type == Type::Horizonal ) {
			painter.fillRect( 0, 0, 2, nHeight, colorHighlightActive );
			painter.fillRect(
				2, nHeight / 2 - 3, nWidth - 4, 7, colorHighlightActive
			);
			painter.fillRect( nWidth - 2, 0, 2, nHeight, colorHighlightActive );
		}
		else {
			painter.fillRect( 0, 0, nWidth, 2, colorHighlightActive );
			painter.fillRect(
				nWidth / 2 - 4, 2, 9, nHeight - 4, colorHighlightActive
			);
			painter.fillRect( 0, nHeight - 2, nWidth, 2, colorHighlightActive );
		}
	}

	if ( m_bIsActive ) {
		float fFaderTopLeftX_L, fFaderTopLeftY_L, fFaderTopLeftX_R,
			fFaderTopLeftY_R, fFaderWidth, fFaderHeight, fPeak_L, fPeak_R;

		if ( m_type == Type::Master ) {
			fFaderTopLeftX_L = 1;
			fFaderTopLeftY_L = 2;
			fFaderTopLeftX_R = 12;
			fFaderTopLeftY_R = 2;
			fFaderWidth = 6.8;
			fFaderHeight = nHeight - 4;
			fPeak_L = ( m_fPeakValue_L - m_fMinPeak ) / ( m_fMaxPeak - m_fMinPeak ) * fFaderHeight;
			fPeak_R = ( m_fPeakValue_R - m_fMinPeak ) / ( m_fMaxPeak - m_fMinPeak ) * fFaderHeight;
		} else if ( m_type == Type::Horizonal ) {
			fFaderTopLeftX_L = 1.5;
			fFaderTopLeftY_L = 2;
			fFaderTopLeftX_R = 1.5;
			fFaderTopLeftY_R = 14.5;
			fFaderWidth = nWidth - 3;
			fFaderHeight = 6.5;
			fPeak_L = ( m_fPeakValue_L - m_fMinPeak ) / ( m_fMaxPeak - m_fMinPeak ) * fFaderWidth;
			fPeak_R = ( m_fPeakValue_R - m_fMinPeak ) / ( m_fMaxPeak - m_fMinPeak ) * fFaderWidth;
		} else {
			fFaderTopLeftX_L = 1.5;
			fFaderTopLeftY_L = 1.7;
			fFaderTopLeftX_R = 15.5;
			fFaderTopLeftY_R = 1.7;
			fFaderWidth = 6.5;
			fFaderHeight = nHeight - 3;
			fPeak_L = ( m_fPeakValue_L - m_fMinPeak ) / ( m_fMaxPeak - m_fMinPeak ) * fFaderHeight;
			fPeak_R = ( m_fPeakValue_R - m_fMinPeak ) / ( m_fMaxPeak - m_fMinPeak ) * fFaderHeight;
		}

		QLinearGradient gradient;
		if ( m_type == Type::Horizonal ) {
			gradient = QLinearGradient( fFaderTopLeftX_L, fFaderTopLeftY_L, fFaderTopLeftX_L + fFaderWidth, fFaderTopLeftY_L );
		gradient.setColorAt( 0.0, colorGradientNormal );
		gradient.setColorAt( 0.6, colorGradientNormal );
		gradient.setColorAt( 0.65, colorGradientWarning );
		gradient.setColorAt( 0.85, colorGradientWarning );
		gradient.setColorAt( 0.9, colorGradientDanger );
		gradient.setColorAt( 1.0, colorGradientDanger );
		} else {
			gradient = QLinearGradient( fFaderTopLeftX_L, fFaderTopLeftY_L, fFaderTopLeftX_L, fFaderTopLeftY_L + fFaderHeight );	
		gradient.setColorAt( 1.0, colorGradientNormal );
		gradient.setColorAt( 0.4, colorGradientNormal );
		gradient.setColorAt( 0.35, colorGradientWarning );
		gradient.setColorAt( 0.15, colorGradientWarning );
		gradient.setColorAt( 0.1, colorGradientDanger );
		gradient.setColorAt( 0.0, colorGradientDanger );
		}

		if ( m_type == Type::Horizonal ) {
			painter.fillRect( QRectF( fFaderTopLeftX_L, fFaderTopLeftY_L, fPeak_L, fFaderHeight ), QBrush( gradient ) );
			painter.fillRect( QRectF( fFaderTopLeftX_R, fFaderTopLeftY_R, fPeak_R, fFaderHeight ), QBrush( gradient ) );
		} else {
			painter.fillRect( QRectF( fFaderTopLeftX_L, fFaderTopLeftY_L + fFaderHeight - fPeak_L, fFaderWidth, fPeak_L ), QBrush( gradient ) );
			painter.fillRect( QRectF( fFaderTopLeftX_R, fFaderTopLeftY_R + fFaderHeight - fPeak_R, fFaderWidth, fPeak_R ), QBrush( gradient ) );
		}
	}
	
	// Draws the outline of the fader on top of the colors indicating
	// the peak value.
	if ( m_pBackground != nullptr ) {
		m_pBackground->render( &painter );
	}
	
	if ( m_bIsActive && m_bWithoutKnob == false ) {
		const float fVal = ( m_fValue - m_fMin ) / ( m_fMax - m_fMin );
		if ( m_pKnob != nullptr ) {
			m_pKnob->render( &painter, knobRect( fVal ) );
		}
	}
}


void Fader::setPeak_L( float fPeak )
{
	if ( m_fPeakValue_L == fPeak ) {
		return;
	}

	if ( m_bUseIntSteps && std::fmod( fPeak, 1.0 ) != 0.0 ) {
		___WARNINGLOG( QString( "As widget is set to use integer values only the supply  value [%1] will be rounded to [%2] " )
					.arg( fPeak )
					.arg( std::round( fPeak ) ) );
		fPeak = std::round( fPeak );
	}
	if ( fPeak <  m_fMinPeak ) {
		fPeak = m_fMinPeak;
	}
	else if ( fPeak > m_fMaxPeak ) {
		fPeak = m_fMaxPeak;
	}

	if ( m_fPeakValue_L != fPeak) {
		m_fPeakValue_L = fPeak;
		update();
	}
}

void Fader::setPeak_R( float fPeak )
{
	if ( m_fPeakValue_R == fPeak ) {
		return;
	}

	if ( m_bUseIntSteps && std::fmod( fPeak, 1.0 ) != 0.0 ) {
		___WARNINGLOG( QString( "As widget is set to use integer values only the supply  value [%1] will be rounded to [%2] " )
					.arg( fPeak )
					.arg( std::round( fPeak ) ) );
		fPeak = std::round( fPeak );
	}
	if ( fPeak <  m_fMinPeak ) {
		fPeak = m_fMinPeak;
	}
	else if ( fPeak > m_fMaxPeak ) {
		fPeak = m_fMaxPeak;
	}

	if ( m_fPeakValue_R != fPeak ) {
		m_fPeakValue_R = fPeak;
		update();
	}
}

void Fader::setMaxPeak( float fMax )
{
	if ( m_fMaxPeak == fMax ) {
		return;
	}

	if ( m_bUseIntSteps && std::fmod( fMax, 1.0 ) != 0.0 ) {
		___WARNINGLOG( QString( "As widget is set to use integer values only the supply  value [%1] will be rounded to [%2] " )
					.arg( fMax )
					.arg( std::round( fMax ) ) );
		fMax = std::round( fMax );
	}

	if ( fMax <= m_fMinPeak ) {
		___ERRORLOG( QString( "Supplied value [%1] must be larger than minimal one [%2]" )
					 .arg( fMax ).arg( m_fMinPeak ) );
		return;
	}
	
	if ( m_fMaxPeak != fMax ) {
		m_fMaxPeak = fMax;

		if ( m_fPeakValue_L > fMax ) {
			setPeak_L( fMax );

		}
		if ( m_fPeakValue_R > fMax ) {
			setPeak_R( fMax );
		}
	}
}

void Fader::setMinPeak( float fMin )
{
	if ( m_fMinPeak == fMin ) {
		return;
	}

	if ( m_bUseIntSteps && std::fmod( fMin, 1.0 ) != 0.0 ) {
		___WARNINGLOG( QString( "As widget is set to use integer values only the supply  value [%1] will be rounded to [%2] " )
					.arg( fMin )
					.arg( std::round( fMin ) ) );
		fMin = std::round( fMin );
	}

	if ( fMin >= m_fMaxPeak ) {
		___ERRORLOG( QString( "Supplied value [%1] must be smaller than maximal one [%2]" )
					 .arg( fMin ).arg( m_fMaxPeak ) );
		return;
	}
	
	if ( m_fMinPeak != fMin ) {
		m_fMinPeak = fMin;

		if ( m_fPeakValue_L < fMin ) {
			setPeak_L( fMin );
		}
		if ( m_fPeakValue_R < fMin ) {
			setPeak_R( fMin );
		}
	}
}
