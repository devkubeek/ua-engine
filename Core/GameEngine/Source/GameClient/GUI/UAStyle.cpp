// UA build: our own look of the menus, see UAStyle.h

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/UAStyle.h"
#include "GameClient/Display.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/Image.h"
#include "GameClient/Shell.h"

Bool UAStyle_on()
{
	static Bool s_on = FALSE;
	static Int s_tries = 5000;	// the pictures may be loaded later than the first call; a mod without them stops asking
	if (!s_on && s_tries > 0 && TheMappedImageCollection && TheDisplay)
	{
		--s_tries;
		s_on = TheMappedImageCollection->findImageByName("UA_MenuMain") != nullptr;
	}
	return s_on;
}

Color UAStyle_color( Color color )
{
	if (!UAStyle_on())
		return color;
	UnsignedByte r, g, b, a;
	GameGetColorComponents(color, &r, &g, &b, &a);
	if ((Int)b < (Int)r + 30 || (Int)b < (Int)g + 30)
		return color;
	return GameMakeColor((UnsignedByte)(159 * b / 255), (UnsignedByte)(179 * b / 255), (UnsignedByte)(122 * b / 255), a);
}

static Color uaMix( Int r, Int g, Int b, Int a, UnsignedByte alpha )
{
	return GameMakeColor((UnsignedByte)r, (UnsignedByte)g, (UnsignedByte)b, (UnsignedByte)(a * alpha / 255));
}

static Real uaLine()
{
	const Int h = TheDisplay->getHeight();
	return h > 1080 ? (Real)(h / 720) : 1.0f;
}

static void uaBox( Int x0, Int y0, Int x1, Int y1, Color fill, Color border )
{
	if (x1 <= x0 || y1 <= y0)
		return;
	TheDisplay->drawFillRect(x0, y0, x1 - x0, y1 - y0, fill);
	TheDisplay->drawOpenRect(x0, y0, x1 - x0, y1 - y0, uaLine(), border);
}

void UAStyle_button( Int x0, Int y0, Int x1, Int y1, UAStyleState state, Bool primary, UnsignedByte alpha )
{
	switch (state)
	{
		case UASTYLE_DISABLED:
			uaBox(x0, y0, x1, y1, uaMix(16, 20, 13, 150, alpha), uaMix(44, 51, 37, 255, alpha));
			break;
		case UASTYLE_HILITE:
			if (primary)
				uaBox(x0, y0, x1, y1, uaMix(255, 205, 105, 255, alpha), uaMix(255, 226, 160, 255, alpha));
			else
				uaBox(x0, y0, x1, y1, uaMix(72, 84, 50, 235, alpha), uaMix(242, 181, 58, 255, alpha));
			break;
		case UASTYLE_PUSHED:
			if (primary)
				uaBox(x0, y0, x1, y1, uaMix(206, 150, 40, 255, alpha), uaMix(255, 210, 122, 255, alpha));
			else
				uaBox(x0, y0, x1, y1, uaMix(98, 80, 30, 240, alpha), uaMix(242, 181, 58, 255, alpha));
			break;
		default:
			if (primary)
				uaBox(x0, y0, x1, y1, uaMix(242, 181, 58, 255, alpha), uaMix(255, 210, 122, 255, alpha));
			else
				uaBox(x0, y0, x1, y1, uaMix(30, 37, 24, 225, alpha), uaMix(110, 126, 82, 255, alpha));
			break;
	}
}

void UAStyle_field( Int x0, Int y0, Int x1, Int y1, UAStyleState state, UnsignedByte alpha )
{
	if (state == UASTYLE_DISABLED)
		uaBox(x0, y0, x1, y1, uaMix(12, 15, 10, 150, alpha), uaMix(44, 51, 37, 255, alpha));
	else
		uaBox(x0, y0, x1, y1, uaMix(8, 11, 6, 225, alpha), state == UASTYLE_NORMAL ? uaMix(86, 99, 66, 255, alpha) : uaMix(159, 179, 122, 255, alpha));
}

void UAStyle_row( Int x0, Int y0, Int x1, Int y1, Bool selected )
{
	TheDisplay->drawFillRect(x0, y0, x1 - x0, y1 - y0, selected ? GameMakeColor(242, 181, 58, 56) : GameMakeColor(159, 179, 122, 61));
	if (selected)	// the accent mark of the chosen row
		TheDisplay->drawFillRect(x0, y0, (Int)(3.0f * uaLine()), y1 - y0, GameMakeColor(242, 181, 58, 255));
}

void UAStyle_frame( Int x0, Int y0, Int x1, Int y1 )
{
	TheDisplay->drawOpenRect(x0, y0, x1 - x0, y1 - y0, uaLine(), GameMakeColor(110, 126, 82, 255));
}

Bool UAStyle_isPrimary( const AsciiString& windowName )
{
	// one per screen: the thing the player came here to do
	static const char *const MAIN[] = { ":ButtonStart", "LanLobbyMenu.wnd:ButtonJoin", ":ButtonAccept", ":ButtonLoad", ":ButtonLoadReplay",
		":ButtonLoadConfirm", ":ButtonSaveDescConfirm", ":ButtonReturn", ":ButtonContinue", "MessageBox.wnd:ButtonOk", "MessageBox.wnd:ButtonYes" };
	for (Int i = 0; i < ARRAY_SIZE(MAIN); ++i)
		if (windowName.endsWithNoCase(MAIN[i]))
			return TRUE;
	return FALSE;
}

void UAStyle_squareMap( GameWindow *map, GameWindow *label )
{
	if (!map || !UAStyle_on() || !TheShell || !TheShell->isShellActive())
		return;
	ICoord2D pos, size;
	map->winGetPosition(&pos.x, &pos.y);
	map->winGetSize(&size.x, &size.y);
	if (label)
	{
		ICoord2D labelPos;
		label->winGetPosition(&labelPos.x, &labelPos.y);
		if (labelPos.y < pos.y)
		{
			// a picture of the map needs no caption: the map takes its place
			GadgetStaticTextSetText(label, UnicodeString::TheEmptyString);
			size.y += pos.y - labelPos.y;
			pos.y = labelPos.y;
		}
	}
	const Int side = min(size.x, size.y);
	pos.x += (size.x - side) / 2;
	map->winSetPosition(pos.x, pos.y);
	map->winSetSize(side, side);
}

static Bool uaStarts( const char *name, const char *prefix )
{
	return strnicmp(name, prefix, strlen(prefix)) == 0;
}

static UAStyleState uaStateOf( const char *name )
{
	AsciiString n(name);
	n.toLower();
	if (strstr(n.str(), "disabled"))
		return UASTYLE_DISABLED;
	if (strstr(n.str(), "pushed") || strstr(n.str(), "selected"))
		return UASTYLE_PUSHED;
	if (strstr(n.str(), "hilite") || strstr(n.str(), "hilight"))
		return UASTYLE_HILITE;
	return UASTYLE_NORMAL;
}

// a filled triangle: dir -1 up, 1 down
static void uaTriangle( Int x0, Int y0, Int x1, Int y1, Int dir, Color color )
{
	const Int w = x1 - x0, h = y1 - y0;
	for (Int i = 0; i < h; ++i)
	{
		const Int part = (dir > 0) ? h - i : i + 1;
		const Int rowW = w * part / h;
		if (rowW > 0)
			TheDisplay->drawFillRect(x0 + (w - rowW) / 2, y0 + i, rowW, 1, color);
	}
}

static Color uaGlyphColor( UAStyleState state, UnsignedByte alpha )
{
	if (state == UASTYLE_DISABLED)
		return uaMix(70, 80, 56, 255, alpha);
	return (state == UASTYLE_NORMAL) ? uaMix(200, 212, 172, 255, alpha) : uaMix(242, 181, 58, 255, alpha);
}

Bool UAStyle_backdrop()
{
	const Image *map = TheMappedImageCollection ? TheMappedImageCollection->findImageByName("UA_MenuMap") : nullptr;
	if (!map)
		return FALSE;
	// 16:9, covers the screen and keeps to the right side, as in the main menu
	const Int w = TheDisplay->getWidth(), h = TheDisplay->getHeight();
	const Int mw = max(w, h * 16 / 9), mh = max(h, w * 9 / 16);
	TheDisplay->drawImage(map, w - mw, (h - mh) / 2, w, (h - mh) / 2 + mh);
	TheDisplay->drawFillRect(0, 0, w, h, GameMakeColor(5, 8, 5, 190));
	return TRUE;
}

Bool UAStyle_image( const Image *image, Int x0, Int y0, Int x1, Int y1, Color color )
{
	if (!image || !UAStyle_on())
		return FALSE;

	const AsciiString nameString = image->getName();
	const char *name = nameString.str();

	// quick way out for everything that is not a menu part
	switch (name[0])
	{
		case 'G': case 'A': case 'a': case 'B': case 'b': case 'C': case 'D': case 'd': case 'h': case 'l':
		case 'L': case 'M': case 'P': case 'R': case 'S': case 'T': case 'V':
			break;
		default:
			return FALSE;
	}

	UnsignedByte r, g, b, alpha;
	GameGetColorComponents(color, &r, &g, &b, &alpha);
	const Int w = x1 - x0, h = y1 - y0;

	if (uaStarts(name, "MainMenuBackdrop"))
	{
		if (UAStyle_backdrop())
			return TRUE;
		const Image *bg = TheMappedImageCollection->findImageByName("UA_MenuBg");
		if (!bg)
			return FALSE;
		TheDisplay->drawImage(bg, 0, 0, TheDisplay->getWidth(), TheDisplay->getHeight());
		return TRUE;
	}
	if (uaStarts(name, "MainMenuRuler"))
		return TRUE;	// the blue ruler over the whole screen: not in our look
	if (uaStarts(name, "Buttons-") || uaStarts(name, "PushButton"))
	{
		UAStyle_button(x0, y0, x1, y1, uaStateOf(name), FALSE, alpha);
		return TRUE;
	}
	if (uaStarts(name, "PlayerStart"))
	{
		const Image *ring = TheMappedImageCollection->findImageByName("UA_StartRing");
		if (!ring)
			return FALSE;
		TheDisplay->drawImage(ring, x0, y0, x1, y1, uaGlyphColor(uaStateOf(name), alpha));
		return TRUE;
	}
	if (uaStarts(name, "TextEntry"))
	{
		UAStyle_field(x0, y0, x1, y1, uaStateOf(name), alpha);
		return TRUE;
	}
	if (uaStarts(name, "VSliderUpButton") || uaStarts(name, "VSliderDownButton"))
	{
		const UAStyleState s = uaStateOf(name);
		UAStyle_field(x0, y0, x1, y1, s, alpha);
		const Int size = min(w, h) / 2;
		const Int cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
		uaTriangle(cx - size / 2, cy - size / 4, cx + size / 2, cy - size / 4 + max(2, size / 2), uaStarts(name, "VSliderUp") ? -1 : 1, uaGlyphColor(s, alpha));
		return TRUE;
	}
	if (uaStarts(name, "ScrollBarThumb") || uaStarts(name, "VsliderThumb"))
	{
		const UAStyleState s = uaStateOf(name);
		const Int pad = max(1, w / 5);
		TheDisplay->drawFillRect(x0 + pad, y0, w - 2 * pad, h, s == UASTYLE_NORMAL ? uaMix(110, 126, 82, 255, alpha) : uaGlyphColor(s, alpha));
		return TRUE;
	}
	if (uaStarts(name, "ReturnButton"))
	{
		const UAStyleState s = uaStateOf(name);
		UAStyle_button(x0, y0, x1, y1, s, FALSE, alpha);
		// a "send" arrow pointing right
		const Color c = uaGlyphColor(s, alpha);
		const Int len = w * 2 / 5, half = max(3, h / 5);
		const Int cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, bar = max(1, h / 14);
		TheDisplay->drawFillRect(cx - len / 2, cy - bar, len - half, bar * 2, c);
		for (Int i = 0; i < half; ++i)
			TheDisplay->drawFillRect(cx + len / 2 - half + i, cy - (half - i), 1, (half - i) * 2, c);
		return TRUE;
	}
	if (uaStarts(name, "Active-") || uaStarts(name, "Disabled-Checked") || uaStarts(name, "Disabled-Unchecked"))
	{
		const Bool off = uaStarts(name, "Disabled-");
		UAStyle_field(x0, y0, x1, y1, off ? UASTYLE_DISABLED : (uaStarts(name, "Active-HiLighted") ? UASTYLE_HILITE : UASTYLE_NORMAL), alpha);
		if (uaStarts(name, "Active-Checked") || uaStarts(name, "Disabled-Checked"))
		{
			const Int pad = max(2, w / 4);
			TheDisplay->drawFillRect(x0 + pad, y0 + pad, w - 2 * pad, h - 2 * pad, off ? uaMix(90, 84, 56, 255, alpha) : uaMix(242, 181, 58, 255, alpha));
		}
		return TRUE;
	}
	if (stricmp(name, "BlackSquare") == 0 && (w < TheDisplay->getWidth() || h < TheDisplay->getHeight()))
	{
		// the black boxes of the stock screens are our panels
		uaBox(x0, y0, x1, y1, uaMix(10, 14, 8, 224, alpha), uaMix(86, 99, 66, 255, alpha));
		return TRUE;
	}
	if (stricmp(name, "GeneralsLogo") == 0)
		return TRUE;	// the logo of the stock pause menu
	if (stricmp(name, "hilightedbox") == 0)
	{
		TheDisplay->drawFillRect(x0, y0, w, h, uaMix(159, 179, 122, 255, alpha));
		return TRUE;
	}
	if (stricmp(name, "dehilightedbox") == 0)
	{
		TheDisplay->drawFillRect(x0, y0, w, h, uaMix(44, 51, 37, 255, alpha));
		return TRUE;
	}
	if (stricmp(name, "linebox") == 0)
	{
		TheDisplay->drawOpenRect(x0, y0, w, h, uaLine(), uaMix(110, 126, 82, 255, alpha));
		return TRUE;
	}
	return FALSE;
}
