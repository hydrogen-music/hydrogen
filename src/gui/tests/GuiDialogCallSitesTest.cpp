/*
 * Hydrogen
 * Copyright(c) 2008-2026 The hydrogen development team
 * [hydrogen-devel@lists.sourceforge.net]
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

#include "GuiDialogCallSitesTest.h"

#include <core/Object.h>
#include <core/config.h>

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QMap>
#include <QRegularExpression>
#include <QStringList>
#include <QTextStream>

CPPUNIT_TEST_SUITE_REGISTRATION( GuiDialogCallSitesTest );

namespace {
/** Direct calls of blocking Qt dialogs not migrated to the DialogProvider
 * yet, per file relative to src/gui/src. Only lower these numbers. A file
 * without remaining calls is removed from the list. */
const QMap<QString, int> allowList = {
	{ "AudioFileBrowser/AudioFileBrowser.cpp", 2 },
	{ "DrumkitPropertiesDialog.cpp", 9 },
	{ "ExportMidiDialog.cpp", 5 },
	{ "ExportSongDialog.cpp", 10 },
	{ "MainToolBar/MainToolBar.cpp", 4 },
	{ "MainToolBar/MidiActionTable.cpp", 1 },
	{ "Mixer/Mixer.cpp", 1 },
	{ "Mixer/MixerSettingsDialog.cpp", 2 },
	{ "OnlineImportDialog/OnlineImportDialog.cpp", 2 },
	{ "OnlineImportDialog/OnlineImportSourcesDialog.cpp", 1 },
	{ "PatternEditor/PatternEditor.cpp", 2 },
	{ "PatternEditor/PatternEditorPanel.cpp", 5 },
	{ "PatternEditor/PatternEditorSidebar.cpp", 3 },
	{ "PatternPropertiesDialog.cpp", 4 },
	{ "PreferencesDialog/PreferencesDialog.cpp", 11 },
	{ "Rack/ComponentEditor/ComponentEditor.cpp", 1 },
	{ "Rack/ComponentEditor/ComponentView.cpp", 2 },
	{ "Rack/SoundLibrary/SoundLibraryTree.cpp", 14 },
	{ "SampleEditor/SampleEditor.cpp", 1 },
	{ "SongEditor/SongEditorPanel.cpp", 3 },
	{ "SongEditor/SongEditorPanelBpmWidget.cpp", 2 },
	{ "SongEditor/SongEditorPatternList.cpp", 4 },
	{ "SongEditor/SongEditorPositionRuler.cpp", 2 },
	{ "SongPropertiesDialog.cpp", 4 },
	{ "Widgets/Button.cpp", 1 },
	{ "Widgets/ColorSelectionButton.cpp", 1 },
	{ "Widgets/Fader.cpp", 1 },
	{ "Widgets/FileDialog.cpp", 1 },
	{ "Widgets/MidiLearnableToolButton.cpp", 1 },
	{ "Widgets/WidgetWithInput.cpp", 1 },
};

/** Files that show dialogs directly by design and are never migrated. */
const QStringList exemptFiles = {
	// The implementation of the DialogProvider itself.
	"DialogProvider.cpp",
	// Startup and crash reporting run without the GUI under test.
	"main.cpp",
	"Reporter.cpp",
	// Out-of-process verifier, not part of the in-process harness.
	"PluginTransportGatingVerifier.cpp",
};

int countDirectDialogCalls( const QString& sPath )
{
	QFile file( sPath );
	CPPUNIT_ASSERT( file.open( QIODevice::ReadOnly | QIODevice::Text ) );
	const QString sContent = QTextStream( &file ).readAll();

	static const QRegularExpression pattern(
		"QMessageBox::(question|warning|information|critical|about|aboutQt)\\(|"
		"Q(File|Input|Color|Font)Dialog::get[A-Za-z]*\\(|"
		"(\\.|->)exec\\(\\s*\\)"
	);
	int nCount = 0;
	auto matchIt = pattern.globalMatch( sContent );
	while ( matchIt.hasNext() ) {
		matchIt.next();
		++nCount;
	}
	return nCount;
}
}  // namespace

void GuiDialogCallSitesTest::testDirectDialogCallsMatchAllowList()
{
	___INFOLOG( "" );

	const QDir sourceDir( QString( CMAKE_SOURCE_DIR ) + "/src/gui/src" );
	CPPUNIT_ASSERT( sourceDir.exists() );

	QMap<QString, int> counts;
	QDirIterator dirIt(
		sourceDir.path(), QStringList() << "*.cpp", QDir::Files,
		QDirIterator::Subdirectories
	);
	while ( dirIt.hasNext() ) {
		const QString sPath = dirIt.next();
		const QString sRelativePath = sourceDir.relativeFilePath( sPath );
		if ( exemptFiles.contains( sRelativePath ) ) {
			continue;
		}
		const int nCount = countDirectDialogCalls( sPath );
		if ( nCount > 0 ) {
			counts[sRelativePath] = nCount;
		}
	}

	QStringList failures;
	for ( auto it = counts.constBegin(); it != counts.constEnd(); ++it ) {
		const int nAllowed = allowList.value( it.key(), 0 );
		if ( it.value() > nAllowed ) {
			failures << QString(
							"[%1]: %2 direct dialog call(s), %3 allowed. "
							"Use the DialogProvider instead."
			)
							.arg( it.key() )
							.arg( it.value() )
							.arg( nAllowed );
		}
	}
	for ( auto it = allowList.constBegin(); it != allowList.constEnd(); ++it ) {
		const int nCount = counts.value( it.key(), 0 );
		if ( nCount < it.value() ) {
			failures << QString(
							"[%1]: only %2 direct dialog call(s) left but "
							"%3 allowed. Lower the allow-list."
			)
							.arg( it.key() )
							.arg( nCount )
							.arg( it.value() );
		}
	}

	if ( !failures.isEmpty() ) {
		CPPUNIT_FAIL( failures.join( "\n" ).toStdString() );
	}

	___INFOLOG( "passed" );
}
