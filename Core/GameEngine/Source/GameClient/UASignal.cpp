// UA build, Rubizh map: the wheel of quick signals.
// Hold the key left of 1 or press the mouse wheel (or the key chosen in the settings): six signals stand round the pointer. Move towards one, let go, and
// the friends see a mark at the place where the pointer was, on the minimap too, and hear a short sound. A quick tap
// says "look here". Back in the middle, Escape or another mouse button: nothing is sent.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Radar.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Keyboard.h"
#include "GameClient/Mouse.h"
#include "GameClient/Shell.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAHudLayout.h"
#include "GameClient/UALang.h"
#include "GameClient/UASettings.h"
#include "GameClient/UASignal.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UACoalition.h"

namespace
{
	enum { SECTORS = 6, TAP = 250, LONGEST = 10000, SHOWN = 6000, FADE = 600, RISE = 140 };	// milliseconds
	// sizes on a screen of 1920x1080
	const Real OUTER = 222.0f, INNER = 74.0f, DEAD = 34.0f;

	const Color PLATE = GameMakeColor(10, 14, 8, 224), EDGE = GameMakeColor(110, 126, 82, 255), SOFT = GameMakeColor(86, 98, 74, 255);
	const Color AMBER = GameMakeColor(242, 181, 58, 255), INK = GameMakeColor(23, 20, 10, 255), WORDS = GameMakeColor(239, 236, 226, 255);
	const Color FRIEND = GameMakeColor(78, 138, 240, 255), FRIEND_WORDS = GameMakeColor(169, 201, 255, 255), SECOND = GameMakeColor(185, 192, 171, 255);
	const Color DANGER = GameMakeColor(224, 96, 78, 255);

	/// lines of a picture on a field of 24 x 24
	struct Stroke { Real x0, y0, x1, y1; };
	const Stroke LOOK[] = { { 12, 4, 12, 14 }, { 12, 18, 12, 20.5f } };
	const Stroke ATTACK[] = { { 8, 5, 16, 5 }, { 16, 5, 19, 8 }, { 19, 8, 19, 16 }, { 19, 16, 16, 19 }, { 16, 19, 8, 19 }, { 8, 19, 5, 16 }, { 5, 16, 5, 8 }, { 5, 8, 8, 5 },
		{ 12, 2, 12, 9 }, { 12, 15, 12, 22 }, { 2, 12, 9, 12 }, { 15, 12, 22, 12 } };
	const Stroke COMING[] = { { 4, 5, 11, 12 }, { 11, 12, 4, 19 }, { 12, 5, 19, 12 }, { 19, 12, 12, 19 } };
	const Stroke GATHER[] = { { 7, 3, 12, 8 }, { 12, 8, 17, 3 }, { 7, 21, 12, 16 }, { 12, 16, 17, 21 }, { 3, 7, 8, 12 }, { 8, 12, 3, 17 }, { 21, 7, 16, 12 }, { 16, 12, 21, 17 } };
	const Stroke BACK[] = { { 9, 3, 4, 8 }, { 4, 8, 9, 13 }, { 4, 8, 16, 8 }, { 16, 8, 20, 12 }, { 20, 12, 20, 15 }, { 20, 15, 16, 19 }, { 16, 19, 7, 19 } };
	const Stroke CAREFUL[] = { { 12, 3, 22, 20 }, { 22, 20, 2, 20 }, { 2, 20, 12, 3 }, { 12, 9, 12, 14 }, { 12, 16, 12, 17.5f } };
	const Stroke HELP[] = { { 4, 5, 12, 2 }, { 12, 2, 20, 5 }, { 20, 5, 20, 13 }, { 20, 13, 12, 22 }, { 12, 22, 4, 13 }, { 4, 13, 4, 5 }, { 12, 7, 12, 15 }, { 8, 11, 16, 11 } };
	struct Icon { const Stroke *lines; Int count; };
#define UA_ICON(a) { a, (Int)ARRAY_SIZE(a) }
	const Icon ICONS[UASIGNAL_COUNT] = { UA_ICON(LOOK), UA_ICON(ATTACK), UA_ICON(COMING), UA_ICON(GATHER), UA_ICON(BACK), UA_ICON(CAREFUL), UA_ICON(HELP) };
#undef UA_ICON

	const WideChar *words( Int kind )
	{
		switch (kind)
		{
			case UASIGNAL_ATTACK: return UA_T(L"\u0410\u0442\u0430\u043a\u0443\u0454\u043c\u043e \u0442\u0443\u0442", L"Attack here");
			case UASIGNAL_COMING: return UA_T(L"\u0406\u0434\u0443", L"On my way");
			case UASIGNAL_GATHER: return UA_T(L"\u0417\u0431\u0438\u0440\u0430\u0454\u043c\u043e\u0441\u044c", L"Gather here");
			case UASIGNAL_BACK: return UA_T(L"\u0412\u0456\u0434\u0445\u043e\u0434\u044c", L"Fall back");
			case UASIGNAL_CAREFUL: return UA_T(L"\u041e\u0431\u0435\u0440\u0435\u0436\u043d\u043e", L"Careful");
			case UASIGNAL_HELP: return UA_T(L"\u0414\u043e\u043f\u043e\u043c\u043e\u0436\u0438", L"Help me");
			default: return UA_T(L"\u0423\u0432\u0430\u0433\u0430", L"Look here");
		}
	}

	Bool urgent( Int kind ) { return kind == UASIGNAL_BACK || kind == UASIGNAL_CAREFUL || kind == UASIGNAL_HELP; }

	enum { TXT_CENTRE = SECTORS, TXT_MARK, TXT_NAME = TXT_MARK + MAX_PLAYER_COUNT, TXT_COUNT = TXT_NAME + MAX_PLAYER_COUNT };
	DisplayString *s_text[TXT_COUNT] = {};

	struct Shown { Int kind; UnsignedInt since; Coord3D at; UnicodeString name; Color colour; Bool own; };
	Shown s_marks[MAX_PLAYER_COUNT] = {};						///< the last signal of every player, since 0 = none

	Bool s_open = FALSE, s_byKey = FALSE, s_moved = FALSE, s_keyHeld = FALSE, s_eatLeft = FALSE, s_eatRight = FALSE, s_eatMiddle = FALSE;
	Int s_heldKey = KEY_NONE;										///< the key that opened the wheel, it alone can let it go
	ICoord2D s_at = { 0, 0 };										///< the pointer when the wheel opened
	UnsignedInt s_since = 0;
	Coord3D s_where;

	const Player *me()
	{
		const Player *p = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		return TheGameLogic && TheGameLogic->isInGame() && UACoalition_on(p) ? p : nullptr;
	}

	Color faded( Color c, Real part )
	{
		UnsignedByte r, g, b, a;
		GameGetColorComponents(c, &r, &g, &b, &a);
		return GameMakeColor(r, g, b, (Int)(a * part));
	}

	void play( const char *name )
	{
		AudioEventRTS sound(name);
		if (TheAudio)
			TheAudio->addAudioEvent(&sound);
	}

	DisplayString *text( Int slot, const UnicodeString& t, Real size, Bool bold )
	{
		if (!s_text[slot])
			s_text[slot] = TheDisplayStringManager->newDisplayString();
		const Int points = max(8, (Int)(size * 0.75f * UAHud_scale() + 0.5f));
		GameFont *font = TheFontLibrary->getFont(AsciiString(bold ? "UAInterBold" : "UAInter"), points, FALSE);
		if (!font)
			font = TheFontLibrary->getFont(AsciiString("Arial"), points, bold);
		if (font && s_text[slot]->getFont() != font)
			s_text[slot]->setFont(font);
		if (s_text[slot]->getText().compare(t) != 0)
			s_text[slot]->setText(t);
		return s_text[slot];
	}

	void centred( Int slot, const UnicodeString& t, Real size, Int x, Int y, Color c, Bool shadow )
	{
		DisplayString *d = text(slot, t, size, TRUE);
		Int w = 0, h = 0;
		d->getSize(&w, &h);
		d->draw(x - w / 2, y - h / 2, c, shadow ? GameMakeColor(0, 0, 0, 200) : GameMakeColor(0, 0, 0, 0));
	}

	void icon( Int kind, Int x, Int y, Real size, Color c )
	{
		const Real k = size / 24.0f, wide = max(1.5f, 2.2f * k);
		const Icon& p = ICONS[kind];
		for (Int i = 0; i < p.count; ++i)
			TheDisplay->drawLine(x + (Int)floorf((p.lines[i].x0 - 12.0f) * k + 0.5f), y + (Int)floorf((p.lines[i].y0 - 12.0f) * k + 0.5f),
				x + (Int)floorf((p.lines[i].x1 - 12.0f) * k + 0.5f), y + (Int)floorf((p.lines[i].y1 - 12.0f) * k + 0.5f), wide, c);
	}

	ICoord2D corner( const ICoord2D& c, Real size, Int i )
	{
		const Real a = (-120.0f + 60.0f * i) * PI / 180.0f;
		ICoord2D p;
		p.x = c.x + (Int)floorf(cosf(a) * size + 0.5f);
		p.y = c.y + (Int)floorf(sinf(a) * size + 0.5f);
		return p;
	}

	void outline( const ICoord2D *p, Int n, Real wide, Color c )
	{
		for (Int i = 0; i < n; ++i)
			TheDisplay->drawLine(p[i].x, p[i].y, p[(i + 1) % n].x, p[(i + 1) % n].y, wide, c);
	}

	/// 0..5 clockwise from the top, -1 = the middle
	Int sector( const ICoord2D& mouse )
	{
		const Real dx = (Real)(mouse.x - s_at.x), dy = (Real)(mouse.y - s_at.y);
		if (sqrtf(dx * dx + dy * dy) < DEAD * UAHud_scale())
			return -1;
		const Real a = atan2f(dy, dx) * 180.0f / PI + 120.0f;	// the top sector begins at -120 degrees
		return (Int)floorf((a < 0.0f ? a + 360.0f : a) / 60.0f) % SECTORS;
	}

	Bool typing()
	{
		GameWindow *focus = TheWindowManager ? TheWindowManager->winGetFocus() : nullptr;
		return focus && BitIsSet(focus->winGetStyle(), GWS_ENTRY_FIELD);
	}

	/// the ground under the pointer, on the map or on the minimap
	Bool placeAt( const ICoord2D& mouse, Coord3D *out )
	{
		GameWindow *window = TheWindowManager->getWindowUnderCursor(mouse.x, mouse.y);
		if (window && TheRadar->isRadarWindow(window))
		{
			ICoord2D pixel, radar;
			window->winGetScreenPosition(&pixel.x, &pixel.y);
			pixel.x = mouse.x - pixel.x;
			pixel.y = mouse.y - pixel.y;
			return TheRadar->localPixelToRadar(&pixel, &radar) && TheRadar->radarToWorld(&radar, out);
		}
		return !window && TheTacticalView->screenToTerrain(&mouse, out);
	}

	Bool begin( const ICoord2D& mouse, Bool byKey )
	{
		const Player *player = me();
		if (s_open || !player || !UAHud_on() || !TheTacticalView || !TheRadar || !TheWindowManager || (TheShell && TheShell->isShellActive())
			|| !TheInGameUI || !TheInGameUI->getInputEnabled() || TheInGameUI->isQuitMenuVisible() || typing())
			return FALSE;
		if (!placeAt(mouse, &s_where))
			return FALSE;
		s_open = TRUE;
		s_byKey = byKey;
		s_moved = FALSE;
		s_at = mouse;
		s_since = timeGetTime();
		return TRUE;
	}

	void finish( const ICoord2D& mouse )
	{
		if (!s_open)
			return;
		s_open = FALSE;
		const Int which = sector(mouse);
		if (which < 0 && (s_moved || timeGetTime() - s_since > TAP))
			return;
		if (UACoalition_signalWait(me()) > 0)
			play("GUIClickDisabled");
		else
			UASignal_send(which < 0 ? UASIGNAL_LOOK : UASIGNAL_ATTACK + which, s_where);
	}

	void drawWheel()
	{
		if (!s_open)
			return;
		const UnsignedInt age = timeGetTime() - s_since;
		if (age > LONGEST || !me() || !TheMouse || !TheMouse->getMouseStatus())		// the release got lost with the window
		{
			s_open = FALSE;
			return;
		}
		const ICoord2D mouse = TheMouse->getMouseStatus()->pos;
		const Int chosen = sector(mouse);
		if (chosen >= 0)
			s_moved = TRUE;
		if (!s_moved && age < TAP / 2)
			return;																// a tap shows no wheel
		const Real k = UAHud_scale(), grow = 0.86f + 0.14f * min(1.0f, (Real)age / (TAP / 2 + 120));
		const Int wide = TheDisplay->getWidth(), high = TheDisplay->getHeight(), edge = (Int)((OUTER + 14.0f) * k);
		ICoord2D c;
		c.x = max(edge, min(wide - edge, s_at.x));
		c.y = max((Int)(edge * 0.88f), min(high - (Int)(edge * 0.88f), s_at.y));
		const Int wait = UACoalition_signalWait(me());

		TheDisplay->beginBatch();
		for (Int i = 0; i < SECTORS; ++i)
		{
			const Bool on = i == chosen && wait == 0;
			const Real a = (-90.0f + 60.0f * i) * PI / 180.0f, push = (on ? 9.0f : 4.0f) * k;
			ICoord2D o;
			o.x = c.x + (Int)floorf(cosf(a) * push + 0.5f);
			o.y = c.y + (Int)floorf(sinf(a) * push + 0.5f);
			const ICoord2D p[4] = { corner(o, OUTER * k * grow, i), corner(o, OUTER * k * grow, i + 1), corner(o, INNER * k, i + 1), corner(o, INNER * k, i) };
			const Color plate = on ? AMBER : PLATE;
			TheDisplay->uaDrawTriangle(p[0], p[1], p[2], plate);
			TheDisplay->uaDrawTriangle(p[0], p[2], p[3], plate);
			outline(p, 4, max(1.0f, k), on ? AMBER : EDGE);
		}
		// the middle: letting go here sends nothing
		ICoord2D hex[6];
		for (Int i = 0; i < 6; ++i)
			hex[i] = corner(c, (INNER - 10.0f) * k, i);
		for (Int i = 1; i < 5; ++i)
			TheDisplay->uaDrawTriangle(hex[0], hex[i], hex[i + 1], PLATE);
		outline(hex, 6, max(1.0f, k), chosen < 0 ? AMBER : SOFT);
		TheDisplay->endBatch();

		for (Int i = 0; i < SECTORS; ++i)
		{
			const Bool on = i == chosen && wait == 0;
			const Real a = (-90.0f + 60.0f * i) * PI / 180.0f, far_ = (OUTER * grow + INNER) * 0.5f * 0.866f * k + (on ? 9.0f : 4.0f) * k;
			const Int x = c.x + (Int)(cosf(a) * far_ * 1.03f), y = c.y + (Int)(sinf(a) * far_);
			const Color ink = on ? INK : wait > 0 ? faded(WORDS, 0.35f) : WORDS;
			const Int lower = i == 0 || i == 2 || i == 4 ? -1 : 1;		// the words stand where the sector is wider
			icon(UASIGNAL_ATTACK + i, x, y - (Int)(lower * 17 * k), 38.0f * k, ink);
			centred(i, UnicodeString(words(UASIGNAL_ATTACK + i)), 21.0f, x, y + (Int)(lower * 20 * k), ink, !on);
		}
		if (wait > 0)
		{
			UnicodeString t;
			t.format(UA_T(L"%d \u0441", L"%d s"), (wait + LOGICFRAMES_PER_SECOND - 1) / LOGICFRAMES_PER_SECOND);
			centred(TXT_CENTRE, t, 24.0f, c.x, c.y, WORDS, TRUE);
		}
		else if (chosen < 0)
		{
			const Int s = (Int)(12 * k);
			TheDisplay->drawLine(c.x - s, c.y - s, c.x + s, c.y + s, max(1.5f, 2.5f * k), SECOND);
			TheDisplay->drawLine(c.x - s, c.y + s, c.x + s, c.y - s, max(1.5f, 2.5f * k), SECOND);
		}
		else
			icon(UASIGNAL_ATTACK + chosen, c.x, c.y, 38.0f * k, AMBER);
	}

	/// a ring on the ground
	void ring( const Coord3D& at, Real size, Real wide, Color c )
	{
		ICoord2D p[6];
		for (Int i = 0; i < 6; ++i)
		{
			Coord3D w = at;
			w.x += cosf(i * PI / 3.0f) * size;
			w.y += sinf(i * PI / 3.0f) * size;
			w.z = TheTerrainLogic->getGroundHeight(w.x, w.y) + 2.0f;
			if (TheTacticalView->worldToScreenTriReturn(&w, &p[i]) != View::WTS_INSIDE_FRUSTUM)
				return;
		}
		outline(p, 6, wide, c);
	}

	std::vector<IRegion2D> s_taken;								///< plates of this picture

	/// moves a plate up or down until it covers no other one
	Int freeRow( Int x, Int y, Int w, Int h, Int step )
	{
		for (size_t i = 0, tries = 0; i < s_taken.size() && tries < MAX_PLAYER_COUNT; ++i)
		{
			const IRegion2D& r = s_taken[i];
			if (x < r.hi.x && x + w > r.lo.x && y < r.hi.y && y + h > r.lo.y)
			{
				y = step < 0 ? r.lo.y - h + step : r.hi.y + step;
				i = (size_t)-1;
				++tries;
			}
		}
		IRegion2D mine;
		mine.lo.x = x; mine.lo.y = y; mine.hi.x = x + w; mine.hi.y = y + h;
		s_taken.push_back(mine);
		return y;
	}

	/// the plate of a signal: over its place, or at the edge of the screen on the way there
	void drawMark( Int slot, Shown& m )
	{
		const UnsignedInt age = timeGetTime() - m.since;
		if (age > SHOWN)
		{
			m.since = 0;
			return;
		}
		const Real k = UAHud_scale(), seen = min(1.0f, (Real)(SHOWN - age) / FADE), up = min(1.0f, (Real)age / RISE);
		const Color edge = faded(m.own ? AMBER : FRIEND, seen);
		DisplayString *first = text(TXT_MARK + slot, UnicodeString(words(m.kind)), 22.0f, TRUE), *second = text(TXT_NAME + slot, m.name, 21.0f, FALSE);
		Int w1 = 0, h1 = 0, w2 = 0, h2 = 0;
		first->getSize(&w1, &h1);
		second->getSize(&w2, &h2);
		const Int h = (Int)(62 * k), w = h + max(w1, w2) + (Int)(16 * k), gap = (Int)(74 * k * up);

		const Int left = (Int)(42 * k), right = (Int)TheDisplay->getWidth() - left, top = (Int)(150 * k), floor_ = (Int)(TheDisplay->getHeight() - (1080.0f - 726.0f) * k);
		ICoord2D s;
		const View::WorldToScreenReturn how = TheTacticalView->worldToScreenTriReturn(&m.at, &s);
		Bool inside = how == View::WTS_INSIDE_FRUSTUM && s.x > left && s.x < right && s.y > top / 2 && s.y < floor_ + (Int)(100 * k);
		Int x, y;
		if (inside)
		{
			const Real wave = (Real)(age % 1200) / 1200.0f;
			ring(m.at, 26.0f, max(1.5f, 3.0f * k), edge);
			if (age < 3600)
				ring(m.at, 26.0f + 46.0f * wave, max(1.0f, 2.0f * k), faded(edge, 1.0f - wave));
			x = max(left, min(right - w, s.x - h / 2));
			const Bool above = s.y - gap - h >= top;		// near the upper edge the plate hangs below its place
			y = freeRow(x, above ? s.y - gap - h : s.y + gap, w, h, (Int)((above ? -6 : 6) * k));
			TheDisplay->drawLine(s.x, above ? y + h : y, s.x, s.y, max(1.5f, 2.0f * k), edge);
		}
		else
		{
			// the way over the ground, turned as the camera is; the middle of the screen is the start
			const Coord3D eye = TheTacticalView->getPosition();
			const Real a = TheTacticalView->getAngle(), wx = m.at.x - eye.x, wy = m.at.y - eye.y;
			const Real dx = wx * cosf(a) + wy * sinf(a), dy = wx * sinf(a) - wy * cosf(a);
			const Real cx = (left + right) * 0.5f, cy = (top + floor_) * 0.5f, hx = (right - left - w) * 0.5f, hy = (floor_ - top - h) * 0.5f;
			const Real t = min(hx / max(0.01f, fabsf(dx)), hy / max(0.01f, fabsf(dy)));
			const Real px = cx + dx * t, py = cy + dy * t;
			x = (Int)px - w / 2;
			y = freeRow(x, (Int)py - h / 2, w, h, (Int)((py < cy ? 6 : -6) * k));
			// a point beyond the side that it leaves through
			const Bool side = hx / max(0.01f, fabsf(dx)) < hy / max(0.01f, fabsf(dy));
			const Int b = (Int)((age / 300 % 2 ? 22 : 17) * k), sx = dx < 0.0f ? -1 : 1, sy = dy < 0.0f ? -1 : 1;
			ICoord2D p[3];
			p[0].x = side ? (Int)px + sx * (w / 2 + (Int)(4 * k) + b) : (Int)px;
			p[0].y = side ? (Int)py : (Int)py + sy * (h / 2 + (Int)(4 * k) + b);
			p[1].x = side ? (Int)px + sx * (w / 2 + (Int)(4 * k)) : (Int)px - sy * b;
			p[1].y = side ? (Int)py + sx * b : (Int)py + sy * (h / 2 + (Int)(4 * k));
			p[2].x = side ? p[1].x : (Int)px + sy * b;
			p[2].y = side ? (Int)py - sx * b : p[1].y;
			TheDisplay->uaDrawTriangle(p[0], p[1], p[2], edge);
		}
		TheDisplay->drawFillRect(x, y, w, h, faded(PLATE, seen));
		const Bool red = urgent(m.kind);		// the edge still tells whose it is
		TheDisplay->drawFillRect(x, y, h, h, red ? faded(DANGER, seen) : edge);
		icon(m.kind, x + h / 2, y + h / 2, 40.0f * k, faded(m.own && !red ? INK : WORDS, seen));
		TheDisplay->drawOpenRect(x, y, w, h, max(1.0f, (red ? 3.0f : 1.0f) * k), edge);
		TheDisplay->drawFillRect(x + h, y + h - max(2, (Int)(4 * k)), w - h, max(2, (Int)(4 * k)), faded(m.colour, seen));	// bots have the same name
		const Color shade = GameMakeColor(0, 0, 0, (Int)(200 * seen));
		first->draw(x + h + (Int)(8 * k), y + (Int)(29 * k) - h1, faded(WORDS, seen), shade);
		second->draw(x + h + (Int)(8 * k), y + (Int)(29 * k), faded(m.own ? SECOND : FRIEND_WORDS, seen), shade);
	}
}

//-------------------------------------------------------------------------------------------------
void UASignal_send( Int kind, const Coord3D& where )
{
	GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_UA_COALITION);
	msg->appendIntegerArgument(UACOALITION_SIGNAL);
	msg->appendIntegerArgument(kind);
	msg->appendIntegerArgument(0);
	msg->appendLocationArgument(where);
}

void UASignal_show( const Player *from, Int kind, const Coord3D& where )
{
	const Player *player = me();
	if (!player || !from || kind < 0 || kind >= UASIGNAL_COUNT || UAHud_side(player) != UAHud_side(from) || !TheTerrainLogic)
		return;
	Shown& m = s_marks[from->getPlayerIndex()];
	m.kind = kind;
	m.since = timeGetTime();
	if (m.since == 0)
		m.since = 1;
	m.at = where;
	m.at.z = TheTerrainLogic->getGroundHeight(where.x, where.y);
	m.name = UACoalition_name(from);
	m.colour = from->getPlayerColor();
	m.own = from == player;
	if (TheRadar)		// the space bar goes there, as to any event
		TheRadar->createPlayerEvent(const_cast<Player *>(from), &m.at, RADAR_EVENT_INFORMATION, SHOWN / 1000.0f);
	play(urgent(kind) ? "GUICommunicatorIncoming" : "GUIMessageReceived");
	if (m.own)
		return;
	UnicodeString t;
	t.format(L"%ls: %ls", m.name.str(), words(kind));
	UAFeed_say(kind == UASIGNAL_COMING ? UAFEED_GOOD : urgent(kind) ? UAFEED_BAD : UAFEED_NOTE, urgent(kind), t);
}

Bool UASignal_mouse( Int gwm, const ICoord2D& mouse )
{
	switch (gwm)
	{
		case GWM_MIDDLE_DOWN: case GWM_MIDDLE_DOUBLE_CLICK:
			if (UASettings_signalKey() != UASIGNALKEY_USUAL && UASettings_signalKey() != UASIGNALKEY_WHEEL)
				return FALSE;
			s_eatMiddle = begin(mouse, FALSE);
			return s_eatMiddle;
		case GWM_MIDDLE_UP:
			if (s_open && !s_byKey)
				finish(mouse);
			if (s_eatMiddle)
			{
				s_eatMiddle = FALSE;
				return TRUE;
			}
			return FALSE;
		case GWM_LEFT_DOWN: case GWM_LEFT_DOUBLE_CLICK:
			s_eatLeft = s_open;
			s_open = FALSE;
			return s_eatLeft;
		case GWM_RIGHT_DOWN: case GWM_RIGHT_DOUBLE_CLICK:
			s_eatRight = s_open;
			s_open = FALSE;
			return s_eatRight;
		case GWM_LEFT_DRAG:
			return s_eatLeft;
		case GWM_RIGHT_DRAG:
			return s_eatRight;
		case GWM_LEFT_UP:
		{
			const Bool eat = s_eatLeft;
			s_eatLeft = FALSE;
			return eat;
		}
		case GWM_RIGHT_UP:
		{
			const Bool eat = s_eatRight;
			s_eatRight = FALSE;
			return eat;
		}
		default:
			return FALSE;
	}
}

// Once KEY_102 had the number of the arrow up on Mac and Linux (dinput.h of the CompatLib), and moving the map opened the wheel
static_assert((Int)KEY_102 != (Int)KEY_UP && (Int)KEY_102 != (Int)KEY_W && (Int)KEY_TICK != (Int)KEY_UP && (Int)KEY_TICK != (Int)KEY_102, "two keys with one number");

Bool UASignal_key( UnsignedByte key, UnsignedByte state )
{
	const Bool down = BitIsSet(state, KEY_STATE_DOWN);
	if (key == KEY_ESC && down && s_open)
	{
		s_open = FALSE;
		return TRUE;
	}
	const Int wanted = UASettings_signalKey() == UASIGNALKEY_USUAL ? (Int)KEY_TICK : UASettings_signalKey();
	if (key != (s_keyHeld ? s_heldKey : wanted))
		return FALSE;
	const ICoord2D mouse = TheMouse && TheMouse->getMouseStatus() ? TheMouse->getMouseStatus()->pos : s_at;
	if (down)
	{
		if (s_keyHeld)		// the repeats of a held key do not always say what they are
			return TRUE;
		if (BitIsSet(state, KEY_STATE_CONTROL) || BitIsSet(state, KEY_STATE_ALT))
			return FALSE;
		s_keyHeld = begin(mouse, TRUE);
		s_heldKey = key;
		return s_keyHeld;
	}
	if (!s_keyHeld)
		return FALSE;
	s_keyHeld = FALSE;
	if (s_byKey)
		finish(mouse);
	return TRUE;
}

void UASignal_draw()
{
	if (!me() || !TheTacticalView || !TheTerrainLogic)
	{
		UASignal_reset();
		return;
	}
	s_taken.clear();
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
		if (s_marks[i].since != 0)
			drawMark(i, s_marks[i]);
	drawWheel();
}

void UASignal_reset()
{
	s_open = FALSE;
	for (Shown& m : s_marks)
		m.since = 0;
}
