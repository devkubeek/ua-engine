// UA build: the electronic warfare jammer («РЕБ») of the Rubizh shop, see UAJammer.h. Bought like the cage: the buyer points
// at a place, his machines and those of his friends inside the circle get jammers, at most UAJAMMER_TANKS per purchase.
// Game logic: runs the same way on every computer. W3DModelDraw.cpp puts the antennas on the machine,
// Weapon.cpp (drones that are units) and MissileAIUpdate.cpp (drones that fly as projectiles) ask UAJammer_misses.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <vector>

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Eva.h"
#include "GameClient/UALang.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UAJammer.h"
#include "GameLogic/UAHelp.h"
#include "GameLogic/UAOtaman.h"

namespace
{
	const Real CIRCLE = 90.0f;				// RadiusCursorRadius of SpecialPowerUAJammer
	// the drones a jammer works against. The Shahed is not here: it flies to a place and no radio leads it there.
	const struct { const char *name; Int chance; } DRONES[] =
	{
		{ "UA_FpvDrone", UAJAMMER_STRONG }, { "UA_DrnFPV", UAJAMMER_STRONG }, { "RF_FpvDrone", UAJAMMER_STRONG }, { "IN_FpvDrone", UAJAMMER_STRONG },
		{ "CN_SwarmDrone", UAJAMMER_WEAK }, { "RF_Lancet", UAJAMMER_WEAK }, { "IN_Ababil", UAJAMMER_WEAK }, { "IL_Harop", UAJAMMER_WEAK }, { "KP_Target", UAJAMMER_WEAK },
	};
	const UnsignedInt BOT_EVERY = 12 * LOGICFRAMES_PER_SECOND, BOT_KEEPS = 2500;

	Bool isTank( const Object *obj )
	{
		return obj && obj->isKindOf(KINDOF_VEHICLE) && !obj->isKindOf(KINDOF_AIRCRAFT) && !obj->isKindOf(KINDOF_DRONE) && !obj->isKindOf(KINDOF_DOZER)
			&& !obj->isKindOf(KINDOF_HARVESTER) && obj->getCrusherLevel() >= 1 && obj->getAIUpdateInterface() && !obj->isEffectivelyDead()
			&& !obj->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION);
	}

	/// his own machine, or one of a friend
	Bool isFriendly( const Player *player, const Object *obj )
	{
		const Player *owner = obj->getControllingPlayer();
		return owner && (owner == player || (UAHud_side(player) != 0 && UAHud_side(owner) == UAHud_side(player)));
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

Bool UAJammer_isPower( const SpecialPowerTemplate *power )
{
	return power && power->getName() == "SpecialPowerUAJammer";
}

Bool UAJammer_fits( const Object *obj )
{
	return isTank(obj) && !obj->uaHasJammer();
}

void UAJammer_buy( Player *player, const Coord3D *where )
{
	if (!player || !where)
		return;
	const Bool mine = player->isLocalPlayer();
	Money *money = player->getMoney();
	// not more than UAJAMMER_TANKS at once: his own first, then those of his friends, next to the middle of the circle
	struct Near { Bool own; Real away; Object *tank; };
	std::vector<Near> tanks;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!UAJammer_fits(obj) || !isFriendly(player, obj))
			continue;
		const Real dx = obj->getPosition()->x - where->x, dy = obj->getPosition()->y - where->y;
		if (dx * dx + dy * dy > CIRCLE * CIRCLE)
			continue;
		tanks.push_back(Near{ obj->getControllingPlayer() == player, dx * dx + dy * dy, obj });
	}
	std::sort(tanks.begin(), tanks.end(), []( const Near& a, const Near& b ) { return a.own != b.own ? a.own : a.away != b.away ? a.away < b.away : a.tank->getID() < b.tank->getID(); });
	const Int found = min((Int)tanks.size(), (Int)UAJAMMER_TANKS);
	Int bought = 0;
	for (Int k = 0; k < found; ++k)
	{
		Object *obj = tanks[k].tank;
		if (money->countMoney() < UAJAMMER_PRICE)
			break;
		money->withdraw(UAJAMMER_PRICE);
		obj->uaSetJammer(TRUE);
		UAHelp_gave(player, obj, UAHELP_JAMMER);
		++bought;
		if (!mine && obj->getControllingPlayer()->isLocalPlayer())
			say(obj, UA_T(L"\u0414\u0440\u0443\u0433 \u0434\u0430\u0432 \u0420\u0415\u0411", L"Jammer from a friend"), GameMakeColor(140, 214, 104, 255));
		else if (mine)
			say(obj, UA_T(L"\u0420\u0415\u0411 \u0443\u0432\u0456\u043c\u043a\u043d\u0435\u043d\u043e", L"Jammer switched on"), GameMakeColor(130, 200, 255, 255));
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
		TheInGameUI->message(UnicodeString(UA_T(L"\u041d\u0430\u0432\u0435\u0434\u0438 \u043a\u043e\u043b\u043e \u043d\u0430 \u0441\u0432\u0456\u0439 \u0442\u0430\u043d\u043a \u0430\u0431\u043e \u0442\u0430\u043d\u043a \u0434\u0440\u0443\u0433\u0430 \u0431\u0435\u0437 \u0420\u0415\u0411", L"Point the circle at your own or a friend\u2019s tank without a jammer")));
}

Bool UAJammer_isDrone( const ThingTemplate *kind )
{
	for (const auto& d : DRONES)
		if (kind && kind->getName() == d.name)
			return TRUE;
	return FALSE;
}

Int UAJammer_chance( const ThingTemplate *drone, const Object *victim )
{
	if (!drone || !victim || !victim->uaHasJammer() || victim->isEffectivelyDead())
		return 0;
	for (const auto& d : DRONES)
		if (drone->getName() == d.name)
			return d.chance;
	return 0;
}

Bool UAJammer_misses( const ThingTemplate *drone, const Object *victim, const Coord3D *from, Real blastRadius, Coord3D *beside )
{
	const Int chance = UAJammer_chance(drone, victim);
	if (chance <= 0 || !from || !beside)
		return FALSE;
	const Int roll = GameLogicRandomValue(1, 100);
	// game logic: in a network match both computers must print the same lines
	fprintf(stderr, "[REB] frame %u %s on %s %u: roll %d of %d, %s\n", TheGameLogic->getFrame(), drone->getName().str(),
		victim->getTemplate()->getName().str(), (UnsignedInt)victim->getID(), roll, chance, roll <= chance ? "miss" : "hit");
	if (roll > chance)
		return FALSE;
	UAHelp_worked(victim, UAHELP_JAMMER);
	// to the left or to the right of the way the drone came, far enough that the blast does not reach the machine
	const Real away = victim->getGeometryInfo().getBoundingCircleRadius() + blastRadius + 6.0f;
	const Real dx = victim->getPosition()->x - from->x, dy = victim->getPosition()->y - from->y;
	const Real len = sqrtf(dx * dx + dy * dy);
	const Real turn = GameLogicRandomValue(0, 1) ? 1.0f : -1.0f;
	beside->x = victim->getPosition()->x + (len > 1.0f ? -dy / len : 1.0f) * away * turn;
	beside->y = victim->getPosition()->y + (len > 1.0f ? dx / len : 0.0f) * away * turn;
	beside->z = TheTerrainLogic->getLayerHeight(beside->x, beside->y, victim->getLayer());
	return TRUE;
}

void UAJammer_say( const Object *victim )
{
	if (victim && victim->getControllingPlayer() && victim->getControllingPlayer()->isLocalPlayer())
		say(victim, UA_T(L"\u0420\u0415\u0411: \u0434\u0440\u043e\u043d \u0437\u0431\u0438\u0442\u043e \u0437 \u043a\u0443\u0440\u0441\u0443", L"Jammer: a drone was thrown off course"), GameMakeColor(130, 200, 255, 255));
}

void UAJammer_logicUpdate()
{
	if (TheGameLogic->getFrame() % BOT_EVERY != BOT_EVERY / 2)
		return;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *player = ThePlayerList->getNthPlayer(i);
		if (!player || player->getPlayerType() != PLAYER_COMPUTER || UAHud_side(player) == 0 || player->getMoney()->countMoney() < BOT_KEEPS + UAJAMMER_PRICE
			|| (player->uaGetAI() && !UAOtaman::maySpend(*player->uaGetAI(), UAJAMMER_PRICE)))
			continue;
		Object *best = nullptr;		// a tank of its own, else one of a friend
		for (Object *obj = TheGameLogic->getFirstObject(); obj && !(best && best->getControllingPlayer() == player); obj = obj->getNextObject())
			if (UAJammer_fits(obj) && (!best || obj->getControllingPlayer() == player) && isFriendly(player, obj))		// whose it is takes longest to find out
				best = obj;
		if (best)
		{
			player->getMoney()->withdraw(UAJAMMER_PRICE);
			best->uaSetJammer(TRUE);
			UAHelp_gave(player, best, UAHELP_JAMMER);
		}
	}
}
