// UA build: our layout of the stock screens, see UAScreens.h

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/FileSystem.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/MultiplayerSettings.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/ScoreKeeper.h"
#include "GameClient/Display.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/Shell.h"
#include "GameClient/UAHistory.h"
#include "GameClient/UASkin.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UALobby.h"
#include "GameClient/UAScenes.h"
#include "GameClient/UAMenu.h"
#include "GameClient/UAMoment.h"
#include "GameClient/UAScreens.h"
#include "GameClient/UAStyle.h"
#include "GameClient/WindowLayout.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/VictoryConditions.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/LANGameInfo.h"
#include "GameNetwork/UAPause.h"
#include "GameNetwork/UARelay.h"

#include <map>
#include <set>
#include <time.h>
#include <vector>

extern Bool LANbuttonPushed;		// LanLobbyMenu.cpp

namespace
{
	using namespace uakit;

	GameWindow *find( const char *layout, const char *name )
	{
		AsciiString full;
		full.format("%s:%s", layout, name);
		return TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey(full));
	}

	void drawNothing( GameWindow *, WinInstanceData * ) {}

	/// a place on the display for a window inside of any others
	void place( GameWindow *win, Real x, Real y, Real w, Real h )
	{
		Int px0 = 0, py0 = 0;
		if (GameWindow *parent = win->winGetParent())
			parent->winGetScreenPosition(&px0, &py0);
		win->winSetPosition(left() + px(x) - px0, top() + px(y) - py0);
		win->winSetSize(px(w), px(h));
	}

	/// the ones to keep stay, what holds them covers the display and draws nothing, the rest goes
	Bool clear( GameWindow *win, const std::set<GameWindow *> &keep )
	{
		if (keep.count(win))
			return TRUE;
		std::set<GameWindow *> used;
		for (GameWindow *child = win->winGetChild(); child; child = child->winGetNext())
			if (clear(child, keep))
				used.insert(child);
		if (used.empty())
			return FALSE;
		for (GameWindow *child = win->winGetChild(); child; child = child->winGetNext())
			if (!used.count(child))
			{
				// a transition of the page may show a window again, out there it does not matter
				child->winHide(TRUE);
				child->winSetPosition(-20000, -20000);
			}
		win->winSetDrawFunc(drawNothing);
		return TRUE;
	}

	void fullScreen( GameWindow *win, const std::set<GameWindow *> &keep )
	{
		if (keep.count(win))
			return;
		Int x = 0, y = 0;
		if (GameWindow *parent = win->winGetParent())
			parent->winGetScreenPosition(&x, &y);
		win->winSetPosition(-x, -y);
		win->winSetSize(TheDisplay->getWidth(), TheDisplay->getHeight());
		for (GameWindow *child = win->winGetChild(); child; child = child->winGetNext())
			if (!child->winIsHidden())
				fullScreen(child, keep);
	}

	/// a button at its place, with our words and the size of its letters in units
	void button( GameWindow *win, Real x, Real y, Real w, Real h, const wchar_t *label, Real size )
	{
		place(win, x, y, w, h);
		if (GameFont *font = TheFontLibrary->getFont(AsciiString("UAOswald"), max(6, REAL_TO_INT(size * scale() * 0.75f + 0.5f)), FALSE))
			win->winSetFont(font);
		if (label)
			GadgetButtonSetText(win, UnicodeString(label));
	}

	/// what cannot be taken back has reddish letters
	void danger( GameWindow *win )
	{
		const Color red = rgb(0xffa08c), dark = GameMakeColor(0, 0, 0, 0);
		win->winSetEnabledTextColors(red, dark);
		win->winSetHiliteTextColors(rgb(0xffc4b6), dark);
	}

	void number( const char *key, Int value, Bool money, Real x, Real y, Real w, Real h, Bool best, Color plain )
	{
		// thousands apart, the best of a column in yellow
		UnicodeString t;
		if (value >= 1000)
			t.format(money ? L"$%d %03d" : L"%d %03d", value / 1000, value % 1000);
		else
			t.format(money ? L"$%d" : L"%d", value);
		text(key, t, best ? STRONG : BODY, 18.0f, x, y, w, h, 1, best ? rgb(BRIGHT) : plain);
	}

	/// the table of one battle, as large as the screen: after the battle and in the history
	void drawBattle( const UABattle& battle )
	{
		const std::vector<UABattleRow>& rows = battle.rows;
		fill(48.0f, 49.0f, 4.0f, 50.0f, rgb(AMBER));
		text("scoretitle", UnicodeString(battle.won > 0 ? UA_T(L"\u041f\u0415\u0420\u0415\u041c\u041e\u0413\u0410", L"VICTORY") : battle.won < 0 ? UA_T(L"\u041f\u041e\u0420\u0410\u0417\u041a\u0410", L"DEFEAT") : UA_T(L"\u0411\u0406\u0419 \u0417\u0410\u0412\u0415\u0420\u0428\u0415\u041d\u041e", L"BATTLE OVER")), TITLE, 46.0f,
			69.0f, 46.0f, 700.0f, 54.0f, -1, battle.won < 0 ? rgb(0xffb39c) : rgb(BRIGHT), TRUE);
		UnicodeString time;
		time.format(UA_T(L"\u0411\u0456\u0439 \u0442\u0440\u0438\u0432\u0430\u0432 %d:%02d", L"The battle took %d:%02d"), battle.seconds / 60, battle.seconds % 60);
		text("scoretime", time, BODY, 17.0f, 840.0f, 62.0f, 400.0f, 34.0f, 1, rgb(TEXT));

		const Real x = 40.0f, w = 1200.0f, right[4] = { 716.0f, 872.0f, 1044.0f, 1222.0f }, colW = 170.0f, rowH = rows.size() > 6 ? 38.0f : 46.0f, headH = 32.0f;
		const wchar_t *const heads[4] = { UA_T(L"\u0417\u043d\u0438\u0449\u0435\u043d\u043e", L"Destroyed"), UA_T(L"\u0412\u0442\u0440\u0430\u0447\u0435\u043d\u043e", L"Lost"), UA_T(L"\u0421\u043f\u043e\u0440\u0443\u0434 \u0437\u043d\u0435\u0441\u0435\u043d\u043e", L"Buildings razed"), UA_T(L"\u0417\u0430\u0440\u043e\u0431\u043b\u0435\u043d\u043e", L"Earned") };
		Int best[4] = { 1, 0, 1, 1 };
		for (size_t i = 0; i < rows.size(); ++i)
		{
			best[0] = max(best[0], rows[i].killed);
			best[2] = max(best[2], rows[i].razed);
			best[3] = max(best[3], rows[i].earned);
		}
		Real y = 116.0f;
		fill(x, y, w, 36.0f, rgb(0x0a0e08, 235));
		text("scoreh0", UnicodeString(UA_T(L"\u0413\u0440\u0430\u0432\u0435\u0446\u044c", L"Player")), BODY, 16.0f, x + 20.0f, y, 260.0f, 36.0f, -1, rgb(0xd3d8c6));
		text("scoreh1", UnicodeString(UA_T(L"\u0410\u0440\u043c\u0456\u044f", L"Army")), BODY, 16.0f, x + 340.0f, y, 200.0f, 36.0f, -1, rgb(0xd3d8c6));
		for (Int c = 0; c < 4; ++c)
		{
			char key[16];
			snprintf(key, sizeof(key), "scorec%d", c);
			text(key, UnicodeString(heads[c]), BODY, 16.0f, right[c] - colW, y, colW, 36.0f, 1, rgb(0xd3d8c6));
		}
		y += 36.0f;
		for (Int side = 0; side < 2; ++side)
		{
			Bool any = FALSE;
			for (size_t i = 0; i < rows.size(); ++i)
			{
				const UABattleRow& row = rows[i];
				if (row.side != side)
					continue;
				if (!any)
				{
					any = TRUE;
					fill(x, y, w, headH, side ? rgb(0x40211a, 235) : rgb(0x1b2a42, 235));
					text(side ? "scoreeast" : "scorewest", UnicodeString(battle.rubizh ? (side ? UA_T(L"\u0421\u0425\u0406\u0414", L"EAST") : UA_T(L"\u0417\u0410\u0425\u0406\u0414", L"WEST")) : (side ? UA_T(L"\u0421\u0423\u041f\u0420\u041e\u0422\u0418\u0412\u041d\u0418\u041a\u0418", L"ENEMIES") : UA_T(L"\u0422\u0412\u041e\u042f \u041a\u041e\u041c\u0410\u041d\u0414\u0410", L"YOUR TEAM"))),
						TITLE, 19.0f, x + 20.0f, y, 400.0f, headH, -1, side ? rgb(0xffb39c) : rgb(0xa9c9ff));
					y += headH;
				}
				char key[24];
				fill(x, y, w, rowH, row.own ? rgb(0x3a2f12, 235) : rgb(0x10150d, 225));
				fill(x, y + rowH - 1.0f, w, 1.0f, rgb(0x2c3425));
				fill(x + 4.0f, y + 8.0f, 4.0f, rowH - 16.0f, row.colour);
				const Color plain = row.own ? rgb(0xffe2a6) : rgb(TEXT);
				snprintf(key, sizeof(key), "scoren%d", (Int)i);
				const Bool deed = rowH > 40.0f;
				text(key, row.name, STRONG, 18.0f, x + 20.0f, deed ? y + 2.0f : y, 270.0f, deed ? 25.0f : rowH, -1, plain);
				if (deed)
				{
					snprintf(key, sizeof(key), "scored%d", (Int)i);
					text(key, UAHistory_deed(battle, i), BODY, 14.0f, x + 20.0f, y + 24.0f, 400.0f, 18.0f, -1, rgb(MUTED));
				}
				snprintf(key, sizeof(key), "scorea%d", (Int)i);
				text(key, row.army, BODY, 17.0f, x + 340.0f, y, 220.0f, rowH, -1, plain);
				const Int value[4] = { row.killed, row.lost, row.razed, row.earned };
				for (Int c = 0; c < 4; ++c)
				{
					snprintf(key, sizeof(key), "scorev%d%d", c, (Int)i);
					number(key, value[c], c == 3, right[c] - colW, y, colW, rowH, c != 1 && value[c] == best[c], plain);
				}
				y += rowH;
			}
		}
		edge(x, 116.0f, w, y - 116.0f);
	}

	// ---- the saved battles: our own rows over the list of the stock page, which keeps the choice and does the work
	const Real SAVES_Y = 104.0f, SAVES_H = 506.0f, SAVE_ROW = 56.0f;
	GameWindow *s_saves = nullptr;
	Bool s_overBattle = FALSE;		///< in a match, over the pause
	Int s_savesFirst = 0;

	Int savesSeen() { return (Int)((SAVES_H - 2.0f) / SAVE_ROW); }
	Int savesFirst()
	{
		s_savesFirst = max(0, min(GadgetListBoxGetNumEntries(s_saves) - savesSeen(), s_savesFirst));
		return s_savesFirst;
	}

	void drawSavesPage( GameWindow *, WinInstanceData * )
	{
		if (s_overBattle)
			TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), GameMakeColor(10, 13, 9, 232));
		else if (!UAStyle_backdrop())
			TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), rgb(0x0d110b));
		title(UnicodeString(s_overBattle ? UA_T(L"\u0417\u0411\u0415\u0420\u0415\u0416\u0415\u041d\u041d\u042f", L"SAVES") : UA_T(L"\u041f\u0420\u041e\u0414\u041e\u0412\u0416\u0418\u0422\u0418", L"CONTINUE")));
		uakit::panel(40.0f, SAVES_Y, 1200.0f, SAVES_H, rgb(0x0a0e08, 225));
	}

	void drawSaves( GameWindow *, WinInstanceData * )
	{
		if (!s_saves)
			return;
		const Int all = GadgetListBoxGetNumEntries(s_saves), first = savesFirst();
		if (all <= 0)
		{
			text("empty1", UnicodeString(UA_T(L"\u0422\u0443\u0442 \u0449\u0435 \u043d\u0435\u043c\u0430\u0454 \u0437\u0431\u0435\u0440\u0435\u0436\u0435\u043d\u044c", L"No saves yet")), STRONG, 20.0f, 60.0f, 320.0f, 1130.0f, 30.0f, 0, rgb(TEXT));
			text("empty2", UnicodeString(UA_T(L"\u0423 \u0431\u043e\u044e \u043d\u0430\u0442\u0438\u0441\u043d\u0438 Escape, \u0430 \u0442\u043e\u0434\u0456 \u00ab\u0417\u0431\u0435\u0440\u0435\u0433\u0442\u0438 \u0430\u0431\u043e \u0437\u0430\u0432\u0430\u043d\u0442\u0430\u0436\u0438\u0442\u0438\u00bb.", L"In a battle press Escape, then \"Save or load\".")), BODY, 16.0f, 60.0f, 352.0f, 1130.0f, 26.0f, 0, rgb(MUTED));
			return;
		}
		Int selected = -1;
		GadgetListBoxGetSelected(s_saves, &selected);
		for (Int n = 0; n < savesSeen() && first + n < all; ++n)
		{
			const Real y = SAVES_Y + 1.0f + n * SAVE_ROW;
			const Bool chosen = first + n == selected, fresh = GadgetListBoxGetItemData(s_saves, first + n) == nullptr;
			char key[24];
			snprintf(key, sizeof(key), "save%d", n);
			const Real on = glow(key, !chosen && BitIsSet(s_saves->winGetStatus(), WIN_STATUS_ENABLED) && isOver(41.0f, y, 1198.0f, SAVE_ROW - 1.0f));
			fill(43.0f, y, 1194.0f, SAVE_ROW - 1.0f, rgb(0x10150d, 225));
			if (!chosen)
				fill(43.0f, y, 4.0f, SAVE_ROW - 1.0f, rgb(0x6e7e52));
			rowLight(43.0f, y, 1194.0f, SAVE_ROW - 1.0f, on, chosen);
			snprintf(key, sizeof(key), "savename%d", n);
			UnicodeString name = GadgetListBoxGetText(s_saves, first + n, 0);
			if (fresh)
				name = UA_T(L"\u041d\u043e\u0432\u0435 \u0437\u0431\u0435\u0440\u0435\u0436\u0435\u043d\u043d\u044f", L"New save");
			else if (name.compareNoCase(L"ua rubizh 2") == 0)		// what the game called them before
				name = UA_T(L"\u0420\u0443\u0431\u0456\u0436", L"Rubizh");
			text(key, name, STRONG, 18.0f, 64.0f, y, 700.0f, SAVE_ROW - 1.0f, -1, chosen ? rgb(BRIGHT) : rgb(TEXT));
			if (fresh)
				continue;
			const SaveDate& date = ((const AvailableGameInfo *)GadgetListBoxGetItemData(s_saves, first + n))->saveGameInfo.date;
			tm at = {};
			at.tm_year = date.year - 1900;
			at.tm_mon = date.month - 1;
			at.tm_mday = date.day;
			at.tm_hour = date.hour;
			at.tm_min = date.minute;
			at.tm_isdst = -1;
			const UnicodeString when = UAHistory_when((Int64)mktime(&at));
			snprintf(key, sizeof(key), "savewhen%d", n);
			text(key, when, BODY, 16.0f, 800.0f, y, 420.0f, SAVE_ROW - 1.0f, 1, rgb(MUTED));
		}
		if (all > savesSeen())
		{
			const Real part = SAVES_H * savesSeen() / all;
			fill(1235.0f, SAVES_Y + (SAVES_H - part) * first / (all - savesSeen()), 4.0f, part, rgb(AMBER, 190));
		}
	}

	WindowMsgHandledType savesInput( GameWindow *, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		if (msg == GWM_CHAR || !s_saves)
			return MSG_IGNORED;
		if (msg == GWM_WHEEL_UP)
			--s_savesFirst;
		else if (msg == GWM_WHEEL_DOWN)
			++s_savesFirst;
		else if (msg == GWM_LEFT_UP && BitIsSet(s_saves->winGetStatus(), WIN_STATUS_ENABLED))
		{
			static UnsignedInt s_at = 0;
			static Int s_row = -1;
			for (Int n = 0; n < savesSeen() && savesFirst() + n < GadgetListBoxGetNumEntries(s_saves); ++n)
				if (isOver(41.0f, SAVES_Y + 1.0f + n * SAVE_ROW, 1198.0f, SAVE_ROW - 1.0f))
				{
					const Int row = s_savesFirst + n;
					const UnsignedInt now = timeGetTime();
					const Bool twice = s_row == row && now - s_at < 450;
					s_row = row;
					s_at = now;
					click();
					GadgetListBoxSetSelected(s_saves, row);
					GameWindow *owner = s_saves->winGetOwner();
					if (twice && owner)
						TheWindowManager->winSendSystemMsg(owner, GLM_DOUBLE_CLICKED, (WindowMsgData)s_saves, row);
					break;
				}
		}
		return MSG_HANDLED;
	}

	// ---- the questions of that page, and every message of the game
	struct Ask { const char *window, *yes, *no; Bool harm; const wchar_t *title[2], *line[2], *yesText[2], *noText[2]; };
	const Ask ASKS[] = {
		{ "LoadConfirmParent", "ButtonLoadConfirm", "ButtonLoadCancel", TRUE, { L"\u0417\u0410\u0412\u0410\u041d\u0422\u0410\u0416\u0418\u0422\u0418 \u0411\u0406\u0419?", L"LOAD THE BATTLE?" }, { L"\u0422\u0435\u043f\u0435\u0440\u0456\u0448\u043d\u0456\u0439 \u0431\u0456\u0439 \u0431\u0443\u0434\u0435 \u0432\u0442\u0440\u0430\u0447\u0435\u043d\u043e.", L"The present battle will be lost." }, { L"\u0417\u0430\u0432\u0430\u043d\u0442\u0430\u0436\u0438\u0442\u0438", L"Load" }, { L"\u041b\u0438\u0448\u0438\u0442\u0438\u0441\u044f", L"Stay" } },
		{ "OverwriteConfirmParent", "ButtonOverwriteConfirm", "ButtonOverwriteCancel", TRUE, { L"\u0417\u0410\u041f\u0418\u0421\u0410\u0422\u0418 \u041f\u041e\u0412\u0415\u0420\u0425?", L"SAVE OVER IT?" }, { L"\u0421\u0442\u0430\u0440\u0435 \u0437\u0431\u0435\u0440\u0435\u0436\u0435\u043d\u043d\u044f \u0437\u043d\u0438\u043a\u043d\u0435.", L"The old save will be gone." }, { L"\u0417\u0430\u043f\u0438\u0441\u0430\u0442\u0438", L"Save" }, { L"\u041d\u0456", L"No" } },
		{ "SaveDescParent", "ButtonSaveDescConfirm", "ButtonSaveDescCancel", FALSE, { L"\u041d\u0410\u0417\u0412\u0410 \u0417\u0411\u0415\u0420\u0415\u0416\u0415\u041d\u041d\u042f", L"NAME OF THE SAVE" }, { nullptr, nullptr }, { L"\u0417\u0431\u0435\u0440\u0435\u0433\u0442\u0438", L"Save" }, { L"\u041d\u0430\u0437\u0430\u0434", L"Back" } },
		{ "DeleteConfirmParent", "ButtonDeleteConfirm", "ButtonDeleteCancel", TRUE, { L"\u0412\u0418\u0414\u0410\u041b\u0418\u0422\u0418 \u0417\u0411\u0415\u0420\u0415\u0416\u0415\u041d\u041d\u042f?", L"DELETE THE SAVE?" }, { L"\u0419\u043e\u0433\u043e \u043d\u0435 \u043c\u043e\u0436\u043d\u0430 \u0431\u0443\u0434\u0435 \u043f\u043e\u0432\u0435\u0440\u043d\u0443\u0442\u0438.", L"It cannot be brought back." }, { L"\u0412\u0438\u0434\u0430\u043b\u0438\u0442\u0438", L"Delete" }, { L"\u041b\u0438\u0448\u0438\u0442\u0438", L"Keep" } } };
	const Real ASK_X = 400.0f, ASK_Y = 254.0f, ASK_W = 480.0f, ASK_H = 200.0f;

	void drawBox( Real y, Real h )
	{
		TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), GameMakeColor(6, 8, 5, 150));
		uakit::panel(ASK_X, y, ASK_W, h, rgb(0x0d110b));
		fill(ASK_X + 28.0f, y + 12.0f, 36.0f, 3.0f, rgb(AMBER));
	}

	void drawAsk( GameWindow *window, WinInstanceData * )
	{
		const Ask& ask = ASKS[(size_t)window->winGetUserData()];
		drawBox(ASK_Y, ASK_H);
		text("saveask1", UnicodeString(UA_T(ask.title[0], ask.title[1])), TITLE, 28.0f, ASK_X + 28.0f, ASK_Y + 18.0f, 430.0f, 40.0f, -1, rgb(TEXT));
		if (ask.line[0])
			text("saveask2", UnicodeString(UA_T(ask.line[0], ask.line[1])), BODY, 16.0f, ASK_X + 28.0f, ASK_Y + 66.0f, 430.0f, 28.0f, -1, rgb(MUTED));
	}

	/// the safe answer on the right, large and yellow, the other one beside it
	void answers( GameWindow *yes, const wchar_t *yesText, GameWindow *no, const wchar_t *noText, Bool harm, Real y )
	{
		GameWindow *right = harm ? no : yes, *other = harm ? yes : no;
		if (right)
			button(right, ASK_X + 252.0f, y, 200.0f, 48.0f, harm ? noText : yesText, 20.0f);
		if (other)
			button(other, right ? ASK_X + 28.0f : ASK_X + 252.0f, y, 200.0f, 48.0f, harm ? yesText : noText, 18.0f);
		if (harm && yes)
			danger(yes);
	}

	void layAsk( const char *page, Int which )
	{
		const Ask& ask = ASKS[which];
		GameWindow *window = find(page, ask.window), *yes = find(page, ask.yes), *no = find(page, ask.no), *entry = find(page, "EntryDesc");
		if (!window || !yes || !no)
			return;
		std::set<GameWindow *> keep;
		keep.insert(yes);
		keep.insert(no);
		if (!ask.line[0] && entry)
			keep.insert(entry);
		clear(window, keep);
		fullScreen(window, keep);
		window->winSetDrawFunc(drawAsk);
		window->winSetUserData((void *)(size_t)which);
		answers(yes, UA_T(ask.yesText[0], ask.yesText[1]), no, UA_T(ask.noText[0], ask.noText[1]), ask.harm, ASK_Y + 126.0f);
		if (!ask.line[0] && entry)
			place(entry, ASK_X + 28.0f, ASK_Y + 70.0f, ASK_W - 56.0f, 38.0f);
		window->winHide(TRUE);
		window->winBringToTop();
	}

	struct Message { UnicodeString title; Real y, h; };
	std::map<GameWindow *, Message> s_messages;		// a message can wait under another one

	UnicodeString capitals( const UnicodeString& s )
	{
		UnicodeString out;
		for (const WideChar *c = s.str(); *c; ++c)
			out.concat((WideChar)((*c >= L'a' && *c <= L'z') || (*c >= 0x430 && *c <= 0x44f) ? *c - 32 : *c >= 0x450 && *c <= 0x45f ? *c - 80 : *c == 0x491 ? 0x490 : *c));
		return out;
	}

	void drawMessage( GameWindow *window, WinInstanceData * )
	{
		const Message& m = s_messages[window];
		drawBox(m.y, m.h);
		text("message", m.title, TITLE, 26.0f, ASK_X + 28.0f, m.y + 18.0f, ASK_W - 56.0f, 40.0f, -1, rgb(TEXT));
	}
}

Bool UAScreens_hasSaves()
{
	FilenameList names;
	if (TheFileSystem && TheGameState)
		TheFileSystem->getFileListInDirectory(TheGameState->getSaveDirectory(), "*.sav", names, FALSE);
	return !names.empty();
}

void UAScreens_saves( WindowLayout *layout, Bool overBattle )
{
	const char *const page = overBattle ? "PopupSaveLoad.wnd" : "SaveLoad.wnd";
	GameWindow *list = find(page, "ListboxGames"), *root = layout ? layout->getFirstWindow() : nullptr;
	GameWindow *back = find(page, "ButtonBack"), *save = find(page, "ButtonSave"), *load = find(page, "ButtonLoad"), *remove = find(page, "ButtonDelete");
	if (!UAStyle_on() || !list || !root || !back || !load || !remove)
		return;
	s_saves = list;
	s_overBattle = overBattle;
	s_savesFirst = 0;

	std::set<GameWindow *> keep;
	keep.insert(list);
	keep.insert(back);
	keep.insert(load);
	keep.insert(remove);
	if (overBattle && save)
		keep.insert(save);
	std::set<GameWindow *> all = keep;
	for (Int i = 0; i < ARRAY_SIZE(ASKS); ++i)
		if (GameWindow *ask = find(page, ASKS[i].window))
			all.insert(ask);
	clear(root, all);
	fullScreen(root, all);
	root->winSetDrawFunc(drawSavesPage);
	list->winSetPosition(-20000, -20000);

	button(back, 40.0f, 626.0f, 207.0f, 56.0f, UA_T(L"\u041d\u0430\u0437\u0430\u0434", L"Back"), 18.0f);
	button(remove, overBattle ? 520.0f : 780.0f, 626.0f, 200.0f, 56.0f, UA_T(L"\u0412\u0438\u0434\u0430\u043b\u0438\u0442\u0438", L"Delete"), 18.0f);
	danger(remove);
	if (overBattle && save)
	{
		button(load, 740.0f, 626.0f, 240.0f, 56.0f, UA_T(L"\u0417\u0430\u0432\u0430\u043d\u0442\u0430\u0436\u0438\u0442\u0438", L"Load"), 18.0f);
		button(save, 1000.0f, 626.0f, 240.0f, 56.0f, UA_T(L"\u0417\u0431\u0435\u0440\u0435\u0433\u0442\u0438", L"Save"), 22.0f);
	}
	else
		button(load, 1000.0f, 626.0f, 240.0f, 56.0f, UA_T(L"\u041f\u0440\u043e\u0434\u043e\u0432\u0436\u0438\u0442\u0438 \u0431\u0456\u0439", L"Continue"), 22.0f);

	// the popup of a match is opened again and again, the rows are made once
	const NameKeyType rowsId = TheNameKeyGenerator->nameToKey(overBattle ? "UAScreens:SavesInBattle" : "UAScreens:Saves");
	if (GameWindow *made = TheWindowManager->winGetWindowFromId(root, rowsId))
	{
		made->winHide(FALSE);			// clear() has just put it away
		place(made, 40.0f, SAVES_Y, 1200.0f, SAVES_H);
	}
	else if (GameWindow *rows = TheWindowManager->winCreate(root, WIN_STATUS_ENABLED, left() + px(40.0f), top() + px(SAVES_Y), px(1200.0f), px(SAVES_H), nullptr, nullptr))
	{
		rows->winSetWindowId(rowsId);
		rows->winSetDrawFunc(drawSaves);
		rows->winSetInputFunc(savesInput);
	}
	for (Int i = 0; i < ARRAY_SIZE(ASKS); ++i)
		layAsk(page, i);
	if (GadgetListBoxGetNumEntries(list) > 0)
		GadgetListBoxSetSelected(list, 0);
}

UnicodeString UAScreens_saveName()
{
	UnicodeString name;
	const time_t now = time(nullptr);
	if (const tm *t = localtime(&now))
		name.format(UA_T(L"\u0420\u0443\u0431\u0456\u0436 %02d.%02d %02d:%02d", L"Rubizh %02d.%02d %02d:%02d"), t->tm_mday, t->tm_mon + 1, t->tm_hour, t->tm_min);
	return name;
}

void UAScreens_message( GameWindow *box, const char *page, const UnicodeString& titleText, const UnicodeString& body, Bool harm )
{
	GameWindow *parent = find(page, "MessageBoxParent"), *words = find(page, "StaticTextMessage");
	if (!UAStyle_on() || !box || !parent || !words)
		return;
	// the newest box of this kind is the one that find() gives
	GameWindow *yes = nullptr, *no = nullptr, *cancel = nullptr;
	for (Int i = 0; i < 4; ++i)
	{
		static const char *const NAMES[] = { "ButtonOk", "ButtonYes", "ButtonNo", "ButtonCancel" };
		GameWindow *b = find(page, NAMES[i]);
		if (!b || b->winIsHidden())
			continue;
		(i < 2 ? yes : i == 2 ? no : cancel) = b;
	}
	if (!no && cancel)
	{
		no = cancel;
		cancel = nullptr;
	}
	std::set<GameWindow *> keep;
	keep.insert(words);
	if (yes) keep.insert(yes);
	if (no) keep.insert(no);
	if (cancel) keep.insert(cancel);
	clear(box, keep);
	fullScreen(box, keep);

	// as high as its words need
	Int lines = 1, length = 0;
	for (const WideChar *c = body.str(); *c; ++c)
		if (*c == L'\n' || ++length > 46)
		{
			++lines;
			length = 0;
		}
	Message m;
	m.title = capitals(titleText);
	m.h = 142.0f + 24.0f * lines;
	m.y = 354.0f - m.h * 0.5f;
	s_messages[parent] = m;
	box->winSetDrawFunc(drawNothing);
	parent->winSetDrawFunc(drawMessage);
	place(words, ASK_X + 28.0f, m.y + 62.0f, ASK_W - 56.0f, 24.0f * lines);
	if (GameFont *font = TheFontLibrary->getFont(AsciiString("UAInter"), max(6, REAL_TO_INT(16.0f * scale() * 0.75f + 0.5f)), FALSE))
		words->winSetFont(font);
	words->winSetEnabledTextColors(rgb(MUTED), GameMakeColor(0, 0, 0, 0));
	const Real y = m.y + m.h - 68.0f;
	const Bool alone = !no;
	answers(yes, alone ? UA_T(L"\u0413\u0430\u0440\u0430\u0437\u0434", L"OK") : UA_T(L"\u0422\u0430\u043a", L"Yes"), no, UA_T(L"\u041d\u0456", L"No"), harm && !alone, y);
	if (cancel)
		button(cancel, ASK_X + 28.0f, y - 56.0f, 200.0f, 44.0f, UA_T(L"\u0421\u043a\u0430\u0441\u0443\u0432\u0430\u0442\u0438", L"Cancel"), 18.0f);
}

// ------------------------------------------------------------------------------------------------
// The network game: rooms on the left, one click to go in, who is here on the right, chat below
namespace
{
	const char *const NET = "LanLobbyMenu.wnd";
	const Real ROOMS_X = 40.0f, ROOMS_W = 790.0f, NET_Y = 104.0f, ROOMS_H = 300.0f, ROOM_H = 60.0f, WHO_X = 846.0f, WHO_W = 394.0f, CHAT_Y = 420.0f;
	GameWindow *s_players = nullptr;
	Int s_roomsFirst = 0;

	void panel( const char *key, const wchar_t *label, Real x, Real y, Real w, Real h )
	{
		fill(x + 1.0f, y + 1.0f, w - 2.0f, h - 2.0f, rgb(0x0a0e08, 225));
		fill(x + 1.0f, y + 1.0f, w - 2.0f, 31.0f, rgb(0x161c11, 245));
		edge(x, y, w, h);
		text(key, UnicodeString(label), STRONG, 16.0f, x + 16.0f, y, w - 32.0f, 32.0f, -1, rgb(MUTED));
	}

	void drawNet( GameWindow *, WinInstanceData * )
	{
		if (!UAStyle_backdrop())
			TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), rgb(0x0d110b));
		title(UnicodeString(UA_T(L"\u041e\u041d\u041b\u0410\u0419\u041d", L"ONLINE")));
		// a word and a dot, not a line in the chat
		if (UARelay_enabled())
		{
			const Bool on = UARelay_state() == UARELAY_ONLINE;
			const Real w = text("netstate", UnicodeString(on ? UA_T(L"\u0417'\u0454\u0434\u043d\u0430\u043d\u043e", L"Connected") : UA_T(L"\u0417'\u0454\u0434\u043d\u0443\u0454\u043c\u043e\u0441\u044f...", L"Connecting...")), BODY, 16.0f, 900.0f, 36.0f, 340.0f, 30.0f, 1, rgb(on ? TEXT : MUTED));
			fill(1240.0f - w - 20.0f, 46.0f, 10.0f, 10.0f, on ? rgb(0x8fae5a) : rgb(AMBER, 120 + (Int)(100 * sinf((timeGetTime() & 0xffff) / 240.0f))));
		}
		panel("netrooms", UA_T(L"\u041a\u0456\u043c\u043d\u0430\u0442\u0438", L"Rooms"), ROOMS_X, NET_Y, ROOMS_W, ROOMS_H);
		panel("netwho", UA_T(L"\u0423 \u043c\u0435\u0440\u0435\u0436\u0456", L"Online now"), WHO_X, NET_Y, WHO_W, ROOMS_H);
		panel("netchat", UA_T(L"\u0427\u0430\u0442", L"Chat"), 40.0f, CHAT_Y, 1200.0f, 190.0f);
		text("netname", UnicodeString(UA_T(L"\u0422\u0432\u043e\u0454 \u0456\u043c'\u044f", L"Your name")), BODY, 14.0f, WHO_X + 16.0f, NET_Y + ROOMS_H - 46.0f, 90.0f, 34.0f, -1, rgb(MUTED));
		for (Int i = 0; s_players && i < GadgetListBoxGetNumEntries(s_players) && i < 8; ++i)
		{
			char key[16];
			snprintf(key, sizeof(key), "netp%d", i);
			const Real y = NET_Y + 40.0f + 26.0f * i;
			fill(WHO_X + 18.0f, y + 9.0f, 7.0f, 7.0f, rgb(0x8fae5a));
			text(key, GadgetListBoxGetText(s_players, i, 0), BODY, 16.0f, WHO_X + 36.0f, y, 340.0f, 25.0f, -1, rgb(TEXT));
		}
	}

	const Real DIRECT_X = 320.0f, DIRECT_Y = 190.0f;

	void drawDirect( GameWindow *, WinInstanceData * )
	{
		if (!UAStyle_backdrop())
			TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), rgb(0x0d110b));
		title(UnicodeString(UA_T(L"\u0417\u0410 \u0410\u0414\u0420\u0415\u0421\u041e\u042e", L"BY ADDRESS")));
		panel("direct", UA_T(L"\u0413\u0440\u0430 \u0431\u0435\u0437 \u0441\u0435\u0440\u0432\u0435\u0440\u0430: \u043e\u0434\u0438\u043d \u0447\u0435\u043a\u0430\u0454, \u0434\u0440\u0443\u0433\u0438\u0439 \u0432\u0432\u043e\u0434\u0438\u0442\u044c \u0439\u043e\u0433\u043e \u0430\u0434\u0440\u0435\u0441\u0443", L"A game without the server: one waits, the other enters the address"), DIRECT_X, DIRECT_Y, 640.0f, 232.0f);
		const wchar_t *const words[] = { UA_T(L"\u0422\u0432\u043e\u0454 \u0456\u043c'\u044f", L"Your name"), UA_T(L"\u0422\u0432\u043e\u044f \u0430\u0434\u0440\u0435\u0441\u0430", L"Your address"), UA_T(L"\u0410\u0434\u0440\u0435\u0441\u0430 \u0434\u0440\u0443\u0433\u0430", L"Friend's address") };
		for (Int i = 0; i < 3; ++i)
		{
			char key[16];
			snprintf(key, sizeof(key), "direct%d", i);
			text(key, UnicodeString(words[i]), BODY, 16.0f, DIRECT_X + 28.0f, DIRECT_Y + 60.0f + 52.0f * i, 165.0f, 36.0f, -1, rgb(MUTED));
		}
	}

	/// what keeps the player out of a room, nullptr = nothing
	const wchar_t *closed( LANGameInfo *room, Int people )
	{
		return room->isGameInProgress() ? UA_T(L"\u0411\u0456\u0439 \u0443\u0436\u0435 \u0439\u0434\u0435", L"In battle") : !room->hasCompatibleSimulation() ? UA_T(L"\u0406\u043d\u0448\u0430 \u0432\u0435\u0440\u0441\u0456\u044f \u0433\u0440\u0438", L"Other version") : people >= 6 ? UA_T(L"\u041d\u0435\u043c\u0430\u0454 \u043c\u0456\u0441\u0446\u044c", L"Full") : nullptr;
	}

	/// places taken by people and bots; an open or closed place has a name too ("Open"), so names do not tell
	Int inside( LANGameInfo *room )
	{
		Int people = 0;
		for (Int i = 0; i < MAX_SLOTS; ++i)
			if (room->getConstSlot(i)->isOccupied())
				++people;
		return people;
	}

	Real roomY( Int n ) { return NET_Y + 33.0f + n * ROOM_H; }
	const Int ROOMS_SEEN = 4;
	Bool overDoor( Int n ) { return isOver(ROOMS_X + ROOMS_W - 176.0f, roomY(n) + 9.0f, 160.0f, ROOM_H - 19.0f); }

	void drawRooms( GameWindow *, WinInstanceData * )
	{
		Int all = 0;
		while (TheLAN && TheLAN->LookupGameByListOffset(all))
			++all;
		s_roomsFirst = max(0, min(all - ROOMS_SEEN, s_roomsFirst));
		if (all == 0)
		{
			text("netnone1", UnicodeString(UA_T(L"\u041f\u043e\u043a\u0438 \u0449\u043e \u0436\u043e\u0434\u043d\u043e\u0457 \u043a\u0456\u043c\u043d\u0430\u0442\u0438", L"No rooms yet")), STRONG, 20.0f, ROOMS_X, NET_Y + 130.0f, ROOMS_W, 30.0f, 0, rgb(TEXT));
			text("netnone2", UnicodeString(UA_T(L"\u0421\u0442\u0432\u043e\u0440\u0438 \u0441\u0432\u043e\u044e, \u0456 \u0434\u0440\u0443\u0437\u0456 \u043f\u043e\u0431\u0430\u0447\u0430\u0442\u044c \u0457\u0457 \u0442\u0443\u0442.", L"Open one and your friends see it here.")), BODY, 16.0f, ROOMS_X, NET_Y + 162.0f, ROOMS_W, 26.0f, 0, rgb(MUTED));
			return;
		}
		for (Int n = 0; n < ROOMS_SEEN && s_roomsFirst + n < all; ++n)
		{
			LANGameInfo *room = TheLAN->LookupGameByListOffset(s_roomsFirst + n);
			const Int people = inside(room);
			const wchar_t *why = closed(room, people);
			const Real y = roomY(n);
			char key[24];
			fill(ROOMS_X + 1.0f, y, ROOMS_W - 2.0f, ROOM_H - 1.0f, rgb(0x10150d, 235));
			fill(ROOMS_X + 1.0f, y, 4.0f, ROOM_H - 1.0f, why ? rgb(0x6e7e52) : rgb(AMBER));
			snprintf(key, sizeof(key), "netroom%d", n);
			text(key, room->getPlayerName(0), STRONG, 18.0f, ROOMS_X + 22.0f, y + 6.0f, 340.0f, 26.0f, -1, rgb(TEXT));
			UnicodeString others;
			for (Int i = 1; i < MAX_SLOTS; ++i)
				if (room->getConstSlot(i)->isHuman())
				{
					others.concat(others.isEmpty() ? UA_T(L"\u0456 ", L"and ") : L", ");
					others.concat(room->getPlayerName(i));
				}
			snprintf(key, sizeof(key), "netin%d", n);
			text(key, others.isEmpty() ? UnicodeString(UA_T(L"\u0447\u0435\u043a\u0430\u0454 \u043d\u0430 \u0434\u0440\u0443\u0437\u0456\u0432", L"waits for friends")) : others, BODY, 14.0f, ROOMS_X + 22.0f, y + 31.0f, 420.0f, 22.0f, -1, rgb(MUTED));
			UnicodeString count;
			count.format(UA_T(L"%d \u0437 6", L"%d of 6"), people);
			snprintf(key, sizeof(key), "netcount%d", n);
			text(key, count, BODY, 16.0f, ROOMS_X + 470.0f, y, 110.0f, ROOM_H - 1.0f, 1, rgb(TEXT));
			snprintf(key, sizeof(key), "netdoor%d", n);
			if (why)
			{
				text(key, UnicodeString(why), BODY, 14.0f, ROOMS_X + ROOMS_W - 176.0f, y, 160.0f, ROOM_H - 1.0f, 0, rgb(MUTED));
				continue;
			}
			const Real on = glow(key, overDoor(n));
			const Real drop = plate(ROOMS_X + ROOMS_W - 176.0f, y + 9.0f, 160.0f, ROOM_H - 19.0f, on);
			text(key, UnicodeString(UA_T(L"\u0423\u0432\u0456\u0439\u0442\u0438", L"Join")), TITLE, 18.0f, ROOMS_X + ROOMS_W - 176.0f, y + 9.0f + drop, 160.0f, ROOM_H - 19.0f, 0, rgb(BRIGHT));
		}
	}

	WindowMsgHandledType roomsInput( GameWindow *, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		if (msg == GWM_CHAR)
			return MSG_IGNORED;
		if (msg == GWM_WHEEL_UP)
			--s_roomsFirst;
		else if (msg == GWM_WHEEL_DOWN)
			++s_roomsFirst;
		else if (msg == GWM_LEFT_UP && TheLAN && !LANbuttonPushed)
			for (Int n = 0; n < ROOMS_SEEN; ++n)
				if (LANGameInfo *room = overDoor(n) ? TheLAN->LookupGameByListOffset(s_roomsFirst + n) : nullptr)
				{
					const Bool shut = closed(room, inside(room)) != nullptr;
					click(shut);
					if (!shut)
						TheLAN->RequestGameJoin(room);
					break;
				}
		return MSG_HANDLED;
	}
}

void UAScreens_online( WindowLayout *layout )
{
	GameWindow *root = layout ? layout->getFirstWindow() : nullptr;
	GameWindow *back = find(NET, "ButtonBack"), *host = find(NET, "ButtonHost"), *direct = find(NET, "ButtonDirectConnect");
	GameWindow *chat = find(NET, "ListboxChatWindowLanLobby"), *entry = find(NET, "TextEntryChat"), *send = find(NET, "ButtonEmote"), *name = find(NET, "TextEntryPlayerName");
	s_players = find(NET, "ListboxPlayers");
	GameWindow *games = find(NET, "ListboxGames");
	if (!UAStyle_on() || !root || !back || !host || !chat || !entry || !send || !name || !s_players || !games)
		return;
	std::set<GameWindow *> keep;
	GameWindow *const stay[] = { back, host, chat, entry, send, name, s_players, games };
	for (GameWindow *w : stay)
		keep.insert(w);
	const Bool byAddress = direct && !UARelay_enabled();
	if (byAddress)
		keep.insert(direct);
	clear(root, keep);
	fullScreen(root, keep);
	root->winSetDrawFunc(drawNet);
	// the lists go on being filled out of sight, the rows are ours
	s_players->winSetPosition(-20000, -20000);
	games->winSetPosition(-20000, -20000);
	s_roomsFirst = 0;

	button(back, 40.0f, 626.0f, 207.0f, 56.0f, UA_T(L"\u041d\u0430\u0437\u0430\u0434", L"Back"), 18.0f);
	button(host, 960.0f, 626.0f, 280.0f, 56.0f, UA_T(L"\u0421\u0442\u0432\u043e\u0440\u0438\u0442\u0438 \u043a\u0456\u043c\u043d\u0430\u0442\u0443", L"Open a room"), 22.0f);
	if (byAddress)
		button(direct, 720.0f, 626.0f, 220.0f, 56.0f, UA_T(L"\u0417\u0430 \u0430\u0434\u0440\u0435\u0441\u043e\u044e", L"By address"), 18.0f);
	place(name, WHO_X + 112.0f, NET_Y + ROOMS_H - 46.0f, WHO_W - 128.0f, 34.0f);
	place(chat, 48.0f, CHAT_Y + 36.0f, 1184.0f, 108.0f);
	GadgetListBoxSetEnabledBorderColor(chat, WIN_COLOR_UNDEFINED);			// it lies in our panel
	GadgetListBoxSetHiliteBorderColor(chat, WIN_COLOR_UNDEFINED);
	place(entry, 48.0f, CHAT_Y + 150.0f, 1134.0f, 32.0f);
	place(send, 1190.0f, CHAT_Y + 150.0f, 42.0f, 32.0f);
	if (GameFont *font = TheFontLibrary->getFont(AsciiString("UAInter"), max(6, REAL_TO_INT(16.0f * scale() * 0.75f + 0.5f)), FALSE))
	{
		chat->winSetFont(font);
		entry->winSetFont(font);
		name->winSetFont(font);
	}
	if (GameWindow *rows = TheWindowManager->winCreate(root, WIN_STATUS_ENABLED, left() + px(ROOMS_X), top() + px(NET_Y + 33.0f), px(ROOMS_W), px(ROOMS_H - 34.0f), nullptr, nullptr))
	{
		rows->winSetDrawFunc(drawRooms);
		rows->winSetInputFunc(roomsInput);
	}
}

void UAScreens_direct( WindowLayout *layout )
{
	const char *const page = "NetworkDirectConnect.wnd";
	GameWindow *root = layout ? layout->getFirstWindow() : nullptr;
	GameWindow *back = find(page, "ButtonBack"), *host = find(page, "ButtonHost"), *join = find(page, "ButtonJoin");
	GameWindow *name = find(page, "EditPlayerName"), *address = find(page, "ComboboxRemoteIP"), *own = find(page, "StaticLocalIP");
	if (!UAStyle_on() || !root || !back || !host || !join || !name || !address || !own)
		return;
	std::set<GameWindow *> keep;
	GameWindow *const stay[] = { back, host, join, name, address, own };
	for (GameWindow *w : stay)
		keep.insert(w);
	clear(root, keep);
	fullScreen(root, keep);
	root->winSetDrawFunc(drawDirect);
	button(back, 40.0f, 626.0f, 207.0f, 56.0f, UA_T(L"\u041d\u0430\u0437\u0430\u0434", L"Back"), 18.0f);
	button(host, 720.0f, 626.0f, 220.0f, 56.0f, UA_T(L"\u0427\u0435\u043a\u0430\u0442\u0438 \u0434\u0440\u0443\u0433\u0430", L"Wait for a friend"), 18.0f);
	button(join, 960.0f, 626.0f, 280.0f, 56.0f, UA_T(L"\u041f\u0440\u0438\u0454\u0434\u043d\u0430\u0442\u0438\u0441\u044f", L"Join"), 22.0f);
	place(name, DIRECT_X + 200.0f, DIRECT_Y + 60.0f, 380.0f, 36.0f);
	place(own, DIRECT_X + 200.0f, DIRECT_Y + 112.0f, 380.0f, 36.0f);
	place(address, DIRECT_X + 200.0f, DIRECT_Y + 164.0f, 380.0f, 36.0f);
	if (GameFont *font = TheFontLibrary->getFont(AsciiString("UAInter"), max(6, REAL_TO_INT(16.0f * scale() * 0.75f + 0.5f)), FALSE))
	{
		name->winSetFont(font);
		own->winSetFont(font);
		address->winSetFont(font);
		if (GameWindow *box = GadgetComboBoxGetEditBox(address))
			box->winSetFont(font);
	}
}
// ------------------------------------------------------------------------------------------------
// The load screen: West on the left, East on the right, morning light grows over the front with the progress
namespace
{
	struct LoadSlot { Bool used, bot; Int side, percent; UnicodeString name, army; const Image *badge; Color colour; };
	LoadSlot s_load[MAX_SLOTS];
	Real s_loadShown = 0.0f;
	Int s_loadOwn = -1, s_loadTip = 0;
	UnsignedInt s_loadAt = 0;

	void drawLoadSide( Int side )
	{
		const Bool east = side == 1;
		const Real x = east ? 852.0f : 48.0f, w = 380.0f, rowH = 72.0f;
		const Int align = east ? 1 : -1;
		const Color tint = east ? rgb(0xffb39c) : rgb(0xa9c9ff);
		text(east ? "loadeast" : "loadwest", UnicodeString(east ? UA_T(L"\u0421\u0425\u0406\u0414", L"EAST") : UA_T(L"\u0417\u0410\u0425\u0406\u0414", L"WEST")), TITLE, 40.0f, x, 40.0f, w, 52.0f, align, tint, TRUE);
		fill(east ? x + w - 96.0f : x, 94.0f, 96.0f, 3.0f, tint);
		Real y = 112.0f;
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			const LoadSlot& s = s_load[i];
			if (!s.used || s.side != side)
				continue;
			char key[32];
			fill(x, y, w, rowH - 8.0f, GameMakeColor(10, 13, 9, 178));
			fill(east ? x + w - 4.0f : x, y, 4.0f, rowH - 8.0f, s.colour);
			const Real pic = 44.0f, tx = x + (east ? 14.0f : 68.0f), tw = w - 82.0f;
			if (s.badge)
				TheDisplay->drawImage(s.badge, left() + px(east ? x + w - 14.0f - pic : x + 14.0f), top() + px(y + 10.0f),
					left() + px(east ? x + w - 14.0f : x + 14.0f + pic), top() + px(y + 10.0f + pic));
			snprintf(key, sizeof(key), "loadname%d", i);
			text(key, s.name, STRONG, 20.0f, tx, y + 6.0f, tw, 27.0f, align, rgb(TEXT));
			snprintf(key, sizeof(key), "loadarmy%d", i);
			text(key, s.army, BODY, 16.0f, tx, y + 33.0f, tw, 22.0f, align, tint);
			if (!s.bot)
			{
				fill(x, y + rowH - 11.0f, w, 3.0f, rgb(0x3a4232, 220));
				const Real done = w * s.percent / 100.0f;
				fill(east ? x + w - done : x, y + rowH - 11.0f, done, 3.0f, s.percent >= 100 ? rgb(0x8fd06a) : rgb(AMBER));
			}
			y += rowH;
		}
	}

	void drawLoad( GameWindow *, WinInstanceData * )
	{
		const Int own = s_loadOwn >= 0 ? s_load[s_loadOwn].percent : 0;
		const UnsignedInt now = timeGetTime();
		const Real passed = s_loadAt ? min(0.25f, (now - s_loadAt) / 1000.0f) : 0.0f;
		s_loadAt = now;
		s_loadShown += (own - s_loadShown) * min(1.0f, passed * 5.0f);
		if (!UAScene_draw(UASCENE_FRONT, s_loadShown / 100.0f))
			TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), rgb(0x0d110b));
		drawLoadSide(0);
		drawLoadSide(1);

		static const Int TIPS = 8;
		const wchar_t *const tips[TIPS] =
		{
			UA_T(L"\u0423\u0442\u0440\u0438\u043c\u0443\u0439 Alt, \u0449\u043e\u0431 \u043f\u043e\u0431\u0430\u0447\u0438\u0442\u0438, \u044f\u043a \u0434\u0430\u043b\u0435\u043a\u043e \u0431'\u044e\u0442\u044c \u043e\u043a\u043e\u043f\u0438.", L"Hold Alt to see how far the trenches shoot."),
			UA_T(L"\u0417\u0432\u0435\u0440\u0445\u0443 \u0432\u0438\u0434\u043d\u043e \u0432\u0441\u0456 \u043e\u043a\u043e\u043f\u0438 \u043d\u0430 \u0442\u0440\u044c\u043e\u0445 \u043b\u0456\u043d\u0456\u044f\u0445. \u0411\u043b\u0438\u043c\u0430\u0454 \u0442\u043e\u0439, \u0449\u043e \u043f\u0456\u0434 \u0432\u043e\u0433\u043d\u0435\u043c.", L"The bar on top shows the trenches of all three lanes. One under fire blinks."),
			UA_T(L"Alt \u0456 \u043a\u043b\u0456\u043a \u043f\u043e \u043a\u0430\u0440\u0442\u0456 \u0441\u0442\u0430\u0432\u0438\u0442\u044c \u043f\u043e\u0437\u043d\u0430\u0447\u043a\u0443 \u0434\u043b\u044f \u0434\u0440\u0443\u0437\u0456\u0432.", L"Alt and a click on the map leaves a mark for your friends."),
			UA_T(L"Ctrl \u0456 \u0440\u0443\u0445 \u043f\u043e \u043c\u0456\u043d\u0456\u043a\u0430\u0440\u0442\u0456 \u043c\u0430\u043b\u044e\u0454 \u043b\u0456\u043d\u0456\u044e, \u044f\u043a\u0443 \u0431\u0430\u0447\u0430\u0442\u044c \u0434\u0440\u0443\u0437\u0456.", L"Ctrl and a drag on the minimap draws a line your friends see."),
			UA_T(L"\u0423 \u0434\u043e\u0449 \u0491\u0440\u0443\u043d\u0442 \u0440\u043e\u0437\u043a\u0438\u0441\u0430\u0454, \u0456 \u0442\u0435\u0445\u043d\u0456\u043a\u0430 \u043f\u043e\u0437\u0430 \u0434\u043e\u0440\u043e\u0433\u043e\u044e \u0457\u0434\u0435 \u043f\u043e\u0432\u0456\u043b\u044c\u043d\u0456\u0448\u0435.", L"In the rain the ground gets soft and vehicles off the road drive slower."),
			UA_T(L"\u0406\u0434\u0438 \u0440\u0430\u0437\u043e\u043c \u0456\u0437 \u0445\u0432\u0438\u043b\u0435\u044e: \u043e\u043a\u043e\u043f \u0441\u0442\u0440\u0456\u043b\u044f\u0454 \u043f\u043e \u043d\u0456\u0439, \u0430 \u043d\u0435 \u043f\u043e \u0442\u0432\u043e\u0457\u0445 \u0442\u0430\u043d\u043a\u0430\u0445.", L"Go with the wave: the trench shoots at it and not at your tanks."),
			UA_T(L"F9 \u0441\u0442\u0430\u0432\u0438\u0442\u044c \u0431\u0456\u0439 \u043d\u0430 \u043f\u0430\u0443\u0437\u0443 \u0434\u043b\u044f \u0432\u0441\u0456\u0445.", L"F9 pauses the battle for everybody."),
			UA_T(L"\u041a\u043b\u0456\u0442\u043a\u0430 \u043d\u0430 \u0442\u0430\u043d\u043a\u0443 \u0431\u0435\u0440\u0435\u0436\u0435 \u0432\u0456\u0434 \u0434\u0440\u043e\u043d\u0456\u0432. \u0407\u0457 \u043f\u0440\u043e\u0434\u0430\u0454 \u043c\u0430\u0433\u0430\u0437\u0438\u043d.", L"A cage on a tank protects it from drones. The shop sells it."),
		};
		fill(0.0f - 400.0f, 628.0f, 2080.0f, 200.0f, GameMakeColor(8, 10, 7, 150));
		text("loadtip", UnicodeString(tips[s_loadTip % TIPS]), BODY, 18.0f, 48.0f, 636.0f, 960.0f, 34.0f, -1, rgb(TEXT));
		UnicodeString percent;
		percent.format(L"%d %%", REAL_TO_INT(s_loadShown + 0.5f));
		text("loadpercent", percent, TITLE, 24.0f, 1032.0f, 634.0f, 200.0f, 36.0f, 1, rgb(BRIGHT));
		fill(48.0f, 678.0f, 1184.0f, 6.0f, rgb(0x3a4232, 230));
		fill(48.0f, 678.0f, 1184.0f * s_loadShown / 100.0f, 6.0f, rgb(AMBER));
	}
}

Bool UAScreens_load( GameWindow *root, GameInfo *game )
{
	UAMenu_forget();
	if (!root || !game || !UAScene_has(UASCENE_FRONT))
		return FALSE;
	for (GameWindow *child = root->winGetChild(); child; child = child->winGetNext())
		child->winHide(TRUE);
	s_loadShown = 0.0f;
	s_loadAt = 0;
	s_loadOwn = -1;
	s_loadTip = (Int)(timeGetTime() / 977);

	// seats 0 to 2 of Rubizh are the West. On another map the teams say who stands together
	const Bool rubizh = !UALobby_map().isEmpty() && game->getMap().compareNoCase(UALobby_map()) == 0;
	Int firstTeam = -2, count = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		LoadSlot& s = s_load[i];
		s.used = FALSE;
		const GameSlot *slot = game->getConstSlot(i);
		if (!slot || !slot->isOccupied() || slot->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER)
			continue;
		s.used = TRUE;
		s.bot = slot->isAI();
		s.percent = 0;
		s.name = slot->getName();
		s.army = slot->getApparentPlayerTemplateDisplayName();
		s.badge = nullptr;
		const PlayerTemplate *army = slot->getApparentPlayerTemplate() >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate(slot->getApparentPlayerTemplate()) : nullptr;
		if (army && TheMappedImageCollection)
		{
			AsciiString key;
			key.format("UA_Army_%s", army->getName().str());
			s.badge = TheMappedImageCollection->findImageByName(key);
		}
		if (firstTeam == -2)
			firstTeam = slot->getTeamNumber();
		if (rubizh)
			s.side = slot->getStartPos() >= 3 ? 1 : 0;
		else
			s.side = slot->getTeamNumber() >= 0 ? slot->getTeamNumber() != firstTeam : count % 2;
		s.colour = rgb(s.side == 1 ? 0xde4a38 : 0x4e8af0);	// of the side, the colours of the players are drawn later
		if (i == game->getLocalSlotNum())
			s_loadOwn = i;
		++count;
	}
	root->winSetDrawFunc(drawLoad);
	return TRUE;
}

void UAScreens_loadProgress( Int slot, Int percent )
{
	if (slot >= 0 && slot < MAX_SLOTS)
		s_load[slot].percent = max(s_load[slot].percent, percent);
}

void UAScreens_loadDone()
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		s_load[i].name.clear();
		s_load[i].army.clear();
	}
	uakit::release();
}

// ------------------------------------------------------------------------------------------------
// The result of a battle: both sides in one table, "once more" in one click
namespace
{
	UABattle s_score;

	void drawScore( GameWindow *, WinInstanceData * )
	{
		if (!UAMoment_backdrop() && !UAStyle_backdrop())
			TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), rgb(0x0d110b));
		drawBattle(s_score);
	}
}

void UAScreens_score( WindowLayout *layout, Bool again, Bool chat )
{
	static const char *const PAGE = "ScoreScreen.wnd";
	GameWindow *root = find(PAGE, "ParentScoreScreen");
	GameWindow *ok = find(PAGE, "ButtonOk"), *more = find(PAGE, "ButtonContinue");
	if (!UAStyle_on() || !root || !ok || !ThePlayerList || !TheGameLogic)
		return;

	s_score = UABattle();
	Player *local = ThePlayerList->getLocalPlayer();
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		Player *p = ThePlayerList->getPlayerFromSlotIndex(i);
		if (!p || p->isPlayerObserver())
			continue;
		UABattleRow row;
		const Int side = UAHud_side(p);
		s_score.rubizh = s_score.rubizh || side != 0;
		row.side = side ? side - 1 : (p == local || (local && local->getRelationship(p->getDefaultTeam()) == ALLIES)) ? 0 : 1;
		row.own = p == local;
		row.name = p->getPlayerDisplayName();
		row.army = p->getPlayerTemplate() ? p->getPlayerTemplate()->getDisplayName() : UnicodeString::TheEmptyString;
		row.colour = (Color)UADraw_playerColor(p);
		ScoreKeeper *keeper = p->getScoreKeeper();
		row.killed = keeper->getTotalUnitsDestroyed();
		row.lost = keeper->getTotalUnitsLost();
		row.razed = keeper->getTotalBuildingsDestroyed();
		row.earned = keeper->getTotalMoneyEarned();
		s_score.rows.push_back(row);
	}
	s_score.won = UAMoment_result() ? UAMoment_result() : !TheVictoryConditions ? 0 : TheVictoryConditions->isLocalAlliedVictory() ? 1 : TheVictoryConditions->isLocalAlliedDefeat() ? -1 : 0;
	s_score.seconds = TheGameLogic->getFrame() / LOGICFRAMES_PER_SECOND;
	if (!TheGameLogic->isInReplayGame() && s_score.seconds >= 20)
	{
		const char *leaf = strrchr(TheGlobalData->m_mapName.str(), '\\');
		s_score.map.translate(AsciiString(leaf ? leaf + 1 : TheGlobalData->m_mapName.str()));
		UAHistory_add(&s_score, TRUE);
		if (s_score.rubizh && local && local->getPlayerTemplate())
			UASkin_battle(local->getPlayerTemplate()->getName(), s_score.won);
	}

	std::set<GameWindow *> keep;
	keep.insert(ok);
	if (again && more)
		keep.insert(more);
	GameWindow *list = find(PAGE, "ListboxChatWindowScoreScreen"), *entry = find(PAGE, "TextEntryChat"), *send = find(PAGE, "ButtonEmote");
	chat = chat && list && entry && send;
	if (chat)
	{
		keep.insert(list);
		keep.insert(entry);
		keep.insert(send);
	}
	clear(root, keep);
	fullScreen(root, keep);
	root->winSetDrawFunc(drawScore);

	button(ok, 40.0f, 626.0f, 207.0f, 56.0f, UA_T(L"\u0414\u043e \u043c\u0435\u043d\u044e", L"To the menu"), 18.0f);
	if (keep.count(more))
	{
		more->winHide(FALSE);
		button(more, 1000.0f, 626.0f, 240.0f, 56.0f, UA_T(L"\u0429\u0435 \u0440\u0430\u0437", L"Once more"), 22.0f);
	}
	if (chat)
	{
		place(list, 40.0f, 496.0f, 1200.0f, 82.0f);
		place(entry, 40.0f, 584.0f, 1150.0f, 32.0f);
		place(send, 1198.0f, 584.0f, 42.0f, 32.0f);
	}
}

// ------------------------------------------------------------------------------------------------
// The pause: going on is the yellow button on top, leaving stands apart at the bottom
namespace
{
	const Real PAUSE_X = 470.0f, PAUSE_Y = 132.0f, PAUSE_W = 340.0f;
	Real s_pauseH = 0.0f;

	void drawPause( GameWindow *, WinInstanceData * )
	{
		TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), GameMakeColor(6, 8, 5, 130));
		uakit::panel(PAUSE_X, PAUSE_Y, PAUSE_W, s_pauseH, rgb(0x0d110b, 240));
		fill(PAUSE_X + 28.0f, PAUSE_Y + 12.0f, 36.0f, 3.0f, rgb(AMBER));
		text("pausetitle", UnicodeString(UA_T(L"\u041f\u0410\u0423\u0417\u0410", L"PAUSE")), TITLE, 28.0f, PAUSE_X + 28.0f, PAUSE_Y + 18.0f, 180.0f, 40.0f, -1, rgb(TEXT));
		const Int seconds = TheGameLogic->getFrame() / LOGICFRAMES_PER_SECOND;
		UnicodeString time;
		time.format(L"%d:%02d", seconds / 60, seconds % 60);
		text("pausetime", time, BODY, 17.0f, PAUSE_X + 200.0f, PAUSE_Y + 18.0f, PAUSE_W - 228.0f, 40.0f, 1, rgb(MUTED));
	}
}

void UAScreens_pause( WindowLayout *layout, Bool saves )
{
	const char *const page = saves ? "QuitMenu.wnd" : "QuitNoSave.wnd";
	GameWindow *root = layout ? layout->getFirstWindow() : nullptr;
	GameWindow *back = find(page, "ButtonReturn"), *options = find(page, "ButtonOptions"), *store = saves ? find(page, "ButtonSaveLoad") : nullptr;
	GameWindow *restart = find(page, "ButtonRestart"), *leave = find(page, "ButtonExit");
	if (!UAStyle_on() || !root || !back || !options || !restart || !leave)
		return;
	std::set<GameWindow *> keep;
	keep.insert(back);
	keep.insert(options);
	if (store)
		keep.insert(store);
	keep.insert(restart);
	keep.insert(leave);
	clear(root, keep);
	fullScreen(root, keep);
	root->winSetDrawFunc(drawPause);

	const Real x = PAUSE_X + 28.0f, w = PAUSE_W - 56.0f;
	Real y = PAUSE_Y + 70.0f;
	button(back, x, y, w, 56.0f, UA_T(L"\u041f\u0440\u043e\u0434\u043e\u0432\u0436\u0438\u0442\u0438", L"Continue"), 22.0f);
	y += 68.0f;
	button(options, x, y, w, 46.0f, UA_T(L"\u041d\u0430\u043b\u0430\u0448\u0442\u0443\u0432\u0430\u043d\u043d\u044f", L"Settings"), 18.0f);
	y += 56.0f;
	if (store)
	{
		button(store, x, y, w, 46.0f, UA_T(L"\u0417\u0431\u0435\u0440\u0435\u0433\u0442\u0438 \u0430\u0431\u043e \u0437\u0430\u0432\u0430\u043d\u0442\u0430\u0436\u0438\u0442\u0438", L"Save or load"), 18.0f);
		y += 56.0f;
	}
	button(restart, x, y, w, 46.0f, TheGameLogic->isInSkirmishGame() || !TheGameLogic->isInMultiplayerGame() ? UA_T(L"\u041f\u043e\u0447\u0430\u0442\u0438 \u0437\u043d\u043e\u0432\u0443", L"Start again") : UA_T(L"\u0417\u0434\u0430\u0442\u0438\u0441\u044f", L"Surrender"), 18.0f);
	y += 70.0f;
	button(leave, x, y, w, 46.0f, UA_T(L"\u0412\u0438\u0439\u0442\u0438 \u0437 \u043c\u0430\u0442\u0447\u0443", L"Leave the match"), 18.0f);
	danger(leave);
	s_pauseH = y + 46.0f + 26.0f - PAUSE_Y;
}

static Bool s_leaveMatch = FALSE;

static void drawQuestion( GameWindow *, WinInstanceData * )
{
	TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), GameMakeColor(6, 8, 5, 120));
	uakit::panel(400.0f, 254.0f, 480.0f, 200.0f, rgb(0x0d110b));
	fill(428.0f, 266.0f, 36.0f, 3.0f, rgb(AMBER));
	text("ask1", UnicodeString(s_leaveMatch ? UA_T(L"\u0412\u0418\u0419\u0422\u0418 \u0417 \u041c\u0410\u0422\u0427\u0423?", L"LEAVE THE MATCH?") : UA_T(L"\u0417\u0410\u041a\u0420\u0418\u0422\u0418 \u0413\u0420\u0423?", L"CLOSE THE GAME?")), TITLE, 28.0f, 428.0f, 272.0f, 430.0f, 40.0f, -1, rgb(TEXT));
	text("ask2", UnicodeString(s_leaveMatch ? UA_T(L"\u0414\u043b\u044f \u0442\u0435\u0431\u0435 \u0446\u0435\u0439 \u0431\u0456\u0439 \u0437\u0430\u043a\u0456\u043d\u0447\u0438\u0442\u044c\u0441\u044f.", L"This battle ends for you.") : UA_T(L"\u0417\u0431\u0435\u0440\u0435\u0436\u0435\u043d\u0438\u0439 \u0431\u0456\u0439 \u0447\u0435\u043a\u0430\u0442\u0438\u043c\u0435 \u043d\u0430 \u0442\u0435\u0431\u0435.", L"A saved battle waits for you.")), BODY, 16.0f, 428.0f, 320.0f, 430.0f, 28.0f, -1, rgb(MUTED));
}

void UAScreens_leaveQuestion( Bool match )
{
	const char *const page = "QuitMessageBox.wnd";
	GameWindow *yes = find(page, "ButtonYes"), *no = find(page, "ButtonNo"), *box = find(page, "MessageBoxParent");
	if (!UAStyle_on() || !yes || !no || !box)
		return;
	s_leaveMatch = match;
	std::set<GameWindow *> keep;
	keep.insert(yes);
	keep.insert(no);
	clear(box, keep);
	fullScreen(box, keep);
	box->winSetDrawFunc(drawQuestion);
	button(yes, 428.0f, 380.0f, 200.0f, 48.0f, UA_T(L"\u0412\u0438\u0439\u0442\u0438", L"Leave"), 18.0f);
	button(no, 652.0f, 380.0f, 200.0f, 48.0f, UA_T(L"\u041b\u0438\u0448\u0438\u0442\u0438\u0441\u044f", L"Stay"), 20.0f);
	danger(yes);
}
