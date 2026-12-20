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

#ifndef H2C_COMPONENTS_EDITOR_H
#define H2C_COMPONENTS_EDITOR_H

#include <QtGui>
#include <QtWidgets>

#include <memory>
#include <vector>

#include <core/Basics/Instrument.h>
#include <core/Object.h>

#include "../../EventListener.h"
#include "../../Widgets/WidgetWithScalableFont.h"
#include "../../WidgetScrollArea.h"

class ComponentView;

namespace H2Core {
class Drumkit;
}

/** Editor to add, delete, and manipulate all components contained in an
 * #H2Core::Instrument.
 *
 * \ingroup docGUI*/
class ComponentEditor : public QWidget,
						 protected WidgetWithScalableFont<10, 12, 14>,
						 public H2Core::Object<ComponentEditor>,
						 public EventListener {
	H2_OBJECT( ComponentEditor )
	Q_OBJECT

   public:
	explicit ComponentEditor( QWidget* pParent );
	~ComponentEditor();

	void updateColors();
	void updateComponents();
	void updateIcons();
	void updateEditor();
	void updateStyleSheet();

	// implements EventListener interface
	void drumkitLoadedEvent() override;
	void instrumentLayerChangedEvent( int nId ) override;
	void instrumentParametersChangedEvent( int ) override;
	void selectedInstrumentChangedEvent() override;
	void updateSongEvent( int ) override;
	// ~ implements EventListener interface

	/** @returns the view of the current component or `nullptr` if the
	 * selected instrument has no components. */
	ComponentView* getCurrentView() const;
	/** @returns the index of the current component, -1 if there is none. */
	int getCurrentComponent() const;
	/** Makes @a nComponent, clamped to the existing ones, the current
	 * component. */
	void setCurrentComponent( int nComponent );
	/** Moves the current component by @a nDelta and expands its view. */
	void moveCurrentComponent( int nDelta );
	/** Moves the selected layer of the current component by @a nDelta. */
	void moveSelectedLayer( int nDelta );
	/** Makes @a nComponent of the selected instrument current, expands its
	 * view and selects its layer @a nLayer, as a click on the layer does. */
	void showLayer( int nComponent, int nLayer );
	const std::vector<ComponentView*>& getComponentViews() const;

	void setVisible( bool bVisible ) override;

   public slots:
	void addComponent();
	void onPreferencesChanged( const H2Core::Preferences::Changes& changes );

   private:
	void updateSize();
	/** Expands the view of the current component and scrolls to it. */
	void showCurrentView();
	/** Creates, assigns and removes views to match the components of the
	 * selected instrument. */
	void updateComponentViews();

	QWidget* m_pComponentsWidget;
	QVBoxLayout* m_pComponentsLayout;

	WidgetScrollArea* m_pScrollArea;

	std::vector<ComponentView*> m_componentViews;

	/** Index of the current component in #m_componentViews. */
	int m_nCurrentComponent;
	/** Editing an instrument replaces it by a copy within the same drumkit.
	 * The copy keeps the id, so drumkit and id identify the instrument the
	 * current component belongs to. */
	std::weak_ptr<H2Core::Drumkit> m_pCurrentDrumkit;
	H2Core::Instrument::Id m_currentInstrumentId;
};

inline int ComponentEditor::getCurrentComponent() const {
	return m_nCurrentComponent;
}
inline const std::vector<ComponentView*>& ComponentEditor::getComponentViews()
	const {
	return m_componentViews;
}

#endif
