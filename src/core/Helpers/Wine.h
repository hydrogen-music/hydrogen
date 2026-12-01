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

#ifndef H2C_WINE_H
#define H2C_WINE_H

namespace H2Core {

	/** Whether the process is a Windows binary running in Wine (e.g. the
	 * tests of the MXE cross build). Wine's timing and its handling of the
	 * environment differ from Windows: tests depending on either use this to
	 * skip instead of failing for reasons unrelated to Hydrogen. */
	bool runsUnderWine();

};
#endif
