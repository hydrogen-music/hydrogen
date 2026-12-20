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

#include "MixerLine.h"

#include <core/AudioEngine/AudioEngine.h>
#include <core/Basics/Drumkit.h>
#include <core/Basics/Event.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Song.h>
#include <core/CoreActionController.h>
#include <core/Hydrogen.h>
#include <core/Midi/MidiAction.h>
#include <core/Preferences/Preferences.h>
#include <core/Preferences/Theme.h>

#include "../HydrogenApp.h"
#include "../Skin.h"
#include <core/CommonStrings.h>
#include "../UndoActions.h"
#include "../Widgets/Button.h"
#include "../Widgets/Fader.h"
#include "../Widgets/InstrumentNameWidget.h"
#include "../Widgets/LCDDisplay.h"
#include "../Widgets/LED.h"
#include "../Widgets/MuteButton.h"
#include "../Widgets/Rotary.h"
#include "../Widgets/SoloButton.h"
#include "../Widgets/WidgetWithInput.h"

using namespace H2Core;

MixerLine::MixerLine(QWidget* pParent, std::shared_ptr<Instrument> pInstrument )
	: PixmapWidget( pParent )
	, m_pInstrument( pInstrument )
	, m_fOldMaxPeak( 0.0 )
	, m_nCycleSampleActivation( 0 )
{
	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();

	resize( MixerLine::nWidth, MixerLine::nHeight );
	setFixedSize( MixerLine::nWidth, MixerLine::nHeight );

	setPixmap( "/mixerPanel/mixerline_background.png" );
	setObjectName( "MixerLine" );

	// Play sample button
	m_pPlaySampleBtn = new Button(
		this, QSize( 20, 15 ), Button::Type::Push, "play.svg", "",
		QSize( 7, 7 ), tr( "[Left click]: Play sample\n[Right click]: Stop all samples" ) );
	m_pPlaySampleBtn->move( 6, 1 );
	m_pPlaySampleBtn->setObjectName( "PlaySampleButton" );
	connect( m_pPlaySampleBtn, &Button::clicked, [&]() { playSample(); } );
	connect(
		m_pPlaySampleBtn, &Button::rightClicked, [&]() { stopAllSamples(); }
	);

	// Trigger sample LED
	m_pTriggerSampleLED = new LED( this, QSize( 5, 13 ) );
	m_pTriggerSampleLED->move( 26, 2 );
	m_pTriggerSampleLED->setObjectName( "TriggerSampleLED" );
	
	// LED indicating that this particular mixerline is selected
	m_pSelectionLED = new LED( this, QSize( 11, 9 ) );
	m_pSelectionLED->move( 39, 2 );
	m_pSelectionLED->setObjectName( "SelectionLED" );

	// Pick a background color which works nicely with our mute color.
	const auto buttonBackgroundColor = Skin::toQColor(
		HydrogenApp::pPreferences()->getColorTheme()->m_widgetColor
	).darker( 130 );

	// Mute button
	m_pMuteBtn = new MuteButton(
		this, QSize( 22, 15 ), pCommonStrings->getBigMuteButton(),
		ColoredButton::Flag::None
	);
	m_pMuteBtn->move( 5, 16 );
	// Color used as background within the pixmap.
	m_pMuteBtn->setDefaultBackgroundColor( buttonBackgroundColor );
	m_pMuteBtn->setObjectName( "MixerMuteButton" );
	m_pMuteBtn->setBaseToolTip( pCommonStrings->getActionToggleStripMute() );
	connect( m_pMuteBtn, &QPushButton::clicked, [&]() {
		const int nLine = retrieveLineNumber();
		if ( nLine != -1 && m_pInstrument != nullptr ) {
			HydrogenApp::get_instance()->pushUndoCommand(
				new SE_setStripPropertyAction(
					nLine, SE_setStripPropertyAction::Property::Mute,
					m_pInstrument->isMuted() ? 1.0f : 0.0f,
					m_pMuteBtn->isChecked() ? 1.0f : 0.0f ) );
		}
	});

	// Solo button
	m_pSoloBtn = new SoloButton(
		this, QSize( 22, 15 ), pCommonStrings->getBigSoloButton(),
		ColoredButton::Flag::None
	);
	m_pSoloBtn->move( 28, 16 );
	// Color used as background within the pixmap.
	m_pSoloBtn->setDefaultBackgroundColor( buttonBackgroundColor );
	m_pSoloBtn->setObjectName( "MixerSoloButton" );
	m_pSoloBtn->setBaseToolTip( pCommonStrings->getActionToggleStripSolo() );
	connect( m_pSoloBtn, &QPushButton::clicked, [&]() {
		const int nLine = retrieveLineNumber();
		if ( nLine != -1 && m_pInstrument != nullptr ) {
			HydrogenApp::get_instance()->pushUndoCommand(
				new SE_setStripPropertyAction(
					nLine, SE_setStripPropertyAction::Property::Solo,
					m_pInstrument->isSoloed() ? 1.0f : 0.0f,
					m_pSoloBtn->isChecked() ? 1.0f : 0.0f ) );
		}
	});

	// pan rotary
	m_pPanRotary = new Rotary(
		this, Rotary::Type::Center, pCommonStrings->getActionSetStripPan(), false,
		PAN_MIN, PAN_MAX );
	m_pPanRotary->setModifierTarget( Modifier::Drumkit );
	m_pPanRotary->setObjectName( "PanRotary" );
	m_pPanRotary->move( 6, 32 );
	connect( m_pPanRotary, &Rotary::valueChanged, [&]() {
		const int nLine = retrieveLineNumber();
		if ( nLine != -1 && m_pInstrument != nullptr ) {
			HydrogenApp::get_instance()->pushUndoCommand(
				new SE_setStripPropertyAction(
					nLine, SE_setStripPropertyAction::Property::Pan,
					m_pInstrument->getPan(), m_pPanRotary->getValue() ),
				QString( "mixer:%1:pan" ).arg( nLine ) );
		}
	});

	// instrument name widget
	m_pNameWidget = new InstrumentNameWidget( this );
	m_pNameWidget->move( 6, 91 );
	connect( m_pNameWidget, &InstrumentNameWidget::clicked, [&]() {
		const int nLine = retrieveLineNumber();
		if ( nLine != -1 ) {
			HydrogenApp::pEngine()->setSelectedInstrumentNumber( nLine );
		}
	});

	// m_pFader
	m_pFader = new Fader(
		this, QSize( 23, 154 ), Fader::Type::Vertical,
		pCommonStrings->getActionSetStripVolume(), false, false, 0.0, 1.5
	);
	m_pFader->setModifierTarget( Modifier::Drumkit );
	m_pFader->move( 23, 91 );
	connect( m_pFader, &Fader::valueChanged, [&]() {
		const int nLine = retrieveLineNumber();
		if ( nLine != -1 && m_pInstrument != nullptr ) {
			HydrogenApp::get_instance()->pushUndoCommand(
				new SE_setStripPropertyAction(
					nLine, SE_setStripPropertyAction::Property::Volume,
					m_pInstrument->getVolume(), m_pFader->getValue() ),
				QString( "mixer:%1:volume" ).arg( nLine ) );
		}
	});

	m_pPeakLCD = new LCDDisplay( this, QSize( 41, 19 ), false, false );
	m_pPeakLCD->move( 8, 68 );
	m_pPeakLCD->setText( "0.00" );
	m_pPeakLCD->setToolTip( tr( "Peak" ) );
	QPalette lcdPalette;
	lcdPalette.setColor( QPalette::Window, QColor( 49, 53, 61 ) );
	m_pPeakLCD->setPalette( lcdPalette );

	updateActions();
	updateColors();
	updateLine();
}

MixerLine::~MixerLine() {
}

void MixerLine::updateColors() {
	const auto pColorTheme = HydrogenApp::pPreferences()->getColorTheme();

	m_pMuteBtn->setCheckedBackgroundColor( Skin::toQColor( pColorTheme->m_muteColor ) );
	m_pMuteBtn->setCheckedBackgroundTextColor(
		Skin::toQColor( pColorTheme->m_muteTextColor ) );
	m_pSoloBtn->setCheckedBackgroundColor( Skin::toQColor( pColorTheme->m_soloColor ) );
	m_pSoloBtn->setCheckedBackgroundTextColor(
		Skin::toQColor( pColorTheme->m_soloTextColor ) );
}

void MixerLine::updateLine() {
	if ( m_pInstrument == nullptr ) {
		m_pFader->setIsActive( false );
		m_pPanRotary->setIsActive( false );
		m_pNameWidget->setText( "null" );
		m_pMuteBtn->setChecked( false );
		m_pMuteBtn->setIsActive( false );
		m_pSoloBtn->setChecked( false );
		m_pSoloBtn->setIsActive( false );
		m_pPlaySampleBtn->setIsActive( false );

		return;
	}
	else {
		m_pFader->setIsActive( true );
		m_pPanRotary->setIsActive( true );
		m_pMuteBtn->setIsActive( true );
		m_pSoloBtn->setIsActive( true );
		m_pPlaySampleBtn->setIsActive( true );
	}

	m_pNameWidget->setText( m_pInstrument->getName() );
	m_pFader->setValue( m_pInstrument->getVolume(), false,
						Event::Trigger::Suppress );
	m_pPanRotary->setValue(m_pInstrument->getPan(), false,
						Event::Trigger::Suppress );
	m_pMuteBtn->setChecked( m_pInstrument->isMuted() );
	m_pSoloBtn->setChecked( m_pInstrument->isSoloed() );

	updateSelected();
}

void MixerLine::updatePeaks()
{
	if ( m_pInstrument == nullptr ) {
		return;
	}
	auto pPref = HydrogenApp::pPreferences();
	const float fFallOffSpeed =
		pPref->getInterfaceTheme()->m_fMixerFalloffSpeed;

	// Read and reset the instrument peak in one engine-owned step (ADR 0027);
	// the meter only applies its own fall-off below.
	float fNewPeak_L, fNewPeak_R;
	m_pInstrument->consumePeaks( fNewPeak_L, fNewPeak_R );
	if ( ! pPref->showInstrumentPeaks() ) {
		fNewPeak_L = 0.0f;
		fNewPeak_R = 0.0f;
	}

	const float fOldPeak_L = m_pFader->getPeak_L();
	const float fOldPeak_R = m_pFader->getPeak_R();

	if ( fNewPeak_L < fOldPeak_L ) {
		fNewPeak_L = fOldPeak_L / fFallOffSpeed;
	}
	if ( fNewPeak_R < fOldPeak_R ) {
		fNewPeak_R = fOldPeak_R / fFallOffSpeed;
	}

	if ( fNewPeak_L != fOldPeak_L ) {
		m_pFader->setPeak_L( fNewPeak_L );
	}
	if ( fNewPeak_R != fOldPeak_R ) {
		m_pFader->setPeak_R( fNewPeak_R );
	}

	// Update textual representation of peak level
	float fNewMaxPeak = std::max( fNewPeak_L, fNewPeak_R );
	QString sNewMaxPeak;
	if ( fNewMaxPeak >= m_fOldMaxPeak ) {
		if ( fNewMaxPeak < 0.1 ) {
			fNewMaxPeak = 0;
		}

		// We got a new maximum. We display it right away. In case all
		// subsequent peaks a smaller, we keep the value a couple of cycles for
		// better readability.
		sNewMaxPeak = QString( "%1" ).arg( fNewMaxPeak, 0, 'f', 2 );
		m_nCycleKeepPeakText = static_cast<int>(fFallOffSpeed * 20 - 2);
		m_fOldMaxPeak = fNewMaxPeak;
	}
	else if ( m_nCycleKeepPeakText < 0 ) {
		// We kept the value of the peak long enough. Time to fade it out.
		if ( m_fOldMaxPeak > 0.05f ) {
			m_fOldMaxPeak = m_fOldMaxPeak - 0.05f;
		}
		else {
			m_fOldMaxPeak = 0.0f;
		}
		sNewMaxPeak = QString( "%1" ).arg( fNewMaxPeak, 0, 'f', 2 );
	}
	else {
		--m_nCycleKeepPeakText;
	}

	if ( ! sNewMaxPeak.isEmpty() && sNewMaxPeak != m_pPeakLCD->text() ) {
		m_pPeakLCD->setText( sNewMaxPeak );

		// Indicate levels near clipping.
		m_pPeakLCD->setUseRedFont( m_fOldMaxPeak > 1.0 );
	}

	// We highlight a note on event for a particular instrument by flashing a
	// LED widget.
	if ( m_nCycleSampleActivation > 0 ) {
		--m_nCycleSampleActivation;
		m_pTriggerSampleLED->setActivated( true );
	}
	else {
		m_pTriggerSampleLED->setActivated( false );
	}
}

void MixerLine::updateSelected() {
	m_pSelectionLED->setActivated(
		HydrogenApp::pEngine()->getSelectedInstrument() == m_pInstrument );
}

void MixerLine::setInstrument( std::shared_ptr<H2Core::Instrument> pInstrument ) {
	if ( pInstrument != m_pInstrument ) {
		m_pInstrument = pInstrument;
		updateActions();
	}
}

void MixerLine::triggerSampleLED() {
	m_nCycleSampleActivation = MixerLine::nCyclesSampleActivationLED;
}

void MixerLine::toggleMute()
{
	// Does nothing while the button is disabled.
	m_pMuteBtn->click();
}

void MixerLine::toggleSolo()
{
	m_pSoloBtn->click();
}

void MixerLine::stepVolume( int nSteps )
{
	m_pFader->stepValue( nSteps );
}

void MixerLine::stepPan( int nSteps )
{
	m_pPanRotary->stepValue( nSteps );
}

void MixerLine::setVolume( float fVolume )
{
	m_pFader->setValue( fVolume, true );
}

void MixerLine::setPan( float fPan )
{
	m_pPanRotary->setValue( fPan, true );
}

void MixerLine::playSample()
{
	const int nLine = retrieveLineNumber();
	if ( nLine != -1 ) {
		// Via pEngine() so the selection also reaches the authoritative
		// engine (ADR 0018).
		HydrogenApp::pEngine()->setSelectedInstrumentNumber( nLine );
		// The sample audition (note build + Sampler trigger) is owned by
		// CoreActionController (ADR 0027).
		HydrogenApp::pEngine()->getCoreActionController()->previewInstrument(
			nLine, false
		);
	}
}

void MixerLine::stopAllSamples()
{
	const int nLine = retrieveLineNumber();
	if ( nLine != -1 ) {
		HydrogenApp::pEngine()->setSelectedInstrumentNumber( nLine );
		HydrogenApp::pEngine()->getCoreActionController()->previewInstrument(
			nLine, true
		);
	}
}

void MixerLine::leaveEvent( QEvent* ev ) {
	PixmapWidget::leaveEvent( ev );
	// Close the per-strip undo context opened by the volume/pan
	// callbacks, so a gesture (e.g. a fader drag) collapses into one undo step
	// and Undo/Redo re-enable once the pointer leaves the strip. Mirrors the
	// editors' rule of thumb in Widgets/EditorBase.h.
	HydrogenApp::get_instance()->endUndoContext();
}

int MixerLine::retrieveLineNumber() const {
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pSong = pHydrogen->getSong();
	if ( pSong == nullptr || pSong->getDrumkit() == nullptr ||
		 m_pInstrument == nullptr ) {
		return -1;
	}

	return pSong->getDrumkit()->getInstruments()->index( m_pInstrument );
}

void MixerLine::updateActions() {
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( m_pInstrument == nullptr || pSong == nullptr ||
		 pSong->getDrumkit() == nullptr ) {
		m_pMuteBtn->setMidiAction( nullptr );
		m_pSoloBtn->setMidiAction( nullptr );
		m_pPanRotary->setMidiAction( nullptr );
		m_pFader->setMidiAction( nullptr );

		return;
	}

	std::shared_ptr<MidiAction> pAction = nullptr;
	const int nInstrument =
		pSong->getDrumkit()->getInstruments()->index( m_pInstrument );

	pAction = std::make_shared<MidiAction>( MidiAction::Type::StripMuteToggle );
	pAction->setInstrument( nInstrument );
	m_pMuteBtn->setMidiAction( pAction );

	pAction = std::make_shared<MidiAction>(
		MidiAction::Type::StripSoloToggle );
	pAction->setInstrument( nInstrument );
	m_pSoloBtn->setMidiAction( pAction );

	pAction = std::make_shared<MidiAction>( MidiAction::Type::PanAbsolute );
	pAction->setInstrument( nInstrument );
	pAction->setValue( 0 );
	m_pPanRotary->setMidiAction( pAction );

	pAction = std::make_shared<MidiAction>(
		MidiAction::Type::StripVolumeAbsolute );
	pAction->setInstrument( nInstrument );
	m_pFader->setMidiAction( pAction );
}
