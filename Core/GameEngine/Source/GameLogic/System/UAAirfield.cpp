// UA build, Rubizh map: the boss helicopter of the airfield.
// Whoever shoots at the airfield, from any distance, is its target; then players' units that come close. It goes forward to
// them, turns back when it is badly hit or the target is too far away, and heals at its pad. See UAAirfield.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Radar.h"
#include "Common/RandomValue.h"
#include "Common/ThingTemplate.h"
#include "GameClient/UAHud.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/AI.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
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

void UAAirfield_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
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
