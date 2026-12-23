// UA build: the cage against drones, sold in the Rubizh shop. The buyer points at a place, his tanks inside the circle get cages.
// At most UACAGE_TANKS per purchase.
// Game logic: runs the same way on every computer. W3DModelDraw.cpp puts the cage on the turret.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <vector>

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Eva.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/UACage.h"

namespace
{
	const Real CIRCLE = 90.0f;				// RadiusCursorRadius of SpecialPowerUACage
	const Real ARMOUR = 1.5f, SPEED = 0.9f;
	const UnsignedInt BOT_EVERY = 12 * LOGICFRAMES_PER_SECOND, BOT_KEEPS = 2500;

	Bool isTank( const Object *obj )
	{
		return obj && obj->isKindOf(KINDOF_VEHICLE) && !obj->isKindOf(KINDOF_AIRCRAFT) && !obj->isKindOf(KINDOF_DRONE) && !obj->isKindOf(KINDOF_DOZER)
			&& !obj->isKindOf(KINDOF_HARVESTER) && obj->getCrusherLevel() >= 1 && obj->getAIUpdateInterface() && !obj->isEffectivelyDead()
			&& !obj->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION);
	}

	void say( const Object *obj, const WideChar *text, Color color )
	{
		if (!TheInGameUI)
			return;
		Coord3D pos = *obj->getPosition();
		pos.z += 22.0f;
		TheInGameUI->addFloatingText(UnicodeString(text), &pos, color);
	}
}

Bool UACage_isPower( const SpecialPowerTemplate *power )
{
	return power && power->getName() == "SpecialPowerUACage";
}

Bool UACage_fits( const Object *obj )
{
	return isTank(obj) && !obj->uaHasCage();
}

void UACage_buy( Player *player, const Coord3D *where )
{
	if (!player || !where)
		return;
	const Bool mine = player->isLocalPlayer();
	Money *money = player->getMoney();
	// not more than UACAGE_TANKS at once: those next to the middle of the circle
	struct Near { Real away; Object *tank; };
	std::vector<Near> tanks;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getControllingPlayer() != player || !UACage_fits(obj))
			continue;
		const Real dx = obj->getPosition()->x - where->x, dy = obj->getPosition()->y - where->y;
		if (dx * dx + dy * dy > CIRCLE * CIRCLE)
			continue;
		tanks.push_back(Near{ dx * dx + dy * dy, obj });
	}
	std::sort(tanks.begin(), tanks.end(), []( const Near& a, const Near& b ) { return a.away != b.away ? a.away < b.away : a.tank->getID() < b.tank->getID(); });
	const Int found = min((Int)tanks.size(), (Int)UACAGE_TANKS);
	Int bought = 0;
	for (Int k = 0; k < found; ++k)
	{
		Object *obj = tanks[k].tank;
		if (money->countMoney() < UACAGE_PRICE)
			break;
		money->withdraw(UACAGE_PRICE);
		obj->uaSetCage(TRUE);
		++bought;
		if (mine)
			say(obj, L"\u0413\u0440\u0438\u043b\u044c: +50% \u0431\u0440\u043e\u043d\u0456", GameMakeColor(242, 181, 58, 255));
	}
	if (bought)
		UAFeed_bought(player);
	if (!mine || bought)
		return;
	if (found)
	{
		if (TheEva)
			TheEva->setShouldPlay(EVA_InsufficientFunds);
		if (TheInGameUI)
			TheInGameUI->message("GUI:NotEnoughMoneyToBuild");
	}
	else if (TheInGameUI)
		TheInGameUI->message(UnicodeString(L"\u041d\u0430\u0432\u0435\u0434\u0438 \u043a\u043e\u043b\u043e \u043d\u0430 \u0441\u0432\u0456\u0439 \u0442\u0430\u043d\u043a \u0431\u0435\u0437 \u0433\u0440\u0438\u043b\u044f"));
}

Real UACage_damage( const Object *obj, Real amount )
{
	return obj->uaHasCage() && amount > 0.0f ? amount / ARMOUR : amount;
}

Real UACage_speed( const Object *obj )
{
	return obj->uaHasCage() ? SPEED : 1.0f;
}

void UACage_logicUpdate()
{
	if (TheGameLogic->getFrame() % BOT_EVERY != BOT_EVERY / 2)
		return;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *player = ThePlayerList->getNthPlayer(i);
		if (!player || player->getPlayerType() != PLAYER_COMPUTER || UAHud_side(player) == 0 || player->getMoney()->countMoney() < BOT_KEEPS + UACAGE_PRICE)
			continue;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->getControllingPlayer() == player && UACage_fits(obj))
			{
				player->getMoney()->withdraw(UACAGE_PRICE);
				obj->uaSetCage(TRUE);
				break;
			}
	}
}
