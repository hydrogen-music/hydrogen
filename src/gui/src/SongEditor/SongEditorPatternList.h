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

#ifndef H2C_SONG_EDITOR_PATTERN_LIST_H
#define H2C_SONG_EDITOR_PATTERN_LIST_H

#include <memory>

#include <unistd.h>

#include <QList>
#include <QtGui>
#include <QtWidgets>

#include <core/Object.h>
#include "../Widgets/WidgetWithScalableFont.h"
#include "Selection.h"

namespace H2Core {
class License;
class Pattern;
}  // namespace H2Core

class InlineEdit;

///
/// Song editor pattern list
///
/** \ingroup docGUI*/
class SongEditorPatternList : public QWidget,
							  protected WidgetWithScalableFont<8, 10, 12>,
							  public H2Core::Object<SongEditorPatternList> {
	H2_OBJECT( SongEditorPatternList )
	Q_OBJECT

   public:
	static constexpr int nWidth = 200;
	static constexpr int nMargin = 25;

	explicit SongEditorPatternList( QWidget* parent );
	~SongEditorPatternList();

	SongEditorPatternList( const SongEditorPatternList& ) = delete;
	SongEditorPatternList& operator=( const SongEditorPatternList& rhs
	) = delete;

	void movePatternLine( int, int );
	int getGridHeight() { return m_nGridHeight; }

	void updateEditor();

	/** Selects the pattern in row @a nRow, as a click on it does. */
	void selectPattern( int nRow );
	/** Toggles the pattern in row @a nRow as next pattern, as a click on
	 * its left edge does in stacked mode. */
	void toggleNextPattern( int nRow );

	/** @name Functions of the popup menu
	 * Each acts on the pattern in row @a nRow and does nothing if there is
	 * none. Used by the keyboard shortcuts as well. */
	///@{
	void patternPopup_save( int nRow );
	void patternPopup_saveAs( int nRow );
	void patternPopup_replace( int nRow );
	void patternPopup_properties( int nRow );
	void patternPopup_delete( int nRow );
	void patternPopup_duplicate( int nRow );
	void patternPopup_fill( int nRow );
	void patternPopup_virtualPattern( int nRow );
	void inlineEditPatternName( int nRow );
	///@}

   public slots:
	void patternPopup_edit();
	void inlineEditingAccepted();
	void inlineEditingRejected();

   private:

	int yToRow( int nY ) const;

	void dragEnterEvent( QDragEnterEvent* event ) override;
	void dragMoveEvent( QDragMoveEvent* ev ) override;
	void dropEvent( QDropEvent* event ) override;
	void leaveEvent( QEvent* ev ) override;
	void mouseDoubleClickEvent( QMouseEvent* ev ) override;
	void mouseMoveEvent( QMouseEvent* event ) override;
	void mousePressEvent( QMouseEvent* ev ) override;
	void paintEvent( QPaintEvent* ev ) override;

	void createBackground();

	int m_nGridHeight;
	int m_nWidth;
	static constexpr int m_nInitialHeight = 10;
	int m_nRowClicked;

	QPixmap* m_pBackgroundPixmap;
	bool m_bBackgroundInvalid;

	QPixmap m_playingPattern_on_Pixmap;
	QPixmap m_playingPattern_off_Pixmap;
	QPixmap m_playingPattern_empty_Pixmap;

	QMenu* m_pPatternPopup;
	InlineEdit* m_pInlineEdit;
	std::shared_ptr<H2Core::Pattern> m_pPatternBeingEdited;

	DragScroller* m_pDragScroller;

	QPointF m_dragStartPoint;
	quint64 m_dragStartTimeStamp;
	/** A value of -1 will cause the rendering to be omitted. */
	int m_nLastDragRow;

	/**
	 * Specifies the row the mouse cursor is currently hovered
	 * over. -1 for no cursor.
	 */
	int m_nRowHovered;
};

#endif
