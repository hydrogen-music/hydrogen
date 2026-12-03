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

// Win32 input translation of the plugin UI (PluginUiBackendWin32.cpp),
// in a header so the window smoke can check it directly.

#pragma once

#include <imgui.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace H2Core {

// Virtual key → ImGuiKey for the subset the basic UI needs (the X11
// backend's KeySym subset): navigation, digits, letters, minus, keypad
// minus, modifiers. The generic modifier VKs resolve to their L/R key
// from the message's lParam (imgui's own Win32 backend does the same):
// right Ctrl/Alt carry the extended-key flag, and the two Shift keys have
// distinct scan codes. The key state cannot tell: at key-up the released
// modifier is no longer down, so the left one never got released.
inline ImGuiKey imguiKeyFromVirtualKey( WPARAM wParam, LPARAM lParam ) {
	const bool bExtended = ( lParam & ( 1 << 24 ) ) != 0;
	const int vk = static_cast<int>( wParam );
	switch ( vk ) {
	case VK_BACK: return ImGuiKey_Backspace;
	case VK_TAB: return ImGuiKey_Tab;
	case VK_RETURN: return ImGuiKey_Enter;
	case VK_ESCAPE: return ImGuiKey_Escape;
	case VK_DELETE: return ImGuiKey_Delete;
	case VK_HOME: return ImGuiKey_Home;
	case VK_END: return ImGuiKey_End;
	case VK_PRIOR: return ImGuiKey_PageUp;
	case VK_NEXT: return ImGuiKey_PageDown;
	case VK_LEFT: return ImGuiKey_LeftArrow;
	case VK_RIGHT: return ImGuiKey_RightArrow;
	case VK_UP: return ImGuiKey_UpArrow;
	case VK_DOWN: return ImGuiKey_DownArrow;
	case VK_INSERT: return ImGuiKey_Insert;
	case VK_SPACE: return ImGuiKey_Space;
	case VK_OEM_MINUS: return ImGuiKey_Minus;
	case VK_OEM_PLUS: return ImGuiKey_Equal;
	case VK_SUBTRACT: return ImGuiKey_KeypadSubtract;
	case VK_SHIFT: {
		const UINT scanCode = static_cast<UINT>( ( lParam >> 16 ) & 0xff );
		return MapVirtualKeyW( scanCode, MAPVK_VSC_TO_VK_EX ) == VK_RSHIFT
			? ImGuiKey_RightShift : ImGuiKey_LeftShift;
	}
	case VK_CONTROL:
		return bExtended ? ImGuiKey_RightCtrl : ImGuiKey_LeftCtrl;
	case VK_MENU:
		return bExtended ? ImGuiKey_RightAlt : ImGuiKey_LeftAlt;
	default: break;
	}
	if ( vk >= '0' && vk <= '9' ) {
		return static_cast<ImGuiKey>( ImGuiKey_0 + ( vk - '0' ) );
	}
	if ( vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9 ) {
		return static_cast<ImGuiKey>(
			ImGuiKey_Keypad0 + ( vk - VK_NUMPAD0 ) );
	}
	if ( vk >= 'A' && vk <= 'Z' ) {
		return static_cast<ImGuiKey>( ImGuiKey_A + ( vk - 'A' ) );
	}
	return ImGuiKey_None;
}

} // namespace H2Core
