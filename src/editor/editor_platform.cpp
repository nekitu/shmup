#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "editor_platform.h"
#include "opengl_graphics.h"
#include "stdio_fileio.h"
#include "stb_rectpack.h"
#include "utfcpp.h"
#include "horus.h"
#include <SDL.h>

#define STB_TRUETYPE_IMPLEMENTATION
#include <stb/stb_truetype.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace editor
{
namespace
{
struct WindowProxy
{
	SDL_Window* sdlWindow = nullptr;
	bool owned = false;
	bool isMain = false;
};

struct FontFaceData
{
	stbtt_fontinfo info = {};
	std::vector<unsigned char> data;
	f32 scale = 1.0f;
};

struct PlatformState
{
	SDL_Window* sdlWindow = nullptr;
	SDL_GLContext glContext = nullptr;
	WindowProxy* mainWindow = nullptr;
	bool active = false;
	bool watchAdded = false;
	bool originalResizable = false;
	bool originalCursorVisible = true;
	std::vector<hui::InputEvent> pendingEvents;
	SDL_Cursor* cursors[(int)hui::MouseCursorType::Count] = { nullptr };
	std::vector<SDL_Cursor*> customCursors;
	std::vector<SDL_Surface*> customCursorSurfaces;
	SDL_Window* textInputWindow = nullptr;
	hui::HNativeWindow focusedWindow = nullptr;
	hui::HNativeWindow hoveredWindow = nullptr;
	hui::HNativeWindow currentWindow = nullptr;
	f32 lastMouseX = 0.0f;
	f32 lastMouseY = 0.0f;
	u32 lastTime = 0;
	f32 deltaTime = 0.0f;
};

// horus services are plain function pointers without user data, so the single
// editor instance state is kept here for the callbacks
PlatformState* platform = nullptr;

hui::KeyModifiers fromSdlModifiers(Uint16 mod)
{
	hui::KeyModifiers result = hui::KeyModifiers::None;

	if (mod & KMOD_SHIFT) result |= hui::KeyModifiers::Shift;
	if (mod & KMOD_CTRL) result |= hui::KeyModifiers::Control;
	if (mod & KMOD_ALT) result |= hui::KeyModifiers::Alt;
	if (mod & KMOD_CAPS) result |= hui::KeyModifiers::CapsLock;

	return result;
}

hui::KeyCode fromSdlKey(SDL_Keycode code)
{
	if (code >= SDLK_a && code <= SDLK_z)
		return (hui::KeyCode)((int)hui::KeyCode::A + (int)(code - SDLK_a));

	if (code >= SDLK_F1 && code <= SDLK_F12)
		return (hui::KeyCode)((int)hui::KeyCode::F1 + (int)(code - SDLK_F1));

	switch (code)
	{
	case SDLK_RETURN:
	case SDLK_KP_ENTER: return hui::KeyCode::Enter;
	case SDLK_ESCAPE: return hui::KeyCode::Esc;
	case SDLK_BACKSPACE: return hui::KeyCode::Backspace;
	case SDLK_TAB: return hui::KeyCode::Tab;
	case SDLK_SPACE: return hui::KeyCode::Space;
	case SDLK_QUOTE: return hui::KeyCode::Apostrophe;
	case SDLK_BACKSLASH: return hui::KeyCode::Backslash;
	case SDLK_PERIOD: return hui::KeyCode::Period;
	case SDLK_COMMA: return hui::KeyCode::Comma;
	case SDLK_EQUALS: return hui::KeyCode::Equals;
	case SDLK_LEFTBRACKET: return hui::KeyCode::LBracket;
	case SDLK_RIGHTBRACKET: return hui::KeyCode::RBracket;
	case SDLK_SEMICOLON: return hui::KeyCode::Semicolon;
	case SDLK_SLASH: return hui::KeyCode::Slash;
	case SDLK_BACKQUOTE: return hui::KeyCode::Grave;
	case SDLK_0: return hui::KeyCode::Num0;
	case SDLK_1: return hui::KeyCode::Num1;
	case SDLK_2: return hui::KeyCode::Num2;
	case SDLK_3: return hui::KeyCode::Num3;
	case SDLK_4: return hui::KeyCode::Num4;
	case SDLK_5: return hui::KeyCode::Num5;
	case SDLK_6: return hui::KeyCode::Num6;
	case SDLK_7: return hui::KeyCode::Num7;
	case SDLK_8: return hui::KeyCode::Num8;
	case SDLK_9: return hui::KeyCode::Num9;
	case SDLK_CAPSLOCK: return hui::KeyCode::CapsLock;
	case SDLK_PRINTSCREEN: return hui::KeyCode::PrintScr;
	case SDLK_SCROLLLOCK: return hui::KeyCode::Scroll;
	case SDLK_PAUSE: return hui::KeyCode::Pause;
	case SDLK_INSERT: return hui::KeyCode::Insert;
	case SDLK_HOME: return hui::KeyCode::Home;
	case SDLK_PAGEUP: return hui::KeyCode::PgUp;
	case SDLK_DELETE: return hui::KeyCode::Delete;
	case SDLK_END: return hui::KeyCode::End;
	case SDLK_PAGEDOWN: return hui::KeyCode::PgDown;
	case SDLK_RIGHT: return hui::KeyCode::ArrowRight;
	case SDLK_LEFT: return hui::KeyCode::ArrowLeft;
	case SDLK_DOWN: return hui::KeyCode::ArrowDown;
	case SDLK_UP: return hui::KeyCode::ArrowUp;
	case SDLK_NUMLOCKCLEAR: return hui::KeyCode::NumLock;
	case SDLK_KP_DIVIDE: return hui::KeyCode::Divide;
	case SDLK_KP_MULTIPLY: return hui::KeyCode::Multiply;
	case SDLK_KP_MINUS: return hui::KeyCode::Minus;
	case SDLK_KP_PLUS: return hui::KeyCode::Add;
	case SDLK_KP_1: return hui::KeyCode::NumPad1;
	case SDLK_KP_2: return hui::KeyCode::NumPad2;
	case SDLK_KP_3: return hui::KeyCode::NumPad3;
	case SDLK_KP_4: return hui::KeyCode::NumPad4;
	case SDLK_KP_5: return hui::KeyCode::NumPad5;
	case SDLK_KP_6: return hui::KeyCode::NumPad6;
	case SDLK_KP_7: return hui::KeyCode::NumPad7;
	case SDLK_KP_8: return hui::KeyCode::NumPad8;
	case SDLK_KP_9: return hui::KeyCode::NumPad9;
	case SDLK_KP_0: return hui::KeyCode::NumPad0;
	case SDLK_KP_PERIOD: return hui::KeyCode::Decimal;
	case SDLK_APPLICATION: return hui::KeyCode::Apps;
	case SDLK_MENU: return hui::KeyCode::Apps;
	case SDLK_LCTRL: return hui::KeyCode::LControl;
	case SDLK_RCTRL: return hui::KeyCode::RControl;
	case SDLK_LSHIFT: return hui::KeyCode::LShift;
	case SDLK_RSHIFT: return hui::KeyCode::RShift;
	case SDLK_LALT: return hui::KeyCode::LAlt;
	case SDLK_RALT: return hui::KeyCode::RAlt;
	case SDLK_LGUI: return hui::KeyCode::LWin;
	case SDLK_RGUI: return hui::KeyCode::RWin;
	default:
		break;
	}

	return hui::KeyCode::None;
}

WindowProxy* findWindowProxy(SDL_Window* sdlWindow)
{
	if (!platform || !sdlWindow)
		return nullptr;

	if (platform->mainWindow && platform->mainWindow->sdlWindow == sdlWindow)
		return platform->mainWindow;

	return nullptr;
}

WindowProxy* windowProxyFromId(Uint32 windowId)
{
	if (!platform || !platform->mainWindow)
		return nullptr;

	if (platform->mainWindow->sdlWindow && SDL_GetWindowID(platform->mainWindow->sdlWindow) == windowId)
		return platform->mainWindow;

	return nullptr;
}

void copyTextInput(char* dst, size_t dstSize, const char* src)
{
	if (!dst || !dstSize)
		return;

	if (!src)
	{
		dst[0] = 0;
		return;
	}

	size_t capacity = dstSize - 1;
	size_t srcLen = strlen(src);
	size_t i = 0;

	while (i < srcLen && i < capacity)
	{
		u8 c = (u8)src[i];
		size_t seqLen = 1;

		if ((c & 0xE0) == 0xC0) seqLen = 2;
		else if ((c & 0xF0) == 0xE0) seqLen = 3;
		else if ((c & 0xF8) == 0xF0) seqLen = 4;

		bool valid = seqLen == 1 || (i + seqLen <= srcLen && i + seqLen <= capacity);

		if (valid && seqLen > 1)
		{
			for (size_t k = 1; k < seqLen; k++)
			{
				if (((u8)src[i + k] & 0xC0) != 0x80)
				{
					valid = false;
					break;
				}
			}
		}

		if (!valid)
			seqLen = 1;

		memcpy(dst + i, src + i, seqLen);
		i += seqLen;
	}

	dst[i] = 0;
}

void queueEvent(const hui::InputEvent& ev)
{
	if (!platform || !platform->active)
		return;

	platform->pendingEvents.push_back(ev);
}

int SDLCALL eventWatch(void* userdata, SDL_Event* ev)
{
	if (!platform || !platform->active || !ev)
		return 0;

	hui::InputEvent outEvent;
	outEvent.type = hui::InputEvent::Type::None;
	WindowProxy* proxy = nullptr;

	switch (ev->type)
	{
	case SDL_MOUSEMOTION:
		proxy = windowProxyFromId(ev->motion.windowID);
		if (!proxy)
			break;

		outEvent.type = hui::InputEvent::Type::MouseMove;
		outEvent.window = proxy;
		outEvent.mouse.point = { (f32)ev->motion.x, (f32)ev->motion.y };
		outEvent.mouse.modifiers = fromSdlModifiers(SDL_GetModState() & (KMOD_SHIFT | KMOD_CTRL | KMOD_ALT | KMOD_CAPS));
		platform->lastMouseX = outEvent.mouse.point.x;
		platform->lastMouseY = outEvent.mouse.point.y;
		platform->focusedWindow = proxy;
		break;

	case SDL_MOUSEBUTTONDOWN:
	case SDL_MOUSEBUTTONUP:
	{
		proxy = windowProxyFromId(ev->button.windowID);
		if (!proxy)
			break;

		outEvent.type = ev->type == SDL_MOUSEBUTTONDOWN
			? hui::InputEvent::Type::MouseDown
			: hui::InputEvent::Type::MouseUp;
		outEvent.window = proxy;
		outEvent.mouse.point = { (f32)ev->button.x, (f32)ev->button.y };
		outEvent.mouse.button = (hui::MouseButton)(ev->button.button - 1);
		outEvent.mouse.clickCount = ev->button.clicks;
		outEvent.mouse.modifiers = fromSdlModifiers(SDL_GetModState() & (KMOD_SHIFT | KMOD_CTRL | KMOD_ALT | KMOD_CAPS));
		platform->lastMouseX = outEvent.mouse.point.x;
		platform->lastMouseY = outEvent.mouse.point.y;
		platform->focusedWindow = proxy;
		break;
	}

	case SDL_MOUSEWHEEL:
		proxy = platform->mainWindow;
		if (!proxy)
			break;

		outEvent.type = hui::InputEvent::Type::MouseWheel;
		outEvent.window = proxy;
		outEvent.mouse.point = { platform->lastMouseX, platform->lastMouseY };
		outEvent.mouse.wheel = { (f32)ev->wheel.x, (f32)ev->wheel.y };
		outEvent.mouse.modifiers = fromSdlModifiers(SDL_GetModState() & (KMOD_SHIFT | KMOD_CTRL | KMOD_ALT | KMOD_CAPS));
		break;

	case SDL_KEYDOWN:
	case SDL_KEYUP:
		proxy = windowProxyFromId(ev->key.windowID);
		if (!proxy)
			proxy = platform->mainWindow;

		if (!proxy)
			break;

		outEvent.type = hui::InputEvent::Type::Key;
		outEvent.key.down = ev->type == SDL_KEYDOWN;
		outEvent.key.code = fromSdlKey(ev->key.keysym.sym);
		outEvent.key.modifiers = fromSdlModifiers(ev->key.keysym.mod);
		outEvent.window = proxy;
		break;

	case SDL_TEXTINPUT:
		proxy = windowProxyFromId(ev->text.windowID);
		if (!proxy)
			proxy = platform->mainWindow;

		if (!proxy)
			break;

		outEvent.type = hui::InputEvent::Type::Text;
		copyTextInput(outEvent.text.text, sizeof(outEvent.text.text), ev->text.text);
		outEvent.window = proxy;
		break;

	case SDL_TEXTEDITING:
		proxy = windowProxyFromId(ev->edit.windowID);
		if (!proxy)
			proxy = platform->mainWindow;

		if (!proxy)
			break;

		outEvent.type = hui::InputEvent::Type::TextEditing;
		copyTextInput(outEvent.text.text, sizeof(outEvent.text.text), ev->edit.text);
		outEvent.text.start = ev->edit.start;
		outEvent.text.length = ev->edit.length;
		outEvent.window = proxy;
		break;

	case SDL_WINDOWEVENT:
		proxy = windowProxyFromId(ev->window.windowID);
		if (!proxy)
			break;

		outEvent.window = proxy;

		switch (ev->window.event)
		{
		case SDL_WINDOWEVENT_MOVED:
			outEvent.type = hui::InputEvent::Type::WindowMoved;
			break;
		case SDL_WINDOWEVENT_RESIZED:
		case SDL_WINDOWEVENT_SIZE_CHANGED:
		case SDL_WINDOWEVENT_MAXIMIZED:
		case SDL_WINDOWEVENT_MINIMIZED:
		case SDL_WINDOWEVENT_RESTORED:
		case SDL_WINDOWEVENT_EXPOSED:
			outEvent.type = hui::InputEvent::Type::WindowResized;
			break;
		case SDL_WINDOWEVENT_FOCUS_GAINED:
			platform->focusedWindow = proxy;
			outEvent.type = hui::InputEvent::Type::WindowGotFocus;
			break;
		case SDL_WINDOWEVENT_FOCUS_LOST:
			if (platform->focusedWindow == proxy)
				platform->focusedWindow = nullptr;
			outEvent.type = hui::InputEvent::Type::WindowLostFocus;
			break;
		case SDL_WINDOWEVENT_ENTER:
			platform->hoveredWindow = proxy;
			outEvent.type = hui::InputEvent::Type::WindowMouseEnter;
			break;
		case SDL_WINDOWEVENT_LEAVE:
			if (platform->hoveredWindow == proxy)
				platform->hoveredWindow = nullptr;
			outEvent.type = hui::InputEvent::Type::WindowMouseLeave;
			break;
		default:
			break;
		}
		break;

	default:
		break;
	}

	if (outEvent.type != hui::InputEvent::Type::None)
		queueEvent(outEvent);

	return 0;
}

// -- font services (stb_truetype) --

bool loadFontFromMemoryImpl(const void* data, size_t size, u32 faceSize, hui::FontInfo& outFontInfo)
{
	if (!data || !size || !faceSize)
		return false;

	FontFaceData* face = new FontFaceData();
	face->data.resize(size);
	memcpy(face->data.data(), data, size);

	int offset = stbtt_GetFontOffsetForIndex(face->data.data(), 0);

	if (offset < 0 || !stbtt_InitFont(&face->info, face->data.data(), offset))
	{
		delete face;
		return false;
	}

	face->scale = stbtt_ScaleForPixelHeight(&face->info, (f32)faceSize);

	int ascent = 0, descent = 0, lineGap = 0;
	stbtt_GetFontVMetrics(&face->info, &ascent, &descent, &lineGap);

	outFontInfo.fontFace = face;
	outFontInfo.metrics.ascender = roundf((f32)ascent * face->scale);
	outFontInfo.metrics.descender = roundf((f32)descent * face->scale);
	outFontInfo.metrics.height = roundf((f32)(ascent - descent + lineGap) * face->scale);

	if (outFontInfo.metrics.height <= 0.0f)
		outFontInfo.metrics.height = (f32)faceSize;

	outFontInfo.metrics.underlinePosition = -2.0f;
	outFontInfo.metrics.underlineThickness = (f32)(std::max)((u32)1, (u32)roundf((f32)faceSize / 14.0f));

	return true;
}

bool loadFontImpl(const char* path, u32 faceSize, hui::FontInfo& outFontInfo)
{
	if (!path)
		return false;

	FILE* file = fopen(path, "rb");

	if (!file)
		return false;

	fseek(file, 0, SEEK_END);
	long size = ftell(file);
	fseek(file, 0, SEEK_SET);

	if (size <= 0)
	{
		fclose(file);
		return false;
	}

	std::vector<unsigned char> data((size_t)size);

	if (fread(data.data(), 1, (size_t)size, file) != (size_t)size)
	{
		fclose(file);
		return false;
	}

	fclose(file);

	return loadFontFromMemoryImpl(data.data(), data.size(), faceSize, outFontInfo);
}

void freeFontImpl(hui::HFontFace fontFace)
{
	delete (FontFaceData*)fontFace;
}

f32 getFontKerningImpl(hui::HFontFace fontFace, hui::GlyphCode leftGlyphCode, hui::GlyphCode rightGlyphCode)
{
	FontFaceData* face = (FontFaceData*)fontFace;

	if (!face)
		return 0.0f;

	return (f32)stbtt_GetCodepointKernAdvance(&face->info, (int)leftGlyphCode, (int)rightGlyphCode) * face->scale;
}

bool rasterizeFontGlyphImpl(hui::HFontFace fontFace, hui::GlyphCode glyphCode, hui::FontGlyph& outGlyph)
{
	FontFaceData* face = (FontFaceData*)fontFace;

	if (!face)
		return false;

	int advance = 0, leftSideBearing = 0;
	stbtt_GetCodepointHMetrics(&face->info, (int)glyphCode, &advance, &leftSideBearing);

	int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
	stbtt_GetCodepointBitmapBox(&face->info, (int)glyphCode, face->scale, face->scale, &x0, &y0, &x1, &y1);

	int width = x1 - x0;
	int height = y1 - y0;

	if (width < 0) width = 0;
	if (height < 0) height = 0;

	outGlyph.code = glyphCode;
	outGlyph.advanceX = (f32)advance * face->scale;
	outGlyph.advanceY = 0.0f;
	outGlyph.bearingX = (f32)leftSideBearing * face->scale;
	outGlyph.bearingY = (f32)(-y0);
	outGlyph.bitmapLeft = x0;
	outGlyph.bitmapTop = -y0;
	outGlyph.pixelWidth = (u32)width;
	outGlyph.pixelHeight = (u32)height;
	outGlyph.pixelX = 0;
	outGlyph.pixelY = 0;
	outGlyph.rgbaBuffer = nullptr;

	if (width > 0 && height > 0)
	{
		std::vector<unsigned char> alpha((size_t)width * height, 0);
		stbtt_MakeCodepointBitmap(&face->info, alpha.data(), width, height, width, face->scale, face->scale, (int)glyphCode);

		outGlyph.rgbaBuffer = new hui::Rgba32[(size_t)width * height];

		for (size_t i = 0; i < alpha.size(); i++)
			outGlyph.rgbaBuffer[i] = 0x00FFFFFFu | ((u32)alpha[i] << 24);
	}

	return true;
}

// -- input/window services --

void startTextInputImpl(hui::HNativeWindow window, const hui::Rect& imeRect, i32 cursorOffset)
{
	if (!platform)
		return;

	WindowProxy* proxy = (WindowProxy*)window;

	if (!proxy || !proxy->sdlWindow)
		proxy = platform->mainWindow;

	if (!proxy || !proxy->sdlWindow)
		return;

	SDL_Rect rc;
	rc.x = (int)imeRect.x;
	rc.y = (int)imeRect.y;
	rc.w = (int)imeRect.width;
	rc.h = (int)imeRect.height;

	platform->textInputWindow = proxy->sdlWindow;
	SDL_SetTextInputRect(&rc);
	SDL_StartTextInput();
}

void stopTextInputImpl()
{
	if (!platform)
		return;

	if (platform->textInputWindow)
	{
		SDL_StopTextInput();
		platform->textInputWindow = nullptr;
	}
}

bool clipboardSetTextImpl(const char* text)
{
	return SDL_SetClipboardText(text ? text : "") == 0;
}

bool clipboardGetTextImpl(char* outText, u32 maxTextSize)
{
	if (!outText || maxTextSize == 0 || !SDL_HasClipboardText())
		return false;

	char* txt = SDL_GetClipboardText();

	if (!txt)
		return false;

	size_t len = strlen(txt);
	size_t copyCount = (std::min)(len, (size_t)maxTextSize - 1);
	memcpy(outText, txt, copyCount);
	outText[copyCount] = 0;
	SDL_free(txt);

	return true;
}

void processWindowEventsImpl(u32 timeoutMs)
{
	if (!platform)
		return;

	platform->deltaTime = 0.0f;
	u32 ticks = SDL_GetTicks();
	platform->deltaTime = (f32)(ticks - platform->lastTime) / 1000.0f;
	platform->lastTime = ticks;

	for (auto& ev : platform->pendingEvents)
		hui::inputEventAdd(ev);

	platform->pendingEvents.clear();
}

void setCurrentWindowImpl(hui::HNativeWindow window)
{
	if (!platform)
		return;

	WindowProxy* proxy = (WindowProxy*)window;

	if (!proxy)
		proxy = platform->mainWindow;

	if (!proxy || !proxy->sdlWindow)
		return;

	SDL_GL_MakeCurrent(proxy->sdlWindow, platform->glContext);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	SDL_ShowCursor(SDL_ENABLE);
	platform->currentWindow = proxy;
}

hui::HNativeWindow getCurrentWindowImpl()
{
	return platform ? platform->currentWindow : nullptr;
}

hui::HNativeWindow getFocusedWindowImpl()
{
	return platform ? platform->focusedWindow : nullptr;
}

hui::HNativeWindow getHoveredWindowImpl()
{
	return platform ? platform->hoveredWindow : nullptr;
}

hui::HNativeWindow createWindowImpl(const char* title, hui::NativeWindowFlags flags, hui::NativeWindowState state, const hui::Rect& rect)
{
	// the editor is an overlay on the game's main window, extra native windows are not used
	return nullptr;
}

void setWindowTitleImpl(hui::HNativeWindow window, const char* title)
{
	WindowProxy* proxy = (WindowProxy*)window;

	if (proxy && proxy->sdlWindow)
		SDL_SetWindowTitle(proxy->sdlWindow, title ? title : "");
}

u32 getWindowDisplayIndexImpl(hui::HNativeWindow window)
{
	WindowProxy* proxy = (WindowProxy*)window;

	if (proxy && proxy->sdlWindow)
		return (u32)SDL_GetWindowDisplayIndex(proxy->sdlWindow);

	return 0;
}

u32 getDisplayCountImpl()
{
	return (u32)SDL_GetNumVideoDisplays();
}

hui::DisplayInfo getDisplayInfoImpl(u32 displayIndex)
{
	hui::DisplayInfo info;
	info.index = displayIndex;

	SDL_Rect rc = {};
	SDL_GetDisplayBounds((int)displayIndex, &rc);
	info.bounds = { (f32)rc.x, (f32)rc.y, (f32)rc.w, (f32)rc.h };
	SDL_GetDisplayUsableBounds((int)displayIndex, &rc);
	info.usableBounds = { (f32)rc.x, (f32)rc.y, (f32)rc.w, (f32)rc.h };

	return info;
}

void setWindowSizeImpl(hui::HNativeWindow window, const hui::Point& size)
{
	WindowProxy* proxy = (WindowProxy*)window;

	if (proxy && proxy->sdlWindow)
		SDL_SetWindowSize(proxy->sdlWindow, (int)size.x, (int)size.y);
}

hui::Point getWindowSizeImpl(hui::HNativeWindow window)
{
	WindowProxy* proxy = (WindowProxy*)window;
	int w = 0, h = 0;

	if (proxy && proxy->sdlWindow)
		SDL_GetWindowSize(proxy->sdlWindow, &w, &h);

	return { (f32)w, (f32)h };
}

void setWindowPositionImpl(hui::HNativeWindow window, const hui::Point& pos)
{
	WindowProxy* proxy = (WindowProxy*)window;

	if (proxy && proxy->sdlWindow)
		SDL_SetWindowPosition(proxy->sdlWindow, (int)pos.x, (int)pos.y);
}

hui::Point getWindowPositionImpl(hui::HNativeWindow window)
{
	WindowProxy* proxy = (WindowProxy*)window;
	int x = 0, y = 0;

	if (proxy && proxy->sdlWindow)
		SDL_GetWindowPosition(proxy->sdlWindow, &x, &y);

	return { (f32)x, (f32)y };
}

hui::NativeWindowState getWindowStateImpl(hui::HNativeWindow window)
{
	WindowProxy* proxy = (WindowProxy*)window;
	Uint32 flags = (proxy && proxy->sdlWindow) ? SDL_GetWindowFlags(proxy->sdlWindow) : 0;

	if (flags & SDL_WINDOW_HIDDEN)
		return hui::NativeWindowState::Hidden;

	if (flags & SDL_WINDOW_MINIMIZED)
		return hui::NativeWindowState::Minimized;

	if (flags & SDL_WINDOW_MAXIMIZED)
		return hui::NativeWindowState::Maximized;

	return hui::NativeWindowState::Normal;
}

void presentWindowImpl(hui::HNativeWindow window)
{
	WindowProxy* proxy = (WindowProxy*)window;

	if (proxy && proxy->sdlWindow)
		SDL_GL_SwapWindow(proxy->sdlWindow);
}

void destroyWindowImpl(hui::HNativeWindow window)
{
	if (!platform || !window)
		return;

	WindowProxy* proxy = (WindowProxy*)window;

	if (proxy->isMain)
	{
		if (platform->mainWindow == proxy)
			platform->mainWindow = nullptr;

		if (platform->focusedWindow == proxy)
			platform->focusedWindow = nullptr;

		if (platform->hoveredWindow == proxy)
			platform->hoveredWindow = nullptr;

		if (platform->currentWindow == proxy)
			platform->currentWindow = nullptr;
	}

	if (proxy->owned && proxy->sdlWindow)
		SDL_DestroyWindow(proxy->sdlWindow);

	delete proxy;
}

void showWindowImpl(hui::HNativeWindow window)
{
	WindowProxy* proxy = (WindowProxy*)window;

	if (proxy && proxy->sdlWindow)
		SDL_ShowWindow(proxy->sdlWindow);
}

void hideWindowImpl(hui::HNativeWindow window)
{
	WindowProxy* proxy = (WindowProxy*)window;

	if (proxy && proxy->sdlWindow)
		SDL_HideWindow(proxy->sdlWindow);
}

void raiseWindowImpl(hui::HNativeWindow window)
{
	WindowProxy* proxy = (WindowProxy*)window;

	if (proxy && proxy->sdlWindow)
		SDL_RaiseWindow(proxy->sdlWindow);
}

void maximizeWindowImpl(hui::HNativeWindow window)
{
	WindowProxy* proxy = (WindowProxy*)window;

	if (proxy && proxy->sdlWindow)
		SDL_MaximizeWindow(proxy->sdlWindow);
}

void minimizeWindowImpl(hui::HNativeWindow window)
{
	WindowProxy* proxy = (WindowProxy*)window;

	if (proxy && proxy->sdlWindow)
		SDL_MinimizeWindow(proxy->sdlWindow);
}

void setCaptureImpl(hui::HNativeWindow window)
{
	SDL_CaptureMouse(SDL_TRUE);
}

void releaseCaptureImpl()
{
	SDL_CaptureMouse(SDL_FALSE);
}

hui::Point getAbsoluteMousePositionImpl()
{
	int x = 0, y = 0;
	SDL_GetGlobalMouseState(&x, &y);

	return { (f32)x, (f32)y };
}

void setAbsoluteMousePositionImpl(const hui::Point& pos)
{
	SDL_WarpMouseGlobal((int)pos.x, (int)pos.y);
}

bool isMouseButtonDownNowImpl(hui::MouseButton button)
{
	int x = 0, y = 0;
	Uint32 buttons = SDL_GetGlobalMouseState(&x, &y);

	if (button == hui::MouseButton::Left) return (buttons & SDL_BUTTON_LMASK) != 0;
	if (button == hui::MouseButton::Middle) return (buttons & SDL_BUTTON_MMASK) != 0;
	if (button == hui::MouseButton::Right) return (buttons & SDL_BUTTON_RMASK) != 0;

	return false;
}

bool hasDesktopCoordinatesImpl()
{
	return false;
}

SDL_SystemCursor toSdlSystemCursor(hui::MouseCursorType type)
{
	switch (type)
	{
	case hui::MouseCursorType::IBeam: return SDL_SYSTEM_CURSOR_IBEAM;
	case hui::MouseCursorType::Wait: return SDL_SYSTEM_CURSOR_WAIT;
	case hui::MouseCursorType::CrossHair: return SDL_SYSTEM_CURSOR_CROSSHAIR;
	case hui::MouseCursorType::ArrowWait: return SDL_SYSTEM_CURSOR_WAITARROW;
	case hui::MouseCursorType::SizeNWSE: return SDL_SYSTEM_CURSOR_SIZENWSE;
	case hui::MouseCursorType::SizeNESW: return SDL_SYSTEM_CURSOR_SIZENESW;
	case hui::MouseCursorType::SizeWE: return SDL_SYSTEM_CURSOR_SIZEWE;
	case hui::MouseCursorType::SizeNS: return SDL_SYSTEM_CURSOR_SIZENS;
	case hui::MouseCursorType::SizeAll: return SDL_SYSTEM_CURSOR_SIZEALL;
	case hui::MouseCursorType::No: return SDL_SYSTEM_CURSOR_NO;
	case hui::MouseCursorType::HandPointing: return SDL_SYSTEM_CURSOR_HAND;
	case hui::MouseCursorType::Arrow:
	default: return SDL_SYSTEM_CURSOR_ARROW;
	}
}

void setCursorImpl(hui::MouseCursorType type)
{
	if (!platform)
		return;

	int index = (int)type;

	if (index < 0 || index >= (int)hui::MouseCursorType::Count)
		return;

	if (platform->cursors[index])
		SDL_SetCursor(platform->cursors[index]);
}

hui::HMouseCursor createCustomCursorImpl(hui::Rgba32* pixels, u32 width, u32 height, u32 hotX, u32 hotY)
{
	if (!platform || !pixels || !width || !height)
		return nullptr;

	SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormat(0, (int)width, (int)height, 32, SDL_PIXELFORMAT_RGBA32);

	if (!surf)
		return nullptr;

	if (!surf->pixels)
	{
		SDL_FreeSurface(surf);
		return nullptr;
	}

	for (u32 y = 0; y < height; y++)
		memcpy((u8*)surf->pixels + (size_t)y * surf->pitch, pixels + (size_t)y * width, (size_t)width * 4);

	SDL_Cursor* cursor = SDL_CreateColorCursor(surf, (int)hotX, (int)hotY);

	platform->customCursors.push_back(cursor);
	platform->customCursorSurfaces.push_back(surf);

	return cursor;
}

void deleteCustomCursorImpl(hui::HMouseCursor cursor)
{
	if (!platform || !cursor)
		return;

	for (size_t i = 0; i < platform->customCursors.size(); i++)
	{
		if (platform->customCursors[i] == cursor)
		{
			SDL_FreeCursor((SDL_Cursor*)platform->customCursors[i]);
			SDL_FreeSurface(platform->customCursorSurfaces[i]);
			platform->customCursors.erase(platform->customCursors.begin() + i);
			platform->customCursorSurfaces.erase(platform->customCursorSurfaces.begin() + i);
			break;
		}
	}
}

void setCustomCursorImpl(hui::HMouseCursor cursor)
{
	if (cursor)
		SDL_SetCursor((SDL_Cursor*)cursor);
}

void hideMouseCursorImpl()
{
	SDL_ShowCursor(SDL_DISABLE);
}

void showMouseCursorImpl()
{
	SDL_ShowCursor(SDL_ENABLE);
}

void createSystemCursors()
{
	for (int i = 0; i < (int)hui::MouseCursorType::Count; i++)
	{
		if ((hui::MouseCursorType)i == hui::MouseCursorType::Custom)
			continue;

		platform->cursors[i] = SDL_CreateSystemCursor(toSdlSystemCursor((hui::MouseCursorType)i));
	}
}
}

void Platform::initialize(hui::Services& services, SDL_Window* window)
{
	if (platform)
		return;

	platform = new PlatformState();
	platform->sdlWindow = window;
	platform->glContext = SDL_GL_GetCurrentContext();
	platform->originalResizable = (SDL_GetWindowFlags(window) & SDL_WINDOW_RESIZABLE) != 0;
	platform->lastTime = SDL_GetTicks();

	gladLoadGL((GLADloadfunc)(void*)SDL_GL_GetProcAddress);

	hui::initStdioFileIO(services);
	hui::initUtf(services);
	hui::initStbRectPack(services);
	hui::initOpenGL(services);

	platform->mainWindow = new WindowProxy();
	platform->mainWindow->sdlWindow = window;
	platform->mainWindow->owned = false;
	platform->mainWindow->isMain = true;
	platform->focusedWindow = platform->mainWindow;
	platform->hoveredWindow = platform->mainWindow;
	platform->currentWindow = platform->mainWindow;

	createSystemCursors();

	SDL_AddEventWatch(eventWatch, nullptr);
	platform->watchAdded = true;

	services.startTextInput = startTextInputImpl;
	services.stopTextInput = stopTextInputImpl;
	services.clipboardSetText = clipboardSetTextImpl;
	services.clipboardGetText = clipboardGetTextImpl;
	services.processWindowEvents = processWindowEventsImpl;
	services.setCurrentWindow = setCurrentWindowImpl;
	services.getCurrentWindow = getCurrentWindowImpl;
	services.getFocusedWindow = getFocusedWindowImpl;
	services.getHoveredWindow = getHoveredWindowImpl;
	services.createWindow = createWindowImpl;
	services.setWindowTitle = setWindowTitleImpl;
	services.getWindowDisplayIndex = getWindowDisplayIndexImpl;
	services.getDisplayCount = getDisplayCountImpl;
	services.getDisplayInfo = getDisplayInfoImpl;
	services.setWindowSize = setWindowSizeImpl;
	services.getWindowSize = getWindowSizeImpl;
	services.setWindowPosition = setWindowPositionImpl;
	services.getWindowPosition = getWindowPositionImpl;
	services.getWindowState = getWindowStateImpl;
	services.presentWindow = presentWindowImpl;
	services.destroyWindow = destroyWindowImpl;
	services.showWindow = showWindowImpl;
	services.hideWindow = hideWindowImpl;
	services.raiseWindow = raiseWindowImpl;
	services.maximizeWindow = maximizeWindowImpl;
	services.minimizeWindow = minimizeWindowImpl;
	services.setCapture = setCaptureImpl;
	services.releaseCapture = releaseCaptureImpl;
	services.getAbsoluteMousePosition = getAbsoluteMousePositionImpl;
	services.setAbsoluteMousePosition = setAbsoluteMousePositionImpl;
	services.isMouseButtonDownNow = isMouseButtonDownNowImpl;
	services.hasDesktopCoordinates = hasDesktopCoordinatesImpl;
	services.setCursor = setCursorImpl;
	services.createCustomCursor = createCustomCursorImpl;
	services.deleteCustomCursor = deleteCustomCursorImpl;
	services.setCustomCursor = setCustomCursorImpl;
	services.hideMouseCursor = hideMouseCursorImpl;
	services.showMouseCursor = showMouseCursorImpl;

	services.loadFont = loadFontImpl;
	services.loadFontFromMemory = loadFontFromMemoryImpl;
	services.freeFont = freeFontImpl;
	services.getFontKerning = getFontKerningImpl;
	services.rasterizeFontGlyph = rasterizeFontGlyphImpl;
}

void Platform::shutdown(hui::Services& services)
{
	if (!platform)
		return;

	if (platform->watchAdded)
	{
		SDL_DelEventWatch(eventWatch, nullptr);
		platform->watchAdded = false;
	}

	stopTextInputImpl();

	for (size_t i = 0; i < platform->customCursors.size(); i++)
	{
		SDL_FreeCursor((SDL_Cursor*)platform->customCursors[i]);
		SDL_FreeSurface(platform->customCursorSurfaces[i]);
	}

	platform->customCursors.clear();
	platform->customCursorSurfaces.clear();

	for (int i = 0; i < (int)hui::MouseCursorType::Count; i++)
	{
		if (platform->cursors[i])
		{
			SDL_FreeCursor(platform->cursors[i]);
			platform->cursors[i] = nullptr;
		}
	}

	if (platform->mainWindow)
	{
		delete platform->mainWindow;
		platform->mainWindow = nullptr;
	}

	platform->pendingEvents.clear();

	services.startTextInput = nullptr;
	services.stopTextInput = nullptr;
	services.clipboardSetText = nullptr;
	services.clipboardGetText = nullptr;
	services.processWindowEvents = nullptr;
	services.setCurrentWindow = nullptr;
	services.getCurrentWindow = nullptr;
	services.getFocusedWindow = nullptr;
	services.getHoveredWindow = nullptr;
	services.createWindow = nullptr;
	services.setWindowTitle = nullptr;
	services.getWindowDisplayIndex = nullptr;
	services.getDisplayCount = nullptr;
	services.getDisplayInfo = nullptr;
	services.setWindowSize = nullptr;
	services.getWindowSize = nullptr;
	services.setWindowPosition = nullptr;
	services.getWindowPosition = nullptr;
	services.getWindowState = nullptr;
	services.presentWindow = nullptr;
	services.destroyWindow = nullptr;
	services.showWindow = nullptr;
	services.hideWindow = nullptr;
	services.raiseWindow = nullptr;
	services.maximizeWindow = nullptr;
	services.minimizeWindow = nullptr;
	services.setCapture = nullptr;
	services.releaseCapture = nullptr;
	services.getAbsoluteMousePosition = nullptr;
	services.setAbsoluteMousePosition = nullptr;
	services.isMouseButtonDownNow = nullptr;
	services.hasDesktopCoordinates = nullptr;
	services.setCursor = nullptr;
	services.createCustomCursor = nullptr;
	services.deleteCustomCursor = nullptr;
	services.setCustomCursor = nullptr;
	services.hideMouseCursor = nullptr;
	services.showMouseCursor = nullptr;

	services.loadFont = nullptr;
	services.loadFontFromMemory = nullptr;
	services.freeFont = nullptr;
	services.getFontKerning = nullptr;
	services.rasterizeFontGlyph = nullptr;

	hui::shutdownOpenGL(services);
	hui::shutdownStdioFileIO(services);
	hui::shutdownUtf(services);
	hui::shutdownStbRectPack(services);

	delete platform;
	platform = nullptr;
}

hui::HNativeWindow Platform::mainWindow()
{
	return platform ? platform->mainWindow : nullptr;
}

void Platform::setActive(bool active)
{
	if (!platform)
		return;

	platform->active = active;

	if (!active)
	{
		platform->pendingEvents.clear();
		stopTextInputImpl();
		platform->focusedWindow = platform->mainWindow;
		platform->hoveredWindow = platform->mainWindow;
		platform->currentWindow = platform->mainWindow;

		if (platform->mainWindow && platform->mainWindow->sdlWindow)
			SDL_SetWindowResizable(platform->mainWindow->sdlWindow, platform->originalResizable ? SDL_TRUE : SDL_FALSE);

		if (platform->cursors[(int)hui::MouseCursorType::Arrow])
			SDL_SetCursor(platform->cursors[(int)hui::MouseCursorType::Arrow]);

		SDL_ShowCursor(platform->originalCursorVisible ? SDL_ENABLE : SDL_DISABLE);
		return;
	}

	platform->originalCursorVisible = SDL_ShowCursor(SDL_QUERY) == SDL_ENABLE;
	SDL_ShowCursor(SDL_ENABLE);
	platform->lastTime = SDL_GetTicks();
	platform->pendingEvents.clear();

	if (platform->mainWindow && platform->mainWindow->sdlWindow)
	{
		SDL_SetWindowResizable(platform->mainWindow->sdlWindow, SDL_TRUE);

		int x = 0, y = 0, wx = 0, wy = 0;
		SDL_GetGlobalMouseState(&x, &y);
		SDL_GetWindowPosition(platform->mainWindow->sdlWindow, &wx, &wy);

		hui::InputEvent ev;
		ev.type = hui::InputEvent::Type::MouseMove;
		ev.window = platform->mainWindow;
		ev.mouse.point = { (f32)(x - wx), (f32)(y - wy) };
		ev.mouse.modifiers = fromSdlModifiers(SDL_GetModState() & (KMOD_SHIFT | KMOD_CTRL | KMOD_ALT | KMOD_CAPS));
		platform->lastMouseX = ev.mouse.point.x;
		platform->lastMouseY = ev.mouse.point.y;
		queueEvent(ev);
	}
}

void Platform::clearPendingEvents()
{
	if (platform)
		platform->pendingEvents.clear();
}
}

namespace editor
{
struct GpuTexture
{
	hui::OpenGLTexture texture;
};

GpuTexture* createGpuTexture(const hui::ImageData& image)
{
	if (!image.pixels || !image.width || !image.height)
		return nullptr;

	GpuTexture* result = new GpuTexture();
	result->texture.resize(image.width, image.height);
	result->texture.updateData(image.pixels);

	return result;
}

void destroyGpuTexture(GpuTexture* texture)
{
	delete texture;
}

hui::HTexture getGpuTextureHandle(GpuTexture* texture)
{
	return texture ? texture->texture.getHandle() : nullptr;
}
}
