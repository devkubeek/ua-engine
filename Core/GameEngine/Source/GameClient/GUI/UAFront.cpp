// UA build: the main screen after a battle, see UAFront.h

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/NameKeyGenerator.h"
#include "GameClient/Display.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/MapUtil.h"
#include "GameClient/MessageBox.h"
#include "GameClient/Shell.h"
#include "GameClient/UAArmory.h"
#include "GameClient/UAFront.h"
#include "GameClient/UAGuide.h"
#include "GameClient/UAHistory.h"
#include "GameClient/UALang.h"
#include "GameClient/UAMenu.h"
#include "GameClient/UAMoment.h"
#include "GameClient/UAScenes.h"
#include "GameClient/UAStyle.h"
#include "GameClient/WindowLayout.h"
#include "GameLogic/GameLogic.h"

namespace
{
	using namespace uakit;

	Int s_battle = 0;

	// The design is 1920 x 1080. The row keeps to the top of the display, the battle to its bottom, whatever the shape of the screen
	Real kitX( Real x ) { return x / 1.5f; }
	Real edge() { return top() / scale(); }			// of the display above the middle 16 : 9
	Real fromTop( Real y ) { return y / 1.5f - edge(); }
	Real fromBottom( Real y ) { return y / 1.5f + edge(); }

	struct Box { Real x, y, w, h; };
	const Box ROW = { 0.0f, 0.0f, 1920.0f, 150.0f }, PHOTO = { 64.0f, 716.0f, 480.0f, 270.0f }, MAP = { 64.0f, 690.0f, 296.0f, 296.0f }, WORD = { 580.0f, 700.0f, 0.0f, 130.0f }, PLAY = { 1548.0f, 903.0f, 308.0f, 100.0f },
		AGAIN = { 574.0f, 903.0f, 346.0f, 100.0f }, TABLE = { 918.0f, 903.0f, 226.0f, 100.0f };
	Bool s_square = TRUE;			// the map stands in the place of the photo: it is square, as the real one, and the words come closer
	Real besides( Real x ) { return s_square ? x - (PHOTO.w - MAP.w) : x; }
	Box moved( const Box& b ) { return { besides(b.x), b.y, b.w, b.h }; }
	const Box& shot() { return s_square ? MAP : PHOTO; }
	const Real SHADOW = 8.0f;		// round every plate in its picture, not part of what can be clicked

	struct Entry { UAFrontEntry entry; Real from, to; const WideChar *ukrainian, *english; const char *sign, *glow; };		// a sign stands without its word
	const Entry ENTRIES[] = {
		{ UAFRONT_ARMIES, 470.0f, 700.0f, L"\u0410\u0420\u041c\u0406\u0407", L"ARMIES", nullptr, "UA_FGlowArmies" },
		{ UAFRONT_BATTLES, 700.0f, 950.0f, L"\u041c\u041e\u0407 \u0411\u041e\u0407", L"MY BATTLES", nullptr, "UA_FGlowBattles" },
		{ UAFRONT_GUIDE, 950.0f, 1210.0f, L"\u042f\u041a \u0413\u0420\u0410\u0422\u0418", L"HOW TO PLAY", nullptr, "UA_FGlowGuide" },
		{ UAFRONT_SETTINGS, 1664.0f, 1758.0f, L"\u041d\u0430\u043b\u0430\u0448\u0442\u0443\u0432\u0430\u043d\u043d\u044f", L"Settings", "UA_FGear", "UA_FGlowSettings" },
		{ UAFRONT_EXIT, 1758.0f, 1852.0f, L"\u0412\u0438\u0439\u0442\u0438 \u0437 \u0433\u0440\u0438", L"Exit the game", "UA_FDoor", "UA_FGlowExit" } };

	const Image *picture( const char *name ) { return TheMappedImageCollection->findImageByName(AsciiString(name)); }

	/// a part of the top row, made pixel for pixel for this size of screen (tools/front/topbar.py); without those pictures the older one
	const Image *topPart( const char *part, const char *older )
	{
		const Int wide = px(1280.0f);
		AsciiString name;
		name.format("UA_FTop%s%s", wide <= 1920 ? "10" : wide <= 2560 ? "14" : "21", part);
		const Image *image = picture(name.str());
		return image ? image : picture(older);
	}

	Bool over( const Box& b, Bool bottom, Real less = 0.0f )
	{
		return isOver(kitX(b.x + less), bottom ? fromBottom(b.y + less) : fromTop(b.y + less), kitX(b.w - 2.0f * less), kitX(b.h - 2.0f * less));
	}

	void put( const char *name, const Box& b, Bool bottom, Color color = 0xffffffff, Display::DrawImageMode mode = Display::DRAW_IMAGE_ALPHA )
	{
		if (const Image *image = picture(name))
		{
			const Int x0 = left() + px(kitX(b.x)), y0 = top() + px(bottom ? fromBottom(b.y) : fromTop(b.y));
			TheDisplay->drawImage(image, x0, y0, x0 + px(kitX(b.w)), y0 + px(kitX(b.h)), color, mode);
		}
	}

	/// a warm light behind a letter or in the stone
	void shine( Real x, Real y, Real w, Real h, Real strength, Bool bottom )
	{
		const Int v = (Int)(255.0f * min(1.0f, strength));
		if (v > 3)
			put("UA_AnnE12", { x - w * 0.5f, y - h * 0.5f, w, h }, bottom, GameMakeColor(v, v * 150 / 255, v * 56 / 255, 255), Display::DRAW_IMAGE_ADDITIVE);
	}

	/// the warm rim of a plate or a picture under the pointer; its place without the shadow in the picture
	void warm( const Box& b, Real on, Real less )
	{
		if (on > 0.02f)
			uakit::edge(kitX(b.x + less), fromBottom(b.y + less), kitX(b.w - 2.0f * less), kitX(b.h - 2.0f * less), on, FALSE, (Int)(255 * on));
	}

	/// a line of text of the lower part; returns its width
	Real line( const char *key, const UnicodeString& string, FontKind kind, Real size, Real x, Real y, Color color )
	{
		return text(key, string, kind, size / 1.5f, kitX(x), fromBottom(y), 0.0f, 0.0f, -1, color, TRUE) * 1.5f;
	}

	const UABattle *shown()
	{
		const std::vector<UABattle>& all = UAHistory_all();
		return all.empty() ? nullptr : &all[max(0, min((Int)all.size() - 1, s_battle))];
	}

	const UABattleRow *own( const UABattle& b )
	{
		for (const UABattleRow& r : b.rows)
			if (r.own)
				return &r;
		return nullptr;
	}

	enum { MARKS = 6 };
	Box markAt( Int i ) { return { 238.0f + 52.0f * i, 1000.0f, 66.0f, 56.0f }; }
	Int marks() { return min((Int)MARKS, (Int)UAHistory_all().size()); }

	/// "with the USA and NATO against Russia"
	UnicodeString sides( const UABattle& b, const UABattleRow& me )
	{
		UnicodeString with, against;
		for (const UABattleRow& r : b.rows)
		{
			if (r.own || r.army.isEmpty())
				continue;
			UnicodeString& list = r.side == me.side ? with : against;
			if (!list.isEmpty())
				list.concat(L", ");
			list.concat(r.army);
		}
		UnicodeString out;
		if (!with.isEmpty())
			out.format(UA_T(L"\u0420\u0430\u0437\u043e\u043c: %ls", L"Together: %ls"), with.str());
		if (!against.isEmpty())
		{
			UnicodeString part;
			part.format(UA_T(L"\u041f\u0440\u043e\u0442\u0438: %ls", L"Against: %ls"), against.str());
			if (!out.isEmpty())
				out.concat(L"   ");
			out.concat(part);
		}
		return out;
	}

	UnicodeString thousands( Int n )
	{
		UnicodeString out;
		if (n >= 1000000)
			out.format(L"%d %03d %03d", n / 1000000, n / 1000 % 1000, n % 1000);
		else if (n >= 1000)
			out.format(L"%d %03d", n / 1000, n % 1000);
		else
			out.format(L"%d", n);
		return out;
	}

	/// the falling headquarters of that battle, saved with it; else the map
	void drawPhoto( const UABattle *b )
	{
		s_square = FALSE;
		for (Int turn = 0; turn < 2; ++turn)
		{
			const Box& box = shot();
			const Int x0 = left() + px(kitX(box.x)), y0 = top() + px(fromBottom(box.y)), w = px(kitX(box.w)), h = px(kitX(box.h)), x1 = x0 + w, y1 = y0 + h;
			if (!s_square)
			{
				if (!b || !UAMoment_photo(UAHistory_photo(*b).str(), x0, y0, x1, y1))
				{
					s_square = TRUE;
					continue;
				}
				if (b->won < 0)
					TheDisplay->drawFillRect(x0, y0, w, h, GameMakeColor(20, 26, 34, 90));
			}
			else
			{
				TheDisplay->drawFillRect(x0, y0, w, h, GameMakeColor(14, 17, 13, 255));
				const Image *map = picture("UA_MapShot");
				if (!map)
				{
					static Image *s_small = nullptr;
					static Bool s_asked = FALSE;
					if (!s_asked)
						s_small = getMapPreviewImage(AsciiString("Maps\\UA Rubizh 2\\UA Rubizh 2.map"));
					s_asked = TRUE;
					map = s_small;
				}
				if (map)
					TheDisplay->drawImage(map, x0, y0, x1, y1);
			}
			put(s_square ? "UA_FFrameMap" : "UA_FFrame", { box.x - 17.0f, box.y - 17.0f, box.w + 34.0f, box.h + 34.0f }, TRUE);
			break;
		}
	}

	void drawWord( const char *name, Real strength )
	{
		AsciiString full;
		full.format("UA_F%s%s", name, UA_T(L"", L"En")[0] ? "En" : "");
		const Image *image = picture(full.str());
		if (!image)
			return;
		const Real h = 108.0f, w = h * image->getImageWidth() / image->getImageHeight();
		put(full.str(), { besides(WORD.x) - 7.0f, WORD.y, w, h }, TRUE);
		// the light breathes in the metal
		if (strength > 0.0f)
			shine(besides(WORD.x) + w * 0.5f, WORD.y + h * 0.5f, w * 1.3f, h * 1.5f, strength, TRUE);
	}

	// ------------------------------------------------------------------------------------------------ the way home
	// The logo stands on every page and leads to the main screen. The page draws it, so it is there only where it can be pressed.
	const Real LOGO_W = 324.0f / 1.5f, LOGO_H = 81.0f / 1.5f;
	Real s_logoX = 0.0f, s_logoY = 0.0f;
	Int s_logoSeen = 0;							// above 0: it stood in the last picture
	Bool s_logoHeld = FALSE;				// pressed there, not released yet
	UnsignedInt s_homeSince = 0, s_homeStep = 0;		// on the way, 0 = no
	const WindowLayout *s_homeFrom = nullptr;

	/// a question or a message lies over the page
	Bool asked()
	{
		static const char *const BOXES[] = { "MessageBox.wnd:MessageBoxParent", "QuitMessageBox.wnd:MessageBoxParent" };
		for (const char *name : BOXES)
		{
			GameWindow *box = TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey(name));
			if (box && !box->winIsHidden())
				return TRUE;
		}
		const WindowLayout *settings = TheShell ? TheShell->getOptionsLayout(FALSE) : nullptr;		// modal too, as the pages are
		return TheWindowManager->uaHasModal() && !UAMenu_isOpen() && !UAArmory_isOpen() && !UAGuide_isOpen() && !(settings && !settings->isHidden());
	}

	Bool overLogo()
	{
		return s_logoSeen > 0 && UAFront_page() != 0 && isOver(s_logoX, s_logoY, LOGO_W, LOGO_H) && !asked();
	}

	void drawLogo( Real x, Real y, Bool leads, Bool onStone )
	{
		const Image *logo = topPart("Logo", "UA_SLogo");
		if (!logo)
			return;
		Real on = 0.0f;
		if (leads)
		{
			s_logoX = x;
			s_logoY = y;
			s_logoSeen = 2;
			on = glow("logo", overLogo());
		}
		if (on > 0.02f && onStone && picture("UA_FGlowLogo"))
		{
			const Int v = (Int)(255.0f * on);
			put("UA_FGlowLogo", { 38.0f, 0.0f, 430.0f, 150.0f }, FALSE, GameMakeColor(v, v, v, 255), Display::DRAW_IMAGE_ADDITIVE);
		}
		else if (on > 0.02f)
			shine((x + LOGO_W * 0.5f) * 1.5f, (y + edge() + LOGO_H * 0.62f) * 1.5f, LOGO_W * 1.5f * 1.25f, LOGO_H * 1.5f * 1.5f, 0.42f * on, FALSE);
		const Int x0 = left() + px(x), y0 = top() + px(y), k = leads ? 222 + (Int)(33 * on) : 255;
		TheDisplay->drawImage(logo, x0, y0, x0 + px(LOGO_W), y0 + px(LOGO_H), GameMakeColor(k, k, k, 255));
	}

	void goHome()
	{
		UAMenu_forget(TRUE);			// "Play" would open again on the way
		s_homeSince = max(1u, (UnsignedInt)timeGetTime());
		s_homeStep = 0;
		s_homeFrom = nullptr;
	}

	/// open: the entry whose screen is shown, it stays lit
	void drawRow( UAFrontEntry at, UAFrontEntry open = UAFRONT_NOTHING )
	{
		// a display wider than 16 : 9 gets more of the same stone at both ends
		const Int x0 = left(), x1 = left() + px(1280.0f), h = px(100.0f), W = TheDisplay->getWidth();
		if (x0 > 0)
		{
			if (const Image *end = topPart("RowLeft", "UA_FRowLeft"))
				TheDisplay->drawImage(end, 0, 0, x0 + 1, h);
			if (const Image *end = topPart("RowRight", "UA_FRowRight"))
				TheDisplay->drawImage(end, x1 - 1, 0, W, h);
		}
		if (const Image *stone = topPart("Row", "UA_FRow"))
			TheDisplay->drawImage(stone, x0, 0, x1, h);
		drawLogo(kitX(92.0f), kitX(17.0f) - edge(), open != UAFRONT_NOTHING, TRUE);
		for (const Entry& e : ENTRIES)
		{
			char key[16];
			snprintf(key, sizeof(key), "front%d", (int)e.entry);
			const Real on = glow(key, at == e.entry || open == e.entry), mid = (e.from + e.to) * 0.5f, w = e.to - e.from;
			if (on > 0.02f)
			{
				// it glows in the stone: the picture ends softly at the cuts and at the lower rim, nothing is clipped (tools/front/glow.py)
				const Int v = (Int)(255.0f * on);
				if (picture(e.glow))
					put(e.glow, { e.from - 12.0f, 0.0f, w + 24.0f, 150.0f }, FALSE, GameMakeColor(v, v, v, 255), Display::DRAW_IMAGE_ADDITIVE);
				else
					shine(mid, 58.0f, w * 0.9f, 50.0f, 0.5f * on, FALSE);
			}
			const Int r = 232, g = 229, b = 216;
			if (e.sign)
			{
				const Color c = GameMakeColor(r + (Int)((255 - r) * on), g + (Int)((214 - g) * on), b + (Int)((120 - b) * on), 255);
				const Int sx = left() + px(kitX(mid - 21.0f)), sy = px(kitX(22.0f)), size = px(kitX(42.0f));
				if (const Image *sign = topPart(e.entry == UAFRONT_EXIT ? "Door" : "Gear", e.sign))
					TheDisplay->drawImage(sign, sx, sy, sx + size, sy + size, c);
				// the word comes out under the stone
				if (on > 0.3f && at == e.entry)
				{
					const Real pw = 196.0f, x = min(mid - pw * 0.5f, 1888.0f - pw), y = 112.0f;
					panel(kitX(x), fromTop(y), kitX(pw), kitX(42.0f), rgb(0x0a0e08, 235));
					text(key, UnicodeString(UA_T(e.ukrainian, e.english)), STRONG, 22.0f / 1.5f, kitX(x), fromTop(y), kitX(pw), kitX(42.0f), 0, rgb(TEXT));
				}
				continue;
			}
			text(key, UnicodeString(UA_T(e.ukrainian, e.english)), TITLE, 28.0f / 1.5f, kitX(e.from), fromTop(18.0f), kitX(w), kitX(48.0f), 0,
				GameMakeColor(r + (Int)((255 - r) * on), g + (Int)((214 - g) * on), b + (Int)((120 - b) * on), 255), TRUE);
		}
	}

	/// the ground under the words: the picture above it stays as it is
	void drawShade( Bool field )
	{
		UAScene_veil(field ? 0.40f : 0.24f, 0.70f);
		if (!field)
			return;
		const Int H = TheDisplay->getHeight(), from = H * 58 / 100, steps = 64;
		for (Int i = 0; i < steps; ++i)
		{
			const Int y0 = from + (H - from) * i / steps, y1 = from + (H - from) * (i + 1) / steps;
			TheDisplay->drawFillRect(0, y0, TheDisplay->getWidth(), y1 - y0, GameMakeColor(4, 5, 6, 200 * (i + 1) / steps));
		}
	}
}

Bool UAFront_has()
{
	return TheMappedImageCollection && picture("UA_FRow") && UAMoment_menuHas(TRUE, 1) && UAMoment_menuHas(FALSE, 1);
}

void UAFront_show( Int battle ) { s_battle = battle; }
Int UAFront_battle() { return UAHistory_all().empty() ? -1 : max(0, min((Int)UAHistory_all().size() - 1, s_battle)); }

void UAFront_drawRow( UAFrontEntry open )
{
	const UAFrontEntry at = UAFront_rowAt();
	drawRow(at == UAFRONT_NOTHING ? open : at, open);
}

UAFrontEntry UAFront_rowAt()
{
	for (const Entry& e : ENTRIES)
		if (isOver(kitX(e.from), fromTop(0.0f), kitX(e.to - e.from), kitX(80.0f)))
			return e.entry;
	return UAFRONT_NOTHING;
}

UAFrontEntry UAFront_at( const UnicodeString& again )
{
	const UAFrontEntry entry = UAFront_rowAt();
	if (entry != UAFRONT_NOTHING)
		return entry;
	if (over(PLAY, TRUE, SHADOW))
		return UAFRONT_PLAY;
	const Box again_ = moved(AGAIN);
	const UABattle *b = shown();
	if (!b)
		return over(again_, TRUE, SHADOW) ? UAFRONT_HINTS : UAFRONT_NOTHING;
	const Bool repeat = UAFront_battle() == 0 && !again.isEmpty();
	if (repeat && over(again_, TRUE, SHADOW))
		return UAFRONT_AGAIN;
	Box table = moved(TABLE);
	if (!repeat)
		table.x = again_.x;
	const Box& picture_ = shot();
	if (over(table, TRUE, SHADOW) || isOver(kitX(picture_.x), fromBottom(picture_.y), kitX(picture_.w), kitX(picture_.h)))
		return UAFRONT_TABLE;
	for (Int i = 0; i < marks(); ++i)
		if (over(markAt(i), TRUE, 6.0f))
			return (UAFrontEntry)(UAFRONT_MARK + i);
	return UAFRONT_NOTHING;
}

void UAFront_draw( const UnicodeString& again )
{
	const UAFrontEntry at = UAFront_at(again);
	const UABattle *b = shown();
	const UABattleRow *me = b ? own(*b) : nullptr;

	// another battle is another picture: it comes out of the dark
	static Int s_scene = -1;
	static UnsignedInt s_since = 0;
	const Int side = me && b->rubizh && me->side == 1 && UAMoment_menuHas(b->won > 0, 2) ? 2 : 1, scene = !b || b->won == 0 ? 0 : (b->won > 0 ? 1 : 3) + side;
	if (scene != s_scene)
	{
		s_since = s_scene < 0 ? 0 : timeGetTime();
		s_scene = scene;
	}
	if (scene == 0)
	{
		if (!UAScene_draw(UASCENE_DAWN))
			TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), GameMakeColor(14, 18, 12, 255));
	}
	else
		UAMoment_menu(b->won > 0, side, UAScene_calm());
	const Real dark = 1.0f - min(1.0f, (timeGetTime() - s_since) / 650.0f);
	if (dark > 0.0f)
		TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), GameMakeColor(6, 7, 6, (Int)(255 * dark)));

	drawShade(scene == 0);
	drawRow(at);
	drawPhoto(b);

	const Color bright = rgb(TEXT), calm = rgb(0xc9cebc);
	const Box again_ = moved(AGAIN);
	Real tableX = besides(TABLE.x);
	if (b)
	{
		drawWord(b->won > 0 ? "Win" : b->won < 0 ? "Lose" : "Left", b->won > 0 ? 0.10f + 0.05f * sinf((timeGetTime() & 0xffffff) / 1000.0f * 1.1f) : 0.0f);
		if (me)
		{
			Int count[2] = { 0, 0 };
			for (const UABattleRow& r : b->rows)
				++count[r.side != 0];
			UnicodeString first;
			first.format(UA_T(L"%ls \u00b7 %d \u043d\u0430 %d \u00b7 %d:%02d \u00b7 %ls", L"%ls \u00b7 %d on %d \u00b7 %d:%02d \u00b7 %ls"), me->army.str(), count[me->side != 0], count[me->side == 0], b->seconds / 60, b->seconds % 60, UAHistory_when(*b).str());
			line("front_who", first, STRONG, 25.0f, besides(580.0f), 803.0f, bright);
			line("front_sides", sides(*b, *me), BODY, 21.0f, besides(580.0f), 838.0f, calm);
			UnicodeString third;
			third.format(UA_T(L"%d \u0437\u043d\u0438\u0449\u0435\u043d\u043e \u00b7 %d \u0432\u0442\u0440\u0430\u0447\u0435\u043d\u043e \u00b7 %d \u0441\u043f\u043e\u0440\u0443\u0434 \u00b7 $%ls", L"%d destroyed \u00b7 %d lost \u00b7 %d buildings \u00b7 $%ls"), me->killed, me->lost, me->razed, thousands(me->earned).str());
			line("front_sums", third, BODY, 21.0f, besides(580.0f), 868.0f, calm);
		}
		if (UAFront_battle() == 0 && !again.isEmpty())
		{
			const Real on = glow("front_again", at == UAFRONT_AGAIN);
			put("UA_FAgain", again_, TRUE, GameMakeColor(205 + (Int)(50 * on), 205 + (Int)(50 * on), 205 + (Int)(50 * on), 255));
			warm(again_, on, SHADOW);
			text("front_again1", UnicodeString(b->won < 0 ? UA_T(L"\u0420\u0435\u0432\u0430\u043d\u0448", L"Rematch") : UA_T(L"\u0429\u0435 \u0440\u0430\u0437", L"Once more")), TITLE, 27.0f / 1.5f, kitX(again_.x), fromBottom(again_.y + 10.0f), kitX(again_.w), kitX(44.0f), 0, rgb(BRIGHT), TRUE);
			text("front_again2", UnicodeString(UA_T(L"\u0442\u0430 \u0441\u0430\u043c\u0430 \u0430\u0440\u043c\u0456\u044f \u0439 \u0441\u0443\u043f\u0435\u0440\u043d\u0438\u043a\u0438", L"same army, same rivals")), BODY, 18.0f / 1.5f, kitX(again_.x), fromBottom(again_.y + 53.0f), kitX(again_.w), kitX(26.0f), 0, calm);
		}
		else
			tableX = again_.x;
		const Real on = glow("front_table", at == UAFRONT_TABLE);
		put("UA_FTable", { tableX, TABLE.y, TABLE.w, TABLE.h }, TRUE, GameMakeColor(175 + (Int)(70 * on), 175 + (Int)(70 * on), 175 + (Int)(70 * on), 235));
		warm({ tableX, TABLE.y, TABLE.w, TABLE.h }, on, SHADOW);
		const Box& look = shot();			// it has its frame of metal, only the light is new
		shine(look.x + look.w * 0.5f, look.y + look.h * 0.5f, look.w * 1.25f, look.h * 1.25f, 0.16f * on, TRUE);
		text("front_table", UnicodeString(UA_T(L"\u0422\u0430\u0431\u043b\u0438\u0446\u044f \u0431\u043e\u044e", L"Battle table")), TITLE, 24.0f / 1.5f, kitX(tableX), fromBottom(TABLE.y), kitX(TABLE.w), kitX(TABLE.h - 6.0f), 0, on > 0.5f ? rgb(BRIGHT) : bright, TRUE);

		// the battles of the last days
		line("front_last", UnicodeString(UA_T(L"\u041e\u0441\u0442\u0430\u043d\u043d\u0456 \u0431\u043e\u0457", L"Last battles")), BODY, 20.0f, 72.0f, 1015.0f, calm);
		for (Int i = 0; i < marks(); ++i)
		{
			char key[16];
			snprintf(key, sizeof(key), "mark%d", i);
			const Real light = glow(key, at == (UAFrontEntry)(UAFRONT_MARK + i));
			const Box m = markAt(i);
			const Int won = UAHistory_all()[i].won, k = 190 + (Int)(65 * light);
			put(i == UAFront_battle() ? "UA_FMarkOn" : "UA_FMark", m, TRUE, GameMakeColor(k, k, k, 255));
			// up for a victory, down for a defeat, a bar for a battle that was left: to be told apart without the colour
			const Int cx = left() + px(kitX(m.x + m.w * 0.5f)), cy = top() + px(fromBottom(m.y + m.h * 0.5f)), half = max(3, px(kitX(9.0f)));
			const Color c = won > 0 ? rgb(BRIGHT) : won < 0 ? rgb(0xe07a5c) : rgb(MUTED);
			if (won == 0)
				TheDisplay->drawFillRect(cx - half, cy - 1, half * 2, max(2, half / 3), c);
			else
				for (Int n = 0; n < half; ++n)
					TheDisplay->drawFillRect(cx - (won > 0 ? n : half - 1 - n), cy - half / 2 + n, (won > 0 ? n : half - 1 - n) * 2 + 1, 1, c);
		}
	}
	else
	{
		drawWord("First", 0.10f);
		line("front_who", UnicodeString(UA_T(L"\u0417\u0430\u0445\u0456\u0434 \u043f\u0440\u043e\u0442\u0438 \u0421\u0445\u043e\u0434\u0443, \u0442\u0440\u0438 \u043b\u0456\u043d\u0456\u0457 \u0444\u0440\u043e\u043d\u0442\u0443", L"West against East, three lines of the front")), STRONG, 25.0f, besides(580.0f), 803.0f, bright);
		line("front_sides", UnicodeString(UA_T(L"\u041f\u0440\u043e\u0440\u0432\u0438 \u043e\u0431\u043e\u0440\u043e\u043d\u0443 \u0439 \u0437\u043d\u0438\u0449 \u0448\u0442\u0430\u0431 \u0432\u043e\u0440\u043e\u0433\u0430.", L"Break through and destroy the enemy headquarters.")), BODY, 21.0f, besides(580.0f), 838.0f, calm);
		line("front_sums", UnicodeString(UA_T(L"\u0422\u0443\u0442 \u0436\u0438\u0442\u0438\u043c\u0435 \u0442\u0432\u0456\u0439 \u043e\u0441\u0442\u0430\u043d\u043d\u0456\u0439 \u0431\u0456\u0439.", L"Your last battle will live here.")), BODY, 21.0f, besides(580.0f), 868.0f, calm);
		const Real on = glow("front_again", at == UAFRONT_HINTS);
		put("UA_FAgain", again_, TRUE, GameMakeColor(205 + (Int)(50 * on), 205 + (Int)(50 * on), 205 + (Int)(50 * on), 255));
		warm(again_, on, SHADOW);
		text("front_again1", UnicodeString(UA_T(L"\u0417 \u043f\u0456\u0434\u043a\u0430\u0437\u043a\u0430\u043c\u0438", L"With hints")), TITLE, 27.0f / 1.5f, kitX(again_.x), fromBottom(again_.y + 10.0f), kitX(again_.w), kitX(44.0f), 0, rgb(BRIGHT), TRUE);
		text("front_again2", UnicodeString(UA_T(L"\u043b\u0435\u0433\u043a\u0456 \u0432\u043e\u0440\u043e\u0433\u0438, \u043a\u0440\u043e\u043a \u0437\u0430 \u043a\u0440\u043e\u043a\u043e\u043c", L"easy enemies, step by step")), BODY, 18.0f / 1.5f, kitX(again_.x), fromBottom(again_.y + 53.0f), kitX(again_.w), kitX(26.0f), 0, calm);
	}

	// the one golden button: it only lights up, nothing else on the screen answers the pointer
	const Real lit = glow("front_play", at == UAFRONT_PLAY);
	const Int gold = 226 + (Int)(29 * lit);
	put(UA_T(L"", L"E")[0] ? "UA_FPlayEn" : "UA_FPlay", PLAY, TRUE, GameMakeColor(gold, gold, gold, 255));
	shine(PLAY.x + PLAY.w * 0.5f, PLAY.y + PLAY.h * 0.5f, PLAY.w * 1.1f, PLAY.h * 1.2f, 0.30f * lit, TRUE);
}

Real UAFront_pageLogo()
{
	if (!TheShell || !TheShell->isShellActive() || !TheGameLogic || (TheGameLogic->isInGame() && !TheGameLogic->isInShellGame()) || !TheMappedImageCollection)
		return 0.0f;
	drawLogo(40.0f, 23.0f, TRUE, FALSE);
	return LOGO_W + 26.0f;
}

Bool UAFront_logoMouse( GameWindowMessage msg )
{
	if (msg == GWM_LEFT_DOWN)
		return s_logoHeld = overLogo();
	if (msg != GWM_LEFT_UP || !s_logoHeld)
		return FALSE;
	s_logoHeld = FALSE;
	if (!overLogo() || s_homeSince)
		return TRUE;
	click();
	const WindowLayout *page = TheShell ? TheShell->top() : nullptr;
	const WindowLayout *settings = TheShell ? TheShell->getOptionsLayout(FALSE) : nullptr;
	if (page && strstr(page->getFilename().str(), "LanGameOptions") && (!settings || settings->isHidden()))
		MessageBoxYesNo(UnicodeString(UA_T(L"\u0412\u0418\u0419\u0422\u0418 \u0417 \u041a\u0406\u041c\u041d\u0410\u0422\u0418?", L"LEAVE THE ROOM?")),
			UnicodeString(UA_T(L"\u041a\u0456\u043c\u043d\u0430\u0442\u0430 \u0433\u043e\u0441\u043f\u043e\u0434\u0430\u0440\u044f \u0437\u0430\u043a\u0440\u0438\u0454\u0442\u044c\u0441\u044f \u0434\u043b\u044f \u0432\u0441\u0456\u0445.", L"If it is yours, it closes for everybody.")), goHome, nullptr);
	else
		goHome();
	return TRUE;
}

void UAFront_update()
{
	if (s_logoSeen > 0)
		--s_logoSeen;
	if (!s_homeSince || !TheShell || !TheWindowManager)
		return;
	const UnsignedInt now = timeGetTime();
	const WindowLayout *page = TheShell->top();
	if (!TheShell->isShellActive() || !page || asked() || now - s_homeSince > 6000)
	{
		s_homeSince = 0;				// something wants an answer first, or a page does not close: it stays where it is
		return;
	}
	if (TheShell->uaIsChanging() || (page == s_homeFrom && now - s_homeStep < 1500))
		return;
	if (UAGuide_key(KEY_ESC) || UAArmory_key(KEY_ESC) || UAMenu_key(KEY_ESC))
		return;
	const WindowLayout *settings = TheShell->getOptionsLayout(FALSE);
	const Bool set = settings && !settings->isHidden();
	if (!set && strstr(page->getFilename().str(), "MainMenu"))
	{
		s_homeSince = 0;
		return;
	}
	s_homeFrom = set ? nullptr : page;		// each page is left once and then gets the time it needs
	s_homeStep = now;
	TheShell->uaEscape();
}

static UnsignedInt s_leaving = 0;		// an entry was taken and its screen is not there yet
static Int s_leavingAsked = 0;				// once a picture: on a slow computer the time alone is over before the screen can come

void UAFront_leave()
{
	s_leaving = max(1u, (UnsignedInt)timeGetTime());
	s_leavingAsked = 0;
}

Bool UAFront_isLeaving()
{
	const WindowLayout *settings = TheShell ? TheShell->getOptionsLayout(FALSE) : nullptr;
	if (s_leaving && ((timeGetTime() - s_leaving > 400 && ++s_leavingAsked > 8) || !TheShell || !TheShell->top() || !strstr(TheShell->top()->getFilename().str(), "MainMenu") || (settings && !settings->isHidden())))
		s_leaving = 0;
	return s_leaving != 0;
}

UnsignedInt UAFront_page()
{
	if (!TheShell || !TheShell->isShellActive() || !TheShell->top() || !UAStyle_on() || !TheGameLogic || (TheGameLogic->isInGame() && !TheGameLogic->isInShellGame()))
		return 0;
	const WindowLayout *settings = TheShell->getOptionsLayout(FALSE);
	const UnsignedInt page = (UnsignedInt)((size_t)TheShell->top() >> 4) * 16u;
	return page + (settings && !settings->isHidden() ? 1 : 0) + (UAMenu_isOpen() ? 2 : 0) + (UAArmory_isOpen() ? 4 : 0) + (UAGuide_isOpen() ? 8 : 0);
}
