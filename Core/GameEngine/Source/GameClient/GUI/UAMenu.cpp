// UA build: "Play" and "My battles", see UAMenu.h

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/FileSystem.h"
#include "Common/Recorder.h"
#include "GameClient/Display.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/UAGuide.h"
#include "GameClient/UAHistory.h"
#include "GameClient/UALang.h"
#include "GameClient/UAMenu.h"
#include "GameClient/UAMoment.h"
#include "GameClient/UAScenes.h"
#include "GameClient/UAScreens.h"
#include "GameClient/UAStyle.h"

#include <map>
#include <string>
#include <vector>

extern GameWindow *g_uaMenuOverlay;									// GameWindowManager.cpp
void UAReplay_watch( const AsciiString& file );			// ReplayMenu.cpp
Bool UAReplay_fits( const AsciiString& file );			// the same: made by this version of the game

namespace
{
	using namespace uakit;

	enum Page { PAGE_NONE, PAGE_PLAY, PAGE_BATTLES };
	Page s_page = PAGE_NONE, s_back = PAGE_NONE;
	GameWindow *s_window = nullptr;
	UAFrontEntry s_wanted = UAFRONT_NOTHING;

	struct Box { Real x, y, w, h; };
	Bool over( const Box& b ) { return isOver(b.x, b.y, b.w, b.h); }
	const Box BACK = { 40.0f, 626.0f, 207.0f, 56.0f };

	void drawButton( const char *key, const wchar_t *label, const Box& b, Bool main, Bool enabled = TRUE )
	{
		const Real on = glow(key, enabled && over(b));
		char name[32];
		snprintf(name, sizeof(name), "%s_t", key);
		const Real drop = plate(b.x, b.y, b.w, b.h, on, !enabled ? SHUT : main ? GOLD : DARK);
		text(name, UnicodeString(label), TITLE, main ? 22.0f : 18.0f, b.x, b.y + drop, b.w, b.h, 0, !enabled ? rgb(0x6a7259) : main ? rgb(INK) : rgb(TEXT));
	}

	// ------------------------------------------------------------------------------------------------ play
	struct Tile { UAFrontEntry entry; const char *picture; Box box; const wchar_t *name, *line; };
	std::vector<Tile> s_tiles;

	void layTiles()
	{
		const Tile online = { UAFRONT_FRIENDS, "UA_FTileOnline", {}, UA_T(L"\u041e\u041d\u041b\u0410\u0419\u041d", L"ONLINE"), UA_T(L"\u0421\u0442\u0432\u043e\u0440\u0438 \u043a\u0456\u043c\u043d\u0430\u0442\u0443 \u0430\u0431\u043e \u0437\u0430\u0439\u0434\u0438 \u0434\u043e \u0434\u0440\u0443\u0437\u0456\u0432", L"Open a room or join your friends") };
		const Tile bots = { UAFRONT_BOTS, "UA_FTileBots", {}, UA_T(L"\u041f\u0420\u041e\u0422\u0418 \u0411\u041e\u0422\u0406\u0412", L"AGAINST BOTS"), UA_T(L"\u0421\u0430\u043c \u0430\u0431\u043e \u0432 \u043a\u043e\u043c\u0430\u043d\u0434\u0456 \u0437 \u0431\u043e\u0442\u0430\u043c\u0438", L"Alone or in a team with bots") };
		const Tile saved = { UAFRONT_CONTINUE, "UA_FTileSaved", {}, UA_T(L"\u041f\u0420\u041e\u0414\u041e\u0412\u0416\u0418\u0422\u0418", L"CONTINUE"), UA_T(L"\u0411\u0456\u0439, \u044f\u043a\u0438\u0439 \u0442\u0438 \u0437\u0431\u0435\u0440\u0456\u0433", L"A battle that you saved") };
		const Tile first = { UAFRONT_HINTS, "UA_FTileFirst", {}, UA_T(L"\u041f\u0415\u0420\u0428\u0418\u0419 \u0411\u0406\u0419", L"FIRST BATTLE"), UA_T(L"\u0417 \u043f\u0456\u0434\u043a\u0430\u0437\u043a\u0430\u043c\u0438, \u043a\u0440\u043e\u043a \u0437\u0430 \u043a\u0440\u043e\u043a\u043e\u043c", L"With hints, step by step") };
		const Bool newcomer = UAGuide_isNew() && UAHistory_all().empty(), saves = UAScreens_hasSaves();
		s_tiles.clear();
		if (newcomer)
		{
			s_tiles.push_back(first);
			s_tiles.push_back(online);
			s_tiles.push_back(bots);
			if (saves)
				s_tiles.push_back(saved);
		}
		else
		{
			s_tiles.push_back(online);
			s_tiles.push_back(bots);
			if (saves)
				s_tiles.push_back(saved);
			s_tiles.push_back(first);
		}
		// the large ones above, the rest in a row below them
		const Int large = newcomer ? 3 : 2, rest = (Int)s_tiles.size() - large;
		const Real GAP = 16.0f, ALL = 1200.0f, TOP = 104.0f, LOW = 122.0f, HIGH = rest ? 506.0f - GAP - LOW : 506.0f;
		for (Int i = 0; i < (Int)s_tiles.size(); ++i)
		{
			const Bool big = i < large;
			const Int count = big ? large : rest, n = big ? i : i - large;
			const Real w = (ALL - GAP * (count - 1)) / count;
			s_tiles[i].box = { 40.0f + n * (w + GAP), big ? TOP : TOP + HIGH + GAP, w, big ? HIGH : LOW };
		}
	}

	/// the picture fills the box, what is too much of it is cut off
	void drawCover( const Image *image, const Box& b, Color color, Real middle = 0.5f, Real lift = 1.0f )
	{
		const Int x0 = left() + px(b.x), y0 = top() + px(b.y), w = px(b.w), h = px(b.h);
		const Real k = max((Real)w / image->getImageWidth(), (Real)h / image->getImageHeight()) * lift;
		const Int pw = (Int)(image->getImageWidth() * k + 0.5f), ph = (Int)(image->getImageHeight() * k + 0.5f);
		IRegion2D clip;
		clip.lo.x = x0; clip.lo.y = y0; clip.hi.x = x0 + w; clip.hi.y = y0 + h;
		TheDisplay->setClipRegion(&clip);
		const Int x = x0 + (w - pw) / 2, y = y0 + (Int)((h - ph) * middle);
		TheDisplay->drawImage(image, x, y, x + pw, y + ph, color);
		TheDisplay->enableClipping(FALSE);
	}

	void drawTile( const Tile& t )
	{
		const Box& b = t.box;
		const Real on = glow(t.picture, over(b));
		const Image *image = TheMappedImageCollection->findImageByName(t.picture);
		const Bool pressed = isPressed(b.x, b.y, b.w, b.h);
		const Int light = pressed ? 205 : 196 + (Int)(59 * on);
		if (image)
			drawCover(image, { b.x + 1.5f, b.y + 1.5f, b.w - 3.0f, b.h - 3.0f }, GameMakeColor(light, light, light, 255), 0.40f, 1.0f + 0.025f * on);
		else
			fill(b.x, b.y, b.w, b.h, GameMakeColor(16 + (Int)(20 * on), 21 + (Int)(22 * on), 13 + (Int)(14 * on), 235));
		// the ground of the words
		const Real words = b.h > 200.0f ? 132.0f : b.h;
		const Int low = top() + px(b.y + b.h - 1.5f), high = low - px(words - 3.0f), steps = max(1, (low - high) / 2);		// fine ones, wide steps are seen as stripes
		for (Int i = 0; i < steps; ++i)
		{
			const Int y0 = high + (low - high) * i / steps, y1 = high + (low - high) * (i + 1) / steps;
			TheDisplay->drawFillRect(left() + px(b.x + 1.5f), y0, px(b.w - 3.0f), y1 - y0, GameMakeColor(6, 8, 5, 215 * (i + 1) / steps));
		}
		edge(b.x, b.y, b.w, b.h, on);
		fill(b.x + 20.0f, b.y + b.h - 72.0f, 4.0f, 52.0f, rgb(on > 0.5f ? BRIGHT : AMBER));
		AsciiString key;
		key.format("%s_n", t.picture);
		text(key.str(), UnicodeString(t.name), TITLE, b.h > 200.0f ? 28.0f : 24.0f, b.x + 36.0f, b.y + b.h - 78.0f, b.w - 56.0f, 36.0f, -1, on > 0.5f ? rgb(BRIGHT) : rgb(TEXT), TRUE);
		key.format("%s_l", t.picture);
		text(key.str(), UnicodeString(t.line), BODY, 16.0f, b.x + 36.0f, b.y + b.h - 42.0f, b.w - 56.0f, 24.0f, -1, rgb(0xd8dccb), TRUE);
	}

	void drawPlay()
	{
		title(UnicodeString(UA_T(L"\u0413\u0420\u0410\u0422\u0418", L"PLAY")));
		for (const Tile& t : s_tiles)
			drawTile(t);
		drawButton("menu_back", UA_T(L"\u041d\u0430\u0437\u0430\u0434", L"Back"), BACK, FALSE);
	}

	// ------------------------------------------------------------------------------------------------ my battles
	const Box LIST = { 40.0f, 104.0f, 420.0f, 506.0f }, SHEET = { 476.0f, 104.0f, 764.0f, 506.0f }, WATCH = { 960.0f, 626.0f, 280.0f, 56.0f }, KEEP = { 700.0f, 626.0f, 244.0f, 56.0f };
	const Real ROW_H = 63.0f;
	Int s_battle = 0, s_first = 0;
	std::vector<AsciiString> s_files;			///< replays that he once saved under a name, they have no table
	std::map<std::string, Bool> s_fits;

	Int battles() { return (Int)UAHistory_all().size(); }
	Int rows() { return battles() + (Int)s_files.size(); }
	Int rowsSeen() { return (Int)(LIST.h / ROW_H); }
	Box rowBox( Int n ) { return { LIST.x + 3.0f, LIST.y + 1.0f + n * ROW_H, LIST.w - 6.0f, ROW_H - 1.0f }; }
	AsciiString replayOf( Int n ) { return n < battles() ? UAHistory_all()[n].replay : s_files[n - battles()]; }

	/// a replay is a list of orders: another version of the game would play another battle
	Bool fits( const AsciiString& file )
	{
		if (file.isEmpty())
			return FALSE;
		const std::map<std::string, Bool>::iterator it = s_fits.find(file.str());
		if (it != s_fits.end())
			return it->second;
		return s_fits[file.str()] = UAReplay_fits(file);
	}

	void readFiles()
	{
		s_files.clear();
		s_fits.clear();
		if (!TheFileSystem)
			return;
		AsciiString what("*");
		what.concat(RecorderClass::getReplayExtention());
		FilenameList names;
		TheFileSystem->getFileListInDirectory(RecorderClass::getReplayDir(), what, names, FALSE);
		for (FilenameListIter it = names.begin(); it != names.end(); ++it)
		{
			const char *leaf = it->str();
			for (const char *p = leaf; *p; ++p)
				if (*p == '/' || *p == '\\')
					leaf = p + 1;
			// the game writes its last battle there, that one is in the list already
			if (!strnicmp(leaf, RecorderClass::getLastReplayFileName().str(), RecorderClass::getLastReplayFileName().getLength()))
				continue;
			s_files.push_back(AsciiString(leaf));
		}
	}

	const wchar_t *result( Int won )
	{
		return won > 0 ? UA_T(L"\u041f\u0435\u0440\u0435\u043c\u043e\u0433\u0430", L"Victory") : won < 0 ? UA_T(L"\u041f\u043e\u0440\u0430\u0437\u043a\u0430", L"Defeat") : UA_T(L"\u041d\u0435 \u0434\u043e\u0433\u0440\u0430\u043d\u043e", L"Not finished");
	}
	Color resultColour( Int won ) { return won > 0 ? rgb(BRIGHT) : won < 0 ? rgb(0xffa08c) : rgb(MUTED); }

	const UABattleRow *own( const UABattle& b )
	{
		for (const UABattleRow& r : b.rows)
			if (r.own)
				return &r;
		return nullptr;
	}

	void drawRow( Int seat, Int n )
	{
		const Box b = rowBox(seat);
		const Bool chosen = n == s_battle;
		char key[32];
		snprintf(key, sizeof(key), "myb%d", seat);
		const Real on = glow(key, !chosen && over(b));
		fill(b.x, b.y, b.w, b.h, rgb(0x10150d, 225));
		rowLight(b.x, b.y, b.w, b.h, on, chosen);
		fill(b.x, b.y + b.h, b.w, 1.0f, rgb(0x2c3425));
		UnicodeString right, below, name;
		Color colour = rgb(TEXT);
		if (n < battles())
		{
			const UABattle& battle = UAHistory_all()[n];
			fill(b.x, b.y, 4.0f, b.h, battle.won > 0 ? rgb(AMBER) : battle.won < 0 ? rgb(RED) : rgb(0x6e7e52));
			name = result(battle.won);
			colour = resultColour(battle.won);
			right = UAHistory_when(battle);
			const UABattleRow *me = own(battle);
			below.format(L"%ls \u00b7 %d:%02d", me ? me->army.str() : L"", battle.seconds / 60, battle.seconds % 60);
		}
		else
		{
			fill(b.x, b.y, 4.0f, b.h, rgb(0x6e7e52));
			name.translate(s_files[n - battles()]);
			below = UA_T(L"\u0417\u0431\u0435\u0440\u0435\u0436\u0435\u043d\u0438\u0439 \u043f\u043e\u0432\u0442\u043e\u0440", L"Saved replay");
		}
		snprintf(key, sizeof(key), "myb%dn", seat);
		text(key, name, STRONG, 18.0f, b.x + 20.0f, b.y + 8.0f, 230.0f, 26.0f, -1, colour);
		snprintf(key, sizeof(key), "myb%dr", seat);
		text(key, right, BODY, 14.0f, b.x + 220.0f, b.y + 8.0f, b.w - 236.0f, 26.0f, 1, rgb(MUTED));
		snprintf(key, sizeof(key), "myb%db", seat);
		text(key, below, BODY, 16.0f, b.x + 20.0f, b.y + 33.0f, 260.0f, 22.0f, -1, rgb(TEXT));
		// at the end of the row: kept for good, and the sign of a replay, faint when this game cannot play it
		const Color sign = fits(replayOf(n)) ? rgb(AMBER) : rgb(MUTED, 70);
		for (Int i = 0; i < 9; ++i)
			fill(b.x + b.w - 26.0f + i, b.y + 38.0f + i * 0.6f, 1.2f, 11.0f - i * 1.2f, sign);
		if (n < battles() && UAHistory_all()[n].keep)
		{
			snprintf(key, sizeof(key), "myb%dk", seat);
			text(key, UnicodeString(UA_T(L"\u0437\u0431\u0435\u0440\u0435\u0436\u0435\u043d\u043e", L"kept")), BODY, 14.0f, b.x + 260.0f, b.y + 33.0f, b.w - 296.0f, 22.0f, 1, rgb(AMBER));
		}
	}

	void amount( const char *key, Int value, Bool money, Real x, Real y, Real w, Real h, Bool best, Color plain )
	{
		UnicodeString t;
		if (value >= 1000)
			t.format(money ? L"$%d %03d" : L"%d %03d", value / 1000, value % 1000);
		else
			t.format(money ? L"$%d" : L"%d", value);
		text(key, t, best ? STRONG : BODY, 16.0f, x, y, w, h, 1, best ? rgb(BRIGHT) : plain);
	}

	void drawSheet( const UABattle& b )
	{
		const Real x = SHEET.x, w = SHEET.w;
		// the falling headquarters of that battle, else the map
		const Real picH = 135.0f, picW = 240.0f;
		const Int x0 = left() + px(x + 1.0f), y0 = top() + px(SHEET.y + 1.0f), x1 = left() + px(x + 1.0f + picW), y1 = top() + px(SHEET.y + 1.0f + picH);
		if (!UAMoment_photo(UAHistory_photo(b).str(), x0, y0, x1, y1))
			if (const Image *map = TheMappedImageCollection->findImageByName("UA_MapShot"))
				drawCover(map, { x + 1.0f, SHEET.y + 1.0f, picW, picH }, 0xffffffff);
		const Real tx = x + picW + 24.0f;
		text("mys_word", UnicodeString(b.won > 0 ? UA_T(L"\u041f\u0415\u0420\u0415\u041c\u041e\u0413\u0410", L"VICTORY") : b.won < 0 ? UA_T(L"\u041f\u041e\u0420\u0410\u0417\u041a\u0410", L"DEFEAT") : UA_T(L"\u041d\u0415 \u0414\u041e\u0413\u0420\u0410\u041d\u041e", L"NOT FINISHED")), TITLE, 32.0f, tx, SHEET.y + 14.0f, 400.0f, 44.0f, -1, resultColour(b.won));
		UnicodeString line;
		line.format(UA_T(L"%ls, \u0431\u0456\u0439 \u0442\u0440\u0438\u0432\u0430\u0432 %d:%02d", L"%ls, it took %d:%02d"), UAHistory_when(b).str(), b.seconds / 60, b.seconds % 60);
		text("mys_time", line, BODY, 16.0f, tx, SHEET.y + 62.0f, w - picW - 40.0f, 24.0f, -1, rgb(TEXT));
		for (size_t i = 0; i < b.rows.size(); ++i)
			if (b.rows[i].own)
				text("mys_deed", UAHistory_deed(b, i), BODY, 16.0f, tx, SHEET.y + 90.0f, w - picW - 40.0f, 24.0f, -1, rgb(MUTED));

		const Real right[4] = { x + 420.0f, x + 516.0f, x + 624.0f, x + w - 16.0f }, colW = 104.0f;
		const wchar_t *const heads[4] = { UA_T(L"\u0417\u043d\u0438\u0449\u0435\u043d\u043e", L"Destroyed"), UA_T(L"\u0412\u0442\u0440\u0430\u0447\u0435\u043d\u043e", L"Lost"), UA_T(L"\u0421\u043f\u043e\u0440\u0443\u0434", L"Buildings"), UA_T(L"\u0417\u0430\u0440\u043e\u0431\u043b\u0435\u043d\u043e", L"Earned") };
		Int best[4] = { 1, 0, 1, 1 };
		for (const UABattleRow& r : b.rows)
		{
			best[0] = max(best[0], r.killed);
			best[2] = max(best[2], r.razed);
			best[3] = max(best[3], r.earned);
		}
		Real y = SHEET.y + picH + 2.0f;
		fill(x + 1.0f, y, w - 2.0f, 30.0f, rgb(0x161c11, 245));
		for (Int c = 0; c < 4; ++c)
		{
			char key[16];
			snprintf(key, sizeof(key), "mys_h%d", c);
			text(key, UnicodeString(heads[c]), BODY, 14.0f, right[c] - colW, y, colW, 30.0f, 1, rgb(MUTED));
		}
		y += 30.0f;
		const Real rowH = min(46.0f, (SHEET.y + SHEET.h - y - 2.0f * 27.0f) / max<size_t>(1, b.rows.size()));
		for (Int side = 0; side < 2; ++side)
		{
			Bool any = FALSE;
			for (size_t i = 0; i < b.rows.size(); ++i)
			{
				const UABattleRow& r = b.rows[i];
				if (r.side != side)
					continue;
				if (!any)
				{
					any = TRUE;
					fill(x + 1.0f, y, w - 2.0f, 27.0f, side ? rgb(0x40211a, 245) : rgb(0x1b2a42, 245));
					text(side ? "mys_east" : "mys_west", UnicodeString(b.rubizh ? (side ? UA_T(L"\u0421\u0425\u0406\u0414", L"EAST") : UA_T(L"\u0417\u0410\u0425\u0406\u0414", L"WEST")) : (side ? UA_T(L"\u0421\u0423\u041f\u0420\u041e\u0422\u0418\u0412\u041d\u0418\u041a\u0418", L"ENEMIES") : UA_T(L"\u0422\u0412\u041e\u042f \u041a\u041e\u041c\u0410\u041d\u0414\u0410", L"YOUR TEAM"))),
						TITLE, 16.0f, x + 20.0f, y, 300.0f, 27.0f, -1, side ? rgb(0xffb39c) : rgb(0xa9c9ff));
					y += 27.0f;
				}
				char key[24];
				fill(x + 1.0f, y, w - 2.0f, rowH - 1.0f, r.own ? rgb(0x3a2f12, 235) : rgb(0x10150d, 225));
				fill(x + 6.0f, y + 6.0f, 4.0f, rowH - 13.0f, r.colour);
				const Color plain = r.own ? rgb(0xffe2a6) : rgb(TEXT);
				snprintf(key, sizeof(key), "mys_n%d", (Int)i);
				text(key, r.name, STRONG, 16.0f, x + 20.0f, y + 1.0f, 280.0f, rowH * 0.54f, -1, plain);
				snprintf(key, sizeof(key), "mys_a%d", (Int)i);
				text(key, r.army, BODY, 14.0f, x + 20.0f, y + rowH * 0.50f, 280.0f, rowH * 0.42f, -1, rgb(MUTED));
				const Int value[4] = { r.killed, r.lost, r.razed, r.earned };
				for (Int c = 0; c < 4; ++c)
				{
					snprintf(key, sizeof(key), "mys_v%d%d", c, (Int)i);
					amount(key, value[c], c == 3, right[c] - colW, y, colW, rowH - 1.0f, c != 1 && value[c] == best[c], plain);
				}
				y += rowH;
			}
		}
	}

	void drawBattles()
	{
		title(UnicodeString(UA_T(L"\u041c\u041e\u0407 \u0411\u041e\u0407", L"MY BATTLES")));
		const Int all = rows(), seen = rowsSeen();
		fill(LIST.x, LIST.y, all ? LIST.w : SHEET.x + SHEET.w - LIST.x, LIST.h, rgb(0x0a0e08, 225));
		if (all)
			fill(SHEET.x, SHEET.y, SHEET.w, SHEET.h, rgb(0x0a0e08, 225));
		s_battle = max(0, min(all - 1, s_battle));
		s_first = max(0, min(all - seen, s_first));
		drawButton("menu_back", UA_T(L"\u041d\u0430\u0437\u0430\u0434", L"Back"), BACK, FALSE);
		if (all == 0)
		{
			text("mys_none1", UnicodeString(UA_T(L"\u0422\u0443\u0442 \u0449\u0435 \u043d\u0435\u043c\u0430\u0454 \u0431\u043e\u0457\u0432", L"No battles yet")), STRONG, 20.0f, 40.0f, 320.0f, 1200.0f, 30.0f, 0, rgb(TEXT));
			text("mys_none2", UnicodeString(UA_T(L"\u0417\u0456\u0433\u0440\u0430\u0439 \u0431\u0456\u0439, \u0456 \u0439\u043e\u0433\u043e \u043f\u0456\u0434\u0441\u0443\u043c\u043a\u0438 \u0437 \u043f\u043e\u0432\u0442\u043e\u0440\u043e\u043c \u0431\u0443\u0434\u0443\u0442\u044c \u0442\u0443\u0442 \u0442\u0440\u0438 \u0434\u043d\u0456.", L"Play a battle: its results and its replay stay here for three days.")), BODY, 16.0f, 40.0f, 352.0f, 1200.0f, 26.0f, 0, rgb(MUTED));
			return;
		}
		for (Int n = 0; n < seen && s_first + n < all; ++n)
			drawRow(n, s_first + n);
		if (all > seen)
		{
			const Real part = LIST.h * seen / all;
			fill(LIST.x + LIST.w - 5.0f, LIST.y + (LIST.h - part) * s_first / (all - seen), 4.0f, part, rgb(AMBER, 190));
		}
		edge(LIST.x, LIST.y, LIST.w, LIST.h);

		const AsciiString file = replayOf(s_battle);
		const Bool can = fits(file);
		if (s_battle < battles())
		{
			const UABattle& b = UAHistory_all()[s_battle];
			drawSheet(b);
			drawButton("mys_keep", b.keep ? UA_T(L"\u041d\u0435 \u0437\u0431\u0435\u0440\u0456\u0433\u0430\u0442\u0438", L"Do not keep") : UA_T(L"\u0417\u0431\u0435\u0440\u0435\u0433\u0442\u0438 \u043d\u0430\u0437\u0430\u0432\u0436\u0434\u0438", L"Keep for good"), KEEP, FALSE, can || b.keep);
			if (can)
				text("mys_note", UnicodeString(b.keep ? UA_T(L"\u0426\u0435\u0439 \u0431\u0456\u0439 \u043b\u0438\u0448\u0438\u0442\u044c\u0441\u044f, \u0434\u043e\u043a\u0438 \u0442\u0438 \u043d\u0435 \u0437\u043d\u0456\u043c\u0435\u0448 \u043f\u043e\u0437\u043d\u0430\u0447\u043a\u0443.", L"This battle stays until you take the mark away.") : UA_T(L"\u0411\u043e\u0457 \u0436\u0438\u0432\u0443\u0442\u044c \u0442\u0443\u0442 \u0442\u0440\u0438 \u0434\u043d\u0456.", L"Battles stay here for three days.")), BODY, 14.0f, 267.0f, 626.0f, 420.0f, 56.0f, -1, rgb(MUTED));
		}
		else
		{
			UnicodeString name;
			name.translate(file);
			text("mys_file", name, STRONG, 20.0f, SHEET.x, 320.0f, SHEET.w, 30.0f, 0, rgb(TEXT));
			text("mys_file2", UnicodeString(UA_T(L"\u041b\u0438\u0448\u0435 \u0437\u0430\u043f\u0438\u0441 \u0431\u043e\u044e, \u0431\u0435\u0437 \u0442\u0430\u0431\u043b\u0438\u0446\u0456.", L"Only the recording, without a table.")), BODY, 16.0f, SHEET.x, 352.0f, SHEET.w, 26.0f, 0, rgb(MUTED));
		}
		edge(SHEET.x, SHEET.y, SHEET.w, SHEET.h);
		drawButton("mys_watch", UA_T(L"\u0414\u0438\u0432\u0438\u0442\u0438\u0441\u044c \u043f\u043e\u0432\u0442\u043e\u0440", L"Watch the replay"), WATCH, TRUE, can);
		if (!can)
			text("mys_note", UnicodeString(file.isEmpty() ? UA_T(L"\u041f\u043e\u0432\u0442\u043e\u0440\u0443 \u0446\u044c\u043e\u0433\u043e \u0431\u043e\u044e \u043d\u0435\u043c\u0430\u0454.", L"There is no replay of this battle.") : UA_T(L"\u041f\u043e\u0432\u0442\u043e\u0440 \u0437 \u0456\u043d\u0448\u043e\u0457 \u0432\u0435\u0440\u0441\u0456\u0457 \u0433\u0440\u0438, \u0439\u043e\u0433\u043e \u043d\u0435 \u0432\u0456\u0434\u0442\u0432\u043e\u0440\u0438\u0442\u0438.", L"This replay is from another version of the game.")), BODY, 14.0f, 267.0f, 626.0f, 420.0f, 56.0f, -1, rgb(0xffb39c));
	}

	// ------------------------------------------------------------------------------------------------ both
	void pageDraw( GameWindow *, WinInstanceData * )
	{
		if (!UAStyle_backdrop())
			TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), rgb(0x0d110b));
		if (s_page == PAGE_PLAY)
			drawPlay();
		else
			drawBattles();
	}

	void close()
	{
		if (s_window)
			TheWindowManager->winDestroy(s_window);
	}

	/// the main screen lies below and does it, see UAMenu_takeEntry
	void leaveFor( UAFrontEntry entry )
	{
		s_back = s_page;
		s_wanted = entry;
		close();
		if (g_uaMenuOverlay)
			TheWindowManager->winSendInputMsg(g_uaMenuOverlay, GWM_LEFT_UP, 0, 0);
		s_wanted = UAFRONT_NOTHING;
	}

	void watch()
	{
		const AsciiString file = replayOf(s_battle);
		if (!fits(file))
			return;
		s_back = PAGE_BATTLES;
		close();
		UAReplay_watch(file);
	}

	void press()
	{
		if (over(BACK))
		{
			click();
			close();
			return;
		}
		if (s_page == PAGE_PLAY)
		{
			for (const Tile& t : s_tiles)
				if (over(t.box))
				{
					const UAFrontEntry entry = t.entry;		// the page and its list go away
					leaveFor(entry);
					return;
				}
			return;
		}
		for (Int n = 0; n < rowsSeen() && s_first + n < rows(); ++n)
			if (over(rowBox(n)))
			{
				click();
				s_battle = s_first + n;
				return;
			}
		if (s_battle < battles() && over(KEEP) && (UAHistory_all()[s_battle].keep || fits(replayOf(s_battle))))
		{
			click();
			UAHistory_keep(s_battle, !UAHistory_all()[s_battle].keep);
		}
		else if (s_battle < rows() && over(WATCH))
		{
			click(!fits(replayOf(s_battle)));
			watch();
		}
	}

	WindowMsgHandledType pageInput( GameWindow *, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		if (msg == GWM_LEFT_UP)
			press();
		else if (msg == GWM_WHEEL_UP)
			--s_first;
		else if (msg == GWM_WHEEL_DOWN)
			++s_first;
		return msg == GWM_CHAR ? MSG_IGNORED : MSG_HANDLED;
	}

	WindowMsgHandledType pageSystem( GameWindow *window, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		if (msg == GWM_DESTROY && window == s_window)
		{
			s_window = nullptr;
			s_page = PAGE_NONE;
		}
		return msg == GWM_DESTROY ? MSG_HANDLED : MSG_IGNORED;
	}

	void open( Page page )
	{
		if (!UAStyle_on() || !TheWindowManager || !TheDisplay)
			return;
		if (!s_window)
		{
			s_window = TheWindowManager->winCreate(nullptr, WIN_STATUS_ENABLED | WIN_STATUS_NO_FOCUS, 0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), pageSystem, nullptr);
			if (!s_window)
				return;
			s_window->winSetInputFunc(pageInput);
			s_window->winSetDrawFunc(pageDraw);
			TheWindowManager->winSetModal(s_window);
		}
		s_page = page;
		s_back = PAGE_NONE;
	}
}

void UAMenu_play()
{
	layTiles();
	open(PAGE_PLAY);
}

void UAMenu_battles( Int battle )
{
	readFiles();
	s_battle = max(0, battle);
	s_first = max(0, s_battle - rowsSeen() + 1);
	open(PAGE_BATTLES);
}

Bool UAMenu_isOpen() { return s_window != nullptr; }

Bool UAMenu_key( UnsignedByte key )
{
	// a question over the page is closed first
	if (key != KEY_ESC || !s_window || TheWindowManager->uaModal() != s_window)
		return FALSE;
	close();
	return TRUE;
}

UAFrontEntry UAMenu_takeEntry()
{
	const UAFrontEntry was = s_wanted;
	s_wanted = UAFRONT_NOTHING;
	return was;
}

Bool UAMenu_back()
{
	const Page page = s_back;
	s_back = PAGE_NONE;
	if (page == PAGE_PLAY)
		UAMenu_play();
	else if (page == PAGE_BATTLES)
		UAMenu_battles(s_battle);
	return page != PAGE_NONE;
}

void UAMenu_forget( Bool all )
{
	if (all || s_back == PAGE_PLAY)
		s_back = PAGE_NONE;
}

void UAMenu_test( Int what )
{
	if (what == -1)
		UAMenu_play();
	else
		UAMenu_battles(max(0, what));
	if (what == -2 && rows() > 0)
		watch();
}
