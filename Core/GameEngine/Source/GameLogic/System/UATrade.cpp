// UA build, Rubizh map: how Russia, Iran and Israel earn, and the two buttons that belong to it.
// Russia: a terminal sells more oil with every place its side holds, and nothing while it is badly damaged. Mobilisation: assault soldiers
// for nothing, one a second out of every barracks. Iran: closing the strait doubles its own oil for a minute and halves the derricks of
// the enemies; it opens at once when the last Iranian oil centre is gone. Israel: arms sales grow with the worth of enemy machines,
// drones and missiles that this player has destroyed.
// Read only from the state of the match, so it is the same on every computer. The numbers are explained in tools/trade/README.md.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/SpecialPower.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/ControlBar.h"
#include "GameClient/GameText.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/UAOtaman.h"
#include "GameLogic/UATrade.h"

namespace
{
	const char *const RUSSIA = "FactionChinaTankGeneral";
	const char *const IRAN = "FactionGLADemolitionGeneral";
	const char *const ISRAEL = "FactionAmericaSuperWeaponGeneral";

	const char *const DERRICK = "UA_TwDerrick";
	const char *const CORNERS[] = { "RzCrRW", "RzCrPW", "RzCrRE", "RzCrPE" };
	const Int MOST_POINTS = 6;
	const UnsignedInt SECOND = LOGICFRAMES_PER_SECOND, MINUTE = 60 * LOGICFRAMES_PER_SECOND;

	// Russia. DepositTiming = 10000, six payments a minute
	const char *const TERMINAL = "Tank_ChinaInternetCenter";
	const char *const RUSSIAN_HOME = "RU_RussianCommandCenter";
	const char *const RUSSIAN_BARRACKS = "RU_Barracks";
	const char *const RECRUIT = "Russia_Soldier";
	const char *const MOBILISE = "RF_SuperweaponMobilisation";
	const Int TERMINAL_PAYS = 50, TERMINAL_POINT = 10, TERMINAL_PAYMENTS = 6;
	const Real TERMINAL_BURNS = 0.6f;							///< below this part of its health it sells nothing
	const Int RECRUITS = 4, RECRUITS_EACH = 2, MOST_BARRACKS = 3, MOST_RECRUITS = 40;		///< always, for each barracks; no more than so many alive

	// Iran. DepositTiming = 12000, five payments a minute
	const char *const OIL = "BaathIraqOilSupply";
	const char *const IRANIAN_HOME = "BaathIraqcommandcenter";
	const char *const STRAIT = "IN_SuperweaponStrait";
	const char *const FLEET = "IN_Upgrade_ShadowFleet";
	const Int OIL_PAYS = 100, OIL_FLEET = 140, OIL_PAYMENTS = 5, MOST_OIL = 4;
	const UnsignedInt CLOSED = MINUTE;

	// Israel. DepositTiming = 12000
	const char *const WAR_ROOM = "SupW_AmericaStrategyCenter";
	const char *const EXPORT = "IL_Upgrade_ArmsExport";
	const Int ROCKET = 100, SMALL_ROCKET = 25;					///< worth of a missile shot down: it has no price of its own
	struct Level { Int record; Int pays; };
	const Level LEVELS[] = { { 0, 50 }, { 5000, 80 }, { 12000, 120 }, { 25000, 170 }, { 45000, 220 } };
	const Int EXPORT_PAYMENTS = 5;

	/// what a bot buys by itself: not before this minute, and only when "spare" stays for its army
	struct Wish { const char *army; const char *shop; const char *upgrade; Int minute; Int spare; };
	const Wish WISHES[] = { { IRAN, OIL, FLEET, 6, 2000 }, { ISRAEL, WAR_ROOM, EXPORT, 6, 2000 } };
	const UnsignedInt BOT_LOOK = 5 * SECOND;

	struct State { Int recruits; UnsignedInt strait; Int record; };	///< still to come; closed until this frame, 0 = open; worth destroyed
	State s_state[MAX_PLAYER_COUNT] = {};

	Bool isArmy( const Player *p, const char *army ) { return p && p->getPlayerTemplate() && p->getPlayerTemplate()->getName() == army; }
	Bool isNamed( const Object *obj, const char *name ) { return obj->getTemplate()->getName() == name; }

	Bool stands( const Object *obj )
	{
		return !obj->isEffectivelyDead() && !obj->isDestroyed() && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !obj->testStatus(OBJECT_STATUS_SOLD);
	}

	Int countOf( const Player *p, const char *name )
	{
		Int n = 0;
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			n += obj->getControllingPlayer() == p && isNamed(obj, name) && stands(obj);
		return n;
	}

	/// derricks and corners that a side holds, also those of allies
	Int pointsOf( Int side )
	{
		Int n = 0;
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			n += isNamed(obj, DERRICK) && stands(obj) && UAHud_sideOfObject(obj) == side;
		for (const char *name : CORNERS)
		{
			const Object *obj = TheScriptEngine->getUnitNamed(name);
			n += obj && stands(obj) && UAHud_sideOfObject(obj) == side;
		}
		return min(n, MOST_POINTS);
	}

	Bool has( const Player *p, const char *upgrade )
	{
		const UpgradeTemplate *u = TheUpgradeCenter ? TheUpgradeCenter->findUpgrade(upgrade) : nullptr;
		return u && p->hasUpgradeComplete(u);
	}

	Bool isBurning( const Object *obj )
	{
		const BodyModuleInterface *body = obj->getBodyModule();
		return body && body->getHealth() < body->getMaxHealth() * TERMINAL_BURNS;
	}

	Int terminalPays( Int points ) { return TERMINAL_PAYS + TERMINAL_POINT * points; }

	/// is a derrick of this side cut off by an Iranian player of the other one
	Bool isCutOff( Int side )
	{
		for (Int i = 0; side != 0 && i < ThePlayerList->getPlayerCount(); ++i)
		{
			const Player *p = ThePlayerList->getNthPlayer(i);
			if (isArmy(p, IRAN) && UAHud_side(p) == 3 - side && s_state[p->getPlayerIndex()].strait != 0)
				return TRUE;
		}
		return FALSE;
	}

	/// only the oldest oil centres earn: a captured fifth one does not
	Int oilPays( const Player *p, const Object *centre = nullptr )
	{
		Int older = 0;
		for (const Object *obj = TheGameLogic->getFirstObject(); centre && obj; obj = obj->getNextObject())
			older += obj->getControllingPlayer() == p && isNamed(obj, OIL) && stands(obj) && obj->getID() < centre->getID();
		return older >= MOST_OIL ? 0 : has(p, FLEET) ? OIL_FLEET : OIL_PAYS;
	}

	Int levelOf( Int record )
	{
		Int n = 0;
		for (Int i = 1; i < (Int)ARRAY_SIZE(LEVELS); ++i)
			if (record >= LEVELS[i].record)
				n = i;
		return n;
	}

	Int recruitsOf( const Player *p )
	{
		return RECRUITS + RECRUITS_EACH * min(countOf(p, RUSSIAN_BARRACKS), MOST_BARRACKS);
	}

	void say( UAFeedKind kind, const char *label, Int number )
	{
		UnicodeString t;
		t.format(TheGameText->fetch(label), number);
		UAFeed_say(kind, TRUE, t);
	}

	/// one text for the player, one for the enemies; friends see nothing
	void tell( const Player *p, UAFeedKind mine, const char *own, UAFeedKind theirs, const char *enemy, Int number )
	{
		const Player *me = ThePlayerList->getLocalPlayer();
		if (me == p)
			say(mine, own, number);
		else if (enemy && me && UAHud_side(me) == 3 - UAHud_side(p))
			say(theirs, enemy, number);
	}

	/// one soldier walks out of each barracks (at most "left"), out of the command centre when there is none. How many are done with
	Int sendRecruits( Player *p, Int left )
	{
		const ThingTemplate *man = TheThingFactory->findTemplate(RECRUIT);
		if (!man)
			return left;
		Object *doors[MOST_BARRACKS] = {}, *home = nullptr;
		Int count = 0, alive = 0;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->getControllingPlayer() != p)
				continue;
			if (obj->isKindOf(KINDOF_INFANTRY))
				alive += !obj->isEffectivelyDead() && man->isEquivalentTo(obj->getTemplate());
			else if (count < MOST_BARRACKS && isNamed(obj, RUSSIAN_BARRACKS) && stands(obj))
				doors[count++] = obj;
			else if (!home && isNamed(obj, RUSSIAN_HOME) && stands(obj))
				home = obj;
		}
		if (count == 0 && home)
			doors[count++] = home;
		if (count == 0 || alive >= MOST_RECRUITS)
			return left;													// nowhere to come from, or enough of them: the rest is lost
		left = min(left, MOST_RECRUITS - alive);
		Int came = 0;
		for (Int i = 0; i < count && came < left; ++i)
		{
			ExitInterface *exit = doors[i]->getObjectExitInterface();
			const ExitDoorType door = exit ? exit->reserveDoorForExit(man, nullptr) : DOOR_NONE_AVAILABLE;
			if (door == DOOR_NONE_AVAILABLE)
				continue;
			Object *obj = TheThingFactory->newObject(man, p->getDefaultTeam());
			if (!obj)
			{
				exit->unreserveDoorForExit(door);
				continue;
			}
			obj->setProducer(doors[i]);
			exit->exitObjectViaDoor(obj, door);
			++came;
		}
		return came;
	}

	void botTurn( Player *p )
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		const Bool oil = isArmy(p, IRAN) && countOf(p, OIL) > 0;
		const char *button = isArmy(p, RUSSIA) ? MOBILISE : oil ? STRAIT : nullptr;
		const SpecialPowerTemplate *power = button && TheSpecialPowerStore ? TheSpecialPowerStore->findSpecialPowerTemplate(button) : nullptr;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->getControllingPlayer() != p || !stands(obj))
				continue;
			if (power && (isNamed(obj, RUSSIAN_HOME) || isNamed(obj, IRANIAN_HOME)))
			{
				SpecialPowerModuleInterface *module = obj->getSpecialPowerModule(power);
				if (module && module->isReady() && !obj->isDisabled())
				{
					module->doSpecialPower(0);
					return;
				}
			}
			for (const Wish& w : WISHES)
			{
				if (!isArmy(p, w.army) || !isNamed(obj, w.shop) || frame < w.minute * MINUTE)
					continue;
				const UpgradeTemplate *u = TheUpgradeCenter ? TheUpgradeCenter->findUpgrade(w.upgrade) : nullptr;
				ProductionUpdateInterface *shop = obj->getProductionUpdateInterface();
				if (!u || !shop || shop->firstProduction() || p->hasUpgradeComplete(u) || p->hasUpgradeInProduction(u))
					continue;
				const Int cost = u->calcCostToBuild(p);
				if ((Int)p->getMoney()->countMoney() >= cost + w.spare && (!p->uaGetAI() || UAOtaman::maySpend(*p->uaGetAI(), cost)))
				{
					shop->queueUpgrade(u);
					return;
				}
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool UATrade_boost( const Object *obj, Int base, Int *boost )
{
	const Int side = obj ? UAHud_sideOfObject(obj) : 0;
	if (side == 0)
		return FALSE;												// other maps, or nobody's
	const Player *p = obj->getControllingPlayer();
	if (isNamed(obj, DERRICK))
	{
		if (!isCutOff(side))
			return FALSE;
		*boost = -(base / 2);
		return TRUE;
	}
	if (isNamed(obj, TERMINAL))
		*boost = (isArmy(p, RUSSIA) && !isBurning(obj) ? terminalPays(pointsOf(side)) : 0) - base;
	else if (isNamed(obj, OIL))
		*boost = (isArmy(p, IRAN) ? oilPays(p, obj) * (s_state[p->getPlayerIndex()].strait != 0 ? 2 : 1) : 0) - base;
	else if (isNamed(obj, WAR_ROOM))
	{
		// the oldest war room pays, a second one or a captured one does not
		Bool first = isArmy(p, ISRAEL) && has(p, EXPORT);
		for (const Object *o = TheGameLogic->getFirstObject(); first && o; o = o->getNextObject())
			first = !(o->getControllingPlayer() == p && isNamed(o, WAR_ROOM) && stands(o) && o->getID() < obj->getID());
		*boost = (first ? LEVELS[levelOf(s_state[p->getPlayerIndex()].record)].pays : 0) - base;
	}
	else
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void UATrade_killed( const Player *killer, const Object *victim )
{
	if (!isArmy(killer, ISRAEL) || !victim || UAHud_side(killer) == 0 || UAHud_sideOfObject(victim) != 3 - UAHud_side(killer))
		return;
	const Player *owner = victim->getControllingPlayer();
	if (!owner || UAHud_side(owner) == 0)
		return;														// creeps of the lanes prove nothing
	Int worth = 0;
	if (victim->isKindOf(KINDOF_BALLISTIC_MISSILE))
		worth = ROCKET;
	else if (victim->isKindOf(KINDOF_SMALL_MISSILE))
		worth = SMALL_ROCKET;
	else if (victim->isKindOf(KINDOF_VEHICLE) || victim->isKindOf(KINDOF_AIRCRAFT))
		worth = victim->getTemplate()->calcCostToBuild(owner);
	Int& record = s_state[killer->getPlayerIndex()].record;
	const Int before = levelOf(record);
	record += max(0, worth);
	const Int now = levelOf(record);
	if (now > before && has(killer, EXPORT))
		tell(killer, UAFEED_MONEY, "CONTROLBAR:IL_ExportGrows", UAFEED_NOTE, nullptr, LEVELS[now].pays * EXPORT_PAYMENTS);
}

//-------------------------------------------------------------------------------------------------
Bool UATrade_isPower( const SpecialPowerTemplate *power )
{
	return power && (power->getName() == MOBILISE || power->getName() == STRAIT);
}

//-------------------------------------------------------------------------------------------------
void UATrade_use( const Object *home, const SpecialPowerTemplate *power )
{
	const Player *p = home ? home->getControllingPlayer() : nullptr;
	if (!p || UAHud_side(p) == 0)
		return;
	State& state = s_state[p->getPlayerIndex()];
	if (power->getName() == MOBILISE)
	{
		state.recruits = recruitsOf(p);
		tell(p, UAFEED_GOOD, "CONTROLBAR:RF_MobilisationBegins", UAFEED_NOTE, nullptr, state.recruits);
		return;
	}
	if (countOf(p, OIL) == 0)
	{
		tell(p, UAFEED_BAD, "CONTROLBAR:IN_StraitNoOil", UAFEED_NOTE, nullptr, 0);
		return;
	}
	state.strait = TheGameLogic->getFrame() + CLOSED;
	tell(p, UAFEED_MONEY, "CONTROLBAR:IN_StraitClosed", UAFEED_BAD, "CONTROLBAR:IN_StraitWarning", CLOSED / SECOND);
}

//-------------------------------------------------------------------------------------------------
void UATrade_logicUpdate()
{
	if (!ThePlayerList)
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame < 5)
	{
		for (State& state : s_state)
			state = State();
		return;
	}
	if (frame % SECOND != 7)
		return;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		const Bool russia = isArmy(p, RUSSIA), iran = isArmy(p, IRAN);
		if ((!russia && !iran && !isArmy(p, ISRAEL)) || UAHud_side(p) == 0)
			continue;
		State& state = s_state[p->getPlayerIndex()];
		if (russia && state.recruits > 0)
			state.recruits -= sendRecruits(p, state.recruits);			// 0 = every door is busy just now, the rest waits
		if (iran && state.strait != 0 && (frame >= state.strait || countOf(p, OIL) == 0))
		{
			state.strait = 0;
			tell(p, UAFEED_NOTE, "CONTROLBAR:IN_StraitOpen", UAFEED_GOOD, "CONTROLBAR:IN_StraitOpen", 0);
		}
		if (frame % BOT_LOOK < SECOND && p->getPlayerType() == PLAYER_COMPUTER && p->isPlayerActive())
			botTurn(p);
	}
}

//-------------------------------------------------------------------------------------------------
void UATrade_describe( const CommandButton *button, UnicodeString& text )
{
	const Player *p = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	const Int side = p ? UAHud_side(p) : 0;
	if (!button || side == 0)
		return;
	const State& state = s_state[p->getPlayerIndex()];
	const ThingTemplate *thing = button->getThingTemplate();
	UnicodeString now;
	if (isArmy(p, RUSSIA))
	{
		if (button->getSpecialPowerTemplate() && button->getSpecialPowerTemplate()->getName() == MOBILISE)
			now.format(TheGameText->fetch("CONTROLBAR:RF_MobilisationNow"), min(countOf(p, RUSSIAN_BARRACKS), MOST_BARRACKS), recruitsOf(p));
		else if (thing && thing->getName() == TERMINAL)
		{
			const Int points = pointsOf(side);
			now.format(TheGameText->fetch("CONTROLBAR:RF_TerminalNow"), points, terminalPays(points) * TERMINAL_PAYMENTS);
		}
	}
	else if (isArmy(p, IRAN))
	{
		if (button->getSpecialPowerTemplate() && button->getSpecialPowerTemplate()->getName() == STRAIT)
		{
			const Int centres = min(countOf(p, OIL), MOST_OIL);
			now.format(TheGameText->fetch("CONTROLBAR:IN_StraitNow"), centres, centres * oilPays(p) * OIL_PAYMENTS);
		}
	}
	else if (isArmy(p, ISRAEL) && button->getUpgradeTemplate() && button->getUpgradeTemplate()->getUpgradeName() == EXPORT)
	{
		const Int level = levelOf(state.record);
		if (level + 1 < (Int)ARRAY_SIZE(LEVELS))
			now.format(TheGameText->fetch("CONTROLBAR:IL_ExportNow"), state.record, LEVELS[level].pays * EXPORT_PAYMENTS, LEVELS[level + 1].record);
		else
			now.format(TheGameText->fetch("CONTROLBAR:IL_ExportTop"), state.record, LEVELS[level].pays * EXPORT_PAYMENTS);
	}
	if (now.isEmpty())
		return;
	text.concat(L"\n\n");
	text.concat(now);
}
