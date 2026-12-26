// UA build: a prize of the airfield: one use, all superweapons of the owner that are still charging become ready.
// Game logic: runs the same way on every computer.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SpecialPower.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UALang.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/UASuperReset.h"

namespace
{
	enum { MOST = 3 };
	const UnsignedInt BOT_LOOK_FRAMES = 5 * LOGICFRAMES_PER_SECOND, BOT_WORTH_FRAMES = 40 * LOGICFRAMES_PER_SECOND;
	Int s_have[MAX_PLAYER_COUNT] = {};

	/// superweapons that still charge; with "now" they are made ready
	Int charging( const Player *player, Bool now, UnsignedInt longerThan )
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		Int found = 0;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->getControllingPlayer() != player || obj->isEffectivelyDead() || obj->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION))
				continue;
			for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
			{
				SpecialPowerModuleInterface *sp = (*m)->getSpecialPower();
				const SpecialPowerTemplate *power = sp ? sp->getSpecialPowerTemplate() : nullptr;
				if (!power || !power->hasPublicTimer())
					continue;
				const UnsignedInt ready = sp->getReadyFrame();
				if (ready == 0xFFFFFFFF || ready <= frame + longerThan)	// firing right now, or ready
					continue;
				++found;
				if (now)
				{
					if (power->isSharedNSync())
						const_cast<Player *>(player)->expressSpecialPowerReadyFrame(power, frame);
					sp->setReadyFrame(frame);
				}
			}
		}
		return found;
	}
}

Bool UASuperReset_isPower( const SpecialPowerTemplate *power )
{
	return power && power->getName() == "SpecialPowerUASuperReset";
}

Int UASuperReset_count( const Player *player )
{
	return player ? s_have[player->getPlayerIndex()] : 0;
}

void UASuperReset_give( Player *player )
{
	if (!player)
		return;
	Int& have = s_have[player->getPlayerIndex()];
	if (have < MOST)
		++have;
	UnicodeString t;
	t.format(UA_T(L"%ls: \u043f\u0435\u0440\u0435\u0437\u0430\u0440\u044f\u0434\u043a\u0430 \u0441\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u0457!", L"%ls: superweapon recharged!"), player->getPlayerDisplayName().str());
	UAFeed_say(UAFEED_MONEY, TRUE, t);
}

void UASuperReset_use( Player *player )
{
	if (!player || s_have[player->getPlayerIndex()] <= 0)
		return;
	if (charging(player, TRUE, 0) == 0)
	{
		// nothing to charge: the prize is kept
		if (player->isLocalPlayer())
			UAFeed_say(UAFEED_BAD, FALSE, UnicodeString(UA_T(L"\u041d\u0435\u043c\u0430\u0454 \u0441\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u0457, \u044f\u043a\u0430 \u043f\u0435\u0440\u0435\u0437\u0430\u0440\u044f\u0434\u0436\u0430\u0454\u0442\u044c\u0441\u044f", L"No superweapon is recharging")));
		return;
	}
	--s_have[player->getPlayerIndex()];
	const Int side = UAHud_side(player), mine = UAHud_side(ThePlayerList->getLocalPlayer());
	UnicodeString t;
	t.format(UA_T(L"%ls: \u0441\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u044f \u0433\u043e\u0442\u043e\u0432\u0430 \u0434\u043e \u043f\u043e\u0441\u0442\u0440\u0456\u043b\u0443!", L"%ls: superweapon ready to fire!"), player->getPlayerDisplayName().str());
	UAFeed_say(side == 0 || mine == 0 ? UAFEED_NOTE : side == mine ? UAFEED_GOOD : UAFEED_BAD, TRUE, t);
	if (side == mine)
		UAFeed_voice("UA_Rz_reset");
}

void UASuperReset_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame < 5)
	{
		for (Int& n : s_have)
			n = 0;
		return;
	}
	if (frame % BOT_LOOK_FRAMES != 0)
		return;
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		Player *p = s_have[i] > 0 ? ThePlayerList->getNthPlayer(i) : nullptr;
		if (p && p->getPlayerType() == PLAYER_COMPUTER && charging(p, FALSE, BOT_WORTH_FRAMES) > 0)
			UASuperReset_use(p);
	}
}
