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

#include <core/CoreActionController.h>
#include <core/Hydrogen.h>
#include <core/AudioEngine/AudioEngine.h>
#include <core/AudioEngine/Transport.h>
#include <core/Basics/Pattern.h>
#include <core/Basics/PatternList.h>


using namespace H2Core;

#include <QTimer>
#include <QPainter>

#include "DrumPatternEditor.h"
#include "PatternEditorRuler.h"
#include "PatternEditorPanel.h"
#include "PianoRollEditor.h"
#include "NotePropertiesRuler.h"
#include "../Compatibility/MouseEvent.h"
#include "../HydrogenApp.h"
#include "../Skin.h"


PatternEditorRuler::PatternEditorRuler( QWidget* parent )
	: QWidget( parent )
	, m_nHoveredColumn( -1 )
	, m_nTick( -1 )
 {
	setAttribute(Qt::WA_OpaquePaintEvent);
	setMouseTracking( true );
	m_pPatternEditorPanel = HydrogenApp::get_instance()->getPatternEditorPanel();

	//infoLog( "INIT" );

	const auto pPref = HydrogenApp::pPreferences();

	QColor backgroundColor( Skin::toQColor( pPref->getColorTheme()->m_patternEditor_backgroundColor ) );

	m_fGridWidth = pPref->getPatternEditorGridWidth();

	// Set by updateRulerWidth() below, which also creates the background
	// in the right size.
	m_nRulerWidth = 0;
	m_nRulerHeight = 25;
	m_pBackgroundPixmap = new QPixmap();

	m_pTimer = new QTimer(this);
	connect(m_pTimer, &QTimer::timeout, [=]() {
		if ( HydrogenApp::pEngine()->getAudioEngine()->getState() ==
			 H2Core::AudioEngine::State::Playing ) {
			updatePosition();
		}
	});

	// At startup the song is already loaded, so the ruler has to cover its
	// patterns right away.
	updateActiveRange();
	updateRulerWidth();
	invalidateBackground();
	update();

	HydrogenApp::get_instance()->addEventListener( this );
}



PatternEditorRuler::~PatternEditorRuler() {
	if ( auto pH2App = HydrogenApp::get_instance() ) {
		pH2App->removeEventListener( this );
	}
	if ( m_pBackgroundPixmap ) {
		delete m_pBackgroundPixmap;
	}
}

void PatternEditorRuler::updatePosition( bool bForce ) {
	
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pAudioEngine = pHydrogen->getAudioEngine();
	auto pPattern = m_pPatternEditorPanel->getPattern();
	
	bool bIsSelectedPatternPlaying = false;	// is the pattern playing now?

	if ( pHydrogen->getMode() == Song::Mode::Song &&
		 pHydrogen->isPatternEditorLocked() ) {
		// In case the pattern editor is locked we will always display
		// the position tick. Even if no pattern is set at all.
		bIsSelectedPatternPlaying = true;
	} else {
		/* 
		 * Lock audio engine to make sure pattern list does not get
		 * modified / cleared during iteration 
		 */
		pAudioEngine->lock( RIGHT_HERE );

		auto pList = pAudioEngine->getPlayingPatterns();
		for (uint i = 0; i < pList->size(); i++) {
			if ( pPattern == pList->get(i) ) {
				bIsSelectedPatternPlaying = true;
				break;
			}
		}

		pAudioEngine->unlock();
	}

	int nTick = pAudioEngine->getPlayhead()->getPatternTickPosition();

	if ( nTick != m_nTick || bForce ) {
		int nDiff = m_fGridWidth * (nTick - m_nTick);
		m_nTick = nTick;
		int nX = static_cast<int>( static_cast<float>(PatternEditor::nMargin) + 1 +
								   m_nTick * static_cast<float>(m_fGridWidth) -
								   static_cast<float>(Skin::nPlayheadWidth) / 2 );
		QRect updateRect( nX -2, 0, 4 + Skin::nPlayheadWidth, height() );
		update( updateRect );
		if ( nDiff > 1 || nDiff < -1 ) {
			// New cursor is far enough away from the old one that the single update rect won't cover both. So
			// update at the old location as well.
			updateRect.translate( -nDiff, 0 );
			update( updateRect );
		}

		if ( ! bIsSelectedPatternPlaying ) {
			nTick = -1;
		}

		m_pPatternEditorPanel->getDrumPatternEditor()->updatePosition( nTick );
		m_pPatternEditorPanel->getPianoRollEditor()->updatePosition( nTick );
		m_pPatternEditorPanel->getVelocityEditor()->updatePosition( nTick );
		m_pPatternEditorPanel->getPanEditor()->updatePosition( nTick );
		m_pPatternEditorPanel->getLeadLagEditor()->updatePosition( nTick );
		m_pPatternEditorPanel->getKeyOctaveEditor()->updatePosition( nTick );
		m_pPatternEditorPanel->getProbabilityEditor()->updatePosition( nTick );
	}
}

void PatternEditorRuler::relocationEvent() {
	updatePosition();
}

void PatternEditorRuler::updateStart(bool start) {
	if (start) {
		m_pTimer->start(50);	// update ruler at 20 fps
	}
	else {
		m_pTimer->stop();
	}
}



void PatternEditorRuler::showEvent( QShowEvent *ev )
{
	UNUSED( ev );
	updatePosition();
	updateStart(true);
}


void PatternEditorRuler::leaveEvent( QEvent* ev ){
	m_nHoveredColumn = -1;
	update();

	QWidget::leaveEvent( ev );
}

void PatternEditorRuler::hideEvent ( QHideEvent *ev )
{
	UNUSED( ev );
	updateStart(false);
}

void PatternEditorRuler::mousePressEvent( QMouseEvent* ev ) {

	auto pEv = static_cast<MouseEvent*>( ev );

	if ( ev->button() == Qt::LeftButton &&
		 pEv->position().x() < m_nWidthActive ) {
		auto pHydrogen = HydrogenApp::pHydrogen();

		float fTripletFactor;
		if ( m_pPatternEditorPanel->isUsingTriplets() ) {
			fTripletFactor = 3;
		} else {
			fTripletFactor = 4;
		}

		long nNewTick = std::floor(
			static_cast<float>(m_nHoveredColumn) * 4 *
			static_cast<float>(4 * H2Core::nTicksPerQuarter) /
			( fTripletFactor *
			  static_cast<float>(m_pPatternEditorPanel->getResolution()) ) );

		if ( pHydrogen->getMode() != Song::Mode::Pattern ) {
			HydrogenApp::pEngine()->getCoreActionController()->activateSongMode( false );
			HydrogenApp::pEngine()->setSongModified( true );
		}

		HydrogenApp::pEngine()->getCoreActionController()->locateToTick( nNewTick );
	}
}

void PatternEditorRuler::mouseMoveEvent( QMouseEvent* ev ) {

	auto pEv = static_cast<MouseEvent*>( ev );
	if ( pEv->position().x() < m_nWidthActive ) {
	
		auto pHydrogenApp = HydrogenApp::get_instance();

		float fTripletFactor;
		if ( m_pPatternEditorPanel->isUsingTriplets() ) {
			fTripletFactor = 3;
		} else {
			fTripletFactor = 4;
		}

		float fColumnWidth = fTripletFactor *
			static_cast<float>(m_pPatternEditorPanel->getResolution()) /
			( 4 * static_cast<float>(4 * H2Core::nTicksPerQuarter) * m_fGridWidth );

		int nHoveredColumn =
			static_cast<int>(std::floor( static_cast<float>(
				std::max( static_cast<int>(pEv->position().x()) -
						  PatternEditor::nMargin +
						  static_cast<int>(std::round(1 / fColumnWidth / 2) ), 0 )) *
										 fColumnWidth ));
		
		if ( nHoveredColumn != m_nHoveredColumn ) {
			m_nHoveredColumn = nHoveredColumn;
			update();
		}
	}
}

void PatternEditorRuler::updateEditor( bool bRedrawAll )
{
	Hydrogen *pHydrogen = HydrogenApp::pHydrogen();
	auto pAudioEngine = pHydrogen->getAudioEngine();

	//Do not redraw anything if Export is active.
	//https://github.com/hydrogen-music/hydrogen/issues/857	
	if( pHydrogen->getIsExportSessionActive() ) {
		return;
	}

	// Both depend on the playing patterns, so the ruler never falls short of
	// its active range.
	updateRulerWidth();
	const bool bActiveRangeUpdated = updateActiveRange();

	updatePosition();
	
	if ( bRedrawAll || bActiveRangeUpdated ) {
		invalidateBackground();
		update( 0, 0, width(), height() );
	}
}


void PatternEditorRuler::invalidateBackground()
{
	m_bBackgroundInvalid = true;
}

void PatternEditorRuler::createBackground()
{
	const auto pPref = HydrogenApp::pPreferences();
	const auto pColorTheme = pPref->getColorTheme();

	// Resize pixmap if pixel ratio has changed
	qreal pixelRatio = devicePixelRatio();
	if ( m_pBackgroundPixmap->width() != m_nRulerWidth ||
		 m_pBackgroundPixmap->height() != m_nRulerHeight ||
		 m_pBackgroundPixmap->devicePixelRatio() != pixelRatio ) {
		delete m_pBackgroundPixmap;
		m_pBackgroundPixmap = new QPixmap( width()  * pixelRatio , height() * pixelRatio );
		m_pBackgroundPixmap->setDevicePixelRatio( pixelRatio );
	}

	QColor backgroundColor( Skin::toQColor( pColorTheme->m_patternEditor_alternateRowColor ).darker( 120 ) );
	QColor textColor = Skin::toQColor( pColorTheme->m_patternEditor_textColor );
	textColor.setAlpha( 220 );
	
	QColor lineColor = Skin::toQColor( pColorTheme->m_patternEditor_lineColor );

	QPainter painter( m_pBackgroundPixmap );
	
	painter.fillRect( QRect( 0, 0, width(), height() ), backgroundColor );

	// gray background for unusable section of pattern
	if ( m_nRulerWidth - m_nWidthActive != 0 ) {
		painter.fillRect( m_nWidthActive, 0, m_nRulerWidth - m_nWidthActive,
						  m_nRulerHeight,
						  Skin::toQColor( pColorTheme->m_midLightColor ) );
	}

	// numbers

	QFont font( pPref->getFontTheme()->m_sApplicationFontFamily,
			   getPointSize( pPref->getFontTheme()->m_fontSize ) );
	painter.setFont(font);

	const int nResolution = m_pPatternEditorPanel->getResolution();

	// Draw numbers and quarter ticks
	const int nStepQuarter = m_fGridWidth * H2Core::nTicksPerQuarter;
	painter.setPen( textColor );
	int nCount = 0;
	for ( int xx = PatternEditor::nMargin; xx < m_nRulerWidth ; xx += nStepQuarter ) {
		painter.drawLine( xx, height() - 13, xx, height() - 1 );
		painter.drawText( xx + 3, 0, 60, m_nRulerHeight,
						  Qt::AlignVCenter | Qt::AlignLeft,
						  QString("%1").arg( nCount ) );
		++nCount;
	}

	// Draw remaining ticks
	const int nTickFactor = m_pPatternEditorPanel->isUsingTriplets() ? 3 : 4;
	const float fStepTicks = m_nRulerWidth * H2Core::nTicksPerQuarter /
		( nTickFactor * nResolution );

	for ( float xx = PatternEditor::nMargin; xx < m_nWidthActive; xx += fStepTicks ) {
		painter.drawLine( xx, height() - 6, xx, height() - 1 );
	}

	painter.setPen( QPen( lineColor, 2, Qt::SolidLine ) );
	painter.drawLine( 0, 0, m_nRulerWidth, 0 );
	painter.drawLine( 0, m_nRulerHeight, m_nRulerWidth, m_nRulerHeight);
	painter.drawLine( m_nRulerWidth, 0, m_nRulerWidth, m_nRulerHeight );

	m_bBackgroundInvalid = false;
}


void PatternEditorRuler::paintEvent( QPaintEvent *ev)
{
	const auto pPref = HydrogenApp::pPreferences();
	const auto pColorTheme = pPref->getColorTheme();
	auto pHydrogenApp = HydrogenApp::get_instance();

	if (!isVisible()) {
		return;
	}

	qreal pixelRatio = devicePixelRatio();
	if ( pixelRatio != m_pBackgroundPixmap->devicePixelRatio() || m_bBackgroundInvalid ) {
		createBackground();
	}

	QPainter painter(this);

	painter.drawPixmap( ev->rect(), *m_pBackgroundPixmap, QRectF( pixelRatio * ev->rect().x(),
															pixelRatio * ev->rect().y(),
															pixelRatio * ev->rect().width(),
															pixelRatio * ev->rect().height() ) );

	// draw cursor
	if ( m_pPatternEditorPanel->hasPatternEditorFocus() &&
		! pHydrogenApp->hideKeyboardCursor() ) {

		int nCursorX = m_fGridWidth * m_pPatternEditorPanel->getCursorColumn() +
			PatternEditor::nMargin - 4 - m_fGridWidth * 5;

		// Middle line to indicate the selected tick
		painter.setPen( QPen( Skin::toQColor( pColorTheme->m_cursorColor ), 2 ) );
		painter.setRenderHint( QPainter::Antialiasing );
		painter.drawLine( nCursorX + m_fGridWidth * 5 + 4, height() - 6,
						  nCursorX + m_fGridWidth * 5 + 4, height() - 13 );
		painter.drawLine( nCursorX, 3, nCursorX + m_fGridWidth * 10 + 8, 3 );
		painter.drawLine( nCursorX, 4, nCursorX, 5 );
		painter.drawLine( nCursorX + m_fGridWidth * 10 + 8, 4,
						  nCursorX + m_fGridWidth * 10 + 8, 5 );
		painter.drawLine( nCursorX, height() - 5,
						  nCursorX + m_fGridWidth * 10 + 8, height() - 5 );
		painter.drawLine( nCursorX, height() - 7,
						  nCursorX, height() - 6 );
		painter.drawLine( nCursorX + m_fGridWidth * 10 + 8, height() - 6,
						  nCursorX + m_fGridWidth * 10 + 8, height() - 7 );
	}

	float fTripletFactor;
	if ( m_pPatternEditorPanel->isUsingTriplets() ) {
		fTripletFactor = 3;
	} else {
		fTripletFactor = 4;
	}

	// draw playhead
	if ( m_nTick != -1 ) {
		int nOffset = Skin::getPlayheadShaftOffset();
		int x = static_cast<int>(static_cast<float>(PatternEditor::nMargin) +
								  static_cast<float>(m_nTick) *
								  m_fGridWidth);

		Skin::drawPlayhead( &painter, x - nOffset, 3, false );
		painter.drawLine( x, 8, x, height() - 1 );
	}

	// Display playhead on hovering
	if ( m_nHoveredColumn > -1 ) {
		int x = PatternEditor::nMargin + static_cast<int>(
			m_nHoveredColumn * 4 * static_cast<float>(4 * H2Core::nTicksPerQuarter) /
			( fTripletFactor *
			  static_cast<float>(m_pPatternEditorPanel->getResolution()) ) *
			m_fGridWidth );

		if ( x < m_nWidthActive ) {
			int nOffset = Skin::getPlayheadShaftOffset();
			Skin::drawPlayhead( &painter, x - nOffset, 3, true );
			painter.drawLine( x, 8, x, height() - 1 );
		}
	}
}

bool PatternEditorRuler::updateActiveRange() {
	
	auto pAudioEngine = HydrogenApp::pEngine()->getAudioEngine();
	int nTicksInPattern = 4 * H2Core::nTicksPerQuarter;

	auto pPlayingPatterns = pAudioEngine->getPlayingPatterns();
	if ( pPlayingPatterns->size() != 0 ) {
		// Virtual patterns are already expanded in the playing
		// patterns and must not be considered when determining the
		// longest one.
		nTicksInPattern = pPlayingPatterns->longestPatternLength( false );
	}

	int nWidthActive = PatternEditor::nMargin + nTicksInPattern * m_fGridWidth;
	if ( m_nWidthActive != nWidthActive ) {
		m_nWidthActive = nWidthActive;
		return true;
	}

	return false;
}

void PatternEditorRuler::zoomIn()
{
	if ( m_fGridWidth >= 3 ){
		m_fGridWidth *= 2;
	} else {
		m_fGridWidth *= 1.5;
	}

	updateRulerWidth();
	updateActiveRange();
}


void PatternEditorRuler::zoomOut()
{
	if ( m_fGridWidth > 1.5 ) {
		if ( m_fGridWidth > 3 ){
			m_fGridWidth /= 2;
		} else {
			m_fGridWidth /= 1.5;
		}

		updateRulerWidth();
		updateActiveRange();
	}
}

void PatternEditorRuler::updateRulerWidth()
{
	auto pPlayingPatterns =
		HydrogenApp::pEngine()->getAudioEngine()->getPlayingPatterns();

	// Static length used prior to version 2.0.
	const int nBaseLength = 16 * H2Core::nTicksPerQuarter;

	const int nWidthInTicks =
		pPlayingPatterns->size() != 0
			? std::max( nBaseLength, pPlayingPatterns->longestPatternLength( false ) )
		: nBaseLength;
	const int nNewRulerWidth = PatternEditor::nMargin + m_fGridWidth *
		nWidthInTicks;
	if ( nNewRulerWidth != m_nRulerWidth ) {
		m_nRulerWidth = nNewRulerWidth;
		resize( QSize(m_nRulerWidth, m_nRulerHeight) );
		createBackground();
	}
}

void PatternEditorRuler::stateChangedEvent( const H2Core::AudioEngine::State& )
{
	updatePosition();
}
