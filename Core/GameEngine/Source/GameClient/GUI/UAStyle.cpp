// UA build: our own look of the menus, see UAStyle.h

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/UAStyle.h"
#include "GameClient/UAScenes.h"
#include "GameClient/Display.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/Image.h"
#include "GameClient/Mouse.h"
#include "GameClient/Shell.h"
#include "GameClient/WindowLayout.h"

Bool UAStyle_on()
{
	static Bool s_on = FALSE;
	static Int s_tries = 5000;	// the pictures may be loaded later than the first call; a mod without them stops asking
	if (!s_on && s_tries > 0 && TheMappedImageCollection && TheDisplay)
	{
		--s_tries;
		s_on = UAScene_has(UASCENE_DAWN) || TheMappedImageCollection->findImageByName("UA_MenuMain");	// the older picture too: a mod without the scenes keeps the own HUD, menus stand on a plain ground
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

// ------------------------------------------------------------------------------------------------
// The metal of tools/front/keys.py: three pixels for a unit of the design, KEYS_PAD clear pixels round it, corners of KEYS_CORNER
namespace
{
	const Real KEYS_UNIT = 3.0f, KEYS_PAD = 24.0f, KEYS_CORNER = 72.0f;

	const Image *metal( const char *name )
	{
		return TheMappedImageCollection ? TheMappedImageCollection->findImageByName(AsciiString(name)) : nullptr;
	}

	struct Piece { Real from, to, u0, u1; };		///< on the screen, and in the picture (u1 below u0: mirrored)

	/// One direction of a plate. A short side is cut out of the middle of the picture, a long one is repeated, every second time
	/// mirrored, so that the metal goes on without a seam and keeps its size.
	Int pieces( Real from, Real to, Real picture, Real k, Piece out[12] )
	{
		const Real length = to - from, corner = KEYS_CORNER * k, side = picture - 2.0f * KEYS_CORNER;
		const Real between = length - 2.0f * corner;
		Int n = 0;
		if (between <= side * k)
		{
			const Real middle = floorf((from + to) * 0.5f), half = min(picture * 0.5f, length * 0.5f / k);
			out[n++] = { from, middle, 0.0f, half };
			out[n++] = { middle, to, picture - half, picture };
			return n;
		}
		out[n++] = { from, floorf(from + corner), 0.0f, KEYS_CORNER };
		Int count = (Int)(between / (side * k));
		count = min(9, count | 1);
		const Real first = out[0].to, last = floorf(to - corner);
		for (Int i = 0; i < count; ++i)
		{
			const Real a = floorf(first + (last - first) * i / count), b = floorf(first + (last - first) * (i + 1) / count);
			out[n++] = { a, b, i & 1 ? picture - KEYS_CORNER : KEYS_CORNER, i & 1 ? KEYS_CORNER : picture - KEYS_CORNER };
		}
		out[n++] = { last, to, picture - KEYS_CORNER, picture };
		return n;
	}

	/// the plate lies on that box, its shadow or light round it. hollow: only the rim, the middle of the picture is clear
	/// whole: the body of a button, one height of the picture for every height of the box; its right half is the left one mirrored,
	/// with the right corner put on, so that no seam stands in the middle whatever the width (keys.py makes the corner fit)
	void drawMetal( const Image *image, Int x0, Int y0, Int x1, Int y1, Bool hollow, Bool whole, Color color, Display::DrawImageMode mode = Display::DRAW_IMAGE_ALPHA )
	{
		if (!image || x1 <= x0 || y1 <= y0)
			return;
		static std::map<const Image *, Image *> s_part;			// the display wants a picture for each piece: one for all of a sheet
		Image *&part = s_part[image];
		if (!part)
		{
			part = newInstance(Image);
			part->setName(image->getName());
			part->setFilename(image->getFilename());
			part->setTextureWidth(image->getTextureSize()->x);
			part->setTextureHeight(image->getTextureSize()->y);
			part->setStatus(image->getStatus());
		}
		const Real w = (Real)image->getImageWidth(), h = (Real)image->getImageHeight(), k = uakit::scale() / KEYS_UNIT;
		const Real kv = whole ? (y1 - y0) / (h - 2.0f * KEYS_PAD) : k, pad = floorf(KEYS_PAD * k + 0.5f), padV = floorf(KEYS_PAD * kv + 0.5f);
		Piece across[12], down[12];
		Int columns;
		if (whole)
		{
			const Real from = x0 - pad, to = x1 + pad, corner = min(KEYS_CORNER * k, (to - from) * 0.5f), last = floorf(to - corner), middle = floorf((from + to) * 0.5f);
			const Real wide = min(1.0f, (to - from) * 0.5f / (KEYS_CORNER * k)) * KEYS_CORNER, half = min(w - KEYS_CORNER, max(wide, (middle - from) / k));
			across[0] = { from, middle, 0.0f, half };
			across[1] = { middle, last, half, wide };
			across[2] = { last, to, w - wide, w };
			columns = 3;
		}
		else
			columns = pieces(x0 - pad, x1 + pad, w, k, across);
		Int rows = 1;
		if (whole)
			down[0] = { y0 - padV, y1 + padV, 0.0f, h };
		else
			rows = pieces(y0 - pad, y1 + pad, h, k, down);
		const Region2D all = *image->getUV();
		const Real u = (all.hi.x - all.lo.x) / w, v = (all.hi.y - all.lo.y) / h;
		for (Int r = 0; r < rows; ++r)
			for (Int c = 0; c < columns; ++c)
			{
				if (hollow && r > 0 && r < rows - 1 && c > 0 && c < columns - 1)
					continue;
				if (across[c].to <= across[c].from || down[r].to <= down[r].from)
					continue;
				Region2D uv;
				uv.lo.x = all.lo.x + across[c].u0 * u; uv.hi.x = all.lo.x + across[c].u1 * u;
				uv.lo.y = all.lo.y + down[r].u0 * v; uv.hi.y = all.lo.y + down[r].u1 * v;
				part->setUV(&uv);
				TheDisplay->drawImage(part, (Int)across[c].from, (Int)down[r].from, (Int)across[c].to, (Int)down[r].to, color, mode);
			}
	}

	Color grey( Real light, Int alpha )
	{
		const Int v = (Int)(255.0f * min(1.0f, light));
		return GameMakeColor(v, v, v, max(0, min(255, alpha)));
	}

	/// a small thing, such as the box of a check mark, gets less of the light, it would be full of it
	Real lightOf( Int w, Int h ) { return min(1.0f, min(w, h) / (34.0f * uakit::scale())); }

	void drawEdge( Int x0, Int y0, Int x1, Int y1, Real on, Bool chosen, Int alpha )
	{
		const Image *iron = metal("UA_KEdge"), *brass = metal("UA_KEdgeOn"), *light = metal("UA_KLight");
		if (!iron || !brass || !light)
		{
			TheDisplay->drawOpenRect(x0, y0, x1 - x0, y1 - y0, uaLine(), chosen || on > 0.5f ? uaMix(242, 181, 58, 255, alpha) : uaMix(86, 99, 66, 255, alpha));
			return;
		}
		const Real warm = chosen ? 1.0f : on;
		if (warm < 1.0f)
			drawMetal(iron, x0, y0, x1, y1, TRUE, FALSE, grey(0.80f, alpha));
		const Real glow = (chosen ? 0.45f + 0.35f * on : on) * lightOf(x1 - x0, y1 - y0);
		if (glow > 0.02f)
			drawMetal(light, x0, y0, x1, y1, FALSE, FALSE, grey(1.0f, (Int)(alpha * glow)));
		if (warm > 0.02f)
			drawMetal(brass, x0, y0, x1, y1, TRUE, FALSE, grey(chosen ? 1.0f : 0.92f, (Int)(alpha * warm * (chosen ? 1.0f : 0.82f))));
	}

	void drawPlate( Int x0, Int y0, Int x1, Int y1, Real on, uakit::PlateKind kind, Bool pressed, Int alpha )
	{
		const Image *body = metal(kind == uakit::GOLD ? "UA_KGold" : "UA_KKey"), *light = metal("UA_KLight"), *brass = metal("UA_KEdgeOn");
		if (!body || !light || !brass)
		{
			const Color ground = kind == uakit::SHUT ? uaMix(16, 20, 13, 150, alpha) : kind == uakit::GOLD ? uaMix(242 + (Int)(13 * on), 181 + (Int)(24 * on), 58 + (Int)(47 * on), 255, alpha) :
				uaMix(30 + (Int)(42 * on), 37 + (Int)(47 * on), 24 + (Int)(26 * on), 235, alpha);
			uaBox(x0, y0, x1, y1, ground, kind == uakit::SHUT ? uaMix(44, 51, 37, 255, alpha) : on > 0.5f || kind == uakit::GOLD ? uaMix(242, 181, 58, 255, alpha) : uaMix(110, 126, 82, 255, alpha));
			return;
		}
		if (kind == uakit::SHUT)
		{
			drawMetal(body, x0, y0, x1, y1, FALSE, TRUE, grey(0.50f, alpha * 150 / 255));
			return;
		}
		const Real base = kind == uakit::GOLD ? 0.88f + 0.12f * on : 0.74f + 0.26f * on;
		drawMetal(body, x0, y0, x1, y1, FALSE, TRUE, grey(pressed ? base * 0.80f : base, alpha));
		if (on <= 0.02f)
			return;
		drawMetal(light, x0, y0, x1, y1, FALSE, FALSE, grey(1.0f, (Int)(alpha * on * (pressed ? 0.45f : kind == uakit::GOLD ? 0.60f : 0.85f))));
		if (kind == uakit::DARK)
			drawMetal(brass, x0, y0, x1, y1, TRUE, FALSE, grey(pressed ? 0.80f : 0.95f, (Int)(alpha * on * 0.85f)));
	}

	void drawRowLight( Int x0, Int y0, Int x1, Int y1, Real on, Bool chosen )
	{
		const Image *sweep = metal("UA_KSweep");
		const Real strength = chosen ? 0.88f : on * 0.70f;
		if (strength > 0.02f && sweep)
			TheDisplay->drawImage(sweep, x0, y0, x1, y1, grey(1.0f, (Int)(255 * strength)));
		else if (strength > 0.02f)
			TheDisplay->drawFillRect(x0, y0, x1 - x0, y1 - y0, chosen ? GameMakeColor(242, 181, 58, 56) : GameMakeColor(159, 179, 122, (Int)(61 * on)));
		if (chosen)
			TheDisplay->drawFillRect(x0, y0, max(2, uakit::px(4.0f)), y1 - y0, GameMakeColor(242, 181, 58, 255));
	}

	/// the soft change of a button of the stock menus, which knows only its state: told apart by its place
	Real glowAt( Int x0, Int y0, Bool on )
	{
		char key[32];
		snprintf(key, sizeof(key), "at%d_%d", x0, y0);
		return uakit::glow(key, on);
	}
}

namespace uakit
{
	namespace
	{
		struct Spot { Int x0, y0, x1, y1; };
		Spot spot( Real x, Real y, Real w, Real h ) { return { left() + px(x), top() + px(y), left() + px(x + w), top() + px(y + h) }; }
	}

	Bool isPressed( Real x, Real y, Real w, Real h )
	{
		return isOver(x, y, w, h) && (TheMouse->getMouseStatus()->leftState == MBS_Down || TheMouse->getMouseStatus()->leftState == MBS_DoubleClick);
	}

	Real plate( Real x, Real y, Real w, Real h, Real on, PlateKind kind, Int alpha )
	{
		const Bool pressed = kind != SHUT && on > 0.3f && isPressed(x, y, w, h);
		const Real drop = pressed ? 1.5f : 0.0f;
		const Spot s = spot(x, y + drop, w, h);
		drawPlate(s.x0, s.y0, s.x1, s.y1, on, kind, pressed, alpha);
		return drop;
	}

	void edge( Real x, Real y, Real w, Real h, Real on, Bool chosen, Int alpha )
	{
		const Spot s = spot(x, y, w, h);
		drawEdge(s.x0, s.y0, s.x1, s.y1, on, chosen, alpha);
	}

	void panel( Real x, Real y, Real w, Real h, Color color, Real on, Bool chosen )
	{
		fill(x + 1.0f, y + 1.0f, w - 2.0f, h - 2.0f, color);
		edge(x, y, w, h, on, chosen);
	}

	void rowLight( Real x, Real y, Real w, Real h, Real on, Bool chosen )
	{
		const Spot s = spot(x, y, w, h);
		drawRowLight(s.x0, s.y0, s.x1, s.y1, on, chosen);
	}
}

void UAStyle_button( Int x0, Int y0, Int x1, Int y1, UAStyleState state, Bool primary, UnsignedByte alpha )
{
	const Real on = glowAt(x0, y0, state == UASTYLE_HILITE || state == UASTYLE_PUSHED);
	drawPlate(x0, y0, x1, y1, on, state == UASTYLE_DISABLED ? uakit::SHUT : primary ? uakit::GOLD : uakit::DARK, state == UASTYLE_PUSHED, alpha);
}

void UAStyle_field( Int x0, Int y0, Int x1, Int y1, UAStyleState state, UnsignedByte alpha )
{
	const Bool shut = state == UASTYLE_DISABLED;
	TheDisplay->drawFillRect(x0 + 1, y0 + 1, x1 - x0 - 2, y1 - y0 - 2, shut ? uaMix(12, 15, 10, 150, alpha) : uaMix(8, 11, 6, 225, alpha));
	drawEdge(x0, y0, x1, y1, shut ? 0.0f : 0.55f * glowAt(x0, y0, state != UASTYLE_NORMAL), FALSE, shut ? alpha * 110 / 255 : alpha);
}

void UAStyle_row( Int x0, Int y0, Int x1, Int y1, Bool selected )
{
	drawRowLight(x0, y0, x1, y1, 1.0f, selected);
}

void UAStyle_frame( Int x0, Int y0, Int x1, Int y1 )
{
	drawEdge(x0, y0, x1, y1, 0.0f, FALSE, 255);
}

void UAStyle_edge( Int x0, Int y0, Int x1, Int y1, Real on, Bool chosen, UnsignedByte alpha )
{
	drawEdge(x0, y0, x1, y1, on, chosen, alpha);
}

Bool UAStyle_isPrimary( const AsciiString& windowName )
{
	// one per screen: the thing the player came here to do
	static const char *const MAIN[] = { ":ButtonStart", "LanLobbyMenu.wnd:ButtonHost", "NetworkDirectConnect.wnd:ButtonJoin", ":ButtonAccept", "PopupSaveLoad.wnd:ButtonSave", ":ButtonLoadReplay",
		":ButtonLoadCancel", ":ButtonOverwriteCancel", ":ButtonSaveDescConfirm", ":ButtonReturn", ":ButtonContinue", "MessageBox.wnd:ButtonOk", "MessageBox.wnd:ButtonNo", ":ButtonDeleteCancel" };
	for (Int i = 0; i < ARRAY_SIZE(MAIN); ++i)
		if (windowName.endsWithNoCase(MAIN[i]))
			return TRUE;
	return windowName.compareNoCase("SaveLoad.wnd:ButtonLoad") == 0;		// in a match the yellow one saves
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
	// the bunker with the map belongs to the game with friends, everything else stays in the field of the main screen
	const WindowLayout *page = TheShell ? TheShell->top() : nullptr;
	const Bool friends = page && strstr(page->getFilename().str(), "Lan") != nullptr && UAScene_has(UASCENE_BUNKER);
	if (!UAScene_draw(friends ? UASCENE_BUNKER : UASCENE_DAWN))
		return FALSE;
	TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), GameMakeColor(5, 8, 5, friends ? 120 : 165));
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
		return UAStyle_backdrop();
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
		if (TheShell && s == UASTYLE_NORMAL)
			return TRUE;		// the wheel and the bar are enough, the arrow shows up under the pointer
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
		TheDisplay->drawFillRect(x0 + 1, y0 + 1, w - 2, h - 2, uaMix(10, 14, 8, 224, alpha));
		drawEdge(x0, y0, x1, y1, 0.0f, FALSE, alpha);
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
		drawEdge(x0, y0, x1, y1, 0.0f, FALSE, alpha);
		return TRUE;
	}
	return FALSE;
}
