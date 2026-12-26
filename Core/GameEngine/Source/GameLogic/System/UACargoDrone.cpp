// UA build: the cargo drone, see UACargoDrone.h. Price, load and speed are in the INI (UA_CargoDrone.ini).

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/BuildAssistant.h"
#include "GameClient/Drawable.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UACargoDrone.h"
#include "GameLogic/UAOtaman.h"

namespace
{
	const char *DRONE = "UA_CargoDrone", *PICKUP = "UA_SupplyPickup";
	const char *HOMES[] = { "Chem_GLASupplyStash", "UkraineSupplyCenter" };
	const Real CRUISE = 62.0f;			///< height of the flight, as PreferredHeight in the INI
	const Real CLIMB = 1.0f;			///< up or down in one frame
	const Real OVER_CRATES = 4.0f;		///< the gap between a pile of crates and the drone that loads there

	Bool isHome( const Object *obj )
	{
		for (const char *name : HOMES)
			if (obj->getTemplate()->getName() == name)
				return TRUE;
		return FALSE;
	}

	/// between the entry of a dock and its exit; the docking code sets this mark itself, never the picture
	Bool isDocking( const Object *drone )
	{
		const Drawable *draw = drone->getDrawable();
		return draw && draw->getModelConditionFlags().test(MODELCONDITION_DOCKING);
	}
}

Bool UACargoDrone_isPlan( const ThingTemplate *plan )
{
	return plan && plan->getName() == DRONE;
}

Bool UACargoDrone_is( const Object *obj )
{
	return obj && UACargoDrone_isPlan(obj->getTemplate());
}

Bool UACargoDrone_pad( const Object *dock, Coord3D *at )
{
	if (!dock || !at || !isHome(dock))
		return FALSE;
	// without the bone (older model): the middle of the roof
	Coord3D spot;
	spot.set(0.0f, 0.0f, dock->getGeometryInfo().getMaxHeightAbovePosition());
	Coord3D bone;
	bone.zero();
	const Drawable *draw = dock->getDrawable();
	if (draw && draw->getPristineBonePositions("DRONEPAD", 0, &bone, nullptr, 1) > 0)
		spot = bone;
	dock->convertBonePosToWorldPos(&spot, nullptr, at, nullptr);
	return TRUE;
}

Bool UACargoDrone_mayEnter( const Object *dock, const Object *drone )
{
	const Real reach = sqr(dock->getGeometryInfo().getBoundingCircleRadius() + 12.0f);
	for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj == drone || !UACargoDrone_is(obj) || obj->isEffectivelyDead() || !isDocking(obj))
			continue;
		const Real dx = obj->getPosition()->x - dock->getPosition()->x, dy = obj->getPosition()->y - dock->getPosition()->y;
		if (dx * dx + dy * dy < reach)
			return FALSE;
	}
	return TRUE;
}

void UACargoDrone_fly( Object *drone )
{
	AIUpdateInterface *ai = drone->getAIUpdateInterface();
	Locomotor *way = ai ? ai->getCurLocomotor() : nullptr;
	if (!way)
		return;
	Real height = CRUISE;
	const Object *dock = isDocking(drone) ? ai->getGoalObject() : nullptr;
	if (dock)
	{
		const Real ground = TheTerrainLogic->getGroundHeight(drone->getPosition()->x, drone->getPosition()->y);
		Coord3D pad;
		if (UACargoDrone_pad(dock, &pad))
			height = pad.z - ground;
		else
			height = dock->getPosition()->z + dock->getGeometryInfo().getMaxHeightAbovePosition() + OVER_CRATES - ground;
		height = max(1.0f, min(height, CRUISE));
	}
	// a little every frame, so that it sinks and climbs evenly
	const Real now = way->getPreferredHeight();
	if (now != height)
		way->setPreferredHeight(now < height ? min(height, now + CLIMB) : max(height, now - CLIMB));
}

void UACargoDrone_logicUpdate()
{
	const UnsignedInt SECOND = LOGICFRAMES_PER_SECOND, frame = TheGameLogic->getFrame();
	if (frame % (10 * SECOND) != 17 || frame < 4 * 60 * SECOND)
		return;
	const ThingTemplate *plan = TheThingFactory->findTemplate(DRONE, FALSE);
	if (!plan)
		return;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		AIPlayer *ai = p && p->getPlayerType() == PLAYER_COMPUTER ? p->uaGetAI() : nullptr;
		if (!ai)
			continue;
		Int drones = 0, pickups = 0;
		Object *home = nullptr;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->getControllingPlayer() != p || obj->isEffectivelyDead())
				continue;
			if (UACargoDrone_is(obj))
				++drones;
			else if (obj->getTemplate()->getName() == PICKUP)
				++pickups;
			else if (!home && isHome(obj) && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !obj->testStatus(OBJECT_STATUS_SOLD))
				home = obj;
		}
		// pickups first: a drone comes on top of them, never in their place
		const Int most = ai->getAIDifficulty() == DIFFICULTY_HARD ? 2 : 1;
		ProductionUpdateInterface *shop = home ? home->getProductionUpdateInterface() : nullptr;
		if (!shop || shop->firstProduction() || drones >= most || pickups < 2 + drones || TheBuildAssistant->canMakeUnit(home, plan) != CANMAKE_OK)
			continue;
		const Int cost = plan->calcCostToBuild(p);
		if ((Int)p->getMoney()->countMoney() >= cost + 800 && UAOtaman::maySpend(*ai, cost))
			shop->queueCreateUnit(plan, shop->requestUniqueUnitID());
	}
}
