// UA build: the setup screen of the Rubizh map, see UALobby.h
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/NameKeyGenerator.h"
#include "Common/PlayerTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/MapUtil.h"
#include "GameClient/UALobby.h"
#include "GameClient/UAStyle.h"
#include "GameNetwork/GameInfo.h"

#include <set>

namespace
{
	enum { SEATS = 6, SIDE = 3 };
	const Real UNITS_X = 718.0f, UNITS_Y = 518.0f;		// size of the frame in the stock layout (800 x 600)
	const Real WEST_X = 12.0f, EAST_X = 456.0f, PANEL_W = 250.0f, MAP_X = 276.0f, MAP_W = 166.0f, PANEL_Y = 50.0f, HEAD_H = 28.0f;

	GameWindow *s_frame = nullptr;
	GameWinDrawFunc s_frameDraw = nullptr;
	GameWindow *s_sit[SEATS], *s_ready[SEATS], *s_armyText[SEATS], *s_title[2], *s_count[2], *s_info, *s_cashText;
	Int s_shown[MAX_SLOTS];			// seat in which every slot was drawn last
	Int s_mine = -1;				// my seat
	Bool s_taken[SEATS];
	Real s_rowH = 0.0f;
	std::set<GameWindow *> s_keep;

	Bool isSeated( const GameSlot *slot )
	{
		return slot && slot->isOccupied() && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER;
	}

	Real unitX() { Int w = 0, h = 0; s_frame->winGetSize(&w, &h); return w / UNITS_X; }
	Real unitY() { Int w = 0, h = 0; s_frame->winGetSize(&w, &h); return h / UNITS_Y; }

	void place( GameWindow *win, Real x, Real y, Real w, Real h, Bool show = TRUE )
	{
		if (!win)
			return;
		const Int px = REAL_TO_INT(x * unitX()), py = REAL_TO_INT(y * unitY()), pw = REAL_TO_INT(w * unitX()), ph = REAL_TO_INT(h * unitY());
		Int a = 0, b = 0;
		win->winGetPosition(&a, &b);
		if (a != px || b != py)
			win->winSetPosition(px, py);
		win->winGetSize(&a, &b);
		// an open combo box is taller by its list: leave it alone
		GameWindow *list = BitIsSet(win->winGetInstanceData()->getStyle(), GWS_COMBO_BOX) ? GadgetComboBoxGetListBox(win) : nullptr;
		if ((a != pw || b != ph) && !(list && !list->winIsHidden()))
			win->winSetSize(pw, ph);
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

	void write( GameWindow *win, const UnicodeString& text )
	{
		if (win && GadgetStaticTextGetText(win).compare(text) != 0)
			GadgetStaticTextSetText(win, text);
	}

	void colour( GameWindow *win, Color c )
	{
		if (win && win->winGetEnabledTextColor() != c)
			win->winSetEnabledTextColors(c, GameMakeColor(0, 0, 0, 255));
	}

	GameWindow *newText( const char *layout, const char *name, Int number, GameFont *font, Bool centered, Bool middle = TRUE )
	{
		WinInstanceData inst;
		TextData text;
		inst.init();
		memset(&text, 0, sizeof(text));
		text.centered = centered;
		text.centeredVertically = middle;
		inst.m_decoratedNameString.format("%s:%s%d", layout, name, number);
		inst.m_id = TheNameKeyGenerator->nameToKey(inst.m_decoratedNameString);
		inst.m_style = GWS_STATIC_TEXT;
		GameWindow *win = TheWindowManager->gogoGadgetStaticText(s_frame, WIN_STATUS_ENABLED | WIN_STATUS_NO_INPUT, 0, 0, 10, 10, &inst, &text, font, FALSE);
		if (win)
			win->winSetFont(font);
		colour(win, GameMakeColor(185, 192, 171, 255));
		return win;
	}

	GameWindow *newButton( const char *layout, const char *name, Int number, GameFont *font, const GameWindow *look )
	{
		WinInstanceData inst;
		inst.init();
		inst.m_decoratedNameString.format("%s:%s%d", layout, name, number);
		inst.m_id = TheNameKeyGenerator->nameToKey(inst.m_decoratedNameString);
		inst.m_style = GWS_PUSH_BUTTON | GWS_MOUSE_TRACK;
		GameWindow *win = TheWindowManager->gogoGadgetPushButton(s_frame, WIN_STATUS_ENABLED | WIN_STATUS_IMAGE, 0, 0, 10, 10, &inst, font, FALSE);
		if (win)
		{
			// the pictures of a stock button; our look is drawn instead of them
			WinInstanceData *to = win->winGetInstanceData();
			const WinInstanceData *from = const_cast<GameWindow *>(look)->winGetInstanceData();
			memcpy(to->m_enabledDrawData, from->m_enabledDrawData, sizeof(to->m_enabledDrawData));
			memcpy(to->m_disabledDrawData, from->m_disabledDrawData, sizeof(to->m_disabledDrawData));
			memcpy(to->m_hiliteDrawData, from->m_hiliteDrawData, sizeof(to->m_hiliteDrawData));
			win->winSetFont(font);
			GadgetButtonSetText(win, TheGameText->fetch("RUBIZH:LobSit"));
		}
		return win;
	}

	void panel( Int x0, Int y0, Real x, Int side )
	{
		const Real ux = unitX(), uy = unitY();
		const Color fill = side ? GameMakeColor(46, 20, 17, 235) : GameMakeColor(15, 26, 46, 235);
		const Color edge = side ? GameMakeColor(196, 86, 74, 255) : GameMakeColor(63, 115, 214, 255);
		const Color line = side ? GameMakeColor(92, 48, 42, 255) : GameMakeColor(38, 58, 96, 255);
		const Real thick = max(1.0f, uy * 0.8f);
		const Int left = x0 + REAL_TO_INT(x * ux), top = y0 + REAL_TO_INT(PANEL_Y * uy), wide = REAL_TO_INT(PANEL_W * ux), high = REAL_TO_INT((HEAD_H + SIDE * s_rowH) * uy);
		TheDisplay->drawFillRect(left, top, wide, high, fill);
		TheDisplay->drawOpenRect(left, top, wide, high, thick, edge);
		for (Int i = 0; i < SIDE; ++i)
		{
			const Int y = y0 + REAL_TO_INT((PANEL_Y + HEAD_H + i * s_rowH) * uy);
			// nobody here: the row is grey; my own row is warm
			if (!s_taken[side * SIDE + i])
				TheDisplay->drawFillRect(left + 2, y, wide - 4, REAL_TO_INT(s_rowH * uy) - 2, GameMakeColor(52, 54, 52, 255));
			if (s_mine == side * SIDE + i)
				TheDisplay->drawFillRect(left + 2, y, wide - 4, REAL_TO_INT(s_rowH * uy) - 2, GameMakeColor(242, 181, 58, 46));
			TheDisplay->drawFillRect(left + REAL_TO_INT(8 * ux), y, wide - REAL_TO_INT(16 * ux), max(1, REAL_TO_INT(thick)), line);
		}
	}

	void drawFrame( GameWindow *window, WinInstanceData *inst )
	{
		if (s_frameDraw)
			s_frameDraw(window, inst);
		if (window != s_frame || s_rowH <= 0.0f)
			return;
		Int x = 0, y = 0;
		window->winGetScreenPosition(&x, &y);
		panel(x, y, WEST_X, 0);
		panel(x, y, EAST_X, 1);
	}

	void create( const UALobbyParts& parts )
	{
		s_frame = parts.start->winGetParent();
		s_frameDraw = s_frame->winGetDrawFunc();
		s_frame->winSetDrawFunc(drawFrame);
		GameWindow *back = find(parts.layout, "ButtonBack"), *label = parts.limit, *big = find(parts.layout, "StaticTextTitle");
		GameFont *font = label ? label->winGetFont() : parts.start->winGetFont(), *bigFont = big ? big->winGetFont() : font;
		for (Int i = 0; i < SEATS; ++i)
		{
			s_sit[i] = newButton(parts.layout, "UASit", i, font, back ? back : parts.start);
			s_ready[i] = newText(parts.layout, "UAReady", i, font, TRUE);
			s_armyText[i] = newText(parts.layout, "UAArmy", i, font, FALSE);
			write(s_armyText[i], TheGameText->fetch("RUBIZH:LobArmy"));
		}
		for (Int i = 0; i < 2; ++i)
		{
			s_title[i] = newText(parts.layout, "UASide", i, bigFont, FALSE);
			s_count[i] = newText(parts.layout, "UACount", i, font, FALSE);
			write(s_title[i], TheGameText->fetch(i ? "RUBIZH:LobEast" : "RUBIZH:LobWest"));
			colour(s_title[i], i ? GameMakeColor(245, 169, 159, 255) : GameMakeColor(157, 188, 247, 255));
		}
		s_info = newText(parts.layout, "UAInfo", 0, font, FALSE, FALSE);
		write(s_info, TheGameText->fetch("RUBIZH:LobInfo"));
		s_cashText = newText(parts.layout, "UACash", 0, font, FALSE);
		write(s_cashText, TheGameText->fetch("RUBIZH:LobCash"));
	}

	// everybody has a seat of his own; free slots stand in the free seats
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
	s_frameDraw = nullptr;
	s_mine = -1;
	s_rowH = 0.0f;
	s_keep.clear();
	for (Int i = 0; i < SEATS; ++i)
		s_sit[i] = s_ready[i] = s_armyText[i] = nullptr;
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
	if (!s_frame)
		create(parts);

	const Bool host = !parts.network || game->amIHost();
	const Bool changed = giveSeats(game, host);

	s_keep.clear();
	s_rowH = parts.network ? 68.0f : 98.0f;
	const Real line = parts.network ? 23.0f : 26.0f, first = parts.network ? 8.0f : 18.0f, second = first + line + 7.0f;
	const GameSlot *me = game->getConstSlot(game->getLocalSlotNum());
	const Bool mayMove = isSeated(me) && (host || !me->isAccepted());
	Int people[2] = { 0, 0 };
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = game->getConstSlot(i);
		const Int seat = s_shown[i];
		if (!slot || seat < 0)
			continue;
		const Int side = seat < SIDE ? 0 : 1;
		const Real x = (side ? EAST_X : WEST_X) + 10.0f, y = PANEL_Y + HEAD_H + (seat % SIDE) * s_rowH;
		const Bool mine = i == game->getLocalSlotNum(), taken = slot->isOccupied(), person = slot->isHuman();
		people[side] += isSeated(slot);
		s_taken[seat] = taken;
		GameWindow *who = parts.player[i] ? parts.player[i] : (i == 0 ? parts.name : nullptr);
		place(who, x, y + first, mine && i == 0 ? 230.0f : 146.0f, line);
		if (parts.player[i])
			GadgetTextEntrySetTextColor(GadgetComboBoxGetEditBox(parts.player[i]), taken ? GameMakeColor(255, 255, 255, 255) : GameMakeColor(128, 132, 122, 255));
		place(s_sit[seat], x + 152.0f, y + first, 78.0f, line, !person && mayMove);
		place(s_ready[seat], x + 152.0f, y + first, 78.0f, line, parts.network && person && i != 0);
		write(s_ready[seat], TheGameText->fetch(slot->isAccepted() ? "RUBIZH:LobReady" : "RUBIZH:LobWait"));
		colour(s_ready[seat], slot->isAccepted() ? GameMakeColor(159, 210, 122, 255) : GameMakeColor(185, 192, 171, 255));
		place(s_armyText[seat], x, y + second, 42.0f, line, taken);
		place(parts.army[i], x + 46.0f, y + second, 184.0f, line, taken);
	}
	for (Int i = 0; i < 2; ++i)
	{
		const Real x = (i ? EAST_X : WEST_X) + 10.0f;
		place(s_title[i], x, PANEL_Y + 3.0f, 110.0f, HEAD_H - 6.0f);
		place(s_count[i], x + 140.0f, PANEL_Y + 3.0f, 92.0f, HEAD_H - 6.0f);
		UnicodeString text;
		text.format(TheGameText->fetch("RUBIZH:LobCount"), people[i]);
		write(s_count[i], text);
	}

	// the map is square on the screen
	GameWindow *picture = find(parts.layout, "MapWindow");
	const Real mapH = MAP_W * unitX() / unitY(), rows = HEAD_H + SIDE * s_rowH;
	const Real side = min(mapH, rows - (parts.network ? 0.0f : 74.0f)), wide = side * unitY() / unitX();
	place(picture, MAP_X + (MAP_W - wide) * 0.5f, PANEL_Y, wide, side);
	if (picture)
		for (GameWindow *spot = picture->winGetChild(); spot; spot = spot->winGetNext())
			if (!spot->winIsHidden())
				spot->winHide(TRUE);
	TheSupplyAndTechImageLocations.m_supplyPosList.clear();		// no marks on the picture
	TheSupplyAndTechImageLocations.m_techPosList.clear();
	place(s_info, MAP_X, PANEL_Y + side + 6.0f, MAP_W, max(10.0f, rows - side - 6.0f), rows - side > 60.0f);

	const Real foot = PANEL_Y + rows + (parts.network ? 7.0f : 16.0f);
	place(find(parts.layout, "StaticTextTitle"), 6.0f, 8.0f, parts.network ? 400.0f : 120.0f, 30.0f);
	place(s_cashText, 14.0f, foot, 44.0f, 24.0f);
	place(parts.cash, 60.0f, foot, 96.0f, 24.0f);
	if (parts.network)
	{
		place(parts.limit, 180.0f, foot, 220.0f, 24.0f);
		const Real chat = foot + 30.0f;
		place(find(parts.layout, "ListboxChatWindowLanGame"), 12.0f, chat, 694.0f, 441.0f - chat);
		place(find(parts.layout, "TextEntryChat"), 12.0f, 445.0f, 654.0f, 24.0f);
		place(find(parts.layout, "ButtonEmote"), 670.0f, 445.0f, 36.0f, 24.0f);
	}
	else
	{
		place(find(parts.layout, "StaticTextBattleHonors1"), 178.0f, foot, 96.0f, 24.0f);		// "game speed"
		place(find(parts.layout, "SliderGameSpeed"), 278.0f, foot, 100.0f, 24.0f);
		place(find(parts.layout, "StaticTextGameSpeed"), 386.0f, foot, 34.0f, 24.0f);
		place(parts.limit, 456.0f, foot, 230.0f, 24.0f);
	}
	const Real buttons = parts.network ? 474.0f : 458.0f, high = parts.network ? 34.0f : 40.0f;
	place(find(parts.layout, "ButtonBack"), 12.0f, buttons, 180.0f, high);
	place(parts.start, EAST_X, buttons, PANEL_W, high);

	// everything else of the stock screen is not needed here
	for (GameWindow *win = s_frame->winGetChild(); win; win = win->winGetNext())
		if (!s_keep.count(win) && !win->winIsHidden())
			win->winHide(TRUE);
	return changed;
}
