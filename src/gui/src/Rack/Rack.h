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


#ifndef H2C_RACK_H
#define H2C_RACK_H

#include <core/Object.h>
#include <core/Preferences/Preferences.h>

#include <QtGui>
#include <QtWidgets>

#include "ComponentEditor/ComponentView.h"
#include "../Widgets/WidgetWithScalableFont.h"
#include "../Skin.h"

class ComponentEditor;
class InstrumentEditor;
class SoundLibraryPanel;

/** \ingroup docGUI*/
class Rack : public QTabWidget,
			 protected WidgetWithScalableFont<5, 6, 7>,
			 private H2Core::Object<Rack> {
	H2_OBJECT( Rack )
	Q_OBJECT

   public:
	enum class Tab { InstrumentEditor, ComponentEditor, SoundLibrary };

	/** 450 - InstrumentEditor layer view +
	 * 24 - tab button */
	static constexpr int m_nMinimumHeight = 450;
	static constexpr int nWidth = ComponentView::nWidth + Skin::nScrollBarWidth;

	explicit Rack( QWidget* pParent );
	~Rack();

	ComponentEditor* getComponentEditor() const;
	InstrumentEditor* getInstrumentEditor() const;
	SoundLibraryPanel* getSoundLibraryPanel() const;

	/** Brings @a tab to the front. showInstrument() and friends, used by
	 * the #ShotList, only enable their tab. */
	void showTab( Tab tab );

   public slots:
	/** Used by the #Shotlist*/
	void showInstrument();
	void showComponents();
	void showSoundLibrary();
	void onPreferencesChanged( const H2Core::Preferences::Changes& changes );

   private:
	void updateStyleSheet();
	void updateIcons();

	ComponentEditor* m_pComponentEditor;
	InstrumentEditor* m_pInstrumentEditor;

	SoundLibraryPanel* m_pSoundLibraryPanel;
};

inline ComponentEditor* Rack::getComponentEditor() const {
	return m_pComponentEditor;
}
inline InstrumentEditor* Rack::getInstrumentEditor() const {
	return m_pInstrumentEditor;
}
inline SoundLibraryPanel* Rack::getSoundLibraryPanel() const {
	return m_pSoundLibraryPanel;
}

#endif
