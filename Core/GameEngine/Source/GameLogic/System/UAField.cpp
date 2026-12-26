// UA build, Rubizh map: the smoke screen of the shop, see UAField.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/UAHud.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UAField.h"
#include "GameLogic/UAHelp.h"

namespace
{
	const UnsignedInt SMOKE_LASTS = 12 * LOGICFRAMES_PER_SECOND;
	const Real THROUGH = 0.75f;									///< of the damage
	const Int PUFFS = 9;												///< one in the middle, the others around it
	const char *SMOKE = "UA_SmokeScreen";

	struct Smoke { Coord3D at; UnsignedInt until; Int side; };
	Smoke s_smoke[MAX_PLAYER_COUNT] = {};				///< one per player, the next one can be had only long after it is gone; not saved

	/// the player whose smoke covers it, -1 = none
	Int coveredBy( const Object *obj )
	{
		if (obj->isKindOf(KINDOF_STRUCTURE) || obj->isKindOf(KINDOF_AIRCRAFT) || obj->isKindOf(KINDOF_PROJECTILE))
			return -1;
		const UnsignedInt frame = TheGameLogic->getFrame();
		for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
		{
			const Smoke& s = s_smoke[i];
			if (s.until <= frame || s.side == 0)
				continue;
			const Real dx = obj->getPosition()->x - s.at.x, dy = obj->getPosition()->y - s.at.y;
			if (dx * dx + dy * dy <= UAFIELD_SMOKE_RADIUS * UAFIELD_SMOKE_RADIUS && UAHud_sideOfObject(obj) == s.side)
				return i;
		}
		return -1;
	}
}

//-------------------------------------------------------------------------------------------------
void UAField_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0;
	if (frame != s_last + 1)										// another match or a loaded one
		for (Smoke& s : s_smoke)
			s.until = 0;
	s_last = frame;
}

//-------------------------------------------------------------------------------------------------
void UAField_smoke( const Player *player, const Coord3D& where )
{
	Smoke& s = s_smoke[player->getPlayerIndex()];
	s.at = where;
	s.side = UAHud_side(player);
	s.until = TheGameLogic->getFrame() + SMOKE_LASTS;
	const ParticleSystemTemplate *t = TheParticleSystemManager ? TheParticleSystemManager->findTemplate(AsciiString(SMOKE)) : nullptr;
	if (!t && TheParticleSystemManager)
		t = TheParticleSystemManager->findTemplate(AsciiString("SmokeGrenadeSmoke"));
	for (Int i = 0; t && i < PUFFS; ++i)
	{
		ParticleSystem *puff = TheParticleSystemManager->createParticleSystem(t);
		if (!puff)
			break;
		const Real r = i == 0 ? 0.0f : 0.72f * UAFIELD_SMOKE_RADIUS, a = 2.0f * PI * i / (PUFFS - 1);
		Coord3D at;
		at.set(where.x + r * cosf(a), where.y + r * sinf(a), 0.0f);
		at.z = TheTerrainLogic->getGroundHeight(at.x, at.y) + 4.0f;
		puff->setPosition(&at);
		puff->setSystemLifetime(SMOKE_LASTS - 2 * LOGICFRAMES_PER_SECOND);		// the last clouds hang a little longer
	}
}

//-------------------------------------------------------------------------------------------------
Real UAField_damage( const Object *victim, const DamageInfoInput& in, Real amount )
{
	return amount > 0.0f && in.m_damageType != DAMAGE_HEALING && coveredBy(victim) >= 0 ? amount * THROUGH : amount;
}

void UAField_stopped( const Object *victim )
{
	const Int from = coveredBy(victim);
	if (from < 0)
		return;
	UAHelp_gave(ThePlayerList->getNthPlayer(from), victim, UAHELP_SMOKE);
	UAHelp_worked(victim, UAHELP_SMOKE);
}

Int UAField_circles( UAFieldCircle out[], Int most )
{
	Int n = 0;
	const UnsignedInt frame = TheGameLogic->getFrame();
	for (Int i = 0; i < MAX_PLAYER_COUNT && n < most; ++i)
		if (s_smoke[i].until > frame && s_smoke[i].side != 0)
			out[n++] = UAFieldCircle{ s_smoke[i].at, UAFIELD_SMOKE_RADIUS, s_smoke[i].side };
	return n;
}
