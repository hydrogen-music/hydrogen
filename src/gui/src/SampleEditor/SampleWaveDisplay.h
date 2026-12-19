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

#ifndef H2C_SAMPLE_WAVE_DISPLAY
#define H2C_SAMPLE_WAVE_DISPLAY

#include "../Widgets/WaveDisplay.h"
#include "SampleEditor.h"

#include <QtGui>
#include <QtWidgets>

#include <core/Object.h>

#include <memory>

namespace H2Core {
class Sample;
}

/** \ingroup docGUI*/
class SampleWaveDisplay : public WaveDisplay,
						  public H2Core::Object<SampleWaveDisplay> {
	H2_OBJECT( SampleWaveDisplay )
	Q_OBJECT

   public:
	static constexpr int nWidth = 636;
	static constexpr int nHeight = 132;
	static constexpr int nHandleHeight = 20;
	static constexpr int nHandleMargin = 5;
	static constexpr int nHandleSlope = 3;
	static constexpr int nHandleWidth = 15;
	static constexpr int nHoveredAlpha = 110;
	static constexpr int nHoveredHalo = 3;

	explicit SampleWaveDisplay(
		SampleEditor* pParent,
		WaveDisplay::Channel channel
	);
	~SampleWaveDisplay();

	void setSlidersLocked( bool bLocked );

   private:
	void leaveEvent( QEvent* pEv ) override;
	void mouseMoveEvent( QMouseEvent* ev ) override;
	void mousePressEvent( QMouseEvent* ev ) override;
	void mouseReleaseEvent( QMouseEvent* ev ) override;
	void paintEvent( QPaintEvent* ev ) override;

	SampleEditor::Slider intersectWith( const QPointF& point ) const;
	void renderSlider( QPainter* painter, SampleEditor::Slider slider );

	/** In case there are more frames in the sample than the width of the widget
	 * in pixel (very likely), we have to rescale the coordinates. */
	int frameToX( long long nFrame ) const;
	long long xToFrame( int nX ) const;

	SampleEditor* m_pSampleEditor;

	bool m_bSlidersLocked;

	/** The loops when the drag started. The drag pushes a single undo
	 * command on release, whose undo restores them. */
	H2Core::Sample::Loops m_oldLoops;

	/** We only change for the vicinity of a slider once when pressing the left
	 * mouse button. Else we would risk loosing it on faster mouse movements. */
	bool m_bDragStarted;
};

inline void SampleWaveDisplay::setSlidersLocked( bool bLocked )
{
	m_bSlidersLocked = bLocked;
}

#endif
