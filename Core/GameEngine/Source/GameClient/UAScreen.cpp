#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "GameClient/UAScreen.h"

#ifdef SAGE_USE_SDL3
#include <SDL3/SDL.h>
extern SDL_Window *TheSDL3Window;
#endif

Bool UAScreen_autoSize( Int *width, Int *height )
{
#if defined(SAGE_USE_SDL3) && !defined(__EMSCRIPTEN__)
	const SDL_DisplayID display = TheSDL3Window ? SDL_GetDisplayForWindow(TheSDL3Window) : SDL_GetPrimaryDisplay();
	const SDL_DisplayMode *const mode = display ? SDL_GetDesktopDisplayMode(display) : nullptr;
	if (!mode || mode->w <= 0 || mode->h <= 0)
		return FALSE;

	// real pixels: on Windows the scaling of the desktop is not in these numbers, on a Mac pixel_density brings them back
	const float density = mode->pixel_density > 0.0f ? mode->pixel_density : 1.0f;
	Int w = (Int)(mode->w * density + 0.5f);
	Int h = (Int)(mode->h * density + 0.5f);

	SDL_Rect usable;
	if (TheGlobalData->m_windowed && SDL_GetDisplayUsableBounds(display, &usable))
	{
		// a window leaves room for the bars of the system and for its own title
		w = (Int)(usable.w * density);
		h = (Int)((usable.h - 40) * density);
	}
#ifdef __APPLE__
	// A full screen window ends below the camera of a MacBook, and what is left there is exactly 16 to 10.
	else if (density > 1.0f && w * 10 < h * 16 && w * 2 > h * 3)
		h = w * 10 / 16;
#endif

	// A 5K or 6K desktop is drawn at half its pixels, each of ours covers exactly four of the screen.
	if (density >= 2.0f && w > 3840)
	{
		w /= 2;
		h /= 2;
	}

	// the interface is made for shapes from 4:3 to 16:9, like the list of sizes in the options
	// (1366 x 768 is a hair wider than 16:9 and stays as it is)
	if (w * 9 > (h + 4) * 16)
		w = h * 16 / 9;
	else if (w * 3 < h * 4)
		h = w * 3 / 4;
	w &= ~1;
	h &= ~1;
	if (w < DEFAULT_DISPLAY_WIDTH || h < DEFAULT_DISPLAY_HEIGHT)
		return FALSE;

	*width = w;
	*height = h;
	return TRUE;
#else
	return FALSE;
#endif
}
