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

#ifndef H2C_INSTRUMENT_EDITOR_H
#define H2C_INSTRUMENT_EDITOR_H

#include <QtGui>
#include <QtWidgets>
#include <memory>

#include <core/Object.h>
#include <core/Preferences/Preferences.h>

#include "../EventListener.h"
#include "../Widgets/PixmapWidget.h"
#include "../Widgets/WidgetWithScalableFont.h"

class ClickableLabel;
class InlineEdit;
class LCDDisplay;
class LCDSpinBox;
class Rotary;

/** Editor for all general #H2core::Instrument properties affecting all
 * components and layers.
 *
 * \ingroup docGUI*/
class InstrumentEditor : public QWidget,
						 protected WidgetWithScalableFont<10, 12, 14>,
						 public H2Core::Object<InstrumentEditor>,
						 public EventListener {
	H2_OBJECT(InstrumentEditor)
	Q_OBJECT

	public:
		/** Range of the fine pitch rotary for both the overall instrument pitch
		 * as well as for the layer pitch. */
		static constexpr float nPitchFineControl = 0.5;
		static constexpr int nMargin = 5;
		/** Range of the filter cutoff rotary. */
		static constexpr float fFilterCutoffMinimum = 0.0;
		static constexpr float fFilterCutoffMaximum = 1.0;

		explicit InstrumentEditor( QWidget* pParent );
		~InstrumentEditor();

		// implements EventListener interface
		void drumkitLoadedEvent() override;
		void instrumentParametersChangedEvent( int ) override;
		void selectedInstrumentChangedEvent() override;
		void updateSongEvent( int ) override;
		// ~ implements EventListener interface

		void updateEditor();
		void updateMidiNoteLabel();

		/** Properties of the selected instrument changed in steps by the
		 * shortcuts of the editor. */
		enum class Stepped {
			PitchCoarse,
			PitchFine,
			RandomPitch,
			FilterCutoff,
			FilterResonance,
			Attack,
			Decay,
			Sustain,
			Release,
			Gain,
			MuteGroup,
			MidiOutChannel,
			MidiOutNote,
			HihatGroup,
			HihatMinRange,
			HihatMaxRange
		};
		/** Changes @a property by @a nSteps steps of its widget, as arrow
		 * keys do, clamped to the range of the widget. Nothing happens
		 * while the widget is inactive, e.g. cutoff and resonance while
		 * the filter is bypassed. */
		void step( Stepped property, int nSteps );
		/** Sets the filter cutoff of the selected instrument by its rotary,
		 * as turning it does. Nothing happens while the filter is
		 * bypassed. */
		void setFilterCutoff( float fCutoff );

		/** Properties of the selected instrument toggled by the shortcuts
		 * of the editor. */
		enum class Toggled { Filter, StopNotes, ApplyVelocity };
		void toggle( Toggled property );

	   public slots:
		void onPreferencesChanged( const H2Core::Preferences::Changes& changes
		);

	protected:
		/** Closes the per-parameter undo context (see the rotary callbacks) so a
		 * gesture forms a single undo step once the pointer leaves the editor. */
		void leaveEvent( QEvent* ev ) override;

	   private:
		void updateActivation();
		void updateIcons();
		void updateStyleSheet();

		PixmapWidget *m_pInstrumentProp;
		ClickableLabel *m_pNameLbl;
		InlineEdit *m_pInlineEdit;

		// ADSR
		Rotary *m_pAttackRotary;
		Rotary *m_pDecayRotary;
		Rotary *m_pSustainRotary;
		Rotary *m_pReleaseRotary;
		ClickableLabel* m_pAttackLbl;
		ClickableLabel* m_pDecayLbl;
		ClickableLabel* m_pSustainLbl;
		ClickableLabel* m_pReleaseLbl;

		// Instrument pitch
		Rotary *m_pPitchCoarseRotary;
		Rotary *m_pPitchFineRotary;
		Rotary *m_pRandomPitchRotary;
		LCDDisplay *m_pPitchLCD;
		ClickableLabel* m_pPitchLbl;
		ClickableLabel* m_pPitchCoarseLbl;
		ClickableLabel* m_pPitchFineLbl;
		ClickableLabel* m_pPitchRandomLbl;

		// Low pass filter
		QToolButton *m_pFilterBypassButton;
		Rotary *m_pCutoffRotary;
		Rotary *m_pResonanceRotary;
		ClickableLabel* m_pCutoffLbl;
		ClickableLabel* m_pResonanceLbl;

		// Instrument gain
		LCDDisplay *m_pInstrumentGainLCD;
		Rotary *m_pInstrumentGain;
		ClickableLabel *m_pGainLbl;

		QCheckBox *m_pApplyVelocity;
		ClickableLabel *m_pApplyVelocityLbl;
		QCheckBox* m_pIsStopNoteCheckBox;
		ClickableLabel *m_pIsStopNoteLbl;

		// Instrument mute group
		LCDSpinBox *m_pMuteGroupLCD;
		ClickableLabel *m_pMuteGroupLbl;

		// Instrument midi out
		LCDSpinBox *m_pMidiOutChannelLCD;
		ClickableLabel* m_pMidiOutChannelLbl;

		LCDSpinBox *m_pMidiOutNoteLCD;
		ClickableLabel* m_pMidiOutNoteLbl;

		// Instrument hihat

		LCDSpinBox *m_pHihatGroupLCD;
		ClickableLabel* m_pHihatGroupLbl;

		LCDSpinBox *m_pHihatMinRangeLCD;
		ClickableLabel* m_pHihatMinRangeLbl;

		LCDSpinBox *m_pHihatMaxRangeLCD;
		ClickableLabel* m_pHihatMaxRangeLbl;
};

#endif
