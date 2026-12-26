// UA build, Rubizh map: the money of North Korea beside its hackers.
// Raid: the cyber centre warns all enemies, WARN later each of them loses a tenth of what is in the purse at that moment, never more than
// EACH for every hacker at work and never the last KEEP dollars. Nobody is robbed twice within SAFE. A centre that is gone or switched off fails.
// Contract: every arms factory (AutoDepositUpdate, added by the map.ini of Rubizh) sells shells, MOST_PLANTS at most.
// Read only from the state of the match, so it is the same on every computer. The numbers are explained in tools/korea/README.md.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/ScoreKeeper.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Eva.h"
#include "GameClient/GameText.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/HackInternetAIUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/UACyber.h"
#include "GameLogic/UAOtaman.h"

namespace
{
	const char *const ARMY = "FactionChinaNukeGeneral";
	const char *const HACKER = "NorthKorea_Hacker";
	const char *const CENTRE = "NorthKorea_InternetCenter";
	const char *const PLANT = "NorthKorea_WarFactory";
	const char *const OFFICE = "Nuke_ChinaSupplyCenter";			///< sells the contract
	const char *const RAID = "KP_SuperweaponCryptoRaid";
	const char *const CONTRACT = "KP_Upgrade_ShellContract";

	const UnsignedInt WARN = 20 * LOGICFRAMES_PER_SECOND, SAFE = 180 * LOGICFRAMES_PER_SECOND;
	const Int PERCENT = 10, EACH = 100, MOST_HACKERS = 10, KEEP = 1000;
	const Int PLANT_PAYS = 50, MOST_PLANTS = 4, PAYMENTS = 5;		///< dollars of one payment; payments a minute, DepositTiming = 12000

	const UnsignedInt BOT_LOOK = 5 * LOGICFRAMES_PER_SECOND, BOT_CONTRACT = 4 * 60 * LOGICFRAMES_PER_SECOND;
	const Int BOT_SPARE = 1500, BOT_LOOT = 300;									///< what a bot keeps for its army; a raid for less is not worth it

	struct Raid { ObjectID centre; UnsignedInt due; };
	Raid s_raid[MAX_PLAYER_COUNT] = {};
	UnsignedInt s_safe[MAX_PLAYER_COUNT] = {};

	Bool isArmy( const Player *p ) { return p && p->getPlayerTemplate() && p->getPlayerTemplate()->getName() == ARMY; }

	Bool stands( const Object *obj )
	{
		return !obj->isEffectivelyDead() && !obj->isDestroyed() && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !obj->testStatus(OBJECT_STATUS_SOLD);
	}

	Int hackersAtWork( const Player *p )
	{
		Int n = 0;
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->getControllingPlayer() != p || obj->getTemplate()->getName() != HACKER || obj->isEffectivelyDead())
				continue;
			const AIUpdateInterface *ai = obj->getAI();
			const HackInternetAIInterface *hack = ai ? ai->getHackInternetAIInterface() : nullptr;
			n += hack && hack->isHacking();
		}
		return min(n, MOST_HACKERS);
	}

	/// what a raid would take from this player now
	Int loot( const Player *victim, Int hackers )
	{
		const Int purse = (Int)victim->getMoney()->countMoney();
		return max(0, min(min(purse / 100 * PERCENT, hackers * EACH), purse - KEEP));
	}

	Bool isVictim( const Player *p, Int side )
	{
		return p && p->isPlayerActive() && UAHud_side(p) == 3 - side;
	}

	const UpgradeTemplate *contract()
	{
		return TheUpgradeCenter ? TheUpgradeCenter->findUpgrade(CONTRACT) : nullptr;
	}

	/// the oldest arms factories of a player earn, up to MOST_PLANTS; with "plant" the answer is whether this one does
	Int plantsOf( const Player *p, const Object *plant = nullptr )
	{
		Int older = 0, all = 0;
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->getControllingPlayer() == p && obj->getTemplate()->getName() == PLANT && stands(obj))
			{
				++all;
				older += plant && obj->getID() < plant->getID();
			}
		return plant ? older < MOST_PLANTS : min(all, MOST_PLANTS);
	}

	void say( UAFeedKind kind, const char *label, Int number )
	{
		UnicodeString t;
		t.format(TheGameText->fetch(label), number);
		UAFeed_say(kind, TRUE, t);
	}

	void finish( Player *p, const Raid& raid )
	{
		const Player *me = ThePlayerList->getLocalPlayer();
		const Int side = UAHud_side(p), hackers = hackersAtWork(p);
		const Object *centre = TheGameLogic->findObjectByID(raid.centre);
		if (side == 0 || hackers == 0 || !centre || centre->getControllingPlayer() != p || !stands(centre) || centre->isDisabled())
		{
			if (me == p)
				say(UAFEED_BAD, "CONTROLBAR:KP_RaidFailed", 0);
			else if (isVictim(me, side))
				say(UAFEED_GOOD, "CONTROLBAR:KP_RaidStopped", 0);
			return;
		}
		const UnsignedInt frame = TheGameLogic->getFrame();
		Int sum = 0;
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player *v = ThePlayerList->getNthPlayer(i);
			if (!isVictim(v, side))
				continue;
			const Int take = frame >= s_safe[v->getPlayerIndex()] ? loot(v, hackers) : 0;
			if (take > 0)
			{
				v->getMoney()->withdraw(take);
				s_safe[v->getPlayerIndex()] = frame + SAFE;
				sum += take;
				if (v == me && TheEva)
					TheEva->setShouldPlay(EVA_CashStolen);
			}
			if (v == me)
				say(take > 0 ? UAFEED_BAD : UAFEED_GOOD, take > 0 ? "CONTROLBAR:KP_RaidLost" : "CONTROLBAR:KP_RaidStopped", take);
		}
		if (sum > 0)
		{
			p->getMoney()->deposit(sum);
			p->getScoreKeeper()->addMoneyEarned(sum);
		}
		if (me == p)
			say(sum > 0 ? UAFEED_MONEY : UAFEED_NOTE, "CONTROLBAR:KP_RaidWon", sum);
	}

	void botTurn( Player *p )
	{
		const Int side = UAHud_side(p);
		Int most = 0;
		const Int hackers = hackersAtWork(p);
		for (Int i = 0; hackers > 0 && i < ThePlayerList->getPlayerCount(); ++i)
		{
			const Player *v = ThePlayerList->getNthPlayer(i);
			if (isVictim(v, side) && TheGameLogic->getFrame() + WARN >= s_safe[v->getPlayerIndex()])
				most += loot(v, hackers);
		}
		const UpgradeTemplate *u = contract();
		const Bool wants = u && TheGameLogic->getFrame() >= BOT_CONTRACT && !p->hasUpgradeComplete(u) && !p->hasUpgradeInProduction(u);
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->getControllingPlayer() != p || !stands(obj))
				continue;
			const AsciiString& name = obj->getTemplate()->getName();
			if (name == CENTRE && most >= BOT_LOOT && !obj->isDisabled())
			{
				const SpecialPowerTemplate *power = TheSpecialPowerStore ? TheSpecialPowerStore->findSpecialPowerTemplate(RAID) : nullptr;
				SpecialPowerModuleInterface *raid = power ? obj->getSpecialPowerModule(power) : nullptr;
				if (raid && raid->isReady())
					raid->doSpecialPower(0);
			}
			else if (name == OFFICE && wants)
			{
				ProductionUpdateInterface *shop = obj->getProductionUpdateInterface();
				const Int cost = u->calcCostToBuild(p);
				if (shop && !shop->firstProduction() && (Int)p->getMoney()->countMoney() >= cost + BOT_SPARE
					&& (!p->uaGetAI() || UAOtaman::maySpend(*p->uaGetAI(), cost)))
				{
					shop->queueUpgrade(u);
					return;
				}
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool UACyber_boost( const Object *obj, Int base, Int *boost )
{
	if (!obj || obj->getTemplate()->getName() != PLANT)
		return FALSE;
	const Player *p = obj->getControllingPlayer();
	const UpgradeTemplate *u = contract();
	*boost = (isArmy(p) && u && p->hasUpgradeComplete(u) && plantsOf(p, obj) ? PLANT_PAYS : 0) - base;		// a captured factory sells nothing
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool UACyber_isPower( const SpecialPowerTemplate *power )
{
	return power && power->getName() == RAID;
}

//-------------------------------------------------------------------------------------------------
void UACyber_raid( const Object *centre )
{
	const Player *p = centre ? centre->getControllingPlayer() : nullptr;
	const Int side = p ? UAHud_side(p) : 0;
	if (side == 0)
		return;
	Raid& raid = s_raid[p->getPlayerIndex()];
	raid.centre = centre->getID();
	raid.due = TheGameLogic->getFrame() + WARN;

	const Player *me = ThePlayerList->getLocalPlayer();
	const Int seconds = WARN / LOGICFRAMES_PER_SECOND;
	if (me == p)
		say(UAFEED_NOTE, "CONTROLBAR:KP_RaidBegins", seconds);
	else if (isVictim(me, side))
		say(UAFEED_BAD, "CONTROLBAR:KP_RaidWarning", seconds);
}

//-------------------------------------------------------------------------------------------------
void UACyber_logicUpdate()
{
	if (!ThePlayerList)
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame < 5)
	{
		for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
		{
			s_raid[i] = Raid();
			s_safe[i] = 0;
		}
		return;
	}
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (!isArmy(p) || UAHud_side(p) == 0)
			continue;
		Raid& raid = s_raid[p->getPlayerIndex()];
		if (raid.due != 0 && frame >= raid.due)
		{
			const Raid done = raid;
			raid = Raid();
			finish(p, done);
		}
		if (frame % BOT_LOOK == 17 && p->getPlayerType() == PLAYER_COMPUTER && p->isPlayerActive())
			botTurn(p);
	}
}

//-------------------------------------------------------------------------------------------------
void UACyber_describe( const CommandButton *button, UnicodeString& text )
{
	const Player *p = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!button || !isArmy(p) || UAHud_side(p) == 0)
		return;
	UnicodeString now;
	if (UACyber_isPower(button->getSpecialPowerTemplate()))
	{
		const Int hackers = hackersAtWork(p);
		now.format(TheGameText->fetch("CONTROLBAR:KP_RaidNow"), hackers, hackers * EACH);
	}
	else if (button->getUpgradeTemplate() && button->getUpgradeTemplate() == contract())
	{
		const Int plants = plantsOf(p);
		now.format(TheGameText->fetch("CONTROLBAR:KP_ContractNow"), plants, plants * PLANT_PAYS * PAYMENTS);
	}
	else
		return;
	text.concat(L"\n\n");
	text.concat(now);
}
