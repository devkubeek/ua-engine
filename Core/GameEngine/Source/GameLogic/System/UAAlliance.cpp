// UA build, Rubizh map: the army of NATO lives on contributions. Its command center pays every 12 s (AutoDepositUpdate, added by
// the map.ini of Rubizh): percent x (20 + 5 x points). Points are the captured places that the whole side holds, six at most.
// Read only from the state of the match, so it is the same on every computer. The numbers are explained in tools/nato/README.md.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/ControlBar.h"
#include "GameClient/GameText.h"
#include "GameClient/UAHud.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/UAAlliance.h"
#include "GameLogic/UAOtaman.h"

namespace
{
	const char *const ARMY = "FactionAmericaAirForceGeneral";
	const char *const HOME = "AirF_AmericaCommandCenter";
	const char *const DERRICK = "UA_TwDerrick";
	const char *const CORNERS[] = { "RzCrRW", "RzCrPW", "RzCrRE", "RzCrPE" };
	const Int TENTHS = 20;						///< 2 percent from the first second
	const Int ALWAYS = 20, EACH = 5;	///< dollars of one payment for one percent: always, and for each point
	const Int MOST_POINTS = 6;
	const Int PAYMENTS = 5;						///< payments a minute, DepositTiming = 12000

	struct Step { const char *upgrade; Int tenths; Int minute; Int spare; const char *now; };	///< spare: what a bot keeps for its army
	const Step STEPS[] = { { "NT_Upgrade_Pledge35", 35, 3, 1500, "CONTROLBAR:NT_PledgeNow35" }, { "NT_Upgrade_Pledge50", 50, 8, 2000, "CONTROLBAR:NT_PledgeNow50" } };	///< one after another

	Bool isArmy( const Player *p ) { return p && p->getPlayerTemplate() && p->getPlayerTemplate()->getName() == ARMY; }

	Bool stands( const Object *obj )
	{
		return !obj->isEffectivelyDead() && !obj->isDestroyed() && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !obj->testStatus(OBJECT_STATUS_SOLD);
	}

	/// how many steps of the contributions this player has
	Int stepsOf( const Player *p )
	{
		Int n = 0;
		for (Int i = 0; i < (Int)ARRAY_SIZE(STEPS); ++i)
		{
			const UpgradeTemplate *u = TheUpgradeCenter ? TheUpgradeCenter->findUpgrade(STEPS[i].upgrade) : nullptr;
			if (u && p->hasUpgradeComplete(u))
				n = i + 1;
		}
		return n;
	}

	/// the captured places of a side, also those of its allies
	Int pointsOf( Int side )
	{
		if (side == 0)
			return 0;
		Int n = 0;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->getTemplate()->getName() == DERRICK && stands(obj) && UAHud_sideOfObject(obj) == side)
				++n;
		for (const char *name : CORNERS)
		{
			const Object *obj = TheScriptEngine->getUnitNamed(name);
			if (obj && stands(obj) && UAHud_sideOfObject(obj) == side)
				++n;
		}
		return n;
	}

	/// the one command center of a player that earns: the oldest that stands
	Object *payingHome( const Player *p )
	{
		Object *home = nullptr;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->getControllingPlayer() == p && obj->getTemplate()->getName() == HOME && stands(obj) && (!home || obj->getID() < home->getID()))
				home = obj;
		return home;
	}

	Int payment( const Player *p, Int points )
	{
		const Int steps = stepsOf(p);
		return (steps ? STEPS[steps - 1].tenths : TENTHS) * (ALWAYS + EACH * min(points, MOST_POINTS)) / 10;
	}
}

//-------------------------------------------------------------------------------------------------
Bool UAAlliance_boost( const Object *obj, Int base, Int *boost )
{
	if (!obj || obj->getTemplate()->getName() != HOME)
		return FALSE;
	const Player *p = obj->getControllingPlayer();
	*boost = (isArmy(p) && payingHome(p) == obj ? payment(p, pointsOf(UAHud_side(p))) : 0) - base;		// a second one or a captured one earns nothing
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void UAAlliance_logicUpdate()
{
	const UnsignedInt LOOK = 5 * LOGICFRAMES_PER_SECOND;
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame % LOOK != 11 || !TheUpgradeCenter || !ThePlayerList)
		return;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (!isArmy(p) || p->getPlayerType() != PLAYER_COMPUTER || UAHud_side(p) == 0)
			continue;
		const Int done = stepsOf(p);
		if (done >= (Int)ARRAY_SIZE(STEPS) || frame < (UnsignedInt)(STEPS[done].minute * 60 * LOGICFRAMES_PER_SECOND))
			continue;
		const UpgradeTemplate *u = TheUpgradeCenter->findUpgrade(STEPS[done].upgrade);
		Object *home = u ? payingHome(p) : nullptr;
		ProductionUpdateInterface *shop = home ? home->getProductionUpdateInterface() : nullptr;
		if (!shop || shop->firstProduction() || p->hasUpgradeInProduction(u))
			continue;
		const Int cost = u->calcCostToBuild(p);
		if ((Int)p->getMoney()->countMoney() >= cost + STEPS[done].spare && (!p->uaGetAI() || UAOtaman::maySpend(*p->uaGetAI(), cost)))
			shop->queueUpgrade(u);
	}
}

//-------------------------------------------------------------------------------------------------
void UAAlliance_describe( const CommandButton *button, UnicodeString& text )
{
	const UpgradeTemplate *u = button ? button->getUpgradeTemplate() : nullptr;
	const Player *p = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!u || !isArmy(p) || UAHud_side(p) == 0)
		return;
	Bool mine = FALSE;
	for (const Step& s : STEPS)
		mine = mine || u->getUpgradeName() == s.upgrade;
	if (!mine)
		return;
	const Int steps = stepsOf(p), points = pointsOf(UAHud_side(p));
	UnicodeString now;
	now.format(TheGameText->fetch(steps ? STEPS[steps - 1].now : "CONTROLBAR:NT_PledgeNow20"), points, payingHome(p) ? payment(p, points) * PAYMENTS : 0);
	text.concat(L"\n\n");
	text.concat(now);
}
