// UA build: money for help between friends on the Rubizh map, see UAHelp.h.
// Game logic: runs the same way on every computer, nothing here depends on who sits at this one except the texts.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <map>

#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/UACoalition.h"
#include "GameLogic/UAHelp.h"

namespace
{
	const UnsignedInt SECOND = LOGICFRAMES_PER_SECOND;
	const UnsignedInt FRESH = 60 * SECOND;			///< help counts for so long
	const Int PROTECTED = 25, MARKED = 10;			///< percent of the worth of what was destroyed
	const Int MOST = 300;												///< $ a minute for one player, against friends who only farm help
	const Real REPAIRED = 0.1f;									///< of the health of the machine, less is no help
	const Int SMALLEST = 5;											///< $, less is not worth a line on the screen

	struct Care
	{
		Int from[UAHELP_KINDS];										///< who gave it, -1 = the owner himself or nobody
		UnsignedInt worked[UAHELP_KINDS];					///< frame, 0 = never
		Real healed[MAX_PLAYER_COUNT];
		UnsignedInt healedAt[MAX_PLAYER_COUNT];
		Care()
		{
			for (Int k = 0; k < UAHELP_KINDS; ++k) { from[k] = -1; worked[k] = 0; }
			for (Int p = 0; p < MAX_PLAYER_COUNT; ++p) { healed[p] = 0.0f; healedAt[p] = 0; }
		}
	};
	std::map<ObjectID, Care> s_cared;						///< machines that a friend helped; not saved, a loaded game starts anew
	Int s_left[MAX_PLAYER_COUNT] = {};					///< $ this player may still get, in 1/30 of a dollar

	Bool fresh( UnsignedInt when ) { return when != 0 && TheGameLogic->getFrame() - when <= FRESH; }

	Bool areFriends( const Player *a, const Player *b ) { return a && b && a != b && UAHud_side(a) != 0 && UAHud_side(a) == UAHud_side(b); }
}

//-------------------------------------------------------------------------------------------------
void UAHelp_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0;
	const Bool jumped = frame != s_last + 1;		// another match or a loaded one
	s_last = frame;
	const Int full = MOST * (Int)SECOND;
	if (frame < 5 || jumped)
	{
		s_cared.clear();
		for (Int& left : s_left)
			left = full;
		return;
	}
	for (Int& left : s_left)										// MOST $ come back within a minute
		left = min(full, left + MOST / 60);
	if (frame % (10 * SECOND) == 21)
		for (std::map<ObjectID, Care>::iterator it = s_cared.begin(); it != s_cared.end();)
			if (TheGameLogic->findObjectByID(it->first))
				++it;
			else
				it = s_cared.erase(it);
}

//-------------------------------------------------------------------------------------------------
void UAHelp_gave( const Player *player, const Object *machine, UAHelpKind kind )
{
	if (machine && areFriends(player, machine->getControllingPlayer()))
		s_cared[machine->getID()].from[kind] = player->getPlayerIndex();
}

void UAHelp_worked( const Object *machine, UAHelpKind kind )
{
	std::map<ObjectID, Care>::iterator it = s_cared.find(machine->getID());
	if (it != s_cared.end() && it->second.from[kind] >= 0)
		it->second.worked[kind] = TheGameLogic->getFrame();
}

void UAHelp_repaired( const Player *player, const Object *machine, Real points )
{
	if (!machine || points <= 0.0f || !machine->isKindOf(KINDOF_CAN_ATTACK) || !areFriends(player, machine->getControllingPlayer()))
		return;
	Care& c = s_cared[machine->getID()];
	const Int p = player->getPlayerIndex();
	if (!fresh(c.healedAt[p]))
		c.healed[p] = 0.0f;
	c.healed[p] += points;
	c.healedAt[p] = TheGameLogic->getFrame();
}

//-------------------------------------------------------------------------------------------------
void UAHelp_killed( const Object *killer, const Object *victim )
{
	const Player *shooter = killer ? killer->getControllingPlayer() : nullptr;
	const Player *loser = victim ? victim->getControllingPlayer() : nullptr;
	const Int side = shooter ? UAHud_side(shooter) : 0;
	if (side == 0 || !loser || UAHud_side(loser) != 3 - side)
		return;																		// creeps of the lanes do not count
	const Int worth = victim->getTemplate()->calcCostToBuild(loser);
	const std::map<ObjectID, Care>::const_iterator it = s_cared.find(killer->getID());
	const Care *care = it != s_cared.end() ? &it->second : nullptr;
	for (Int i = 0; i < ThePlayerList->getPlayerCount() && i < MAX_PLAYER_COUNT; ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (!areFriends(p, shooter) || !p->isPlayerActive())
			continue;
		Bool cared = FALSE;
		for (Int k = 0; care && k < UAHELP_KINDS; ++k)
			cared = cared || (care->from[k] == i && fresh(care->worked[k]));
		const BodyModuleInterface *body = killer->getBodyModule();
		if (care && body && fresh(care->healedAt[i]) && care->healed[i] >= body->getMaxHealth() * REPAIRED)
			cared = TRUE;
		const Int percent = cared ? PROTECTED : UACoalition_hasMarked(p, victim) ? MARKED : 0;
		const Int pay = min(worth * percent / 100, s_left[i] / (Int)SECOND);
		if (pay < SMALLEST)
			continue;
		s_left[i] -= pay * (Int)SECOND;
		p->getMoney()->deposit(pay, FALSE, FALSE);
		if (UASelfTest_on())
			fprintf(stderr, "[HELP] player %d gets %d for help to player %d, frame %u\n", i, pay, shooter->getPlayerIndex(), TheGameLogic->getFrame());
		if (p->isLocalPlayer())
		{
			UnicodeString t;
			t.format(UA_T(L"+%d $ \u0437\u0430 \u0434\u043e\u043f\u043e\u043c\u043e\u0433\u0443: %ls", L"+%d $ for helping %ls"), pay, UACoalition_name(shooter).str());
			UAFeed_say(UAFEED_MONEY, FALSE, t);
		}
	}
}
