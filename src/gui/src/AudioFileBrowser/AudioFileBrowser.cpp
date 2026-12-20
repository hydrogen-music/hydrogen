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

#include "AudioFileBrowser.h"

#include "../HydrogenApp.h"
#include "../Skin.h"
#include "../Widgets/WaveDisplay.h"

#include <core/AudioEngine/AudioEngine.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/InstrumentComponent.h>
#include <core/Basics/InstrumentLayer.h>
#include <core/Basics/Sample.h>
#include <core/Hydrogen.h>
#include <core/Preferences/Preferences.h>

#include <QFileSystemModel>
#include <QModelIndex>
#include <QTreeWidget>
#include <QMessageBox>

using namespace H2Core;

AudioFileBrowser::AudioFileBrowser(
	QWidget* pParent,
	bool bAllowMultiSelect,
	bool bShowInstrumentManipulationControls,
	const QString& sDefaultPath,
	const QString& sFileName
)
	: QDialog( pParent ),
	  Object(),
	  m_playback( Playback::Stopped ),
	  m_sFileName( sFileName )
{
	setupUi( this );

	// Show and enable maximize button. This is key when enlarging the
	// application using a scaling factor and allows the OS to force its size
	// beyond the minimum and make the scrollbars appear.
	setWindowFlags(
		windowFlags() | Qt::CustomizeWindowHint | Qt::WindowMinMaxButtonsHint
	);

	setWindowTitle( tr( "Audio File Browser" ) );

	m_sSelectedDirectory = sDefaultPath;
	if ( m_sSelectedDirectory.isEmpty() ) {
		m_sSelectedDirectory = QDir::homePath();
	}

	m_bAllowMultiSelect = bAllowMultiSelect;
	m_bShowInstrumentManipulationControls = bShowInstrumentManipulationControls;

	QStringList nameFilters;
	for ( const auto& fformat : Filesystem::supportedAudioFormats() ) {
		const QString ssFilter =
			QString( "*.%1" ).arg( Filesystem::AudioFormatToSuffix( fformat ) );
		nameFilters << ssFilter << ssFilter.toUpper();
	}

	m_pDirModel = new QFileSystemModel();
	m_pDirModel->setRootPath( ""
	);	// see
		// https://forum.qt.io/topic/99513/qfilesystemmodel-qtreeview-doesn-t-sort/2
	m_pDirModel->setFilter(
		QDir::AllDirs | QDir::AllEntries | QDir::NoDotAndDotDot
	);
	m_pDirModel->setNameFilters( nameFilters );
	m_pDirModel->setNameFilterDisables( false );

	m_ModelIndex = m_pDirModel->index( QDir::currentPath() );

	m_pPlayBtn->setEnabled( false );
	openBTN->setEnabled( false );

	m_pTree->setModel( m_pDirModel );
	m_pTree->header()->resizeSection( 0, 405 );
	m_pTree->setAlternatingRowColors( true );
	m_pTree->setRootIndex( m_pDirModel->index( sDefaultPath ) );

	pathLineEdit->setText( sDefaultPath );
	m_sSampleFileName = "";

	m_sEmptySampleFileName = Filesystem::emptySamplePath();

	m_pPathUptoolButton->setIcon(
		QIcon( Skin::getSvgImagePath() + "/icons/white/go-up.svg" )
	);
	m_pPathUptoolButton->setToolTip( QString( tr( "Parent Folder" ) ) );
	m_pPathHometoolButton->setIcon(
		QIcon( Skin::getSvgImagePath() + "/icons/white/home.svg" )
	);
	m_pPathHometoolButton->setToolTip( QString( tr( "Home" ) ) );

	m_pWaveDisplay->setLayer( nullptr );

	playSamplescheckBox->setChecked(
		HydrogenApp::pPreferences()->m_bPlaySamplesOnClicking
	);
	// get the kde or gnome environment variable for mouse double or single
	// clicking
	m_bSingleClick = false;
	getEnvironment();

	if ( !m_bShowInstrumentManipulationControls ) {
		useNameCheckBox->hide();
		m_pToComponentNameCheckBox->hide();
		autoVelCheckBox->hide();
	}

	updateIcons();

	connect(
		m_pTree, SIGNAL( clicked( const QModelIndex& ) ),
		SLOT( clicked( const QModelIndex& ) )
	);
	connect(
		m_pTree, SIGNAL( doubleClicked( const QModelIndex& ) ),
		SLOT( doubleClicked( const QModelIndex& ) )
	);
	connect(
		pathLineEdit, SIGNAL( returnPressed() ), SLOT( updateModelIndex() )
	);

	m_pPlayheadUpdateTimer = new QTimer( this );
	connect( m_pPlayheadUpdateTimer, &QTimer::timeout, [&]() {
		updateTransport();
	} );

	if ( !sFileName.isEmpty() ) {
		m_pTree->setCurrentIndex( m_pDirModel->index( sFileName ) );
		browseTree( m_pDirModel->index( sFileName ), false );

		// Right now in the constructor of AudioFileBrowser m_pTree is
		// still busy doing something different or maybe some update
		// is triggered afterwards. Either way, calling scrollTo()
		// directly won't cut it. We have to wait a short amount of
		// time till the dust has settled.
		//
		// The 50 is a heuristic that worked on my machine. This might
		// need a little more tweaking.
		// With the dialog as context the timer is canceled if the dialog
		// is closed and deleted earlier.
		QTimer::singleShot( 50, this, [this] {
			m_pTree->scrollTo(
				m_pDirModel->index( m_sFileName ),
				QAbstractItemView::PositionAtCenter
			);
		} );
	}
}

AudioFileBrowser::~AudioFileBrowser()
{
    stopPlayback();
}

bool AudioFileBrowser::isFileSupported( const QString& sFileName )
{
	return Filesystem::AudioFormatFromSuffix( sFileName, true ) !=
		   Filesystem::AudioFormat::Unknown;
}

void AudioFileBrowser::getEnvironment()
{
	QString desktopSession = getenv( "DESKTOP_SESSION" );
	// kde
	if ( desktopSession == "kde" ) {
		QFile envfile( QDir::homePath() + "/.kde/share/config/kdeglobals" );

		if ( !envfile.open( QIODevice::ReadOnly | QIODevice::Text ) ) {
			return;
		}

		QTextStream envin( &envfile );
		while ( !envin.atEnd() ) {
			QString envLine = envin.readLine();
			if ( envLine == QString( "SingleClick=true" ) ) {
				m_bSingleClick = true;
				break;
			}
		}
	}

	// for gnome, xfce and all others we use double click as default
}

void AudioFileBrowser::keyPressEvent( QKeyEvent* ev )
{
	if ( ( ev->modifiers() == Qt::ControlModifier ||
		   ev->modifiers() == Qt::ShiftModifier ) &&
		 m_bAllowMultiSelect ) {
		m_pTree->setSelectionMode( QAbstractItemView::ExtendedSelection );
		openBTN->setEnabled( true );
	}
}

void AudioFileBrowser::keyReleaseEvent( QKeyEvent* ev )
{
	m_pTree->setSelectionMode( QAbstractItemView::SingleSelection );
}

void AudioFileBrowser::updateModelIndex()
{
	QString toRemove;
	QString newPath = pathLineEdit->text();

	if ( QDir( newPath ).exists() ) {
		m_pTree->setRootIndex( m_pDirModel->index( newPath ) );
	}
	else {
		toRemove = newPath.section( '/', -1 );
		//		QMessageBox::information ( this, "Hydrogen", newpath +
		//toremove);
		newPath.replace( toRemove, "" );
		m_pTree->setRootIndex( m_pDirModel->index( newPath ) );
	}
}

void AudioFileBrowser::clicked( const QModelIndex& index )
{
	QString path = m_pDirModel->filePath( index );

	if ( m_bSingleClick ) {
		browseTree( index, true );
	}

	if ( Filesystem::fileExists( path, true ) && isFileSupported( path ) ) {
		browseTree( index, true );
	}
}

void AudioFileBrowser::doubleClicked( const QModelIndex& index )
{
	if ( !m_bSingleClick ) {
		browseTree( index, true );
		on_openBTN_clicked();
	}
}

void AudioFileBrowser::browseTree(
	const QModelIndex& index,
	bool bAllowPlayback
)
{
	if ( m_playback != Playback::Stopped ) {
		stopPlayback();
	}

	QString path = m_pDirModel->filePath( index );
	pathLineEdit->setText( path );
	m_pWaveDisplay->setLayer( nullptr );

	updateModelIndex();	 // with this you have a navigation like konqueror

	if ( m_pDirModel->isDir( index ) ) {
		m_pPlayBtn->setEnabled( false );
		openBTN->setEnabled( false );
		return;
	}

	QString name = path.section( '/', -1 );

	QString path2 = path;
	QString onlyPath = path;
	if ( name != "" ) {
		onlyPath = path.replace( name, "" );
	}

	name = name.left( '.' );

	QString message = QString( tr( "Name: " ) ).append( name );
	pathLineEdit->setText( onlyPath );

	QStringList path2List = path2.split( "/" );
	QString fleTxt = path2List.last();

	QApplication::setOverrideCursor( Qt::WaitCursor );

	if ( isFileSupported( path2 ) ) {
		filelineedit->setText( fleTxt );
		m_pSample = Sample::load( path2 );
		m_pPreviewInstrument = Instrument::from( m_pSample, HydrogenApp::pHydrogen() );

		if ( m_pSample != nullptr && m_pPreviewInstrument != nullptr &&
			 m_pPreviewInstrument->getComponent( 0 ) != nullptr &&
			 m_pPreviewInstrument->getComponent( 0 )->getLayer( 0 ) !=
				 nullptr ) {
			const auto pLayer =
				m_pPreviewInstrument->getComponent( 0 )->getLayer( 0 );

			m_pNBytesLable->setText(
				tr( "Size: %1 bytes" ).arg( m_pSample->getSize() / 2 )
			);
			m_pSamplerateLable->setText(
				tr( "Samplerate: %1" ).arg( m_pSample->getSampleRate() )
			);
			float sec = (float
			) ( m_pSample->getFrames() / (float) m_pSample->getSampleRate() );
			QString qsec;
			qsec = QString::asprintf( "%2.2f", sec );
			m_pLengthLable->setText(
				tr( "Sample length: " ) + qsec + tr( " s" )
			);

			m_sSampleFileName = path2;

			m_pWaveDisplay->setLayer( pLayer );

			m_pPlayBtn->setEnabled( true );
			openBTN->setEnabled( true );

			// This function is also called within the constructor of this
			// dialog. However, we do not want the sample to be played back upon
			// opening. Just those selected using user interactions.
			if ( playSamplescheckBox->isChecked() && bAllowPlayback ) {
				if ( sec <= 600.00 ) {
					startPlayback();
				}
				else {
					QMessageBox::information(
						this, "Hydrogen",
						tr( "Please do not preview samples which are longer "
							"than 10 minutes!" )
					);
				}
			}
			m_pNameLabel->setText( message );
		}
		else {
			openBTN->setEnabled( false );
			QMessageBox::information(
				this, "Hydrogen", tr( "Unable to load that sample file." )
			);
		}
	}
	else {
		m_pNameLabel->setText( tr( "Name:" ) );
		m_pNBytesLable->setText( tr( "Size:" ) );
		m_pSamplerateLable->setText( tr( "Samplerate:" ) );
		m_pLengthLable->setText( tr( "Sample length:" ) );
		m_pWaveDisplay->setLayer( nullptr );
		m_pPlayBtn->setEnabled( false );
		openBTN->setEnabled( false );
		m_sSampleFileName = "";
	}
	QApplication::restoreOverrideCursor();
}

void AudioFileBrowser::on_m_pPlayBtn_clicked()
{
	if ( m_playback == Playback::Stopped ) {
		if ( m_pPreviewInstrument != nullptr && m_pSample != nullptr ) {
			startPlayback();
		}
	}
	else {
		stopPlayback();
	}
}

void AudioFileBrowser::on_cancelBTN_clicked()
{
	m_sSelectedDirectory = pathLineEdit->text();
	stopPlayback();
	reject();
}

void AudioFileBrowser::on_openBTN_clicked()
{
	if ( m_pTree->selectionModel()->selectedRows().size() > 0 ) {
		QList<QModelIndex> list = m_pTree->selectionModel()->selectedRows();

		for ( auto ii = list.begin(); ii != list.end(); ++ii ) {
			const QString sFileName = ( *ii ).data().toString();
			if ( isFileSupported( sFileName ) ) {
				QString sDir = pathLineEdit->text();
				if ( !sDir.endsWith( "/" ) ) {
					sDir = sDir + "/";
				}
				const QString sFilePath = sDir + sFileName;
				if ( Filesystem::fileExists( sFilePath, true ) ) {
					// Open a file
					m_selectedFiles << sFilePath;
				}
			}
		}
	}

	if ( m_selectedFiles.isEmpty() ) {
		// No valid audio files.
		return;
	}

	m_sSelectedDirectory = pathLineEdit->text();
	stopPlayback();
	accept();
}

void AudioFileBrowser::on_playSamplescheckBox_clicked()
{
	HydrogenApp::pPreferences()->m_bPlaySamplesOnClicking =
		playSamplescheckBox->isChecked();
}

QStringList AudioFileBrowser::getSelectedFiles() const
{
	return m_selectedFiles;
}

QString AudioFileBrowser::getSelectedDirectory() const
{
	return m_sSelectedDirectory;
}

bool AudioFileBrowser::useFileNameAsComponentName() const
{
	return m_pToComponentNameCheckBox->isChecked();
}
bool AudioFileBrowser::useFileNameAsInstrumentName() const
{
	return useNameCheckBox->isChecked();
}

bool AudioFileBrowser::useVelocityAdjustment() const
{
	return autoVelCheckBox->isChecked();
}

void AudioFileBrowser::on_m_pPathHometoolButton_clicked()
{
	QString path = pathLineEdit->text();
	QStringList pathlist = path.split( "/" );

	while ( path != QDir::rootPath() ) {
		if ( pathlist.isEmpty() ) {
			break;
		}

		pathlist.removeLast();
		QString updir = pathlist.join( "/" );

		pathLineEdit->setText( updir );
		m_pTree->setRootIndex( m_pDirModel->index( updir ) );
		m_pTree->collapse( m_pDirModel->index( updir ) );
		m_pTree->setExpanded( m_pDirModel->index( updir ), false );
		path = pathLineEdit->text();
	}

	pathLineEdit->setText( QDir::homePath() );
	m_pTree->setRootIndex( m_pDirModel->index( QDir::homePath() ) );

	m_pTree->collapse( m_pDirModel->index( QDir::homePath() ) );
}

void AudioFileBrowser::on_m_pPathUptoolButton_clicked()
{
	QString path = pathLineEdit->text();
	QStringList pathlist = path.split( "/" );

	if ( pathlist.isEmpty() ) {
		return;
	}

	if ( path.endsWith( "/" ) ) {
		pathlist.removeLast();
		QString tmpupdir = pathlist.join( "/" );
		m_pTree->setRootIndex( m_pDirModel->index( tmpupdir ) );
		m_pTree->collapse( m_pDirModel->index( tmpupdir ) );
		m_pTree->setExpanded( m_pDirModel->index( tmpupdir ), false );
	}

	pathlist.removeLast();

	QString updir = pathlist.join( "/" );
	if ( updir == "" ) {
		pathLineEdit->setText( QString( "/" ) );
	}
	else {
		pathLineEdit->setText( updir );
	}

	m_pTree->setRootIndex( m_pDirModel->index( updir ) );
	m_pTree->collapse( m_pDirModel->index( updir ) );
	m_pTree->setExpanded( m_pDirModel->index( updir ), false );
}

void AudioFileBrowser::on_hiddenCB_clicked()
{
	if ( hiddenCB->isChecked() ) {
		m_pDirModel->setFilter(
			QDir::AllDirs | QDir::AllEntries | QDir::NoDotAndDotDot |
			QDir::Hidden
		);
	}
	else {
		m_pDirModel->setFilter(
			QDir::AllDirs | QDir::AllEntries | QDir::NoDotAndDotDot
		);
		m_pTree->setRootIndex( m_pDirModel->index( pathLineEdit->text() ) );
	}
}

void AudioFileBrowser::startPlayback()
{
	if ( m_pPreviewInstrument == nullptr || m_pSample == nullptr ||
		 m_pPlayheadUpdateTimer == nullptr ) {
		return;
	}
	if ( m_playback != Playback::Stopped ) {
		stopPlayback();
	}
	m_playback = Playback::Rolling;

	// Register the sample for playback
	auto pNote = std::make_shared<Note>(
		m_pPreviewInstrument, 0, VELOCITY_MAX, PAN_DEFAULT, LENGTH_ENTIRE_SAMPLE
	);
	const auto nSampleLength = static_cast<long long>( m_pSample->getFrames() );

	// Reset playhead and other widgets and perform one UI refresh before
	// starting the actual rendering.
	auto pAudioEngine = HydrogenApp::pEngine()->getAudioEngine();

	// Render sample
	HydrogenApp::pEngine()->getCoreActionController()->previewInstrument(
		pNote->getInstrument(), pNote
	);
	m_nLastRealtimeFrame = pAudioEngine->getRealtimeFrame();
	m_fPlayheadPos = 0;
	m_nRealtimeFrameEnd = m_nLastRealtimeFrame + nSampleLength;
	m_nSampleLength = nSampleLength;

	m_pWaveDisplay->setPlayheadPosition( 0 );
	m_pWaveDisplay->setRenderPlayhead( true );

	updateIcons();
	m_pPlayheadUpdateTimer->start( AudioFileBrowser::nPlayheadUpdateTimeout );
}

void AudioFileBrowser::stopPlayback()
{
	const auto pCommonStrings = HydrogenApp::get_instance()->getCommonStrings();

	m_playback = Playback::Stopped;
	m_pPlayheadUpdateTimer->stop();

	m_pWaveDisplay->setRenderPlayhead( false );
	m_pWaveDisplay->setPlayheadPosition( 0 );

	// Only set once a sample was selected. The destructor calls this method
	// as well, e.g. when the dialog is closed without selecting anything.
	if ( m_pPreviewInstrument != nullptr ) {
		HydrogenApp::pEngine()->getCoreActionController()->releasePlayingNotes(
			m_pPreviewInstrument->getUuid()
		);
	}

	updateIcons();
}

void AudioFileBrowser::updateTransport()
{
	if ( m_playback == Playback::Stopped ) {
		stopPlayback();
		return;
	}
	auto pAudioEngine = HydrogenApp::pEngine()->getAudioEngine();

	// The realtime frame is a continuously incremented number. As long as the
	// authoritative engine and the mirror one in the IPC split share the same
	// sample rate, we should be good with the mirror engine's frames.
	const auto nRealtimeFrame = pAudioEngine->getRealtimeFrame();
	if ( nRealtimeFrame == m_nLastRealtimeFrame ) {
		return;
	}

	// If sample rates of audio driver and the underlying wave data do not
	// match, our Sampler will resample it on the fly. We have to account for
	// this within the increment.
	const float fStep =
		static_cast<float>( m_pSample->getSampleRate() ) /
		static_cast<float>( HydrogenApp::pEngine()->getAudioSampleRate() );
	const float fIncrement =
		static_cast<float>( nRealtimeFrame - m_nLastRealtimeFrame ) * fStep;

	if ( static_cast<long long>(
			 std::floor( m_nLastRealtimeFrame + fIncrement ) >= m_nRealtimeFrameEnd
		 ) ) {
		stopPlayback();
		return;
	}

	m_fPlayheadPos += fIncrement;

	// x-coordinate of the playhead
	m_pWaveDisplay->setPlayheadPosition( static_cast<int>( std::floor(
		m_fPlayheadPos * m_pWaveDisplay->width() /
		static_cast<float>( m_nSampleLength )
	) ) );

	m_nLastRealtimeFrame = nRealtimeFrame;
}

void AudioFileBrowser::updateIcons()
{
	QString sIconPath( Skin::getSvgImagePath() );
	if ( HydrogenApp::pPreferences()->getInterfaceTheme()->m_iconColor ==
		 InterfaceTheme::IconColor::White ) {
		sIconPath.append( "/icons/white/" );
	}
	else {
		sIconPath.append( "/icons/black/" );
	}
	const auto pColorTheme =
		HydrogenApp::pPreferences()->getColorTheme();

	const QColor colorBackgroundInactive =
		Skin::makeBackgroundColorInactive( Skin::toQColor( pColorTheme->m_widgetColor ) );

	if ( m_playback == Playback::Rolling ) {
		Skin::setToolButtonIcon(
			m_pPlayBtn, sIconPath + "stop.svg", colorBackgroundInactive
		);
	}
	else {
		Skin::setToolButtonIcon(
			m_pPlayBtn, sIconPath + "play.svg", colorBackgroundInactive
		);
	}
}
