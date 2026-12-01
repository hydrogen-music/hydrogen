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

#include "Wine.h"

#ifdef WIN32
#include <windows.h>
#endif

namespace H2Core {
	bool runsUnderWine() {
#ifdef WIN32
		// Wine's ntdll exports its version - Windows' does not.
		const HMODULE hNtdll = GetModuleHandleW( L"ntdll.dll" );
		return hNtdll != nullptr &&
			GetProcAddress( hNtdll, "wine_get_version" ) != nullptr;
#else
		return false;
#endif
	}
};
