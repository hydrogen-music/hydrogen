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

#include "MasterLine.h"

#include <core/CommonStrings.h>
#include "../HydrogenApp.h"
#include "../Skin.h"
#include "../UndoActions.h"
#include "../Widgets/Button.h"
#include "../Widgets/ClickableLabel.h"
#include "../Widgets/Fader.h"
#include "../Widgets/LCDDisplay.h"
#include "../Widgets/MuteButton.h"
#include "../Widgets/Rotary.h"
#include "../Widgets/WidgetWithInput.h"

#include <core/AudioEngine/AudioEngine.h>
#include <core/Basics/Event.h>
#include <core/CoreActionController.h>
#include <core/Hydrogen.h>
#include <core/Midi/MidiAction.h>
#include <core/Preferences/Preferences.h>
#include <core/Preferences/Theme.h>

using namespace H2Core;

MasterLine::MasterLine( QWidget* pParent )
	: PixmapWidget( pParent )
	, m_nCycleKeepPeakText( 0 )
	, m_fOldMaxPeak( 0 )
{
	setMinimumSize( MasterLine::nWidth, MasterLine::nHeight );
	setMaximumSize( MasterLine::nWidth, MasterLine::nHeight );
	resize( MasterLine::nWidth, MasterLine::nHeight );

	QPalette defaultPalette;
	defaultPalette.setColor( QPalette::Window, QColor( 58, 62, 72 ) );
	this->setPalette( defaultPalette );

	// Background image
	setPixmap( "/mixerPanel/masterMixerline_background.png" );

	const auto pPref = HydrogenApp::pPreferences();
	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();

	m_pFader = new Fader(
		this, QSize( 34, 189 ), Fader::Type::Master,
		pCommonStrings->getActionSetMasterVolume(), false, false, 0.0, 1.5
	);
	m_pFader->setModifierTarget( Modifier::Song );
	m_pFader->setObjectName( "MasterFader" );
	m_pFader->move( 24, 75 );
	connect( m_pFader, &Fader::valueChanged, [&]() {
		auto pSong = HydrogenApp::pEngine()->getSong();
		if ( pSong != nullptr ) {
			HydrogenApp::get_instance()->pushUndoCommand(
				new SE_setMasterPropertyAction(
					SE_setMasterPropertyAction::Property::Volume,
					pSong->getVolume(), m_pFader->getValue() ),
				"master:volume" );
		}
		HydrogenApp::get_instance()->showStatusBarMessage(
			tr( "Set master volume [%1]" ).arg( m_pFader->getValue(), 0, 'f', 2 ),
			QString( "%1:faderChanged" ).arg( class_name() ) );
	});

	m_pFader->setMidiAction(
		std::make_shared<MidiAction>( MidiAction::Type::MasterVolumeAbsolute ) );

	m_pPeakLCD = new LCDDisplay( this, QSize( 38, 18 ), false, false );
	m_pPeakLCD->move( 22, 51 );
	m_pPeakLCD->setText( "0.00" );
	m_pPeakLCD->setToolTip( tr( "Peak" ) );

	QPalette lcdPalette;
	lcdPalette.setColor( QPalette::Window, QColor( 49, 53, 61 ) );
	m_pPeakLCD->setPalette( lcdPalette );

	m_pHumanizeVelocityRotary = new Rotary(
		this, Rotary::Type::Normal,
		pCommonStrings->getActionSetHumanizeVelocity(), false
	);
	m_pHumanizeVelocityRotary->setModifierTarget( Modifier::Song );
	m_pHumanizeVelocityRotary->setObjectName( "HumanizeVelocityRotary" );
	m_pHumanizeVelocityRotary->setMidiAction( std::make_shared<MidiAction>(
		MidiAction::Type::HumanizationVelocityAbsolute
	) );
	m_pHumanizeVelocityRotary->move( 66, 88 );
	connect( m_pHumanizeVelocityRotary, &Rotary::valueChanged, [&]() {
		auto pSong = HydrogenApp::pEngine()->getSong();
		if ( pSong != nullptr ) {
			HydrogenApp::get_instance()->pushUndoCommand(
				new SE_setMasterPropertyAction(
					SE_setMasterPropertyAction::Property::HumanizeVelocity,
					pSong->getHumanizeVelocityValue(),
					m_pHumanizeVelocityRotary->getValue() ),
				"master:humanizeVelocity" );
		}
		HydrogenApp::get_instance()->showStatusBarMessage(
			tr( "Set humanize vel. param [%1]" )
			.arg( m_pHumanizeVelocityRotary->getValue(), 0, 'f', 2 ),
			QString( "%1:humanizeVelocity" ).arg( class_name() ) );
	});

	m_pHumanizeTimeRotary =
		new Rotary( this, Rotary::Type::Normal,
					pCommonStrings->getActionSetHumanizeTime(), false );
	m_pHumanizeTimeRotary->setModifierTarget( Modifier::Song );
	m_pHumanizeTimeRotary->setObjectName( "HumanizeTimeRotary" );
	m_pHumanizeTimeRotary->setMidiAction( std::make_shared<MidiAction>(
		MidiAction::Type::HumanizationTimingAbsolute
	) );
	m_pHumanizeTimeRotary->move( 66, 125 );
	connect( m_pHumanizeTimeRotary, &Rotary::valueChanged, [&]() {
		auto pSong = HydrogenApp::pEngine()->getSong();
		if ( pSong != nullptr ) {
			HydrogenApp::get_instance()->pushUndoCommand(
				new SE_setMasterPropertyAction(
					SE_setMasterPropertyAction::Property::HumanizeTime,
					pSong->getHumanizeTimeValue(),
					m_pHumanizeTimeRotary->getValue() ),
				"master:humanizeTime" );
		}
		HydrogenApp::get_instance()->showStatusBarMessage(
			tr( "Set humanize time param [%1]" )
			.arg( m_pHumanizeTimeRotary->getValue(), 0, 'f', 2 ),
			QString( "%1:humanizeTime" ).arg( class_name() ) );
	});

	m_pSwingRotary = new Rotary(
		this, Rotary::Type::Normal, pCommonStrings->getActionSetSwing(), false
	);
	m_pSwingRotary->setModifierTarget( Modifier::Song );
	m_pSwingRotary->setObjectName( "SwingRotary" );
	m_pSwingRotary->setMidiAction( std::make_shared<MidiAction>(
		MidiAction::Type::HumanizationSwingAbsolute
	) );
	m_pSwingRotary->move( 66, 162 );
	connect( m_pSwingRotary, &Rotary::valueChanged, [&]() {
		auto pSong = HydrogenApp::pEngine()->getSong();
		if ( pSong != nullptr ) {
			HydrogenApp::get_instance()->pushUndoCommand(
				new SE_setMasterPropertyAction(
					SE_setMasterPropertyAction::Property::Swing,
					pSong->getSwingFactor(), m_pSwingRotary->getValue() ),
				"master:swing" );
		}
		HydrogenApp::get_instance()->showStatusBarMessage(
			tr( "Set swing factor [%1]")
			.arg( m_pSwingRotary->getValue(), 0, 'f', 2 ),
			QString( "%1:humanizeSwing" ).arg( class_name() ) );
	});

	// Mute btn
	m_pMuteBtn = new MuteButton(
		this, QSize( 42, 17 ), "", ColoredButton::Flag::None );
	m_pMuteBtn->setObjectName( "MixerMasterMuteButton" );
	m_pMuteBtn->setBaseToolTip( pCommonStrings->getActionToggleMasterMute() );
	m_pMuteBtn->move( 20, 31 );
	// Color used as background within the pixmap.
	m_pMuteBtn->setDefaultBackgroundColor( QColor( 128, 134, 152 ) );
	m_pMuteBtn->setMidiAction(
		std::make_shared<MidiAction>( MidiAction::Type::MuteToggle )
	);
	connect( m_pMuteBtn, &QPushButton::clicked, [&]() {
		auto pSong = HydrogenApp::pEngine()->getSong();
		if ( pSong != nullptr ) {
			HydrogenApp::get_instance()->pushUndoCommand(
				new SE_setMasterPropertyAction(
					SE_setMasterPropertyAction::Property::Mute,
					pSong->getIsMuted() ? 1.0f : 0.0f,
					m_pMuteBtn->isChecked() ? 1.0f : 0.0f ) );
		}
	});

	m_pMasterLbl = new ClickableLabel(
		this, QSize( 55, 15 ), pCommonStrings->getMasterLabel(),
		ClickableLabel::DefaultColor::Dark );
	m_pMasterLbl->move( 14, 8 );
	m_pHumanizeLbl = new ClickableLabel(
		this, QSize( 51, 9 ), pCommonStrings->getHumanizeLabel(),
		ClickableLabel::DefaultColor::Dark );
	m_pHumanizeLbl->move( 62, 79 );
	m_pSwingLbl = new ClickableLabel(
		this, QSize( 51, 9 ), pCommonStrings->getNotePropertyVelocity(),
		ClickableLabel::DefaultColor::Dark );
	m_pSwingLbl->move( 62, 116 );
	m_pTimingLbl = new ClickableLabel(
		this, QSize( 51, 9 ), pCommonStrings->getTimingLabel(),
		ClickableLabel::DefaultColor::Dark );
	m_pTimingLbl->move( 62, 153 );
	m_pVelocityLbl = new ClickableLabel(
		this, QSize( 51, 9 ), pCommonStrings->getSwingLabel(),
		ClickableLabel::DefaultColor::Dark );
	m_pVelocityLbl->move( 62, 190 );

	updateColors();
}

MasterLine::~MasterLine() {
}

void MasterLine::toggleMute()
{
	m_pMuteBtn->click();
}

void MasterLine::setMuted( bool bMuted )
{
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong != nullptr && pSong->getIsMuted() != bMuted ) {
		m_pMuteBtn->click();
	}
}

void MasterLine::stepVolume( int nSteps )
{
	m_pFader->stepValue( nSteps );
}

void MasterLine::setVolume( float fVolume )
{
	m_pFader->setValue( fVolume, true );
}

void MasterLine::stepHumanizeVelocity( int nSteps )
{
	m_pHumanizeVelocityRotary->stepValue( nSteps );
}

void MasterLine::stepHumanizeTime( int nSteps )
{
	m_pHumanizeTimeRotary->stepValue( nSteps );
}

void MasterLine::stepSwing( int nSteps )
{
	m_pSwingRotary->stepValue( nSteps );
}

void MasterLine::leaveEvent( QEvent* ev ) {
	PixmapWidget::leaveEvent( ev );
	// Close the per-property undo context opened by the master-edit callbacks so
	// a gesture (e.g. a fader drag) collapses into one undo step and Undo/Redo
	// re-enable once the pointer leaves the strip (mirrors Widgets/EditorBase.h).
	HydrogenApp::get_instance()->endUndoContext();
}

void MasterLine::updateColors() {
	const auto pColorTheme = HydrogenApp::pPreferences()->getColorTheme();

	m_pMuteBtn->setCheckedBackgroundColor( Skin::toQColor( pColorTheme->m_muteColor ) );
	m_pMuteBtn->setCheckedBackgroundTextColor(
		Skin::toQColor( pColorTheme->m_muteTextColor ) );
}

void MasterLine::updateLine() {
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr ) {
		m_pFader->setIsActive( false );
		m_pHumanizeTimeRotary->setIsActive( false );
		m_pHumanizeVelocityRotary->setIsActive( false );
		m_pMuteBtn->setChecked( false );
		m_pMuteBtn->setIsActive( false );
		m_pSwingRotary->setIsActive( false );

		return;
	}
	else {
		m_pFader->setIsActive( true );
		m_pHumanizeTimeRotary->setIsActive( true );
		m_pHumanizeVelocityRotary->setIsActive( true );
		m_pMuteBtn->setIsActive( true );
		m_pSwingRotary->setIsActive( true );
	}

	m_pFader->setValue( pSong->getVolume(), false, Event::Trigger::Suppress );
	m_pHumanizeTimeRotary->setValue( pSong->getHumanizeTimeValue(), false,
									 Event::Trigger::Suppress );
	m_pHumanizeVelocityRotary->setValue( pSong->getHumanizeVelocityValue(),
										 false, Event::Trigger::Suppress );
	m_pMuteBtn->setChecked( pSong->getIsMuted() );
	m_pSwingRotary->setValue( pSong->getSwingFactor(), false,
							  Event::Trigger::Suppress );
}

void MasterLine::updatePeaks() {
	const auto pPref = HydrogenApp::pPreferences();
	const float fFallOffSpeed =
		pPref->getInterfaceTheme()->m_fMixerFalloffSpeed;
	auto pHydrogen = HydrogenApp::pHydrogen();
	auto pAudioEngine = pHydrogen->getAudioEngine();

	// Read and reset the master peak in one engine-owned step (ADR 0027); the
	// meter only applies its own fall-off below.
	float fNewPeak_L, fNewPeak_R;
	pAudioEngine->consumeMasterPeaks( fNewPeak_L, fNewPeak_R );
	if ( ! pPref->showInstrumentPeaks() ) {
		fNewPeak_L = 0.0;
		fNewPeak_R = 0.0;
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
}
