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

#include <QtGui>
#include <QtWidgets>

#include "UndoActions.h"
#include "../HydrogenApp.h"
#include <core/CommonStrings.h>
#include "SongEditorPanelBpmWidget.h"
#include "../Widgets/Button.h"

#include <core/Basics/Song.h>
#include <core/Hydrogen.h>
#include <core/Timeline.h>

namespace H2Core
{

SongEditorPanelBpmWidget::SongEditorPanelBpmWidget( QWidget* pParent, int nColumn, bool bTempoMarkerPresent )
	: QDialog( pParent )
	, m_nColumn( nColumn )
	, m_bTempoMarkerPresent( bTempoMarkerPresent )
{
	setupUi( this );
	setWindowTitle( bTempoMarkerPresent ? tr( "Edit Tempo Marker" ) :
					tr( "Create New Tempo Marker" ) );
	adjustSize();
	setFixedSize( width(), height() );

	auto pSong = HydrogenApp::pEngine()->getSong();
    if ( pSong == nullptr ) {
        reject();
    }

	bpmSpinBox->setType( LCDSpinBox::Type::Double );
	bpmSpinBox->setMinimum( MIN_BPM );
	bpmSpinBox->setMaximum( MAX_BPM );
	bpmSpinBox->setValue( pSong->getTimeline()->getTempoAtColumn( m_nColumn, HydrogenApp::pHydrogen() ) );
	bpmSpinBox->setToolTip( bTempoMarkerPresent ?
								tr( "Alter tempo of selected tempo marker" ) :
								tr( "Set tempo of new tempo marker" ) );
	// Required for correct focus highlighting.
	bpmSpinBox->setSize( QSize( 146, 23 ) );
	bpmSpinBox->setFocus();

	columnSpinBox->setType( LCDSpinBox::Type::Int );
	columnSpinBox->setMinimum( 1 );
	columnSpinBox->setMaximum( HydrogenApp::pPreferences()->getMaxBars() );
	columnSpinBox->setValue( m_nColumn + 1 );
	columnSpinBox->setToolTip( bTempoMarkerPresent ?
								tr( "Move tempo marker to different column" ) :
								tr( "Set column of new tempo marker" ) );
	// Required for correct focus highlighting.
	columnSpinBox->setSize( QSize( 146, 23 ) );

	deleteBtn->setSize( QSize( 180, 23 ) );
	deleteBtn->setIsActive( bTempoMarkerPresent );
	deleteBtn->setFixedFontSize( 12 );
}




SongEditorPanelBpmWidget::~SongEditorPanelBpmWidget()
{
}



void SongEditorPanelBpmWidget::on_CancelBtn_clicked()
{
	reject();
}



void SongEditorPanelBpmWidget::on_okBtn_clicked()
{
	auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();
	float fNewBpm = bpmSpinBox->text().toFloat( nullptr );

	// In case the input text can not be parsed by Qt `fNewBpm' is 0
	// and also covered by the warning below.
	if ( fNewBpm > MAX_BPM || fNewBpm < MIN_BPM ){
		QMessageBox::warning(
			this, "Hydrogen",
			QString( tr( "Please enter a number within the range of " )
					 .append( QString( "[%1,%2]" ).arg( MIN_BPM )
							  .arg( MAX_BPM ) ) ),
			QMessageBox::Cancel, QMessageBox::Cancel );
		return;
	}

	auto pTimeline = HydrogenApp::pEngine()->getSong()->getTimeline();
	int nNewColumn = columnSpinBox->text().toInt() - 1;
	if ( ! ( m_bTempoMarkerPresent && nNewColumn == m_nColumn ) &&
		 pTimeline->hasColumnTempoMarker( nNewColumn ) ) {
		QMessageBox::warning(
			this, "Hydrogen",
			QString( tr( "There is already a tempo marker present at this Column. Please use left-click to edit it instead." ) ),
			QMessageBox::Cancel, QMessageBox::Cancel );
		return;
	}
	
	setTempoMarker( m_nColumn, nNewColumn, bpmSpinBox->value() );
	accept();
}


void SongEditorPanelBpmWidget::on_deleteBtn_clicked()
{
	deleteTempoMarker( m_nColumn );
	accept();
}

void SongEditorPanelBpmWidget::setTempoMarker(
	int nColumn,
	int nNewColumn,
	float fBpm
)
{
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr ) {
		return;
	}
	auto pTimeline = pSong->getTimeline();
	const float fOldBpm =
		pTimeline->getTempoAtColumn( nColumn, HydrogenApp::pHydrogen() );
	HydrogenApp::get_instance()->pushUndoCommand( new SE_editTimelineAction(
		nColumn, nNewColumn, fOldBpm, fBpm,
		pTimeline->hasColumnTempoMarker( nColumn )
	) );
}

void SongEditorPanelBpmWidget::deleteTempoMarker( int nColumn )
{
	auto pSong = HydrogenApp::pEngine()->getSong();
	if ( pSong == nullptr ||
		 !pSong->getTimeline()->hasColumnTempoMarker( nColumn ) ) {
		return;
	}
	const float fBpm = pSong->getTimeline()->getTempoAtColumn(
		nColumn, HydrogenApp::pHydrogen()
	);
	HydrogenApp::get_instance()->pushUndoCommand(
		new SE_deleteTimelineAction( nColumn, fBpm )
	);
}

}
