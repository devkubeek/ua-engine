// UA build: the guide for new players, see UAGuide.h.
// The state of the match is looked at twice a second from the drawing, never from the game logic, and nothing in the
// match is changed. Cards point at buttons by asking UAHud where the button is now, so a new look of the interface
// needs no change here.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Energy.h"
#include "Common/Money.h"
#include "Common/OptionPreferences.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Radar.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/MetaEvent.h"
#include "GameClient/Mouse.h"
#include "GameClient/Shell.h"
#include "GameClient/UABorders.h"
#include "GameClient/UAScenes.h"
#include "GameClient/UAAnnounce.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAFront.h"
#include "GameClient/UAGuide.h"
#include "GameClient/UAGuideText.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UASettings.h"
#include "GameClient/UAStyle.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UACoalition.h"
#if __has_include("GameLogic/UAShop.h")
#include "GameLogic/UAShop.h"		// the shop with goods for the whole army; the guide works with and without it
#include "GameLogic/UATrench.h"
#define UA_GUIDE_SHOP
#endif

#include <string>
#include <vector>

extern Bool g_uaQuickStart;

namespace
{
	const Int FPS = LOGICFRAMES_PER_SECOND;
	enum { SIDES = 2, LANES = 3, TRENCHES = 3, SQUAD = 4, HELPERS = 3 };
	enum Step { STEP_LOOK, STEP_BASE, STEP_ROAD, STEP_MONEY, STEP_TRENCH, STEP_GATES, STEP_HQ, STEP_MARK, STEP_FRIEND, STEP_SHOP, STEP_END, STEP_NONE };
	// two lessons: the first tells only how to win, the second how to do it together. The first ends with the victory
	enum Battle { BATTLE_NONE, BATTLE_FIRST, BATTLE_SECOND };
	const Int LESSON_FROM[] = { STEP_NONE, STEP_LOOK, STEP_MARK }, LESSON_TO[] = { STEP_NONE, STEP_MARK, STEP_END };
	enum Stage { STAGE_NEW, STAGE_ASKED, STAGE_WON, STAGE_DONE };		///< won: the second part is to be offered
	// a hint is remembered by its number, so new ones go to the end
	enum Hint { HINT_POWER, HINT_MONEY, HINT_LINE, HINT_POINTS, HINT_FIELD, HINT_FRIEND, HINT_SHOP, HINT_HOME, HINT_WIN, HINT_ROOM, HINTS, HINT_NONE = -1 };

	const Real NEAR_ROAD = 330.0f, NEAR_FRIEND = 380.0f, CAMERA_MOVED = 500.0f;
	const Int IDLE_MONEY = 5000, HINT_SECONDS = 12, HINT_GAP = 45, DONE_SECONDS = 2;

	const wchar_t *say( UAGuideTextId id ) { return UA_T(UAG_TEXTS[id].uk, UAG_TEXTS[id].en); }

	UnicodeString with( UAGuideTextId id, const wchar_t *name )
	{
		UnicodeString t;
		t.format(say(id), name);
		return t;
	}

	// ---- what is remembered in Options.ini: UAGuide (Stage), UAHints (yes, no), UAHintsSeen (bits)
	Bool s_loaded = FALSE, s_hints = TRUE;
	Int s_stage = STAGE_NEW;
	const char *const STAGE_NAMES[] = { "", "asked", "won", "done" };
	UnsignedInt s_seen = 0;

	void load()
	{
		if (s_loaded)
			return;
		s_loaded = TRUE;
		OptionPreferences pref;
		OptionPreferences::const_iterator it = pref.find("UAGuide");
		for (Int i = STAGE_ASKED; it != pref.end() && i <= STAGE_DONE; ++i)
			if (it->second.compareNoCase(STAGE_NAMES[i]) == 0)
				s_stage = i;
		it = pref.find("UAHints");
		s_hints = it == pref.end() || it->second.compareNoCase("no") != 0;
		it = pref.find("UAHintsSeen");
		s_seen = it == pref.end() ? 0 : (UnsignedInt)atoi(it->second.str());
	}

	void put( OptionPreferences& pref )
	{
		if (s_stage != STAGE_NEW)
			pref["UAGuide"] = STAGE_NAMES[s_stage];
		pref["UAHints"] = s_hints ? "yes" : "no";
		AsciiString n;
		n.format("%u", s_seen);
		pref["UAHintsSeen"] = n;
	}

	void store()
	{
		if (UASelfTest_on())
			return;
		OptionPreferences pref;
		put(pref);
		pref.write();
	}

	// ---- drawing, in units of a screen 1920 x 1080
	const Color INK = GameMakeColor(239, 236, 226, 255), NOTE = GameMakeColor(185, 192, 171, 255), AMBER = GameMakeColor(255, 198, 90, 255);
	const Color DARK = GameMakeColor(23, 20, 10, 255), PLATE = GameMakeColor(10, 14, 8, 228), LINE = GameMakeColor(86, 98, 74, 255);
	const Color GREEN = GameMakeColor(143, 174, 90, 255), SHADE = GameMakeColor(0, 0, 0, 190);

	struct Strings
	{
		struct Words { UnicodeString said; Real wide; GameFont *font; };	///< what the string was made of, to break lines only once
		std::vector<DisplayString *> all;
		std::vector<Words> from;
		size_t used = 0;
		void clear()
		{
			for (DisplayString *d : all)
				if (TheDisplayStringManager)
					TheDisplayStringManager->freeDisplayString(d);
			all.clear();
			from.clear();
			used = 0;
		}
	};
	Strings s_cardStrings, s_pageStrings, s_goalStrings;
	Strings *s_strings = &s_cardStrings;
	Real s_k = 1.0f;
	Int s_x0 = 0, s_y0 = 0;

	Int px( Real x ) { return s_x0 + (Int)floorf(x * s_k + 0.5f); }
	Int py( Real y ) { return s_y0 + (Int)floorf(y * s_k + 0.5f); }

	void fill( Real x, Real y, Real w, Real h, Color c ) { TheDisplay->drawFillRect(px(x), py(y), max(1, px(x + w) - px(x)), max(1, py(y + h) - py(y)), c); }

	enum Face { FACE_TEXT, FACE_BOLD, FACE_HEAD };
	enum Align { AT_LEFT, AT_CENTER, AT_RIGHT };

	/// breaks lines between words; the wrapping of the engine leaves a space at the beginning of a line
	UnicodeString broken( DisplayString *d, const UnicodeString& t, Int wide )
	{
		std::wstring done, line, word;
		const std::wstring all(t.str());
		for (size_t i = 0; i <= all.size(); ++i)
		{
			const wchar_t c = i < all.size() ? all[i] : L'\n';
			if (c != L' ' && c != L'\n')
			{
				word += c;
				continue;
			}
			const std::wstring longer = line.empty() ? word : line + L' ' + word;
			Int w = 0, h = 0;
			d->setText(UnicodeString(longer.c_str()));
			d->getSize(&w, &h);
			if (w > wide && !line.empty())
			{
				done += line + L'\n';
				line = word;
			}
			else
				line = longer;
			word.clear();
			if (c == L'\n')
			{
				done += line;
				if (i < all.size())
					done += c;
				line.clear();
			}
		}
		return UnicodeString(done.c_str());
	}

	/// text from its upper edge, wrapped when "wide" is given; the height it takes, in units. c = 0 only measures
	Real text( Real x, Real y, const UnicodeString& t, Real size, Face face, Color c, Align align = AT_LEFT, Real wide = 0.0f )
	{
		if (s_strings->used == s_strings->all.size())
		{
			s_strings->all.push_back(TheDisplayStringManager->newDisplayString());
			s_strings->from.push_back(Strings::Words{ UnicodeString::TheEmptyString, -1.0f, nullptr });
		}
		Strings::Words& from = s_strings->from[s_strings->used];
		DisplayString *d = s_strings->all[s_strings->used++];
		const Int points = max(8, (Int)(size * 0.935f * s_k + 0.5f));
		GameFont *font = TheWindowManager->winFindFont(face == FACE_HEAD ? "UAOswald" : face == FACE_BOLD ? "UAInterBold" : "UAInter", points, FALSE);
		const Real room = floorf(wide * s_k);
		if (from.font != font || from.wide != room || from.said.compare(t) != 0)
		{
			if (font)
				d->setFont(font);
			d->setText(room > 0.0f ? broken(d, t, (Int)room) : t);
			from = Strings::Words{ t, room, font };
		}
		Int w = 0, h = 0;
		d->getSize(&w, &h);
		if (c != 0)
			d->draw(align == AT_LEFT ? px(x) : align == AT_CENTER ? px(x) - w / 2 : px(x) - w, py(y), c, SHADE);
		return h / s_k;
	}
	Real text( Real x, Real y, const wchar_t *t, Real size, Face face, Color c, Align align = AT_LEFT, Real wide = 0.0f )
	{
		return text(x, y, UnicodeString(t), size, face, c, align, wide);
	}

	Bool mouseIn( Real x, Real y, Real w, Real h )
	{
		if (!TheMouse || !TheMouse->getMouseStatus())
			return FALSE;
		const ICoord2D &m = TheMouse->getMouseStatus()->pos;
		return m.x >= px(x) && m.x < px(x + w) && m.y >= py(y) && m.y < py(y + h);
	}

	void button( Real x, Real y, Real w, Real h, const wchar_t *label, Real size, Bool primary, const wchar_t *note = nullptr )
	{
		UAStyle_button(px(x), py(y), px(x + w), py(y + h), mouseIn(x, y, w, h) ? UASTYLE_HILITE : UASTYLE_NORMAL, primary);
		if (!note)
		{
			const Real tall = text(0, 0, label, size, FACE_HEAD, 0);
			text(x + w / 2, y + (h - tall) / 2, label, size, FACE_HEAD, primary ? DARK : INK, AT_CENTER);
			return;
		}
		const Real a = text(0, 0, label, size, FACE_HEAD, 0), b = text(0, 0, note, 21, FACE_TEXT, 0);
		const Real top = y + (h - a - b) / 2;
		text(x + 28, top, label, size, FACE_HEAD, primary ? DARK : INK);
		text(x + 28, top + a, note, 21, FACE_TEXT, primary ? GameMakeColor(60, 45, 12, 255) : NOTE);
	}

	/// the worn metal round a panel or a field
	void rim( Real x, Real y, Real w, Real h, Bool over = FALSE, Bool chosen = FALSE ) { UAStyle_edge(px(x), py(y), px(x + w), py(y + h), over ? 0.7f : 0.0f, chosen); }

	/// the plate of all cards: dark, metal round it, a short amber mark above
	void plate( Real x, Real y, Real w, Real h )
	{
		fill(x + 1, y + 1, w - 2, h - 2, PLATE);
		rim(x, y, w, h);
		fill(x + 40, y + 14, 54, 4, AMBER);
	}

	Real pulse() { return 0.5f + 0.5f * sinf((timeGetTime() % 100000u) * 0.0055f); }

	/// a bright frame around a button and an arrow above it, in pixels
	void point( const IRegion2D& r, Bool arrow )
	{
		const Real glow = pulse(), k = UAHud_scale();
		const Int w = r.hi.x - r.lo.x, h = r.hi.y - r.lo.y, thick = max(2, (Int)(3 * k)), out = (Int)((2 + 5 * glow) * k);
		TheDisplay->drawFillRect(r.lo.x, r.lo.y, w, h, GameMakeColor(255, 198, 90, (Int)(20 + 34 * glow)));
		TheDisplay->drawOpenRect(r.lo.x, r.lo.y, w, h, (Real)thick, AMBER);
		TheDisplay->drawOpenRect(r.lo.x - out, r.lo.y - out, w + 2 * out, h + 2 * out, (Real)max(1, thick / 2), GameMakeColor(255, 198, 90, (Int)(170 * (1.0f - glow))));
		if (!arrow)
			return;
		const Int cx = (r.lo.x + r.hi.x) / 2, tall = max(6, (Int)(17 * k)), tip = r.lo.y - (Int)((9 + 8 * glow) * k);
		for (Int i = 0; i < tall; ++i)
			TheDisplay->drawFillRect(cx - i * 3 / 4, tip - i, 2 * (i * 3 / 4) + 1, 1, AMBER);
	}

	/// a place of the map: an arrow over it when it is on the screen, and a blinking mark on the minimap
	void pointPlace( const Coord3D& at )
	{
		const Real glow = pulse(), k = UAHud_scale();
		IRegion2D map;
		ICoord2D cell, ul, lr;
		if (UAHud_spot(UASPOT_RADAR, &map) && TheRadar && TheRadar->worldToRadar(&at, &cell))
		{
			TheRadar->findDrawPositions(map.lo.x, map.lo.y, map.hi.x - map.lo.x, map.hi.y - map.lo.y, &ul, &lr);
			const Int x = ul.x + cell.x * (lr.x - ul.x) / RADAR_CELL_WIDTH, y = ul.y + (RADAR_CELL_HEIGHT - 1 - cell.y) * (lr.y - ul.y) / RADAR_CELL_HEIGHT;
			const Int half = (Int)((7 + 9 * glow) * k);
			TheDisplay->drawOpenRect(x - half, y - half, 2 * half, 2 * half, max(1.5f, 2.5f * k), GameMakeColor(255, 214, 110, (Int)(255 - 120 * glow)));
			TheDisplay->drawFillRect(x - 2, y - 2, 5, 5, AMBER);
		}
		ICoord2D s;
		if (!TheTacticalView->worldToScreen(&at, &s))
			return;
		const Int tall = max(8, (Int)(26 * k)), tip = s.y - (Int)((60 + 14 * glow) * k);
		for (Int i = 0; i < tall; ++i)
			TheDisplay->drawFillRect(s.x - i * 3 / 4, tip - i, 2 * (i * 3 / 4) + 1, 1, AMBER);
	}

	// ---- the match, as the player at this screen sees it
	Player *me() { return ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr; }

	Bool playing()
	{
		return UAHud_on() && TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() && !TheGameLogic->isInReplayGame()
			&& !TheGameLogic->isLoadingMap() && TheScriptEngine && me() && UACoalition_on(me()) && !UAFeed_isFinale();
	}

	struct Look
	{
		Bool power, barracks, supply;			///< these stand already
		Int fighters, atRoad, atFriend;
		Coord3D home;
		Bool hasHome;
		const Object *builder;
	};
	Look s_look;
	const ThingTemplate *s_power = nullptr, *s_barracks = nullptr, *s_supply = nullptr;	///< what this army can build, or null
	Bool s_knowsArmy = FALSE;

	/// the building of a kind among the buttons of a builder: an army without it gives null, and the guide leaves it out
	const ThingTemplate *offered( const Object *builder, KindOfType kind )
	{
		const CommandSet *set = builder ? TheControlBar->findCommandSet(builder->getCommandSetString()) : nullptr;
		for (Int i = 0; set && i < MAX_COMMANDS_PER_SET; ++i)
		{
			const CommandButton *c = set->getCommandButton(i);
			const ThingTemplate *t = c && c->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT ? (const ThingTemplate *)c->getThingTemplate() : nullptr;
			if (t && t->isKindOf(kind) && !t->isKindOf(KINDOF_FS_FAKE))
				return t;
		}
		return nullptr;
	}

	const Object *fort( Int side, char kind, Int lane, Int i )
	{
		AsciiString name;
		name.format("Rz%c%c%d%d", side == 0 ? 'W' : 'E', kind, lane, i);
		const Object *o = TheScriptEngine->getUnitNamed(name);
		return o && !o->isEffectivelyDead() && (kind != 'L' || UATrench_holds(o)) ? o : nullptr;
	}
	const Object *trench( Int side, Int lane, Int i ) { return fort(side, 'L', lane, i); }

	Int mySide() { return UAHud_side(me()) - 1; }
	/// lanes are numbered from each base: the upper one of the West is the lower one of the East
	Int across( Int lane ) { return lane == 0 ? 0 : LANES - lane; }

	Real health( const Object *o )
	{
		const BodyModuleInterface *body = o ? o->getBodyModule() : nullptr;
		return body ? body->getHealth() / max(1.0f, body->getMaxHealth()) : 1.0f;
	}

	Real apart( const Coord3D& a, const Coord3D& b ) { return sqrtf((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); }

	Int fallen( Int side )
	{
		Int n = 0;
		for (Int lane = 0; lane < LANES; ++lane)
			for (Int i = 0; i < TRENCHES; ++i)
				n += trench(side, lane, i) == nullptr;
		return n;
	}

	Bool hqOpen( Int side ) { return TheScriptEngine->uaGetFlag(side == 0 ? "RzHQOpenW" : "RzHQOpenE"); }

	// ---- the first battle
	Int s_wanted = BATTLE_NONE;		///< the setup of a match is about to open for this battle
	Int s_next = BATTLE_NONE;		///< the match that starts next is this battle; its loading resets the rest of this file
	Int s_lesson = BATTLE_NONE, s_step = STEP_NONE;
	UnsignedInt s_stepFrame = 0, s_doneFrame = 0, s_lookFrame = 0;
	Coord3D s_cameraFrom;
	Int s_lane = -1, s_friendLane = -1, s_fallenBefore = 0;
	Bool s_cameraPlace = FALSE;
	Bool s_bought = FALSE, s_sent = FALSE, s_begun = FALSE;
	UnicodeString s_friend;

	// ---- the hints
	Int s_hint = HINT_NONE;
	UnsignedInt s_hintFrame = 0, s_quietUntil = 0, s_pointsSince = 0;

	GameWindow *s_card = nullptr, *s_page = nullptr;
	Bool s_tested = FALSE;		///< the self-test shows the guide; else it stays out of the pictures of other tests

	/// a trench that still stands, the one nearest to the enemy or to the base
	const Object *standing( Int side, Int lane, Bool front )
	{
		for (Int i = 0; lane >= 0 && i < TRENCHES; ++i)
			if (const Object *o = trench(side, lane, front ? TRENCHES - 1 - i : i))
				return o;
		return nullptr;
	}

	/// the road of a friend whose trench has suffered most; never the own road
	Int roadInNeed( Real *worst )
	{
		Int best = -1;
		*worst = 2.0f;
		for (Int lane = 0; lane < LANES; ++lane)
			for (Int i = 0; lane != s_lane && i < TRENCHES; ++i)
				if (const Object *o = trench(mySide(), lane, i))
					if (health(o) < *worst)
					{
						*worst = health(o);
						best = lane;
					}
		return best;
	}

	/// the trench of that road with the least health
	const Object *weakest( Int lane )
	{
		const Object *best = nullptr;
		for (Int i = 0; lane >= 0 && i < TRENCHES; ++i)
			if (const Object *o = trench(mySide(), lane, i))
				if (!best || health(o) < health(best))
					best = o;
		return best;
	}

	void look()
	{
		s_look = Look();
		std::vector<const Object *> fighters;
		for (const Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o->getControllingPlayer() != me() || o->isEffectivelyDead())
				continue;
			if (o->isKindOf(KINDOF_STRUCTURE))
			{
				if (o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
					continue;
				s_look.power |= o->isKindOf(KINDOF_FS_POWER);
				s_look.barracks |= o->isKindOf(KINDOF_FS_BARRACKS);
				s_look.supply |= o->isKindOf(KINDOF_FS_SUPPLY_CENTER);
				if (o->isKindOf(KINDOF_COMMANDCENTER))
				{
					s_look.home = *o->getPosition();
					s_look.hasHome = TRUE;
				}
			}
			else if (o->isKindOf(KINDOF_DOZER))
				s_look.builder = o;
			else if ((o->isKindOf(KINDOF_INFANTRY) || o->isKindOf(KINDOF_VEHICLE)) && !o->isKindOf(KINDOF_HARVESTER) && !o->isKindOf(KINDOF_PROJECTILE))
				fighters.push_back(o);
		}
		if (!s_knowsArmy && s_look.builder)
		{
			s_knowsArmy = TRUE;
			s_power = offered(s_look.builder, KINDOF_FS_POWER);
			s_barracks = offered(s_look.builder, KINDOF_FS_BARRACKS);
			s_supply = offered(s_look.builder, KINDOF_FS_SUPPLY_CENTER);
			if (UASelfTest_on())
				fprintf(stderr, "[SELFTEST] [GUIDE] army: power %s, barracks %s, supply %s\n", s_power ? s_power->getName().str() : "none",
					s_barracks ? s_barracks->getName().str() : "none", s_supply ? s_supply->getName().str() : "none");
		}
		if (s_lane < 0 && s_look.hasHome)
		{
			Real nearest = 1.0e9f;
			for (Int lane = 0; lane < LANES; ++lane)
				if (const Object *o = trench(mySide(), lane, 0))
					if (apart(*o->getPosition(), s_look.home) < nearest)
					{
						nearest = apart(*o->getPosition(), s_look.home);
						s_lane = lane;
					}
		}
		s_look.fighters = (Int)fighters.size();
		const Object *help = weakest(s_friendLane);
		for (const Object *o : fighters)
		{
			Bool road = FALSE;
			for (Int i = 0; s_lane >= 0 && i < TRENCHES; ++i)
				if (const Object *t = trench(mySide(), s_lane, i))
					road |= apart(*o->getPosition(), *t->getPosition()) < NEAR_ROAD;
			s_look.atRoad += road;
			s_look.atFriend += help && apart(*o->getPosition(), *help->getPosition()) < NEAR_FRIEND;
		}
	}

	/// goods for the whole army that he has or that are on the way. The other goods come through UAGuide_bought
	Int goods()
	{
		Int n = 0;
#ifdef UA_GUIDE_SHOP
		Int all[UASHOP_OWN + 3];
		Int count = UAShop_goods(me(), all);
		for (const Int common : { UASHOP_MINES, UASHOP_REPAIR, UASHOP_SMOKE })
			all[count++] = common;
		for (Int i = 0; i < count; ++i)
		{
			const UAShopState state = UAShop_state(me(), all[i]);
			n += state == UASHOP_COMING || state == UASHOP_WAIT || state == UASHOP_BOUGHT;
		}
#endif
		return n;
	}

	Bool shopThere() { IRegion2D r; return UAHud_spot(UASPOT_SHOP, &r); }

	Bool stepDone( Int step )
	{
		switch (step)
		{
			case STEP_LOOK:		return apart(TheTacticalView->getPosition(), s_cameraFrom) > CAMERA_MOVED;
			case STEP_BASE:		return s_knowsArmy && (s_look.power || !s_power) && (s_look.barracks || !s_barracks);
			case STEP_ROAD:		return s_look.atRoad >= SQUAD - 1;		// one may have fallen on the way
			case STEP_MONEY:	return s_knowsArmy && (s_look.supply || !s_supply);
			case STEP_TRENCH:	return fallen(1 - mySide()) > s_fallenBefore;
			case STEP_FRIEND:	return s_sent || s_look.atFriend >= HELPERS || s_friendLane < 0;
			case STEP_SHOP:		return s_bought || !shopThere();
			case STEP_GATES:	return hqOpen(1 - mySide());
			case STEP_MARK:		return UACoalition_markWait(me()) > 0;
			default:			return FALSE;
		}
	}

	void beginStep( Int step )
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		s_step = step;
		s_stepFrame = now;
		s_doneFrame = 0;
		if (UASelfTest_on())
			fprintf(stderr, "[SELFTEST] [GUIDE] %u:%02u step %d\n", now / FPS / 60, now / FPS % 60, step);
		if (step == STEP_LOOK)
			s_cameraFrom = TheTacticalView->getPosition();
		if (step == STEP_TRENCH)
			s_fallenBefore = fallen(1 - mySide());
		if (step == STEP_FRIEND)
		{
			Player *friends[UACOALITION_FRIENDS];
			const Int n = UACoalition_friends(me(), friends);
			Real worst;
			s_sent = FALSE;
			s_friendLane = n > 0 ? roadInNeed(&worst) : -1;
			if (s_friendLane >= 0)
			{
				s_friend = UACoalition_name(friends[0]);
				UAFeed_say(UAFEED_NOTE, TRUE, with(UAG_FRIEND_ASK, s_friend.str()));
				look();
			}
		}
	}

	/// goes on to the next step that is not done yet: what the player did by himself needs no lesson
	void nextStep()
	{
		do
			beginStep(s_step + 1 < LESSON_TO[s_lesson] ? s_step + 1 : s_lesson == BATTLE_FIRST ? (Int)STEP_NONE : (Int)STEP_END);
		while (s_step < STEP_END && s_step != STEP_LOOK && stepDone(s_step));
	}

	void teach( UnsignedInt now )
	{
		if (s_step == STEP_NONE)
			return;
		if (s_step == STEP_END)
		{
			if (now - s_stepFrame > (UnsignedInt)(15 * FPS))
				s_step = STEP_NONE;
			return;
		}
		if (s_doneFrame == 0 && stepDone(s_step))
		{
			s_doneFrame = now;
			if (s_step == STEP_FRIEND)
				UAFeed_say(UAFEED_GOOD, TRUE, with(UAG_FRIEND_THANKS, s_friend.str()));
		}
		else if (s_doneFrame != 0 && now - s_doneFrame > (UnsignedInt)(DONE_SECONDS * FPS))
			nextStep();
	}

	Bool wanted( Int hint, UnsignedInt now )
	{
		const Int side = mySide(), seconds = now / FPS;
		switch (hint)
		{
			case HINT_POWER:
			{
				const Energy *e = me()->getEnergy();
				return s_power && seconds > 90 && e && e->getConsumption() > e->getProduction();
			}
			case HINT_MONEY:	return s_supply && !s_look.supply && seconds > 150;
			case HINT_LINE:
				for (Int i = 0; s_lane >= 0 && i < TRENCHES; ++i)
					if (const Object *o = trench(side, s_lane, i))
						if (health(o) < 0.6f)
							return UAHud_glyphReady();
				return FALSE;
			case HINT_POINTS:
				if (me()->getSciencePurchasePoints() <= 0)
					s_pointsSince = 0;
				else if (s_pointsSince == 0)
					s_pointsSince = now;
				return s_pointsSince != 0 && now - s_pointsSince > (UnsignedInt)(25 * FPS);
			case HINT_FIELD:	return TheScriptEngine->uaGetFlag("RzAfWait");
			case HINT_FRIEND:
			{
				Player *friends[UACOALITION_FRIENDS];
				Real worst;
				return UACoalition_friends(me(), friends) > 0 && (s_friendLane = roadInNeed(&worst)) >= 0 && worst < 0.35f;
			}
			case HINT_SHOP:		return !s_bought && shopThere() && seconds > 300 && (Int)me()->getMoney()->countMoney() > IDLE_MONEY;
			case HINT_HOME:		return hqOpen(side);
			case HINT_WIN:		return hqOpen(1 - side);
			case HINT_ROOM:		return UABorders_active();		// he is placing a building now
			default:			return FALSE;
		}
	}

	/// who has not won yet hears only how to win
	Bool isSecond( Int hint ) { return hint == HINT_SHOP || hint == HINT_FRIEND || hint == HINT_FIELD; }

	void showHint( Int hint, UnsignedInt now )
	{
		s_hint = hint;
		s_hintFrame = now;
		s_seen |= 1u << hint;
		if (UASelfTest_on())
			fprintf(stderr, "[SELFTEST] [GUIDE] %u:%02u hint %d\n", now / FPS / 60, now / FPS % 60, hint);
	}

	void endHint( UnsignedInt now )
	{
		s_hint = HINT_NONE;
		s_quietUntil = now + HINT_GAP * FPS;
		store();
	}

	void advise( UnsignedInt now )
	{
		if (s_hint != HINT_NONE)
		{
			if (now - s_hintFrame > (UnsignedInt)(HINT_SECONDS * FPS))
				endHint(now);
			return;
		}
		if (!s_hints || s_lesson == BATTLE_FIRST || (UASelfTest_on() && !s_tested) || now < s_quietUntil || UAAnnounce_showing())
			return;
		static const Hint ORDER[HINTS] = { HINT_WIN, HINT_HOME, HINT_LINE, HINT_ROOM, HINT_POWER, HINT_MONEY, HINT_FRIEND, HINT_FIELD, HINT_POINTS, HINT_SHOP };
		for (const Hint h : ORDER)
			if (!(s_seen & (1u << h)) && (s_stage >= STAGE_WON || !isSecond(h)) && wanted(h, now))
			{
				showHint(h, now);
				return;
			}
	}

	// ---- the line at the top of every match: what to do now
	UnicodeString s_goal;
	UnsignedInt s_goalFrame = 0, s_hitFrame = 0;
	Real s_roadHealth = 0.0f;

	/// the enemy headquarters, or null
	const Object *enemyHome()
	{
		return TheScriptEngine->getUnitNamed(mySide() == 0 ? "RzHQE" : "RzHQW");
	}

	/// "on the upper road", by the place on the map as in the news (UAFeed_destroyed)
	UnicodeString onRoad( UAGuideTextId words, const Object *there )
	{
		Region3D map;
		TheTerrainLogic->getExtent(&map);
		const Real place = (there->getPosition()->y - map.lo.y) / max(1.0f, map.hi.y - map.lo.y);
		return with(words, say(place > 0.6667f ? UAG_UPPER : place < 0.3333f ? UAG_LOWER : UAG_CENTRE));
	}

	/// one thing at a time, the own road first
	UnicodeString goalNow( UnsignedInt now )
	{
		const Int side = mySide();
		if (hqOpen(1 - side))
			return UnicodeString(say(UAG_G_HQ));
		if (hqOpen(side))
			return UnicodeString(say(UAG_G_HOME));
		if (s_lane < 0)
			return UnicodeString::TheEmptyString;
		if (s_barracks && !s_look.barracks && s_look.fighters < SQUAD)
			return UnicodeString(say(UAG_G_START));
		Real sum = 0.0f;
		const Object *weak = nullptr;
		for (Int i = 0; i < TRENCHES; ++i)
			if (const Object *o = trench(side, s_lane, i))
			{
				sum += health(o);
				if (!weak || health(o) < health(weak))
					weak = o;
			}
		if (sum < s_roadHealth - 0.001f)
			s_hitFrame = now;
		s_roadHealth = sum;
		if (weak && health(weak) < 0.5f && s_hitFrame != 0 && now - s_hitFrame < (UnsignedInt)(15 * FPS))
			return onRoad(UAG_G_HOLD, weak);
		for (Int i = 0; i < LANES; ++i)
		{
			const Int lane = across((s_lane + i) % LANES);
			const Object *gate = fort(1 - side, 'G', lane, 0);
			if (!gate)
				gate = fort(1 - side, 'G', lane, 1);
			if (const Object *o = gate ? standing(1 - side, lane, TRUE) : nullptr)
				return onRoad(UAG_G_TRENCH, o);
			if (gate)
				return onRoad(UAG_G_GATE, gate);
		}
		return UnicodeString::TheEmptyString;
	}

	void chooseGoal( UnsignedInt now )
	{
		const UnicodeString goal = goalNow(now);
		if (goal.compare(s_goal) == 0 || (s_goalFrame != 0 && now - s_goalFrame < (UnsignedInt)(5 * FPS)))
			return;		// it does not jump to and fro
		s_goal = goal;
		s_goalFrame = now;
	}

	/// under the bar at the top; the steps of a lesson say it themselves
	void drawGoal()
	{
		if (!s_hints || s_goal.isEmpty() || s_step != STEP_NONE || UAAnnounce_showing() || (UASelfTest_on() && !s_tested))
			return;
		s_strings = &s_goalStrings;
		s_strings->used = 0;
		s_k = UAHud_scale();
		s_x0 = TheDisplay->getWidth() / 2;
		s_y0 = UAHud_topEnd();
		text(0, 0, s_goal, 24, FACE_BOLD, 0);
		Int w = 0, h = 0;
		s_strings->all[s_strings->used - 1]->getSize(&w, &h);
		const Real wide = w / s_k + 60, tall = 40;
		const Bool fresh = TheGameLogic->getFrame() - s_goalFrame < (UnsignedInt)(4 * FPS);
		fill(-wide / 2, 8, wide, tall, PLATE);
		fill(-wide / 2, 8, 4, tall, AMBER);
		text(2, 8 + (tall - h / s_k) / 2, s_goal, 24, FACE_BOLD, fresh ? AMBER : INK, AT_CENTER);
	}

	// ---- the card
	struct Tick { UnicodeString name; Bool done; };
	struct Card
	{
		UnicodeString title, words;
		Tick ticks[2];
		Int tickCount = 0;
		IRegion2D spot;
		Bool hasSpot = FALSE, hasPlace = FALSE;
		Coord3D place;
	};

	void toSpot( Card& c, Bool found ) { c.hasSpot = found; }
	void toPlace( Card& c, const Object *o )
	{
		c.hasPlace = o != nullptr;
		if (o)
			c.place = *o->getPosition();
	}

	/// what to press to build one of the wanted things: its button when a builder is selected, else the way to a builder
	Bool buildSpot( const ThingTemplate *want, IRegion2D *r, Bool *picked )
	{
		*picked = want && UAHud_buildSpot(want, r);
		return *picked || UAHud_spot(UASPOT_WORKER, r);
	}

	Bool makeCard( Card& c )
	{
		if (s_hint != HINT_NONE)
		{
			struct Words { UAGuideTextId title, words; };
			static const Words WORDS[HINTS] = { { UAG_H_POWER_T, UAG_H_POWER }, { UAG_H_MONEY_T, UAG_H_MONEY }, { UAG_H_LINE_T, UAG_H_LINE },
				{ UAG_H_POINTS_T, UAG_H_POINTS }, { UAG_H_FIELD_T, UAG_H_FIELD }, { UAG_H_FRIEND_T, UAG_H_FRIEND }, { UAG_H_SHOP_T, UAG_H_SHOP },
				{ UAG_H_HOME_T, UAG_H_HOME }, { UAG_H_WIN_T, UAG_H_WIN }, { UAG_H_ROOM_T, UAG_H_ROOM } };
			c.title.set(say(WORDS[s_hint].title));
			const ThingTemplate *thing = s_hint == HINT_POWER ? s_power : s_hint == HINT_MONEY ? s_supply : nullptr;
			if (thing)
				c.words = with(WORDS[s_hint].words, thing->getDisplayName().str());
			else
				c.words.set(say(WORDS[s_hint].words));
			switch (s_hint)
			{
				case HINT_POWER:	toSpot(c, UAHud_spot(UASPOT_POWER, &c.spot)); break;
				case HINT_MONEY:	toSpot(c, UAHud_spot(UASPOT_MONEY, &c.spot)); break;
				case HINT_LINE:		toSpot(c, UAHud_spot(UASPOT_GLYPH, &c.spot)); break;
				case HINT_POINTS:	toSpot(c, UAHud_spot(UASPOT_STAR, &c.spot)); break;
				case HINT_SHOP:		toSpot(c, UAHud_spot(UASPOT_SHOP, &c.spot)); break;
				case HINT_FRIEND:	toPlace(c, weakest(s_friendLane)); break;
				default: break;
			}
			return TRUE;
		}
		Bool picked = FALSE;
		switch (s_step)
		{
			case STEP_LOOK:
				c.title.set(say(UAG_LOOK_T));
				c.words.set(say(UAG_LOOK));
				return TRUE;
			case STEP_BASE:
			{
				c.title.set(say(UAG_BASE_T));
				if (s_power)
					c.ticks[c.tickCount++] = Tick{ s_power->getDisplayName(), s_look.power };
				if (s_barracks)
					c.ticks[c.tickCount++] = Tick{ s_barracks->getDisplayName(), s_look.barracks };
				toSpot(c, buildSpot(s_power && !s_look.power ? s_power : s_barracks, &c.spot, &picked));
				c.words.set(say(picked ? UAG_BASE : UAG_BASE_PICK));
				return TRUE;
			}
			case STEP_ROAD:
				c.title.set(say(UAG_ROAD_T));
				c.words.set(say(s_look.fighters < SQUAD ? UAG_ROAD_MAKE : UAG_ROAD));
				if (s_look.fighters >= SQUAD)
					toPlace(c, standing(mySide(), s_lane, FALSE));
				return TRUE;
			case STEP_MONEY:
				c.title.set(say(UAG_MONEY_T));
				c.words = with(UAG_MONEY, s_supply ? s_supply->getDisplayName().str() : L"");
				toSpot(c, buildSpot(s_supply, &c.spot, &picked));
				return TRUE;
			case STEP_TRENCH:
				c.title.set(say(UAG_TRENCH_T));
				c.words.set(say(UAG_TRENCH));
				toPlace(c, s_lane >= 0 ? standing(1 - mySide(), across(s_lane), TRUE) : nullptr);
				return TRUE;
			case STEP_FRIEND:
				c.title.set(say(UAG_FRIEND_T));
				c.words = with(UAG_FRIEND, s_friend.str());
				toPlace(c, weakest(s_friendLane));
				toSpot(c, !UAHud_sidePanel() && UAHud_spot(UASPOT_STAFF, &c.spot));
				return TRUE;
			case STEP_SHOP:
				c.title.set(say(UAG_SHOP_T));
				c.words.set(say(UAG_SHOP));
				toSpot(c, !UAHud_sidePanel() && UAHud_spot(UASPOT_SHOP, &c.spot));
				return TRUE;
			case STEP_MARK:
				c.title.set(say(UAG_MARK_T));
				c.words.set(say(UAG_MARK));
				toSpot(c, !UAHud_sidePanel() && UAHud_spot(UASPOT_STAFF, &c.spot));
				return TRUE;
			case STEP_HQ:
				c.title.set(say(UAG_HQ_T));
				c.words.set(say(UAG_HQ));
				toPlace(c, enemyHome());
				return TRUE;
			case STEP_GATES:
				c.title.set(say(UAG_GATES_T));
				c.words.set(say(UAG_GATES));
				for (Int i = 0; i < 2 * LANES && !c.hasPlace; ++i)	// the own road first
					toPlace(c, fort(1 - mySide(), 'G', (across(max(0, s_lane)) + i / 2) % LANES, i % 2));
				return TRUE;
			case STEP_END:
				c.title.set(say(UAG_END_T));
				c.words.set(say(UAG_END));
				return TRUE;
			default:
				return FALSE;
		}
	}

	const Real CARD_W = 470, CARD_PAD = 28, CARD_X = 40, CARD_Y = 118;
	Real s_cardH = 0;
	Bool stepCard() { return s_hint == HINT_NONE && s_step < STEP_END; }

	void cardDraw( GameWindow *, WinInstanceData * )
	{
		Card c;
		if (!makeCard(c))
			return;
		s_strings = &s_cardStrings;
		s_strings->used = 0;
		s_k = UAHud_scale();
		s_x0 = s_y0 = 0;
		Int x, y;
		s_card->winGetScreenPosition(&x, &y);
		s_x0 = x; s_y0 = y;
		plate(0, 0, CARD_W, s_cardH);
		const Bool step = stepCard(), done = step && s_doneFrame != 0;
		Real at = 20;
		if (step)
		{
			const Int steps = LESSON_TO[s_lesson] - LESSON_FROM[s_lesson], now = s_step - LESSON_FROM[s_lesson];
			UnicodeString n;
			n.format(say(UAG_STEP_OF), s_step - LESSON_FROM[s_lesson] + 1, steps);
			text(CARD_PAD, at, say(s_lesson == BATTLE_SECOND ? UAG_SECOND : UAG_FIRST), 21, FACE_TEXT, NOTE);
			at += text(CARD_W - CARD_PAD, at, n, 21, FACE_TEXT, NOTE, AT_RIGHT) + 8;
			const Real part = (CARD_W - 2 * CARD_PAD + 5) / steps;
			for (Int i = 0; i < steps; ++i)
				fill(CARD_PAD + i * part, at, part - 5, 4, i < now || (i == now && done) ? GREEN : i == now ? AMBER : GameMakeColor(255, 255, 255, 46));
			at += 18;
		}
		at += text(CARD_PAD, at, c.title, 30, FACE_HEAD, done ? GREEN : AMBER, AT_LEFT, CARD_W - 2 * CARD_PAD - (step ? 0 : 30)) + 4;
		for (Int i = 0; i < c.tickCount; ++i)
		{
			rim(CARD_PAD, at + 6, 18, 18);
			if (c.ticks[i].done)
				fill(CARD_PAD + 4, at + 10, 10, 10, GREEN);
			at += max(30.0f, text(CARD_PAD + 32, at, c.ticks[i].name, 24, FACE_BOLD, c.ticks[i].done ? GREEN : INK)) + 4;
		}
		at += text(CARD_PAD, at + 2, c.words, 24, FACE_TEXT, INK, AT_LEFT, CARD_W - 2 * CARD_PAD) + 16;
		const Bool left = mouseIn(0, at - 6, CARD_W / 2, 40), right = mouseIn(CARD_W / 2, at - 6, CARD_W / 2, 40);
		if (step)
			text(CARD_PAD, at, say(UAG_SKIP), 21, FACE_TEXT, left ? AMBER : NOTE);
		else
			text(CARD_PAD, at, say(UAG_CLOSE), 21, FACE_BOLD, left ? AMBER : INK);
		at += text(CARD_W - CARD_PAD, at, say(UAG_OFF), 21, FACE_TEXT, right ? AMBER : NOTE, AT_RIGHT) + 18;
		s_cardH = at;	// the size of the window follows with the next picture
	}

	void off()
	{
		s_hints = FALSE;
		s_step = STEP_NONE;
		s_hint = HINT_NONE;
		s_stage = max(s_stage, (Int)STAGE_ASKED);
		store();
	}

	WindowMsgHandledType cardInput( GameWindow *, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		switch (msg)
		{
			case GWM_LEFT_UP:
			{
				Int x, y;
				s_card->winGetScreenPosition(&x, &y);
				s_x0 = x; s_y0 = y;
				s_k = UAHud_scale();
				if (!mouseIn(0, s_cardH - 58, CARD_W, 58))
					return MSG_HANDLED;
				uakit::click();
				if (!mouseIn(0, 0, CARD_W / 2, s_cardH))
					off();
				else if (stepCard())
					nextStep();
				else if (s_hint != HINT_NONE)
					endHint(TheGameLogic->getFrame());
				else
					s_step = STEP_NONE;
				return MSG_HANDLED;
			}
			case GWM_LEFT_DOWN: case GWM_LEFT_DRAG: case GWM_RIGHT_DOWN: case GWM_RIGHT_UP:
				return MSG_HANDLED;
			default:
				return MSG_IGNORED;
		}
	}

	WindowMsgHandledType cardSystem( GameWindow *window, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		if (msg == GWM_DESTROY && (window == s_card || !s_card))
		{
			s_card = nullptr;
			s_cardStrings.clear();
		}
		return msg == GWM_DESTROY ? MSG_HANDLED : MSG_IGNORED;
	}

	// ---- the question at the first start and the page "How to play": one window over the whole screen
	enum Tab { TAB_MAIN, TAB_BASE, TAB_PLANS, TAB_KEYS, TABS };
	enum Question { QUESTION_NONE, QUESTION_FIRST, QUESTION_SECOND };	///< none: the page itself
	Int s_question = QUESTION_NONE;
	Int s_tab = TAB_MAIN;

	void close()
	{
		if (!s_page)
			return;
		GameWindow *w = s_page;
		s_page = nullptr;
		TheWindowManager->winUnsetModal(w);
		TheWindowManager->winDestroy(w);
	}

	struct Entry { UAGuideTextId title, words; };
	const Entry MAIN_LIST[] = { { UAG_M1_T, UAG_M1 }, { UAG_M2_T, UAG_M2 }, { UAG_M3_T, UAG_M3 }, { UAG_M4_T, UAG_M4 }, { UAG_M5_T, UAG_M5 } };
	const Entry BASE_LIST[] = { { UAG_B1_T, UAG_B1 }, { UAG_B2_T, UAG_B2 }, { UAG_B3_T, UAG_B3 }, { UAG_B4_T, UAG_B4 }, { UAG_B5_T, UAG_B5 } };
	const Entry PLANS_LIST[] = { { UAG_S1_T, UAG_S1 }, { UAG_S5_T, UAG_S5 }, { UAG_S2_T, UAG_S2 }, { UAG_S3_T, UAG_S3 }, { UAG_S4_T, UAG_S4 }, { UAG_S6_T, UAG_S6 } };
	// places on the picture of the map, 0..1, from the generator of the map (tools/guide/NOTE.md)
	const Coord2D MARKS[] = { { 0.044f, 0.42f }, { 0.33f, 0.485f }, { 0.721f, 0.861f }, { 0.875f, 0.663f }, { 0.956f, 0.40f } };

	void number( Real x, Real y, Int n )
	{
		fill(x - 21, y - 21, 42, 42, GameMakeColor(8, 11, 8, 220));
		fill(x - 18, y - 18, 36, 36, AMBER);
		UnicodeString t;
		t.format(L"%d", n);
		const Real h = text(0, 0, t, 24, FACE_HEAD, 0);
		text(x, y - h / 2, t, 24, FACE_HEAD, DARK, AT_CENTER);
	}

	void list( const Entry *all, Int count, Real x, Real y, Real wide, Real gap )
	{
		for (Int i = 0; i < count; ++i)
		{
			number(x + 19, y + 19, i + 1);
			const Real a = text(x + 58, y, say(all[i].title), 30, FACE_HEAD, INK);
			y += a + text(x + 58, y + a, say(all[i].words), 21, FACE_TEXT, NOTE, AT_LEFT, wide - 58) + gap;
		}
	}

	/// name of the key as the game has it now, so a changed key map is told right
	UnicodeString keyOf( GameMessage::Type what, const char *usual )
	{
		AsciiString name = TheMetaMap ? TheMetaMap->uaKeyName(what) : AsciiString::TheEmptyString;
		if (name.isEmpty())
			name = usual;
		UnicodeString t;
		t.translate(name);
		return t;
	}

	void keyRow( Real x, Real& y, const UnicodeString& keys, UAGuideTextId words, Real wide )
	{
		const Real KEYS = 176;
		text(0, 0, keys, 21, FACE_BOLD, 0);
		DisplayString *measure = s_strings->all[s_strings->used - 1];
		Int w = 0, h = 0;
		measure->getSize(&w, &h);
		const Real kw = max(34.0f, w / s_k + 20.0f);
		rim(x, y, kw, 32);
		text(x + kw / 2, y + (32 - h / s_k) / 2, keys, 21, FACE_BOLD, INK, AT_CENTER);
		const Real used = text(x + KEYS, y + 3, say(words), 21, FACE_TEXT, INK, AT_LEFT, wide - KEYS);
		y += max(46.0f, used + 16.0f);
	}

	void keys( Real x, Real y, Real wide, Bool all )
	{
		const Real first = y;
		const UnicodeString wasd(L"W A S D");
		keyRow(x, y, wasd, UASettings_wasd() == UAWASD_OFF ? UAG_K_WASD_OFF : UAG_K_WASD, wide);
		keyRow(x, y, UnicodeString(L"Ctrl + 1"), UAG_K_GROUP, wide);
		keyRow(x, y, UnicodeString(L"1"), UAG_K_PICK, wide);
		keyRow(x, y, keyOf(GameMessage::MSG_META_SELECT_ALL, "Q"), UAG_K_ALL, wide);
		keyRow(x, y, keyOf(GameMessage::MSG_META_SELECT_MATCHING_UNITS, "E"), UAG_K_SAME, wide);
		keyRow(x, y, UnicodeString(L"Alt"), UAG_K_ALT, wide);
		keyRow(x, y, UnicodeString(L"Enter"), UAG_K_CHAT, wide);
		if (all)
		{
			x += wide + 60;
			y = first;
			keyRow(x, y, keyOf(GameMessage::MSG_META_SELECT_ALL_AIRCRAFT, "W"), UAG_K_AIR, wide);
			keyRow(x, y, UnicodeString(L"Shift + Enter"), UAG_K_CHATALL, wide);
			keyRow(x, y, UnicodeString(L"Y"), UAG_K_YES, wide);
			keyRow(x, y, UnicodeString(L"Ctrl"), UAG_K_DRAW, wide);
			keyRow(x, y, UnicodeString(L"Alt"), UAG_K_PING, wide);
		}
		keyRow(x, y, keyOf(GameMessage::MSG_META_TOGGLE_PAUSE_ALT, "F9"), UAG_K_PAUSE, wide);
		keyRow(x, y, UnicodeString(L"F1"), UAG_K_HELP, wide);
	}

	const UAGuideTextId TAB_NAMES[TABS] = { UAG_TAB_MAIN, UAG_TAB_BASE, UAG_TAB_PLANS, UAG_TAB_KEYS };
	Real s_tabX[TABS + 1];
	Bool inMatch() { return TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame(); }

	void fit()
	{
		const Real w = (Real)TheDisplay->getWidth(), h = (Real)TheDisplay->getHeight();
		s_k = min(w / 1920.0f, h / 1080.0f);
		s_x0 = (Int)((w - 1920.0f * s_k) / 2);
		s_y0 = (Int)((h - 1080.0f * s_k) / 2);
	}

	void drawQuestion()
	{
		plate(280, 236, 1360, 545);
		fill(1000, 239, 1, 541, GameMakeColor(150, 165, 115, 70));
		const Bool first = s_question == QUESTION_FIRST;
		Real y = 280;
		y += text(338, y, say(first ? UAG_Q_T : UAG_W_T), 56, FACE_HEAD, AMBER) + 18;
		y += text(338, y, say(first ? UAG_Q_STORY : UAG_W_STORY), 24, FACE_TEXT, INK, AT_LEFT, 610) + 18;
		text(338, y, say(first ? UAG_Q_STORY2 : UAG_W_STORY2), 24, FACE_BOLD, INK, AT_LEFT, 610);
		button(1040, 284, 550, 128, say(first ? UAG_FIRST : UAG_SECOND), 40, TRUE, say(first ? UAG_Q_FIRST : UAG_W_SECOND));
		button(1040, 430, 550, 104, say(first ? UAG_Q_HINTS_T : UAG_W_READ_T), 30, FALSE, say(first ? UAG_Q_HINTS : UAG_W_READ));
		button(1040, 552, 550, 104, say(first ? UAG_Q_OFF_T : UAG_W_LATER_T), 30, FALSE, say(first ? UAG_Q_OFF : UAG_W_LATER));
		if (first)
			text(1040, 686, say(UAG_Q_NOTE), 21, FACE_TEXT, NOTE, AT_LEFT, 550);
	}

	void drawPage()
	{
		const Real logo = inMatch() ? 0.0f : UAFront_pageLogo() * 1.5f - 44.0f;
		fill(104 + logo, 66, 6, 58, AMBER);
		text(130 + logo, 60, say(UAG_PAGE), 42, FACE_HEAD, INK);
		Real x = 104;
		for (Int i = 0; i < TABS; ++i)
		{
			const Bool over = s_tabX[i + 1] > s_tabX[i] && mouseIn(s_tabX[i], 140, s_tabX[i + 1] - s_tabX[i] - 46, 62);
			text(x, 150, say(TAB_NAMES[i]), 30, FACE_HEAD, i == s_tab ? AMBER : over ? INK : NOTE);
			Int w = 0, h = 0;
			s_strings->all[s_strings->used - 1]->getSize(&w, &h);
			s_tabX[i] = x;
			if (i == s_tab)
				fill(x, 200, w / s_k, 3, AMBER);
			x += w / s_k + 46;
		}
		s_tabX[TABS] = x;
		if (s_tab == TAB_MAIN)
		{
			const Bool east = inMatch() && UAHud_side(me()) == 2;	// the map is the same turned by half a circle
			const Image *map = TheMappedImageCollection ? TheMappedImageCollection->findImageByName("UA_MapShot") : nullptr;
			if (map)
				TheDisplay->drawImage(map, px(104), py(232), px(744), py(872));
			rim(104, 232, 640, 640);
			for (Int i = 0; map && i < (Int)ARRAY_SIZE(MARKS); ++i)
				number(104 + 640 * (east ? 1 - MARKS[i].x : MARKS[i].x), 232 + 640 * (east ? 1 - MARKS[i].y : MARKS[i].y), i + 1);
			list(MAIN_LIST, ARRAY_SIZE(MAIN_LIST), 790, 224, 570, 12);
			fill(1384, 232, 432, 640, PLATE);
			rim(1384, 232, 432, 640);
			text(1412, 244, say(UAG_K_T), 30, FACE_HEAD, AMBER);
			keys(1412, 300, 384, FALSE);
		}
		else
		{
			fill(104, 232, 1712, 640, PLATE);
			rim(104, 232, 1712, 640);
			if (s_tab == TAB_BASE)
				list(BASE_LIST, ARRAY_SIZE(BASE_LIST), 150, 276, 1610, 26);
			else if (s_tab == TAB_PLANS)
				list(PLANS_LIST, ARRAY_SIZE(PLANS_LIST), 150, 254, 1610, 10);
			else
				keys(150, 280, 740, TRUE);
		}
		button(104, 936, 230, 70, say(UAG_BACK), 28, FALSE);
		fill(372, 957, 28, 28, GameMakeColor(8, 11, 6, 236));
		rim(372, 957, 28, 28, mouseIn(372, 940, 330, 62));
		if (s_hints)
			fill(378, 963, 16, 16, AMBER);
		text(414, 956, say(UAG_HINTS), 24, FACE_TEXT, mouseIn(372, 940, 330, 62) ? AMBER : INK);
		if (!inMatch())
			button(1436, 930, 380, 80, say(s_tab == TAB_PLANS ? UAG_SECOND : UAG_FIRST), 34, TRUE);
	}

	void pageDraw( GameWindow *, WinInstanceData * )
	{
		s_strings = &s_pageStrings;
		s_strings->used = 0;
		fit();
		const Int w = TheDisplay->getWidth(), h = TheDisplay->getHeight();
		// in the menu the field of the main screen stands behind, without its entries
		const Bool field = !inMatch() && UAStyle_backdrop();
		if (!field)
			TheDisplay->drawFillRect(0, 0, w, h, GameMakeColor(5, 8, 5, inMatch() ? 205 : 235));
		if (s_question)
			drawQuestion();
		else
			drawPage();
	}

	void answered( Bool hints )
	{
		s_stage = s_question == QUESTION_SECOND ? (Int)STAGE_DONE : max(s_stage, (Int)STAGE_ASKED);
		s_hints = hints;
		store();
		close();
	}

	void startBattle( Int battle )
	{
		answered(TRUE);
		s_wanted = battle;
		g_uaQuickStart = TRUE;
		TheShell->push("Menus/SkirmishGameOptionsMenu.wnd");
	}

	void press()
	{
		fit();
		if (s_question)
		{
			if (mouseIn(1040, 284, 550, 128) || mouseIn(1040, 430, 550, 104) || mouseIn(1040, 552, 550, 104))
				uakit::click();
			if (mouseIn(1040, 284, 550, 128))
				startBattle(s_question == QUESTION_SECOND ? BATTLE_SECOND : BATTLE_FIRST);
			else if (mouseIn(1040, 430, 550, 104))
			{
				const Bool read = s_question == QUESTION_SECOND;
				answered(TRUE);
				if (read)
				{
					UAGuide_open();
					s_tab = TAB_PLANS;
				}
			}
			else if (mouseIn(1040, 552, 550, 104))
				answered(s_question == QUESTION_SECOND);
			return;
		}
		for (Int i = 0; i < TABS; ++i)
			if (mouseIn(s_tabX[i] - 10, 140, s_tabX[i + 1] - s_tabX[i] - 20, 72))
			{
				s_tab = i;
				uakit::click();
			}
		if (mouseIn(104, 936, 230, 70) || mouseIn(372, 940, 330, 62) || (!inMatch() && mouseIn(1436, 930, 380, 80)))
			uakit::click();
		if (mouseIn(104, 936, 230, 70))
			close();
		else if (mouseIn(372, 940, 330, 62))
			UAGuide_setHints(!s_hints);
		else if (!inMatch() && mouseIn(1436, 930, 380, 80))
			startBattle(s_tab == TAB_PLANS ? BATTLE_SECOND : BATTLE_FIRST);
	}

	WindowMsgHandledType pageInput( GameWindow *, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		if (msg == GWM_LEFT_UP)
			press();
		return msg == GWM_CHAR ? MSG_IGNORED : MSG_HANDLED;
	}

	WindowMsgHandledType pageSystem( GameWindow *window, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		if (msg == GWM_DESTROY && (window == s_page || !s_page))
		{
			s_page = nullptr;
			s_pageStrings.clear();
		}
		return msg == GWM_DESTROY ? MSG_HANDLED : MSG_IGNORED;
	}

	void openPage( Int question )
	{
		load();
		s_question = question;
		if (s_page)
			return;
		s_page = TheWindowManager->winCreate(nullptr, WIN_STATUS_ENABLED | WIN_STATUS_NO_FOCUS, 0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), pageSystem, nullptr);
		if (!s_page)
			return;
		s_page->winSetInputFunc(pageInput);
		s_page->winSetDrawFunc(pageDraw);
		TheWindowManager->winSetModal(s_page);
	}
}

void UAGuide_open()
{
	if (UAStyle_on())
		openPage(QUESTION_NONE);
}

Bool UAGuide_isOpen() { return s_page != nullptr; }

Bool UAGuide_ask()
{
	load();
	if ((s_stage != STAGE_NEW && s_stage != STAGE_WON) || !UAStyle_on() || UASelfTest_on() || s_page)
		return FALSE;
	if (s_stage == STAGE_WON && !s_hints)
		return FALSE;
	openPage(s_stage == STAGE_NEW ? QUESTION_FIRST : QUESTION_SECOND);
	return TRUE;
}

void UAGuide_firstBattle() { startBattle(BATTLE_FIRST); }

Int UAGuide_takeBattle()
{
	const Int was = s_wanted;
	s_wanted = BATTLE_NONE;
	s_next = was;
	return was;
}

Bool UAGuide_isNew()
{
	load();
	return s_stage < STAGE_WON;
}

Bool UAGuide_hints()
{
	load();
	return s_hints;
}

void UAGuide_setHints( Bool on, OptionPreferences *pref )
{
	load();
	if (on && !s_hints)
		s_seen = 0;			// switched on again: he wants to see them all
	if (!on)
	{
		s_hint = HINT_NONE;
		s_step = STEP_NONE;
	}
	s_hints = on;
	s_stage = max(s_stage, (Int)STAGE_ASKED);
	if (pref)
		put(*pref);
	else
		store();
}

Bool UAGuide_key( UnsignedByte key, Bool ctrl )
{
	if (key == KEY_ESC)
	{
		if (!s_page)
			return FALSE;
		if (s_question)
			answered(TRUE);
		else
			close();
		return TRUE;
	}
	if (key != KEY_F1 || !UAStyle_on())
		return FALSE;
	if (s_page)
	{
		if (!s_question)
			close();
		return TRUE;
	}
	s_cameraPlace |= ctrl;		// he keeps a place of the camera on F1 in this match
	if (s_cameraPlace || !playing())
		return FALSE;
	openPage(QUESTION_NONE);
	return TRUE;
}

void UAGuide_finale( Int lostSide )
{
	load();
	if (!playing() || lostSide == UAHud_side(me()) || s_stage >= STAGE_WON)
		return;
	s_stage = STAGE_WON;
	store();
}

void UAGuide_draw()
{
	const Bool on = playing();
	if (on)
	{
		load();
		const UnsignedInt now = TheGameLogic->getFrame();
		if (now < s_lookFrame)
			s_lookFrame = 0;
		if (!s_begun && now > (UnsignedInt)(2 * FPS))
		{
			s_begun = TRUE;
			look();
			s_lesson = s_next;
			s_next = BATTLE_NONE;
			if (s_lesson != BATTLE_NONE)
				beginStep(LESSON_FROM[s_lesson]);
		}
		if (s_begun && now >= s_lookFrame + FPS / 2)
		{
			s_lookFrame = now;
			look();
			s_bought |= goods() > 0;
			teach(now);
			if (s_step == STEP_NONE)
				advise(now);
			chooseGoal(now);
		}
	}
	if (on && s_begun && !s_page && !TheInGameUI->isQuitMenuVisible())
		drawGoal();
	Card c;
	const Bool shown = on && !s_page && !TheInGameUI->isQuitMenuVisible() && makeCard(c);
	if (shown && !s_card)
	{
		s_card = TheWindowManager->winCreate(nullptr, WIN_STATUS_ENABLED | WIN_STATUS_NO_FOCUS, 0, 0, 10, 10, cardSystem, nullptr);
		if (s_card)
		{
			s_card->winSetInputFunc(cardInput);
			s_card->winSetDrawFunc(cardDraw);
		}
	}
	if (!s_card)
		return;
	s_card->winHide(!shown);
	if (!shown)
		return;
	const Real k = UAHud_scale();
	const Int w = (Int)(CARD_W * k), h = max(10, (Int)(s_cardH * k));
	Int x = TheDisplay->getUILayoutOriginX() + (Int)(CARD_X * k), y = (Int)(CARD_Y * k);
	// a hint about something on the right stands above it, when no panel is open there
	if (s_hint != HINT_NONE && c.hasSpot && c.spot.lo.x > TheDisplay->getWidth() / 2 && !UAHud_sidePanel())
	{
		x = TheDisplay->getWidth() - w - (Int)(22 * k);
		y = UAHud_rightTop() - h - (Int)(26 * k);
	}
	s_card->winSetPosition(x, y);
	s_card->winSetSize(w, h);
	if (c.hasSpot && s_doneFrame == 0)
		point(c.spot, TRUE);
	if (c.hasPlace && s_doneFrame == 0)
		pointPlace(c.place);
}

void UAGuide_reset()
{
	s_cameraPlace = s_begun = s_bought = s_sent = s_knowsArmy = FALSE;
	s_step = STEP_NONE;
	s_lesson = BATTLE_NONE;
	s_goal.clear();
	s_goalFrame = s_hitFrame = 0;
	s_roadHealth = 0.0f;
	s_goalStrings.clear();
	s_hint = HINT_NONE;
	s_stepFrame = s_doneFrame = s_lookFrame = s_hintFrame = s_quietUntil = s_pointsSince = 0;
	s_lane = s_friendLane = -1;
	s_power = s_barracks = s_supply = nullptr;
	s_look = Look();
	s_cardH = 0;
	if (s_card && TheWindowManager)
		TheWindowManager->winDestroy(s_card);
	s_card = nullptr;
	close();
}

Bool UAGuide_hidesPopup( const AsciiString& label )
{
	return label.compareNoCase("RUBIZH:Rules") == 0;
}

void UAGuide_bought( const Player *who ) { s_bought |= who == me(); }
void UAGuide_sent( const Player *who ) { s_sent |= who == me(); }

void UAGuide_test( const char *what, Int n )
{
	const std::string w(what);
	s_tested = TRUE;
	if (w == "ask")
		openPage(n == 2 ? QUESTION_SECOND : QUESTION_FIRST);
	else if (w == "page")
	{
		openPage(QUESTION_NONE);
		s_tab = clamp(0, n, (Int)TABS - 1);
	}
	else if (w == "close")
		close();
	else if (w == "battle")
		s_next = clamp((Int)BATTLE_NONE, n, (Int)BATTLE_SECOND);
	else if (w == "step" && playing())
	{
		s_begun = TRUE;
		s_hint = HINT_NONE;
		s_lesson = n < STEP_MARK ? BATTLE_FIRST : BATTLE_SECOND;
		look();
		beginStep(clamp(0, n, (Int)STEP_NONE));
	}
	else if (w == "hint" && playing())
	{
		s_step = STEP_NONE;
		s_begun = TRUE;
		look();
		showHint(clamp(0, n, (Int)HINTS - 1), TheGameLogic->getFrame());
	}
}
