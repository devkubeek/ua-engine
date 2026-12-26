// UA build, Rubizh map: the glyph covers the whole base, and everybody is warned of a superweapon. See UABaseHold.h.
// Game logic: runs the same way on every computer; no sine, no cosine, no random numbers.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GameAudio.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SpecialPower.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/UAHud.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UAStrikes.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/UABase.h"
#include "GameLogic/UABaseHold.h"

namespace
{
	const Real STRIKE_SHARE = 1.0f / 3.0f;							///< of a superweapon, through the screens
	const UnsignedInt REST = 180 * LOGICFRAMES_PER_SECOND;			///< HOLD_CD of the map script
	const UnsignedInt BOT_AHEAD = 3 * LOGICFRAMES_PER_SECOND / 2;	///< bots raise the screens so long before the blow: they need 0.7 s to rise
	const UnsignedInt COVER = 4 * LOGICFRAMES_PER_SECOND;			///< the base stays covered so long after the first blow
	const UnsignedInt BEAM_WAIT = 7 * LOGICFRAMES_PER_SECOND / 2;
	const Real STEP = 10.0f;										///< sizes of the screens round a building: half sides in steps of 10
	enum { LEAST = 1, MOST = 12 };

	/// From the order to the first blow: seconds = ready + way / speed, measured in the game over 1200 and 3800 units (26 Dec 2026).
	/// lasts: until the last blow, in seconds. speed 0: the beam is there at once, BEAM_WAIT is in its time.
	struct Flight { const char *power; Real ready, speed, lasts, radius; };
	const Flight FLIGHTS[] =
	{
		{ "Order_BeamOrbitGun", 6.3f, 0.0f, 12.0f, 90.0f },
		{ "Order_BurstRocket", 4.5f, 620.0f, 5.0f, 210.0f },
		{ "Order_BallisticSalvo", 6.0f, 297.0f, 6.0f, 200.0f },
		{ "Order_UAFlamingo", 4.8f, 309.0f, 5.0f, 200.0f },
		{ "IL_SuperweaponJericho", 5.4f, 300.0f, 4.0f, 140.0f },
		{ "NT_SuperweaponJointStrike", 3.3f, 298.0f, 6.0f, 130.0f },
	};

	UnsignedInt s_until[3] = { 0, 0, 0 }, s_begun[3] = { 0, 0, 0 }, s_raise[3] = { 0, 0, 0 };		// West = 1, East = 2; s_raise: when the screens go up, 0 = done
	Bool s_was[3] = { FALSE, FALSE, FALSE };
	std::vector<UAStrike> s_strikes;
	std::vector<UAStrike> s_measured;		///< self-test only: every strike of the match, to print when it really hits

	Bool rubizh() { return TheScriptEngine && TheScriptEngine->getCounter("RzA6Clock") != nullptr; }

	AsciiString flag( const char *form, Int side )
	{
		AsciiString name;
		name.format(form, side == 1 ? 'W' : 'E');
		return name;
	}

	Int baseAt( const Coord3D& p )
	{
		const Bool east = UABase::east(p.x);
		return UABase::inside(p.x, p.y, east) || UABase::yard(p.x, p.y, east) ? (east ? 2 : 1) : 0;
	}

	Bool isFort( const Object *obj )
	{
		const AsciiString& name = obj->getTemplate()->getName();
		return name == "UA_RubizhFort" || name.startsWith("UA_RubizhGateFort");
	}

	/// a building in the own base
	Bool isHome( const Object *obj, Int side )
	{
		return obj->isKindOf(KINDOF_STRUCTURE) && !obj->isKindOf(KINDOF_UNATTACKABLE) && !obj->isKindOf(KINDOF_PROJECTILE) && baseAt(*obj->getPosition()) == side;
	}

	/// steel screens round every building of the base; they are gone by themselves (DeletionUpdate)
	void raise( Int side )
	{
		Team *team = ThePlayerList->getNeutralPlayer()->getDefaultTeam();
		std::vector<const Object *> homes;			// new things go into the list of objects, so look first
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (!obj->isEffectivelyDead() && !isFort(obj) && UAHud_sideOfObject(obj) == side && isHome(obj, side))
				homes.push_back(obj);
		Int shown = 0;
		for (const Object *obj : homes)
		{
			const GeometryInfo& geo = obj->getGeometryInfo();
			const Real major = geo.getMajorRadius(), minor = geo.getGeomType() == GEOMETRY_BOX ? geo.getMinorRadius() : major;
			const Int a = max((Int)LEAST, min((Int)MOST, (Int)REAL_TO_INT_CEIL(major / STEP))), b = max((Int)LEAST, min((Int)MOST, (Int)REAL_TO_INT_CEIL(minor / STEP)));
			const ThingTemplate *look = nullptr;		// the next larger size when there is none for this one
			for (Int k = 0; k < 16 && !look; ++k)
			{
				AsciiString name;
				name.format("UA_RzHoldBox%dx%d", a + k / 4, b + k % 4);
				look = TheThingFactory->findTemplate(name, FALSE);
			}
			if (!look)
				continue;
			Object *screens = TheThingFactory->newObject(look, team);
			if (!screens)
				continue;
			screens->setPosition(obj->getPosition());
			screens->setOrientation(obj->getOrientation());
			++shown;
		}
		if (UASelfTest_on())
			fprintf(stderr, "[HOLD] frame %d side %d: %d buildings of the base, screens round %d\n", (Int)TheGameLogic->getFrame(), side, (Int)homes.size(), shown);
	}
}

const std::vector<UAStrike>& UABaseHold_strikes() { return s_strikes; }

Int UABaseHold_framesLeft( Int side )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	return (side == 1 || side == 2) && s_until[side] > now ? (Int)(s_until[side] - now) : 0;
}

UnsignedInt UABaseHold_beamWait( const Object *from )
{
	return from->isKindOf(KINDOF_FS_SUPERWEAPON) && rubizh() ? BEAM_WAIT : 0;
}

void UABaseHold_launched( const Object *from, const SpecialPowerTemplate *power, const Coord3D *at )
{
	if (!from || !power || !at || !power->hasPublicTimer() || !from->isKindOf(KINDOF_FS_SUPERWEAPON) || !rubizh())
		return;
	const Flight *flight = nullptr;
	for (const Flight& f : FLIGHTS)
		if (power->getName() == f.power)
			flight = &f;
	if (!flight)
		return;
	const Real dx = at->x - from->getPosition()->x, dy = at->y - from->getPosition()->y, way = sqrtf(dx * dx + dy * dy);
	UAStrike s;
	s.at = *at;
	s.radius = flight->radius;
	s.launched = TheGameLogic->getFrame();
	s.hits = s.launched + REAL_TO_INT((flight->ready + (flight->speed > 0.0f ? way / flight->speed : 0.0f)) * LOGICFRAMES_PER_SECOND);
	s.ends = s.hits + REAL_TO_INT(flight->lasts * LOGICFRAMES_PER_SECOND);
	s.side = UAHud_sideOfObject(from);
	s.base = baseAt(s.at);
	s_strikes.push_back(s);
	UAStrikes_launched(s);
	if (UASelfTest_on())
	{
		s_measured.push_back(s);
		fprintf(stderr, "[STRIKE] frame %d %s at %.0f %.0f by side %d, base %d, way %.0f, blow in %.1f s\n", (Int)s.launched, power->getName().str(), s.at.x, s.at.y, s.side, s.base, way, (Real)(s.hits - s.launched) / LOGICFRAMES_PER_SECOND);
	}
}

Real UABaseHold_share( const Object *victim, const DamageInfoInput& in )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	Bool struck = in.m_damageType == DAMAGE_PARTICLE_BEAM;
	if (!s_measured.empty() && in.m_amount > 60.0f && in.m_damageType != DAMAGE_STATUS)
		for (const UAStrike& s : s_measured)
		{
			const Real dx = victim->getPosition()->x - s.at.x, dy = victim->getPosition()->y - s.at.y;
			if (dx * dx + dy * dy < 100.0f * 100.0f)
				fprintf(stderr, "[STRIKE] at %.0f %.0f blow %.2f s after the order: %s type %d, %.0f\n", s.at.x, s.at.y, (Real)(now - s.launched) / LOGICFRAMES_PER_SECOND, victim->getTemplate()->getName().str(), (Int)in.m_damageType, in.m_amount);
		}
	if (now >= s_until[1] && now >= s_until[2])
		return 1.0f;
	if (in.m_kill || in.m_damageType == DAMAGE_HEALING || in.m_damageType == DAMAGE_UNRESISTABLE || in.m_damageType == DAMAGE_STATUS)
		return 1.0f;				// not a hit
	const Int side = UAHud_sideOfObject(victim);
	if ((side != 1 && side != 2) || now >= s_until[side] || !(isFort(victim) || isHome(victim, side)))
		return 1.0f;
	if (isFort(victim))
		return now < s_begun[side] + UABASEHOLD_FRAMES ? 0.0f : 1.0f;		// as the map script does it: a fort holds against everything
	for (const UAStrike& s : s_strikes)
	{
		const Real dx = victim->getPosition()->x - s.at.x, dy = victim->getPosition()->y - s.at.y, reach = s.radius + victim->getGeometryInfo().getBoundingCircleRadius() + 60.0f;
		if (now + LOGICFRAMES_PER_SECOND >= s.hits && s.side != side && dx * dx + dy * dy < reach * reach)
			struck = TRUE;
	}
	return struck ? STRIKE_SHARE : 0.0f;
}

void UABaseHold_logicUpdate()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < 5)
	{
		s_strikes.clear();
		s_measured.clear();
		for (Int side = 0; side < 3; ++side)
		{
			s_until[side] = s_begun[side] = s_raise[side] = 0;
			s_was[side] = FALSE;
		}
	}
	if (!rubizh())
		return;
	for (size_t i = 0; i < s_strikes.size(); )
		if (now >= s_strikes[i].ends)
			s_strikes.erase(s_strikes.begin() + i);
		else
			++i;

	for (Int side = 1; side <= 2; ++side)
	{
		const Bool on = TheScriptEngine->uaGetFlag(flag("RzHold%cOn", side));
		if (on && !s_was[side])
		{
			s_begun[side] = now;
			s_until[side] = now + UABASEHOLD_FRAMES;
			// pressed at once after the warning, long before the blow: the base stays covered until the blow, its screens go up in time for it
			for (const UAStrike& s : s_strikes)
				if (s.base == side && s.side != side && now < s.hits)
					s_until[side] = max(s_until[side], s.hits + COVER);
			s_raise[side] = s_until[side] - UABASEHOLD_FRAMES;
		}
		if (s_raise[side] != 0 && now >= s_raise[side])
		{
			s_raise[side] = 0;
			raise(side);
		}
		s_was[side] = on;

		// A side of bots alone answers a superweapon by itself; where a person plays, the person presses
		if (on || !TheScriptEngine->uaGetFlag(flag("RzAllBot%c", side)) || (s_begun[side] != 0 && now < s_begun[side] + REST))
			continue;
		for (const UAStrike& s : s_strikes)
			if (s.base == side && s.side != side && now + BOT_AHEAD >= s.hits && now < s.hits)
			{
				TheScriptEngine->uaSetFlag(flag("RzHold%cGo", side), TRUE);
				break;
			}
	}
}
