// UA build: big announcements at the top of the screen on the Rubizh map.
// What to announce and when is worked out from the match itself in its own frames, so all players see the same
// at the same moment. It only reads: no random numbers, no orders, no changes of objects, counters or flags.
// The pictures come from tools/announce; without them in the mod nothing is drawn.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Color.h"
#include "GameClient/UALang.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/Image.h"
#include "GameClient/UAAnnounce.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAMusic.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/UATrench.h"
#include "GameLogic/UAGate.h"

namespace
{
	// the order is that of the pictures in tools/announce/art.html
	enum What { CONTACT, PLATOON, COMPANY, BATTALION, FIRST_POSITION, BREAKTHROUGH, CHECKPOINT, HQ_OPEN, AIRFIELD, TURN, SUPERWEAPON, HELD, POSITION, WHATS };

	struct Kind
	{
		Int priority;			///< the higher one is shown first
		Real scale, seconds;
		Int waits;				///< seconds it may wait for its turn, then it is old news
		const char *speech;		///< a place for the announcer, see UAFeed_voice; nullptr = silent
	};
	const Kind KINDS[WHATS] =
	{
		{ 3, 0.69f, 3.4f, 10, nullptr },	// CONTACT
		{ 1, 0.69f, 3.0f, 5, nullptr },		// PLATOON
		{ 4, 0.74f, 3.6f, 8, nullptr },		// COMPANY
		{ 6, 0.86f, 4.4f, 12, nullptr },	// BATTALION
		{ 4, 0.69f, 3.6f, 14, nullptr },	// FIRST_POSITION
		{ 8, 0.86f, 4.6f, 20, nullptr },	// BREAKTHROUGH
		{ 7, 0.77f, 4.0f, 20, nullptr },	// CHECKPOINT
		{ 9, 0.86f, 4.8f, 25, nullptr },	// HQ_OPEN
		{ 5, 0.74f, 3.8f, 14, nullptr },	// AIRFIELD
		{ 5, 0.77f, 4.0f, 14, nullptr },	// TURN
		{ 7, 0.86f, 4.4f, 16, nullptr },	// SUPERWEAPON
		{ 3, 0.74f, 3.6f, 10, nullptr },	// HELD
		{ 2, 0.69f, 3.2f, 10, nullptr },	// POSITION
	};

	const Int FPS = LOGICFRAMES_PER_SECOND;
	/// a trench after the first one: the emblem of the first, its own title (12 and 13 are the band)
	Int emblemOf( What what ) { return what == POSITION ? (Int)FIRST_POSITION : (Int)what; }
	Int titleOf( What what ) { return what == POSITION ? 14 : (Int)what; }

	enum
	{
		LOOK_EVERY = 15,				// frames between two looks at the forts
		SIDES = 2, LANES = 3, TRENCHES = 3, FORTS = 5,	// forts of a lane: three trenches, then the two halves of the checkpoint
		QUEUE = 5, BREAK_FRAMES = 45,	// the quiet between two announcements
		MACHINE_COST = 300,				// cheaper things are no machines worth counting
		SETTLE_FRAMES = 45,				// wait a moment: one strike may bring the next level at once
		TURN_BEHIND = 3,				// points a side must have been behind
	};
	const Int CHAIN_FRAMES = 20 * FPS;		// the next machine must fall in this time
	const Int HELD_FRAMES = 25 * FPS, HELD_GAP = 240 * FPS;
	const Int LATE_FRAMES = 20 * FPS;		// the first look later than this: a saved game was loaded
	const Real HELD_BELOW = 0.40f;

	struct Level { Int machines, gap; };	// gap: seconds since the last such announcement of anybody
	const Level LEVELS[] = { { 3, 60 }, { 8, 30 }, { 15, 0 } };

	struct Item
	{
		What what;
		Int side;				///< whose success: 1 West, 2 East
		UnsignedInt frame;		///< when it happened
		UnicodeString words;	///< for the side that did it and for those who only watch
		UnicodeString loss;		///< the same for the side that suffers it: what we have lost
	};
	Item s_queue[QUEUE];
	Int s_queued = 0;
	Item s_now;
	Bool s_showing = FALSE;
	UnsignedInt s_start = 0, s_quietUntil = 0;

	struct Chain { Int count, level; UnsignedInt last, tellAt; };	// level: the highest one told or about to be told
	Chain s_chains[MAX_PLAYER_COUNT];
	UnsignedInt s_levelTold[ARRAY_SIZE(LEVELS)];
	Bool s_levelEver[ARRAY_SIZE(LEVELS)];

	struct Fort { Bool gone, shaken; Real low; UnsignedInt lowAt; };
	Fort s_forts[SIDES][LANES][FORTS];
	Bool s_primed = FALSE, s_contact = FALSE, s_firstPosition = FALSE, s_hqOpen[SIDES], s_fieldWait = FALSE, s_heldEver = FALSE;
	Int s_behind[SIDES];
	Int s_fieldKiller = -1;
	UnsignedInt s_heldAt = 0, s_lastFrame = 0;

	// drawing between two frames of the game
	UnsignedInt s_drawnFrame = 0, s_drawnTime = 0;
	DisplayString *s_words = nullptr;
	Bool s_warm = FALSE;

	const WideChar *who( Int side ) { return side == 0 ? UA_T(L"\u0417\u0430\u0445\u0456\u0434", L"West") : UA_T(L"\u0421\u0445\u0456\u0434", L"East"); }
	const WideChar *whose( Int side ) { return side == 0 ? UA_T(L"\u0417\u0430\u0445\u043e\u0434\u0443", L"the West") : UA_T(L"\u0421\u0445\u043e\u0434\u0443", L"the East"); }

	/// the lanes are numbered from each base; the player sees roads from above: 0 upper, 1 middle, 2 lower
	Int roadOf( Int side, Int lane ) { return lane == 0 ? 1 : (side == 0) == (lane == 1) ? 0 : 2; }
	const WideChar *roadName( Int side, Int lane )
	{
		static const WideChar *const names[] = { UA_T(L"\u0432\u0435\u0440\u0445\u043d\u044f \u0434\u043e\u0440\u043e\u0433\u0430", L"upper road"), UA_T(L"\u0446\u0435\u043d\u0442\u0440\u0430\u043b\u044c\u043d\u0430 \u0434\u043e\u0440\u043e\u0433\u0430", L"centre road"), UA_T(L"\u043d\u0438\u0436\u043d\u044f \u0434\u043e\u0440\u043e\u0433\u0430", L"lower road") };
		return names[roadOf(side, lane)];
	}

	const Image *picture( const char *name, Int n )
	{
		if (!TheMappedImageCollection)
			return nullptr;
		AsciiString full;
		full.format("%s%d", name, n);
		return TheMappedImageCollection->findImageByName(full);
	}

	Bool onOurMap()
	{
		return UAHud_on() && TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() && TheScriptEngine && ThePlayerList
			&& TheScriptEngine->getCounter("RzA6Clock") != nullptr;
	}

	Int counter( const char *name )
	{
		const TCounter *c = TheScriptEngine->getCounter(name);
		return c ? c->value : 0;
	}

	void tell( What what, Int side, const UnicodeString& words, const UnicodeString& loss )
	{
		if (s_queued == QUEUE)
		{
			// full: the least important one goes, the oldest of equals
			Int worst = 0;
			for (Int i = 1; i < s_queued; ++i)
				if (KINDS[s_queue[i].what].priority < KINDS[s_queue[worst].what].priority)
					worst = i;
			if (KINDS[s_queue[worst].what].priority > KINDS[what].priority)
				return;
			for (Int i = worst; i + 1 < s_queued; ++i)
				s_queue[i] = s_queue[i + 1];
			--s_queued;
		}
		Item& it = s_queue[s_queued++];
		it.what = what;
		it.side = side;
		it.frame = TheGameLogic->getFrame();
		it.words = words;
		it.loss = loss;
	}

	UnicodeString nameOf( Int player )
	{
		Player *p = player >= 0 && player < ThePlayerList->getPlayerCount() ? ThePlayerList->getNthPlayer(player) : nullptr;
		return p ? p->getPlayerDisplayName() : UnicodeString::TheEmptyString;
	}

	void clearMatch()
	{
		s_queued = 0;
		s_showing = FALSE;
		s_start = s_quietUntil = 0;
		for (Chain& c : s_chains)
			c = Chain();
		for (size_t i = 0; i < ARRAY_SIZE(LEVELS); ++i)
		{
			s_levelTold[i] = 0;
			s_levelEver[i] = FALSE;
		}
		for (auto& side : s_forts)
			for (auto& lane : side)
				for (Fort& f : lane)
					f = Fort();
		s_primed = s_contact = s_firstPosition = s_fieldWait = s_heldEver = FALSE;
		s_hqOpen[0] = s_hqOpen[1] = FALSE;
		s_behind[0] = s_behind[1] = 0;
		s_fieldKiller = -1;
		s_heldAt = s_lastFrame = 0;
	}

	Object *fortObject( Int side, Int lane, Int fort )
	{
		AsciiString name;
		name.format("Rz%c%c%d%d", side == 0 ? 'W' : 'E', fort < TRENCHES ? 'L' : 'G', lane, fort < TRENCHES ? fort : fort - TRENCHES);
		return TheScriptEngine->getUnitNamed(name);
	}

	/// the forts, the headquarters, the points; silent = only remember how things are
	void look( UnsignedInt now, Bool silent )
	{
		UnicodeString t, l;
		for (Int side = 0; side < SIDES; ++side)
		{
			const Int foe = 1 - side;
			Int open = 0, openedLane = -1;
			for (Int lane = 0; lane < LANES; ++lane)
			{
				Int trenches = 0, gates = 0;
				Bool trenchFell = FALSE, gateFell = FALSE;
				for (Int i = 0; i < FORTS; ++i)
				{
					Fort& f = s_forts[side][lane][i];
					if (f.gone && i < TRENCHES && UATrench_holds(fortObject(side, lane, i)))
						f = Fort();			// taken back
					if (!f.gone)
					{
						const Object *obj = fortObject(side, lane, i);
						if (!obj || obj->isEffectivelyDead() || (i < TRENCHES && !UATrench_holds(obj)))
						{
							f.gone = TRUE;
							if (UASelfTest_on())
								fprintf(stderr, "[SELFTEST] [FORT] %u:%02u side %d lane %d fort %d gone\n", now / FPS / 60, now / FPS % 60, side + 1, lane, i);
							(i < TRENCHES ? trenchFell : gateFell) = TRUE;
						}
						else if (const BodyModuleInterface *body = obj->getBodyModule())
						{
							const Real part = body->getHealth() / max(1.0f, body->getMaxHealth());
							if (part < HELD_BELOW && (!f.shaken || part < f.low - 0.001f))
							{
								f.shaken = TRUE;
								f.low = part;
								f.lowAt = now;
							}
							else if (f.shaken && now - f.lowAt >= HELD_FRAMES)
							{
								f.shaken = FALSE;
								if (!silent && (!s_heldEver || now - s_heldAt >= HELD_GAP))
								{
									s_heldEver = TRUE;
									s_heldAt = now;
									t.format(i < TRENCHES ? UA_T(L"%ls \u0443\u0442\u0440\u0438\u043c\u0430\u0432 \u043e\u043a\u043e\u043f \u00b7 %ls", L"%ls held a trench \u00b7 %ls") : UA_T(L"%ls \u0443\u0442\u0440\u0438\u043c\u0430\u0432 \u0431\u043b\u043e\u043a\u043f\u043e\u0441\u0442 \u00b7 %ls", L"%ls held a checkpoint \u00b7 %ls"), who(side), roadName(side, lane));
									l.format(i < TRENCHES ? UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u0443\u0442\u0440\u0438\u043c\u0430\u0432 \u043e\u043a\u043e\u043f \u00b7 %ls", L"The enemy held a trench \u00b7 %ls") : UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u0443\u0442\u0440\u0438\u043c\u0430\u0432 \u0431\u043b\u043e\u043a\u043f\u043e\u0441\u0442 \u00b7 %ls", L"The enemy held a checkpoint \u00b7 %ls"), roadName(side, lane));
									tell(HELD, side + 1, t, l);
								}
							}
						}
					}
					if (f.gone)
						++(i < TRENCHES ? trenches : gates);
				}
				if (trenchFell && !silent)
				{
					if (trenches == TRENCHES)
					{
						t.format(UA_T(L"%ls \u0437\u043d\u0438\u0449\u0438\u0432 \u0443\u0441\u0456 \u043e\u043a\u043e\u043f\u0438 \u00b7 %ls", L"%ls destroyed all trenches \u00b7 %ls"), who(foe), roadName(side, lane));
						l.format(UA_T(L"\u041c\u0438 \u0432\u0442\u0440\u0430\u0442\u0438\u043b\u0438 \u0432\u0441\u0456 \u043e\u043a\u043e\u043f\u0438 \u00b7 %ls", L"We lost all trenches \u00b7 %ls"), roadName(side, lane));
						tell(BREAKTHROUGH, foe + 1, t, l);
					}
					else if (!s_firstPosition)
					{
						t.format(UA_T(L"%ls \u0432\u0442\u0440\u0430\u0442\u0438\u0432 \u043e\u043a\u043e\u043f \u00b7 %ls", L"%ls lost a trench \u00b7 %ls"), who(side), roadName(side, lane));
						l.format(UA_T(L"\u041c\u0438 \u0432\u0442\u0440\u0430\u0442\u0438\u043b\u0438 \u043e\u043a\u043e\u043f \u00b7 %ls", L"We lost a trench \u00b7 %ls"), roadName(side, lane));
						tell(FIRST_POSITION, foe + 1, t, l);
					}
					else
					{
						t.format(UA_T(L"\u041e\u043a\u043e\u043f\u0438 %ls: \u0432\u0437\u044f\u0442\u043e %d \u0437 %d \u00b7 %ls", L"Trenches of %ls: %d of %d taken \u00b7 %ls"), whose(side), trenches, (Int)TRENCHES, roadName(side, lane));
						l.format(UA_T(L"\u0412\u0442\u0440\u0430\u0447\u0435\u043d\u043e \u043e\u043a\u043e\u043f\u0438: %d \u0437 %d \u00b7 %ls", L"Trenches lost: %d of %d \u00b7 %ls"), trenches, (Int)TRENCHES, roadName(side, lane));
						tell(POSITION, foe + 1, t, l);
					}
				}
				if (trenchFell)
					s_firstPosition = TRUE;
				if (gates == FORTS - TRENCHES)
				{
					++open;
					if (gateFell)
						openedLane = lane;
				}
			}
			// an open gate: the headquarters is no longer safe, the same rule as in UAGate.cpp
			if (open >= 1 && now >= UAGATE_HQ_SAFE && !s_hqOpen[side])
			{
				s_hqOpen[side] = TRUE;
				if (!silent)
				{
					t.format(UA_T(L"\u0428\u0442\u0430\u0431 %ls \u0442\u0435\u043f\u0435\u0440 \u043c\u043e\u0436\u043d\u0430 \u0437\u043d\u0438\u0449\u0438\u0442\u0438", L"The HQ of %ls can now be destroyed"), whose(side));
					l.format(UA_T(L"\u041d\u0430\u0448 \u0448\u0442\u0430\u0431 \u0442\u0435\u043f\u0435\u0440 \u043c\u043e\u0436\u043d\u0430 \u0437\u043d\u0438\u0449\u0438\u0442\u0438", L"Our HQ can now be destroyed"));
					tell(HQ_OPEN, foe + 1, t, l);
				}
			}
			else if (openedLane >= 0 && !silent)
			{
				t.format(UA_T(L"\u0412\u0445\u0456\u0434 \u043d\u0430 \u0431\u0430\u0437\u0443 %ls \u0432\u0456\u0434\u043a\u0440\u0438\u0442\u043e \u00b7 %ls", L"The way into the base of %ls is open \u00b7 %ls"), whose(side), roadName(side, openedLane));
				l.format(UA_T(L"\u0412\u0445\u0456\u0434 \u043d\u0430 \u043d\u0430\u0448\u0443 \u0431\u0430\u0437\u0443 \u0432\u0456\u0434\u043a\u0440\u0438\u0442\u043e \u00b7 %ls", L"The way into our base is open \u00b7 %ls"), roadName(side, openedLane));
				tell(CHECKPOINT, foe + 1, t, l);
			}
		}

		// a side that was well behind has taken the lead
		const Int points[SIDES] = { counter("RzA4ScoreW"), counter("RzA3ScoreE") };
		for (Int side = 0; side < SIDES; ++side)
		{
			const Int lead = points[side] - points[1 - side];
			s_behind[side] = max(s_behind[side], -lead);
			if (lead <= 0)
				continue;
			if (s_behind[side] >= TURN_BEHIND && !silent)
			{
				t.format(UA_T(L"%ls \u0432\u0438\u0439\u0448\u043e\u0432 \u0443\u043f\u0435\u0440\u0435\u0434 \u00b7 %d : %d", L"%ls takes the lead \u00b7 %d : %d"), who(side), points[side], points[1 - side]);
				l.format(UA_T(L"\u041c\u0438 \u0432\u0442\u0440\u0430\u0442\u0438\u043b\u0438 \u043f\u0435\u0440\u0435\u0432\u0430\u0433\u0443 \u00b7 %d : %d", L"We lost the lead \u00b7 %d : %d"), points[1 - side], points[side]);
				tell(TURN, side + 1, t, l);
			}
			s_behind[side] = 0;
		}

		// the guard of the airfield is gone
		const Bool wait = TheScriptEngine->uaGetFlag("RzAfWait");
		if (wait && !s_fieldWait && !silent)
		{
			const UnicodeString name = nameOf(s_fieldKiller);
			const Int side = s_fieldKiller >= 0 ? UAHud_side(ThePlayerList->getNthPlayer(s_fieldKiller)) : 0;
			if (side != 0 && !name.isEmpty())
				t.format(UA_T(L"%ls \u00b7 \u043f\u0440\u0438\u0437\u0438 \u0447\u0435\u043a\u0430\u044e\u0442\u044c \u043d\u0430 \u043e\u0441\u0442\u0440\u043e\u0432\u0456", L"%ls \u00b7 prizes are waiting on the island"), name.str());
			else
				t.set(UA_T(L"\u041f\u0440\u0438\u0437\u0438 \u0447\u0435\u043a\u0430\u044e\u0442\u044c \u043d\u0430 \u043e\u0441\u0442\u0440\u043e\u0432\u0456", L"Prizes are waiting on the island"));
			l.format(UA_T(L"\u041e\u0445\u043e\u0440\u043e\u043d\u0443 \u0437\u043d\u0438\u0449\u0438\u0432 \u0432\u043e\u0440\u043e\u0433 \u00b7 %ls", L"The enemy destroyed the guard \u00b7 %ls"), name.str());
			tell(AIRFIELD, side, t, l);
		}
		s_fieldWait = wait;
	}

	/// machines that fell one soon after another to the same player
	void tellChains( UnsignedInt now )
	{
		for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
		{
			Chain& c = s_chains[i];
			if (c.tellAt == 0 || now < c.tellAt)
				continue;
			c.tellAt = 0;
			const Int n = c.level - 1;
			if (s_levelEver[n] && now - s_levelTold[n] < (UnsignedInt)(LEVELS[n].gap * FPS))
				continue;
			s_levelEver[n] = TRUE;
			s_levelTold[n] = now;
			if (n >= 1 && i == ThePlayerList->getLocalPlayer()->getPlayerIndex())
				UAMusic_streak();
			UnicodeString t;
			t.format(UA_T(L"%ls \u00b7 \u0437\u043d\u0438\u0449\u0435\u043d\u043e \u043c\u0430\u0448\u0438\u043d: %d", L"%ls \u00b7 vehicles destroyed: %d"), nameOf(i).str(), c.count);
			UnicodeString l;
			l.format(UA_T(L"\u041c\u0438 \u0432\u0442\u0440\u0430\u0442\u0438\u043b\u0438 \u043c\u0430\u0448\u0438\u043d: %d \u00b7 %ls", L"Vehicles lost: %d \u00b7 %ls"), c.count, nameOf(i).str());
			tell((What)(PLATOON + n), UAHud_side(ThePlayerList->getNthPlayer(i)), t, l);
		}
	}

	void nextOne( UnsignedInt now )
	{
		if (s_showing && now >= s_start + (UnsignedInt)(KINDS[s_now.what].seconds * FPS))
		{
			s_showing = FALSE;
			s_quietUntil = now + BREAK_FRAMES;
		}
		if (s_showing || now < s_quietUntil)
			return;
		Int best = -1, kept = 0;
		for (Int i = 0; i < s_queued; ++i)
		{
			if (now - s_queue[i].frame > (UnsignedInt)(KINDS[s_queue[i].what].waits * FPS))
				continue;
			if (kept != i)
				s_queue[kept] = s_queue[i];
			if (best < 0 || KINDS[s_queue[kept].what].priority > KINDS[s_queue[best].what].priority)
				best = kept;
			++kept;
		}
		s_queued = kept;
		if (best < 0)
			return;
		s_now = s_queue[best];
		for (Int i = best; i + 1 < s_queued; ++i)
			s_queue[i] = s_queue[i + 1];
		--s_queued;
		s_showing = TRUE;
		s_start = now;
		if (UASelfTest_on())
			fprintf(stderr, "[SELFTEST] [ANNOUNCE] %u:%02u id %d side %d waited %.1f\n", now / FPS / 60, now / FPS % 60, (Int)s_now.what, s_now.side, (Real)(now - s_now.frame) / FPS);
		if (KINDS[s_now.what].speech)
			UAFeed_voice(KINDS[s_now.what].speech);
	}

	Real clamp01( Real v ) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }
	Real part( Real t, Real from, Real to ) { return clamp01((t - from) / (to - from)); }
	Real easeOut( Real v ) { const Real u = 1.0f - v; return 1.0f - u * u * u; }

	Color tint( Int side, Real alpha, Bool light )
	{
		const Int a = (Int)(255.0f * clamp01(alpha));
		if (side == 1) return light ? GameMakeColor(150, 190, 255, a) : GameMakeColor(74, 128, 220, a);
		if (side == 2) return light ? GameMakeColor(255, 164, 138, a) : GameMakeColor(214, 78, 52, a);
		return light ? GameMakeColor(255, 224, 150, a) : GameMakeColor(242, 181, 58, a);
	}

	/// for added light the brightness is in the colour itself
	Color dimmed( Color c, Real v )
	{
		UnsignedByte r, g, b, a;
		GameGetColorComponents(c, &r, &g, &b, &a);
		v = clamp01(v);
		return GameMakeColor((Int)(r * v), (Int)(g * v), (Int)(b * v), 255);
	}

	/// a picture by its middle and half size
	void put( const Image *image, Real x, Real y, Real halfW, Real halfH, Color c, Bool add )
	{
		if (image && halfW >= 0.5f && halfH >= 0.5f)
			TheDisplay->drawImage(image, (Int)floorf(x - halfW + 0.5f), (Int)floorf(y - halfH + 0.5f), (Int)floorf(x + halfW + 0.5f), (Int)floorf(y + halfH + 0.5f), c,
				add ? Display::DRAW_IMAGE_ADDITIVE : Display::DRAW_IMAGE_ALPHA);
	}
}

Bool UAAnnounce_showing() { return s_showing; }

void UAAnnounce_reset()
{
	clearMatch();
	s_warm = FALSE;
	if (s_words)
		TheDisplayStringManager->freeDisplayString(s_words);
	s_words = nullptr;
}

void UAAnnounce_killed( const Object *killer, const Object *victim )
{
	if (!killer || !victim || !onOurMap())
		return;
	Player *by = killer->getControllingPlayer(), *of = victim->getControllingPlayer();
	const Int side = by ? UAHud_side(by) : 0;
	if (side == 0 || !of || by == of)
		return;
	const Int index = by->getPlayerIndex();
	if (index < 0 || index >= MAX_PLAYER_COUNT)
		return;
	if (victim->getTeam() && strcmp(victim->getTeam()->getName().str(), "teamCAF") == 0)
	{
		s_fieldKiller = index;
		return;
	}
	const Int his = UAHud_side(of);
	if (his == 0 || his == side || victim->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	UnicodeString t, l;
	if (victim->isKindOf(KINDOF_FS_SUPERWEAPON))
	{
		t.format(L"%ls \u00b7 %ls", by->getPlayerDisplayName().str(), victim->getTemplate()->getDisplayName().str());
		l.format(UA_T(L"\u041c\u0438 \u0432\u0442\u0440\u0430\u0442\u0438\u043b\u0438: %ls \u00b7 %ls", L"We lost: %ls \u00b7 %ls"), victim->getTemplate()->getDisplayName().str(), by->getPlayerDisplayName().str());
		tell(SUPERWEAPON, side, t, l);
		return;
	}
	// machines of people and bots only: the waves and the forts have their own losses
	if (!victim->isKindOf(KINDOF_VEHICLE) && !victim->isKindOf(KINDOF_AIRCRAFT))
		return;
	if (victim->isKindOf(KINDOF_DRONE) || victim->isKindOf(KINDOF_PROJECTILE) || victim->isKindOf(KINDOF_SMALL_MISSILE)
		|| victim->isKindOf(KINDOF_UNATTACKABLE) || victim->getTemplate()->friend_getBuildCost() < MACHINE_COST)
		return;
	if (!s_contact)
	{
		s_contact = TRUE;
		t.format(UA_T(L"\u041f\u0435\u0440\u0448\u0443 \u0432\u043e\u0440\u043e\u0436\u0443 \u043c\u0430\u0448\u0438\u043d\u0443 \u0437\u043d\u0438\u0449\u0435\u043d\u043e \u00b7 %ls", L"First enemy vehicle destroyed \u00b7 %ls"), by->getPlayerDisplayName().str());
		l.format(UA_T(L"\u041c\u0438 \u0432\u0442\u0440\u0430\u0442\u0438\u043b\u0438 \u043f\u0435\u0440\u0448\u0443 \u043c\u0430\u0448\u0438\u043d\u0443 \u00b7 %ls", L"We lost our first vehicle \u00b7 %ls"), by->getPlayerDisplayName().str());
		tell(CONTACT, side, t, l);
	}
	Chain& c = s_chains[index];
	if (c.count == 0 || now - c.last > CHAIN_FRAMES)
	{
		c.count = 0;
		c.level = 0;
		c.tellAt = 0;
	}
	++c.count;
	c.last = now;
	if (UASelfTest_on())
		fprintf(stderr, "[SELFTEST] [MACHINE] %u:%02u player %d chain %d\n", now / FPS / 60, now / FPS % 60, index, c.count);
	while (c.level < (Int)ARRAY_SIZE(LEVELS) && c.count >= LEVELS[c.level].machines)
	{
		++c.level;
		c.tellAt = now + SETTLE_FRAMES;
	}
}

void UAAnnounce_logicUpdate()
{
	if (!TheGameLogic)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < s_lastFrame)
		clearMatch();
	s_lastFrame = now;
	if (!s_showing && s_queued == 0 && now % LOOK_EVERY != 0)
	{
		Bool due = FALSE;
		for (const Chain& c : s_chains)
			due = due || c.tellAt != 0;
		if (!due)
			return;
	}
	if (!onOurMap())
		return;
	// the last word of the match belongs to the winner
	if (UAFeed_isFinale())
	{
		s_queued = 0;
		s_showing = FALSE;
		return;
	}
	if (now % LOOK_EVERY == 0 && now >= 2 * FPS)
	{
		if (!s_primed && now >= LATE_FRAMES)
			s_contact = s_firstPosition = TRUE;	// a saved game: the first ones are long over
		look(now, !s_primed);
		s_primed = TRUE;
	}
	tellChains(now);
	nextOne(now);
}

void UAAnnounce_test( Int what )
{
	const Bool loss = what >= WHATS;	// from 13 on: the same as news of a loss
	what %= WHATS;
	if (what < 0 || !onOurMap())
		return;
	s_queued = 0;
	s_showing = FALSE;
	s_quietUntil = 0;
	const Int mine = max(1, UAHud_side(ThePlayerList->getLocalPlayer())), side = loss ? 3 - mine : mine;
	UnicodeString t;
	t.format(L"%ls \u00b7 %ls", who(side - 1), roadName(0, what % LANES));
	tell((What)what, side, t, t);
}

void UAAnnounce_draw()
{
	// the first drawing of a picture reads its file: do that at the start, not in the middle of a battle
	if (!s_warm && TheDisplay && onOurMap())
	{
		s_warm = TRUE;
		for (const char *name : { "UA_AnnE", "UA_AnnT", "UA_AnnLE", "UA_AnnLT" })
			if (const Image *image = picture(name, 0))
				TheDisplay->drawImage(image, 0, 0, 1, 1, GameMakeColor(255, 255, 255, 0));
	}
	if (!s_showing || !TheDisplay || !onOurMap() || UAFeed_isFinale())
		return;
	// the other side did it: bad news for the player at this screen. Only the look depends on who watches
	const Int mine = UAHud_side(ThePlayerList->getLocalPlayer());
	const Bool bad = mine != 0 && s_now.side != 0 && s_now.side != mine;
	const Int light = bad ? 2 : s_now.side;		// bad news are always red
	const Image *emblem = picture(bad ? "UA_AnnLE" : "UA_AnnE", emblemOf(s_now.what)), *title = picture(bad ? "UA_AnnLT" : "UA_AnnT", titleOf(s_now.what));
	if (!emblem || !title)
		return;
	const Image *halo = picture("UA_AnnE", 12), *rays = picture("UA_AnnE", 13), *streak = picture("UA_AnnE", 14), *spark = picture("UA_AnnE", 15);
	const Image *band = picture("UA_AnnT", 12), *edge = picture("UA_AnnT", 13);

	// the game has 30 frames a second, the screen more: go on smoothly between two of them, stand still in a pause
	const UnsignedInt now = TheGameLogic->getFrame(), clock = timeGetTime();
	if (now != s_drawnFrame)
	{
		s_drawnFrame = now;
		s_drawnTime = clock;
	}
	const Real t = ((Real)(now - s_start) + min(1.0f, (clock - s_drawnTime) * FPS / 1000.0f)) / FPS;
	const Kind& kind = KINDS[s_now.what];
	const Real leave = part(t, kind.seconds - 0.40f, kind.seconds), seen = 1.0f - leave;
	if (seen <= 0.0f)
		return;

	const Real HIT = 0.20f;				// the emblem lands
	const Real calm = part(t, 1.5f, 1.9f);	// having been seen it draws back, away from the fight
	const Real k = UAHud_scale() * kind.scale * (1.0f - 0.12f * calm * calm * (3.0f - 2.0f * calm)), cx = TheDisplay->getWidth() * 0.5f;
	const Real after = max(0.0f, t - HIT), shake = after > 0.0f && after < 0.30f ? (bad ? 9.0f : 5.0f) * (1.0f - after / 0.30f) * sinf(after * 75.0f) : 0.0f;
	const Real top = UAHud_topEnd() - 14.0f * UAHud_scale() - 14.0f * k * leave * leave + shake * k;
	const Real burst = after > 0.0f ? expf(-after * 5.0f) : 0.0f;
	const Real emblemY = top + 72.0f * k, bandY = top + 173.0f * k, titleY = top + 157.0f * k, wordsY = top + 208.0f * k;

	// band
	const Real open = easeOut(part(t, 0.0f, 0.24f)) * (1.0f - leave * leave), bandW = 450.0f * k * open, bandH = 57.0f * k;
	put(band, cx, bandY, bandW, bandH, GameMakeColor(255, 255, 255, (Int)(215 * seen)), FALSE);
	put(edge, cx, bandY - bandH, bandW, 32.0f * k, tint(light, seen, TRUE), FALSE);
	put(edge, cx, bandY + bandH, bandW, 32.0f * k, tint(light, seen, TRUE), FALSE);

	// light of the side behind the emblem
	const Real glow = (0.55f + 0.10f * sinf(t * 3.0f)) * part(t, 0.10f, 0.30f) * seen * (bad ? 0.6f : 1.0f);
	put(halo, cx, emblemY, 330.0f * k, 130.0f * k, dimmed(tint(light, 1.0f, FALSE), glow + burst * 0.6f), TRUE);
	const Real grow = 0.7f + 0.5f * easeOut(part(after, 0.0f, 0.8f)) + 0.03f * t;
	if (!bad)
		put(rays, cx, emblemY, 400.0f * k * grow, 170.0f * k * grow, dimmed(tint(light, 1.0f, TRUE), (0.16f + 0.75f * burst) * (after > 0.0f ? seen : 0.0f)), TRUE);

	// emblem: falls onto the screen
	const Real fall = part(t, 0.02f, HIT), big = 1.0f + 1.1f * (1.0f - fall * fall);
	put(emblem, cx, emblemY, 172.0f * k * big, 86.0f * k * big, GameMakeColor(255, 255, 255, (Int)(255 * fall * seen)), FALSE);
	if (after > 0.0f && burst > 0.03f)
		put(emblem, cx, emblemY, 172.0f * k, 86.0f * k, dimmed(GameMakeColor(255, 236, 190, 255), burst), TRUE);

	// title
	const Real come = part(t, 0.12f, 0.32f), wide = 1.0f + 0.55f * (1.0f - come) * (1.0f - come) + 0.006f * t;
	const Real tw = 370.0f * k * wide, th = 46.25f * k * wide;
	put(title, cx, titleY, tw, th, GameMakeColor(255, 255, 255, (Int)(255 * come * seen)), FALSE);
	const Real flash = t > 0.30f ? expf(-(t - 0.30f) * 6.0f) : 0.0f;
	if (flash > 0.03f)
		put(title, cx, titleY, tw, th, dimmed(GameMakeColor(255, 232, 180, 255), flash), TRUE);
	// a gleam that runs over the letters
	const Real run = part(t, 0.75f, 1.45f);
	if (run > 0.0f && run < 1.0f)
	{
		for (Int i = 0; i < 3; ++i)
		{
			const Real x = cx - tw + 2.0f * tw * run, half = (34.0f - 11.0f * i) * k;
			IRegion2D clip;
			clip.lo.x = (Int)(x - half); clip.hi.x = (Int)(x + half);
			clip.lo.y = (Int)(titleY - th); clip.hi.y = (Int)(titleY + th);
			TheDisplay->setClipRegion(&clip);
			put(title, cx, titleY, tw, th, GameMakeColor(74, 70, 58, 255), TRUE);
		}
		TheDisplay->enableClipping(FALSE);
	}

	// a line of light opens with the band
	const Real line = part(t, 0.0f, 0.12f) * (1.0f - part(t, 0.25f, 0.75f));
	put(streak, cx, bandY - bandH, 480.0f * k * (0.3f + 0.7f * open), 110.0f * k, dimmed(tint(light, 1.0f, TRUE), line), TRUE);

	// sparks: their ways come from their number, no random numbers of the game
	if (after > 0.0f && after < 1.1f)
	{
		const Int sparks = kind.priority >= 6 ? 22 : 12;
		for (Int i = 0; i < sparks; ++i)
		{
			const Real a = i * 2.399963f, speed = 130.0f + 37.0f * (Real)((i * 7) % 11), life = 0.5f + 0.055f * (Real)((i * 5) % 11);
			const Real old = after / life;
			if (old >= 1.0f)
				continue;
			const Real far_ = speed * after * (1.0f - 0.35f * old);
			const Real x = cx + cosf(a) * (60.0f + far_ * 1.5f) * k, y = emblemY + ((bad ? fabsf(sinf(a)) : sinf(a)) * (30.0f + far_ * 0.6f) + 160.0f * after * after) * k;
			const Real size = (4.0f + (Real)(i % 3) * 1.6f) * k * (1.0f - 0.5f * old);
			put(spark, x, y, size * 2.0f, size, dimmed(bad ? GameMakeColor(255, 96, 44, 255) : GameMakeColor(255, 190, 90, 255), (1.0f - old) * seen), TRUE);
		}
	}

	// who and where
	const UnicodeString& words = bad ? s_now.loss : s_now.words;
	if (!s_words)
		s_words = TheDisplayStringManager->newDisplayString();
	const Int points = max(9, (Int)(17.5f * UAHud_scale() * 0.75f + 0.5f));	// does not shrink with the rest: small letters must stay readable
	GameFont *font = TheFontLibrary->getFont(AsciiString("UAInterBold"), points, FALSE);
	if (!font)
		font = TheFontLibrary->getFont(AsciiString("Arial"), points, TRUE);
	if (font && s_words->getFont() != font)
		s_words->setFont(font);
	if (s_words->getText().compare(words) != 0)
		s_words->setText(words);
	Int w = 0, h = 0;
	s_words->getSize(&w, &h);
	const Real shown = part(t, 0.30f, 0.42f) * seen;
	const Int ink = (Int)(255 * shown);	// nearly white, only a breath of the colour of the side: read at a glance
	const Color inkColour = light == 1 ? GameMakeColor(224, 236, 255, ink) : light == 2 ? GameMakeColor(255, 228, 218, ink) : GameMakeColor(255, 244, 216, ink);
	if (shown > 0.0f)
		s_words->draw((Int)(cx - w * 0.5f), (Int)(wordsY - h * 0.5f), inkColour, GameMakeColor(0, 0, 0, ink));
}
