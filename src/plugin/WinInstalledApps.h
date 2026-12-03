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

#ifndef H2C_WIN_INSTALLED_APPS_H
#define H2C_WIN_INSTALLED_APPS_H

#ifdef _WIN32

#include <optional>

#include <QtCore/QString>
#include <QtCore/QStringList>

namespace H2Core {

/** A Hydrogen application installed on this Windows system - the mirror
 * of the macOS app bundles (MacAppBundles, ADR 0038) on Windows
 * (ADR 0039). */
struct WinInstalledAppInfo {
	/** Absolute path of the application's executable. */
	QString sExecutable;
	/** The `ProductVersion` of its version resource, e.g.
	 * "2.0.0-pre-alpha" - the same string CMake writes into the
	 * plugin's version. Empty if the executable has no version
	 * resource (e.g. one built before the resource was introduced). */
	QString sVersion;
};

namespace WinInstalledApps {

/** Whether @a sExecutable is a usable editor candidate: an existing,
 * executable file, reported with the version of its version resource
 * (empty when it has none). */
std::optional<WinInstalledAppInfo> read( const QString& sExecutable );

/** Hydrogen executables installed on this system: the NSIS install
 * folder (CPACK_NSIS_INSTALL_ROOT `$PROGRAMFILES64`,
 * CPACK_PACKAGE_INSTALL_DIRECTORY "Hydrogen") in both Program Files
 * flavors, then the per-user Programs convention. Only paths that
 * exist; never a search relative to the plugin. */
QStringList installed();

}

} // namespace H2Core

#endif // _WIN32
#endif // H2C_WIN_INSTALLED_APPS_H
