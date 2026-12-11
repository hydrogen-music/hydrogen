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

#include "UrlCatcher.h"

#include <QDesktopServices>
#include <QStringList>

namespace {
// The empty scheme catches paths passed without a scheme, which the platform
// would otherwise try to open itself.
const QStringList schemes{ "http", "https", "file", "" };
}  // namespace

UrlCatcher::UrlCatcher()
{
	for ( const auto& sScheme : schemes ) {
		QDesktopServices::setUrlHandler( sScheme, this, "openUrl" );
	}
}

UrlCatcher::~UrlCatcher()
{
	for ( const auto& sScheme : schemes ) {
		QDesktopServices::unsetUrlHandler( sScheme );
	}
}

QList<QUrl> UrlCatcher::takeUrls()
{
	QList<QUrl> urls;
	urls.swap( m_urls );
	return urls;
}

void UrlCatcher::openUrl( const QUrl& url )
{
	m_urls << url;
}
