// UA build, Rubizh map: how far trenches and gate towers shoot, shown while Alt is held (UARange.h).
// What the enemy has is shown only as the player knows it: what was never seen or hides has no ring, and what is in the
// fog of war keeps the ring of the last look, also when it fell in the meantime.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Keyboard.h"
#include "GameClient/UAHud.h"
#include "GameClient/UARange.h"
#include "GameClient/UAWeather.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UAField.h"
#include "GameLogic/UAStrong.h"
#include "GameLogic/UATrench.h"
#include "GameLogic/Weapon.h"

#include <map>
#include <unordered_map>

namespace
{
	const Real FADE_IN = 0.12f, FADE_OUT = 0.20f;	// seconds. A short tap (Alt+Tab, a ping) hardly shows anything
	const UnsignedInt LOOK_EVERY = 15;				// frames of the game between two looks at the map

	struct Known { Coord3D pos; Real reach; Int side; UnsignedInt at; };
	std::map<ObjectID, Known> s_known;				///< what the player at this computer knows
	std::unordered_map<const ThingTemplate *, Bool> s_kinds;
	std::vector<UARangeRing> s_rings;
	Real s_power = 0.0f;
	UnsignedInt s_lookedAt = 0, s_ms = 0;
	Int s_player = -1;

	/// trenches of the lanes, towers of the gates, both trenches that players build
	Bool isTrench( const ThingTemplate *t )
	{
		const auto found = s_kinds.find(t);
		if (found != s_kinds.end())
			return found->second;
		const char *name = t->getName().str();
		const Bool is = strncmp(name, "UA_RubizhFort", 13) == 0 ? t->isKindOf(KINDOF_STRUCTURE)		// not its crew
			: strncmp(name, "UA_RubizhGateFort", 17) == 0 || strcmp(name, "UA_Okop") == 0 || strcmp(name, "UkraineStealthOutpost") == 0;
		s_kinds[t] = is;
		return is;
	}

	/// The longest reach against things on the ground. The game measures from edge to edge, so the body of the shooter counts
	/// too: whoever touches the line can be hit.
	Real reachOf( const Object *obj )
	{
		Real reach = 0.0f;
		for (Int slot = 0; slot < WEAPONSLOT_COUNT; ++slot)
		{
			const Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)slot);
			if (w && (w->getAntiMask() & WEAPON_ANTI_GROUND) && !w->isContactWeapon())
				reach = max(reach, w->getAttackRange(obj) + obj->getGeometryInfo().getBoundingSphereRadius());
		}
		return reach;
	}

	/// a trench that players build has no weapon, the men in it shoot
	Real reachWithCrew( const Object *obj )
	{
		Real reach = reachOf(obj);
		const ContainModuleInterface *contain = obj->getContain();
		const ContainedItemsList *men = contain ? contain->getContainedItemsList() : nullptr;
		if (men)
			for (ContainedItemsList::const_iterator it = men->begin(); it != men->end(); ++it)
				if (*it && !(*it)->isEffectivelyDead())
					reach = max(reach, reachOf(*it));
		return reach;
	}

	Real groundAt( Real x, Real y )
	{
		Real ground = TheTerrainLogic->getGroundHeight(x, y), water = 0.0f;
		if (TheTerrainLogic->isUnderwater(x, y, &water) && water > ground)
			ground = water;
		// over a bridge the line lies on the road, there the vehicles are
		Coord3D top;
		top.set(x, y, ground + 1000.0f);
		const PathfindLayerEnum layer = TheTerrainLogic->getHighestLayerForDestination(&top);
		if (layer != LAYER_GROUND)
			ground = max(ground, TheTerrainLogic->getLayerHeight(x, y, layer));
		return ground;
	}

	void look( const Player *me, Int mySide )
	{
		const UnsignedInt now = TheGameLogic->getFrame() + 1;
		const Int index = me->getPlayerIndex();
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!obj->getTemplate() || !isTrench(obj->getTemplate()) || obj->isEffectivelyDead())
				continue;
			const Int side = UAHud_sideOfObject(obj);
			const ObjectStatusMaskType status = obj->getStatusBits();
			if (side == 0 || status.test(OBJECT_STATUS_UNDER_CONSTRUCTION) || status.test(OBJECT_STATUS_SOLD))
				continue;
			const std::map<ObjectID, Known>::iterator old = s_known.find(obj->getID());
			if (side != mySide)
			{
				if (status.test(OBJECT_STATUS_STEALTHED) && !status.test(OBJECT_STATUS_DETECTED))
				{
					// it hides again: the player sees nothing there
					if (old != s_known.end())
						s_known.erase(old);
					continue;
				}
				const ObjectShroudStatus seen = obj->getShroudedStatus(index);
				if (seen != OBJECTSHROUD_CLEAR && seen != OBJECTSHROUD_PARTIAL_CLEAR)
				{
					if (seen != OBJECTSHROUD_FOGGED)
						continue;
					if (old != s_known.end())
					{
						old->second.at = now;		// as it was at the last look
						continue;
					}
				}
			}
			const Real reach = reachWithCrew(obj);
			if (reach <= 0.0f)
			{
				if (old != s_known.end())
					s_known.erase(old);
				continue;
			}
			const Known k = { *obj->getPosition(), reach, side, now };
			s_known[obj->getID()] = k;
		}

		// what is gone stays until the player sees the empty place
		for (std::map<ObjectID, Known>::iterator it = s_known.begin(); it != s_known.end(); )
			if (it->second.at != now && (it->second.side == mySide || ThePartitionManager->getShroudStatusForPlayer(index, &it->second.pos) == CELLSHROUD_CLEAR))
				it = s_known.erase(it);
			else
				++it;
	}

	Real s_cos[UARangeRing::POINTS], s_sin[UARangeRing::POINTS];
	void circleTable()
	{
		if (s_cos[0] == 0.0f)
			for (Int i = 0; i < UARangeRing::POINTS; ++i)
			{
				s_cos[i] = cosf(2.0f * PI * i / UARangeRing::POINTS);
				s_sin[i] = sinf(2.0f * PI * i / UARangeRing::POINTS);
			}
	}

	/// lies on the ground; taken over from the old ones if it is there already
	void circle( UARangeRing& ring, Real x, Real y, Real radius, const std::vector<UARangeRing>& old )
	{
		for (const UARangeRing& o : old)
			if (o.x == x && o.y == y && o.radius == radius)
			{
				ring = o;
				return;
			}
		ring.x = x; ring.y = y; ring.radius = radius;
		const Real inside = max(1.0f, radius - UARANGE_GLOW);
		for (Int i = 0; i < UARangeRing::POINTS; ++i)
		{
			ring.z[i] = groundAt(x + s_cos[i] * radius, y + s_sin[i] * radius);
			ring.inner[i] = groundAt(x + s_cos[i] * inside, y + s_sin[i] * inside);
			ring.strong[i] = 1.0f;
		}
		UARange_smooth(ring.z);
		UARange_smooth(ring.inner);
	}

	void layRings( Int mySide )
	{
		circleTable();

		// the ground does not move: a ring that lies there already is only taken over
		std::vector<UARangeRing> old;
		old.swap(s_rings);
		for (std::map<ObjectID, Known>::const_iterator it = s_known.begin(); it != s_known.end(); ++it)
		{
			const Known& k = it->second;
			UARangeRing ring;
			circle(ring, k.pos.x, k.pos.y, k.reach, old);
			ring.mine = k.side == mySide;
			s_rings.push_back(ring);
		}

		// where rings of one side overlap, the common border counts, the arcs inside stay faint
		for (UARangeRing& r : s_rings)
			for (Int i = 0; i < UARangeRing::POINTS; ++i)
			{
				const Real x = r.x + s_cos[i] * r.radius, y = r.y + s_sin[i] * r.radius;
				Real deep = 0.0f;
				for (const UARangeRing& o : s_rings)
					if (&o != &r && o.mine == r.mine)
						deep = max(deep, o.radius - sqrtf(sqr(x - o.x) + sqr(y - o.y)));
				r.strong[i] = 1.0f - 0.72f * min(1.0f, deep / 16.0f);
			}
	}
}

float UARange_ground( float x, float y )
{
	return groundAt(x, y);
}

float UARange_update()
{
	const UnsignedInt ms = timeGetTime();
	const Real passed = min(0.1f, (ms - s_ms) / 1000.0f);
	s_ms = ms;

	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!me || !UAWeather_active() || !TheTerrainLogic || !ThePartitionManager || TheGameLogic->isInShellGame())
	{
		s_known.clear();
		s_rings.clear();
		s_power = 0.0f;
		s_lookedAt = 0;
		return 0.0f;
	}
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame < s_lookedAt || me->getPlayerIndex() != s_player)		// a new match, a loaded one, another player to watch
	{
		s_known.clear();
		s_rings.clear();
		s_kinds.clear();
		s_player = me->getPlayerIndex();
		s_lookedAt = 0;
	}

	GameWindow *focus = TheWindowManager ? TheWindowManager->winGetFocus() : nullptr;
	const Bool typing = focus && BitIsSet(focus->winGetStyle(), GWS_ENTRY_FIELD);
	const Bool held = TheKeyboard && TheKeyboard->isAlt() && !typing;
	const Bool begins = held && s_power <= 0.0f;

	// it looks all the time, or it would not know what the player has seen before
	const Int side = UAHud_side(me), mySide = side ? side : 1;		// who only watches: West is "own"
	const Bool looks = s_lookedAt == 0 || begins || frame >= s_lookedAt + LOOK_EVERY;
	if (looks)
	{
		look(me, mySide);
		s_lookedAt = max(1u, frame);
	}
	if (held && (looks || s_rings.empty()))
		layRings(mySide);

	s_power = held ? min(1.0f, s_power + passed / FADE_IN) : max(0.0f, s_power - passed / FADE_OUT);
	return s_power * s_power * (3.0f - 2.0f * s_power);
}

const std::vector<UARangeRing>& UARange_circles()
{
	static std::vector<UARangeRing> s_circles, s_before;
	s_before.swap(s_circles);
	s_circles.clear();
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!me || !UAWeather_active() || !TheTerrainLogic || TheGameLogic->isInShellGame())
		return s_circles;
	circleTable();
	UAFieldCircle lie[MAX_PLAYER_COUNT];
	const Int n = UAField_circles(lie, MAX_PLAYER_COUNT);
	for (Int i = 0; i < n; ++i)
		if (lie[i].side == UAHud_side(me))		// the enemy sees only the smoke
		{
			s_circles.emplace_back();
			circle(s_circles.back(), lie[i].at.x, lie[i].at.y, lie[i].radius, s_before);
			s_circles.back().mine = true;
		}
	UAFieldCircle strong[2 * MAX_PLAYER_COUNT];
	const Int m = UAStrong_circles(strong, (Int)ARRAY_SIZE(strong));
	for (Int i = 0; i < m; ++i)
	{
		s_circles.emplace_back();
		circle(s_circles.back(), strong[i].at.x, strong[i].at.y, strong[i].radius, s_before);
		s_circles.back().mine = strong[i].side == UAHud_side(me);
	}
	UAFieldCircle taken[6];
	Real done[ARRAY_SIZE(taken)];
	const Int t = UATrench_circles(taken, done, (Int)ARRAY_SIZE(taken));
	for (Int i = 0; i < t; ++i)
	{
		// an enemy who takes one in the fog is not given away
		if (taken[i].side != UAHud_side(me) && ThePartitionManager->getShroudStatusForPlayer(me->getPlayerIndex(), &taken[i].at) != CELLSHROUD_CLEAR)
			continue;
		s_circles.emplace_back();
		circle(s_circles.back(), taken[i].at.x, taken[i].at.y, taken[i].radius, s_before);
		s_circles.back().mine = taken[i].side == UAHud_side(me);
		// the ring closes like a clock: bright is what is done
		for (Int k = 0; k < UARangeRing::POINTS; ++k)
			s_circles.back().strong[k] = k <= done[i] * UARangeRing::POINTS ? 1.0f : 0.22f;
	}
	Coord3D at;
	const Real radius = UAHud_aimCircle(&at);
	if (radius > 0.0f)
	{
		s_circles.emplace_back();
		circle(s_circles.back(), at.x, at.y, radius, s_before);
		s_circles.back().mine = true;
	}
	return s_circles;
}

const std::vector<UARangeRing>& UARange_rings()
{
	return s_rings;
}
