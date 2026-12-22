// UA build: «Експорт дронів». The base income is AutoDepositUpdate in the INI ($40 every 12 s = $200 a minute).

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/UADroneExport.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/UAOtaman.h"

namespace
{
	const char *BUILDING = "Ukraine_NewsTent";
	struct Kind { const char *upgrade; Int boost; };
	const Kind KINDS[] = { { "Upgrade_UADronesFPV", 30 }, { "Upgrade_UADronesNight", 50 }, { "Upgrade_UADronesFar", 80 } };	///< one after another
	const Int SPARE = 1500;			///< what a bot keeps for its army
}

Int UADroneExport_boost( const Object *obj )
{
	if (!obj || obj->getTemplate()->getName() != BUILDING)
		return -1;
	Int sum = 0;
	for (const Kind& k : KINDS)
	{
		const UpgradeTemplate *u = TheUpgradeCenter->findUpgrade(k.upgrade);
		if (u && obj->hasUpgrade(u))
			sum += k.boost;
	}
	return sum;
}

void UADroneExport_logicUpdate()
{
	const UnsignedInt LOOK = 5 * LOGICFRAMES_PER_SECOND;
	if (TheGameLogic->getFrame() % LOOK != 7 || !TheUpgradeCenter)
		return;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getTemplate()->getName() != BUILDING || obj->isEffectivelyDead() || obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->testStatus(OBJECT_STATUS_SOLD))
			continue;
		Player *p = obj->getControllingPlayer();
		ProductionUpdateInterface *shop = obj->getProductionUpdateInterface();
		if (!p || p->getPlayerType() != PLAYER_COMPUTER || !shop || shop->firstProduction())
			continue;
		for (const Kind& k : KINDS)
		{
			const UpgradeTemplate *u = TheUpgradeCenter->findUpgrade(k.upgrade);
			if (!u || obj->hasUpgrade(u))
				continue;
			if ((Int)p->getMoney()->countMoney() >= u->calcCostToBuild(p) + SPARE && (!p->uaGetAI() || UAOtaman::maySpend(*p->uaGetAI(), u->calcCostToBuild(p))))
				shop->queueUpgrade(u);
			break;
		}
	}
}
