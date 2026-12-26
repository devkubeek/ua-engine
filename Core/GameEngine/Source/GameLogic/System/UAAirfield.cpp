// UA build, Rubizh map: the boss helicopter of the airfield.
// Whoever shoots at the airfield, from any distance, is its target; then players' units that come close. It goes forward to
// them, turns back when it is badly hit or the target is too far away, and heals at its pad. See UAAirfield.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <vector>

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Radar.h"
#include "Common/RandomValue.h"
#include "Common/ScoreKeeper.h"
#include "Common/ThingTemplate.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/AI.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UAAirfield.h"
#include "GameLogic/Weapon.h"

namespace
{
	const UnsignedInt LOOK = 15, ANGRY = 5 * LOGICFRAMES_PER_SECOND, CALM = 2 * LOGICFRAMES_PER_SECOND;
	enum Mode { AT_HOME, HUNTING, GOING_HOME };
	const Real NEAR_BY = 520.0f, TOO_FAR = 950.0f, PAD = 60.0f, HEAL_AT = 150.0f, HEAL = 0.03f, TIRED = 0.35f, FRESH = 0.9f;

	ObjectID s_heli = INVALID_ID, s_foe = INVALID_ID;
	UnsignedInt s_foeUntil = 0;
	Mode s_mode = AT_HOME;
	Bool s_tired = FALSE;

	Real gap( const Coord3D *a, const Coord3D *b )
	{
		const Real x = a->x - b->x, y = a->y - b->y;
		return sqrtf(x * x + y * y);
	}

	Bool canHunt( const Object *obj, const Coord3D *middle, Real most )
	{
		return obj && !obj->isEffectivelyDead() && !obj->isDestroyed() && obj->getControllingPlayer() && UAHud_side(obj->getControllingPlayer()) != 0
			&& !obj->testStatus(OBJECT_STATUS_STEALTHED) && gap(obj->getPosition(), middle) < most;
	}
}

//-------------------------------------------------------------------------------------------------
// Supply crates: the map puts a pair of them, one on each half. They come down at a random open spot, the same for both
// halves (the map is symmetric), and disappear when nobody takes them in a minute.
//-------------------------------------------------------------------------------------------------
namespace
{
	struct Drop { ObjectID id; UnsignedInt until; Real x, y; PlayerMaskType eyes; };
	const Real DROP_SIGHT = 230.0f;			///< everybody sees the place while the crate lies there
	std::vector<Drop> s_drops;

	void drops( UnsignedInt frame )
	{
		const UnsignedInt DROP_LOOK = 5, DROP_LIFE = 60 * LOGICFRAMES_PER_SECOND;
		static Int s_lastSpot = -1;
		if (frame < 5)
		{
			s_drops.clear();
			s_lastSpot = -1;
			return;
		}
		if (frame % DROP_LOOK != 0)
			return;
		Int spot = -1;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!obj->isKindOf(KINDOF_CRATE) || strncmp(obj->getTemplate()->getName().str(), "UA_Drop", 7) != 0)
				continue;
			Bool known = FALSE;
			for (const Drop& d : s_drops)
				known = known || d.id == obj->getID();
			if (known)
				continue;
			if (spot < 0)
			{
				Int count = 0;
				AsciiString name;
				for (name.format("DropW%d", count); TheTerrainLogic->getWaypointByName(name); name.format("DropW%d", count))
					++count;
				if (count == 0)
					return;
				spot = GameLogicRandomValue(0, count - 1);
				if (spot == s_lastSpot)
					spot = (spot + 1) % count;
				s_lastSpot = spot;
			}
			AsciiString name;
			name.format("Drop%c%d", obj->getPosition()->x < 2300.0f ? 'W' : 'E', spot);
			if (const Waypoint *w = TheTerrainLogic->getWaypointByName(name))
			{
				Coord3D at = *w->getLocation();
				at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
				obj->setPosition(&at);
				if (TheRadar)
					TheRadar->createEvent(&at, RADAR_EVENT_INFORMATION, 8.0f);
			}
			Drop d;
			d.id = obj->getID();
			d.until = frame + DROP_LIFE;
			d.x = obj->getPosition()->x;
			d.y = obj->getPosition()->y;
			d.eyes = PLAYERMASK_NONE;
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
				if (UAHud_side(ThePlayerList->getNthPlayer(i)) != 0)
					d.eyes |= ThePlayerList->getNthPlayer(i)->getPlayerMask();
			ThePartitionManager->doShroudReveal(d.x, d.y, DROP_SIGHT, d.eyes);
			s_drops.push_back(d);
			if (UASelfTest_on())
				fprintf(stderr, "[OTAMAN] %4u s drop %s at %.0f %.0f %.0f\n", frame / LOGICFRAMES_PER_SECOND, obj->getTemplate()->getName().str(), obj->getPosition()->x, obj->getPosition()->y, obj->getPosition()->z);
		}
		for (size_t i = 0; i < s_drops.size();)
		{
			Object *obj = TheGameLogic->findObjectByID(s_drops[i].id);
			if (obj && frame < s_drops[i].until)
			{
				++i;
				continue;
			}
			if (UASelfTest_on())
				fprintf(stderr, "[OTAMAN] %4u s drop %s\n", frame / LOGICFRAMES_PER_SECOND, obj ? "nobody took it" : "taken");
			if (obj)
				TheGameLogic->destroyObject(obj);
			ThePartitionManager->undoShroudReveal(s_drops[i].x, s_drops[i].y, DROP_SIGHT, s_drops[i].eyes);
			s_drops.erase(s_drops.begin() + i);
		}
	}
}

//-------------------------------------------------------------------------------------------------
// The prize of the airfield belongs to the side: the money of the first two guards is shared by its players, the crate of the
// third and later guards opens the gates of the enemy instead, for a while. Both sides hear a minute before that the guard comes
// and that somebody attacks it.
//-------------------------------------------------------------------------------------------------
namespace
{
	const UnsignedInt BREACH = 180 * LOGICFRAMES_PER_SECOND, SOON = 60 * LOGICFRAMES_PER_SECOND, ALARM_AGAIN = 180 * LOGICFRAMES_PER_SECOND;
	const Real BREACH_DAMAGE = 1.5f;			///< what a gate tower of the enemy suffers more while the breach lasts
	const Int FIRST_WAVE = 5;							///< AF_START of the map
	UnsignedInt s_breach[3] = {}, s_alarm = 0, s_last = 0;		///< by side: until this frame its enemy's gates are weak
	Bool s_toldSoon = FALSE;

	void fresh( UnsignedInt frame )
	{
		if (frame < s_last || frame < 3)
		{
			s_breach[1] = s_breach[2] = s_alarm = 0;
			s_toldSoon = FALSE;
		}
		s_last = frame;
	}

	Int counted( const char *name )
	{
		const TCounter *c = TheScriptEngine->getCounter(name);
		return c ? c->value : 0;
	}

	void announce()
	{
		if (TheScriptEngine->getCounter("RubizhWave") == nullptr || TheScriptEngine->uaGetFlag("RzAfLive"))
		{
			s_toldSoon = FALSE;
			return;
		}
		const Bool waits = TheScriptEngine->uaGetFlag("RzAfWait");
		if (!waits && (counted("RzAfRound") > 0 || counted("RubizhWave") != FIRST_WAVE - 1))
			return;
		if (s_toldSoon || (waits && (counted("RzAfTimer") <= 0 || counted("RzAfTimer") > (Int)SOON)))
			return;
		s_toldSoon = TRUE;
		UAFeed_say(UAFEED_NOTE, TRUE, UA_T(L"\u0410\u0435\u0440\u043e\u043f\u043e\u0440\u0442: \u0441\u0435\u043f\u0430\u0440\u0430\u0442\u0438\u0441\u0442\u0438 \u0431\u0443\u0434\u0443\u0442\u044c \u0437\u0430 \u0445\u0432\u0438\u043b\u0438\u043d\u0443", L"The airfield: separatists arrive in a minute"));
	}

	void alarm( UnsignedInt frame, const Object *foe )
	{
		const Int side = foe && foe->getControllingPlayer() ? UAHud_side(foe->getControllingPlayer()) : 0;
		if (side == 0 || frame < s_alarm)
			return;
		s_alarm = frame + ALARM_AGAIN;
		UAFeed_say(UAFEED_NOTE, TRUE, side == 1 ? UA_T(L"\u0417\u0430\u0445\u0456\u0434 \u0448\u0442\u0443\u0440\u043c\u0443\u0454 \u0430\u0435\u0440\u043e\u043f\u043e\u0440\u0442", L"The West attacks the airfield") : UA_T(L"\u0421\u0445\u0456\u0434 \u0448\u0442\u0443\u0440\u043c\u0443\u0454 \u0430\u0435\u0440\u043e\u043f\u043e\u0440\u0442", L"The East attacks the airfield"));
	}
}

/// TRUE = the crate was a prize of the airfield and is paid out
Bool UAAirfield_prize( const Object *crate, Player *who, UnsignedInt money )
{
	const Int side = who ? UAHud_side(who) : 0;
	if (side == 0 || !crate->getTemplate()->getName().startsWith("UA_AfCrateMoney"))
		return FALSE;
	UnicodeString t;
	if (crate->getTemplate()->getName() == "UA_AfCrateMoneyL")
	{
		s_breach[side] = TheGameLogic->getFrame() + BREACH;
		const Bool ours = UAHud_side(ThePlayerList->getLocalPlayer()) == side;
		UAFeed_say(ours ? UAFEED_GOOD : UAFEED_BAD, TRUE, ours ? UA_T(L"\u041f\u0440\u043e\u0440\u0438\u0432! \u0412\u043e\u0440\u043e\u0436\u0456 \u0431\u0440\u0430\u043c\u0438 3 \u0445\u0432\u0438\u043b\u0438\u043d\u0438 \u043e\u0442\u0440\u0438\u043c\u0443\u044e\u0442\u044c \u0431\u0456\u043b\u044c\u0448\u0435 \u0448\u043a\u043e\u0434\u0438", L"Breach! Enemy gates take more damage for 3 minutes") : UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u0443\u0437\u044f\u0432 \u0430\u0435\u0440\u043e\u043f\u043e\u0440\u0442: \u043d\u0430\u0448\u0456 \u0431\u0440\u0430\u043c\u0438 3 \u0445\u0432\u0438\u043b\u0438\u043d\u0438 \u0441\u043b\u0430\u0431\u0448\u0456", L"The enemy took the airfield: our gates are weaker for 3 minutes"));
		return TRUE;
	}
	std::vector<Player *> friends;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (p && UAHud_side(p) == side && p->isPlayerActive())
			friends.push_back(p);
	}
	if (friends.empty())
		return FALSE;
	const UnsignedInt share = money / (UnsignedInt)friends.size();
	for (Player *p : friends)
	{
		p->getMoney()->deposit(share);
		p->getScoreKeeper()->addMoneyEarned(share);
	}
	if (UAHud_side(ThePlayerList->getLocalPlayer()) == side)
	{
		t.format(UA_T(L"\u0410\u0435\u0440\u043e\u043f\u043e\u0440\u0442 \u043d\u0430\u0448: \u043f\u043e +$%u \u043a\u043e\u0436\u043d\u043e\u043c\u0443", L"The airfield is ours: +$%u for each"), share);
		UAFeed_say(UAFEED_MONEY, TRUE, t);
	}
	return TRUE;
}

// A match has to end: from this minute the trenches, gates, posts and headquarters of both sides wear out and suffer more
// from every hit, a little more each minute.
namespace
{
	const UnsignedInt WEAR_FROM = 20;			///< minute, the same as UATRENCH_LAST: one notice for both rules
	const Real WEAR_EACH = 0.3f, WEAR_MOST = 4.0f;	///< more damage for each minute since then, and at most

	Bool wears( const Object *victim )
	{
		const AsciiString& name = victim->getTemplate()->getName();
		return victim->isKindOf(KINDOF_STRUCTURE) && (name.startsWith("UA_RubizhFort") || name.startsWith("UA_RubizhGateFort") || name.startsWith("UA_RubizhPost") || name.startsWith("UA_RubizhHQ"));
	}
}

Real UAAirfield_damage( const Object *victim, Real amount )
{
	const UnsignedInt minute = TheGameLogic->getFrame() / (60 * LOGICFRAMES_PER_SECOND);
	if (amount > 0.0f && minute >= WEAR_FROM && wears(victim))
		amount *= 1.0f + min(WEAR_MOST, WEAR_EACH * (Real)(minute - WEAR_FROM + 1));
	if (amount <= 0.0f || (s_breach[1] == 0 && s_breach[2] == 0) || !victim->getTemplate()->getName().startsWith("UA_RubizhGateFort"))
		return amount;
	const Int side = UAHud_sideOfObject(victim);
	return side != 0 && TheGameLogic->getFrame() < s_breach[3 - side] ? amount * BREACH_DAMAGE : amount;
}

void UAAirfield_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	fresh(frame);
	if (frame == WEAR_FROM * 60 * LOGICFRAMES_PER_SECOND && TheScriptEngine->getCounter("RubizhWave"))
		UAFeed_say(UAFEED_NOTE, TRUE, UA_T(L"\u0414\u0432\u0430\u0434\u0446\u044f\u0442\u0430 \u0445\u0432\u0438\u043b\u0438\u043d\u0430: \u0437\u0440\u0443\u0439\u043d\u043e\u0432\u0430\u043d\u0456 \u043e\u043a\u043e\u043f\u0438 \u0432\u0436\u0435 \u043d\u0435 \u0432\u0456\u0434\u043d\u043e\u0432\u0438\u0442\u0438, \u0430 \u0432\u0441\u0456 \u0443\u043a\u0440\u0456\u043f\u043b\u0435\u043d\u043d\u044f \u0449\u043e\u0445\u0432\u0438\u043b\u0438\u043d\u0438 \u0441\u043b\u0430\u0431\u0448\u0430\u044e\u0442\u044c", L"Minute twenty: ruined trenches stay ruins now, and all defences grow weaker every minute"));
	if (TheTerrainLogic)
		drops(frame);
	if (frame < 5)
	{
		s_heli = s_foe = INVALID_ID;
		s_foeUntil = 0;
		s_mode = AT_HOME;
		s_tired = FALSE;
		return;
	}
	if (frame % LOOK != 0 || !TheTerrainLogic)
		return;
	announce();
	const Waypoint *pad = TheTerrainLogic->getWaypointByName("AfH"), *mid = TheTerrainLogic->getWaypointByName("AfC1");
	if (!pad || !mid)
		return;
	const Coord3D home = *pad->getLocation(), middle = *mid->getLocation();

	Object *heli = nullptr, *guest = nullptr, *foe = nullptr;
	Real guestGap = NEAR_BY;
	UnsignedInt last = 0;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (UAHud_isElite(obj))
		{
			if (obj->isEffectivelyDead())
				continue;
			if (obj->getTemplate()->getName() == "UA_AfHeli")
				heli = obj;
			const BodyModuleInterface *body = obj->getBodyModule();
			const UnsignedInt *when = body ? body->getLastDamageTimestamp() : nullptr;
			const DamageInfo *what = body ? body->getLastDamageInfo() : nullptr;
			if (!when || !what || *when == 0 || *when > frame || *when + LOOK * 2 < frame || *when < last)
				continue;
			Object *who = TheGameLogic->findObjectByID(what->in.m_sourceID);
			if (canHunt(who, &middle, TOO_FAR))
			{
				foe = who;
				last = *when;
			}
		}
		else if (!obj->isKindOf(KINDOF_STRUCTURE) && (obj->isKindOf(KINDOF_VEHICLE) || obj->isKindOf(KINDOF_INFANTRY)) && canHunt(obj, &middle, guestGap))
		{
			guest = obj;
			guestGap = gap(obj->getPosition(), &middle);
		}
	}
	alarm(frame, foe);
	if (!heli || !heli->getAIUpdateInterface() || !heli->getBodyModule())
		return;
	AIUpdateInterface *ai = heli->getAIUpdateInterface();
	if (heli->getID() != s_heli)		// a new one has come
	{
		s_heli = heli->getID();
		s_foe = INVALID_ID;
		s_mode = GOING_HOME;
		s_tired = FALSE;
	}

	const BodyModuleInterface *body = heli->getBodyModule();
	const Real full = body->getMaxHealth(), share = full > 0.0f ? body->getHealth() / full : 1.0f, away = gap(heli->getPosition(), &home);
	const UnsignedInt *hit = body->getLastDamageTimestamp();
	if (share < TIRED)
		s_tired = TRUE;
	else if (share > FRESH)
		s_tired = FALSE;
	if (away < HEAL_AT && share < 1.0f && (s_tired || !hit || *hit + CALM < frame))
		heli->attemptHealing(full * HEAL, heli);

	// the one who shot last stays the target for a while, also between the shots of slow guns
	if (foe)
	{
		s_foe = foe->getID();
		s_foeUntil = frame + ANGRY;
	}
	Object *target = s_foe != INVALID_ID && frame < s_foeUntil ? TheGameLogic->findObjectByID(s_foe) : nullptr;
	if (!canHunt(target, &middle, TOO_FAR))
		target = guest;
	else if (ai->getCurrentVictim() == target)
		s_foeUntil = frame + ANGRY;		// once it has found him, it does not let go
	if (s_tired)
		target = nullptr;

	if (target)
	{
		if (s_mode != HUNTING || ai->getCurrentVictim() != target)
			ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		s_mode = HUNTING;
	}
	else if (s_mode == HUNTING || (s_mode == GOING_HOME && away > PAD && ai->isIdle()))
	{
		ai->aiMoveToPosition(&home, CMD_FROM_AI);
		s_mode = GOING_HOME;
	}
	else if (s_mode == GOING_HOME && away <= PAD)
	{
		ai->aiGuardPosition(&home, GUARDMODE_NORMAL, CMD_FROM_AI);
		s_mode = AT_HOME;
	}
}
