/*
 * Hydrogen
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
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see https://www.gnu.org/licenses/
 *
 */

#include "HydrogenApp.h"
#include "ImportMidiDialog.h"

#include <core/Basics/Drumkit.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentList.h>
#include <core/CommonStrings.h>

#include <QDialogButtonBox>
#include <QMap>
#include <QTableWidgetItem>

using namespace H2Core;

ImportMidiDialog::ImportMidiDialog(
	const QByteArray& smfData,
	std::shared_ptr<Drumkit> pDrumkit,
	QWidget* pParent )
	: QDialog( pParent )
	, Object()
	, m_pDrumkit( std::move( pDrumkit ) )
{
	setupUi( this );
	setModal( true );

	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();
	setWindowTitle( pCommonStrings->getImportMidiTitle() );
	noteTable->setHorizontalHeaderLabels(
		QStringList() << pCommonStrings->getMidiChannelHeader()
					  << pCommonStrings->getMidiNoteHeader()
					  << pCommonStrings->getMidiCountHeader()
					  << pCommonStrings->getMidiInstrumentHeader() );
	restrictChannelCheckBox->setText(
		pCommonStrings->getMidiDrumChannelOnlyLabel() );
	quantizeLabel->setText( pCommonStrings->getMidiQuantizeLabel() );
	similarBarsCheckBox->setText( pCommonStrings->getMidiSimilarBarsLabel() );
	velocityToleranceLabel->setText(
		pCommonStrings->getMidiVelocityToleranceLabel() );
	buttonBox->button( QDialogButtonBox::Ok )
		->setText( pCommonStrings->getButtonOk() );
	buttonBox->button( QDialogButtonBox::Cancel )
		->setText( pCommonStrings->getButtonCancel() );

	m_usages = MidiImport::collectNoteUsages( smfData );
	const auto defaultMap = MidiImport::defaultNoteToInstrument( m_pDrumkit );
	noteTable->setRowCount( static_cast<int>( m_usages.size() ) );

	QMap<int, QList<QComboBox*>> combosByNote;
	for ( int i = 0; i < static_cast<int>( m_usages.size() ); ++i ) {
		const auto& usage = m_usages[ i ];
		noteTable->setItem(
			i, 0,
			new QTableWidgetItem(
				QString::number( static_cast<int>( usage.channel ) ) ) );
		noteTable->setItem(
			i, 1,
			new QTableWidgetItem(
				QString::number( static_cast<int>( usage.note ) ) ) );
		noteTable->setItem(
			i, 2, new QTableWidgetItem( QString::number( usage.nCount ) ) );

		auto* pCombo = new QComboBox( noteTable );
		pCombo->addItem( pCommonStrings->getMidiIgnoreInstrument(),
						 static_cast<int>( Instrument::Id( -1 ) ) );
		if ( m_pDrumkit != nullptr &&
			 m_pDrumkit->getInstruments() != nullptr ) {
			const auto pInstruments = m_pDrumkit->getInstruments();
			for ( int ii = 0; ii < pInstruments->size(); ++ii ) {
				const auto pInstrument = pInstruments->get( ii );
				if ( pInstrument == nullptr ) {
					continue;
				}
				pCombo->addItem( pInstrument->getName(),
								 static_cast<int>( pInstrument->getId() ) );
			}
		}
		const auto defaultIt = defaultMap.find( usage.note );
		if ( defaultIt != defaultMap.end() ) {
			const int nIndex =
				pCombo->findData( static_cast<int>( defaultIt->second ) );
			if ( nIndex >= 0 ) {
				pCombo->setCurrentIndex( nIndex );
			}
		}
		noteTable->setCellWidget( i, 3, pCombo );
		m_pCombos.push_back( pCombo );
		combosByNote[ static_cast<int>( usage.note ) ] << pCombo;
	}

	// MidiImportOptions maps note numbers, not channels: keep rows with the
	// same pitch in sync so their mapping can not contradict itself.
	for ( const auto& combos : combosByNote ) {
		for ( auto* pCombo : combos ) {
			connect(
				pCombo,
				static_cast<void ( QComboBox::* )( int )>(
					&QComboBox::currentIndexChanged ),
				this,
				[ combos, pCombo ]( int nIndex ) {
					for ( auto* pOther : combos ) {
						if ( pOther != pCombo &&
							 pOther->currentIndex() != nIndex ) {
							pOther->setCurrentIndex( nIndex );
						}
					}
				} );
		}
	}

	noteTable->resizeColumnsToContents();
	noteTable->horizontalHeader()->setStretchLastSection( true );
	adjustSize();
}

MidiImportOptions ImportMidiDialog::getOptions() const
{
	MidiImportOptions options;
	options.nQuantizeTicks = quantizeSpinBox->value();
	options.bDetectSimilarBars = similarBarsCheckBox->isChecked();
	options.nVelocityTolerance = velocityToleranceSpinBox->value();
	options.bRestrictToDrumChannel = restrictChannelCheckBox->isChecked();
	options.drumChannel =
		Midi::channelFromIntClamp( channelSpinBox->value() );

	const auto defaultMap = MidiImport::defaultNoteToInstrument( m_pDrumkit );
	for ( int i = 0; i < static_cast<int>( m_usages.size() ); ++i ) {
		const auto nNote = m_usages[ i ].note;
		if ( options.noteToInstrument.find( nNote ) !=
			 options.noteToInstrument.end() ) {
			continue;
		}
		const int nSelected = m_pCombos[ i ]->currentData().toInt();
		const auto defaultIt = defaultMap.find( nNote );
		const int nDefault = defaultIt != defaultMap.end()
								 ? static_cast<int>( defaultIt->second )
								 : -1;
		if ( nSelected != nDefault ) {
			options.noteToInstrument[ nNote ] = Instrument::Id( nSelected );
		}
	}
	return options;
}
