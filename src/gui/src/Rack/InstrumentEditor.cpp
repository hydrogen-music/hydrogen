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

#include "InstrumentEditor.h"

#include <core/Basics/Adsr.h>
#include <core/Basics/Drumkit.h>
#include <core/Basics/Event.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentList.h>
#include <core/Basics/Song.h>
#include <core/Hydrogen.h>
#include <core/Midi/MidiInstrumentMap.h>
#include <core/Preferences/Preferences.h>

#include "Rack.h"
#include <core/CommonStrings.h>
#include "../HydrogenApp.h"
#include "../Skin.h"
#include "../UndoActions.h"
#include "../Widgets/ClickableLabel.h"
#include "../Widgets/InlineEdit.h"
#include "../Widgets/LCDDisplay.h"
#include "../Widgets/LCDSpinBox.h"
#include "../Widgets/Rotary.h"
#include "core/Midi/Midi.h"

using namespace H2Core;

namespace {
/** Push an undoable instrument-parameter edit for the currently selected
 * instrument, routed through the CoreActionController and grouped per
 * (instrument, property) undo context so a rotary drag forms a single undo
 * step. */
void pushInstrumentPropertyUndo(
	SE_setInstrumentPropertyAction::Property property,
	const QString& sProperty, float fOldValue, float fNewValue )
{
	auto pSong = HydrogenApp::pEngine()->getSong();
	auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
	if ( pSong == nullptr || pSong->getDrumkit() == nullptr ||
		 pInstrument == nullptr ) {
		return;
	}
	const int nInstrument =
		pSong->getDrumkit()->getInstruments()->index( pInstrument );
	if ( nInstrument == -1 ) {
		return;
	}
	HydrogenApp::get_instance()->pushUndoCommand(
		new SE_setInstrumentPropertyAction(
			nInstrument, property, fOldValue, fNewValue ),
		QString( "instrument:%1:%2" ).arg( nInstrument ).arg( sProperty ) );
}
} // namespace

InstrumentEditor::InstrumentEditor( QWidget* pParent )
	: QWidget( pParent )
{
	setFixedWidth( Rack::nWidth );

    auto pHydrogenApp = HydrogenApp::get_instance();
	auto pCommonStrings = pHydrogenApp->getCommonStrings();

	// Instrument properties top
	m_pInstrumentProp = new PixmapWidget( this );
	m_pInstrumentProp->move( 0, 0 );
	m_pInstrumentProp->setPixmap( "/instrumentEditor/instrumentTab.png" );

	m_pInlineEdit = new InlineEdit( m_pInstrumentProp );
	m_pInlineEdit->hide();
	m_pInlineEdit->setAlignment( Qt::AlignCenter );
	m_pInlineEdit->setTextMargins( 0, 0, 0, 0 );
	m_pInlineEdit->setContentsMargins( 0, 0, 0, 0 );
	m_pInlineEdit->setStyleSheet( "\
font-weight: bold;\
font-size: 21px;" );

	m_pNameLbl = new ClickableLabel(
		m_pInstrumentProp, QSize( Rack::nWidth -
								  InstrumentEditor::nMargin * 2, 27 ), "",
		ClickableLabel::DefaultColor::Bright, true );
	m_pNameLbl->move( 5, 4 );
	m_pNameLbl->setScaledContents( true );

	/////////////
	//Midi Out

	ClickableLabel* pMidiOutLbl = new ClickableLabel(
		m_pInstrumentProp, QSize( 61, 10 ), pCommonStrings->getMidiOutLabel() );
	pMidiOutLbl->move( 28, 281 );

	m_pMidiOutChannelLCD = new LCDSpinBox(
		m_pInstrumentProp, QSize( 59, 24 ), LCDSpinBox::Type::Int,
		static_cast<int>( Midi::ChannelOff ),
		static_cast<int>( Midi::ChannelMaximum ),
		LCDSpinBox::Flag::ZeroAsOff
	);
	m_pMidiOutChannelLCD->setModifierTarget( Modifier::Drumkit );
	m_pMidiOutChannelLCD->setObjectName( "InstrumentMidiOutChannelLCD" );
	m_pMidiOutChannelLCD->move( 111, 257 );
	m_pMidiOutChannelLCD->setToolTip( pCommonStrings->getActionSetMidiOutChannel() );
	connect(
		m_pMidiOutChannelLCD,
		QOverload<double>::of( &QDoubleSpinBox::valueChanged ),
		[&]( double fValue ) {
			auto pInstrument =
				HydrogenApp::pEngine()->getSelectedInstrument();
			if ( pInstrument == nullptr ) {
				return;
			}
			pushInstrumentPropertyUndo(
				SE_setInstrumentPropertyAction::Property::MidiOutChannel,
				"midiOutChannel",
				static_cast<float>(
					static_cast<int>( pInstrument->getMidiOutChannel() ) ),
				static_cast<float>( fValue ) );
		}
	);
	m_pMidiOutChannelLbl = new ClickableLabel(
		m_pInstrumentProp, QSize( 61, 10 ),
		pCommonStrings->getMidiOutChannelLabel()
	);
	m_pMidiOutChannelLbl->move( 109, 281 );

	///
	m_pMidiOutNoteLCD = new LCDSpinBox(
		m_pInstrumentProp, QSize( 94, 24 ), LCDSpinBox::Type::Int,
		static_cast<int>( Midi::NoteMinimum ),
		static_cast<int>( Midi::NoteMaximum ), LCDSpinBox::Flag::ShowMidiNote
	);
	m_pMidiOutNoteLCD->setModifierTarget( Modifier::Drumkit );
	m_pMidiOutNoteLCD->setObjectName( "InstrumentMidiOutNoteLCD" );
	m_pMidiOutNoteLCD->move( 175, 257 );
	m_pMidiOutNoteLCD->setToolTip( pCommonStrings->getActionSetMidiOutNote() );
	connect(
		m_pMidiOutNoteLCD,
		QOverload<double>::of( &QDoubleSpinBox::valueChanged ),
		[&]( double fValue ) {
			auto pInstrument =
				HydrogenApp::pEngine()->getSelectedInstrument();
			if ( pInstrument == nullptr ) {
				return;
			}
			pushInstrumentPropertyUndo(
				SE_setInstrumentPropertyAction::Property::MidiOutNote,
				"midiOutNote",
				static_cast<float>(
					static_cast<int>( pInstrument->getMidiOutNote() ) ),
				static_cast<float>( fValue ) );
		}
	);
	m_pMidiOutNoteLbl =
		new ClickableLabel( m_pInstrumentProp, QSize( 61, 10 ) );
	m_pMidiOutNoteLbl->move( 190, 281 );

	/////////////

	connect( m_pNameLbl, &ClickableLabel::labelDoubleClicked, this, [=](){
		m_pInlineEdit->startEditing( m_pNameLbl->geometry(),
									m_pNameLbl->text() );
		m_pNameLbl->hide();
	} );

	connect( m_pInlineEdit, &InlineEdit::editAccepted, [=]() {
		if ( ! m_pInlineEdit->isVisible() ) {
			// Already rejected
			return;
		}

		m_pNameLbl->show();
		m_pInlineEdit->hide();
		auto pSong = HydrogenApp::pEngine()->getSong();
		auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
		if ( pInstrument != nullptr && pSong != nullptr &&
			 pSong->getDrumkit() != nullptr ) {
			MainForm::action_drumkit_renameInstrument(
				pSong->getDrumkit()->getInstruments()->index( pInstrument ),
				m_pInlineEdit->text() );}
	} );

	connect( m_pInlineEdit, &InlineEdit::editRejected, [=]() {
		m_pNameLbl->show();
		m_pInlineEdit->hide();
		} );

	m_pPitchLCD = new LCDDisplay(
		m_pInstrumentProp, QSize( 56, 22 ), false, false );
	m_pPitchLCD->move( 33, 212 );
	m_pPitchLbl = new ClickableLabel(
		m_pInstrumentProp, QSize( 54, 10 ), pCommonStrings->getPitchLabel() );
	m_pPitchLbl->move( 34, 235 );
	
	m_pPitchCoarseRotary = new Rotary(
		m_pInstrumentProp, Rotary::Type::Center,
		pCommonStrings->getActionSetInstrumentPitch(),
		true, Instrument::fPitchOffsetMinimum + InstrumentEditor::nPitchFineControl,
		Instrument::fPitchOffsetMaximum - InstrumentEditor::nPitchFineControl );
	m_pPitchCoarseRotary->setModifierTarget( Modifier::Drumkit );
	m_pPitchCoarseRotary->setObjectName( "InstrumentPitchCoarseRotary" );
	m_pPitchCoarseRotary->move( 94, 210 );
	connect( m_pPitchCoarseRotary, &Rotary::valueChanged, [&]() {
		auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
		if ( pInstrument == nullptr ) {
			return;
		}
		//round fVal, since Coarse is the integer number of half steps
		const float fNewPitch = round( m_pPitchCoarseRotary->getValue() ) +
			m_pPitchFineRotary->getValue();
		pushInstrumentPropertyUndo(
			SE_setInstrumentPropertyAction::Property::PitchOffset, "pitch",
			pInstrument->getPitchOffset(), fNewPitch );
		updateEditor(); // LCD update
	});
	m_pPitchCoarseLbl = new ClickableLabel(
		m_pInstrumentProp, QSize( 48, 10 ), pCommonStrings->getPitchCoarseLabel() );
	m_pPitchCoarseLbl->move( 92, 235 );

	m_pPitchFineRotary = new Rotary(
		m_pInstrumentProp, Rotary::Type::Center,
		pCommonStrings->getActionSetInstrumentPitch(),
		false, -InstrumentEditor::nPitchFineControl,
		InstrumentEditor::nPitchFineControl );
	//it will have resolution of 100 steps between Min and Max => quantum delta = 0.01
	m_pPitchFineRotary->setModifierTarget( Modifier::Drumkit );
	m_pPitchFineRotary->setObjectName( "InstrumentPitchFineRotary" );
	m_pPitchFineRotary->move( 151, 210 );
	connect( m_pPitchFineRotary, &Rotary::valueChanged, [&]() {
		auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
		if ( pInstrument == nullptr ) {
			return;
		}
		//round fVal, since Coarse is the integer number of half steps
		const float fNewPitch = round( m_pPitchCoarseRotary->getValue() ) +
			m_pPitchFineRotary->getValue();
		pushInstrumentPropertyUndo(
			SE_setInstrumentPropertyAction::Property::PitchOffset, "pitch",
			pInstrument->getPitchOffset(), fNewPitch );
		updateEditor(); // LCD update
	});
	m_pPitchFineLbl = new ClickableLabel(
		m_pInstrumentProp, QSize( 48, 10 ), pCommonStrings->getPitchFineLabel() );
	m_pPitchFineLbl->move( 149, 235 );

	m_pRandomPitchRotary = new Rotary(
		m_pInstrumentProp, Rotary::Type::Normal,
		pCommonStrings->getActionSetRandomPitch(),
		false );
	m_pRandomPitchRotary->setModifierTarget( Modifier::Drumkit );
	m_pRandomPitchRotary->setObjectName( "InstrumentRandomPitchRotary" );
	m_pRandomPitchRotary->move( 208, 210 );
	connect( m_pRandomPitchRotary, &Rotary::valueChanged, [&]() {
		auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
		if ( pInstrument == nullptr ) {
			return;
		}
		pushInstrumentPropertyUndo(
			SE_setInstrumentPropertyAction::Property::RandomPitch, "randomPitch",
			pInstrument->getRandomPitchFactor(),
			m_pRandomPitchRotary->getValue() );
	});
	m_pPitchRandomLbl = new ClickableLabel(
		m_pInstrumentProp, QSize( 48, 10 ), pCommonStrings->getRandom() );
	m_pPitchRandomLbl->move( 205, 235 );

	// Filter
	m_pFilterBypassButton = new QToolButton( m_pInstrumentProp );
	m_pFilterBypassButton->setCheckable( false );
	m_pFilterBypassButton->setToolTip( pCommonStrings->getActionToggleFilter() );
	m_pFilterBypassButton->setFixedSize( QSize( 36, 23 ) );
	m_pFilterBypassButton->setFocusPolicy( Qt::NoFocus );
	connect( m_pFilterBypassButton, &QToolButton::clicked, [&]() {
		auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
		if ( pInstrument == nullptr ) {
			return;
		}
		const bool bActive = pInstrument->isFilterActive();
		pushInstrumentPropertyUndo(
			SE_setInstrumentPropertyAction::Property::FilterActive,
			"filterActive", bActive ? 1.0f : 0.0f, bActive ? 0.0f : 1.0f );
		updateIcons();
	} );
	m_pFilterBypassButton->move( 75, 165 );

	m_pCutoffRotary = new Rotary(
		m_pInstrumentProp, Rotary::Type::Normal,
		pCommonStrings->getActionSetFilterCutoff(), false,
		InstrumentEditor::fFilterCutoffMinimum,
		InstrumentEditor::fFilterCutoffMaximum );
	m_pCutoffRotary->setModifierTarget( Modifier::Drumkit );
	m_pCutoffRotary->setObjectName( "InstrumentCutoffRotary" );
	m_pCutoffRotary->setDefaultValue( m_pCutoffRotary->getMax() );
	m_pCutoffRotary->move( 124, 164 );
	connect( m_pCutoffRotary, &Rotary::valueChanged, [&]() {
		auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
		if ( pInstrument == nullptr ) {
			return;
		}
		pushInstrumentPropertyUndo(
			SE_setInstrumentPropertyAction::Property::FilterCutoff, "cutoff",
			pInstrument->getFilterCutoff(), m_pCutoffRotary->getValue() );
	});
	m_pCutoffLbl = new ClickableLabel(
		m_pInstrumentProp, QSize( 48, 10 ), pCommonStrings->getCutoffLabel() );
	m_pCutoffLbl->move( 122, 189 );

	m_pResonanceRotary = new Rotary(
		m_pInstrumentProp, Rotary::Type::Normal,
		pCommonStrings->getActionSetFilterResonance(), false );
	m_pResonanceRotary->setModifierTarget( Modifier::Drumkit );
	m_pResonanceRotary->setObjectName( "InstrumentResonanceRotary" );
	connect( m_pResonanceRotary, &Rotary::valueChanged, [&]() {
		auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
		if ( pInstrument == nullptr ) {
			return;
		}
		pushInstrumentPropertyUndo(
			SE_setInstrumentPropertyAction::Property::FilterResonance, "resonance",
			pInstrument->getFilterResonance(),
			std::min( 0.95f, m_pResonanceRotary->getValue() ) );
	});
	m_pResonanceLbl = new ClickableLabel( m_pInstrumentProp, QSize( 56, 10 ),
										  pCommonStrings->getResonanceLabel() );
	m_pResonanceLbl->move( 175, 189 );

	m_pResonanceRotary->move( 181, 164 );
	// ~ Filter

	// ADSR
	m_pAttackRotary = new Rotary(
		m_pInstrumentProp, Rotary::Type::Normal,
		pCommonStrings->getActionSetAttack(), false );
	m_pAttackRotary->setModifierTarget( Modifier::Drumkit );
	m_pAttackRotary->setObjectName( "InstrumentAttackRotary" );
	m_pAttackRotary->move( 45, 52 );
	connect( m_pAttackRotary, &Rotary::valueChanged, [&]() {
		auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
		if ( pInstrument == nullptr ) {
			return;
		}
		pushInstrumentPropertyUndo(
			SE_setInstrumentPropertyAction::Property::Attack, "attack",
			static_cast<float>( pInstrument->getAdsr()->getAttack() ),
			100000 * m_pAttackRotary->getValue() * m_pAttackRotary->getValue() );
	});
	m_pAttackLbl = new ClickableLabel( m_pInstrumentProp, QSize( 48, 10 ),
									   pCommonStrings->getAttackLabel() );
	m_pAttackLbl->move( 43, 78 );

	m_pDecayRotary = new Rotary(
		m_pInstrumentProp, Rotary::Type::Normal,
		pCommonStrings->getActionSetDecay(), false );
	m_pDecayRotary->setModifierTarget( Modifier::Drumkit );
	m_pDecayRotary->setObjectName( "InstrumentDecayRotary" );
	m_pDecayRotary->move( 101, 52 );
	connect( m_pDecayRotary, &Rotary::valueChanged, [&]() {
		auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
		if ( pInstrument == nullptr ) {
			return;
		}
		pushInstrumentPropertyUndo(
			SE_setInstrumentPropertyAction::Property::Decay, "decay",
			static_cast<float>( pInstrument->getAdsr()->getDecay() ),
			100000 * m_pDecayRotary->getValue() * m_pDecayRotary->getValue() );
	});
	m_pDecayLbl = new ClickableLabel( m_pInstrumentProp, QSize( 48, 10 ),
									  pCommonStrings->getDecayLabel() );
	m_pDecayLbl->move( 99, 78 );

	m_pSustainRotary = new Rotary(
		m_pInstrumentProp, Rotary::Type::Normal,
		pCommonStrings->getActionSetSustain(), false );
	m_pSustainRotary->setModifierTarget( Modifier::Drumkit );
	m_pSustainRotary->setObjectName( "InstrumentSustainRotary" );
	m_pSustainRotary->setDefaultValue( m_pSustainRotary->getMax() );
	m_pSustainRotary->move( 157, 52 );
	connect( m_pSustainRotary, &Rotary::valueChanged, [&]() {
		auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
		if ( pInstrument == nullptr ) {
			return;
		}
		pushInstrumentPropertyUndo(
			SE_setInstrumentPropertyAction::Property::Sustain, "sustain",
			pInstrument->getAdsr()->getSustain(),
			m_pSustainRotary->getValue() );
	});
	m_pSustainLbl = new ClickableLabel( m_pInstrumentProp, QSize( 48, 10 ),
										pCommonStrings->getSustainLabel() );
	m_pSustainLbl->move( 155, 78 );

	m_pReleaseRotary = new Rotary(
		m_pInstrumentProp, Rotary::Type::Normal,
		pCommonStrings->getActionSetRelease(), false );
	m_pReleaseRotary->setModifierTarget( Modifier::Drumkit );
	m_pReleaseRotary->setObjectName( "InstrumentReleaseRotary" );
	m_pReleaseRotary->setDefaultValue( 0.09 );
	m_pReleaseRotary->move( 213, 52 );
	connect( m_pReleaseRotary, &Rotary::valueChanged, [&]() {
		auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
		if ( pInstrument == nullptr ) {
			return;
		}
		pushInstrumentPropertyUndo(
			SE_setInstrumentPropertyAction::Property::Release, "release",
			static_cast<float>( pInstrument->getAdsr()->getRelease() ),
			256.0 +
			100000 * m_pReleaseRotary->getValue() * m_pReleaseRotary->getValue() );
	});
	m_pReleaseLbl = new ClickableLabel( m_pInstrumentProp, QSize( 48, 10 ),
										pCommonStrings->getReleaseLabel() );
	m_pReleaseLbl->move( 211, 78 );
	// ~ ADSR

	// instrument gain
	m_pInstrumentGainLCD = new LCDDisplay(
		m_pInstrumentProp, QSize( 43, 22 ), false, false );
	m_pInstrumentGainLCD->move( 73, 102 );

	m_pInstrumentGain = new Rotary(
		m_pInstrumentProp, Rotary::Type::Normal,
		pCommonStrings->getActionSetInstrumentGain(), false,
		0.0, 5.0 );
	m_pInstrumentGain->setModifierTarget( Modifier::Drumkit );
	m_pInstrumentGain->setObjectName( "InstrumentGainRotary" );
	m_pInstrumentGain->setDefaultValue( 1.0 );
	m_pInstrumentGain->move( 122, 100 );
	connect( m_pInstrumentGain, &Rotary::valueChanged, [&]() {
		auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
		if ( pInstrument == nullptr ) {
			return;
		}
		pushInstrumentPropertyUndo(
			SE_setInstrumentPropertyAction::Property::Gain, "gain",
			pInstrument->getGain(), m_pInstrumentGain->getValue() );
		updateEditor(); // LCD update
	});
	m_pGainLbl = new ClickableLabel( m_pInstrumentProp, QSize( 48, 10 ),
									 pCommonStrings->getGainLabel() );
	m_pGainLbl->move( 120, 125 );

	m_pMuteGroupLCD = new LCDSpinBox(
		m_pInstrumentProp, QSize( 59, 24 ), LCDSpinBox::Type::Int, -1, 100,
		LCDSpinBox::Flag::MinusOneAsOff
	);
	m_pMuteGroupLCD->setModifierTarget( Modifier::Drumkit );
	m_pMuteGroupLCD->setObjectName( "InstrumentMuteGroupLCD" );
	m_pMuteGroupLCD->setToolTip( pCommonStrings->getActionSetMuteGroup() );
	m_pMuteGroupLCD->move( 210, 101 );
	connect( m_pMuteGroupLCD, &LCDSpinBox::valueAdjusted, [&]() {
		auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
		if ( pInstrument == nullptr ) {
			return;
		}
		pushInstrumentPropertyUndo(
			SE_setInstrumentPropertyAction::Property::MuteGroup, "muteGroup",
			static_cast<float>( pInstrument->getMuteGroup() ),
			static_cast<float>( m_pMuteGroupLCD->value() ) );
	});
	m_pMuteGroupLbl = new ClickableLabel( m_pInstrumentProp, QSize( 61, 10 ),
										  pCommonStrings->getMuteGroupLabel() );
	m_pMuteGroupLbl->move( 209, 125 );

	m_pIsStopNoteCheckBox = new QCheckBox( "", m_pInstrumentProp );
	m_pIsStopNoteCheckBox->move( 42, 139 );
	m_pIsStopNoteCheckBox->adjustSize();
	m_pIsStopNoteCheckBox->setFixedSize( 14, 14 );
	m_pIsStopNoteCheckBox->setToolTip( tr( "Stop the current playing instrument-note before trigger the next note sample" ) );
	m_pIsStopNoteCheckBox->setFocusPolicy ( Qt::NoFocus );
	connect( m_pIsStopNoteCheckBox, &QCheckBox::clicked, [&]() {
		auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
		if ( pInstrument == nullptr ) {
			return;
		}
		pushInstrumentPropertyUndo(
			SE_setInstrumentPropertyAction::Property::StopNotes, "stopNotes",
			pInstrument->isStopNotes() ? 1.0f : 0.0f,
			m_pIsStopNoteCheckBox->isChecked() ? 1.0f : 0.0f );
	});
	m_pIsStopNoteLbl = new ClickableLabel( m_pInstrumentProp, QSize( 87, 10 ),
										   pCommonStrings->getIsStopNoteLabel() );
	m_pIsStopNoteLbl->move( 59, 144 );

	m_pApplyVelocity = new QCheckBox( "", m_pInstrumentProp );
	m_pApplyVelocity->move( 166, 139 );
	m_pApplyVelocity->adjustSize();
	m_pApplyVelocity->setFixedSize( 14, 14 );
	m_pApplyVelocity->setToolTip( tr( "Don't change the layers' gain based on velocity" ) );
	m_pApplyVelocity->setFocusPolicy( Qt::NoFocus );
	connect( m_pApplyVelocity, &QCheckBox::clicked, [&]() {
		auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
		if ( pInstrument == nullptr ) {
			return;
		}
		pushInstrumentPropertyUndo(
			SE_setInstrumentPropertyAction::Property::ApplyVelocity,
			"applyVelocity", pInstrument->getApplyVelocity() ? 1.0f : 0.0f,
			m_pApplyVelocity->isChecked() ? 1.0f : 0.0f );
	});
	m_pApplyVelocityLbl = new ClickableLabel( m_pInstrumentProp, QSize( 87, 10 ),
											  pCommonStrings->getApplyVelocityLabel() );
	m_pApplyVelocityLbl->move( 184, 144 );

	//////////////////////////
	// HiHat setup

	m_pHihatGroupLCD = new LCDSpinBox(
		m_pInstrumentProp, QSize( 59, 24 ), LCDSpinBox::Type::Int, -1, 32,
		LCDSpinBox::Flag::MinusOneAsOff
	);
	m_pHihatGroupLCD->setModifierTarget( Modifier::Drumkit );
	m_pHihatGroupLCD->setObjectName( "InstrumentHihatGroupLCD" );
	m_pHihatGroupLCD->setToolTip( pCommonStrings->getActionSetHihatGroup() );
	m_pHihatGroupLCD->move( 33, 303 );
	connect( m_pHihatGroupLCD, &LCDSpinBox::valueAdjusted, [&]() {
		auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
		if ( pInstrument == nullptr ) {
			return;
		}
		pushInstrumentPropertyUndo(
			SE_setInstrumentPropertyAction::Property::HihatGroup, "hihatGroup",
			static_cast<float>( pInstrument->getHihatGrp() ),
			static_cast<float>( m_pHihatGroupLCD->value() ) );
	} );
	m_pHihatGroupLbl = new ClickableLabel(
		m_pInstrumentProp, QSize( 69, 10 ), pCommonStrings->getHihatGroupLabel()
	);
	m_pHihatGroupLbl->move( 28, 327 );

	m_pHihatMinRangeLCD = new LCDSpinBox(
		m_pInstrumentProp, QSize( 59, 24 ), LCDSpinBox::Type::Int,
		static_cast<int>( Midi::ParameterMinimum ),
		static_cast<int>( Midi::ParameterMaximum )
	);
	m_pHihatMinRangeLCD->setModifierTarget( Modifier::Drumkit );
	m_pHihatMinRangeLCD->setObjectName( "InstrumentHihatMinRangeLCD" );
	m_pHihatMinRangeLCD->setToolTip( pCommonStrings->getActionSetHihatMinRange() );
	m_pHihatMinRangeLCD->move( 146, 303 );
	connect( m_pHihatMinRangeLCD, &LCDSpinBox::valueAdjusted, [&]() {
		auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
		if ( pInstrument == nullptr ) {
			return;
		}
		pushInstrumentPropertyUndo(
			SE_setInstrumentPropertyAction::Property::LowerCc, "hihatMin",
			static_cast<float>( static_cast<int>( pInstrument->getLowerCc() ) ),
			static_cast<float>( m_pHihatMinRangeLCD->value() ) );
		m_pHihatMaxRangeLCD->setMinimum(
			static_cast<int>( m_pHihatMinRangeLCD->value() )
		);
	} );
	m_pHihatMinRangeLbl = new ClickableLabel(
		m_pInstrumentProp, QSize( 61, 10 ),
		pCommonStrings->getHihatMinRangeLabel()
	);
	m_pHihatMinRangeLbl->move( 144, 327 );

	m_pHihatMaxRangeLCD = new LCDSpinBox(
		m_pInstrumentProp, QSize( 59, 24 ), LCDSpinBox::Type::Int,
		static_cast<int>( Midi::ParameterMinimum ),
		static_cast<int>( Midi::ParameterMaximum )
	);
	m_pHihatMaxRangeLCD->move( 210, 303 );
	m_pHihatMaxRangeLCD->setToolTip( pCommonStrings->getActionSetHihatMaxRange() );
	m_pHihatMaxRangeLCD->setModifierTarget( Modifier::Drumkit );
	m_pHihatMaxRangeLCD->setObjectName( "InstrumentHihatMaxRangeLCD" );
	connect( m_pHihatMaxRangeLCD, &LCDSpinBox::valueAdjusted, [&]() {
		auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
		if ( pInstrument == nullptr ) {
			return;
		}
		pushInstrumentPropertyUndo(
			SE_setInstrumentPropertyAction::Property::HigherCc, "hihatMax",
			static_cast<float>( static_cast<int>( pInstrument->getHigherCc() ) ),
			static_cast<float>( m_pHihatMaxRangeLCD->value() ) );
		m_pHihatMinRangeLCD->setMaximum(
			static_cast<int>( m_pHihatMaxRangeLCD->value() )
		);
	} );
	m_pHihatMaxRangeLbl = new ClickableLabel(
		m_pInstrumentProp, QSize( 61, 10 ),
		pCommonStrings->getHihatMaxRangeLabel()
	);
	m_pHihatMaxRangeLbl->move( 208, 327 );

	updateEditor();
	updateIcons();
	updateMidiNoteLabel();
	updateStyleSheet();

	pHydrogenApp->addEventListener( this );
	connect( pHydrogenApp, &HydrogenApp::preferencesChanged,
			 this, &InstrumentEditor::onPreferencesChanged );
}

InstrumentEditor::~InstrumentEditor() {
}

void InstrumentEditor::leaveEvent( QEvent* ev ) {
	QWidget::leaveEvent( ev );
	// Close the per-parameter undo context opened by the rotary callbacks, so a
	// gesture (e.g. a rotary drag) collapses into one undo step and Undo/Redo
	// re-enable once the pointer leaves the editor (mirrors Widgets/EditorBase.h).
	HydrogenApp::get_instance()->endUndoContext();
}

void InstrumentEditor::drumkitLoadedEvent() {
	updateEditor();
}

void InstrumentEditor::instrumentParametersChangedEvent(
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
		// updateEditor() refreshes the control values + activation, but not the
		// filter-bypass icon; refresh it here so undo/redo of the bypass toggle
		// updates the icon too.
		updateIcons();
	}
}

void InstrumentEditor::selectedInstrumentChangedEvent() {
	updateEditor();
}

void InstrumentEditor::updateSongEvent( int nValue ) {
	// A new song got loaded
	if ( nValue == 0 ) {
		updateEditor();
	}
}

void InstrumentEditor::updateEditor() {
	auto pHydrogen = HydrogenApp::pHydrogen();
	const auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();

	auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();

	updateActivation();

	if ( pInstrument != nullptr ) {

		m_pNameLbl->setText( pInstrument->getName() );

		// ADSR
		m_pAttackRotary->setValue(
			sqrtf(pInstrument->getAdsr()->getAttack() / 100000.0), false,
			Event::Trigger::Suppress );
		m_pDecayRotary->setValue(
			sqrtf(pInstrument->getAdsr()->getDecay() / 100000.0), false,
			Event::Trigger::Suppress );
		m_pSustainRotary->setValue( pInstrument->getAdsr()->getSustain(),
									false, Event::Trigger::Suppress );
		const float fRelease =
			std::max( pInstrument->getAdsr()->getRelease() - 256.0, 0.0 );
		m_pReleaseRotary->setValue( sqrtf( fRelease / 100000.0 ), false,
									Event::Trigger::Suppress );
		// ~ ADSR

		// filter
		m_pFilterBypassButton->setChecked( ! pInstrument->isFilterActive() );
		m_pCutoffRotary->setValue( pInstrument->getFilterCutoff(), false,
								   Event::Trigger::Suppress );
		m_pResonanceRotary->setValue( pInstrument->getFilterResonance(),
									  false, Event::Trigger::Suppress );
		// ~ filter

		// pitch
		const QString sNewPitch = QString( "%1" )
			.arg( pInstrument->getPitchOffset(), -2, 'f', 2, '0' );

		if ( m_pPitchLCD->text() != sNewPitch ) {
			m_pPitchLCD->setText( sNewPitch );
		}

		// pitch offset

		/* fCoarsePitch is the closest integer to pitch_offset (represents the
		   pitch shift interval in half steps) while it is an integer number,
		   it's defined float to be used in next lines */
		float fCoarsePitch;

		// Since the 'fine' rotary covers values from -0.5 to 0.5 e.g. 1.5 can
		// be represented by both coarse: 2, fine: -0.5 and coarse: 1, fine:
		// 0.5. We need some extra logic to avoid unexpected jumping of the
		// rotaries.
		if ( m_pPitchFineRotary->getValue() == 0.5 &&
			 pInstrument->getPitchOffset() -
			 trunc( pInstrument->getPitchOffset() ) == 0.5 ) {
			fCoarsePitch = trunc( pInstrument->getPitchOffset() );
		}
		else if ( m_pPitchFineRotary->getValue() == -0.5 &&
				  trunc( pInstrument->getPitchOffset() ) -
				  pInstrument->getPitchOffset() == 0.5 ) {
			fCoarsePitch = ceil( pInstrument->getPitchOffset() );
		}
		else {
			fCoarsePitch = round( pInstrument->getPitchOffset() );
		}

		// fFinePitch represents the fine adjustment (between -0.5 and +0.5) if
		// pitch_offset has decimal part
		const float fFinePitch = pInstrument->getPitchOffset() - fCoarsePitch;

		if ( m_pPitchCoarseRotary->getValue() != fCoarsePitch ) {
			m_pPitchCoarseRotary->setValue( fCoarsePitch, false,
											Event::Trigger::Suppress );
		}
		if ( m_pPitchFineRotary->getValue() != fFinePitch ) {
			m_pPitchFineRotary->setValue( fFinePitch, false,
										  Event::Trigger::Suppress );
		}

		// pitch random
		m_pRandomPitchRotary->setValue( pInstrument->getRandomPitchFactor(),
										false, Event::Trigger::Suppress );
		// ~ pitch

		//Stop Note
		m_pIsStopNoteCheckBox->setChecked( pInstrument->isStopNotes() );

		//Ignore Velocity
		m_pApplyVelocity->setChecked( pInstrument->getApplyVelocity() );

		// instr gain
		m_pInstrumentGainLCD->setText(
			QString( "%1" ).arg( pInstrument->getGain(), -2, 'f', 2, '0' ) );
		m_pInstrumentGain->setValue( pInstrument->getGain(), false,
									 Event::Trigger::Suppress );

		// instr mute group
		m_pMuteGroupLCD->setValue(
			pInstrument->getMuteGroup(), Event::Trigger::Suppress );

		// midi out channel
		if ( pInstrument->getMidiOutChannel() == Midi::ChannelOff ||
             pInstrument->getMidiOutChannel() == Midi::ChannelAll ||
             pInstrument->getMidiOutChannel() == Midi::ChannelInvalid ) {
			// turn off
			m_pMidiOutChannelLCD->setValue( 0, Event::Trigger::Suppress );
		}
		else {
			m_pMidiOutChannelLCD->setValue(
				static_cast<int>( pInstrument->getMidiOutChannel() ),
				Event::Trigger::Suppress
			);
		}

		//midi out note
		m_pMidiOutNoteLCD->setValue(
			static_cast<int>( pInstrument->getMidiOutNote() ),
			Event::Trigger::Suppress
		);

		// hihat
		m_pHihatGroupLCD->setValue(
			pInstrument->getHihatGrp(), Event::Trigger::Suppress
		);
		m_pHihatMinRangeLCD->setValue(
			static_cast<int>( pInstrument->getLowerCc() ),
			Event::Trigger::Suppress
		);
		m_pHihatMaxRangeLCD->setValue(
			static_cast<int>( pInstrument->getHigherCc() ),
			Event::Trigger::Suppress
		);
		m_pHihatMinRangeLCD->setMaximum(
			static_cast<int>( pInstrument->getHigherCc() )
		);
		m_pHihatMaxRangeLCD->setMinimum(
			static_cast<int>( pInstrument->getLowerCc() )
		);
	}
	else {
		m_pNameLbl->setText( "" );
	}
}

void InstrumentEditor::step( Stepped property, int nSteps )
{
	if ( HydrogenApp::pEngine()->getSelectedInstrument() == nullptr ) {
		return;
	}

	// Stepping the widgets runs their callbacks, which push the undo
	// commands and keep dependent widgets, like the hi-hat range, in line.
	switch ( property ) {
	case Stepped::PitchCoarse:
		m_pPitchCoarseRotary->stepValue( nSteps );
		break;
	case Stepped::PitchFine:
		m_pPitchFineRotary->stepValue( nSteps );
		break;
	case Stepped::RandomPitch:
		m_pRandomPitchRotary->stepValue( nSteps );
		break;
	case Stepped::FilterCutoff:
		m_pCutoffRotary->stepValue( nSteps );
		break;
	case Stepped::FilterResonance:
		m_pResonanceRotary->stepValue( nSteps );
		break;
	case Stepped::Attack:
		m_pAttackRotary->stepValue( nSteps );
		break;
	case Stepped::Decay:
		m_pDecayRotary->stepValue( nSteps );
		break;
	case Stepped::Sustain:
		m_pSustainRotary->stepValue( nSteps );
		break;
	case Stepped::Release:
		m_pReleaseRotary->stepValue( nSteps );
		break;
	case Stepped::Gain:
		m_pInstrumentGain->stepValue( nSteps );
		break;
	case Stepped::MuteGroup:
		m_pMuteGroupLCD->stepValue( nSteps );
		break;
	case Stepped::MidiOutChannel:
		m_pMidiOutChannelLCD->stepValue( nSteps );
		break;
	case Stepped::MidiOutNote:
		m_pMidiOutNoteLCD->stepValue( nSteps );
		break;
	case Stepped::HihatGroup:
		m_pHihatGroupLCD->stepValue( nSteps );
		break;
	case Stepped::HihatMinRange:
		m_pHihatMinRangeLCD->stepValue( nSteps );
		break;
	case Stepped::HihatMaxRange:
		m_pHihatMaxRangeLCD->stepValue( nSteps );
		break;
	}
}

void InstrumentEditor::setFilterCutoff( float fCutoff )
{
	m_pCutoffRotary->setValue( fCutoff, true );
}

void InstrumentEditor::toggle( Toggled property )
{
	// The stop note check box stays enabled without an instrument.
	if ( HydrogenApp::pEngine()->getSelectedInstrument() == nullptr ) {
		return;
	}

	switch ( property ) {
	case Toggled::Filter:
		m_pFilterBypassButton->click();
		break;
	case Toggled::StopNotes:
		m_pIsStopNoteCheckBox->click();
		break;
	case Toggled::ApplyVelocity:
		m_pApplyVelocity->click();
		break;
	}
}

void InstrumentEditor::updateMidiNoteLabel() {
	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();
	if ( HydrogenApp::pPreferences()->getMidiInstrumentMap()->getOutput() ==
		 MidiInstrumentMap::Output::Offset ) {
		m_pMidiOutNoteLbl->setText( pCommonStrings->getMidiOutNoteOffsetLabel() );
	}
	else {
		m_pMidiOutNoteLbl->setText( pCommonStrings->getMidiOutNoteLabel() );
	}
}

void InstrumentEditor::onPreferencesChanged(
	const H2Core::Preferences::Changes& changes
)
{
	auto pPref = HydrogenApp::pPreferences();

	if ( changes & H2Core::Preferences::Changes::Colors ) {
		updateStyleSheet();
	}
	if ( changes & ( H2Core::Preferences::Changes::MidiTab ) ) {
		updateMidiNoteLabel();
	}
}

void InstrumentEditor::updateActivation()
{
    auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();
	if ( pInstrument != nullptr ) {
		m_pAttackRotary->setIsActive( true );
		m_pDecayRotary->setIsActive( true );
		m_pSustainRotary->setIsActive( true );
		m_pReleaseRotary->setIsActive( true );

		m_pPitchCoarseRotary->setIsActive( true );
		m_pPitchFineRotary->setIsActive( true );
		m_pRandomPitchRotary->setIsActive( true );

		m_pFilterBypassButton->setEnabled( true );
		m_pCutoffRotary->setIsActive( pInstrument->isFilterActive() );
		m_pResonanceRotary->setIsActive( pInstrument->isFilterActive() );

		m_pInstrumentGain->setIsActive( true );

		m_pApplyVelocity->setEnabled( true );
		m_pMuteGroupLCD->setIsActive( true );

		m_pMidiOutChannelLCD->setIsActive( true );
		m_pMidiOutChannelLCD->update();
		m_pMidiOutNoteLCD->setIsActive( true );

		m_pHihatGroupLCD->setIsActive( true );
		m_pHihatMinRangeLCD->setIsActive( true );
		m_pHihatMaxRangeLCD->setIsActive( true );
	}
	else {
		m_pNameLbl->setEnabled( false );

		m_pAttackRotary->setIsActive( false );
		m_pDecayRotary->setIsActive( false );
		m_pSustainRotary->setIsActive( false );
		m_pReleaseRotary->setIsActive( false );

		m_pPitchCoarseRotary->setIsActive( false );
		m_pPitchFineRotary->setIsActive( false );
		m_pPitchLCD->clear();
		m_pRandomPitchRotary->setIsActive( false );

		m_pFilterBypassButton->setEnabled( false );
		m_pFilterBypassButton->setChecked( false );
		m_pCutoffRotary->setIsActive( false );
		m_pResonanceRotary->setIsActive( false );

		m_pInstrumentGainLCD->clear();
		m_pInstrumentGain->setIsActive( false );

		m_pApplyVelocity->setEnabled( false );
		m_pApplyVelocity->setChecked( false );
		m_pMuteGroupLCD->setIsActive( false );
		m_pMuteGroupLCD->clear();

		m_pMidiOutChannelLCD->setIsActive( false );
		m_pMidiOutChannelLCD->clear();
		m_pMidiOutNoteLCD->setIsActive( false );
		m_pMidiOutNoteLCD->clear();

		m_pHihatGroupLCD->setIsActive( false );
		m_pHihatGroupLCD->clear();
		m_pHihatMinRangeLCD->setIsActive( false );
		m_pHihatMinRangeLCD->clear();
		m_pHihatMaxRangeLCD->setIsActive( false );
		m_pHihatMaxRangeLCD->clear();
	}
}

void InstrumentEditor::updateIcons()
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
	const QColor colorBackgroundDisabled =
		Skin::makeBackgroundColorInactive( Skin::toQColor( pColorTheme->m_midLightColor ) );

	auto pInstrument = HydrogenApp::pEngine()->getSelectedInstrument();

	if ( pInstrument != nullptr && pInstrument->isFilterActive() ) {
		Skin::setToolButtonIcon(
			m_pFilterBypassButton, sIconPath + "enabled.svg",
			colorBackgroundDisabled
		);
	}
	else {
		Skin::setToolButtonIcon(
			m_pFilterBypassButton, sIconPath + "disabled.svg",
			colorBackgroundDisabled
		);
	}
}

void InstrumentEditor::updateStyleSheet() {
	const auto pColorTheme = HydrogenApp::pPreferences()->getColorTheme();

	setStyleSheet(
		QString( "\
ClickableLabel {                     \
    background: %1;           \
 }                           \
%2" )
		// Color hard-coded to the hue used in the background PNG
		.arg( QColor( 78, 83, 95 ).name() )
        .arg( Skin::getToolButtonStyle( Skin::toQColor( pColorTheme->m_midLightColor ) ) )
	);
}
