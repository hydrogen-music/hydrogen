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

// Window smoke (proposal 0006 TU2.1/TU2.2): a PluginUiWindow embedded on a
// test-created native parent — the child must be valid, mapped and parented,
// idle frames must not crash, and teardown must leave no child behind — plus
// the parentless fallback window (UI-5, TU5.2) with its WM close protocol.
// Skips with a message when the platform has no display to create a parent
// on, or no usable GL/Metal to embed with (headless or virtualized CI); the
// manual spike gate (TU2.4) answers the real-host questions CI cannot.

#include "PluginUiLandingView.h"
#include "PluginUiMappingView.h"
#include "PluginUiMixerView.h"
#include "PluginUiStyle.h"
#include "PluginUiWindow.h"

#include <plugin/HydrogenPlugin.h>

#include <core/config.h>
#include <core/CommonStrings.h>
#include <core/CoreActionController.h>
#include <core/Hydrogen.h>
#include <core/Midi/Midi.h>
#include <core/Object.h>
#include <core/Helpers/Filesystem.h>
#include <core/Logger.h>
#include <core/Preferences/Preferences.h>
#include <core/Preferences/Theme.h>

#include <QCoreApplication>
#include <QFileInfo>
#include <QTemporaryDir>

#include <imgui.h>
// The mixer probes below walk the window list (FindWindowByName) and
// read lane/tooltip window state directly — the smoke's job is
// white-box: the interesting mixer facts (the strip lane's scrollbar,
// the name tooltip) are not items, so no public query reaches them.
#include <imgui_internal.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>

#if defined( _WIN32 )
#include "PluginUiWin32Input.h"

#include <windows.h>
#elif defined( __APPLE__ )
#import <Carbon/Carbon.h>  // kVK_* virtual key codes
#import <Cocoa/Cocoa.h>

// A host app's Edit menu actions (the keyboard-shortcut probe): the
// smoke's main menu sends them to the first object in the responder
// chain answering them — this one, the app delegate — so the menu's
// key equivalents are enabled just as in a real host.
// SWELL's (REAPER's) class-name query on a foreign NSView: its
// GetClassName() answers what this selector returns.
@protocol H2SmokeSwellClass
- (const char*)getSwellClass;
@end

@interface H2SmokeHostResponder : NSObject <NSApplicationDelegate>
@property (nonatomic, assign) int nEditActions;
@property (nonatomic, assign) int nSaveActions;
@end
@implementation H2SmokeHostResponder
- (void)selectAll: (id)sender {
	++self.nEditActions;
}
- (void)copy: (id)sender {
	++self.nEditActions;
}
- (void)cut: (id)sender {
	++self.nEditActions;
}
- (void)paste: (id)sender {
	++self.nEditActions;
}
- (void)delete: (id)sender {
	++self.nEditActions;
}
- (void)saveDocument: (id)sender {
	++self.nSaveActions;
}
@end
#else
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <GL/glx.h>
#endif

namespace {

bool g_bOk = true;

void check( bool bCondition, const char* sMessage ) {
	if ( ! bCondition ) {
		g_bOk = false;
		std::fprintf( stderr, "PLUGIN UI SMOKE: %s\n", sMessage );
	}
}

} // namespace

int main( int argc, char** argv ) {
	// Deterministic data roots, the unit suite's setupEnvironment
	// pattern: the HydrogenPlugin instances below bootstrap
	// Base/Filesystem on first construction, resolving the system data
	// folder from the baked install prefix — green only where hydrogen
	// happens to be installed (a developer box's dist/), and an empty
	// fallback kit on fresh checkouts, which left the mixer without
	// the strip overflow the UI-4 check requires. Bootstrapping first
	// wins: the plugin's bootstrap is a no-op in a process that
	// already did them. System data = the source data/ (GMRockKit
	// ships there); user data = a transient dir, so no host machine
	// state (drumkits, preferences) leaks into the render.
	QCoreApplication app( argc, argv );
	// The tmp dir must exist before the transient dir and the log file
	// below are placed in/next to it — the suite's lesson.
	if ( ! H2Core::Filesystem::mkdir( H2Core::Filesystem::tmpDir() ) ) {
		std::fprintf( stderr, "PLUGIN UI SMOKE: FAILED — no tmp dir\n" );
		return 1;
	}
	QTemporaryDir userDataDir(
		H2Core::Filesystem::tmpDir() + "-smoke-user-XXXXX" );
	userDataDir.setAutoRemove( false );
	if ( ! userDataDir.isValid() ) {
		std::fprintf( stderr,
					  "PLUGIN UI SMOKE: FAILED — no transient user dir\n" );
		return 1;
	}
	// A per-process log file in the plugin's own naming scheme — the
	// smoke is a plugin process; the plugin instances below find a
	// logger available and reuse it.
	const QFileInfo logInfo( H2Core::Filesystem::logFilePath() );
	const QString sLogPath = H2Core::Filesystem::tmpDir() + "/" +
		logInfo.completeBaseName() +
		QString( "_%1_plugin_ui_smoke." )
			.arg( QCoreApplication::applicationPid() ) +
		logInfo.suffix();
	H2Core::Logger* pLogger = H2Core::Logger::bootstrap(
		H2Core::Logger::Error | H2Core::Logger::Warning |
			H2Core::Logger::Info,
		sLogPath,
		H2Core::Logger::Option::Timestamps |
			H2Core::Logger::Option::Append );
	if ( pLogger == nullptr ) {
		std::fprintf( stderr, "PLUGIN UI SMOKE: FAILED — no logger\n" );
		return 1;
	}
	H2Core::Base::bootstrap( pLogger, false );
	if ( ! H2Core::Filesystem::bootstrap(
			 pLogger, CMAKE_SOURCE_DIR "/data", userDataDir.path(),
			 userDataDir.path() + "/hydrogen.conf", sLogPath ) ) {
		std::fprintf( stderr,
					  "PLUGIN UI SMOKE: FAILED — Filesystem bootstrap\n" );
		return 1;
	}
#if defined( _WIN32 )
	// A desktop session is required to create the test parent. Creation
	// failure is indistinguishable from a headless session here, so it
	// skips rather than fails.
	const WNDCLASSW wc = { 0, DefWindowProcW, 0, 0, GetModuleHandle( nullptr ),
						   nullptr, nullptr, nullptr, nullptr,
						   L"h2pluginuismoke" };
	if ( RegisterClassW( &wc ) == 0 ) {
		std::printf( "PLUGIN UI SMOKE: SKIP — cannot register a window class\n" );
		return 0;
	}
	const HWND hParent = CreateWindowExW( 0, L"h2pluginuismoke", L"smoke parent",
										 WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0,
										 300, 200, nullptr, nullptr,
										 GetModuleHandle( nullptr ), nullptr );
	if ( hParent == nullptr ) {
		std::printf( "PLUGIN UI SMOKE: SKIP — no desktop to create a parent\n" );
		return 0;
	}
	{
		H2Core::PluginUiWindow window(
			reinterpret_cast<std::uintptr_t>( hParent ), 200, 150 );
		if ( ! window.isValid() ) {
			// Virtualized sessions may expose only the generic GDI
			// OpenGL 1.1 implementation; the GL3 backend's loader
			// cannot resolve against it. That is an environment gap,
			// not a verdict (TU2.2) — the manual spike gate covers
			// real Windows hosts.
			std::printf( "PLUGIN UI SMOKE: SKIP — no usable OpenGL for the embed\n" );
			DestroyWindow( hParent );
			return 0;
		}
		check( window.nativeHandle() != 0, "null native handle (TU2.2)" );
		for ( int i = 0; i < 5; ++i ) {
			window.idle();
		}

		// Keyboard input reaches only the focused window, and a click
		// does not focus a child window by itself: without taking the
		// focus, the text fields never receive a key.
		const HWND hChild = reinterpret_cast<HWND>( window.nativeHandle() );
		SetFocus( hParent );
		SendMessageW( hChild, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM( 5, 5 ) );
		SendMessageW( hChild, WM_LBUTTONUP, 0, MAKELPARAM( 5, 5 ) );
		check( GetFocus() == hChild,
			   "click did not focus the embedded window" );
		SetFocus( hParent );

		// Hosts driving their windows through the dialog manager keep
		// arrows, Tab, Enter and characters unless asked for them.
		const LRESULT dialogCode =
			SendMessageW( hChild, WM_GETDLGCODE, 0, 0 );
		check( ( dialogCode & DLGC_WANTALLKEYS ) != 0 &&
				   ( dialogCode & DLGC_WANTCHARS ) != 0,
			   "embedded window does not claim all keys" );
	}

	// Modifiers resolve to their side from the message itself: the key
	// state at key-up time no longer tells which one was released, which
	// left the left modifiers pressed for good - and a stuck Ctrl makes
	// imgui's text fields drop every typed character.
	{
		const auto keyLParam = []( UINT scanCode, bool bExtended ) {
			return static_cast<LPARAM>( ( scanCode << 16 ) |
										( bExtended ? ( 1u << 24 ) : 0u ) );
		};
		const UINT leftShift = MapVirtualKeyW( VK_LSHIFT, MAPVK_VK_TO_VSC );
		const UINT rightShift = MapVirtualKeyW( VK_RSHIFT, MAPVK_VK_TO_VSC );
		const UINT ctrl = MapVirtualKeyW( VK_CONTROL, MAPVK_VK_TO_VSC );
		const UINT alt = MapVirtualKeyW( VK_MENU, MAPVK_VK_TO_VSC );
		check( H2Core::imguiKeyFromVirtualKey(
				   VK_SHIFT, keyLParam( leftShift, false ) ) ==
				   ImGuiKey_LeftShift,
			   "left Shift not mapped" );
		check( H2Core::imguiKeyFromVirtualKey(
				   VK_SHIFT, keyLParam( rightShift, false ) ) ==
				   ImGuiKey_RightShift,
			   "right Shift not mapped" );
		check( H2Core::imguiKeyFromVirtualKey(
				   VK_CONTROL, keyLParam( ctrl, false ) ) == ImGuiKey_LeftCtrl,
			   "left Ctrl not mapped" );
		check( H2Core::imguiKeyFromVirtualKey(
				   VK_CONTROL, keyLParam( ctrl, true ) ) == ImGuiKey_RightCtrl,
			   "right Ctrl not mapped" );
		check( H2Core::imguiKeyFromVirtualKey(
				   VK_MENU, keyLParam( alt, false ) ) == ImGuiKey_LeftAlt,
			   "left Alt not mapped" );
		check( H2Core::imguiKeyFromVirtualKey(
				   VK_MENU, keyLParam( alt, true ) ) == ImGuiKey_RightAlt,
			   "right Alt not mapped" );
	}
	// The real views (UI-4): a plugin-backed window must construct the
	// three views and render frames without crashing — the renderers'
	// coverage (TU1.3: no logic, so the smoke is their test).
	{
		H2Core::HydrogenPlugin plugin( 44100, 512, 2 );
		plugin.activate( 44100, 512 );
		H2Core::PluginUiWindow viewWindow(
			reinterpret_cast<std::uintptr_t>( hParent ), 200, 150,
			&plugin );
		check( viewWindow.isValid(), "plugin-backed window invalid (UI-4)" );
		for ( int i = 0; i < 5; ++i ) {
			viewWindow.idle();
		}
	}
	DestroyWindow( hParent );
#elif defined( __APPLE__ )
	// A window server is required to create the test parent. Without one
	// (headless CI) the embed cannot be verified and skips; the manual
	// spike gate (TU2.4) covers real macOS hosts.
	NSWindow* pParent = [[NSWindow alloc]
		initWithContentRect: NSMakeRect( 0, 0, 300, 200 )
				  styleMask: NSWindowStyleMaskTitled
					backing: NSBackingStoreBuffered
					  defer: NO];
	if ( pParent == nullptr || pParent.contentView == nullptr ) {
		std::printf( "PLUGIN UI SMOKE: SKIP — no window server to create a parent\n" );
		return 0;
	}
	{
		H2Core::PluginUiWindow window(
			reinterpret_cast<std::uintptr_t>( pParent.contentView ), 200, 150 );
		if ( ! window.isValid() ) {
			// Metal may be unavailable in virtualized/headless sessions;
			// that is an environment gap, not a verdict (TU2.2).
			std::printf( "PLUGIN UI SMOKE: SKIP — no Metal device for the embed\n" );
			[pParent close];
			return 0;
		}
		check( window.nativeHandle() != 0, "null native handle (TU2.2)" );
		for ( int i = 0; i < 5; ++i ) {
			window.idle();
		}
	}
	// The real views (UI-4): a plugin-backed window must construct the
	// three views and render frames without crashing — the renderers'
	// coverage (TU1.3: no logic, so the smoke is their test).
	{
		H2Core::HydrogenPlugin plugin( 44100, 512, 2 );
		plugin.activate( 44100, 512 );
		H2Core::PluginUiWindow viewWindow(
			reinterpret_cast<std::uintptr_t>( pParent.contentView ), 200,
			150, &plugin );
		check( viewWindow.isValid(), "plugin-backed window invalid (UI-4)" );
		for ( int i = 0; i < 5; ++i ) {
			viewWindow.idle();
		}

		// The editor line's keyboard shortcuts (Cmd+A/C/X/V) and the
		// NSPasteboard clipboard through the REAL AppKit path — the
		// macOS twin of the X11 probe. Key-downs follow
		// NSApplication's dispatch order: the window's view tree gets
		// a Cmd chord as key equivalent first, then the host's main
		// menu, and only an unclaimed chord reaches the first
		// responder's keyDown:. The smoke installs a host-like Edit
		// menu whose items are enabled (a host object answers their
		// actions), so a chord the view does not claim is eaten by
		// the "host". Key-ups go through [NSApp sendEvent:] itself,
		// which drops them while Cmd is held — only an event monitor
		// sees them; a lost key-up leaves C/V held in imgui, and a
		// held V repeats the paste on the next Cmd press.
		@autoreleasepool {
			[NSApplication sharedApplication];
			NSView* const pView =
				reinterpret_cast<NSView*>( viewWindow.nativeHandle() );
			NSPasteboard* const pPasteboard =
				[NSPasteboard generalPasteboard];
			// The smoke runs on a developer's desktop: the general
			// pasteboard is theirs, so its items are restored below.
			NSMutableArray* const pSavedItems = [NSMutableArray array];
			for ( NSPasteboardItem* pItem in pPasteboard.pasteboardItems ) {
				NSPasteboardItem* const pCopy =
					[[[NSPasteboardItem alloc] init] autorelease];
				for ( NSPasteboardType type in pItem.types ) {
					NSData* const pData = [pItem dataForType: type];
					if ( pData != nil ) {
						[pCopy setData: pData forType: type];
					}
				}
				[pSavedItems addObject: pCopy];
			}

			H2SmokeHostResponder* const pHost =
				[[[H2SmokeHostResponder alloc] init] autorelease];
			NSMenu* const pMainMenu =
				[[[NSMenu alloc] initWithTitle: @""] autorelease];
			NSMenuItem* const pEditItem =
				[[[NSMenuItem alloc] init] autorelease];
			NSMenu* const pEditMenu =
				[[[NSMenu alloc] initWithTitle: @"Edit"] autorelease];
			[pEditMenu addItemWithTitle: @"Select All"
								 action: @selector( selectAll: )
						  keyEquivalent: @"a"];
			[pEditMenu addItemWithTitle: @"Copy"
								 action: @selector( copy: )
						  keyEquivalent: @"c"];
			[pEditMenu addItemWithTitle: @"Cut"
								 action: @selector( cut: )
						  keyEquivalent: @"x"];
			[pEditMenu addItemWithTitle: @"Paste"
								 action: @selector( paste: )
						  keyEquivalent: @"v"];
			// REAPER binds Forward Delete (no modifier) to removing the
			// selected FX: a function key AppKit offers as key
			// equivalent, Cmd or not.
			NSMenuItem* const pDeleteItem = [pEditMenu
				addItemWithTitle: @"Delete"
						  action: @selector( delete: )
				   keyEquivalent: [NSString stringWithFormat: @"%C",
											 (unichar)NSDeleteFunctionKey]];
			pDeleteItem.keyEquivalentModifierMask = 0;
			[pEditMenu addItemWithTitle: @"Save"
								 action: @selector( saveDocument: )
						  keyEquivalent: @"s"];
			pEditItem.submenu = pEditMenu;
			[pMainMenu addItem: pEditItem];
			NSMenu* const pPreviousMenu = [NSApp mainMenu];
			id<NSApplicationDelegate> const pPreviousDelegate =
				[NSApp delegate];
			[NSApp setMainMenu: pMainMenu];
			[NSApp setDelegate: pHost];

			// The plugin's minimum size shows the whole editor line.
			[pParent setContentSize: NSMakeSize( 640, 400 )];
			viewWindow.setSize( 640, 400 );
			const auto settle = [ & ]() {
				std::this_thread::sleep_for(
					std::chrono::milliseconds( 40 ) );
				viewWindow.requestFrame();
				viewWindow.idle();
			};
			settle();
			settle();
			check( pParent.firstResponder == pView,
				   "embedded view is not the first responder" );

			float fInputX = 0.0f;
			float fInputY = 0.0f;
			float fInputW = 0.0f;
			float fInputH = 0.0f;
			check( viewWindow.editorInputRect( fInputX, fInputY, fInputW,
											   fInputH ),
				   "editor input rect not recorded (keyboard shortcuts)" );
			if ( fInputW > 0.0f && fInputH > 0.0f ) {
				const NSInteger nWindow = pParent.windowNumber;
				// View-local top-left coordinates → window coordinates
				// (NSView is not flipped).
				const NSPoint clickPoint = [pView
					convertPoint: NSMakePoint(
									  fInputX + fInputW * 0.5f,
									  pView.bounds.size.height
										  - ( fInputY + fInputH * 0.5f ) )
						  toView: nil];
				const auto mouseEvent = [ nWindow, clickPoint ](
											NSEventType type ) {
					return [NSEvent
						mouseEventWithType: type
								  location: clickPoint
							 modifierFlags: 0
								 timestamp: 0
							  windowNumber: nWindow
								   context: nil
							   eventNumber: 0
								clickCount: 1
								  pressure: type == NSEventTypeLeftMouseUp
												? 0.0f
												: 1.0f];
				};
				// SWELL hosts (REAPER) run a key bound to one of their
				// actions unless the focused view is a text field —
				// for a foreign NSView, one whose class name (SWELL's
				// GetClassName(), i.e. getSwellClass) is "Edit". The
				// view is one only while a text field is active: the
				// host keeps its shortcuts (Space for the transport)
				// elsewhere. The query is SWELL's GetClassName().
				const auto swellClassName = [ pView ]() -> std::string {
					if ( ! [pView respondsToSelector: @selector(
											getSwellClass )] ) {
						return std::string();
					}
					const char* sClass =
						[(id<H2SmokeSwellClass>)pView getSwellClass];
					return sClass != nullptr ? std::string( sClass )
											 : std::string();
				};
				check( swellClassName().empty(),
					   "the view posed as a host text field with no text "
					   "field active" );

				// The hover lead-in, press and release each get their
				// own rendered frame (the X11 tab-click pattern).
				[pView mouseMoved: mouseEvent( NSEventTypeMouseMoved )];
				settle();
				[pView mouseDown: mouseEvent( NSEventTypeLeftMouseDown )];
				settle();
				[pView mouseUp: mouseEvent( NSEventTypeLeftMouseUp )];
				settle();

				check( swellClassName() == "Edit",
					   "the focused field is no text field to a SWELL "
					   "host (getSwellClass)" );

				// The device-dependent side bits real hardware events
				// carry next to the class-wide flags (IOLLEvent.h).
				const NSEventModifierFlags leftCommand =
					NSEventModifierFlagCommand | 0x08;
				const NSEventModifierFlags rightControl =
					NSEventModifierFlagControl | 0x2000;
				const auto keyEvent = [ nWindow ]( NSEventType type,
												   unsigned short nKeyCode,
												   NSEventModifierFlags flags,
												   NSString* sCharacters ) {
					return [NSEvent keyEventWithType: type
											location: NSZeroPoint
									   modifierFlags: flags
										   timestamp: 0
										windowNumber: nWindow
											 context: nil
										  characters: sCharacters
						 charactersIgnoringModifiers: sCharacters
										   isARepeat: NO
											 keyCode: nKeyCode];
				};
				const auto keyDown = [ & ]( NSEvent* pEvent ) {
					// Cmd chords and function keys (Forward Delete, the
					// arrows, Home/End, ...) go through the key-equivalent
					// pass.
					if ( ( pEvent.modifierFlags
						   & ( NSEventModifierFlagCommand
							   | NSEventModifierFlagFunction ) ) != 0 ) {
						if ( [pParent performKeyEquivalent: pEvent] ) {
							return;
						}
						if ( [[NSApp mainMenu]
								performKeyEquivalent: pEvent] ) {
							return;
						}
					}
					[pParent sendEvent: pEvent];
				};
				const auto keyUp = [ & ]( NSEvent* pEvent ) {
					if ( ( pEvent.modifierFlags
						   & NSEventModifierFlagCommand ) != 0 ) {
						[NSApp sendEvent: pEvent];
					}
					else {
						// NSApp forwards plain key-ups to the key
						// window only; the smoke's parent is not key.
						[pParent sendEvent: pEvent];
					}
				};
				const auto flagsChanged = [ & ]( unsigned short nKeyCode,
												NSEventModifierFlags flags ) {
					[pParent sendEvent: keyEvent( NSEventTypeFlagsChanged,
												  nKeyCode, flags, @"" )];
					settle();
				};
				// A key outside the backend's map: the typed text
				// arrives through insertText: alone.
				const unsigned short nUnmappedKeyCode = 0x7F;
				const auto typeText = [ & ]( const char* sText ) {
					for ( const char* p = sText; *p != '\0'; ++p ) {
						NSString* const sChar =
							[NSString stringWithFormat: @"%c", *p];
						keyDown( keyEvent( NSEventTypeKeyDown,
										   nUnmappedKeyCode, 0, sChar ) );
						settle();
						keyUp( keyEvent( NSEventTypeKeyUp,
										 nUnmappedKeyCode, 0, sChar ) );
						settle();
					}
				};
				const auto tapCommandChord = [ & ]( unsigned short nKeyCode,
												   NSString* sCharacter ) {
					flagsChanged( kVK_Command, leftCommand );
					keyDown( keyEvent( NSEventTypeKeyDown, nKeyCode,
									   leftCommand, sCharacter ) );
					settle();
					keyUp( keyEvent( NSEventTypeKeyUp, nKeyCode,
									 leftCommand, sCharacter ) );
					settle();
					flagsChanged( kVK_Command, 0 );
				};
				const auto pasteboardText = [ pPasteboard ]() {
					NSString* const sText =
						[pPasteboard stringForType: NSPasteboardTypeString];
					return std::string( sText != nil ? sText.UTF8String
													 : "" );
				};
				const auto setPasteboardText = [ pPasteboard ](
												   NSString* sText ) {
					[pPasteboard clearContents];
					[pPasteboard setString: sText
								   forType: NSPasteboardTypeString];
				};

				// Select all + type replaces the prefilled default (the
				// resolved editor) deterministically; Cmd+C hands the
				// field's text to the pasteboard.
				setPasteboardText( @"untouched" );
				tapCommandChord( kVK_ANSI_A, @"a" );
				typeText( "/tmp/hydrogen-editor" );
				tapCommandChord( kVK_ANSI_C, @"c" );
				check( pasteboardText() == "/tmp/hydrogen-editor",
					   "Cmd+C did not copy the field's text to the "
					   "pasteboard" );

				// Cut empties the field, the typed x is all that
				// remains, the paste inserts at the caret; the closing
				// select-all + copy reads the field back.
				tapCommandChord( kVK_ANSI_X, @"x" );
				typeText( "x" );
				tapCommandChord( kVK_ANSI_V, @"v" );
				tapCommandChord( kVK_ANSI_A, @"a" );
				tapCommandChord( kVK_ANSI_C, @"c" );
				check( pasteboardText() == "x/tmp/hydrogen-editor",
					   "the cut/paste chords did not edit the field" );
				if ( pasteboardText() != "x/tmp/hydrogen-editor" ) {
					std::fprintf( stderr, "PLUGIN UI SMOKE: field reads "
										  "\"%s\"\n",
								  pasteboardText().c_str() );
				}

				// A foreign copy (non-ASCII) is pasted over the whole
				// field.
				setPasteboardText( @"/Äpplications/foreign" );
				tapCommandChord( kVK_ANSI_A, @"a" );
				tapCommandChord( kVK_ANSI_V, @"v" );
				tapCommandChord( kVK_ANSI_A, @"a" );
				tapCommandChord( kVK_ANSI_C, @"c" );
				check( pasteboardText() == "/Äpplications/foreign",
					   "Cmd+V did not paste a foreign copy" );

				// Ctrl+Cmd chords (the emoji picker's, the full
				// screen's) released Cmd first: imgui swaps Cmd and
				// Ctrl internally, and a Cmd flag left down made the
				// field drop every typed character.
				flagsChanged( kVK_Command, leftCommand );
				flagsChanged( kVK_RightControl, leftCommand | rightControl );
				flagsChanged( kVK_Command, rightControl );
				flagsChanged( kVK_RightControl, 0 );
				// Typed straight away — a Cmd tap would clear a stuck
				// flag — over the selection the read-back above left.
				typeText( "q" );
				tapCommandChord( kVK_ANSI_A, @"a" );
				tapCommandChord( kVK_ANSI_C, @"c" );
				check( pasteboardText() == "q",
					   "typing after a Ctrl+Cmd chord was dropped" );

				// Forward Delete deletes in the field and never reaches
				// the host's Delete item: with the caret between a and b
				// (Left, a function key as well), only b goes.
				const auto tapFunctionKey = [ & ]( unsigned short nKeyCode,
												  unichar character ) {
					NSString* const sCharacter =
						[NSString stringWithFormat: @"%C", character];
					keyDown( keyEvent( NSEventTypeKeyDown, nKeyCode,
									   NSEventModifierFlagFunction,
									   sCharacter ) );
					settle();
					keyUp( keyEvent( NSEventTypeKeyUp, nKeyCode,
									 NSEventModifierFlagFunction,
									 sCharacter ) );
					settle();
				};
				tapCommandChord( kVK_ANSI_A, @"a" );
				typeText( "ab" );
				tapFunctionKey( kVK_LeftArrow, NSLeftArrowFunctionKey );
				tapFunctionKey( kVK_ForwardDelete, NSDeleteFunctionKey );
				tapCommandChord( kVK_ANSI_A, @"a" );
				tapCommandChord( kVK_ANSI_C, @"c" );
				check( pasteboardText() == "a",
					   "Forward Delete did not delete in the field" );

				check( pHost.nEditActions == 0,
					   "the host's Edit menu took a key meant for the "
					   "focused field" );

				// Outside the field's shortcuts the host keeps its key
				// equivalents.
				flagsChanged( kVK_Command, leftCommand );
				keyDown( keyEvent( NSEventTypeKeyDown, kVK_ANSI_S,
								   leftCommand, @"s" ) );
				settle();
				keyUp( keyEvent( NSEventTypeKeyUp, kVK_ANSI_S,
								 leftCommand, @"s" ) );
				flagsChanged( kVK_Command, 0 );
				check( pHost.nSaveActions == 1,
					   "the focused field took the host's Cmd+S" );
			}

			[NSApp setMainMenu: pPreviousMenu];
			[NSApp setDelegate: pPreviousDelegate];
			[pPasteboard clearContents];
			if ( pSavedItems.count > 0 ) {
				[pPasteboard writeObjects: pSavedItems];
			}
		}
	}
	[pParent close];
#else
	Display* pDisplay = XOpenDisplay( nullptr );
	if ( pDisplay == nullptr ) {
		std::printf( "PLUGIN UI SMOKE: SKIP — no DISPLAY\n" );
		return 0;
	}
	const Window parent = XCreateSimpleWindow(
		pDisplay, DefaultRootWindow( pDisplay ), 0, 0, 300, 200, 0,
		BlackPixel( pDisplay, DefaultScreen( pDisplay ) ),
		WhitePixel( pDisplay, DefaultScreen( pDisplay ) ) );
	XMapWindow( pDisplay, parent );
	XFlush( pDisplay );
	{
		H2Core::PluginUiWindow window(
			reinterpret_cast<std::uintptr_t>( parent ), 200, 150 );
		check( window.isValid(), "window invalid (TU2.1)" );
		const std::uintptr_t nChild = window.nativeHandle();
		check( nChild != 0, "null native handle (TU2.1)" );
		if ( nChild != 0 ) {
			// The child must be mapped and a direct child of the parent.
			XWindowAttributes attr = {};
			XGetWindowAttributes( pDisplay, static_cast<Window>( nChild ),
								  &attr );
			check( attr.map_state == IsViewable, "child not mapped (TU2.1)" );
			Window root = None;
			Window parentOfChild = None;
			Window* pChildren = nullptr;
			unsigned nChildren = 0;
			XQueryTree( pDisplay, static_cast<Window>( nChild ), &root,
						&parentOfChild, &pChildren, &nChildren );
			check( parentOfChild == parent,
				   "child not parented on the host parent (TU2.1)" );
			if ( pChildren != nullptr ) {
				XFree( pChildren );
			}
		}
		for ( int i = 0; i < 5; ++i ) {
			window.idle();
		}
		// Input translation (UI-4): synthetic events through the real
		// pump — the translated mouse state must track them. Real-host
		// pointer/keyboard routing stays with the manual spike gate
		// (TU2.4/TU6.2).
		if ( nChild != 0 ) {
			const Window child = static_cast<Window>( nChild );
			auto sendEvent = [ pDisplay, child ]( XEvent& ev ) {
				XSendEvent( pDisplay, child, False, 0, &ev );
				// The smoke's connection did not create the child, so the
				// event lands on the backend's connection; sync so it is
				// queued there before idle() pumps.
				XSync( pDisplay, False );
			};
			XEvent ev = {};
			ev.xmotion.type = MotionNotify;
			ev.xmotion.window = child;
			ev.xmotion.x = 30;
			ev.xmotion.y = 40;
			sendEvent( ev );
			window.idle();
			float fX = 0.0f;
			float fY = 0.0f;
			int nButtons = 0;
			window.mouseState( fX, fY, nButtons );
			check( fX == 30.0f && fY == 40.0f && nButtons == 0,
				   "motion not translated (UI-4)" );
			ev = {};
			ev.xbutton.type = ButtonPress;
			ev.xbutton.window = child;
			ev.xbutton.x = 30;
			ev.xbutton.y = 40;
			ev.xbutton.button = 1;
			sendEvent( ev );
			ev = {};
			ev.xkey.type = KeyPress;
			ev.xkey.window = child;
			ev.xkey.keycode = XKeysymToKeycode( pDisplay, XK_a );
			sendEvent( ev );
			window.idle();
			window.mouseState( fX, fY, nButtons );
			check( fX == 30.0f && fY == 40.0f && ( nButtons & 1 ) != 0,
				   "button/key press not translated (UI-4)" );
			ev = {};
			ev.xbutton.type = ButtonRelease;
			ev.xbutton.window = child;
			ev.xbutton.x = 30;
			ev.xbutton.y = 40;
			ev.xbutton.button = 1;
			sendEvent( ev );
			ev = {};
			ev.xkey.type = KeyRelease;
			ev.xkey.window = child;
			ev.xkey.keycode = XKeysymToKeycode( pDisplay, XK_a );
			sendEvent( ev );
			ev = {};
			ev.xcrossing.type = LeaveNotify;
			ev.xcrossing.window = child;
			ev.xcrossing.x = 30;
			ev.xcrossing.y = 40;
			ev.xcrossing.mode = NotifyNormal;
			ev.xcrossing.detail = NotifyAncestor;
			sendEvent( ev );
			window.idle();
			window.mouseState( fX, fY, nButtons );
			check( fX < 0.0f && fY < 0.0f && nButtons == 0,
				   "release/leave not translated (UI-4)" );

			// The trickle queue vs. the on-demand gate: a quick tap's
			// press+release land in one pump batch, and imgui's event
			// trickling (io.ConfigInputTrickleEventQueue, default on)
			// processes the press while deferring the release to a
			// later frame. That frame must actually happen — the gate's
			// frames are request-driven, and the release's arrival
			// already spent its request on the frame that ate the
			// press. A stranded release leaves the key stuck down in
			// io.KeysData, and its auto-repeat (io.KeyRepeatDelay) runs
			// away inside an active InputText — the caret drifts on its
			// own and every later edit lands at the moving position.
			ev = {};
			ev.xkey.type = KeyPress;
			ev.xkey.window = child;
			ev.xkey.keycode = XKeysymToKeycode( pDisplay, XK_Left );
			sendEvent( ev );
			ev.xkey.type = KeyRelease;
			sendEvent( ev );
			// Idles past the gate's interval: whatever frames the
			// pending state deserves get every chance to render.
			for ( int i = 0; i < 6; ++i ) {
				std::this_thread::sleep_for(
					std::chrono::milliseconds( 35 ) );
				window.idle();
			}
			bool bAnyKeyDown = false;
			ImGuiIO& io = ImGui::GetIO();
			for ( ImGuiKey key = ImGuiKey_NamedKey_BEGIN;
				  key < ImGuiKey_NamedKey_END;
				  key = static_cast<ImGuiKey>( key + 1 ) ) {
				if ( io.KeysData[ key - ImGuiKey_NamedKey_BEGIN ].Down ) {
					bAnyKeyDown = true;
					break;
				}
			}
			check( ! bAnyKeyDown,
				   "quick key tap leaves the key stuck down (trickle "
				   "release stranded by the on-demand gate)" );
		}
		// The clipboard (the editor line's copy/paste): the backend's
		// ICCCM CLIPBOARD machinery, driven through imgui's own
		// handler entry points — the same calls a Ctrl+C/Ctrl+V in
		// the editor line routes to after imgui's legacy-field
		// remap. The smoke's own connection plays the foreign client
		// both ways: as the requestor reading our copy, and — for
		// the paste — as a helper-thread owner, since the main
		// thread is blocked inside imgui's synchronous paste call
		// and cannot serve the request itself.
		if ( nChild != 0 ) {
			const Window child = static_cast<Window>( nChild );
			ImGuiIO& io = ImGui::GetIO();
			check( io.SetClipboardTextFn != nullptr
					   && io.GetClipboardTextFn != nullptr,
				   "clipboard handlers not installed" );

			const Atom clipboardAtom =
				XInternAtom( pDisplay, "CLIPBOARD", False );
			const Atom utf8Atom =
				XInternAtom( pDisplay, "UTF8_STRING", False );
			const Atom targetsAtom =
				XInternAtom( pDisplay, "TARGETS", False );
			const Atom propertyAtom =
				XInternAtom( pDisplay, "SMOKE_SELECTION", False );

			// Copy: imgui's call → the backend takes the ownership.
			io.SetClipboardTextFn( io.ClipboardUserData,
								   "/tmp/hydrogen-editor" );
			// The backend's XSetSelectionOwner sits in its output
			// buffer until its next round-trip — idle pumps (and
			// flushes) before the ownership is checked from here.
			window.idle();
			XSync( pDisplay, False );
			check( XGetSelectionOwner( pDisplay, clipboardAtom ) == child,
				   "copy did not take the CLIPBOARD ownership" );

			// Self-paste: we still own — the fast path answers the
			// last copy without a round-trip.
			check( std::strcmp( io.GetClipboardTextFn( io.ClipboardUserData ),
								"/tmp/hydrogen-editor" ) == 0,
				   "self-paste did not answer the owned text" );

			// The foreign requestor: an unmapped window on the
			// smoke's own connection. The backend serves from
			// idle()'s pump, so idle between request and read.
			const Window requestor = XCreateSimpleWindow(
				pDisplay, DefaultRootWindow( pDisplay ), 0, 0, 10, 10,
				0, BlackPixel( pDisplay, DefaultScreen( pDisplay ) ),
				WhitePixel( pDisplay, DefaultScreen( pDisplay ) ) );
			const auto requestSelection = [ & ]( Atom target ) {
				// Drop any stale notify an earlier timed-out request
				// left behind — each reply is matched to its request.
				XEvent ev = {};
				while ( XCheckTypedWindowEvent( pDisplay, requestor,
												SelectionNotify, &ev ) ) {
				}
				XConvertSelection( pDisplay, clipboardAtom, target,
								   propertyAtom, requestor, CurrentTime );
				XSync( pDisplay, False );
				// The backend serves from its pump, and the reply
				// sits in its output buffer until the NEXT pump's
				// flush — keep idling inside the poll so the flush
				// cannot strand the reply past this window.
				for ( int i = 0; i < 50; ++i ) {
					window.idle();
					if ( XCheckTypedWindowEvent( pDisplay, requestor,
												 SelectionNotify, &ev ) ) {
						break;
					}
					std::this_thread::sleep_for(
						std::chrono::milliseconds( 2 ) );
				}
				return ev;
			};
			// A real notify carries the selection and the target we
			// asked for; a timed-out poll leaves them zeroed — a
			// refusal must not pass vacuously as a missing reply.
			const auto notifyArrived = []( const XEvent& ev ) {
				return ev.xselection.selection != None
					&& ev.xselection.target != None;
			};
			const auto readProperty = [ & ]( Atom type, int nFormat,
											 std::string& sOut ) {
				Atom actualType = None;
				int actualFormat = 0;
				unsigned long nItems = 0;
				unsigned long nBytesAfter = 0;
				unsigned char* data = nullptr;
				if ( XGetWindowProperty( pDisplay, requestor, propertyAtom,
										 0, 1024, False, type, &actualType,
										 &actualFormat, &nItems,
										 &nBytesAfter, &data )
						 == Success
					 && data != nullptr && actualType == type
					 && actualFormat == nFormat ) {
					// Xlib quirk: format-32 data comes back as an
					// array of long (8 bytes each on LP64), not
					// 32-bit units — nItems counts the items.
					const size_t nItemBytes = nFormat == 32
						? sizeof( long )
						: static_cast<size_t>( nFormat / 8 );
					sOut.assign(
						reinterpret_cast<const char*>( data ),
						static_cast<size_t>( nItems ) * nItemBytes );
				}
				if ( data != nullptr ) {
					XFree( data );
				}
				XDeleteProperty( pDisplay, requestor, propertyAtom );
			};

			// TARGETS negotiation: the backend must offer
			// UTF8_STRING (what pasting clients ask for).
			{
				const XEvent ev = requestSelection( targetsAtom );
				std::string sTargets;
				if ( notifyArrived( ev )
					 && ev.xselection.property == propertyAtom ) {
					readProperty( XA_ATOM, 32, sTargets );
				}
				const Atom* pTargets =
					reinterpret_cast<const Atom*>( sTargets.data() );
				const size_t nTargets = sTargets.size() / sizeof( Atom );
				bool bUtf8Offered = false;
				for ( size_t i = 0; i < nTargets; ++i ) {
					if ( pTargets[ i ] == utf8Atom ) {
						bUtf8Offered = true;
						break;
					}
				}
				check( bUtf8Offered,
					   "TARGETS negotiation did not offer UTF8_STRING" );
			}

			// The UTF8_STRING read: the actual paste path.
			{
				const XEvent ev = requestSelection( utf8Atom );
				std::string sServed;
				if ( notifyArrived( ev )
					 && ev.xselection.property == propertyAtom ) {
					readProperty( utf8Atom, 8, sServed );
				}
				check( sServed == "/tmp/hydrogen-editor",
					   "the served UTF8_STRING content is wrong" );
			}

			// XA_STRING serves the pure-ASCII copy verbatim (the
			// Latin-1-compatible subset needs no conversion).
			{
				const XEvent ev = requestSelection( XA_STRING );
				std::string sServed;
				if ( notifyArrived( ev )
					 && ev.xselection.property == propertyAtom ) {
					readProperty( XA_STRING, 8, sServed );
				}
				check( sServed == "/tmp/hydrogen-editor",
					   "the served XA_STRING content is wrong" );
			}

			// A non-ASCII copy must refuse XA_STRING (Latin-1 would
			// mojibake) — the refusal answers property None — while
			// UTF8_STRING still serves it.
			io.SetClipboardTextFn( io.ClipboardUserData,
								   "/tmp/hydrogen-Äditor" );
			XSync( pDisplay, False );
			{
				const XEvent ev = requestSelection( XA_STRING );
				check( notifyArrived( ev )
						   && ev.xselection.property == None,
					   "XA_STRING was served for non-ASCII text" );
			}
			{
				const XEvent ev = requestSelection( utf8Atom );
				std::string sServed;
				if ( notifyArrived( ev )
					 && ev.xselection.property == propertyAtom ) {
					readProperty( utf8Atom, 8, sServed );
				}
				check( sServed == "/tmp/hydrogen-Äditor",
					   "UTF8_STRING was refused for non-ASCII text" );
			}

			// Paste from a foreign owner: a helper thread owns the
			// CLIPBOARD on its own connection (separate Display —
			// no shared Xlib state, no XInitThreads) and serves the
			// backend's request — the main thread is blocked inside
			// imgui's synchronous paste call and cannot serve it
			// itself. Taking the foreign ownership also displaces
			// ours (the SelectionClear path). The thread's answer
			// modes cover every reply the backend's reader handles:
			// UTF-8, Latin-1 (expanded to UTF-8), and INCR
			// (declined — the paste answers empty).
			struct ForeignOwnerState {
				std::atomic<bool> bOwnershipTaken{ false };
				std::atomic<bool> bStop{ false };
				std::atomic<bool> bServed{ false };
				std::atomic<bool> bAnswerLatin1{ false };
				std::atomic<bool> bAnswerIncr{ false };
				bool bDisplayOk = false;
			} foreign;
			std::thread ownerThread( [ &foreign ]() {
				Display* pOwnerDisplay = XOpenDisplay( nullptr );
				if ( pOwnerDisplay == nullptr ) {
					// Do not hang the main thread on a display the
					// thread could not open.
					foreign.bOwnershipTaken = true;
					return;
				}
				const Window ownerWindow = XCreateSimpleWindow(
					pOwnerDisplay, DefaultRootWindow( pOwnerDisplay ),
					0, 0, 10, 10, 0,
					BlackPixel( pOwnerDisplay,
								DefaultScreen( pOwnerDisplay ) ),
					WhitePixel( pOwnerDisplay,
							   DefaultScreen( pOwnerDisplay ) ) );
				const Atom ownerClipboard =
					XInternAtom( pOwnerDisplay, "CLIPBOARD", False );
				const Atom ownerUtf8 =
					XInternAtom( pOwnerDisplay, "UTF8_STRING", False );
				const Atom ownerIncr =
					XInternAtom( pOwnerDisplay, "INCR", False );
				XSetSelectionOwner( pOwnerDisplay, ownerClipboard,
									ownerWindow, CurrentTime );
				XSync( pOwnerDisplay, False );
				foreign.bDisplayOk = true;
				foreign.bOwnershipTaken = true;
				while ( ! foreign.bStop.load() ) {
					XEvent ev = {};
					while ( XCheckTypedEvent( pOwnerDisplay,
											  SelectionRequest, &ev ) ) {
						const XSelectionRequestEvent& req =
							ev.xselectionrequest;
						XEvent response = {};
						response.xselection.type = SelectionNotify;
						response.xselection.display = req.display;
						response.xselection.requestor = req.requestor;
						response.xselection.selection = req.selection;
						response.xselection.target = req.target;
						response.xselection.time = req.time;
						response.xselection.property =
							req.target == ownerUtf8 ? req.property : None;
						if ( req.target == ownerUtf8 ) {
							if ( foreign.bAnswerIncr.load() ) {
								// An incremental-transfer offer the
								// backend must decline.
								const unsigned long nSizeHint = 1 << 20;
								XChangeProperty(
									pOwnerDisplay, req.requestor,
									req.property, ownerIncr, 32,
									PropModeReplace,
									reinterpret_cast<
										const unsigned char*>( &nSizeHint ),
									1 );
							}
							else if ( foreign.bAnswerLatin1.load() ) {
								// Latin-1 bytes under the requested
								// target's name — the backend expands
								// to UTF-8.
								std::string sLatin1 = "/tmp/hydrogen-";
								sLatin1 += '\xC4';  // Latin-1 Ä
								sLatin1 += "ditor";
								XChangeProperty(
									pOwnerDisplay, req.requestor,
									req.property, XA_STRING, 8,
									PropModeReplace,
									reinterpret_cast<
										const unsigned char*>(
										sLatin1.c_str() ),
									static_cast<int>( sLatin1.size() ) );
							}
							else {
								const std::string sText =
									"/tmp/from-foreign-owner";
								XChangeProperty(
									pOwnerDisplay, req.requestor,
									req.property, ownerUtf8, 8,
									PropModeReplace,
									reinterpret_cast<
										const unsigned char*>(
										sText.c_str() ),
									static_cast<int>( sText.size() ) );
							}
						}
						XSendEvent( pOwnerDisplay, req.requestor, False,
									NoEventMask, &response );
						foreign.bServed = true;
					}
					std::this_thread::sleep_for(
						std::chrono::milliseconds( 2 ) );
				}
				XDestroyWindow( pOwnerDisplay, ownerWindow );
				XCloseDisplay( pOwnerDisplay );
			} );
			for ( int i = 0; i < 100
				  && ! foreign.bOwnershipTaken.load(); ++i ) {
				std::this_thread::sleep_for(
					std::chrono::milliseconds( 5 ) );
			}
			if ( foreign.bDisplayOk ) {
				check( std::strcmp(
						   io.GetClipboardTextFn( io.ClipboardUserData ),
						   "/tmp/from-foreign-owner" ) == 0,
					   "paste did not read the foreign owner's text" );
				foreign.bAnswerLatin1 = true;
				check( std::strcmp(
						   io.GetClipboardTextFn( io.ClipboardUserData ),
						   "/tmp/hydrogen-Äditor" ) == 0,
					   "paste did not expand the Latin-1 reply to UTF-8" );
				foreign.bAnswerLatin1 = false;
				foreign.bAnswerIncr = true;
				check( io.GetClipboardTextFn( io.ClipboardUserData )[ 0 ]
						   == '\0',
					   "paste did not decline the INCR offer" );
				foreign.bStop = true;
				ownerThread.join();
				check( foreign.bServed.load(),
					   "the foreign owner was never asked to serve" );
			} else {
				foreign.bStop = true;
				ownerThread.join();
			}

			// The owner is gone (its connection closed): the paste
			// must answer empty, not hang.
			check( io.GetClipboardTextFn( io.ClipboardUserData )[ 0 ]
					   == '\0',
				   "paste without an owner did not answer empty" );

			XDestroyWindow( pDisplay, requestor );
		}
		// getSize/setSize (UI-5, TU5.3): the host sizes the embedded child
		// (CLAP guiSetSize); the tracked size must follow — the immediate
		// bookkeeping plus the ConfigureNotify the resize produces.
		int nWidth = 0;
		int nHeight = 0;
		window.getSize( nWidth, nHeight );
		check( nWidth == 200 && nHeight == 150,
			   "getSize() != initial size (TU5.3)" );
		window.setSize( 400, 300 );
		window.idle(); // pumps the ConfigureNotify the resize produced
		window.getSize( nWidth, nHeight );
		check( nWidth == 400 && nHeight == 300,
			   "getSize() != setSize() (TU5.3)" );
		// Frame governance (ADR 0035's amendment): idle() renders only owed
		// frames — requests (input/resize/visibility, or an explicit
		// requestFrame()) coalesced onto the 30 Hz ceiling. The settle
		// sequence first guarantees a fresh rendered frame, so the rapid
		// idles below sit inside the gate's interval whatever the resize
		// above left pending.
		const Window child = static_cast<Window>( nChild );
		auto sendVisibility = [ pDisplay, child ]( int state ) {
			if ( child == None ) {
				return;
			}
			XEvent ev = {};
			ev.xvisibility.type = VisibilityNotify;
			ev.xvisibility.window = child;
			ev.xvisibility.state = state;
			XSendEvent( pDisplay, child, False, 0, &ev );
			// The smoke's connection did not create the child, so the
			// event lands on the backend's connection; sync so it is
			// queued there before idle() pumps.
			XSync( pDisplay, False );
		};
		// A real desktop may deliver a fully-obscured VisibilityNotify at
		// map time (the child maps under whatever covers it) — force the
		// unobscured state so the assertions below are deterministic on a
		// developer box too (CI's Xvfb never obscures).
		sendVisibility( VisibilityUnobscured );
		std::this_thread::sleep_for( std::chrono::milliseconds( 40 ) );
		window.requestFrame();
		window.idle();
		const unsigned nFramesRendered = window.renderedFrameCount();
		for ( int i = 0; i < 10; ++i ) {
			window.idle();
		}
		check( window.renderedFrameCount() == nFramesRendered,
			   "unrequested idles rendered frames (frame gate)" );
		std::this_thread::sleep_for( std::chrono::milliseconds( 40 ) );
		window.requestFrame();
		window.idle();
		check( window.renderedFrameCount() == nFramesRendered + 1,
			   "requested frame not rendered after the interval (frame gate)" );
		window.idle();
		check( window.renderedFrameCount() == nFramesRendered + 1,
			   "unrequested idle after a render rendered a frame (frame gate)" );
		// Presentability gating: an obscured window renders nothing, and
		// its reveal owes exactly one frame — the backend's event latch
		// and the window's reveal transition both request (macOS has no
		// event to latch with; on X11 either path serves the frame).
		sendVisibility( VisibilityFullyObscured );
		window.idle();
		check( window.renderedFrameCount() == nFramesRendered + 1,
			   "obscured idle rendered a frame (frame gate)" );
		std::this_thread::sleep_for( std::chrono::milliseconds( 40 ) );
		sendVisibility( VisibilityUnobscured );
		window.idle();
		check( window.renderedFrameCount() == nFramesRendered + 2,
			   "reveal did not render a frame (frame gate)" );
		window.idle();
		check( window.renderedFrameCount() == nFramesRendered + 2,
			   "unrequested idle after a reveal rendered a frame (frame gate)" );
		// Context discipline: a rendered frame leaves the per-instance GL
		// context current on the host's thread — no per-frame
		// make-current/uncurrent churn (the multi-instance host-thread
		// contract, ADR 0035).
		check( glXGetCurrentContext() != nullptr,
			   "GL context not current after a rendered frame" );
	}
	// The real views (UI-4): a plugin-backed window must construct the
	// three views and render frames without crashing — the renderers'
	// coverage (TU1.3: no logic, so the smoke is their test). On X11 it
	// also carries the live-data governance checks (round 7): the
	// publish cycle feeds the models through the window's
	// engine-event-sink adapter, and the idle poll turns engine data
	// changes into frame requests.
	{
		H2Core::HydrogenPlugin plugin( 44100, 512, 2 );
		plugin.activate( 44100, 512 );
		H2Core::PluginUiWindow viewWindow(
			reinterpret_cast<std::uintptr_t>( parent ), 200, 150,
			&plugin );
		check( viewWindow.isValid(), "plugin-backed window invalid (UI-4)" );
		for ( int i = 0; i < 5; ++i ) {
			viewWindow.idle();
		}

		// Live data (round 7): the same governance contract as
		// input/resize/visibility above, but driven by the engine
		// alone. The engine's selected pattern is the change driver —
		// a locked core setter (bNeedsLock) that renames the info
		// snapshot's "Pattern N" in the next publish cycle.
		const Window viewChild =
			static_cast<Window>( viewWindow.nativeHandle() );
		auto sendViewVisibility = [ pDisplay, viewChild ]( int state ) {
			if ( viewChild == None ) {
				return;
			}
			XEvent ev = {};
			ev.xvisibility.type = VisibilityNotify;
			ev.xvisibility.window = viewChild;
			ev.xvisibility.state = state;
			XSendEvent( pDisplay, viewChild, False, 0, &ev );
			XSync( pDisplay, False );
		};
		// Deterministic on a developer box too (see above).
		sendViewVisibility( VisibilityUnobscured );
		auto pHydrogen = plugin.getHydrogen();
		check( pHydrogen != nullptr, "plugin-backed window without engine" );

		// Settle: the first info snapshot (one publish cycle after the
		// adapter registered, at the latest) is itself a change — let
		// it arrive and render before counting.
		std::this_thread::sleep_for( std::chrono::milliseconds( 120 ) );
		viewWindow.requestFrame();
		viewWindow.idle();
		const unsigned nDataFrames = viewWindow.renderedFrameCount();
		viewWindow.idle();
		check( viewWindow.renderedFrameCount() == nDataFrames,
			   "unrequested idle rendered a frame (live data)" );

		// An engine data change requests exactly one frame.
		pHydrogen->setSelectedPatternNumber( 1 );
		std::this_thread::sleep_for( std::chrono::milliseconds( 120 ) );
		viewWindow.idle();
		check( viewWindow.renderedFrameCount() == nDataFrames + 1,
			   "engine data change did not render a frame (live data)" );
		viewWindow.idle();
		check( viewWindow.renderedFrameCount() == nDataFrames + 1,
			   "unchanged engine data rendered a frame (live data)" );

		// A change while obscured renders nothing until the reveal —
		// the poll consumes the diff while hidden, the pending request
		// survives, and the reveal owes exactly one frame.
		sendViewVisibility( VisibilityFullyObscured );
		viewWindow.idle();
		check( viewWindow.renderedFrameCount() == nDataFrames + 1,
			   "obscured idle rendered a frame (live data)" );
		pHydrogen->setSelectedPatternNumber( 2 );
		std::this_thread::sleep_for( std::chrono::milliseconds( 120 ) );
		viewWindow.idle();
		check( viewWindow.renderedFrameCount() == nDataFrames + 1,
			   "obscured data change rendered a frame (live data)" );
		std::this_thread::sleep_for( std::chrono::milliseconds( 40 ) );
		sendViewVisibility( VisibilityUnobscured );
		viewWindow.idle();
		check( viewWindow.renderedFrameCount() == nDataFrames + 2,
			   "reveal after a data change did not render one frame (live data)" );
		viewWindow.idle();
		check( viewWindow.renderedFrameCount() == nDataFrames + 2,
			   "unrequested idle after a reveal rendered a frame (live data)" );

		// Tab switching (the REAPER crash class): a tab branch that
		// forgets its EndTabItem leaves imgui's ID stack non-empty and
		// the debug assert aborts the HOST process. No gate sees this
		// unless a frame is rendered with the tab selected — so click
		// through every tab of the window's tab bar; the survival of
		// these frames IS the check.
		//
		// The click points are measured, not hardcoded: a probe frame
		// in the window's own imgui context (same style, font, and
		// display size) replicates the window's tab structure and
		// reads the tab rects off the items — the points track any
		// scale factor, font, or translation. The probe runs twice: on
		// a tab bar's first frame imgui reports empty rects for
		// appearing tabs, so the second frame carries the layout.
		const auto pCommonStrings = plugin.commonStrings();
		const QByteArray sTabGeneral =
			pCommonStrings->getTabGeneralDialog().toUtf8();
		const QByteArray sTabMapping = pCommonStrings->getMappingTab().toUtf8();
		const QByteArray sTabMixer = pCommonStrings->getMixerTab().toUtf8();
		const auto itemCenter = [] {
			const ImVec2 mn = ImGui::GetItemRectMin();
			const ImVec2 mx = ImGui::GetItemRectMax();
			return ImVec2( ( mn.x + mx.x ) * 0.5f, ( mn.y + mx.y ) * 0.5f );
		};
		ImVec2 tabCenters[ 3 ] = {}; // general, mapping, mixer
		for ( int nProbeFrame = 0; nProbeFrame < 2; ++nProbeFrame ) {
			ImGui::NewFrame();
			ImGui::SetNextWindowPos( ImVec2( 0.0f, 0.0f ) );
			ImGui::SetNextWindowSize( ImGui::GetIO().DisplaySize );
			ImGui::Begin( "##tabProbe", nullptr,
						  ImGuiWindowFlags_NoTitleBar |
							  ImGuiWindowFlags_NoResize |
							  ImGuiWindowFlags_NoMove |
							  ImGuiWindowFlags_NoCollapse |
							  ImGuiWindowFlags_NoSavedSettings |
							  // The probe window outlives its frames in
							  // imgui's window list; without this it
							  // would shadow the real window in the
							  // mouse hit-test of the next frame and
							  // swallow the first tab click's hover
							  // lead-in.
							  ImGuiWindowFlags_NoMouseInputs );
			if ( ImGui::BeginTabBar( "##tabs" ) ) {
				const bool bGeneral =
					ImGui::BeginTabItem( sTabGeneral.constData() );
				tabCenters[ 0 ] = itemCenter();
				if ( bGeneral ) {
					ImGui::EndTabItem();
				}
				const bool bMapping =
					ImGui::BeginTabItem( sTabMapping.constData() );
				tabCenters[ 1 ] = itemCenter();
				if ( bMapping ) {
					ImGui::EndTabItem();
				}
				const bool bMixer =
					ImGui::BeginTabItem( sTabMixer.constData() );
				tabCenters[ 2 ] = itemCenter();
				if ( bMixer ) {
					ImGui::EndTabItem();
				}
				ImGui::EndTabBar();
			}
			ImGui::End();
			ImGui::EndFrame();
		}
		const ImVec2 probeDisplaySize = ImGui::GetIO().DisplaySize;
		for ( const auto& center : tabCenters ) {
			check( center.x > 0.0f && center.x < probeDisplaySize.x &&
					   center.y > 0.0f && center.y < probeDisplaySize.y,
				   "tab probe measured a degenerate rect (tab switch)" );
		}
		// The probe's frames are the only ones where the real window is
		// not submitted, and imgui's mouse hit-test only considers
		// windows of the previous frame — one plain frame restores the
		// real window's hoverability before the first click's lead-in.
		std::this_thread::sleep_for( std::chrono::milliseconds( 40 ) );
		viewWindow.requestFrame();
		viewWindow.idle();
		auto sendViewButton = [ pDisplay, viewChild ]( int type, int x, int y ) {
			if ( viewChild == None ) {
				return;
			}
			XEvent ev = {};
			ev.xbutton.type = type;
			ev.xbutton.window = viewChild;
			ev.xbutton.x = x;
			ev.xbutton.y = y;
			ev.xbutton.button = 1;
			// The smoke's connection did not create the child, so the
			// event lands on the backend's connection; sync so it is
			// queued there before idle() pumps.
			XSendEvent( pDisplay, viewChild, False, 0, &ev );
			XSync( pDisplay, False );
		};
		auto clickViewTab = [ & ]( const ImVec2& center ) {
			const int x = static_cast<int>( center.x );
			const int y = static_cast<int>( center.y );
			// Tab items carry ImGuiButtonFlags_AllowOverlap, and imgui
			// defers the hover of such items for one frame after the
			// mouse arrives (ItemHoverable requires the item to have
			// been the hovered id of the previous frame). The motion
			// therefore needs its own rendered frame before the press
			// lands, or the tab is not hoverable yet and the click is
			// ignored. The backend only tracks the position from
			// motion events, and a click is only processed by a
			// rendered frame — the sleep + request pair guarantees one
			// past the 30 Hz gate, for the hover lead-in, the press,
			// and the release each.
			XEvent ev = {};
			ev.xmotion.type = MotionNotify;
			ev.xmotion.window = viewChild;
			ev.xmotion.x = x;
			ev.xmotion.y = y;
			XSendEvent( pDisplay, viewChild, False, 0, &ev );
			XSync( pDisplay, False );
			std::this_thread::sleep_for( std::chrono::milliseconds( 40 ) );
			viewWindow.requestFrame();
			viewWindow.idle();
			sendViewButton( ButtonPress, x, y );
			std::this_thread::sleep_for( std::chrono::milliseconds( 40 ) );
			viewWindow.requestFrame();
			viewWindow.idle();
			sendViewButton( ButtonRelease, x, y );
			std::this_thread::sleep_for( std::chrono::milliseconds( 40 ) );
			viewWindow.requestFrame();
			viewWindow.idle();
		};
		const unsigned nTabFrames = viewWindow.renderedFrameCount();
		// The window tabs: the Mapping and Mixer renderers have never
		// been drawn by a gate before this; then back to General.
		clickViewTab( tabCenters[ 1 ] );
		clickViewTab( tabCenters[ 2 ] );
		clickViewTab( tabCenters[ 0 ] );
		check( viewWindow.renderedFrameCount() > nTabFrames,
			   "tab clicks did not render frames (tab switch)" );

		// The editor line's keyboard shortcuts (Ctrl+A/C/X/V) through
		// the REAL path: synthetic X key events, the backend's
		// translation, imgui's InputText handling, and the clipboard
		// observed from the outside. The mod flags are separate key
		// data in imgui (its own backends send them alongside the L/R
		// keys; they are not derived from them) — this probe would
		// have caught a gap that broke every Ctrl chord, copy
		// included.
		viewWindow.setSize( 640, 400 );
		viewWindow.idle();  // pumps the resize's ConfigureNotify
		std::this_thread::sleep_for( std::chrono::milliseconds( 40 ) );
		viewWindow.requestFrame();
		viewWindow.idle();  // a rendered frame at the new size records
							// the landing view's layout
		float fInputX = 0.0f;
		float fInputY = 0.0f;
		float fInputW = 0.0f;
		float fInputH = 0.0f;
		check( viewWindow.editorInputRect( fInputX, fInputY, fInputW,
										   fInputH ),
			   "editor input rect not recorded (keyboard shortcuts)" );
		if ( fInputW > 0.0f && fInputH > 0.0f ) {
			// Focus the field: the click's motion lead-in, press and
			// release each get their own rendered frame (the tab-click
			// pattern above).
			clickViewTab( ImVec2( fInputX + fInputW * 0.5f,
								  fInputY + fInputH * 0.5f ) );
			auto sendViewKey = [ pDisplay, viewChild ]( int type,
													   KeySym keySym ) {
				XEvent ev = {};
				ev.xkey.type = type;
				ev.xkey.window = viewChild;
				ev.xkey.keycode = XKeysymToKeycode( pDisplay, keySym );
				XSendEvent( pDisplay, viewChild, False, 0, &ev );
				XSync( pDisplay, False );
			};
			// A tap's press and release each get their own rendered
			// frame — the sleep clears the gate's interval, and a
			// release stranded unprocessed would auto-repeat into the
			// focused field.
			auto tapKey = [ & ]( KeySym keySym ) {
				sendViewKey( KeyPress, keySym );
				std::this_thread::sleep_for(
					std::chrono::milliseconds( 40 ) );
				viewWindow.idle();
				sendViewKey( KeyRelease, keySym );
				std::this_thread::sleep_for(
					std::chrono::milliseconds( 40 ) );
				viewWindow.idle();
			};
			// The chord's modifier is held across the key's tap; the
			// shortcut fires on the key's press frame.
			auto tapChord = [ & ]( KeySym modSym, KeySym keySym ) {
				sendViewKey( KeyPress, modSym );
				std::this_thread::sleep_for(
					std::chrono::milliseconds( 40 ) );
				viewWindow.idle();
				tapKey( keySym );
				sendViewKey( KeyRelease, modSym );
				std::this_thread::sleep_for(
					std::chrono::milliseconds( 40 ) );
				viewWindow.idle();
			};

			// Select all + type: the field's prefilled default (the
			// resolved editor) is replaced deterministically — a
			// broken select-all would leave it prefixed and every
			// later read below off.
			tapChord( XK_Control_L, XK_a );
			for ( const char c : std::string( "/tmp/hydrogen-editor" ) ) {
				// Printable ASCII: the keysym is the character code.
				tapKey( static_cast<KeySym>( c ) );
			}

			// Copy: the chord must reach imgui's InputText handler and
			// from there the backend's CLIPBOARD machinery.
			tapChord( XK_Control_L, XK_c );
			// The copy's XSetSelectionOwner sits in the backend's
			// output buffer until a pump flushes it.
			viewWindow.idle();
			const Atom clipboardAtom =
				XInternAtom( pDisplay, "CLIPBOARD", False );
			check( XGetSelectionOwner( pDisplay, clipboardAtom )
					   == viewChild,
				   "Ctrl+C did not take the CLIPBOARD ownership" );

			// A foreign requestor reads the copy back — the full
			// ICCCM round-trip, served from the backend's pump.
			const Window requestor = XCreateSimpleWindow(
				pDisplay, DefaultRootWindow( pDisplay ), 0, 0, 10, 10,
				0, BlackPixel( pDisplay, DefaultScreen( pDisplay ) ),
				WhitePixel( pDisplay, DefaultScreen( pDisplay ) ) );
			const Atom utf8Atom =
				XInternAtom( pDisplay, "UTF8_STRING", False );
			const Atom propertyAtom =
				XInternAtom( pDisplay, "SMOKE_SELECTION", False );
			auto readClipboard = [ & ]( std::string& sOut ) {
				// Drop a stale notify an earlier timed-out request
				// left behind.
				XEvent ev = {};
				while ( XCheckTypedWindowEvent( pDisplay, requestor,
												SelectionNotify, &ev ) ) {
				}
				XConvertSelection( pDisplay, clipboardAtom, utf8Atom,
								   propertyAtom, requestor, CurrentTime );
				XSync( pDisplay, False );
				for ( int i = 0; i < 50; ++i ) {
					viewWindow.idle();
					if ( XCheckTypedWindowEvent( pDisplay, requestor,
												 SelectionNotify, &ev ) ) {
						break;
					}
					std::this_thread::sleep_for(
						std::chrono::milliseconds( 2 ) );
				}
				sOut.clear();
				if ( ev.xselection.property != None ) {
					Atom actualType = None;
					int actualFormat = 0;
					unsigned long nItems = 0;
					unsigned long nBytesAfter = 0;
					unsigned char* data = nullptr;
					if ( XGetWindowProperty( pDisplay, requestor,
											 propertyAtom, 0, 1024, False,
											 utf8Atom, &actualType,
											 &actualFormat, &nItems,
											 &nBytesAfter, &data )
							 == Success
						 && data != nullptr ) {
						sOut.assign( reinterpret_cast<const char*>( data ),
									static_cast<size_t>( nItems ) );
					}
					if ( data != nullptr ) {
						XFree( data );
					}
					XDeleteProperty( pDisplay, requestor, propertyAtom );
				}
			};
			std::string sServed;
			readClipboard( sServed );
			check( sServed == "/tmp/hydrogen-editor",
				   "Ctrl+C did not serve the field's text to a foreign "
				   "requestor" );

			// Cut empties the field (the clipboard keeps the text),
			// the typed x is all that remains, and the paste inserts
			// the clipboard's text at the caret — the final select-all
			// + copy reads the field back through the same round-trip,
			// so a cut that only copied or a paste that did nothing
			// each leave a different string.
			tapChord( XK_Control_L, XK_x );
			tapKey( XK_x );
			tapChord( XK_Control_L, XK_v );
			tapChord( XK_Control_L, XK_a );
			tapChord( XK_Control_L, XK_c );
			viewWindow.idle();  // flush the copy's ownership transfer
			readClipboard( sServed );
			check( sServed == "x/tmp/hydrogen-editor",
				   "the cut/paste chords did not edit the field" );
			if ( sServed != "x/tmp/hydrogen-editor" ) {
				std::fprintf( stderr, "PLUGIN UI SMOKE: field reads "
									  "\"%s\"\n",
							  sServed.c_str() );
			}
			XDestroyWindow( pDisplay, requestor );
		}
	}
	// Teardown must leave no child window behind.
	XSync( pDisplay, false );
	{
		Window root = None;
		Window parentOfParent = None;
		Window* pChildren = nullptr;
		unsigned nChildren = 0;
		XQueryTree( pDisplay, parent, &root, &parentOfParent, &pChildren,
					&nChildren );
		check( nChildren == 0,
			   "child window outlived the window object (TU2.1)" );
		if ( pChildren != nullptr ) {
			XFree( pChildren );
		}
	}

	// The fallback top-level window (UI-5, TU5.2): parentless
	// construction — the self-managed window for hosts without
	// ui:parent (showInterface). The WM close button arrives as a
	// WM_DELETE_WINDOW client message (the backend registers the
	// protocol) and must surface as shouldClose() so the host's idle
	// loop learns to tear the UI down.
	unsigned nRootChildrenBefore = 0;
	{
		Window root = None;
		Window parentOfRoot = None;
		Window* pChildren = nullptr;
		XQueryTree( pDisplay, DefaultRootWindow( pDisplay ), &root,
					&parentOfRoot, &pChildren, &nRootChildrenBefore );
		if ( pChildren != nullptr ) {
			XFree( pChildren );
		}
	}
	{
		H2Core::PluginUiWindow topLevel( 0, 200, 150 );
		check( topLevel.isValid(), "top-level window invalid (TU5.2)" );
		const std::uintptr_t nTopLevel = topLevel.nativeHandle();
		check( nTopLevel != 0, "null top-level native handle (TU5.2)" );
		for ( int i = 0; i < 5; ++i ) {
			topLevel.idle();
		}
		check( ! topLevel.shouldClose(),
			   "top-level window close before any close event (TU5.2)" );
		if ( nTopLevel != 0 ) {
			XEvent ev = {};
			ev.xclient.type = ClientMessage;
			ev.xclient.window = static_cast<Window>( nTopLevel );
			ev.xclient.message_type =
				XInternAtom( pDisplay, "WM_PROTOCOLS", False );
			ev.xclient.format = 32;
			ev.xclient.data.l[ 0 ] =
				XInternAtom( pDisplay, "WM_DELETE_WINDOW", False );
			XSendEvent( pDisplay, static_cast<Window>( nTopLevel ), False, 0,
						&ev );
			XSync( pDisplay, False );
			topLevel.idle();
			check( topLevel.shouldClose(),
				   "WM_DELETE_WINDOW not surfaced as shouldClose (TU5.2)" );
		}
	}
	// The top-level window must not outlive its object either. With a
	// window manager the WM owns the frame around our window, so the
	// root's child count only returns to the baseline once the WM
	// processed the destroy — poll briefly instead of asserting a race.
	{
		bool bGone = false;
		for ( int i = 0; i < 50 && ! bGone; ++i ) {
			XSync( pDisplay, false );
			unsigned nChildrenNow = 0;
			Window root = None;
			Window parentOfRoot = None;
			Window* pChildren = nullptr;
			XQueryTree( pDisplay, DefaultRootWindow( pDisplay ), &root,
						&parentOfRoot, &pChildren, &nChildrenNow );
			if ( pChildren != nullptr ) {
				XFree( pChildren );
			}
			bGone = nChildrenNow <= nRootChildrenBefore;
			if ( ! bGone ) {
				std::this_thread::sleep_for(
					std::chrono::milliseconds( 20 ) );
			}
		}
		check( bGone,
			   "top-level window outlived the window object (TU5.2)" );
	}
	XDestroyWindow( pDisplay, parent );
	XCloseDisplay( pDisplay );
#endif

	// Direct view draws (UI-4): the tab bar gates the views inside the
	// window, so the embedded frames above never leave the default tab —
	// the REAPER spike crashed drawing the mixer view, unreachable there.
	// This block draws each view directly in a throwaway ImGui context:
	// no native window, no GL — draw-time asserts fire long before any
	// rendering. Each view gets its own full-size window and a
	// held-button sweep over its whole area: imgui asserts drag sources
	// on ID-less items only under mouse-down + hover, so the sweep
	// reproduces the crash condition wherever the widget sits.
	{
		H2Core::HydrogenPlugin plugin( 44100, 512, 2 );
		plugin.activate( 44100, 512 );
		IMGUI_CHECKVERSION();
		ImGui::CreateContext();
		ImGuiIO& io = ImGui::GetIO();
		io.IniFilename = nullptr;
		io.LogFilename = nullptr;
		io.DisplaySize = ImVec2( 400.0f, 300.0f );
		// No render backend here, so the atlas never builds via a
		// backend NewFrame — build the fonts headless.
		H2Core::PluginUiStyle::buildFontAtlas();
		io.Fonts->Build();
		// The views paint with the default theme's palette, the style
		// applied as the window applies it, so the sweeps cover the
		// themed widgets (panels, the Rotary knob face, scoped pushes).
		const auto pColorTheme = std::make_shared<H2Core::ColorTheme>();
		const auto palette = H2Core::PluginUiPalette::fromTheme( *pColorTheme );
		H2Core::PluginUiStyle::applyMetrics( ImGui::GetStyle() );
		H2Core::PluginUiStyle::applyColors( palette, ImGui::GetStyle() );
		H2Core::PluginUiLandingView landingView( &plugin );
		H2Core::PluginUiMappingView mappingView( &plugin );
		H2Core::PluginUiMixerView mixerView( &plugin );
		const auto runFrame = [ &io ]( auto&& draw ) {
			ImGui::NewFrame();
			ImGui::SetNextWindowPos( ImVec2( 0.0f, 0.0f ) );
			ImGui::SetNextWindowSize( io.DisplaySize );
			ImGui::Begin( "##directViews", nullptr,
						  ImGuiWindowFlags_NoTitleBar |
							  ImGuiWindowFlags_NoResize |
							  ImGuiWindowFlags_NoMove );
			draw();
			ImGui::End();
			ImGui::Render();
		};
		const auto sweep = [ &io, &runFrame ]( auto&& draw ) {
			// The y range spans the window height — the strip columns
			// push the bus indicators deeper than the old row layout.
			for ( int nY = 0; nY <= 24; ++nY ) {
				for ( int nX = 0; nX <= 10; ++nX ) {
					io.AddMousePosEvent(
						20.0f + 36.0f * static_cast<float>( nX ),
						15.0f + 12.0f * static_cast<float>( nY ) );
					runFrame( draw );
				}
			}
		};
		// A warm-up frame before the press: a press ahead of the
		// first seen mouse position is "owned by the application"
		// (imgui click ownership) and suppresses hovering for the
		// whole drag. The window must also exist by then, so the
		// warm-up parks the mouse on the landing view's first
		// button — the press activates it and it stays active
		// across the sweeps, the state imgui asserts drag sources
		// under.
		io.AddMousePosEvent( 20.0f, 15.0f );
		runFrame( [ & ]() { landingView.draw( palette ); } );
		// Held, never released: no widget fires (imgui triggers on
		// release), so the sweep only drags — the state it moves belongs
		// to this throwaway plugin instance. A 2D grid: the strip rows
		// are as narrow as the kit is small, so a single x would sail
		// past them, and the y stride stays under the bus indicator
		// row's height so the sweep cannot jump over it.
		io.AddMouseButtonEvent( 0, true );
		sweep( [ & ]() { landingView.draw( palette ); } );
		sweep( [ & ]() { mappingView.draw( palette ); } );
		sweep( [ & ]() { mixerView.draw( palette ); } );
		// Release the sweep's held button: an active id suppresses
		// hovering of other items, and the probes below need plain
		// hovers.
		io.AddMouseButtonEvent( 0, false );
		runFrame( [ & ]() { mixerView.draw( palette ); } );

		// The mixer's strips live in a horizontally scrollable lane
		// (UI-4): imgui only shows a horizontal scrollbar when the
		// window asks for one, so probe the lane window directly. It
		// must exist (the strips moved off the outer window's line),
		// show the scrollbar, and have a scroll range — the GMRockKit's
		// 18 strips overflow the 400px window. ScrollbarX settles one
		// frame after the lane's content exists; the sweep's frames
		// cover that. A child window's name is decorated with its
		// parent's name and an id hash ("##directViews/##strips_…"),
		// so the probe scans the window pool for the lane's name
		// prefix instead of a full-name lookup.
		ImGuiWindow* pLane = nullptr;
		for ( ImGuiWindow* pWindow : ImGui::GetCurrentContext()->Windows ) {
			if ( strncmp( pWindow->Name, "##directViews/##strips_",
						  sizeof( "##directViews/##strips_" ) - 1 ) == 0 ) {
				pLane = pWindow;
				break;
			}
		}
		check( pLane != nullptr, "mixer has no strip lane window (UI-4)" );
		if ( pLane != nullptr ) {
			check( pLane->ScrollbarX,
				   "strip lane without a horizontal scrollbar (UI-4)" );
			check( pLane->ScrollMax.x > 0.0f,
				   "strip lane not horizontally scrollable (UI-4)" );
			// The lane hugs its strips vertically (AutoResizeY): a
			// vertical scroll range would mean the horizontal
			// scrollbar eats the bottom row instead of sitting below
			// it.
			check( pLane->ScrollMax.y == 0.0f,
				   "strip lane's scrollbar covers the strips (UI-4)" );

			// Hovering a strip's (elided) name shows the full
			// instrument name in a tooltip: park the mouse on the
			// first strip's name — the rect the view recorded in
			// the last frame, measured rather than assumed: the
			// lane's window padding (the strip panels' backdrop)
			// offsets the name row from the lane's top-left, so a
			// hardcoded offset from Pos lands on the backdrop, not
			// the text. Check the tooltip window is live THIS
			// frame. Active alone would not do: it survives from
			// earlier frames (the landing view tooltips too), while
			// LastFrameActive pins the frame the tooltip was begun
			// in.
			const auto& hoverLayout = mixerView.layout();
			if ( hoverLayout.bValid ) {
				io.AddMousePosEvent(
					( hoverLayout.nameMin.x + hoverLayout.nameMax.x ) *
						0.5f,
					( hoverLayout.nameMin.y + hoverLayout.nameMax.y ) *
						0.5f );
				runFrame( [ & ]() { mixerView.draw( palette ); } );
				ImGuiWindow* pTooltip =
					ImGui::FindWindowByName( "##Tooltip_00" );
				check( pTooltip != nullptr &&
						   pTooltip->LastFrameActive ==
							   ImGui::GetFrameCount(),
					   "no full-name tooltip on strip name hover (UI-4)" );
			}
		}

		// The strip layout's geometry (round 8): the mute/solo pair
		// shares one line and touches at the strip's center axis,
		// the master mute spans the master column's boundaries, the
		// L/R scale tucks against the pan knob (one widget, not a
		// detached row), and an overflowing name truncates without
		// an ellipsis. The view records its key rects (imgui items
		// are not queryable after the frame); the smoke asserts the
		// relations.
		runFrame( [ & ]() { mixerView.draw( palette ); } );
		const auto& layout = mixerView.layout();
		check( layout.bValid, "mixer layout not recorded (UI-4)" );
		if ( layout.bValid ) {
			const float eps = 0.5f;
			check( layout.muteMin.y == layout.soloMin.y,
				   "mute/solo not on one line (UI-4)" );
			// Borderless imgui buttons fuse into one block when they
			// touch — the pair keeps a visible seam.
			check( layout.soloMin.x - layout.muteMax.x >= 1.0f,
				   "mute/solo buttons fuse (no seam) (UI-4)" );
			const float nStripCenter =
				( layout.stripMin.x + layout.stripMax.x ) * 0.5f;
			check( std::abs( ( layout.muteMax.x + layout.soloMin.x ) *
								 0.5f -
							 nStripCenter ) <= eps,
				   "mute/solo seam not centered on the strip (UI-4)" );
			check( std::abs( ( layout.muteMin.x + layout.soloMax.x ) *
								 0.5f -
							 nStripCenter ) <= eps,
				   "mute/solo pair not centered in the strip (UI-4)" );
			check( std::abs( layout.masterMuteMin.x -
							 layout.masterStripMin.x ) <= eps &&
					   std::abs( layout.masterMuteMax.x -
							 layout.masterStripMax.x ) <= eps,
				   "master mute does not span the master strip (UI-4)" );
			const float nKnobCenterX =
				( layout.knobMin.x + layout.knobMax.x ) * 0.5f;
			// The scale labels ride up into the knob's row (its
			// bottom corners are empty beside the circle) — part of
			// the knob, not a row below it.
			check( layout.labelLMin.y < layout.knobMax.y &&
					   layout.labelLMin.y > layout.knobMin.y &&
					   layout.labelLMin.x > layout.knobMin.x + eps &&
					   layout.labelLMax.x < nKnobCenterX,
				   "L label not tucked against the pan knob (UI-4)" );
			check( layout.labelRMin.y < layout.knobMax.y &&
					   layout.labelRMin.y > layout.knobMin.y &&
					   layout.labelRMax.x < layout.knobMax.x - eps &&
					   layout.labelRMin.x > nKnobCenterX,
				   "R label not tucked against the pan knob (UI-4)" );
			// The label row reserves only its part below the knob's
			// row: the mute/solo pair follows at the normal item
			// spacing, without the tuck's slack.
			check( std::abs( layout.muteMin.y - layout.labelLMax.y -
							 ImGui::GetStyle().ItemSpacing.y ) <= eps,
				   "gap between the pan scale and the mute/solo row "
				   "(UI-4)" );
			// The GMRockKit ships names wider than the column ("Snare
			// Rimshot"), so the truncation case is real, not vacuous.
			check( ! layout.sNameShown.isEmpty(),
				   "no overflowing strip name recorded (UI-4)" );
			check( ! layout.sNameShown.contains( "..." ),
				   "strip name shows an ellipsis (UI-4)" );
			check( ImGui::CalcTextSize(
					   layout.sNameShown.toUtf8().constData() ).x <=
					   ( layout.stripMax.x - layout.stripMin.x ) + eps,
				   "truncated name overflows the strip (UI-4)" );
			check( layout.sNameFull.startsWith( layout.sNameShown ),
				   "shown name not a prefix of the full name (UI-4)" );
			// The randomization sections: every strip carries its
			// random-pitch knob and the master the humanize triple,
			// each in a recessed well below the mute controls — the
			// well sets the randomization zone apart from the
			// level/pan/mute zone above it.
			check( layout.randomMin.y > layout.soloMax.y,
				   "strip randomization well not below mute/solo (UI-4)" );
			check( layout.randomKnobMin.x >= layout.randomMin.x &&
					   layout.randomKnobMax.x <= layout.randomMax.x &&
					   layout.randomKnobMin.y >= layout.randomMin.y &&
					   layout.randomKnobMax.y <= layout.randomMax.y,
				   "random-pitch knob not inside the strip's well (UI-4)" );
			check( std::abs( ( layout.randomKnobMin.x +
							   layout.randomKnobMax.x ) * 0.5f -
							 nStripCenter ) <= eps,
				   "random-pitch knob not centered on the strip (UI-4)" );
			check( layout.masterRandomMin.y > layout.masterMuteMax.y,
				   "master randomization well not below the master mute "
				   "(UI-4)" );
			check( layout.masterRandomKnobMin.x >=
					   layout.masterRandomMin.x &&
					   layout.masterRandomKnobMax.x <=
						   layout.masterRandomMax.x &&
					   layout.masterRandomKnobMin.y >=
						   layout.masterRandomMin.y &&
					   layout.masterRandomKnobMax.y <=
						   layout.masterRandomMax.y,
				   "humanize knob not inside the master's well (UI-4)" );
			// The master's knobs sit at the strips' random-pitch
			// height, so the "Humanize" header reads as the heading
			// of the whole randomization band.
			check( std::abs( layout.masterRandomKnobMin.y -
							 layout.randomKnobMin.y ) <= eps,
				   "master humanize knob not aligned with the strips' "
				   "random-pitch knob (UI-4)" );
			// The 1px seam caps each well: below the controls above,
			// above the knobs, one pixel tall, spanning the well.
			check( layout.seamMin.y >= layout.soloMax.y &&
					   layout.seamMax.y <= layout.randomKnobMin.y &&
					   layout.seamMax.y - layout.seamMin.y <= 1.5f &&
					   layout.seamMin.x <= layout.randomMin.x &&
					   layout.seamMax.x >= layout.randomMax.x,
				   "strip randomization seam misplaced (UI-4)" );
			check( layout.masterSeamMin.y >= layout.masterMuteMax.y &&
					   layout.masterSeamMax.y <=
						   layout.masterRandomKnobMin.y &&
					   layout.masterSeamMax.y - layout.masterSeamMin.y <=
						   1.5f,
				   "master randomization seam misplaced (UI-4)" );
			// The widened master column fits its widest labels.
			check( layout.masterHeaderMin.x >= layout.masterStripMin.x &&
					   layout.masterHeaderMax.x <= layout.masterStripMax.x,
				   "master column too narrow for the Humanize header "
				   "(UI-4)" );
			check( layout.masterVelocityLabelMin.x >=
					   layout.masterStripMin.x &&
					   layout.masterVelocityLabelMax.x <=
						   layout.masterStripMax.x,
				   "master column too narrow for the Velocity label "
				   "(UI-4)" );
			// The scale labels render in the smaller font: their
			// line height undercuts the normal font's (the header's,
			// the strip name's).
			check( layout.masterVelocityLabelMax.y -
						   layout.masterVelocityLabelMin.y <
					   layout.masterHeaderMax.y -
						   layout.masterHeaderMin.y,
				   "Velocity label not in the smaller font (UI-4)" );
			check( layout.pitchLabelMax.y - layout.pitchLabelMin.y >
					   0.0f &&
					   layout.pitchLabelMax.y - layout.pitchLabelMin.y <
						   layout.nameMax.y - layout.nameMin.y,
				   "Pitch label not in the smaller font (UI-4)" );
			check( layout.labelLMax.y - layout.labelLMin.y <
					   layout.nameMax.y - layout.nameMin.y,
				   "pan L label not in the smaller font (UI-4)" );
			// The wells' seams share one height: the strips reserve
			// the header row the master's "Humanize" occupies above
			// their pitch knobs.
			check( std::abs( layout.seamMin.y -
							 layout.masterSeamMin.y ) <= eps,
				   "strip and master randomization seams not aligned "
				   "(UI-4)" );
			// Only the scale labels are smaller — the randomization
			// rotaries match the pan rotary's size.
			check( layout.randomKnobMax.x - layout.randomKnobMin.x ==
						   layout.knobMax.x - layout.knobMin.x &&
					   layout.randomKnobMax.y - layout.randomKnobMin.y ==
						   layout.knobMax.y - layout.knobMin.y,
				   "random-pitch rotary smaller than the pan rotary "
				   "(UI-4)" );
			check( layout.masterRandomKnobMax.x -
						   layout.masterRandomKnobMin.x ==
					   layout.knobMax.x - layout.knobMin.x &&
					   layout.masterRandomKnobMax.y -
						   layout.masterRandomKnobMin.y ==
						   layout.knobMax.y - layout.knobMin.y,
				   "master randomization rotary smaller than the pan "
				   "rotary (UI-4)" );
			// The randomization wells fill their panels' lower
			// sections down to the bottom border — the same 1px
			// panel rim (panel padding 3, well padding 2) that
			// frames the wells' sides.
			check( std::abs( layout.randomMax.y -
							 ( layout.stripMax.y + 2.0f ) ) <= eps,
				   "randomization well not reaching the strip's "
				   "bottom border (UI-4)" );
			check( std::abs( layout.masterRandomMax.y -
							 ( layout.masterStripMax.y + 2.0f ) ) <=
					   eps,
				   "master randomization well not reaching the "
				   "master's bottom border (UI-4)" );
		}

		// The randomization knobs must adopt engine-side changes: the
		// commands the Qt GUI routes through (setHumanizeVelocity,
		// setInstrumentRandomPitch) land in this process's engine —
		// the next drawn frame must show them, not the values cached
		// at construction.
		{
			const auto randomBefore = mixerView.layout();
			auto pRandomCAC = plugin.getHydrogen() != nullptr
				? plugin.getHydrogen()->getCoreActionController() : nullptr;
			check( randomBefore.fHumanizeVelocityShown >= 0.0f &&
					   randomBefore.fRandomPitchShown >= 0.0f,
				   "randomization knobs not drawn (adoption probe)" );
			check( pRandomCAC != nullptr,
				   "no engine for the randomization adoption probe" );
			if ( randomBefore.fHumanizeVelocityShown >= 0.0f &&
				 randomBefore.fRandomPitchShown >= 0.0f &&
				 pRandomCAC != nullptr ) {
				const float fNewVelocity =
					randomBefore.fHumanizeVelocityShown < 0.5f
					? randomBefore.fHumanizeVelocityShown + 0.25f
					: randomBefore.fHumanizeVelocityShown - 0.25f;
				const float fNewPitch =
					randomBefore.fRandomPitchShown < 0.5f
					? randomBefore.fRandomPitchShown + 0.25f
					: randomBefore.fRandomPitchShown - 0.25f;
				check( pRandomCAC->setHumanizeVelocity( fNewVelocity ),
					   "engine refused the humanize velocity change" );
				check( pRandomCAC->setInstrumentRandomPitch( 0, fNewPitch ),
					   "engine refused the random pitch change" );
				runFrame( [ & ]() { mixerView.draw( palette ); } );
				const auto randomAfter = mixerView.layout();
				check( std::abs( randomAfter.fHumanizeVelocityShown -
								 fNewVelocity ) < 0.001f &&
						   std::abs( randomAfter.fRandomPitchShown -
									 fNewPitch ) < 0.001f,
					   "randomization knobs did not adopt the engine's "
					   "change" );
			}
		}

		// The fader's range must match the Qt mixer's (0.0–1.5): a
		// volume above 1.0 — legal in the engine and settable in the
		// Qt GUI — must display at its own level, not pinned at a 1.0
		// ceiling.
		{
			const auto faderBefore = mixerView.layout();
			auto pFaderCAC = plugin.getHydrogen() != nullptr
				? plugin.getHydrogen()->getCoreActionController() : nullptr;
			check( faderBefore.fFaderValueShown >= 0.0f,
				   "strip fader not drawn (range probe)" );
			check( pFaderCAC != nullptr,
				   "no engine for the fader range probe" );
			if ( faderBefore.fFaderValueShown >= 0.0f &&
				 pFaderCAC != nullptr ) {
				check( pFaderCAC->setStripVolume( 0, 1.2f, false ),
					   "engine refused the strip volume change" );
				runFrame( [ & ]() { mixerView.draw( palette ); } );
				const auto faderAfter = mixerView.layout();
				check( std::abs( faderAfter.fFaderValueShown - 1.2f ) <
						   0.001f,
					   "strip fader caps volumes at 1.0 instead of the "
					   "Qt mixer's 1.5" );
			}
		}

		// The MIDI config triple must adopt engine-side changes: the
		// editor's IPC applies land in this process's engine
		// preferences (the bridge's SetMidiControlSettings handler
		// calls the same command) — the next drawn frame must show
		// them, not the values cached at construction.
		runFrame( [ & ]() { mappingView.draw( palette ); } );
		const auto midiBefore = mappingView.layout();
		auto pHydrogen = plugin.getHydrogen();
		auto pCAC = pHydrogen != nullptr
			? pHydrogen->getCoreActionController() : nullptr;
		auto pPref = pHydrogen != nullptr
			? pHydrogen->getPreferences() : nullptr;
		check( midiBefore.bValid,
			   "MIDI config section not drawn (adoption probe)" );
		check( pCAC != nullptr && pPref != nullptr,
			   "no engine for the MIDI config adoption probe" );
		if ( midiBefore.bValid && pCAC != nullptr && pPref != nullptr ) {
			const bool bNoteOffIgnore = ! midiBefore.bNoteOffIgnore;
			const int nActionChannel =
				midiBefore.nActionChannel == 9 ? 5 : 9;
			const auto sendNoteOff =
				static_cast<H2Core::Preferences::MidiSendNoteOff>(
					( midiBefore.nSendNoteOff + 1 ) % 3 );
			check( pCAC->setMidiControlSettings(
					   bNoteOffIgnore,
					   H2Core::Midi::Channel( nActionChannel ),
					   pPref->m_bEnableMidiFeedback,
					   pPref->getMidiTransportInputHandling(),
					   pPref->getMidiTransportOutputSend(),
					   pPref->getMidiFeedbackChannel(), sendNoteOff ),
				   "engine refused the MIDI config change" );
			runFrame( [ & ]() { mappingView.draw( palette ); } );
			const auto midiAfter = mappingView.layout();
			check( midiAfter.bNoteOffIgnore == bNoteOffIgnore &&
					   midiAfter.nActionChannel == nActionChannel &&
					   midiAfter.nSendNoteOff ==
						   static_cast<int>( sendNoteOff ),
				   "MIDI config widgets did not adopt the engine's "
				   "change" );

			// The adoption must not snap back mid-interaction: while
			// the ignore-note-off checkbox is held (an open dropdown
			// behaves the same), an engine-side change waits for the
			// release — and the release's own toggle is the user's
			// edit: it applies and wins over the external change.
			io.AddMousePosEvent(
				( midiAfter.noteOffIgnoreMin.x +
				  midiAfter.noteOffIgnoreMax.x ) *
					0.5f,
				( midiAfter.noteOffIgnoreMin.y +
				  midiAfter.noteOffIgnoreMax.y ) *
					0.5f );
			runFrame( [ & ]() { mappingView.draw( palette ); } );
			io.AddMouseButtonEvent( 0, true );
			runFrame( [ & ]() { mappingView.draw( palette ); } );
			const auto held = mappingView.layout();
			check( pCAC->setMidiControlSettings(
					   ! held.bNoteOffIgnore,
					   H2Core::Midi::Channel( held.nActionChannel ),
					   pPref->m_bEnableMidiFeedback,
					   pPref->getMidiTransportInputHandling(),
					   pPref->getMidiTransportOutputSend(),
					   pPref->getMidiFeedbackChannel(),
					   static_cast<H2Core::Preferences::MidiSendNoteOff>(
						   held.nSendNoteOff ) ),
				   "engine refused the held-edit change" );
			runFrame( [ & ]() { mappingView.draw( palette ); } );
			check( mappingView.layout().bNoteOffIgnore ==
					   held.bNoteOffIgnore,
				   "MIDI config snapped back during a held edit" );
			io.AddMouseButtonEvent( 0, false );
			runFrame( [ & ]() { mappingView.draw( palette ); } );
			check( mappingView.layout().bNoteOffIgnore !=
					   held.bNoteOffIgnore,
				   "held checkbox did not toggle on release" );
		}

		// The channel combos must mirror the editor's raw channels: the
		// output lists start at "Off" (no "All" entry), so the displayed
		// index IS the channel; the input list leads with "All" and
		// shifts by one. A shift on an output list displays "Off" as
		// "1", drops channel 16 — and writes the channel below the
		// label the user picked.
		if ( pCAC != nullptr && pPref != nullptr ) {
			const auto pMapLive = pPref->getMidiInstrumentMap();
			check( pMapLive != nullptr,
				   "no map for the channel display probe" );
			if ( pMapLive != nullptr ) {
				auto pMapProbe = std::make_shared<
					H2Core::MidiInstrumentMap >( pMapLive );
				pMapProbe->setUseGlobalOutputChannel( true );
				pMapProbe->setGlobalOutputChannel(
					H2Core::Midi::ChannelOff );
				pMapProbe->setGlobalInputChannel(
					H2Core::Midi::ChannelOff );
				check( pCAC->setMidiInstrumentMap( pMapProbe ),
					   "engine refused the map install (channel probe)" );
				runFrame( [ & ]() { mappingView.draw( palette ); } );
				const auto channelsOff = mappingView.layout();
				check( channelsOff.bInputSectionValid &&
						   channelsOff.bOutputSectionValid,
					   "map sections not drawn (channel probe)" );
				check( channelsOff.nGlobalOutputChannelIndex == 0,
					   "global output channel Off did not display as Off" );
				check( channelsOff.nGlobalInputChannelIndex == 1,
					   "global input channel Off did not display as Off" );

				pMapProbe = std::make_shared<
					H2Core::MidiInstrumentMap >( pMapLive );
				pMapProbe->setUseGlobalOutputChannel( true );
				pMapProbe->setGlobalOutputChannel(
					H2Core::Midi::ChannelMaximum );
				check( pCAC->setMidiInstrumentMap( pMapProbe ),
					   "engine refused the map install (channel probe)" );
				runFrame( [ & ]() { mappingView.draw( palette ); } );
				check( mappingView.layout().nGlobalOutputChannelIndex == 16,
					   "global output channel 16 did not display as 16" );

				// The global output channel overrides the individual
				// ones: the rows are read-only and show the global one,
				// just like the input rows.
				check( pCAC->setInstrumentMidiOutChannel(
						   0, H2Core::Midi::Channel( 5 ), 0 ),
					   "engine refused the instrument channel change" );
				runFrame( [ & ]() { mappingView.draw( palette ); } );
				check( ! mappingView.layout().bRowOutputChannelEditable,
					   "instrument output channel editable despite the "
					   "global output channel" );
				check( mappingView.layout().nRowOutputChannelIndex == 16,
					   "instrument row did not display the global output "
					   "channel 16" );

				// Without it, the rows share the output list.
				pMapProbe = std::make_shared<
					H2Core::MidiInstrumentMap >( pMapLive );
				pMapProbe->setUseGlobalOutputChannel( false );
				check( pCAC->setMidiInstrumentMap( pMapProbe ),
					   "engine refused the map install (channel probe)" );
				runFrame( [ & ]() { mappingView.draw( palette ); } );
				check( mappingView.layout().bRowOutputChannelEditable,
					   "instrument output channel not editable" );
				check( mappingView.layout().nRowOutputChannelIndex == 5,
					   "instrument output channel 5 did not display as 5" );
			}
		}

		// The editor line's Browse button (the editor browser's
		// entry): the landing view opens a keyed IGFD dialog. The
		// plugin's minimum size (640x400) shows the whole editor
		// line, so this probe runs at that size — the earlier
		// 400x300 probes are done. The button is found by
		// hover-scanning: its id is the label's hash in the content
		// child window, and imgui reports the hovered item per
		// frame.
		io.DisplaySize = ImVec2( 640.0f, 400.0f );
		{
			runFrame( [ & ]() { landingView.draw( palette ); } );
			ImGuiWindow* pLandingContent = nullptr;
			for ( ImGuiWindow* pWindow :
					  ImGui::GetCurrentContext()->Windows ) {
				if ( std::strncmp( pWindow->Name,
								   "##directViews/##landingContent",
								   sizeof( "##directViews/##landingContent" )
									   - 1 ) == 0 ) {
					pLandingContent = pWindow;
					break;
				}
			}
			check( pLandingContent != nullptr,
				   "landing content window not found" );
			if ( pLandingContent != nullptr ) {
				const ImGuiID browseId =
					pLandingContent->GetID( "Browse..." );
				ImVec2 clickPos( -1.0f, -1.0f );
				for ( int nY = 0; nY <= 32 && clickPos.x < 0.0f; ++nY ) {
					for ( int nX = 0; nX <= 17; ++nX ) {
						const ImVec2 pos(
							20.0f + 36.0f * static_cast<float>( nX ),
							15.0f + 12.0f * static_cast<float>( nY ) );
						io.AddMousePosEvent( pos.x, pos.y );
						runFrame( [ & ]() {
							landingView.draw( palette );
						} );
						if ( ImGui::GetCurrentContext()->HoveredId
							 == browseId ) {
							clickPos = pos;
							break;
						}
					}
				}
				check( clickPos.x >= 0.0f,
					   "Browse button not found by hover scan" );
				if ( clickPos.x >= 0.0f ) {
					io.AddMouseButtonEvent( 0, true );
					runFrame( [ & ]() {
						landingView.draw( palette );
					} );
					io.AddMouseButtonEvent( 0, false );
					runFrame( [ & ]() {
						landingView.draw( palette );
					} );
					check( ImGui::FindWindowByName(
							   "Choose an editor executable##editor" )
							   != nullptr,
						   "editor browser dialog did not open" );
				}
			}
		}

		// The editor browser's filter must list extensionless
		// executables — the compiled hydrogen has no dot in its name,
		// and an asterisk-based ".*" filter would match extensions
		// only and hide it from the listing. The view's own constant
		// is probed (not a copy of its text), so a regression to an
		// extension-matching form fails here.
		{
			IGFD::FilterManager filters;
			filters.ParseFilters(
				H2Core::PluginUiLandingView::editorBrowserFilter() );
			const auto pExtensionless = IGFD::FileInfos::create();
			pExtensionless->fileNameExt = "hydrogen";
			check( filters.IsCoveredByFilters( *pExtensionless, false ),
				   "editor browser filter hides extensionless "
				   "executables" );
			const auto pDotted = IGFD::FileInfos::create();
			pDotted->fileNameExt = "hydrogen-editor.sh";
			check( filters.IsCoveredByFilters( *pDotted, false ),
				   "editor browser filter hides dotted names" );
		}
		ImGui::DestroyContext();
	}

	std::printf( g_bOk ? "PLUGIN UI SMOKE: PASSED\n"
					   : "PLUGIN UI SMOKE: FAILED\n" );
	return g_bOk ? 0 : 1;
}
