// UA build: «Залп на 6 ракет» of the Rubizh shop. See UASalvo.h.
// Game logic: runs the same way on every computer.
// The upgrade switches the weapon set of the towers (UA_RubizhGateFort.ini) and with it the picture: both rows of tubes.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/Eva.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/UAOtaman.h"
#include "GameLogic/UASalvo.h"

namespace
{
	const char *UPGRADE = "Upgrade_UAGateSalvo";
	const UnsignedInt BOT_LOOK = 10 * LOGICFRAMES_PER_SECOND, BOT_FROM = 8 * 60 * LOGICFRAMES_PER_SECOND;
	const Int BOT_SPARE = 3000;			///< what a bot keeps for its army

	Bool isTower( const Object *obj, Int side )
	{
		return strncmp(obj->getTemplate()->getName().str(), "UA_RubizhGateFort", 17) == 0 && !obj->isEffectivelyDead() && UAHud_sideOfObject(obj) == side;
	}

	const UpgradeTemplate *upgrade()
	{
		return TheUpgradeCenter ? TheUpgradeCenter->findUpgrade(UPGRADE) : nullptr;
	}
}

Bool UASalvo_isPower( const SpecialPowerTemplate *power )
{
	return power && power->getName() == "SpecialPowerUASalvo";
}

UASalvoState UASalvo_state( const Player *player )
{
	const Int side = player ? UAHud_side(player) : 0;
	const UpgradeTemplate *u = upgrade();
	if (side == 0 || !u)
		return UASALVO_NONE;
	for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (isTower(obj, side))
			return obj->hasUpgrade(u) ? UASALVO_BOUGHT : UASALVO_FOR_SALE;		// all towers of a side get it at once
	return UASALVO_NONE;
}

void UASalvo_buy( Player *player )
{
	// two friends may press in the same moment: the second one pays nothing
	if (!player || UASalvo_state(player) != UASALVO_FOR_SALE)
		return;
	Money *money = player->getMoney();
	if (money->countMoney() < UASALVO_PRICE)
	{
		if (player->isLocalPlayer())
		{
			if (TheEva)
				TheEva->setShouldPlay(EVA_InsufficientFunds);
			if (TheInGameUI)
				TheInGameUI->message("GUI:NotEnoughMoneyToBuild");
		}
		return;
	}
	money->withdraw(UASALVO_PRICE);

	const Int side = UAHud_side(player), mine = UAHud_side(ThePlayerList->getLocalPlayer());
	const UpgradeTemplate *u = upgrade();
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (isTower(obj, side))
			obj->giveUpgrade(u);

	UnicodeString t;
	if (mine == 0 || side == mine)
		t.format(L"%ls: \u0432\u0435\u0436\u0456 \u0431\u0456\u043b\u044f \u0432\u043e\u0440\u0456\u0442 \u0431\u2019\u044e\u0442\u044c \u043f\u043e 6 \u0440\u0430\u043a\u0435\u0442", player->getPlayerDisplayName().str());
	else
		t = UnicodeString(L"\u0412\u043e\u0440\u043e\u0436\u0456 \u0432\u0435\u0436\u0456 \u0431\u0456\u043b\u044f \u0432\u043e\u0440\u0456\u0442 \u0442\u0435\u043f\u0435\u0440 \u0431\u2019\u044e\u0442\u044c \u043f\u043e 6 \u0440\u0430\u043a\u0435\u0442");
	UAFeed_say(mine == 0 ? UAFEED_NOTE : side == mine ? UAFEED_GOOD : UAFEED_BAD, TRUE, t);
}

void UASalvo_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame < BOT_FROM || frame % BOT_LOOK != 11)
		return;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (!p || p->getPlayerType() != PLAYER_COMPUTER || !p->isPlayerActive() || (Int)p->getMoney()->countMoney() < UASALVO_PRICE + BOT_SPARE)
			continue;
		if (UASalvo_state(p) != UASALVO_FOR_SALE || (p->uaGetAI() && !UAOtaman::maySpend(*p->uaGetAI(), UASALVO_PRICE)))
			continue;
		UASalvo_buy(p);
	}
}
