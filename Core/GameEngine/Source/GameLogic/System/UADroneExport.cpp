// UA build: «Завод дронів». The base income is AutoDepositUpdate in the INI ($60 every 12 s = $300 a minute).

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
	const Kind KINDS[] = { { "Upgrade_UADronesFPV", 45 }, { "Upgrade_UADronesNight", 70 }, { "Upgrade_UADronesFar", 110 } };	///< one after another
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

Bool UADroneExport_waits( const Object *obj )
{
	if (!obj || obj->getTemplate()->getName() != BUILDING)
		return FALSE;
	const ProductionUpdateInterface *shop = const_cast<Object *>(obj)->getProductionUpdateInterface();
	const ProductionEntry *work = shop ? shop->firstProduction() : nullptr;
	return work && work->getProductionType() == PRODUCTION_UNIT;		// upgrades of the export itself do not stop it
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
		if (!p || p->getPlayerType() != PLAYER_COMPUTER)
			continue;
		if (p->uaGetAI())
			UAOtaman::robots(*p->uaGetAI(), obj);
		if (!shop || shop->firstProduction())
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
