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

// X11 backend of PluginUiWindow (proposal 0006 TU2.3): a child window on the
// host-provided parent plus a GLX context, driven frame-by-frame from idle().
// The window/GLX mechanism is adapted from DISTRHO/Pugl (src/x11.c,
// src/x11_gl.c, ISC license) and the per-instance ImGui context discipline
// from DISTRHO/DPF-Widgets (opengl/DearImGui.cpp, ISC license).

#include "PluginUiBackend.h"

#include <imgui_impl_opengl3.h>

#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/Xresource.h>
#include <X11/keysym.h>
#include <GL/glx.h>

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <new>
#include <memory>
#include <string>
#include <thread>

namespace H2Core {

namespace {

// X11 KeySym → ImGuiKey for the subset the basic UI needs: navigation,
// digits, letters, minus (negative channel entry), modifiers. Everything
// else maps to ImGuiKey_None and only its composed text (if any) reaches
// imgui. Modifiers map to the real L/R keys; the ImGuiMod_* flags are
// separate key data that imgui does NOT derive from them —
// addModKeyEvent() sends them alongside (see PluginUiBackend.h).
ImGuiKey imguiKeyFromKeySym( KeySym keySym ) {
	switch ( keySym ) {
	case XK_BackSpace: return ImGuiKey_Backspace;
	case XK_Tab: return ImGuiKey_Tab;
	case XK_Return: return ImGuiKey_Enter;
	case XK_KP_Enter: return ImGuiKey_KeypadEnter;
	case XK_Escape: return ImGuiKey_Escape;
	case XK_Delete: return ImGuiKey_Delete;
	case XK_Home: return ImGuiKey_Home;
	case XK_End: return ImGuiKey_End;
	case XK_Page_Up: return ImGuiKey_PageUp;
	case XK_Page_Down: return ImGuiKey_PageDown;
	case XK_Left: return ImGuiKey_LeftArrow;
	case XK_Right: return ImGuiKey_RightArrow;
	case XK_Up: return ImGuiKey_UpArrow;
	case XK_Down: return ImGuiKey_DownArrow;
	case XK_Insert: return ImGuiKey_Insert;
	case XK_space: return ImGuiKey_Space;
	case XK_minus: return ImGuiKey_Minus;
	case XK_equal: return ImGuiKey_Equal;
	case XK_KP_Subtract: return ImGuiKey_KeypadSubtract;
	case XK_KP_Equal: return ImGuiKey_KeypadEqual;
	case XK_Shift_L: return ImGuiKey_LeftShift;
	case XK_Shift_R: return ImGuiKey_RightShift;
	case XK_Control_L: return ImGuiKey_LeftCtrl;
	case XK_Control_R: return ImGuiKey_RightCtrl;
	case XK_Alt_L: return ImGuiKey_LeftAlt;
	case XK_Alt_R: return ImGuiKey_RightAlt;
	case XK_Super_L: return ImGuiKey_LeftSuper;
	case XK_Super_R: return ImGuiKey_RightSuper;
	default: break;
	}
	if ( keySym >= XK_0 && keySym <= XK_9 ) {
		return static_cast<ImGuiKey>( ImGuiKey_0 + ( keySym - XK_0 ) );
	}
	if ( keySym >= XK_KP_0 && keySym <= XK_KP_9 ) {
		return static_cast<ImGuiKey>(
			ImGuiKey_Keypad0 + ( keySym - XK_KP_0 ) );
	}
	if ( keySym >= XK_a && keySym <= XK_z ) {
		return static_cast<ImGuiKey>( ImGuiKey_A + ( keySym - XK_a ) );
	}
	if ( keySym >= XK_A && keySym <= XK_Z ) {
		return static_cast<ImGuiKey>( ImGuiKey_A + ( keySym - XK_A ) );
	}
	return ImGuiKey_None;
}

// XA_STRING is Latin-1 — only pure-ASCII UTF-8 can be served as it
// without mojibake.
bool isPureAscii( const std::string& sText ) {
	return std::all_of( sText.begin(), sText.end(),
						[]( char c ) {
							return static_cast<unsigned char>( c ) < 0x80;
						} );
}

class PluginUiBackendX11 : public PluginUiBackend {
public:
	PluginUiBackendX11( std::uintptr_t parentNativeHandle, int width, int height )
		: m_parent( static_cast<Window>( parentNativeHandle ) )
		, m_width( width )
		, m_height( height ) {
		m_display = XOpenDisplay( nullptr );
		if ( m_display == nullptr ) {
			return;
		}

		// GL visual selection (Pugl x11_gl.c): the first FBConfig matching
		// the RGBA double-buffered window-bit attributes.
		static const int fbAttribs[] = {
			GLX_X_RENDERABLE, True,
			GLX_X_VISUAL_TYPE, GLX_TRUE_COLOR,
			GLX_DRAWABLE_TYPE, GLX_WINDOW_BIT,
			GLX_RENDER_TYPE, GLX_RGBA_BIT,
			GLX_DOUBLEBUFFER, True,
			None
		};
		int fbCount = 0;
		GLXFBConfig* fbConfigs = glXChooseFBConfig(
			m_display, DefaultScreen( m_display ), fbAttribs, &fbCount );
		if ( fbConfigs == nullptr || fbCount < 1 ) {
			if ( fbConfigs != nullptr ) {
				XFree( fbConfigs );
			}
			return;
		}
		m_fbConfig = fbConfigs[ 0 ];
		XFree( fbConfigs );

		XVisualInfo* visualInfo =
			glXGetVisualFromFBConfig( m_display, m_fbConfig );
		if ( visualInfo == nullptr ) {
			return;
		}
		m_visualInfo = visualInfo;

		// Child window on the host parent (Pugl x11.c puglRealize); a
		// zero parent means the self-managed top-level fallback window
		// (UI-5, TU5.2), parented on the root. The colormap comes from
		// the GL visual; the event mask is the input surface pumpEvents
		// translates (UI-4).
		const Window parentWindow = m_parent != None
			? m_parent : DefaultRootWindow( m_display );
		m_colormap = XCreateColormap(
			m_display, parentWindow, visualInfo->visual, AllocNone );
		XSetWindowAttributes attr = {};
		attr.colormap = m_colormap;
		attr.event_mask = ButtonPressMask | ButtonReleaseMask
			| EnterWindowMask | LeaveWindowMask
			| ExposureMask
			| FocusChangeMask
			| KeyPressMask | KeyReleaseMask
			| PointerMotionMask
			| StructureNotifyMask
			| VisibilityChangeMask;
		m_window = XCreateWindow(
			m_display, parentWindow, 0, 0, m_width, m_height, 0,
			visualInfo->depth, InputOutput, visualInfo->visual,
			CWColormap | CWEventMask, &attr );
		if ( m_window == None ) {
			return;
		}

		// The close protocol atoms, interned up front for pumpEvents.
		m_wmProtocols = XInternAtom( m_display, "WM_PROTOCOLS", False );
		m_wmDeleteWindow = XInternAtom( m_display, "WM_DELETE_WINDOW", False );
		// The clipboard atoms (the editor line's copy/paste), interned
		// up front like the close-protocol ones.
		m_clipboardAtom = XInternAtom( m_display, "CLIPBOARD", False );
		m_utf8StringAtom = XInternAtom( m_display, "UTF8_STRING", False );
		m_targetsAtom = XInternAtom( m_display, "TARGETS", False );
		m_incrAtom = XInternAtom( m_display, "INCR", False );
		m_selectionPropertyAtom = XInternAtom(
			m_display, "HYDROGEN_PLUGIN_CLIPBOARD", False );
		if ( m_parent == None ) {
			// The fallback window's WM close button must arrive as a
			// client message we surface as shouldClose(), not as a
			// destroy that kills the GLX drawable mid-frame — without
			// the protocol the window is unusable, so a failed
			// registration invalidates the backend. The class hint and
			// title identify the window to hosts and users ("Hydrogen"
			// is the brand name, not a translatable string).
			if ( XSetWMProtocols( m_display, m_window, &m_wmDeleteWindow,
								  1 ) == 0 ) {
				return;
			}
			XClassHint classHint = {};
			classHint.res_name = const_cast<char*>( "hydrogen" );
			classHint.res_class = const_cast<char*>( "Hydrogen" );
			XSetClassHint( m_display, m_window, &classHint );
			XStoreName( m_display, m_window, "Hydrogen" );
		}

		// XIM (TU6.2): UTF-8 composition and IME input. Preedit/status
		// "nothing": the basic UI has no preedit surface to draw
		// composition text into, so the input method floats its own —
		// on-the-spot preedit would need a draw callback and spot
		// negotiation, out of scope for the basic UI's ASCII entry. A
		// missing input method (headless Xvfb, bare hosts) is not an
		// error: translateKey() falls back to XLookupString.
		m_inputMethod = XOpenIM( m_display, nullptr, nullptr, nullptr );
		if ( m_inputMethod != nullptr ) {
			m_inputContext = XCreateIC( m_inputMethod,
				XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
				XNClientWindow, m_window,
				XNFocusWindow, m_window,
				nullptr );
			if ( m_inputContext == nullptr ) {
				XCloseIM( m_inputMethod );
				m_inputMethod = nullptr;
			}
		}

		// Legacy context (Pugl's fallback path): the imgui GL3 backend
		// targets compatibility-profile shaders, so CreateContextAttribsARB
		// buys nothing here.
		m_context = glXCreateNewContext(
			m_display, m_fbConfig, GLX_RGBA_TYPE, nullptr, True );
		if ( m_context == nullptr ) {
			return;
		}

		// Embedded = visible immediately (DPF WindowPrivateData).
		XMapWindow( m_display, m_window );
		XFlush( m_display );

		m_valid = true;
	}

	~PluginUiBackendX11() override {
		// Pugl teardown order: input context/method, GL context, window,
		// colormap, display.
		if ( m_display != nullptr ) {
			if ( m_inputContext != nullptr ) {
				XDestroyIC( m_inputContext );
			}
			if ( m_inputMethod != nullptr ) {
				XCloseIM( m_inputMethod );
			}
			if ( m_context != nullptr ) {
				// Defensive: a current context cannot be destroyed —
				// shutdownRenderBackend() already released it on the
				// normal path.
				if ( glXGetCurrentContext() == m_context ) {
					glXMakeCurrent( m_display, None, nullptr );
				}
				glXDestroyContext( m_display, m_context );
			}
			if ( m_window != None ) {
				XDestroyWindow( m_display, m_window );
			}
			if ( m_colormap != None ) {
				XFreeColormap( m_display, m_colormap );
			}
			XFlush( m_display );
			XCloseDisplay( m_display );
		}
		if ( m_visualInfo != nullptr ) {
			XFree( m_visualInfo );
		}
	}

	bool valid() const override {
		return m_valid;
	}

	std::uintptr_t nativeHandle() const override {
		return static_cast<std::uintptr_t>( m_window );
	}

	double scaleFactor() const override {
		// Host DPI (Pugl x11.c): Xft.dpi from the resource database / 96.
		if ( m_scaleFactor <= 0.0 && m_display != nullptr ) {
			char* resourceString = XResourceManagerString( m_display );
			if ( resourceString != nullptr ) {
				XrmDatabase database = XrmGetStringDatabase( resourceString );
				if ( database != nullptr ) {
					char* type = nullptr;
					XrmValue value = {};
					if ( XrmGetResource( database, "Xft.dpi", "Xft.dpi",
										  &type, &value )
						 && value.addr != nullptr ) {
						const double dpi = std::atof( value.addr );
						if ( dpi > 0.0 ) {
							m_scaleFactor = dpi / 96.0;
						}
					}
					XrmDestroyDatabase( database );
				}
			}
			if ( m_scaleFactor <= 0.0 ) {
				m_scaleFactor = 1.0;
			}
		}
		return m_scaleFactor;
	}

	void getSize( int& width, int& height ) const override {
		width = m_width;
		height = m_height;
	}

	void setSize( int width, int height ) override {
		if ( ! m_valid ) {
			return;
		}
		// The tracked size follows immediately; the ConfigureNotify the
		// resize produces confirms it on the next pump (or corrects a
		// WM-modified one).
		m_width = width;
		m_height = height;
		XResizeWindow( m_display, m_window, width, height );
		XFlush( m_display );
	}

	unsigned inputEventCount() const override {
		return m_inputEvents;
	}

	bool takeFrameRequest() override {
		const bool bRequested = m_bFrameRequested;
		m_bFrameRequested = false;
		return bRequested;
	}

	bool isPresentable() const override {
		return m_bPresentable;
	}

	void mouseState( float& x, float& y, int& nButtons ) const override {
		x = m_fMouseX;
		y = m_fMouseY;
		nButtons = m_nMouseButtons;
	}

	bool shouldClose() const override {
		return m_bShouldClose;
	}

	void installClipboardHandlers() override {
		// imgui's platform default is a no-op stub on X11, and the
		// legacy IO fields are remapped into PlatformIO only where
		// that stub is still installed — exactly here, so Win32's real
		// defaults cannot be shadowed.
		ImGuiIO& io = ImGui::GetIO();
		io.SetClipboardTextFn = &PluginUiBackendX11::setClipboardTextThunk;
		io.GetClipboardTextFn = &PluginUiBackendX11::getClipboardTextThunk;
		io.ClipboardUserData = this;
	}

	void pumpEvents() override {
		// Pugl dispatchX11Events: flush, then drain the queue. The caller
		// guarantees the per-instance ImGui context is current, so events
		// translate straight into its IO (UI-4).
		XFlush( m_display );
		while ( XEventsQueued( m_display, QueuedAfterReading ) > 0 ) {
			XEvent event = {};
			XNextEvent( m_display, &event );
			// The input method consumes composition events (TU6.2); the
			// composed result arrives later as a KeyPress.
			if ( XFilterEvent( &event, None ) ) {
				continue;
			}
			if ( event.xany.window != m_window ) {
				continue;
			}
			// Every event on the window can change what a frame must
			// show (input, exposure, stacking) — latch one frame request;
			// the window's gate coalesces and rate-limits it.
			m_bFrameRequested = true;
			switch ( event.type ) {
			case ConfigureNotify:
				m_width = event.xconfigure.width;
				m_height = event.xconfigure.height;
				break;
			case MapNotify:
				m_bPresentable = true;
				break;
			case UnmapNotify:
				m_bPresentable = false;
				break;
			case VisibilityNotify:
				// Fully obscured windows still receive events but cannot
				// present; partially obscured and visible ones can.
				m_bPresentable =
					event.xvisibility.state != VisibilityFullyObscured;
				break;
			case MotionNotify:
				translateMousePosition( event.xmotion.x, event.xmotion.y );
				++m_inputEvents;
				break;
			case EnterNotify:
				translateMousePosition( event.xcrossing.x, event.xcrossing.y );
				++m_inputEvents;
				break;
			case LeaveNotify:
				// imgui's off-window sentinel: -FLT_MAX drops the hover
				// from hit-testing (its own backends do the same).
				ImGui::GetIO().AddMousePosEvent( -FLT_MAX, -FLT_MAX );
				m_fMouseX = -1.0f;
				m_fMouseY = -1.0f;
				++m_inputEvents;
				break;
			case ButtonPress:
			case ButtonRelease:
				translateButton( event.xbutton );
				++m_inputEvents;
				break;
			case KeyPress:
			case KeyRelease:
				translateKey( event.xkey );
				++m_inputEvents;
				break;
		case FocusIn:
			if ( m_inputContext != nullptr ) {
				XSetICFocus( m_inputContext );
			}
			ImGui::GetIO().AddFocusEvent( true );
			++m_inputEvents;
			break;
		case FocusOut:
			if ( m_inputContext != nullptr ) {
				XUnsetICFocus( m_inputContext );
			}
			ImGui::GetIO().AddFocusEvent( false );
			++m_inputEvents;
			break;
			case SelectionRequest:
			// We own the CLIPBOARD and a client asks for the content
			// (the editor line's copy). Served inline — the requestor
			// blocks in its own event loop until the reply.
			serveSelectionRequest( event.xselectionrequest );
			break;
		case SelectionClear:
			// Another client took the CLIPBOARD: our copy is stale, and
			// the next paste must read the new owner instead of the
			// fast path.
			m_clipboardText.clear();
			break;
		case ClientMessage:
				// The WM close button (top-level only): surfaced as
				// shouldClose() — the owner decides the teardown, the
				// window stays mapped until then.
				if ( event.xclient.message_type == m_wmProtocols
					 && event.xclient.data.l[ 0 ]
							== static_cast<long>( m_wmDeleteWindow ) ) {
					m_bShouldClose = true;
				}
				break;
			default:
				break;
			}
		}
	}

	bool initRenderBackend() override {
		if ( ! glXMakeCurrent( m_display, m_window, m_context ) ) {
			return false;
		}
		disableVsync();
		if ( ! ImGui_ImplOpenGL3_Init() ) {
			glXMakeCurrent( m_display, None, nullptr );
			return false;
		}
		// The context stays current on the caller's thread (the frame
		// discipline): beginFrame() only re-makes it when another
		// context intervened.
		return true;
	}

	void shutdownRenderBackend() override {
		if ( glXGetCurrentContext() != m_context
			 && ! glXMakeCurrent( m_display, m_window, m_context ) ) {
			return;
		}
		ImGui_ImplOpenGL3_Shutdown();
		// Release before the destructor destroys the context — a
		// current context cannot be destroyed.
		glXMakeCurrent( m_display, None, nullptr );
	}

	void beginFrame() override {
		// Re-make only when another context displaced ours on this
		// thread (a sibling instance's frame, the host's own GL) — the
		// per-frame make/uncurrent churn is what slowed the host down.
		if ( glXGetCurrentContext() != m_context ) {
			glXMakeCurrent( m_display, m_window, m_context );
		}
		ImGui_ImplOpenGL3_NewFrame();
	}

	void renderFrame( ImDrawData* data ) override {
		ImGui_ImplOpenGL3_RenderDrawData( data );
	}

	void endFrame() override {
		glXSwapBuffers( m_display, m_window );
		// The context stays current for the next frame — uncurrenting
		// here would force a make-current on every following frame on
		// the host's thread.
	}

private:
	// Input translation (UI-4): native events → the current ImGui IO.
	// The caller guarantees the per-instance context is current.

	// Swap-interval 0 (clap-imgui-support's Present(0, 0) precedent): the
	// host's idle cadence — not the display's vsync — paces the frames,
	// and a vsynced swap on the host's main thread would block the host
	// (the Reaper slowdown's mechanism). The first available GLX
	// swap-control extension wins; none being available (Xvfb, remote
	// GL) is not an error — the swap stays unsynchronized, which is the
	// desired state anyway.
	void disableVsync() {
		const char* sExtensions = glXQueryExtensionsString(
			m_display, DefaultScreen( m_display ) );
		if ( sExtensions == nullptr ) {
			return;
		}
		// Token match, not substring: "GLX_EXT_swap_control" would also
		// match "GLX_EXT_swap_control_tear", and a _tear-only driver
		// would then take the EXT branch and silently skip MESA/SGI.
		const std::string sPaddedExtensions =
			std::string( " " ) + sExtensions + " ";
		const auto hasExtension = [ &sPaddedExtensions ]( const char* sName ) {
			return sPaddedExtensions.find( std::string( " " ) + sName + " " )
				!= std::string::npos;
		};
		if ( hasExtension( "GLX_EXT_swap_control" ) ) {
			using SwapIntervalEXT_t =
				void ( * )( Display*, GLXDrawable, int );
			const auto pSwapIntervalEXT = reinterpret_cast<SwapIntervalEXT_t>(
				glXGetProcAddress( reinterpret_cast<const GLubyte*>(
					"glXSwapIntervalEXT" ) ) );
			if ( pSwapIntervalEXT != nullptr ) {
				pSwapIntervalEXT( m_display, m_window, 0 );
			}
		}
		else if ( hasExtension( "GLX_MESA_swap_control" ) ) {
			using SwapIntervalMESA_t = int ( * )( unsigned int );
			const auto pSwapIntervalMESA =
				reinterpret_cast<SwapIntervalMESA_t>(
					glXGetProcAddress( reinterpret_cast<const GLubyte*>(
						"glXSwapIntervalMESA" ) ) );
			if ( pSwapIntervalMESA != nullptr ) {
				pSwapIntervalMESA( 0 );
			}
		}
		else if ( hasExtension( "GLX_SGI_swap_control" ) ) {
			using SwapIntervalSGI_t = int ( * )( int );
			const auto pSwapIntervalSGI =
				reinterpret_cast<SwapIntervalSGI_t>(
					glXGetProcAddress( reinterpret_cast<const GLubyte*>(
						"glXSwapIntervalSGI" ) ) );
			if ( pSwapIntervalSGI != nullptr ) {
				pSwapIntervalSGI( 0 );
			}
		}
	}

	void translateMousePosition( int x, int y ) {
		ImGui::GetIO().AddMousePosEvent( static_cast<float>( x ),
										static_cast<float>( y ) );
		m_fMouseX = static_cast<float>( x );
		m_fMouseY = static_cast<float>( y );
	}

	void translateButton( const XButtonEvent& button ) {
		// Selection transfers must carry a real event time (ICCCM
		// 2.6.3) — latch the latest input's stamp.
		m_lastInputTime = button.time;
		ImGuiIO& io = ImGui::GetIO();
		const bool bPressed = ( button.type == ButtonPress );
		// Position rides along: hosts may deliver a click without a
		// preceding motion (pointer warps, synthetic events).
		translateMousePosition( button.x, button.y );
		switch ( button.button ) {
		case 1:
			io.AddMouseButtonEvent( 0, bPressed );
			m_nMouseButtons = bPressed ? ( m_nMouseButtons | 1 )
				: ( m_nMouseButtons & ~1 );
			break;
		// X11 numbers buttons 1 left, 2 middle, 3 right; imgui orders
		// them 0 left, 1 right, 2 middle (imgui.h:
		// ImGuiMouseButton_*) — middle and right swap on the way in,
		// or right-click would land on the middle button.
		case 2:
			io.AddMouseButtonEvent( 2, bPressed );
			m_nMouseButtons = bPressed ? ( m_nMouseButtons | 4 )
				: ( m_nMouseButtons & ~4 );
			break;
		case 3:
			io.AddMouseButtonEvent( 1, bPressed );
			m_nMouseButtons = bPressed ? ( m_nMouseButtons | 2 )
				: ( m_nMouseButtons & ~2 );
			break;
		case 4:
		case 5:
			// The wheel reports as a press/release pair; only the press
			// carries a notch.
			if ( bPressed ) {
				io.AddMouseWheelEvent( 0.0f,
									   button.button == 4 ? 1.0f : -1.0f );
			}
			break;
		case 6:
		case 7:
			if ( bPressed ) {
				io.AddMouseWheelEvent( button.button == 6 ? 1.0f : -1.0f,
									   0.0f );
			}
			break;
		default:
			break;
		}
	}

	void translateKey( XKeyEvent& key ) {
		m_lastInputTime = key.time;
		ImGuiIO& io = ImGui::GetIO();
		const bool bPressed = ( key.type == KeyPress );
		KeySym keySym = NoSymbol;
		if ( m_inputContext != nullptr && bPressed ) {
			// XIM (TU6.2): UTF-8 composition — IME input and non-ASCII
			// locales. The IM's filtered events never reach here; the
			// composed result arrives as a KeyPress (keycode 0). The IM
			// lookup is defined for KeyPress events only — a release
			// comes back keysym-less and would be dropped as
			// ImGuiKey_None, sticking the key down — so releases take
			// the plain resolution below.
			std::string sText;
			lookupUtf8( key, keySym, sText );
			if ( ! sText.empty() ) {
				io.AddInputCharactersUTF8( sText.c_str() );
			}
		}
		else {
			// No input method (headless Xvfb, bare hosts) or a key
			// release: keysym and locale-encoded text in one plain
			// pass — XLookupString resolves the keycode's keysym for
			// presses and releases alike. The basic UI's entry is
			// ASCII (digits, minus), where byte == codepoint.
			char sRaw[ 32 ] = {};
			const int nText = XLookupString( &key, sRaw,
											 sizeof( sRaw ) - 1, &keySym,
											 nullptr );
			if ( bPressed && nText > 0 ) {
				for ( int ii = 0; ii < nText; ++ii ) {
					const unsigned char c =
						static_cast<unsigned char>( sRaw[ ii ] );
					if ( c < 0x80 ) {
						io.AddInputCharacter( c );
					}
				}
			}
		}
		const ImGuiKey imguiKey = imguiKeyFromKeySym( keySym );
		if ( imguiKey != ImGuiKey_None ) {
			io.AddKeyEvent( imguiKey, bPressed );
			addModKeyEvent( io, imguiKey, bPressed );
		}
	}

	// Compositions wider than the stack buffer report XBufferOverflow
	// with the needed size; the retry reads into a resized string.
	void lookupUtf8( XKeyEvent& key, KeySym& keySym, std::string& sText ) {
		char sStack[ 32 ] = {};
		Status status = 0;
		int nText = Xutf8LookupString( m_inputContext, &key, sStack,
									   sizeof( sStack ) - 1, &keySym,
									   &status );
		if ( status == XBufferOverflow ) {
			sText.resize( nText + 1 );
			nText = Xutf8LookupString( m_inputContext, &key, sText.data(),
									   static_cast<int>( sText.size() ) - 1,
									   &keySym, &status );
			sText.resize( nText > 0 ? static_cast<size_t>( nText ) : 0 );
		}
		else {
			sText.assign( sStack, nText > 0 ? static_cast<size_t>( nText )
											: 0 );
		}
	}

	// The clipboard (the editor line's copy/paste): ICCCM CLIPBOARD
	// ownership. Copy stores the text and takes the ownership; a
	// requestor's SelectionRequest is served from pumpEvents; paste
	// either answers the owned text directly or asks the current
	// owner and waits — bounded — for the SelectionNotify reply.

	static void setClipboardTextThunk( void* userData, const char* text ) {
		static_cast<PluginUiBackendX11*>( userData )
			->copyToClipboard( text );
	}
	static const char* getClipboardTextThunk( void* userData ) {
		return static_cast<PluginUiBackendX11*>( userData )
			->pasteFromClipboard();
	}

	void copyToClipboard( const char* text ) {
		m_clipboardText = text != nullptr ? text : "";
		// ICCCM 2.6.3: the ownership change must carry a real event
		// time; CurrentTime is only the never-saw-input fallback.
		XSetSelectionOwner( m_display, m_clipboardAtom, m_window,
							m_lastInputTime );
	}

	// imgui's contract: the returned pointer stays valid until the
	// next call — the member buffer provides that.
	const char* pasteFromClipboard() {
		// Fast path: we still own the CLIPBOARD, the last copy is the
		// answer — no round-trip.
		if ( XGetSelectionOwner( m_display, m_clipboardAtom )
			 == m_window ) {
			return m_clipboardText.c_str();
		}
		// Ask the current owner (another client's copy, a clipboard
		// manager) for UTF-8. The reply arrives asynchronously as a
		// SelectionNotify in our queue and imgui's paste is
		// synchronous, so wait for it — bounded: a vanished owner must
		// not hang the host's idle.
		XDeleteProperty( m_display, m_window, m_selectionPropertyAtom );
		XConvertSelection( m_display, m_clipboardAtom, m_utf8StringAtom,
						   m_selectionPropertyAtom, m_window,
						   m_lastInputTime );
		m_clipboardRetrieved.clear();
		const auto deadline = std::chrono::steady_clock::now()
			+ std::chrono::milliseconds( 250 );
		XEvent event = {};
		while ( std::chrono::steady_clock::now() < deadline ) {
			if ( XCheckTypedWindowEvent( m_display, m_window,
										 SelectionNotify, &event ) ) {
				readSelectionReply( event.xselection );
				break;
			}
			std::this_thread::sleep_for( std::chrono::milliseconds( 2 ) );
		}
		return m_clipboardRetrieved.c_str();
	}

	// ICCCM 2.6.2: answer a requestor's target negotiation. The reply
	// is the property write plus a synthetic SelectionNotify; a target
	// we cannot serve is refused with property None so the requestor
	// can fall back (UTF8_STRING after XA_STRING, or give up).
	void serveSelectionRequest( const XSelectionRequestEvent& request ) {
		XEvent response = {};
		response.xselection.type = SelectionNotify;
		response.xselection.display = request.display;
		response.xselection.requestor = request.requestor;
		response.xselection.selection = request.selection;
		response.xselection.target = request.target;
		response.xselection.time = request.time;
		response.xselection.property = None;
		if ( request.selection == m_clipboardAtom ) {
			// ICCCM: a None property field means the target itself
			// names the reply property.
			const Atom property = request.property != None
				? request.property : request.target;
			if ( request.target == m_targetsAtom ) {
				const Atom targets[] = { m_targetsAtom, m_utf8StringAtom,
										 XA_STRING };
				XChangeProperty( m_display, request.requestor, property,
								 XA_ATOM, 32, PropModeReplace,
								 reinterpret_cast<const unsigned char*>(
									 targets ),
								 static_cast<int>( sizeof( targets )
												   / sizeof( targets[ 0 ] ) ) );
				response.xselection.property = property;
			}
			else if ( request.target == m_utf8StringAtom ) {
				XChangeProperty( m_display, request.requestor, property,
								 m_utf8StringAtom, 8, PropModeReplace,
								 reinterpret_cast<const unsigned char*>(
									 m_clipboardText.c_str() ),
								 static_cast<int>( m_clipboardText.size() ) );
				response.xselection.property = property;
			}
			else if ( request.target == XA_STRING
					  && isPureAscii( m_clipboardText ) ) {
				// XA_STRING is Latin-1 — serving UTF-8 bytes with high
				// bits set would mojibake; refuse instead, the
				// requestor falls back to UTF8_STRING.
				XChangeProperty( m_display, request.requestor, property,
								 XA_STRING, 8, PropModeReplace,
								 reinterpret_cast<const unsigned char*>(
									 m_clipboardText.c_str() ),
								 static_cast<int>( m_clipboardText.size() ) );
				response.xselection.property = property;
			}
		}
		XSendEvent( m_display, request.requestor, False, NoEventMask,
					&response );
	}

	void readSelectionReply( const XSelectionEvent& selection ) {
		// A refusal (or no owner at all) answers property None.
		if ( selection.property != m_selectionPropertyAtom ) {
			return;
		}
		Atom actualType = None;
		int actualFormat = 0;
		unsigned long nItems = 0;
		unsigned long nBytesAfter = 0;
		unsigned char* data = nullptr;
		// A generous cap in 32-bit units (1 MiB) — paths are small, and
		// a bogus owner cannot make us allocate unbounded.
		if ( XGetWindowProperty( m_display, m_window,
								 m_selectionPropertyAtom, 0, 256 * 1024,
								 False, AnyPropertyType, &actualType,
								 &actualFormat, &nItems, &nBytesAfter,
								 &data ) != Success
			 || data == nullptr ) {
			if ( data != nullptr ) {
				XFree( data );
			}
			return;
		}
		if ( actualType == m_incrAtom ) {
			// INCR: the owner offers an incremental transfer. Paths are
			// small — decline by deleting the property (ICCCM 2.6.3's
			// refusal), the paste answers empty.
		}
		else if ( actualType == m_utf8StringAtom && actualFormat == 8 ) {
			m_clipboardRetrieved.assign(
				reinterpret_cast<const char*>( data ),
				static_cast<size_t>( nItems ) );
		}
		else if ( actualType == XA_STRING && actualFormat == 8 ) {
			// A minimal owner served Latin-1 under the requested
			// target's name — expand to UTF-8 (Latin-1 codepoints are
			// the Unicode ones; bytes >= 0x80 become two-byte
			// sequences).
			m_clipboardRetrieved.clear();
			m_clipboardRetrieved.reserve( nItems );
			const auto* bytes = reinterpret_cast<const unsigned char*>(
				data );
			for ( unsigned long ii = 0; ii < nItems; ++ii ) {
				if ( bytes[ ii ] < 0x80 ) {
					m_clipboardRetrieved.push_back(
						static_cast<char>( bytes[ ii ] ) );
				}
				else {
					m_clipboardRetrieved.push_back(
						static_cast<char>( 0xC0 | ( bytes[ ii ] >> 6 ) ) );
					m_clipboardRetrieved.push_back(
						static_cast<char>( 0x80 | ( bytes[ ii ] & 0x3F ) ) );
				}
			}
		}
		XFree( data );
		// The transfer property is the requestor's to clean up.
		XDeleteProperty( m_display, m_window, m_selectionPropertyAtom );
	}

	Display* m_display = nullptr;
	Window m_parent = None;
	Window m_window = None;
	XIM m_inputMethod = nullptr;
	XIC m_inputContext = nullptr;
	Colormap m_colormap = None;
	GLXFBConfig m_fbConfig = nullptr;
	XVisualInfo* m_visualInfo = nullptr;
	GLXContext m_context = nullptr;
	Atom m_wmProtocols = None;
	Atom m_wmDeleteWindow = None;
	// The clipboard atoms (the editor line's copy/paste), interned up
	// front like the close-protocol ones.
	Atom m_clipboardAtom = None;
	Atom m_utf8StringAtom = None;
	Atom m_targetsAtom = None;
	Atom m_incrAtom = None;
	Atom m_selectionPropertyAtom = None;
	// The owned text we serve as the CLIPBOARD's owner, and the paste
	// result buffer — imgui's contract keeps the returned pointer
	// valid until the next call.
	std::string m_clipboardText;
	std::string m_clipboardRetrieved;
	// The latest input event's timestamp — selection transfers must
	// carry a real event time (ICCCM 2.6.3).
	Time m_lastInputTime = CurrentTime;
	int m_width = 0;
	int m_height = 0;
	unsigned m_inputEvents = 0;
	// The translated mouse state (mouseState()).
	float m_fMouseX = -1.0f;
	float m_fMouseY = -1.0f;
	int m_nMouseButtons = 0;
	mutable double m_scaleFactor = 0.0;
	bool m_bShouldClose = false;
	// The frame-request latch (takeFrameRequest) and the presentability
	// the Map/Unmap/VisibilityNotify events track — presentable starts
	// true: the constructor maps the window (embedded = visible).
	bool m_bFrameRequested = false;
	bool m_bPresentable = true;
	bool m_valid = false;
};

} // namespace

std::unique_ptr<PluginUiBackend> createPluginUiBackend(
	std::uintptr_t parentNativeHandle, int width, int height ) {
	auto* backend = new ( std::nothrow ) PluginUiBackendX11(
		parentNativeHandle, width, height );
	if ( backend == nullptr ) {
		return nullptr;
	}
	return std::unique_ptr<PluginUiBackend>( backend );
}

} // namespace H2Core
