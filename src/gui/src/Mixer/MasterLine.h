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
#ifndef H2C_MASTER_LINE_H
#define H2C_MASTER_LINE_H

#include <QtGui>
#include <QtWidgets>

#include <core/Object.h>

class Button;
class ClickableLabel;
class Fader;
class LCDDisplay;
class MuteButton;
class Rotary;
class WidgetWithInput;

#include "../Widgets/PixmapWidget.h"

/** \ingroup docGUI*/
class MasterLine: public PixmapWidget, public H2Core::Object<MasterLine>
{
	H2_OBJECT(MasterLine)
	Q_OBJECT

public:
		static constexpr int nWidth = 126;
		static constexpr int nHeight = 284;

	explicit MasterLine(QWidget* parent);
	~MasterLine();

		void updateColors();
	void	updateLine();
	void	updatePeaks();

		/** Act like the widgets of the master strip. */
		void toggleMute();
		/** Changes the mute like a click on its button in case it differs
		 * from @a bMuted. */
		void setMuted( bool bMuted );
		void stepVolume( int nSteps );
		/** Like an edit of the fader. Values beyond its range are
		 * clamped. */
		void setVolume( float fVolume );
		void stepHumanizeVelocity( int nSteps );
		void stepHumanizeTime( int nSteps );
		void stepSwing( int nSteps );

protected:
		/** Closes the per-property undo context (see the master-edit callbacks)
		 * so a gesture forms a single undo step once the pointer leaves the
		 * strip. */
		void leaveEvent( QEvent* ev ) override;

private:
		/** For how many more peak update cycles to keep the same text in the
		 * peak level display. */
		int m_nCycleKeepPeakText;
	float			m_fOldMaxPeak;

	Fader*			m_pFader;

	ClickableLabel* m_pMasterLbl;
	ClickableLabel* m_pHumanizeLbl;
	ClickableLabel* m_pSwingLbl;
	ClickableLabel* m_pTimingLbl;
	ClickableLabel* m_pVelocityLbl;

	LCDDisplay *	m_pPeakLCD;

	Rotary *		m_pSwingRotary;
	Rotary *		m_pHumanizeTimeRotary;
	Rotary *		m_pHumanizeVelocityRotary;

	MuteButton*		m_pMuteBtn;
};

#endif
