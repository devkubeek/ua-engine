// UA build, Rubizh map: units with tiles (UAUnits.h)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/ActionManager.h"
#include "Common/OptionPreferences.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Mouse.h"
#include "GameClient/UABars.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAHudLayout.h"
#include "GameClient/UALang.h"
#include "GameClient/UAUnits.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/Squad.h"

#include <algorithm>
#include <map>
#include <vector>

namespace
{
	enum { UNIT = 4, NUMBERS = 9 };						// machines in a unit; 0 stays free for the player
	const Real NEAR_HOME = 350.0f;						// world: a new tank fills up a unit that stands this close
	const Real HURT = 0.6f, DYING = 0.3f;

	const Color INK = GameMakeColor(239, 236, 226, 255), NOTE = GameMakeColor(185, 192, 171, 255), AMBER = GameMakeColor(242, 181, 58, 255);
	const Color DARK = GameMakeColor(23, 20, 10, 255), PLATE = GameMakeColor(10, 14, 8, 222), OVER = GameMakeColor(30, 38, 24, 236), EDGE = GameMakeColor(86, 98, 74, 255);
	const Color GOOD = GameMakeColor(159, 198, 92, 255), RED = GameMakeColor(240, 86, 63, 255), SHADE = GameMakeColor(0, 0, 0, 190), HOLE = GameMakeColor(20, 24, 15, 235);

	/// what a number stands for now: a unit that formed by itself, or the player's own group
	struct Unit
	{
		std::vector<ObjectID> men;
		Bool own;											// Ctrl + number: the engine keeps its list
		Real health;										// of the last look, to see that it is under fire
		UnsignedInt born, hitMs;
		Unit() : own(FALSE), health(0.0f), born(0), hitMs(0) {}
	};
	Unit s_units[NUMBERS + 1];
	std::map<ObjectID, Int> s_numbers;
	std::vector<ObjectID> s_loose;						// tanks that wait for a fourth
	UnsignedInt s_lookMs = 0, s_frame = 0;
	Bool s_auto = TRUE, s_loaded = FALSE;

	// what was drawn last, for the mouse
	enum HitKind { HIT_UNIT, HIT_NEW, HIT_KIND, HIT_MAN, HIT_REPAIR };
	struct Hit { IRegion2D r; Int kind, value; };
	std::vector<Hit> s_hits, s_panelHits;
	UnsignedInt s_hitsMs = 0, s_panelMs = 0;
	Hit s_down;
	Bool s_isDown = FALSE, s_rightDown = FALSE;
	Int s_lastNumber = 0;
	UnsignedInt s_lastMs = 0;

	enum { TEXTS = 40 };
	DisplayString *s_texts[TEXTS] = {};

	Bool inside( const IRegion2D& r, const ICoord2D& p ) { return p.x >= r.lo.x && p.x < r.hi.x && p.y >= r.lo.y && p.y < r.hi.y; }
	Bool isUnder( const IRegion2D& r ) { return TheMouse && inside(r, TheMouse->getMouseStatus()->pos); }
	Int px( Real v ) { return max(1, (Int)(v * UAHud_barScale() + 0.5f)); }

	/// align: 0 = from the left edge, 1 = in the middle of x
	void write( Int slot, const UnicodeString& t, Real size, Int x, Int middleY, Color color, Int align, Bool heavy = FALSE )
	{
		if (slot >= TEXTS || !TheDisplayStringManager || !TheWindowManager)
			return;
		DisplayString *&d = s_texts[slot];
		if (!d)
			d = TheDisplayStringManager->newDisplayString();
		GameFont *font = TheWindowManager->winFindFont(heavy ? "UAOswald" : "UAInterBold", max(8, (Int)(0.75f * UAHud_letters(size) + 0.5f)), FALSE);
		if (font && d->getFont() != font)
			d->setFont(font);
		if (d->getText().compare(t) != 0)
			d->setText(t);
		Int w = 0, h = 0;
		d->getSize(&w, &h);
		d->draw(align ? x - w / 2 : x, middleY - h / 2, color, color == DARK ? 0 : SHADE);
	}

	Object *alive( ObjectID id )
	{
		Object *o = TheGameLogic->findObjectByID(id);
		return o && !o->isEffectivelyDead() ? o : nullptr;
	}

	Real healthOf( const Object *o )
	{
		const BodyModuleInterface *body = o->getBodyModule();
		return body && body->getMaxHealth() > 0.0f ? clamp(0.0f, body->getHealth() / body->getMaxHealth(), 1.0f) : 1.0f;
	}

	void gather( Object *obj, void *list )
	{
		if (obj && !obj->isEffectivelyDead() && obj->isSelectable() && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && UABars_troopOf(obj) == UATROOP_TANK)
			((std::vector<Object *> *)list)->push_back(obj);
	}

	Bool closeTo( const Unit& u, const Object *o )
	{
		for (size_t i = 0; i < u.men.size(); ++i)
			if (const Object *m = alive(u.men[i]))
			{
				const Real dx = m->getPosition()->x - o->getPosition()->x, dy = m->getPosition()->y - o->getPosition()->y;
				if (dx * dx + dy * dy < NEAR_HOME * NEAR_HOME)
					return TRUE;
			}
		return FALSE;
	}

	Int freeNumber()
	{
		for (Int n = 1; n <= NUMBERS; ++n)
			if (s_units[n].men.empty())
				return n;
		return 0;
	}

	/// five times a second: who died, which groups the player made, are there four new tanks
	void look( Player *me, UnsignedInt ms )
	{
		// the player's own groups come first; a unit that had this number moves to a free one
		Unit moved[NUMBERS + 1];
		Int movedCount = 0;
		std::map<ObjectID, Int> numbers;
		for (Int n = 1; n <= NUMBERS; ++n)
		{
			Squad *squad = me->getHotkeySquad(n);
			std::vector<ObjectID> men;
			if (squad)
			{
				const VecObjectPtr& all = squad->getLiveObjects();
				for (size_t i = 0; i < all.size(); ++i)
					if (all[i]->getControllingPlayer() == me)
						men.push_back(all[i]->getID());
			}
			Unit& u = s_units[n];
			if (!men.empty())
			{
				if (!u.own && !u.men.empty())
					moved[movedCount++] = u;
				if (!u.own)
				{
					u = Unit();
					u.own = TRUE;
					u.born = ms;
				}
				u.men.swap(men);
				for (size_t i = 0; i < u.men.size(); ++i)
					numbers[u.men[i]] = n;
			}
			else if (u.own)
				u = Unit();
		}
		for (Int i = 0; i < movedCount; ++i)
			if (const Int n = freeNumber())
				s_units[n] = moved[i];
		for (Int n = 1; n <= NUMBERS; ++n)
		{
			Unit& u = s_units[n];
			if (u.own)
				continue;
			size_t kept = 0;
			for (size_t i = 0; i < u.men.size(); ++i)
			{
				const Object *o = alive(u.men[i]);
				if (o && s_auto && o->getControllingPlayer() == me && !numbers.count(u.men[i]))
				{
					numbers[u.men[i]] = n;
					u.men[kept++] = u.men[i];
				}
			}
			u.men.resize(kept);
			if (!kept)
				u = Unit();
		}

		s_loose.clear();
		if (s_auto)
		{
			std::vector<Object *> tanks;
			me->iterateObjects(gather, &tanks);
			// the order they were built in
			std::sort(tanks.begin(), tanks.end(), [](const Object *a, const Object *b) { return a->getID() < b->getID(); });
			for (size_t i = 0; i < tanks.size(); ++i)
			{
				const ObjectID id = tanks[i]->getID();
				if (numbers.count(id) || me->getSquadNumberForObject(tanks[i]) != NO_HOTKEY_SQUAD)
					continue;
				Int home = 0;
				for (Int n = 1; n <= NUMBERS && !home; ++n)
					if (!s_units[n].own && !s_units[n].men.empty() && s_units[n].men.size() < UNIT && closeTo(s_units[n], tanks[i]))
						home = n;
				if (home)
				{
					s_units[home].men.push_back(id);
					numbers[id] = home;
					continue;
				}
				s_loose.push_back(id);
				const Int n = s_loose.size() == UNIT ? freeNumber() : 0;
				if (n)
				{
					s_units[n] = Unit();
					s_units[n].men.swap(s_loose);
					s_units[n].born = ms;
					for (size_t m = 0; m < s_units[n].men.size(); ++m)
						numbers[s_units[n].men[m]] = n;
				}
			}
		}
		s_numbers.swap(numbers);

		for (Int n = 1; n <= NUMBERS; ++n)
		{
			Unit& u = s_units[n];
			Real sum = 0.0f;
			for (size_t i = 0; i < u.men.size(); ++i)
				if (const Object *o = alive(u.men[i]))
					sum += healthOf(o);
			// a lost machine counts as hit, a new one hides a hit for a fifth of a second
			if (sum < u.health - 0.004f)
				u.hitMs = ms;
			u.health = sum;
		}
	}

	Player *owner()
	{
		Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		return me && me->isPlayerActive() && UAHud_fixedCamera() ? me : nullptr;
	}

	Bool canTake( const Object *o )
	{
		return o && o->getDrawable() && o->isSelectable() && !o->isContained() && o->isLocallyControlled();
	}

	/// the same orders as after a click or a frame on the ground
	void take( const std::vector<ObjectID>& men, Bool add )
	{
		std::vector<Object *> list;
		for (size_t i = 0; i < men.size(); ++i)
			if (Object *o = alive(men[i]))
				if (canTake(o))
					list.push_back(o);
		if (list.empty())
			return;
		if (!add)
			TheInGameUI->deselectAllDrawables();
		GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
		msg->appendBooleanArgument(!add);
		for (size_t i = 0; i < list.size(); ++i)
		{
			msg->appendObjectIDArgument(list[i]->getID());
			TheInGameUI->selectDrawable(list[i]->getDrawable());
		}
	}

	void lookAt( const std::vector<ObjectID>& men )
	{
		// the machine that has most others round it, so that one far away does not pull the camera into a field
		const Object *best = nullptr;
		Int most = -1;
		for (size_t i = 0; i < men.size(); ++i)
		{
			const Object *a = alive(men[i]);
			Int count = 0;
			for (size_t j = 0; a && j < men.size(); ++j)
				if (const Object *b = alive(men[j]))
				{
					const Real dx = a->getPosition()->x - b->getPosition()->x, dy = a->getPosition()->y - b->getPosition()->y;
					count += dx * dx + dy * dy < 250.0f * 250.0f ? 1 : 0;
				}
			if (a && count > most)
			{
				most = count;
				best = a;
			}
		}
		if (best)
			TheTacticalView->userLookAt(best->getPosition());
	}

	void pressed( Int number, Bool add )
	{
		const UnsignedInt ms = timeGetTime();
		if (number == s_lastNumber && ms - s_lastMs < 450 && !add)
			lookAt(s_units[number].men);
		take(s_units[number].men, add);
		s_lastNumber = number;
		s_lastMs = ms;
	}

	std::vector<ObjectID> selected()
	{
		std::vector<ObjectID> out;
		const DrawableList *all = TheInGameUI->getAllSelectedDrawables();
		for (DrawableListCIt it = all->begin(); it != all->end(); ++it)
			if (const Object *o = *it ? (*it)->getObject() : nullptr)
				if (!o->isEffectivelyDead())
					out.push_back(o->getID());
		return out;
	}

	/// the closest place that mends this machine
	Object *padFor( const Object *man )
	{
		Object *best = nullptr;
		Real nearest = 0.0f;
		if (!man->isKindOf(KINDOF_VEHICLE) || man->isKindOf(KINDOF_AIRCRAFT))
			return nullptr;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (!o->isKindOf(KINDOF_REPAIR_PAD) || o->isEffectivelyDead() || o->getControllingPlayer() != man->getControllingPlayer()
				|| !TheActionManager->canGetRepairedAt(man, o, CMD_FROM_PLAYER))
				continue;
			const Real dx = o->getPosition()->x - man->getPosition()->x, dy = o->getPosition()->y - man->getPosition()->y, d = dx * dx + dy * dy;
			if (!best || d < nearest)
			{
				best = o;
				nearest = d;
			}
		}
		return best;
	}

	/// the damaged ones go to be mended, the others stay selected
	void repair()
	{
		const std::vector<ObjectID> all = selected();
		std::vector<ObjectID> hurt, rest;
		Object *pad = nullptr;
		for (size_t i = 0; i < all.size(); ++i)
		{
			const Object *o = alive(all[i]);
			Object *p = o && healthOf(o) < HURT && canTake(o) ? padFor(o) : nullptr;
			if (p && !pad)
				pad = p;
			(p ? hurt : rest).push_back(all[i]);
		}
		if (!pad)
			return;
		take(hurt, FALSE);
		TheMessageStream->appendMessage(GameMessage::MSG_GET_REPAIRED)->appendObjectIDArgument(pad->getID());
		pickAndPlayUnitVoiceResponse(TheInGameUI->getAllSelectedDrawables(), GameMessage::MSG_GET_REPAIRED);
		take(rest, FALSE);
	}

	/// the machines that are selected become the player's own group with the first free number, as with Ctrl + number
	void form()
	{
		const Int n = freeNumber();
		if (!n)
			return;
		const std::vector<ObjectID> all = selected();
		GameMessage *msg = TheMessageStream->appendMessage((GameMessage::Type)(GameMessage::MSG_CREATE_TEAM0 + n));
		for (size_t i = 0; i < all.size(); ++i)
			if (canTake(alive(all[i])))
				msg->appendObjectIDArgument(all[i]);
	}

	/// what most of them are
	Int kindOf( const std::vector<ObjectID>& men, Bool *mixed )
	{
		Int counts[UATROOP_COUNT] = {}, best = UATROOP_VEHICLE, sum = 0;
		for (size_t i = 0; i < men.size(); ++i)
			if (const Object *o = alive(men[i]))
			{
				const Int t = UABars_troopOf(o);
				if (t == UATROOP_NONE)
					continue;
				++counts[t];
				++sum;
			}
		for (Int t = 0; t < UATROOP_COUNT; ++t)
			if (counts[t] > counts[best])
				best = t;
		*mixed = counts[best] * 4 < sum * 3;
		return best;
	}

	UnicodeString nameOf( Int number, Int kind, Bool mixed )
	{
		UnicodeString t;
		if (mixed)
			t.format(UA_T(L"\u0413\u0440\u0443\u043f\u0430 %d", L"Group %d"), number);
		else switch (kind)
		{
			case UATROOP_TANK: t.format(UA_T(L"%d-\u0439 \u0442\u0430\u043d\u043a\u043e\u0432\u0438\u0439 \u0432\u0437\u0432\u043e\u0434", L"Tank platoon %d"), number); break;
			case UATROOP_INFANTRY: t.format(UA_T(L"\u0428\u0442\u0443\u0440\u043c\u043e\u0432\u0430 \u0433\u0440\u0443\u043f\u0430 %d", L"Assault group %d"), number); break;
			case UATROOP_ARTILLERY: t.format(UA_T(L"\u0411\u0430\u0442\u0430\u0440\u0435\u044f %d", L"Battery %d"), number); break;
			case UATROOP_DRONE: t.format(UA_T(L"\u0414\u0440\u043e\u043d\u0438, \u0433\u0440\u0443\u043f\u0430 %d", L"Drones, group %d"), number); break;
			case UATROOP_AIRCRAFT: t.format(UA_T(L"\u041b\u0430\u043d\u043a\u0430 %d", L"Flight %d"), number); break;
			default: t.format(UA_T(L"\u0413\u0440\u0443\u043f\u0430 %d", L"Group %d"), number); break;
		}
		return t;
	}

	void hit( std::vector<Hit>& list, const IRegion2D& r, HitKind kind, Int value )
	{
		Hit h;
		h.r = r;
		h.kind = kind;
		h.value = value;
		list.push_back(h);
	}

	/// only when the mouse rests there, the row lies on the way to the panel
	void rested( const IRegion2D& r, const UnicodeString& t, UnsignedInt ms )
	{
		static Int s_x = -1;
		static UnsignedInt s_since = 0, s_last = 0;
		if (r.lo.x != s_x || ms - s_last > 400)
			s_since = ms;
		s_x = r.lo.x;
		s_last = ms;
		if (ms - s_since >= 500)
			UAHud_hint(r, t);
	}

	void drawTile( const IRegion2D& r, Int n, UnsignedInt ms )
	{
		const Unit& u = s_units[n];
		const Int w = r.hi.x - r.lo.x, h = r.hi.y - r.lo.y, bar = px(4.0f), pad = px(6.0f);
		Int dying = 0, hurt = 0, sum = 0, chosen = 0;
		for (size_t i = 0; i < u.men.size(); ++i)
			if (const Object *o = alive(u.men[i]))
			{
				const Real part = healthOf(o);
				++sum;
				dying += part < DYING ? 1 : 0;
				hurt += part >= DYING && part < HURT ? 1 : 0;
				chosen += o->getDrawable() && o->getDrawable()->isSelected() ? 1 : 0;
			}
		if (!sum)
			return;
		const Bool all = chosen == sum, over = isUnder(r), fresh = ms - u.born < 1600, fire = u.hitMs && ms - u.hitMs < 2500;
		const Bool blink = (ms / 260) % 2 == 0;
		UAHud_plate(all || over || (fresh && blink) ? "UA_HTileOn" : "UA_HTile", r);
		if (fire && blink)
			TheDisplay->drawOpenRect(r.lo.x, r.lo.y, w, h, (Real)px(3.0f), RED);

		// the number is the key
		const Int rim = px(4.0f), key = px(24.0f), row = r.lo.y + (h - bar - px(4.0f)) / 2;
		TheDisplay->drawFillRect(r.lo.x + rim, r.lo.y + rim, key, h - 2 * rim, all ? AMBER : GameMakeColor(66, 70, 62, 255));
		UnicodeString t;
		t.format(L"%d", n);
		write(n * 2, t, 26.0f, r.lo.x + rim + key / 2, r.lo.y + h / 2, all ? DARK : INK, 1, TRUE);

		Bool mixed = FALSE;
		const Int kind = kindOf(u.men, &mixed), sign = px(28.0f), x = r.lo.x + rim + key + px(4.0f);
		UABars_sign(kind, x, row - sign / 2, sign, INK);
		t.format(L"%d", sum);
		write(n * 2 + 1, t, 27.0f, x + sign + px(4.0f), row, INK, 0, TRUE);

		if (dying)
			UABars_warning(r.hi.x - px(14.0f), r.lo.y - px(6.0f), px(18.0f), (ms / 450) % 2 ? RED : GameMakeColor(255, 140, 116, 255));

		// shares of the sound, the damaged and the nearly lost, as on the plates in the field
		const Int bx = r.lo.x + rim + key + pad, bw = w - key - 2 * (pad + rim), by = r.hi.y - rim - bar - px(3.0f);
		const Int red = dying ? max(px(5.0f), bw * dying / sum) : 0, yellow = hurt ? max(px(5.0f), bw * hurt / sum) : 0;
		TheDisplay->drawFillRect(bx, by, max(0, bw - red - yellow), bar, GOOD);
		if (yellow)
			TheDisplay->drawFillRect(bx + bw - red - yellow, by, yellow, bar, AMBER);
		if (red)
			TheDisplay->drawFillRect(bx + bw - red, by, red, bar, RED);

		if (over)
		{
			UnicodeString hint = nameOf(n, kind, mixed), more;
			if (dying + hurt)
			{
				more.format(UA_T(L", \u043f\u043e\u0448\u043a\u043e\u0434\u0436\u0435\u043d\u0438\u0445: %d", L", damaged: %d"), dying + hurt);
				hint.concat(more);
			}
			hint.concat(UA_T(L"\n\u041a\u043b\u0456\u043a \u0430\u0431\u043e \u0446\u0438\u0444\u0440\u0430: \u0432\u0438\u0431\u0440\u0430\u0442\u0438. \u0414\u0432\u0456\u0447\u0456: \u043f\u043e\u043a\u0430\u0437\u0430\u0442\u0438 \u043d\u0430 \u043a\u0430\u0440\u0442\u0456", L"\nClick or number key: select. Twice: show on the map"));
			rested(r, hint, ms);
		}
	}
}

void UAUnits_draw()
{
	s_hits.clear();
	Player *me = owner();
	if (!me || !TheInGameUI || !TheGameLogic || TheInGameUI->isQuitMenuVisible())		// the tiles come after all windows and would lie on the menu
		return;
	const UnsignedInt ms = timeGetTime();
	if (TheGameLogic->getFrame() < s_frame)			// another match
		UAUnits_reset();
	s_frame = TheGameLogic->getFrame();
	UAUnits_auto();
	if (ms - s_lookMs >= 200)
	{
		s_lookMs = ms;
		look(me, ms);
	}

	IRegion2D row;
	if (!UAHud_place(UAR_Units, &row))
		return;
	s_hitsMs = ms;
	Int units = 0;
	for (Int n = 1; n <= NUMBERS; ++n)
		units += s_units[n].men.empty() ? 0 : 1;
	const Int gap = px(6.0f), w = min(px(104.0f), (row.hi.x - row.lo.x - px(50.0f)) / max(1, units) - gap);
	Int x = row.lo.x;
	IRegion2D r = row;
	for (Int n = 1; n <= NUMBERS; ++n)
	{
		if (s_units[n].men.empty())
			continue;
		r.lo.x = x;
		r.hi.x = x + w;
		x += w + gap;
		drawTile(r, n, ms);
		hit(s_hits, r, HIT_UNIT, n);
	}

	// one for the mouse: what is selected and has no number yet can get one
	const std::vector<ObjectID> all = selected();
	Int mine = 0, number = -1;
	Bool same = TRUE;
	for (size_t i = 0; i < all.size(); ++i)
	{
		const Object *o = alive(all[i]);
		if (!canTake(o) || o->isKindOf(KINDOF_STRUCTURE))
			continue;
		++mine;
		const Int its = UAUnits_numberOf(all[i]);
		same = same && (number < 0 || its == number);
		number = its;
	}
	if (mine > 1 && (!same || number == 0) && freeNumber())
	{
		r.lo.x = x;
		r.hi.x = x + px(46.0f);
		const Bool over = isUnder(r);
		UAHud_plate(over ? "UA_HKeyHi" : "UA_HKey", r);
		const Int cx = (r.lo.x + r.hi.x) / 2, cy = (r.lo.y + r.hi.y) / 2, arm = px(8.0f), thick = px(3.0f);
		TheDisplay->drawFillRect(cx - arm, cy - thick / 2, 2 * arm, thick, over ? AMBER : INK);
		TheDisplay->drawFillRect(cx - thick / 2, cy - arm, thick, 2 * arm, over ? AMBER : INK);
		hit(s_hits, r, HIT_NEW, 0);
		if (over)
		{
			UnicodeString t;
			t.format(UA_T(L"\u0417\u0440\u043e\u0431\u0438\u0442\u0438 \u0433\u0440\u0443\u043f\u0443 %d \u0456\u0437 \u0432\u0438\u0431\u0440\u0430\u043d\u0438\u0445", L"Make group %d of the selected"), freeNumber());
			rested(r, t, ms);
		}
	}
}

void UAUnits_drawSelection( const IRegion2D& portrait, const IRegion2D& health )
{
	s_panelHits.clear();
	s_panelMs = timeGetTime();
	std::vector<ObjectID> all = selected();
	if (all.empty())
		return;

	// what is in it: a square for each kind
	Int counts[UATROOP_COUNT + 1] = {}, bad[UATROOP_COUNT + 1] = {}, kinds = 0;
	struct Man { ObjectID id; Real part; Int state; };
	std::vector<Man> men;
	for (size_t i = 0; i < all.size(); ++i)
	{
		const Object *o = alive(all[i]);
		if (!o)
			continue;
		const Int troop = UABars_troopOf(o), t = troop == UATROOP_NONE ? UATROOP_COUNT : troop;
		Man m;
		m.id = all[i];
		m.part = healthOf(o);
		m.state = m.part < DYING ? 0 : m.part < HURT ? 1 : 2;
		men.push_back(m);
		kinds += counts[t]++ == 0 ? 1 : 0;
		bad[t] += m.state == 0 ? 1 : 0;
	}
	// each machine by itself, the worst first: an average would hide the one that is about to be lost
	std::stable_sort(men.begin(), men.end(), [](const Man& a, const Man& b) { return a.state != b.state ? a.state < b.state : a.id < b.id; });
	Int broken = 0;
	for (size_t i = 0; i < men.size() && men[i].state < 2; ++i)
	{
		const Object *o = alive(men[i].id);
		broken += o && canTake(o) && padFor(o) ? 1 : 0;
	}
	TheDisplay->drawFillRect(portrait.lo.x, portrait.lo.y, portrait.hi.x - portrait.lo.x, portrait.hi.y - portrait.lo.y, GameMakeColor(13, 15, 14, 255));
	IRegion2D top = portrait;
	if (broken)
	{
		IRegion2D r = portrait;
		r.lo.x += px(6.0f); r.hi.x -= px(6.0f); r.hi.y -= px(5.0f); r.lo.y = r.hi.y - px(29.0f);
		top.hi.y = r.lo.y - px(3.0f);
		const Bool over = isUnder(r);
		UAHud_plate(over ? "UA_HRedHi" : "UA_HRed", r);
		UnicodeString t;
		t.format(UA_T(L"%d \u0423 \u0420\u0415\u041c\u041e\u041d\u0422", L"REPAIR %d"), broken);
		write(36, t, 19.0f, (r.lo.x + r.hi.x) / 2, (r.lo.y + r.hi.y) / 2, GameMakeColor(255, 238, 224, 255), 1, TRUE);
		hit(s_panelHits, r, HIT_REPAIR, 0);
		if (over)
			UAHud_hint(r, UnicodeString(UA_T(L"\u041f\u043e\u0448\u043a\u043e\u0434\u0436\u0435\u043d\u0456 \u0457\u0434\u0443\u0442\u044c \u0443 \u0440\u0435\u043c\u043e\u043d\u0442, \u0440\u0435\u0448\u0442\u0430 \u043b\u0438\u0448\u0430\u0454\u0442\u044c\u0441\u044f \u0437 \u0442\u043e\u0431\u043e\u044e", L"The damaged go to be repaired, the others stay with you")));
	}
	const Int gap = px(3.0f), columns = kinds > 3 ? 2 : 1, rows = (kinds + columns - 1) / columns;
	const Int cw = (top.hi.x - top.lo.x - gap * (columns + 1)) / columns, ch = (top.hi.y - top.lo.y - gap * (rows + 1)) / rows;
	Int place = 0;
	for (Int t = 0; t <= UATROOP_COUNT; ++t)
	{
		if (!counts[t])
			continue;
		IRegion2D r;
		r.lo.x = portrait.lo.x + gap + (place % columns) * (cw + gap);
		r.lo.y = portrait.lo.y + gap + (place / columns) * (ch + gap);
		r.hi.x = r.lo.x + cw;
		r.hi.y = r.lo.y + ch;
		const Bool over = isUnder(r) && kinds > 1;
		if (kinds > 1)
		{
			TheDisplay->drawFillRect(r.lo.x, r.lo.y, cw, ch, over ? OVER : HOLE);
			TheDisplay->drawOpenRect(r.lo.x, r.lo.y, cw, ch, 1.0f, over ? AMBER : EDGE);
		}
		const Int sign = min(px(kinds == 1 ? 64.0f : 30.0f), ch - px(4.0f)), cy = (r.lo.y + r.hi.y) / 2, x = r.lo.x + px(kinds == 1 ? 24.0f : columns == 1 ? 40.0f : 10.0f);
		if (t < UATROOP_COUNT)
			UABars_sign(t, x, cy - sign / 2, sign, bad[t] ? GameMakeColor(255, 150, 130, 255) : INK);
		else
			TheDisplay->drawOpenRect(x + sign / 4, cy - sign / 4, sign / 2, sign / 2, 2.0f, INK);
		UnicodeString n;
		n.format(L"%d", counts[t]);
		write(24 + place, n, kinds == 1 ? 58.0f : ch < px(30.0f) ? 22.0f : 27.0f, x + sign + px(kinds == 1 ? 10.0f : 8.0f), cy, INK, 0, TRUE);
		if (kinds > 1)
			hit(s_panelHits, r, HIT_KIND, t);
		++place;
		if (over)
			UAHud_hint(r, UnicodeString(UA_T(L"\u041b\u0438\u0448\u0438\u0442\u0438 \u0432\u0438\u0431\u0440\u0430\u043d\u0438\u043c\u0438 \u0442\u0456\u043b\u044c\u043a\u0438 \u0446\u0438\u0445", L"Keep only these selected")));
	}

	IRegion2D bar = health;
	const Int count = (Int)men.size(), wide = bar.hi.x - bar.lo.x, tall = bar.hi.y - bar.lo.y;
	const Real step = max((Real)px(7.0f), (Real)wide / max(1, count));
	const Int space = step > px(16.0f) ? px(4.0f) : 1;
	const UnsignedInt ms = timeGetTime();
	for (Int i = 0; i < count && (i + 1) * step <= wide + 1; ++i)
	{
		IRegion2D r;
		r.lo.x = bar.lo.x + (Int)(i * step);
		r.hi.x = bar.lo.x + (Int)((i + 1) * step) - space;
		r.lo.y = bar.lo.y;
		r.hi.y = bar.hi.y;
		const Int w = r.hi.x - r.lo.x;
		const Bool over = isUnder(r);
		TheDisplay->drawFillRect(r.lo.x, r.lo.y, w, tall, HOLE);
		Color c = men[i].state == 2 ? GOOD : men[i].state == 1 ? AMBER : RED;
		if (men[i].state == 0 && (ms / 450) % 2 == 0)
			c = GameMakeColor(255, 140, 116, 255);
		// from the left while there is room, as every bar of health; from below when there are too many of them
		if (w >= px(14.0f))
		{
			const Int full = max(px(3.0f), (Int)(w * men[i].part + 0.5f));
			TheDisplay->drawFillRect(r.lo.x, r.lo.y, full, tall, c);
			TheDisplay->drawFillRect(r.lo.x, r.lo.y, full, tall / 3, GameMakeColor(255, 255, 255, 44));
		}
		else
		{
			const Int high = max(px(3.0f), (Int)(tall * men[i].part + 0.5f));
			TheDisplay->drawFillRect(r.lo.x, r.hi.y - high, w, high, c);
		}
		if (over)
			TheDisplay->drawOpenRect(r.lo.x, r.lo.y, w, tall, 2.0f, INK);
		hit(s_panelHits, r, HIT_MAN, (Int)men[i].id);
		if (over)
			if (const Object *o = alive(men[i].id))
			{
				UnicodeString t = o->getTemplate()->getDisplayName(), more;
				more.format(L"  %d / %d", (Int)ceilf(o->getBodyModule()->getHealth()), (Int)ceilf(o->getBodyModule()->getMaxHealth()));
				t.concat(more);
				UAHud_hint(r, t);
			}
	}
}

Bool UAUnits_mouse( Int msg, const ICoord2D& mouse )
{
	const UnsignedInt ms = timeGetTime();
	Hit h;
	h.kind = -1;
	h.value = 0;
	if (TheInGameUI && !TheInGameUI->isQuitMenuVisible() && TheInGameUI->getInputEnabled())
	{
		for (size_t i = 0; i < s_hits.size() && ms - s_hitsMs < 700; ++i)
			if (inside(s_hits[i].r, mouse))
				h = s_hits[i];
		for (size_t i = 0; i < s_panelHits.size() && ms - s_panelMs < 700; ++i)
			if (inside(s_panelHits[i].r, mouse))
				h = s_panelHits[i];
	}
	switch (msg)
	{
		case GWM_LEFT_DOWN:
		case GWM_LEFT_DOUBLE_CLICK:
			s_isDown = h.kind >= 0;
			s_down = h;
			return s_isDown;
		case GWM_LEFT_DRAG:
			return s_isDown;
		case GWM_RIGHT_DOWN:
		case GWM_RIGHT_DOUBLE_CLICK:
			s_rightDown = h.kind >= 0;
			return s_rightDown;
		case GWM_RIGHT_UP:
		{
			const Bool was = s_rightDown;
			s_rightDown = FALSE;
			return was;
		}
		case GWM_LEFT_UP:
			break;
		default:
			return FALSE;
	}
	if (!s_isDown)
		return FALSE;
	s_isDown = FALSE;
	if (h.kind != s_down.kind || h.value != s_down.value || !owner())
		return TRUE;
	const Bool add = TheInGameUI->isInPreferSelectionMode();
	switch (h.kind)
	{
		case HIT_UNIT:
			pressed(h.value, add);
			break;
		case HIT_NEW:
			form();
			break;
		case HIT_KIND:
		{
			const std::vector<ObjectID> all = selected();
			std::vector<ObjectID> some;
			for (size_t i = 0; i < all.size(); ++i)
				if (const Object *o = alive(all[i]))
				{
					const Int t = UABars_troopOf(o);
					if ((t == UATROOP_NONE ? (Int)UATROOP_COUNT : t) == h.value)
						some.push_back(all[i]);
				}
			take(some, FALSE);
			break;
		}
		case HIT_MAN:
			take(std::vector<ObjectID>(1, (ObjectID)h.value), FALSE);
			break;
		case HIT_REPAIR:
			repair();
			break;
	}
	return TRUE;
}

Bool UAUnits_key( Int number )
{
	if (number < 1 || number > NUMBERS || !owner() || s_units[number].own || s_units[number].men.empty())
		return FALSE;
	pressed(number, FALSE);
	return TRUE;
}

Bool UAUnits_look( Int number )
{
	if (number < 1 || number > NUMBERS || !owner() || s_units[number].own || s_units[number].men.empty())
		return FALSE;
	lookAt(s_units[number].men);
	return TRUE;
}

void UAUnits_mates( const Object *obj, std::list<Drawable *> *add )
{
	const Int n = obj && owner() ? UAUnits_numberOf(obj->getID()) : 0;
	if (!n || s_units[n].own)
		return;
	for (size_t i = 0; i < s_units[n].men.size(); ++i)
	{
		const Object *o = alive(s_units[n].men[i]);
		if (o && o != obj && canTake(o))
			add->push_back(o->getDrawable());
	}
}

Int UAUnits_numberOf( ObjectID id )
{
	const std::map<ObjectID, Int>::const_iterator it = s_numbers.find(id);
	return it == s_numbers.end() ? 0 : it->second;
}

void UAUnits_reset()
{
	for (Int n = 0; n <= NUMBERS; ++n)
		s_units[n] = Unit();
	s_numbers.clear();
	s_loose.clear();
	s_hits.clear();
	s_panelHits.clear();
	s_isDown = s_rightDown = FALSE;
	s_lastNumber = 0;
	s_frame = 0;
	if (TheDisplayStringManager)
		for (Int i = 0; i < TEXTS; ++i)
			if (s_texts[i])
			{
				TheDisplayStringManager->freeDisplayString(s_texts[i]);
				s_texts[i] = nullptr;
			}
}

Bool UAUnits_auto()
{
	if (!s_loaded)
	{
		s_loaded = TRUE;
		OptionPreferences pref;
		const OptionPreferences::const_iterator it = pref.find("UAPlatoons");
		s_auto = it == pref.end() || it->second.compareNoCase("no") != 0;
	}
	return s_auto;
}

void UAUnits_setAuto( Bool on, OptionPreferences *pref )
{
	s_loaded = TRUE;
	s_auto = on;
	if (pref)
		(*pref)["UAPlatoons"] = on ? "yes" : "no";
}
