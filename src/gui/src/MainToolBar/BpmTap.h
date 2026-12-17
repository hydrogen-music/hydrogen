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

#ifndef H2C_BEAT_TAP_H
#define H2C_BEAT_TAP_H

#include <core/Object.h>

#include <memory>

#include <QtGui>
#include <QtWidgets>

#include "../Widgets/WidgetWithScalableFont.h"

class MidiLearnableToolButton;

namespace H2Core {
	class MidiAction;
}

class BpmTap : public QWidget,
			   protected WidgetWithScalableFont<8, 10, 12>,
			   public H2Core::Object<BpmTap>
{
    H2_OBJECT(BpmTap)
	Q_OBJECT

public:
		static constexpr int nMargin = 1;

		explicit BpmTap( QWidget* pParent );
		~BpmTap();

		void setBackgroundColor( const QColor& color );
		void setBorderColor( const QColor& color );

		void updateBpmTap();
		void updateIcons();
		void updateStyleSheet();

		/** Whether tapping is possible. Not while the tempo is set by an
		 * external JACK Timebase controller, by MIDI clock or by the
		 * Timeline. */
		static bool isTapAvailable();
		/** Cycles the length of the tapped note like the buttons do. Positive
		 * @a nSteps mean longer notes. */
		void stepBeatLength( int nSteps );
		/** Cycles the number of taps averaged through 2 to 16 like the buttons
		 * do. */
		void stepTotalBeats( int nSteps );
		/** A tap of the tap button in tap tempo mode. */
		void tapTempo();
		/** A tap of the tap button in BeatCounter mode. */
		void countBeat();

private:
		void updateBeatCounterSettings();

		QString m_sJackActiveToolTip;
		QString m_sTimelineActiveToolTip;

		QAction* m_pTapTempoAction;
		QAction* m_pBeatCounterTapAction;
		QAction* m_pBeatCounterTapAndPlayAction;

		/** Midi actions associated with the particular button states. */
		std::shared_ptr<H2Core::MidiAction> m_pTapTempoMidiAction;
		std::shared_ptr<H2Core::MidiAction> m_pBeatCounterMidiAction;

		MidiLearnableToolButton* m_pTapButton;

		QWidget* m_pBackground;
		QWidget* m_pBeatLengthButtonsGroup;
		QToolButton* m_pBeatLengthUpBtn;
		QToolButton* m_pBeatLengthDownBtn;
		QLabel* m_pBeatLengthLabel;
		QLabel* m_pTotalBeatsLabel;
		QWidget* m_pTotalBeatsButtonsGroup;
		QToolButton* m_pTotalBeatsUpBtn;
		QToolButton* m_pTotalBeatsDownBtn;

		QColor m_backgroundColor;
};

inline void BpmTap::setBackgroundColor( const QColor& color ) {
	m_backgroundColor = color;
}

#endif
