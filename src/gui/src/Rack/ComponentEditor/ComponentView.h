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

#ifndef H2C_COMPONENT_VIEW_H
#define H2C_COMPONENT_VIEW_H

#include <QtGui>
#include <QtWidgets>

#include <memory>

#include <core/Object.h>
#include <core/Preferences/Preferences.h>

#include "LayerPreview.h"
#include "../../Widgets/Rotary.h"
#include "../../Widgets/WidgetWithScalableFont.h"

namespace H2Core {
	class InstrumentComponent;
}

class ClickableLabel;
class InlineEdit;
class LCDCombo;
class LCDDisplay;
class LayerWaveDisplay;
class MuteButton;
class SoloButton;

/** Editor for all layers and settings contained in one
 * #H2Core::InstrumentComponent.
 *
 * \ingroup docGUI*/
class ComponentView : public QWidget,
					  protected WidgetWithScalableFont<10, 12, 14>,
					  public H2Core::Object<ComponentView>
{
	H2_OBJECT(ComponentView)
	Q_OBJECT

	public:
		static constexpr int nWidth = 290;

		static constexpr int nVerticalSpacing = 5;
		static constexpr int nHeaderHeight = 28;
		static constexpr int nHeaderSpacing = 1;
		static constexpr int nSeparatorHeight = 1;
		static constexpr int nToolBarHeight = 28;
		static constexpr int nButtonWidth = 21;
		static constexpr int nButtonHeight = 22;
		static constexpr int nExpansionButtonWidth = 14;
		static constexpr int nSampleSelectionHeight = 18;
		static constexpr int nLayerPreviewHeight =
			LayerPreview::nHeader +
			LayerPreview::nLayerHeight * 17; // max layers
		static constexpr int nWaveDisplayHeight = 58;
		static constexpr int nLabelHeight = 10;
		static constexpr int nMargin = 7;
		/** Range of the layer gain rotary. */
		static constexpr float fLayerGainMinimum = 0.0;
		static constexpr float fLayerGainMaximum = 5.0;
		static constexpr int nExpandedHeight =
			ComponentView::nVerticalSpacing * 7 +
			ComponentView::nHeaderHeight +
			ComponentView::nToolBarHeight +
			ComponentView::nLayerPreviewHeight +
			ComponentView::nWaveDisplayHeight +
			Rotary::nHeight +
			ComponentView::nLabelHeight +
			ComponentView::nMargin;

		explicit ComponentView( QWidget* pParent,
								std::shared_ptr<H2Core::InstrumentComponent> );
		~ComponentView();

		void updateColors();
		void updateIcons();
		void updateStyleSheet();
		void updateView();

		void accountForScrollbar( bool bScrollBarVisible );

		int getExpandedHeight() const;
		bool getIsExpanded() const;
		void expand();
		void collapse();

		/** Whether shortcuts of the component editor act on this view. It is
		 * highlighted. */
		bool getIsCurrent() const;
		void setIsCurrent( bool bIsCurrent );

		/** @name Component toolbar
		 * Also used by the shortcuts of the component editor. @{ */
		void toggleExpanded();
		/** Starts the inline edit of the component name. */
		void startRenaming();
		void duplicateComponent();
		void deleteComponent();
		void toggleMute();
		void toggleSolo();
		/** Changes the gain by @a nSteps keyboard steps of its rotary. */
		void stepGain( int nSteps );
		/** Switches to the next sample selection algorithm. */
		void cycleSampleSelection();
		/** @} */

		/** @name Layer toolbar
		 * Also used by the shortcuts of the component editor. Except for
		 * addNewLayer(), they act on the selected layer. @{ */
		/** Whether there is a layer at the selected index. */
		bool hasSelectedLayer() const;
		/** Opens an #AudioFileBrowser to add layers. */
		void addNewLayer();
		/** Inserts a copy of the selected layer after it and selects it. */
		void duplicateLayer();
		void removeLayerButtonClicked();
		void toggleLayerMute();
		void toggleLayerSolo();
		/** Change the layer properties by @a nSteps keyboard steps of their
		 * rotaries. */
		void stepLayerGain( int nSteps );
		void stepLayerPitchCoarse( int nSteps );
		void stepLayerPitchFine( int nSteps );
		/** Sets the gain by its rotary, as turning it does. */
		void setLayerGain( float fGain );
		/** Sets the pitch in semitones, as the coarse and fine rotaries do
		 * together. Clamped to the pitch range. */
		void setLayerPitch( float fPitch );
		/** @} */

		std::shared_ptr<H2Core::InstrumentComponent> getComponent() const;
		LayerPreview* getLayerPreview() const;
		int getSelectedLayer() const;

        /** In case @a sInputSamplePath is empty, an #AudioFileBrowser instance
         * will be opened to let the user choose a new file. */
		void replaceLayer( int nLayer, const QString& sInputSamplePath );
		void setComponent( std::shared_ptr<H2Core::InstrumentComponent> );
		void setLayers(
			QStringList filePaths,
			bool bRenameComponent,
			bool bRenameInstrument,
			bool bAutoVelocity
		);
		void setSelectedLayer( int nLayer );

	public slots:
		void showSampleEditor();

	signals:
		void expandedOrCollapsed();
		/** The mouse was pressed somewhere within the view. */
		void pressed();

	private slots:
		void sampleSelectionChanged( int );
		void waveDisplayDoubleClicked( QWidget *pRef );


	protected:
		/** Closes the per-property undo context (see the component/layer
		 * callbacks) so a gesture forms a single undo step once the pointer
		 * leaves the view. */
		void leaveEvent( QEvent* ev ) override;
		bool eventFilter( QObject* pWatched, QEvent* pEvent ) override;
		void mousePressEvent( QMouseEvent* pEvent ) override;

	private:
		/** Resolve the selected instrument's index and this view's component
		 * index for the undo commands. Returns false if unavailable. */
		bool resolveIndices( int& nInstrument, int& nComponent ) const;

		std::shared_ptr<H2Core::InstrumentComponent> m_pComponent;
		int m_nSelectedLayer;

		bool m_bIsExpanded;
		bool m_bIsCurrent;

		void updateActivation();
		void updatePitchDisplay();
		void updateVisibility();

		QVBoxLayout* m_pVBoxMainLayout;

		QPushButton* m_pShowLayersBtn;
		InlineEdit* m_pInlineEdit;
		ClickableLabel* m_pComponentNameLbl;

		QWidget* m_pSeparatorComponent;
		QVBoxLayout* m_pSeparatorLayout;

		QToolBar* m_pToolBarComponent;
		QToolButton* m_pNewComponentButton;
		QToolButton* m_pDuplicateComponentButton;
		QToolButton* m_pDeleteComponentButton;
		SoloButton* m_pComponentSoloBtn;
		MuteButton* m_pComponentMuteBtn;
		Rotary* m_pComponentGainRotary;

		QWidget* m_pComponentWidget;
		QWidget* m_pLayerWidget;

		LayerPreview *m_pLayerPreview;

		QToolBar* m_pToolBarLayer;
		QToolButton* m_pNewLayerButton;
		QToolButton* m_pReplaceLayerButton;
		QToolButton* m_pDuplicateLayerButton;
		QToolButton* m_pDeleteLayerButton;
		QToolButton* m_pEditLayerButton;
		SoloButton* m_pLayerSoloBtn;
		MuteButton* m_pLayerMuteBtn;
		Rotary *m_pLayerGainRotary;

		LCDDisplay *m_pLayerPitchLCD;
		ClickableLabel* m_pLayerPitchLbl;
		Rotary *m_pLayerPitchCoarseRotary;
		ClickableLabel* m_pLayerPitchCoarseLbl;
		Rotary *m_pLayerPitchFineRotary;
		ClickableLabel* m_pLayerPitchFineLbl;

		//LCDCombo *__pattern_size_combo;
		LCDCombo *m_pSampleSelectionCombo;
		ClickableLabel* m_pSampleSelectionLbl;
		void setupSampleSelectionCombo();

		LayerWaveDisplay *m_pLayerWaveDisplay;
};

inline bool ComponentView::getIsExpanded() const {
	return m_bIsExpanded;
}
inline bool ComponentView::getIsCurrent() const {
	return m_bIsCurrent;
}
inline std::shared_ptr<H2Core::InstrumentComponent> ComponentView::getComponent() const {
	return m_pComponent;
}
inline LayerPreview* ComponentView::getLayerPreview() const {
	return m_pLayerPreview;
}
inline int ComponentView::getSelectedLayer() const {
	return m_nSelectedLayer;
}

inline void ComponentView::setSelectedLayer( int nLayer ) {
	if ( m_nSelectedLayer != nLayer ) {
		m_nSelectedLayer = nLayer;
	}
}

#endif
