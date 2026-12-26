// UA build: the setup screen of the Rubizh map, see UALobby.h
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/NameKeyGenerator.h"
#include "Common/PlayerTemplate.h"
#include "GameClient/UASettings.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/Display.h"
#include "GameClient/Gadget.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GadgetCheckBox.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetSlider.h"
#include "GameClient/GameFont.h"
#include "GameClient/Image.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/MapUtil.h"
#include "GameClient/UALobby.h"
#include "GameClient/UAScenes.h"
#include "GameClient/UAFront.h"
#include "GameClient/UAStyle.h"
#include "GameLogic/UAArmies.h"
#include "GameNetwork/GameInfo.h"

#include <map>
#include <set>
#include <string>

namespace
{
	// All sizes are those of the drawing the screen was made from: 1280 x 720, scaled to the display.
	enum { SEATS = 6, SIDE = 3 };
	const Real WEST_X = 40.0f, EAST_X = 800.0f, PANEL_W = 440.0f, MAP_X = 490.0f, MAP_W = 300.0f, PANEL_Y = 96.0f;
	enum FontKind { BODY, STRONG, TITLE, FONTS };

	struct Shades { Color panel, edge, line, field, fieldEdge, armyField, armyEdge, head, dim; };

	GameWindow *s_frame = nullptr;
	GameWindow *s_sit[SEATS];
	GameWindow *s_sight = nullptr;	// the switch of UASight.h
	Bool s_sightShown = FALSE;		// as it was drawn last: when the box differs, somebody has pressed it
	Int s_shown[MAX_SLOTS];			// seat in which every slot was drawn last
	Int s_slotIn[SEATS];			// and the other way round
	Int s_mine = -1;				// my seat
	Real s_rowH = 0.0f, s_headH = 0.0f, s_panelH = 0.0f, s_foot = 0.0f;
	std::set<GameWindow *> s_keep;
	std::map<std::string, DisplayString *> s_texts;
	// what the drawing needs of the game: it may be gone while the screen still fades
	struct Seen { Bool taken, person, ready, seated; UnicodeString name; };
	Seen s_seen[MAX_SLOTS];
	Int s_me = -1;
	UALobbyParts s_parts;

	Color rgb( Int hex, Int alpha = 255 ) { return GameMakeColor((hex >> 16) & 255, (hex >> 8) & 255, hex & 255, alpha); }
	const Int TEXT = 0xe8e6dc, MUTED = 0xc6ccb8, AMBER = 0xf2b53a, INK = 0x17140a;

	Shades shades( Int side )
	{
		Shades w = { rgb(0x101826), rgb(0x3f73d6), rgb(0x26385a), rgb(0x17233a), rgb(0x3a5385), rgb(0x121b2c), rgb(0x2c4069), rgb(0x9dbcf7), rgb(0xa9b8d6) };
		Shades e = { rgb(0x241311), rgb(0xc4564a), rgb(0x532c27), rgb(0x351d1a), rgb(0x7d453d), rgb(0x2a1614), rgb(0x613630), rgb(0xf5a99f), rgb(0xdbb3ad) };
		Shades grey = { rgb(0x262825), rgb(0x4a4d48), rgb(0x4a4d48), rgb(0x30332f), rgb(0x565a53), rgb(0x30332f), rgb(0x565a53), rgb(0xb4b8ae), rgb(0x9a9e94) };
		Shades plain = { rgb(0x171c13), rgb(0x56624a), rgb(0x56624a), rgb(0x171c13), rgb(0x56624a), rgb(0x171c13), rgb(0x56624a), rgb(TEXT), rgb(MUTED) };
		return side == 0 ? w : side == 1 ? e : side == 2 ? grey : plain;
	}

	Bool isSeated( const GameSlot *slot )
	{
		return slot && slot->isOccupied() && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER;
	}

	Real scale() { return min(TheDisplay->getWidth() / 1280.0f, TheDisplay->getHeight() / 720.0f); }
	Int left() { return REAL_TO_INT((TheDisplay->getWidth() - 1280.0f * scale()) * 0.5f); }
	Int top() { return REAL_TO_INT((TheDisplay->getHeight() - 720.0f * scale()) * 0.5f); }
	Int px( Real v ) { return REAL_TO_INT(v * scale() + 0.5f); }

	void place( GameWindow *win, Real x, Real y, Real w, Real h, Bool show = TRUE )
	{
		if (!win)
			return;
		const Int ax = left() + px(x), ay = top() + px(y), aw = px(w), ah = px(h);
		Int a = 0, b = 0;
		win->winGetPosition(&a, &b);
		if (a != ax || b != ay)
			win->winSetPosition(ax, ay);
		win->winGetSize(&a, &b);
		// an open combo box is taller by its list: leave it alone
		GameWindow *list = BitIsSet(win->winGetInstanceData()->getStyle(), GWS_COMBO_BOX) ? GadgetComboBoxGetListBox(win) : nullptr;
		if ((a != aw || b != ah) && !(list && !list->winIsHidden()))
			win->winSetSize(aw, ah);
		if (list && !list->winIsHidden() && s_frame->winGetChild() != win)
			win->winBringToTop();		// the open list lies over the neighbours
		if (win->winIsHidden() == show)
			win->winHide(!show);
		s_keep.insert(win);
	}

	GameWindow *find( const char *layout, const char *name )
	{
		AsciiString full;
		full.format("%s:%s", layout, name);
		return TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey(full));
	}

	GameFont *font( FontKind kind, Real size )
	{
		static const char *s_names[FONTS] = { "UAInter", "UAInterBold", "UAOswald" };
		const Int points = max(6, REAL_TO_INT(size * scale() * 0.75f + 0.5f));
		GameFont *f = TheFontLibrary->getFont(AsciiString(s_names[kind]), points, FALSE);
		return f ? f : TheFontLibrary->getFont(AsciiString("Arial"), points, kind != BODY);
	}

	// one line in a box given in pixels of the display; align -1 left, 0 middle, 1 right. Returns the width
	Int line( const char *key, const UnicodeString& text, FontKind kind, Real size, Int x, Int y, Int w, Int h, Int align, Color c, Int wrap = 0 )
	{
		DisplayString *&d = s_texts[key];
		if (!d)
			d = TheDisplayStringManager->newDisplayString();
		GameFont *f = font(kind, size);
		if (f && d->getFont() != f)
			d->setFont(f);
		if (wrap)
			d->setWordWrap(wrap);
		if (d->getText().compare(text) != 0)
			d->setText(text);
		Int tw = 0, th = 0;
		d->getSize(&tw, &th);
		d->draw(align < 0 ? x : align > 0 ? x + w - tw : x + (w - tw) / 2, h ? y + (h - th) / 2 : y, c, GameMakeColor(0, 0, 0, 0));
		return tw;
	}

	// the same in units of the drawing
	Int lineAt( const char *key, const UnicodeString& text, FontKind kind, Real size, Real x, Real y, Real w, Real h, Int align, Color c, Bool wrap = FALSE )
	{
		return line(key, text, kind, size, left() + px(x), top() + px(y), px(w), px(h), align, c, wrap ? px(w) : 0);
	}

	// a few lines of text, broken between the words (the word wrap of the game indents all but the first line)
	void paragraph( const UnicodeString& text, Real size, Real x, Real y, Real w, Color c )
	{
		DisplayString *&d = s_texts["measure"];
		if (!d)
			d = TheDisplayStringManager->newDisplayString();
		if (GameFont *f = font(BODY, size))
			d->setFont(f);
		UnicodeString rest = text, row, word;
		Int number = 0;
		while (rest.nextToken(&word) || !row.isEmpty())
		{
			UnicodeString longer = row;
			if (!row.isEmpty())
				longer.concat(L" ");
			longer.concat(word);
			d->setText(longer);
			const Bool last = word.isEmpty();
			if (last || (!row.isEmpty() && d->getWidth() > px(w)))
			{
				char key[16];
				snprintf(key, sizeof(key), "row%d", number);
				lineAt(key, row, BODY, size, x, y + number * size * 1.5f, w, 0.0f, -1, c);
				++number;
				row = word;
			}
			else
				row = longer;
			word.clear();
		}
	}

	// filled box with its rim; on: how warm the pointer makes it
	void box( Int x, Int y, Int w, Int h, Color fill, Color edge, Real on = 0.0f, Bool chosen = FALSE )
	{
		const Int t = max(1, REAL_TO_INT(scale())), r = max(1, px(1.5f));
		if (w > px(12.0f) && h > px(12.0f))
		{
			// worn metal round it; the line of a side stays as a thin breath of its colour inside
			TheDisplay->drawFillRect(x + t, y + t, w - 2 * t, h - 2 * t, fill);
			TheDisplay->drawFillRect(x + 3 * t, y + 3 * t, w - 6 * t, h - 6 * t, (edge & 0x00ffffff) | 0x14000000);
			UAStyle_edge(x, y, x + w, y + h, on, chosen);
			return;
		}
		TheDisplay->drawFillRect(x + r, y, w - 2 * r, h, edge);
		TheDisplay->drawFillRect(x, y + r, w, h - 2 * r, edge);
		TheDisplay->drawFillRect(x + t, y + t, w - 2 * t, h - 2 * t, fill);
	}

	void chevron( Int right, Int y, Int h, Color c )
	{
		const Int a = px(4.5f), cx = right - px(15.0f), cy = y + h / 2;
		const Real t = max(1.5f, 1.8f * scale());
		TheDisplay->drawLine(cx - a, cy - a / 2, cx, cy + a / 2, t, c);
		TheDisplay->drawLine(cx, cy + a / 2, cx + a, cy - a / 2, t, c);
	}

	std::string keyOf( const GameWindow *win )
	{
		char k[32];
		snprintf(k, sizeof(k), "w%p", (const void *)win);
		return k;
	}

	void drawNothing( GameWindow *, WinInstanceData * ) {}

	Int slotOf( GameWindow **list, const GameWindow *win )
	{
		for (Int i = 0; i < MAX_SLOTS; ++i)
			if (list[i] && list[i] == win)
				return i;
		return -1;
	}

	void plate( GameWindow *win, Int w, Int h, const UnicodeString& name )
	{
		Int x = 0, y = 0;
		win->winGetScreenPosition(&x, &y);
		UAStyle_button(x, y, x + w, y + h, UASTYLE_NORMAL, TRUE);
		UnicodeString text = name;
		text.concat(L" ");
		text.concat(TheGameText->fetch("RUBIZH:LobYou"));
		line(keyOf(win).c_str(), text, STRONG, 17.0f, x + px(14.0f), y, w, h, -1, rgb(INK));
	}

	// a combo box: its entry draws the field over the full width, the arrow button draws nothing
	void drawCombo( GameWindow *edit, WinInstanceData * )
	{
		GameWindow *combo = edit->winGetParent();
		if (!combo)
			return;
		Int x = 0, y = 0, w = 0, h = 0, unused = 0;
		combo->winGetScreenPosition(&x, &y);
		combo->winGetSize(&w, &unused);
		edit->winGetSize(&unused, &h);
		const Int who = slotOf(s_parts.player, combo), army = slotOf(s_parts.army, combo), slot = who >= 0 ? who : army;
		const Int seat = slot >= 0 ? s_shown[slot] : -1;
		if (who >= 0 && who == s_me)
		{
			plate(combo, w, h, s_seen[who].name);
			return;
		}
		const Bool taken = slot < 0 || s_seen[slot].taken, usable = BitIsSet(combo->winGetStatus(), WIN_STATUS_ENABLED);
		const Shades s = shades(slot < 0 ? 3 : !taken ? 2 : seat < SIDE ? 0 : 1);
		const Bool lit = usable && (BitIsSet(edit->winGetInstanceData()->getState(), WIN_STATE_HILITED) || BitIsSet(combo->winGetInstanceData()->getState(), WIN_STATE_HILITED));
		box(x, y, w, h, army >= 0 ? s.armyField : s.field, army >= 0 ? s.armyEdge : s.fieldEdge, uakit::glow(keyOf(combo).c_str(), lit));
		line(keyOf(combo).c_str(), GadgetComboBoxGetText(combo), BODY, army >= 0 ? 17.0f : 16.0f, x + px(army >= 0 ? 11.0f : 13.0f), y, w, h, -1, taken ? rgb(TEXT) : s.dim);
		if (usable)
			chevron(x + w, y, h, taken ? rgb(TEXT) : s.dim);
	}

	void drawName( GameWindow *win, WinInstanceData * )
	{
		Int w = 0, h = 0;
		win->winGetSize(&w, &h);
		plate(win, w, h, GadgetTextEntryGetText(win));
	}

	void drawSit( GameWindow *win, WinInstanceData *inst )
	{
		const Int seat = UALobby_seatOf(win);
		if (seat < 0)
			return;
		Int x = 0, y = 0, w = 0, h = 0;
		win->winGetScreenPosition(&x, &y);
		win->winGetSize(&w, &h);
		const Bool taken = s_slotIn[seat] >= 0 && s_seen[s_slotIn[seat]].taken, lit = BitIsSet(inst->getState(), WIN_STATE_HILITED);
		const Shades s = shades(taken ? (seat < SIDE ? 0 : 1) : 2);
		box(x, y, w, h, s.panel, s.fieldEdge, uakit::glow(keyOf(win).c_str(), lit));
		line(keyOf(win).c_str(), TheGameText->fetch("RUBIZH:LobSit"), BODY, 16.0f, x, y, w, h, 0, lit ? rgb(0xffffff) : s.head);
	}

	void drawButton( GameWindow *win, WinInstanceData *inst )
	{
		Int x = 0, y = 0, w = 0, h = 0;
		win->winGetScreenPosition(&x, &y);
		win->winGetSize(&w, &h);
		const Bool main = win == s_parts.start, on = BitIsSet(win->winGetStatus(), WIN_STATUS_ENABLED), lit = on && BitIsSet(inst->getState(), WIN_STATE_HILITED);
		const Bool pressed = on && BitIsSet(inst->getState(), WIN_STATE_SELECTED);
		y += pressed ? px(1.5f) : 0;
		UAStyle_button(x, y, x + w, y + h, !on ? UASTYLE_DISABLED : pressed ? UASTYLE_PUSHED : lit ? UASTYLE_HILITE : UASTYLE_NORMAL, main);
		UnicodeString text = win->winGetText();
		line(keyOf(win).c_str(), text, TITLE, main ? (h > px(54.0f) ? 26.0f : 22.0f) : 18.0f, x, y, w, h, 0, main && on ? rgb(INK) : on ? rgb(TEXT) : rgb(0x6a7259));
	}

	void drawSlider( GameWindow *win, WinInstanceData * )
	{
		Int x = 0, y = 0, w = 0, h = 0, lo = 0, hi = 1;
		win->winGetScreenPosition(&x, &y);
		win->winGetSize(&w, &h);
		GadgetSliderGetMinMax(win, &lo, &hi);
		const Int r = px(8.0f), cy = y + h / 2, bar = max(2, px(6.0f));
		const Real at = hi > lo ? (Real)(GadgetSliderGetPosition(win) - lo) / (hi - lo) : 0.0f;
		const Int knob = x + r + REAL_TO_INT(max(0.0f, min(1.0f, at)) * (w - 2 * r));
		box(x, cy - bar / 2, w, bar, rgb(0x3a3d36), rgb(0x6d7263));
		TheDisplay->drawFillRect(x, cy - bar / 2, knob - x, bar, rgb(AMBER));
		for (Int i = -r; i <= r; ++i)		// a round knob
		{
			const Int half = REAL_TO_INT(sqrtf((Real)(r * r - i * i)));
			TheDisplay->drawFillRect(knob - half, cy + i, 2 * half, 1, rgb(AMBER));
		}
	}

	void drawCheck( GameWindow *win, WinInstanceData *inst )
	{
		Int x = 0, y = 0, w = 0, h = 0;
		win->winGetScreenPosition(&x, &y);
		win->winGetSize(&w, &h);
		const Int a = px(22.0f), by = y + (h - a) / 2;
		const Bool on = GadgetCheckBoxIsChecked(win);
		box(x, by, a, a, on ? rgb(AMBER) : rgb(0x171c13), on ? rgb(AMBER) : rgb(0x171c13), 0.7f * uakit::glow(keyOf(win).c_str(), BitIsSet(inst->getState(), WIN_STATE_HILITED)));
		if (on)
		{
			const Real t = max(2.0f, 2.6f * scale());
			TheDisplay->drawLine(x + a / 4, by + a / 2, x + a * 9 / 20, by + a * 7 / 10, t, rgb(INK));
			TheDisplay->drawLine(x + a * 9 / 20, by + a * 7 / 10, x + a * 4 / 5, by + a * 3 / 10, t, rgb(INK));
		}
		// "The wood closes the view"
		static const UnicodeString s_sightText(UA_T(L"\u041b\u0456\u0441 \u0437\u0430\u043a\u0440\u0438\u0432\u0430\u0454 \u043e\u0433\u043b\u044f\u0434", L"Forest blocks sight"));
		line(win == s_sight ? "sight" : "limit", win == s_sight ? s_sightText : TheGameText->fetch("RUBIZH:LobLimit"), BODY, 16.0f, x + a + px(10.0f), y, w, h, -1, rgb(MUTED));
	}

	Real rowY( Int seat ) { return PANEL_Y + s_headH + (seat % SIDE) * s_rowH; }

	void drawPanel( Int side )
	{
		const Shades s = shades(side), grey = shades(2);
		const Real x = side ? EAST_X : WEST_X;
		const Int t = max(1, REAL_TO_INT(scale()));
		Int people = 0;
		box(left() + px(x), top() + px(PANEL_Y), px(PANEL_W), px(s_panelH), s.panel, s.edge);
		for (Int seat = side * SIDE; seat < side * SIDE + SIDE; ++seat)
		{
			const Seen *slot = s_slotIn[seat] >= 0 ? &s_seen[s_slotIn[seat]] : nullptr;
			const Int y0 = top() + px(rowY(seat)), y1 = seat % SIDE == SIDE - 1 ? top() + px(PANEL_Y + s_panelH) - t : top() + px(rowY(seat) + s_rowH);
			const Bool taken = slot && slot->taken;
			people += slot && slot->seated;
			if (!taken)					// nobody here: the whole row is grey
				TheDisplay->drawFillRect(left() + px(x) + t, y0, px(PANEL_W) - 2 * t, y1 - y0, grey.panel);
			TheDisplay->drawFillRect(left() + px(x + 19.0f), y0, px(PANEL_W - 38.0f), t, taken ? s.line : grey.line);
			if (!taken)
				continue;
			Int mark = 0;
			UAArmies_seatColor(seat, &mark, nullptr);
			TheDisplay->drawFillRect(left() + px(x + 8.0f), top() + px(rowY(seat) + (s_parts.network ? 7.0f : 30.0f)), px(6.0f), px(s_parts.network ? 34.0f : 44.0f), (Color)mark);
			char key[16];
			snprintf(key, sizeof(key), "army%d", seat);
			lineAt(key, TheGameText->fetch("RUBIZH:LobArmy"), BODY, 16.0f, x + 19.0f, rowY(seat) + (s_parts.network ? 46.0f : 82.0f), 60.0f, s_parts.network ? 30.0f : 36.0f, -1, s.head);
			if (s_parts.network && slot->person && s_slotIn[seat] != 0)
			{
				snprintf(key, sizeof(key), "ready%d", seat);
				lineAt(key, TheGameText->fetch(slot->ready ? "RUBIZH:LobReady" : "RUBIZH:LobWait"), BODY, 16.0f, x + 314.0f, rowY(seat) + 7.0f, 107.0f, 34.0f, 0, slot->ready ? rgb(0x9fd27a) : rgb(MUTED));
			}
		}
		lineAt(side ? "east" : "west", TheGameText->fetch(side ? "RUBIZH:LobEast" : "RUBIZH:LobWest"), TITLE, 24.0f, x + 19.0f, PANEL_Y + 3.0f, 200.0f, s_headH - 4.0f, -1, s.head);
		UnicodeString count;
		count.format(TheGameText->fetch("RUBIZH:LobCount"), people);
		lineAt(side ? "eastN" : "westN", count, BODY, 16.0f, x + 200.0f, PANEL_Y + 5.0f, PANEL_W - 219.0f, s_headH - 4.0f, 1, s.dim);
	}

	void drawFrame( GameWindow *window, WinInstanceData * )
	{
		if (window != s_frame || s_rowH <= 0.0f)
			return;
		if (!UAStyle_backdrop())
			TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), rgb(0x0d110b));
		const Real logo = UAFront_pageLogo();
		TheDisplay->drawFillRect(left() + px(40.0f + logo), top() + px(34.0f), px(5.0f), px(40.0f), rgb(AMBER));
		lineAt("title", UnicodeString(s_parts.network ? UA_T(L"\u041a\u0406\u041c\u041d\u0410\u0422\u0410", L"ROOM") : UA_T(L"\u041f\u0420\u041e\u0422\u0418 \u0411\u041e\u0422\u0406\u0412", L"AGAINST BOTS")), TITLE, 32.0f, 58.0f + logo, 32.0f, 700.0f, 44.0f, -1, rgb(TEXT));
		drawPanel(0);
		drawPanel(1);
		if (!s_parts.network)
			paragraph(TheGameText->fetch("RUBIZH:LobInfo"), 16.0f, MAP_X, PANEL_Y + MAP_W + 14.0f, MAP_W, rgb(MUTED));
		const Real h = s_parts.network ? 36.0f : 44.0f;
		if (s_parts.network)
		{
			TheDisplay->drawFillRect(left() + px(40.0f), top() + px(s_foot - 4.0f), px(1200.0f), px(44.0f), rgb(0x0a0e08, 225));
			UAStyle_edge(left() + px(40.0f), top() + px(s_foot - 4.0f), left() + px(1240.0f), top() + px(s_foot + 40.0f));
		}
		lineAt("cash", TheGameText->fetch("RUBIZH:LobCash"), BODY, 16.0f, s_parts.network ? 56.0f : 275.0f, s_foot, 60.0f, h, -1, rgb(MUTED));
		if (!s_parts.network)
		{
			lineAt("speed", TheGameText->fetch("RUBIZH:LobSpeed"), BODY, 16.0f, 465.0f, s_foot, 90.0f, h, -1, rgb(MUTED));
			GameWindow *slider = find(s_parts.layout, "SliderGameSpeed");
			UnicodeString value;
			const Int fps = slider ? GadgetSliderGetPosition(slider) : 0;
			if (fps > UALIMIT_MAX)
				value.set(L"\u221e");
			else
				value.format(L"%d", fps);
			lineAt("fps", value, BODY, 16.0f, 676.0f, s_foot, 40.0f, h, -1, rgb(TEXT));
		}
	}

	void drawMap( GameWindow *win, WinInstanceData *inst )
	{
		Int x = 0, y = 0, w = 0, h = 0;
		win->winGetScreenPosition(&x, &y);
		win->winGetSize(&w, &h);
		const Int t = max(1, REAL_TO_INT(scale()));
		TheDisplay->drawFillRect(x - 3 * t, y - 3 * t, w + 6 * t, h + 6 * t, rgb(0x0d110b));
		// the large picture of the mod, with the headquarters, outposts and lanes; an older mod keeps the preview of the map
		const Image *image = TheMappedImageCollection->findImageByName("UA_MapShot");
		if (!image)
			image = win->winGetEnabledImage(0);
		if (image)
			TheDisplay->drawImage(image, x, y, x + w, y + h);
		UAStyle_edge(x - 4 * t, y - 4 * t, x + w + 4 * t, y + h + 4 * t);
	}

	void dress( GameWindow *combo )
	{
		if (!combo)
			return;
		GadgetComboBoxSetFont(combo, font(BODY, 16.0f));
		combo->winSetDrawFunc(drawNothing);
		if (GameWindow *edit = GadgetComboBoxGetEditBox(combo))
			edit->winSetDrawFunc(drawCombo);
		if (GameWindow *arrow = GadgetComboBoxGetDropDownButton(combo))
			arrow->winSetDrawFunc(drawNothing);
	}

	void create( const UALobbyParts& parts )
	{
		s_frame = parts.start->winGetParent();
		s_frame->winSetDrawFunc(drawFrame);
		s_frame->winSetPosition(0, 0);
		s_frame->winSetSize(TheDisplay->getWidth(), TheDisplay->getHeight());
		for (Int i = 0; i < SEATS; ++i)
		{
			WinInstanceData inst;
			inst.init();
			inst.m_decoratedNameString.format("%s:UASit%d", parts.layout, i);
			inst.m_id = TheNameKeyGenerator->nameToKey(inst.m_decoratedNameString);
			inst.m_style = GWS_PUSH_BUTTON | GWS_MOUSE_TRACK;
			s_sit[i] = TheWindowManager->gogoGadgetPushButton(s_frame, WIN_STATUS_ENABLED, 0, 0, 10, 10, &inst, font(BODY, 16.0f), FALSE);
			if (s_sit[i])
				s_sit[i]->winSetDrawFunc(drawSit);
		}
		WinInstanceData sight;
		sight.init();
		sight.m_decoratedNameString.format("%s:UASight", parts.layout);
		sight.m_id = TheNameKeyGenerator->nameToKey(sight.m_decoratedNameString);
		sight.m_style = GWS_CHECK_BOX | GWS_MOUSE_TRACK;
		s_sight = TheWindowManager->gogoGadgetCheckbox(s_frame, WIN_STATUS_ENABLED, 0, 0, 10, 10, &sight, font(BODY, 16.0f), FALSE);
		if (s_sight)
			s_sight->winSetDrawFunc(drawCheck);
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			dress(parts.player[i]);
			dress(parts.army[i]);
		}
		dress(parts.cash);
		if (parts.name)
			parts.name->winSetDrawFunc(drawName);
		if (parts.limit)
			parts.limit->winSetDrawFunc(drawCheck);
		parts.start->winSetDrawFunc(drawButton);
		if (GameWindow *back = find(parts.layout, "ButtonBack"))
		{
			back->winSetDrawFunc(drawButton);
			GadgetButtonSetText(back, UnicodeString(UA_T(L"\u041d\u0430\u0437\u0430\u0434", L"Back")));
		}
		if (GameWindow *map = find(parts.layout, "MapWindow"))
			map->winSetDrawFunc(drawMap);
		if (GameWindow *slider = find(parts.layout, "SliderGameSpeed"))
		{
			slider->winSetDrawFunc(drawSlider);
			if (slider->winGetChild())
				slider->winGetChild()->winSetDrawFunc(drawNothing);
		}
		if (GameWindow *chat = find(parts.layout, "ListboxChatWindowLanGame"))
			chat->winSetFont(font(BODY, 16.0f));
		if (GameWindow *entry = find(parts.layout, "TextEntryChat"))
			entry->winSetFont(font(BODY, 16.0f));
	}

	// everybody has a seat of his own; free slots stand in the free seats
	// the list "army" of a slot holds only the armies of the side of its seat. The stock screen refills it
	// with everything now and then, so it is looked at every frame
	void fillArmies( GameWindow *combo, const GameSlot *slot, Int side, Bool observer )
	{
		if (!combo || !slot)
			return;
		GameWindow *list = GadgetComboBoxGetListBox(combo);
		if (list && !list->winIsHidden())
			return;			// the player is looking at it
		std::vector<Int> want(1, PLAYERTEMPLATE_RANDOM);
		std::vector<UnicodeString> names(1, TheGameText->fetch("GUI:Random"));
		std::set<std::string> sides;
		for (Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i)
		{
			const PlayerTemplate *army = ThePlayerTemplateStore->getNthPlayerTemplate(i);
			if (!army || army->getStartingBuilding().isEmpty() || !UAArmies_allowed(army, side)
					|| !sides.insert(army->getSide().str()).second)
				continue;
			const UAArmy *ours = UAArmies_find(army);
			AsciiString label;
			label.format("SIDE:%s", army->getSide().str());
			want.push_back(i);
			names.push_back(ours->label ? UnicodeString(ours->label) : TheGameText->fetch(label));
		}
		if (want.size() == 1)
			return;			// none of them is installed: the stock list stays
		const Int forced = slot->getPlayerTemplate();	// the self-test may force any army on any side
		if (UASelfTest_on() && forced >= 0 && !UAArmies_allowed(ThePlayerTemplateStore->getNthPlayerTemplate(forced), side))
		{
			AsciiString label;
			label.format("SIDE:%s", ThePlayerTemplateStore->getNthPlayerTemplate(forced)->getSide().str());
			want.push_back(forced);
			names.push_back(TheGameText->fetch(label));
		}
		if (observer)
		{
			want.push_back(PLAYERTEMPLATE_OBSERVER);
			names.push_back(TheGameText->fetch("GUI:Observer"));
		}
		Bool same = GadgetComboBoxGetLength(combo) == (Int)want.size();
		for (size_t i = 0; same && i < want.size(); ++i)
			same = (Int)(intptr_t)GadgetComboBoxGetItemData(combo, (Int)i) == want[i];
		Int selected = 0;
		for (size_t i = 0; i < want.size(); ++i)
			if (want[i] == slot->getPlayerTemplate())
				selected = (Int)i;
		if (!same)
		{
			const Color white = GameMakeColor(255, 255, 255, 255);
			GadgetComboBoxReset(combo);
			for (size_t i = 0; i < want.size(); ++i)
				GadgetComboBoxSetItemData(combo, GadgetComboBoxAddEntry(combo, names[i], white), (void *)(intptr_t)want[i]);
		}
		Int shown = -1;
		GadgetComboBoxGetSelectedPos(combo, &shown);
		if (!same || shown != selected)
			GadgetComboBoxSetSelectedPos(combo, selected, TRUE);
	}

	Bool giveSeats( GameInfo *game, Bool mayChange )
	{
		Bool used[SEATS] = { FALSE }, changed = FALSE;
		Int seat[MAX_SLOTS];
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			const GameSlot *slot = game->getConstSlot(i);
			seat[i] = -1;
			if (isSeated(slot) && slot->getStartPos() >= 0 && slot->getStartPos() < SEATS && !used[slot->getStartPos()])
			{
				seat[i] = slot->getStartPos();
				used[seat[i]] = TRUE;
			}
		}
		for (Int pass = 0; pass < 3; ++pass)		// people first, then bots, then the free slots
			for (Int i = 0; i < MAX_SLOTS; ++i)
			{
				const GameSlot *slot = game->getConstSlot(i);
				if (seat[i] >= 0 || !slot || pass != (isSeated(slot) ? (slot->isHuman() ? 0 : 1) : 2))
					continue;
				if (s_shown[i] >= 0 && !used[s_shown[i]])
					seat[i] = s_shown[i];
				for (Int k = 0; k < SEATS && seat[i] < 0; ++k)
					if (!used[k])
						seat[i] = k;
				if (seat[i] >= 0)
					used[seat[i]] = TRUE;
			}
		s_mine = -1;
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			s_shown[i] = seat[i];
			GameSlot *slot = game->getSlot(i);
			if (i == game->getLocalSlotNum())
				s_mine = seat[i];
			if (!mayChange || !isSeated(slot))
				continue;
			if (seat[i] < 0)
			{
				if (slot->isAI())
				{
					slot->setState(SLOT_CLOSED);		// more bots than seats, from an older setup
					changed = TRUE;
				}
				continue;
			}
			// an army of the other side (an old choice, or he has just changed sides) becomes "random"
			const Int army = slot->getPlayerTemplate();
			if (army >= 0 && !UASelfTest_on() && !UAArmies_allowed(ThePlayerTemplateStore->getNthPlayerTemplate(army), seat[i] < SIDE ? UA_SIDE_WEST : UA_SIDE_EAST))
			{
				slot->setPlayerTemplate(PLAYERTEMPLATE_RANDOM);
				changed = TRUE;
			}
			const Int team = seat[i] < SIDE ? 0 : 1;
			if (slot->getStartPos() != seat[i] || slot->getTeamNumber() != team)
			{
				slot->setStartPos(seat[i]);
				slot->setTeamNumber(team);
				changed = TRUE;
			}
		}
		return changed;
	}
}

AsciiString UALobby_map()
{
	if (UAStyle_on() && TheMapCache)
		for (MapCache::const_iterator it = TheMapCache->begin(); it != TheMapCache->end(); ++it)
		{
			AsciiString name = it->first;
			name.toLower();
			if (strstr(name.str(), "ua rubizh 2"))
				return it->first;
		}
	return AsciiString::TheEmptyString;
}

void UALobby_open()
{
	UALobby_close();
	for (Int i = 0; i < MAX_SLOTS; ++i)
		s_shown[i] = -1;
}

void UALobby_close()
{
	// the windows themselves go with their screen
	s_frame = nullptr;
	s_sight = nullptr;
	s_me = -1;
	s_mine = -1;
	s_rowH = 0.0f;
	s_keep.clear();
	for (Int i = 0; i < SEATS; ++i)
	{
		s_sit[i] = nullptr;
		s_slotIn[i] = -1;
	}
	for (std::map<std::string, DisplayString *>::iterator it = s_texts.begin(); it != s_texts.end(); ++it)
		TheDisplayStringManager->freeDisplayString(it->second);
	s_texts.clear();
}

Int UALobby_seatOf( const GameWindow *control )
{
	for (Int i = 0; i < SEATS && s_frame && control; ++i)
		if (s_sit[i] == control)
			return i;
	return -1;
}

Bool UALobby_sit( GameInfo *game, Int who, Int seat )
{
	GameSlot *me = game ? game->getSlot(who) : nullptr;
	if (!isSeated(me) || seat < 0 || seat >= SEATS || me->getStartPos() == seat)
		return FALSE;
	const Int from = me->getStartPos();
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		GameSlot *slot = game->getSlot(i);
		if (i == who || !isSeated(slot) || slot->getStartPos() != seat)
			continue;
		if (slot->isHuman())
			return FALSE;
		slot->setStartPos(from);
		slot->setTeamNumber(from < SIDE ? 0 : 1);
	}
	for (Int i = 0; i < MAX_SLOTS; ++i)
		if (i != who && s_shown[i] == seat)
			s_shown[i] = from;
	me->setStartPos(seat);
	me->setTeamNumber(seat < SIDE ? 0 : 1);
	return TRUE;
}

Bool UALobby_update( GameInfo *game, const UALobbyParts& parts )
{
	if (!game || !parts.start || game->isGameInProgress())
		return FALSE;
	AsciiString map = game->getMap();
	map.toLower();
	if (!UAStyle_on() || !strstr(map.str(), "ua rubizh 2"))
		return FALSE;
	s_parts = parts;
	s_me = game->getLocalSlotNum();
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = game->getConstSlot(i);
		s_seen[i].taken = slot && slot->isOccupied();
		s_seen[i].person = slot && slot->isHuman();
		s_seen[i].ready = slot && slot->isAccepted();
		s_seen[i].seated = isSeated(slot);
		s_seen[i].name = slot ? const_cast<GameSlot *>(slot)->getName() : UnicodeString::TheEmptyString;
	}
	const Bool fresh = !s_frame;
	if (fresh)
		create(parts);

	const Bool host = !parts.network || game->amIHost();
	Bool changed = giveSeats(game, host);
	if (s_sight)
	{
		if (host && !fresh && GadgetCheckBoxIsChecked(s_sight) != s_sightShown)
		{
			game->setSight(!s_sightShown);
			if (parts.network)
				game->resetAccepted();
			changed = TRUE;
		}
		s_sightShown = game->getSight();		// may also change by itself: another host, the self-test
		if (GadgetCheckBoxIsChecked(s_sight) != s_sightShown)
			GadgetCheckBoxSetChecked(s_sight, s_sightShown);
		s_sight->winEnable(host);
	}

	s_keep.clear();
	const Bool net = parts.network;
	s_headH = net ? 42.0f : 55.0f;
	s_rowH = net ? 84.0f : 148.5f;
	s_panelH = net ? 298.0f : 508.0f;
	s_foot = net ? 408.0f : 634.0f;
	const GameSlot *me = game->getConstSlot(game->getLocalSlotNum());
	const Bool mayMove = isSeated(me) && (host || !me->isAccepted());
	for (Int i = 0; i < SEATS; ++i)
		s_slotIn[i] = -1;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = game->getConstSlot(i);
		const Int seat = s_shown[i];
		if (!slot || seat < 0)
			continue;
		s_slotIn[seat] = i;
		const Bool mine = i == game->getLocalSlotNum(), taken = slot->isOccupied(), person = slot->isHuman();
		const Real x = (seat < SIDE ? WEST_X : EAST_X) + 19.0f, y = rowY(seat) + (taken ? (net ? 7.0f : 30.0f) : (net ? 25.0f : 52.0f)), h = net ? 34.0f : 44.0f;
		GameWindow *who = parts.player[i] ? parts.player[i] : (i == 0 ? parts.name : nullptr);
		place(who, x, y, mine && i == 0 ? 402.0f : 285.0f, h);
		place(s_sit[seat], x + 295.0f, y, 107.0f, h, !person && mayMove);
		fillArmies(parts.army[i], slot, seat < SIDE ? UA_SIDE_WEST : UA_SIDE_EAST, net && person);
		place(parts.army[i], x + 52.0f, rowY(seat) + (net ? 46.0f : 82.0f), 350.0f, net ? 30.0f : 36.0f, taken);
	}

	GameWindow *picture = find(parts.layout, "MapWindow");
	place(picture, MAP_X, PANEL_Y, MAP_W, MAP_W);
	if (picture)
		for (GameWindow *spot = picture->winGetChild(); spot; spot = spot->winGetNext())
			if (!spot->winIsHidden())
				spot->winHide(TRUE);
	TheSupplyAndTechImageLocations.m_supplyPosList.clear();		// no marks on the picture
	TheSupplyAndTechImageLocations.m_techPosList.clear();

	place(parts.cash, net ? 112.0f : 327.0f, s_foot, 116.0f, net ? 36.0f : 44.0f);
	place(parts.limit, net ? 266.0f : 736.0f, net ? s_foot : s_foot - 6.0f, 240.0f, net ? 36.0f : 26.0f);
	place(s_sight, net ? 516.0f : 736.0f, net ? s_foot : s_foot + 24.0f, 250.0f, net ? 36.0f : 26.0f);
	if (net)
	{
		place(find(parts.layout, "ListboxChatWindowLanGame"), 40.0f, 456.0f, 1200.0f, 146.0f);
		place(find(parts.layout, "TextEntryChat"), 40.0f, 610.0f, 1140.0f, 34.0f);
		place(find(parts.layout, "ButtonEmote"), 1188.0f, 610.0f, 52.0f, 34.0f);
	}
	else
		place(find(parts.layout, "SliderGameSpeed"), 555.0f, s_foot, 110.0f, 44.0f);
	place(find(parts.layout, "ButtonBack"), 40.0f, net ? 654.0f : 626.0f, 207.0f, net ? 48.0f : 60.0f);
	place(parts.start, 1000.0f, net ? 654.0f : 626.0f, 240.0f, net ? 48.0f : 60.0f);

	// everything else of the stock screen is not needed here
	for (GameWindow *win = s_frame->winGetChild(); win; win = win->winGetNext())
		if (!s_keep.count(win) && !win->winIsHidden())
			win->winHide(TRUE);
	return changed;
}
