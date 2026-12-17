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

#ifndef H2C_SONG_EDITOR_PANEL_BPM_WIDGET_H
#define H2C_SONG_EDITOR_PANEL_BPM_WIDGET_H

#include <QDialog>
#include "ui_SongEditorPanelBpmWidget_UI.h"
#include <core/Object.h>

///
///
namespace H2Core
{


/** \ingroup docGUI*/
class SongEditorPanelBpmWidget :  public QDialog, public Ui_SongEditorPanelBpmWidget_UI,  public H2Core::Object<SongEditorPanelBpmWidget>
{
    H2_OBJECT(SongEditorPanelBpmWidget)

//lineEditBEAT
//lineEditBPM
//deleteBtn

	Q_OBJECT
	public:
	SongEditorPanelBpmWidget( QWidget* pParent, int nColumn, bool bTempoMarkerPresent );
		~SongEditorPanelBpmWidget();

		/** Sets the tempo marker at @a nColumn to @a fBpm and moves it to
		 * @a nNewColumn as one undo step, as OK does. Without a marker at
		 * @a nColumn, one is added. */
		static void setTempoMarker( int nColumn, int nNewColumn, float fBpm );
		/** Deletes the tempo marker at @a nColumn as one undo step, as the
		 * delete button does. Nothing happens without a marker. */
		static void deleteTempoMarker( int nColumn );

	private slots:

		void on_CancelBtn_clicked();
		void on_okBtn_clicked();
		void on_deleteBtn_clicked();

private:
	int m_nColumn;
	bool m_bTempoMarkerPresent;
};

}
#endif
