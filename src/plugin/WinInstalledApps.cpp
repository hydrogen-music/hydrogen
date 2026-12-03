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
 * along with this program. If not, see https://www.gnu.org/licenses
 *
 */

#include <plugin/WinInstalledApps.h>

#ifdef _WIN32

// Keep the Windows headers from clashing with the Qt headers used below.
// (MinGW's C++ headers predefine it.)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <vector>

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>

namespace H2Core {
namespace {

/** The `ProductVersion` of @a sExecutable's version resource - the same
 * string CMake writes into the plugin's version - or empty when the file
 * has no resource at all. */
QString productVersion( const QString& sExecutable )
{
	const std::wstring sPath = sExecutable.toStdWString();
	const DWORD nSize = GetFileVersionInfoSizeW( sPath.c_str(), nullptr );
	if ( nSize == 0 ) {
		return QString();
	}
	std::vector<BYTE> data( nSize );
	if ( ! GetFileVersionInfoW( sPath.c_str(), 0, nSize, data.data() ) ) {
		return QString();
	}
	// The block key matches the Translation windows/version.rc.in writes
	// (0x409 US English, Unicode). An executable built differently simply
	// reports no version and stays a usable, unpreferred candidate.
	wchar_t* pValue = nullptr;
	UINT nValueLength = 0;
	if ( ! VerQueryValueW( data.data(),
						   L"\\StringFileInfo\\040904b0\\ProductVersion",
						   reinterpret_cast<void**>( &pValue ),
						   &nValueLength ) ||
		 pValue == nullptr ) {
		return QString();
	}
	// VerQueryValueW reports the length *including* the terminating null
	// (probe-proven: 16 for "2.0.0-pre-alpha"), so the length must not be
	// passed on - a trailing QChar(0) would break the version comparison.
	return QString::fromWCharArray( pValue );
}

} // namespace

std::optional<WinInstalledAppInfo> WinInstalledApps::read(
	const QString& sExecutable )
{
	const QFileInfo info( sExecutable );
	if ( ! info.isFile() || ! info.isExecutable() ) {
		return std::nullopt;
	}
	WinInstalledAppInfo app;
	app.sExecutable = info.absoluteFilePath();
	app.sVersion = productVersion( app.sExecutable );
	return app;
}

QStringList WinInstalledApps::installed()
{
	// The one shared system location, as on macOS: the regular
	// application install, never a folder relative to the plugin itself
	// (ADR 0038/0039).
	const QStringList roots = {
		// The NSIS/CPack install root for the native Program Files flavor
		// of the running process, and the 32-bit one (a 64-bit Hydrogen
		// release may live in either when a 32-bit host loads the plugin).
		QString::fromLocal8Bit( qgetenv( "ProgramFiles" ) ),
		QString::fromLocal8Bit( qgetenv( "ProgramFiles(x86)" ) ),
		// The per-user install convention.
		QString::fromLocal8Bit( qgetenv( "LOCALAPPDATA" ) ) +
			QStringLiteral( "/Programs" ) };
	QStringList installed;
	for ( const QString& sRoot : roots ) {
		if ( sRoot.isEmpty() ) {
			continue;
		}
		const QString sCandidate =
			QDir( sRoot ).filePath( QStringLiteral( "Hydrogen/hydrogen.exe" ) );
		if ( QFileInfo::exists( sCandidate ) ) {
			installed << QFileInfo( sCandidate ).absoluteFilePath();
		}
	}
	return installed;
}

} // namespace H2Core

#endif // _WIN32
