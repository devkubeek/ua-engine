// UA build, Rubizh map: the strong goods of the shop, see UAStrong.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <vector>

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/RandomValue.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/FXList.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/UAField.h"
#include "GameLogic/UAJammer.h"
#include "GameLogic/UAShop.h"
#include "GameLogic/UAStrong.h"

namespace
{
	const UnsignedInt SECOND = LOGICFRAMES_PER_SECOND;
	const UnsignedInt OPENS = 10 * 60 * SECOND;
	const UnsignedInt LIFT = 3 * SECOND, SWARM_LIFE = 30 * SECOND, SWARM_CALM = 5 * SECOND;
	const Int DRONES = 12, DRONES_PER_VICTIM = 3;
	const size_t MOST_LIFTED = 6;
	const Real HURT = 0.7f;														///< machines with less health than this are taken home
	const Real DRONE_SEES = 190.0f, DRONE_HUNTS = 260.0f;
	const char *DRONE = "UA_FpvDrone";

	struct Kind { Int price; UnsignedInt lasts, again; Real radius; const char *glow; };
	const Kind KINDS[UASTRONG_END - UASTRONG_FIRST] =
	{
		{ 1800, LIFT, 150 * SECOND, 100.0f, "UA_StrongLift" },
		{ 1600, 8 * SECOND, 180 * SECOND, 110.0f, "UA_StrongIron" },
		{ 2200, 0, 180 * SECOND, 150.0f, nullptr },
		{ 1800, 12 * SECOND, 180 * SECOND, 180.0f, "UA_StrongNet" },
		{ 1500, 10 * SECOND, 150 * SECOND, 200.0f, "UA_StrongHush" },
	};
	const Kind& kindOf( Int good ) { return KINDS[good - UASTRONG_FIRST]; }

	const struct { const char *army; Int goods[UASTRONG_OWN]; } ARMIES[] =		///< each side has all five
	{
		{ "GLAToxinGeneral", { UASTRONG_SWARM, UASTRONG_HUSH } },								// Ukraine
		{ "America", { UASTRONG_NET, UASTRONG_EVACUATE } },
		{ "AmericaAirForceGeneral", { UASTRONG_IRON, UASTRONG_EVACUATE } },			// NATO
		{ "AmericaSuperWeaponGeneral", { UASTRONG_NET, UASTRONG_HUSH } },				// Israel
		{ "ChinaTankGeneral", { UASTRONG_IRON, UASTRONG_HUSH } },								// Russia
		{ "China", { UASTRONG_SWARM, UASTRONG_NET } },
		{ "ChinaNukeGeneral", { UASTRONG_IRON, UASTRONG_EVACUATE } },						// North Korea
		{ "GLADemolitionGeneral", { UASTRONG_SWARM, UASTRONG_EVACUATE } },			// Iran
	};

	struct Lying { Coord3D at; UnsignedInt until; Int side; };
	struct Held { ObjectID id; UnsignedInt until; };
	struct Drone { ObjectID id, victim; UnsignedInt until; Int side; };

	// nothing of this is saved: it is over in seconds
	Lying s_lying[MAX_PLAYER_COUNT][UASTRONG_END - UASTRONG_FIRST] = {};
	UnsignedInt s_again[MAX_PLAYER_COUNT][UASTRONG_END - UASTRONG_FIRST] = {};
	std::vector<Held> s_iron;													///< troops that cannot die
	std::vector<ObjectID> s_lift[MAX_PLAYER_COUNT];		///< machines on their way home
	std::vector<Drone> s_drones;
	struct { UnsignedInt until; Coord3D at; } s_calm[3] = {};	///< by side: a swarm of this side was jammed here

	Bool alive( const Object *obj )
	{
		return obj && !obj->isEffectivelyDead() && !obj->isDestroyed() && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !obj->testStatus(OBJECT_STATUS_SOLD);
	}

	Bool within( const Coord3D& a, const Coord3D& b, Real radius ) { return sqr(a.x - b.x) + sqr(a.y - b.y) <= radius * radius; }

	Bool isMachine( const Object *obj ) { return obj->isKindOf(KINDOF_VEHICLE) && !obj->isKindOf(KINDOF_AIRCRAFT) && obj->getAIUpdateInterface(); }

	Bool isSmallDrone( const Object *obj )
	{
		return UAJammer_isDrone(obj->getTemplate()) || (obj->isKindOf(KINDOF_DRONE) && obj->isKindOf(KINDOF_AIRCRAFT));
	}

	/// The map names its buildings Rz<W|E><L|G><lane><number>: L = trench, G = gate tower. -1 = another object
	Int laneOf( const Object *obj, Int *side, Bool *gate )
	{
		const char *n = obj->getName().str();
		if (n[0] != 'R' || n[1] != 'z' || (n[2] != 'W' && n[2] != 'E') || (n[3] != 'L' && n[3] != 'G') || n[4] < '0' || n[4] > '9')
			return -1;
		*side = n[2] == 'W' ? 1 : 2;
		*gate = n[3] == 'G';
		return n[4] - '0';
	}

	/// the road that leads past this place
	Int laneAt( const Coord3D& at )
	{
		Real best = 0.0f;
		Int lane = -1, side;
		Bool gate;
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			const Int l = laneOf(obj, &side, &gate);
			const Real away = l < 0 ? 0.0f : sqr(obj->getPosition()->x - at.x) + sqr(obj->getPosition()->y - at.y);
			if (l >= 0 && (lane < 0 || away < best))
			{
				best = away;
				lane = l;
			}
		}
		return lane;
	}

	Object *homeOf( const Player *player )
	{
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->getControllingPlayer() == player && obj->isKindOf(KINDOF_COMMANDCENTER) && alive(obj))
				return obj;
		return nullptr;
	}

	/// the gate of his side on the road to that place, else his base
	Bool startOf( const Player *player, const Coord3D& where, Coord3D *out )
	{
		const Int lane = laneAt(where);
		Int side;
		Bool gate;
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (laneOf(obj, &side, &gate) == lane && gate && side == UAHud_side(player) && !obj->isEffectivelyDead())
			{
				*out = *obj->getPosition();
				return TRUE;
			}
		const Object *home = homeOf(player);
		if (home)
			*out = *home->getPosition();
		return home != nullptr;
	}

	void over( const Object *obj, const WideChar *text, Color color )
	{
		Coord3D at = *obj->getPosition();
		at.z += 22.0f;
		if (TheInGameUI)
			TheInGameUI->addFloatingText(UnicodeString(text), &at, color);
	}

	void spark( const char *fx, const Coord3D& at )
	{
		if (const FXList *list = TheFXListStore->findFXList(fx))
			FXList::doFXPos(list, &at);
	}

	/// The light of a good on the ground: sources in two rings and one in the middle. Only a picture, so cosf is fine.
	void glow( const char *name, const Coord3D& where, Real radius, UnsignedInt lasts )
	{
		const ParticleSystemTemplate *t = name && TheParticleSystemManager ? TheParticleSystemManager->findTemplate(AsciiString(name)) : nullptr;
		const Int OUTER = 14, INNER = 6;
		for (Int i = 0; t && i < OUTER + INNER; ++i)
		{
			ParticleSystem *p = TheParticleSystemManager->createParticleSystem(t);
			if (!p)
				return;
			const Bool out = i < OUTER;
			const Real r = (out ? 0.92f : 0.45f) * radius, a = 2.0f * PI * (out ? (Real)i / OUTER : (i - OUTER + 0.5f) / INNER);
			Coord3D at;
			at.set(where.x + r * cosf(a), where.y + r * sinf(a), 0.0f);
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y) + 3.0f;
			p->setPosition(&at);
			p->setSystemLifetime(lasts);
		}
	}

	void lay( Player *player, Int good, const Coord3D& where )
	{
		const Kind& k = kindOf(good);
		s_lying[player->getPlayerIndex()][good - UASTRONG_FIRST] = Lying{ where, TheGameLogic->getFrame() + k.lasts, UAHud_side(player) };
		glow(k.glow, where, k.radius, k.lasts);
	}

	/// machines of the friends first, then his own; the worst hit first
	UAStrongResult evacuate( Player *player, const Coord3D& where )
	{
		struct Hurt { Bool own; Real health; Object *machine; };
		std::vector<Hurt> hurt;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!isMachine(obj) || !alive(obj) || obj->isContained() || UAHud_side(obj->getControllingPlayer()) != UAHud_side(player) || !within(*obj->getPosition(), where, kindOf(UASTRONG_EVACUATE).radius))
				continue;
			const BodyModuleInterface *body = obj->getBodyModule();
			if (body && body->getHealth() < HURT * body->getMaxHealth() && homeOf(obj->getControllingPlayer()))
				hurt.push_back(Hurt{ obj->getControllingPlayer() == player, body->getHealth() / body->getMaxHealth(), obj });
		}
		if (hurt.empty())
			return UASTRONG_NOBODY;
		std::sort(hurt.begin(), hurt.end(), []( const Hurt& a, const Hurt& b )
			{ return a.own != b.own ? b.own : a.health != b.health ? a.health < b.health : a.machine->getID() < b.machine->getID(); });
		std::vector<ObjectID>& lift = s_lift[player->getPlayerIndex()];
		lift.clear();
		for (size_t i = 0; i < hurt.size() && i < MOST_LIFTED; ++i)
		{
			hurt[i].machine->setDisabledUntil(DISABLED_HELD, TheGameLogic->getFrame() + LIFT);
			lift.push_back(hurt[i].machine->getID());
			over(hurt[i].machine, UA_T(L"\u0415\u0432\u0430\u043a\u0443\u0430\u0446\u0456\u044f", L"Evacuation"), GameMakeColor(140, 214, 104, 255));
		}
		return UASTRONG_DONE;
	}

	/// three seconds later: whoever lived through them stands at home and is whole again
	void bringHome( Int index )
	{
		Int brought = 0;
		for (ObjectID id : s_lift[index])
		{
			Object *obj = TheGameLogic->findObjectByID(id);
			const Object *home = alive(obj) ? homeOf(obj->getControllingPlayer()) : nullptr;
			if (!home)
				continue;
			FindPositionOptions options;
			options.minRadius = home->getGeometryInfo().getBoundingCircleRadius() + 20.0f;
			options.maxRadius = options.minRadius + 200.0f;
			options.ignoreObject = obj;
			Coord3D to;
			if (!ThePartitionManager->findPositionAround(home->getPosition(), &options, &to))
				continue;
			glow("UA_StrongLift", *obj->getPosition(), 14.0f, SECOND / 2);
			AIUpdateInterface *ai = obj->getAIUpdateInterface();
			ai->aiIdle(CMD_FROM_AI);
			TheAI->pathfinder()->removeGoal(obj);
			obj->setPosition(&to);
			TheAI->pathfinder()->updatePos(obj, &to);
			TheAI->pathfinder()->updateGoal(obj, &to, LAYER_GROUND);
			obj->attemptHealing(obj->getBodyModule()->getMaxHealth(), nullptr);
			glow("UA_StrongLift", to, 18.0f, SECOND);
			++brought;
		}
		s_lift[index].clear();
		if (UASelfTest_on())
			fprintf(stderr, "[STRONG] player %d brought %d machines home, frame %u\n", index, brought, TheGameLogic->getFrame());
	}

	/// troops of the friends, not his own: they stand like iron
	UAStrongResult iron( Player *player, const Coord3D& where )
	{
		Int n = 0;
		const UnsignedInt until = TheGameLogic->getFrame() + kindOf(UASTRONG_IRON).lasts;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!(isMachine(obj) || obj->isKindOf(KINDOF_INFANTRY)) || !alive(obj) || obj->getControllingPlayer() == player
				|| UAHud_side(obj->getControllingPlayer()) != UAHud_side(player) || !within(*obj->getPosition(), where, kindOf(UASTRONG_IRON).radius))
				continue;
			obj->setDisabledUntil(DISABLED_HELD, until);
			s_iron.push_back(Held{ obj->getID(), until });
			++n;
		}
		return n > 0 ? UASTRONG_DONE : UASTRONG_NOBODY;
	}

	UAStrongResult swarm( Player *player, const Coord3D& where )
	{
		const Int side = UAHud_side(player);
		for (const Drone& d : s_drones)
			if (d.side == side)
				return UASTRONG_SWARM_FLIES;
		if (s_calm[side].until > TheGameLogic->getFrame() && laneAt(s_calm[side].at) == laneAt(where))
			return UASTRONG_HUSHED;
		const ThingTemplate *kind = TheThingFactory->findTemplate(DRONE, FALSE);
		Coord3D from;
		if (!kind || !startOf(player, where, &from))
			return UASTRONG_NOBODY;
		// not atan2f: Mac and Windows round it differently, and this is part of the match
		Coord2D toward;
		toward.x = where.x - from.x;
		toward.y = where.y - from.y;
		const Real way = toward.toAngle();
		for (Int i = 0; i < DRONES; ++i)
		{
			// three rows of four
			const Real across = (i % 4 - 1.5f) * 22.0f, back = (i / 4) * 24.0f + (i % 2) * 8.0f;
			const Real ox = -Sin(way) * across - Cos(way) * back, oy = Cos(way) * across - Sin(way) * back;
			Object *drone = TheThingFactory->newObject(kind, player->getDefaultTeam());
			if (!drone)
				break;
			Coord3D at, to;
			at.set(from.x + ox, from.y + oy, 0.0f);
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y) + 40.0f;
			to.set(where.x + ox, where.y + oy, 0.0f);
			to.z = TheTerrainLogic->getGroundHeight(to.x, to.y);
			drone->setPosition(&at);
			drone->setOrientation(way);
			drone->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNSELECTABLE));
			if (drone->getAIUpdateInterface())
				drone->getAIUpdateInterface()->aiMoveToPosition(&to, CMD_FROM_AI);
			s_drones.push_back(Drone{ drone->getID(), INVALID_ID, TheGameLogic->getFrame() + SWARM_LIFE, side });
		}
		return UASTRONG_DONE;
	}

	/// each drone takes the nearest machine of an enemy, not more than three the same one
	void hunt()
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		for (size_t i = 0; i < s_drones.size(); )
		{
			Object *drone = TheGameLogic->findObjectByID(s_drones[i].id);
			if (alive(drone) && frame < s_drones[i].until)
			{
				++i;
				continue;
			}
			if (UASelfTest_on())
				fprintf(stderr, "[STRONG] drone %u is gone, victim %u, at %.0f %.0f, frame %u\n", s_drones[i].id, s_drones[i].victim, drone ? drone->getPosition()->x : 0.0f, drone ? drone->getPosition()->y : 0.0f, frame);
			if (alive(drone))
				drone->kill();
			s_drones.erase(s_drones.begin() + i);
		}
		if (s_drones.empty() || frame % 5 != 2)
			return;
		std::vector<Object *> prey;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (isMachine(obj) && alive(obj) && !obj->isContained() && UAHud_side(obj->getControllingPlayer()) != 0)
				prey.push_back(obj);
		for (Drone& d : s_drones)
		{
			Object *drone = TheGameLogic->findObjectByID(d.id);
			const Object *old = TheGameLogic->findObjectByID(d.victim);
			AIUpdateInterface *ai = drone->getAIUpdateInterface();
			if (!ai || (alive(old) && within(*old->getPosition(), *drone->getPosition(), 2.0f * DRONE_HUNTS)))
				continue;
			d.victim = INVALID_ID;
			Object *best = nullptr;
			Real least = sqr(ai->isIdle() ? DRONE_HUNTS : DRONE_SEES);
			for (Object *obj : prey)
			{
				const Real away = sqr(obj->getPosition()->x - drone->getPosition()->x) + sqr(obj->getPosition()->y - drone->getPosition()->y);
				if (UAHud_side(obj->getControllingPlayer()) == d.side || away >= least)
					continue;
				const Int taken = (Int)std::count_if(s_drones.begin(), s_drones.end(), [obj]( const Drone& o ) { return o.victim == obj->getID(); });
				if (taken >= DRONES_PER_VICTIM)
					continue;
				least = away;
				best = obj;
			}
			if (best)
			{
				d.victim = best->getID();
				ai->aiAttackObject(best, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
				if (UASelfTest_on())
					fprintf(stderr, "[STRONG] drone %u dives at %s %u from %.0f, frame %u\n", drone->getID(), best->getTemplate()->getName().str(), best->getID(), sqrtf(least), frame);
			}
		}
	}

	/// what flies into the net falls; shells and bullets go through, and so do the heaviest missiles
	void net( const Lying& l )
	{
		const Real radius = kindOf(UASTRONG_NET).radius;
		std::vector<Object *> caught;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!obj->isKindOf(KINDOF_SMALL_MISSILE) && !obj->isKindOf(KINDOF_BALLISTIC_MISSILE) && !isSmallDrone(obj))
				continue;
			const Int side = UAHud_side(obj->getControllingPlayer());
			if (side == 0 || side == l.side || !within(*obj->getPosition(), l.at, radius) || obj->isDestroyed() || obj->isEffectivelyDead() || strstr(obj->getTemplate()->getName().str(), "Atom"))
				continue;
			caught.push_back(obj);
		}
		for (Object *obj : caught)
		{
			spark("WeaponFX_UA_FpvHit", *obj->getPosition());
			if (UASelfTest_on())
				fprintf(stderr, "[STRONG] the net catches %s, frame %u\n", obj->getTemplate()->getName().str(), TheGameLogic->getFrame());
			if (obj->isKindOf(KINDOF_PROJECTILE))
				TheGameLogic->destroyObject(obj);
			else
				obj->kill();
		}
	}

	/// every small drone in the silence falls, also the own ones
	void hush( const Lying& l )
	{
		std::vector<Object *> fall;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (isSmallDrone(obj) && UAHud_side(obj->getControllingPlayer()) != 0 && within(*obj->getPosition(), l.at, kindOf(UASTRONG_HUSH).radius) && !obj->isEffectivelyDead() && !obj->isDestroyed())
				fall.push_back(obj);
		for (Object *obj : fall)
		{
			for (const Drone& d : s_drones)
				if (d.id == obj->getID())
				{
					s_calm[d.side].until = TheGameLogic->getFrame() + SWARM_CALM;
					s_calm[d.side].at = l.at;
				}
			if (UASelfTest_on())
				fprintf(stderr, "[STRONG] silence takes %s, frame %u\n", obj->getTemplate()->getName().str(), TheGameLogic->getFrame());
			obj->kill();
		}
	}

	/// everybody reads who used what: the answer to it must be possible
	void tell( const Player *player, Int good )
	{
		const Player *me = ThePlayerList->getLocalPlayer();
		const Int mine = UAHud_side(me);
		UnicodeString t;
		t.format(L"%ls: %ls", const_cast<Player *>(player)->getPlayerDisplayName().str(), UAShop_name(good).str());
		UAFeed_say(mine == 0 || mine == UAHud_side(player) ? UAFEED_GOOD : UAFEED_BAD, TRUE, t);
	}
}

//-------------------------------------------------------------------------------------------------
void UAStrong_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0;
	if (frame != s_last + 1)										// another match or a loaded one
	{
		memset(s_lying, 0, sizeof(s_lying));
		memset(s_again, 0, sizeof(s_again));
		memset(s_calm, 0, sizeof(s_calm));
		s_iron.clear();
		s_drones.clear();
		for (auto& lift : s_lift)
			lift.clear();
	}
	s_last = frame;
	s_iron.erase(std::remove_if(s_iron.begin(), s_iron.end(), [frame]( const Held& h ) { return h.until <= frame; }), s_iron.end());
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		const Lying *l = s_lying[i];
		if (!s_lift[i].empty() && l[UASTRONG_EVACUATE - UASTRONG_FIRST].until <= frame)
			bringHome(i);
		if (l[UASTRONG_NET - UASTRONG_FIRST].until > frame)
			net(l[UASTRONG_NET - UASTRONG_FIRST]);
		if (l[UASTRONG_HUSH - UASTRONG_FIRST].until > frame && frame % 3 == 1)
			hush(l[UASTRONG_HUSH - UASTRONG_FIRST]);
	}
	if (!s_drones.empty())
		hunt();
}

Int UAStrong_goods( const Player *player, Int out[UASTRONG_OWN] )
{
	if (!player || !player->getPlayerTemplate())
		return 0;
	for (const auto& a : ARMIES)
		if (player->getPlayerTemplate()->getSide().compareNoCase(a.army) == 0)
		{
			for (Int i = 0; i < UASTRONG_OWN; ++i)
				out[i] = a.goods[i];
			return UASTRONG_OWN;
		}
	return 0;
}

Int UAStrong_price( Int good ) { return kindOf(good).price; }
Real UAStrong_radius( Int good ) { return kindOf(good).radius; }
UnsignedInt UAStrong_readyAt( const Player *player, Int good )
{
	const UnsignedInt opens = UASelfTest_on() ? 0 : OPENS;
	return max(opens, s_again[player->getPlayerIndex()][good - UASTRONG_FIRST]);
}

UAStrongResult UAStrong_use( Player *player, Int good, const Coord3D& where )
{
	if (UAStrong_hushed(player, where))
		return UASTRONG_HUSHED;
	UAStrongResult r = UASTRONG_DONE;
	switch (good)
	{
		case UASTRONG_EVACUATE: r = evacuate(player, where); break;
		case UASTRONG_IRON: r = iron(player, where); break;
		case UASTRONG_SWARM: r = swarm(player, where); break;
		default: break;
	}
	if (r != UASTRONG_DONE)
		return r;
	lay(player, good, where);
	s_again[player->getPlayerIndex()][good - UASTRONG_FIRST] = TheGameLogic->getFrame() + kindOf(good).again;
	tell(player, good);
	return r;
}

Bool UAStrong_botWants( const Player *player, Int good, Coord3D *where )
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	const Int side = UAHud_side(player);
	std::vector<Coord3D> need;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!(isMachine(obj) || obj->isKindOf(KINDOF_INFANTRY)) || !obj->isKindOf(KINDOF_CAN_ATTACK) || !alive(obj) || obj->isContained())
			continue;
		const Player *owner = obj->getControllingPlayer();
		const Bool friendly = UAHud_side(owner) == side, enemy = !friendly && UAHud_side(owner) != 0;
		const BodyModuleInterface *body = obj->getBodyModule();
		const UnsignedInt *hit = body ? body->getLastDamageTimestamp() : nullptr;
		const Bool underFire = hit && *hit != 0xffffffff && *hit + 2 * SECOND >= frame;
		Bool wanted = FALSE;
		switch (good)
		{
			case UASTRONG_EVACUATE: wanted = friendly && body && isMachine(obj) && body->getHealth() < 0.5f * body->getMaxHealth(); break;
			case UASTRONG_IRON: wanted = friendly && owner != player && underFire; break;
			case UASTRONG_NET: wanted = friendly && underFire; break;
			default: wanted = enemy && (good == UASTRONG_HUSH || isMachine(obj)) && obj->getShroudedStatus(player->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR; break;
		}
		if (wanted)
			need.push_back(*obj->getPosition());
	}
	size_t most = good == UASTRONG_EVACUATE ? 2 : good == UASTRONG_HUSH ? 7 : 4;		// more than this must gain by it
	Bool found = FALSE;
	for (const Coord3D& at : need)
	{
		const size_t n = std::count_if(need.begin(), need.end(), [&]( const Coord3D& o ) { return within(at, o, kindOf(good).radius); });
		if (n > most)
		{
			most = n;
			*where = at;
			found = TRUE;
		}
	}
	return found;
}

Bool UAStrong_hushed( const Player *player, const Coord3D& where )
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	const Int side = UAHud_side(player);
	for (Int i = 0; side != 0 && i < MAX_PLAYER_COUNT; ++i)
	{
		const Lying& l = s_lying[i][UASTRONG_HUSH - UASTRONG_FIRST];
		if (l.until > frame && l.side != side && within(where, l.at, kindOf(UASTRONG_HUSH).radius))
			return TRUE;
	}
	return FALSE;
}

Bool UAStrong_hushed( const Object *obj )
{
	return obj && !obj->isKindOf(KINDOF_STRUCTURE) && UAStrong_hushed(obj->getControllingPlayer(), *obj->getPosition());
}

Real UAStrong_damage( const Object *victim, const DamageInfoInput& in, Real amount )
{
	if (s_iron.empty() || amount <= 0.0f || in.m_damageType == DAMAGE_HEALING)
		return amount;
	const UnsignedInt frame = TheGameLogic->getFrame();
	for (const Held& h : s_iron)
		if (h.id == victim->getID() && h.until > frame)
			return max(0.0f, min(amount, victim->getBodyModule()->getHealth() - 1.0f));
	return amount;
}

Int UAStrong_circles( UAFieldCircle out[], Int most )
{
	Int n = 0;
	const UnsignedInt frame = TheGameLogic->getFrame();
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
		for (Int k = 0; k < UASTRONG_END - UASTRONG_FIRST && n < most; ++k)
			if (s_lying[i][k].until > frame)
				out[n++] = UAFieldCircle{ s_lying[i][k].at, KINDS[k].radius, s_lying[i][k].side };
	return n;
}
