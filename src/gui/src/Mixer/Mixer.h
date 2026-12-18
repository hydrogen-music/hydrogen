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


#ifndef H2C_MIXER_H
#define H2C_MIXER_H

#include <QtGui>
#include <QtWidgets>

#include <core/Globals.h>
#include <core/Object.h>
#include <core/Preferences/Preferences.h>

#include "MixerLine.h"
#include "../EventListener.h"

class Button;
class MasterLine;
class PixmapWidget;

/** \ingroup docGUI*/
class Mixer : public QWidget, public EventListener, public H2Core::Object<Mixer>
{
	H2_OBJECT(Mixer)
	Q_OBJECT
	public:

		/** Defines the rate using which the peaks in the Mixer are update. */
		static constexpr int nPeakTimeoutMs = 50;
	static constexpr int nMinimumFaderPanelWidth = MixerLine::nWidth * 4;

		explicit Mixer(QWidget* parent);
		~Mixer();

		void updateMixer();
		/** Strip of instrument @a nInstrument of the kit. nullptr if there
		 * is none, e.g. while the mixer was not shown yet. */
		MixerLine* getMixerLine( int nInstrument ) const;
		MasterLine* getMasterLine() const;
		/** Like a click on the button showing the instrument peaks. */
		void toggleShowInstrumentPeaks();

		void showEvent( QShowEvent *ev ) override;
		void hideEvent( QHideEvent *ev ) override;
		void resizeEvent( QResizeEvent *ev ) override;

	public slots:
		void updatePeaks();
		void showPeaksBtnClicked();
		void openMixerSettingsDialog();
		void closeEvent(QCloseEvent *event) override;
		void onPreferencesChanged( const H2Core::Preferences::Changes& changes );

	private:
		QHBoxLayout *			m_pFaderHBox;

		QScrollArea*			m_pFaderScrollArea;
		Button *				m_pShowPeaksBtn;
		Button *				m_pOpenMixerSettingsBtn;
		MasterLine *		m_pMasterLine;

		QWidget *				m_pFaderPanel;
		std::vector<MixerLine*>	m_mixerLines;

		QTimer *				m_pUpdateTimer;

		// Implements EventListener interface
		virtual void drumkitLoadedEvent() override;
		virtual void instrumentMuteSoloChangedEvent( int ) override;
		virtual void instrumentParametersChangedEvent( int ) override;
		virtual void mixerSettingsChangedEvent() override;
		virtual void noteRenderEvent( int nInstrument ) override;
		virtual void selectedInstrumentChangedEvent() override;
		void updatePreferencesEvent( int ) override;
		virtual void updateSongEvent( int nValue ) override;
		// ~ Implements EventListener interface

	void resizeFaderPanel();

};



#endif
