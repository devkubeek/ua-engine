// UA build: the shop of the Rubizh map, see UAShop.h. The panel is in UAHud.cpp.
// Game logic: runs the same way on every computer, nothing here depends on who sits at this one except the texts.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <vector>

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Eva.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/MinefieldBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectIter.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UAField.h"
#include "GameLogic/UAHelp.h"
#include "GameLogic/UAOtaman.h"
#include "GameLogic/UANames.h"
#include "GameLogic/UAShop.h"
#include "GameLogic/UAGun.h"
#include "GameLogic/UAStrong.h"

namespace
{
	const UnsignedInt SECOND = LOGICFRAMES_PER_SECOND;
	const UnsignedInt ROAD = 30 * SECOND;								///< from the payment to the good
	const UnsignedInt BOT_LOOK = 10 * SECOND, BOT_FROM = 4 * 60 * SECOND;
	const UnsignedInt REPAIR_AGAIN = 60 * SECOND, SMOKE_AGAIN = 90 * SECOND;
	const Real MINE_STEP = 22.0f;
	const size_t MOST_REPAIRED = 6;
	const Real REPAIRED = 1.0f / 3.0f;
	const Int BOT_SPARE = 2500;													///< what a bot keeps for its army
	const Int BOT_FIELD_SPARE = 1000, BOT_GROUP = 3;		///< the same for help on the battlefield, and for how many troops it is worth it

	enum Text
	{
		CAPTURE, UA_FPV, UA_NIGHT, UA_FAR, UA_ROCKET, US_SUPPLY, US_TOW, US_CREWS, US_AIR, NT_35, NT_50, NT_SHELL, NT_ENGINE,
		IL_EXPORT, IL_MACHBET, IL_BODY, RF_TANKS, RF_TUNGUSKA, RF_GRENADES, CN_NATION, CN_NAPALM, CN_HACK,
		KP_CONTRACT, KP_MISSILES, KP_URANIUM, KP_NUKE, IN_FLEET, IN_LINE, IN_ROCKETS, IN_GUARD
	};

	struct Good
	{
		const char *army;
		const char *button;							///< of the rules, it knows the upgrade and the picture
		const char *building;						///< his own finished building of this kind
		Text text;
		const char *after;							///< upgrade that must be bought before
		Int price;											///< 0 = as in the rules
		const char *more[2];						///< upgrades that come with it
		const char *picture;						///< tools/abilicons/goods.py; without the file that of the button
	};

	const char *const USA = "America", *const NATO = "AmericaAirForceGeneral", *const UKRAINE = "GLAToxinGeneral", *const ISRAEL = "AmericaSuperWeaponGeneral";
	const char *const CHINA = "China", *const KOREA = "ChinaNukeGeneral", *const RUSSIA = "ChinaTankGeneral", *const IRAN = "GLADemolitionGeneral";

	// Three or four goods of its own for every army, no two armies share one. The first is the capture of buildings, which all
	// can learn; bots buy from the top to the bottom.
	const Good GOODS[] =
	{
		{ UKRAINE, "Command_UAPow_UpgradeGLARebelCaptureBuilding", "Ukraine_MilitiaOutpost", CAPTURE, nullptr, 500, {}, "UA_ShopCapture" },
		{ UKRAINE, "Command_UpgradeUADronesFPV", "Ukraine_NewsTent", UA_FPV, nullptr, 0, {}, "UA_ShopFPV" },
		{ UKRAINE, "Command_UpgradeUADronesNight", "Ukraine_NewsTent", UA_NIGHT, "Upgrade_UADronesFPV", 0, {}, "UA_ShopNight" },
		{ UKRAINE, "Command_UpgradeUADronesFar", "Ukraine_NewsTent", UA_FAR, "Upgrade_UADronesNight", 0, {}, "UA_ShopFar" },
		{ UKRAINE, "Command_UpgradeUkraineBMPRocket", "Ukraine_Warehouse", UA_ROCKET, nullptr, 0, {}, "UA_ShopPierce" },

		{ USA, "Command_UpgradeAmericaRangerCaptureBuilding", "AmericaBarracks", CAPTURE, nullptr, 500, {}, "UA_ShopCapture" },
		{ USA, "Command_UpgradeAmericaSupplyLines", "AmericaStrategyCenter", US_SUPPLY, nullptr, 0, {}, "UA_ShopDrop" },
		{ USA, "Command_UpgradeAmericaTOWMissile", "AmericaWarFactory", US_TOW, nullptr, 0, {}, "UA_ShopTow" },
		{ USA, "Command_UpgradeAmericaAdvancedTraining", "AmericaStrategyCenter", US_CREWS, nullptr, 2500, { "Upgrade_AmericaCompositeArmor" }, "UA_ShopCrew" },
		{ USA, "Command_UpgradeAmericaLaserMissiles", "AmericaAirfield", US_AIR, nullptr, 0, { "Upgrade_AmericaBunkerBusters", "Upgrade_ComancheRocketPods" }, "UA_ShopStrike" },

		{ NATO, "Command_UpgradeAmericaRangerCaptureBuilding", "AirF_AmericaBarracks", CAPTURE, nullptr, 500, {}, "UA_ShopCapture" },
		{ NATO, "Command_NT_Pledge35", "AirF_AmericaCommandCenter", NT_35, nullptr, 0, {}, "UA_ShopPledge" },
		{ NATO, "Command_NT_Pledge50", "AirF_AmericaCommandCenter", NT_50, "NT_Upgrade_Pledge35", 0, {}, "UA_ShopPledge50" },
		{ NATO, "Command_UpgradeBlueDragonsGuidedShell", "AirF_AmericaWarFactory", NT_SHELL, nullptr, 2500, { "Upgrade_AmericaLaserMissiles", "Upgrade_AmericaBunkerBusters" }, "UA_ShopShell" },
		{ NATO, "Command_UpgradeBlueDragonsImprovedEngine", "AirF_AmericaStrategyCenter", NT_ENGINE, nullptr, 0, {}, "UA_ShopEngine" },

		{ ISRAEL, "Command_UpgradeAmericaRangerCaptureBuilding", "SupW_AmericaBarracks", CAPTURE, nullptr, 500, {}, "UA_ShopCapture" },
		{ ISRAEL, "Command_IL_ArmsExport", "SupW_AmericaStrategyCenter", IL_EXPORT, nullptr, 0, {}, "UA_ShopExport" },
		{ ISRAEL, "Command_UpgradeMachbetMissile", "SupW_AmericaWarFactory", IL_MACHBET, nullptr, 0, {}, "UA_ShopLaunch" },
		{ ISRAEL, "Command_UpgradeBodyArmor", "DF_FieldHospital", IL_BODY, nullptr, 0, { "Upgrade_IDFConscriptGear" }, "UA_ShopVest" },

		{ RUSSIA, "Command_UpgradeGLARebelCaptureBuilding", "RU_Barracks", CAPTURE, nullptr, 500, {}, "UA_ShopCapture" },
		{ RUSSIA, "Command_UpgradeMBTUpgrade", "RU_ResearchCenter", RF_TANKS, nullptr, 0, {}, "UA_ShopArmour" },
		{ RUSSIA, "Command_UpgradeTunguskaMissile", "RU_ResearchCenter", RF_TUNGUSKA, nullptr, 0, {}, "UA_ShopFlak" },
		{ RUSSIA, "Command_UpgradeBTRGrenadeLauncher", "RU_ResearchCenter", RF_GRENADES, nullptr, 2000, { "Upgrade_IraqBMPRocket" }, "UA_ShopGrenades" },

		{ CHINA, "Command_UpgradeChinaRedguardCaptureBuilding", "ChinaBarracks", CAPTURE, nullptr, 500, {}, "UA_ShopCapture" },
		{ CHINA, "Command_UpgradeChinaNationalism", "ChinaPropagandaCenter", CN_NATION, nullptr, 0, { "Upgrade_ChinaSubliminalMessaging" }, "UA_ShopFormation" },
		{ CHINA, "Command_UpgradeChinaBlackNapalm", "ChinaWarFactory", CN_NAPALM, nullptr, 0, {}, "UA_ShopNapalm" },
		{ CHINA, "Command_UpgradeChinaSatelliteHackTwo", "ChinaInternetCenter", CN_HACK, nullptr, 0, {}, "UA_ShopHack" },

		{ KOREA, "Command_UpgradeChinaRedguardCaptureBuilding", "NorthKorea_Barracks", CAPTURE, nullptr, 500, {}, "UA_ShopCapture" },
		{ KOREA, "Command_KP_ShellContract", "Nuke_ChinaSupplyCenter", KP_CONTRACT, nullptr, 0, {}, "UA_ShopContract" },
		{ KOREA, "Command_UpgradeStrela2Missile", "NorthKorea_WarFactory", KP_MISSILES, nullptr, 0, {}, "UA_ShopSam" },
		{ KOREA, "Command_UpgradeChinaUraniumShells", "NorthKorea_ResearchCenter", KP_URANIUM, nullptr, 0, {}, "UA_ShopUranium" },
		{ KOREA, "Command_UpgradeNukeWarhead", "NorthKorea_ResearchCenter", KP_NUKE, nullptr, 0, {}, "UA_ShopNuke" },

		{ IRAN, "Command_UpgradeGLARebelCaptureBuilding", "BaathIraqBarracks", CAPTURE, nullptr, 500, {}, "UA_ShopCapture" },
		{ IRAN, "Command_IN_ShadowFleet", "BaathIraqOilSupply", IN_FLEET, nullptr, 0, {}, "UA_ShopFleet" },
		{ IRAN, "Command_IN_ShahedLine", "BaathIraqwarfactory", IN_LINE, nullptr, 0, {}, "UA_ShopShaheds" },
		{ IRAN, "Command_UpgradeGLAAPRockets", "BaathIraqSaddamPalace", IN_ROCKETS, nullptr, 2500, { "Upgrade_IraqBMPRocket" }, "UA_ShopRpg" },
		{ IRAN, "Command_UpgradeBaath_IraqCamouflage", "BaathIraqSaddamPalace", IN_GUARD, nullptr, 2500, { "Upgrade_AmericaCompositeArmor" }, "UA_ShopGuard" },
	};
	const Int COUNT = (Int)ARRAY_SIZE(GOODS);

	/// nobody sells them on this map: they changed little, or come with the machine (FREE)
	const char *const GONE[] =
	{
		"Upgrade_UkraineChemArmor", "Upgrade_AmericaChemicalSuits", "Upgrade_IraqChemArmor", "Upgrade_ChinaNeutronShells", "Upgrade_AmericaMOAB",
		"Upgrade_AmericaDroneArmor", "Upgrade_AmericaRangerFlashBangGrenade", "Upgrade_FalconImprovedAfterBurner", "Upgrade_ChinaRadar",
		"Upgrade_GLARadarVanScan", "Upgrade_GLAAPBullets", "Upgrade_IraqPatriotism", "Upgrade_GLAInfantryRebelBoobyTrapAttack",
		"Nuke_Upgrade_ChinaFusionReactors", "Upgrade_MerkavaMissileDefense", "Upgrade_AmericaSentryDroneGun", "Upgrade_AmericaAdvancedControlRods",
		"Upgrade_AmericaCountermeasures", "Upgrade_NamerArmor", "Upgrade_ChinaAircraftArmor",
	};
	const char *const MINES[] = { "Upgrade_ChinaMines", "Upgrade_ChinaEMPMines" };		///< the ones of single buildings: the shop lays a ring instead

	/// what an army has from the first second
	const struct { const char *army, *upgrade; } FREE[] =
	{
		{ USA, "Upgrade_AmericaSentryDroneGun" }, { USA, "Upgrade_AmericaAdvancedControlRods" }, { USA, "Upgrade_AmericaCountermeasures" },
		{ NATO, "Upgrade_AmericaAdvancedControlRods" }, { NATO, "Upgrade_AmericaCountermeasures" },
		{ ISRAEL, "Upgrade_AmericaAdvancedControlRods" }, { ISRAEL, "Upgrade_AmericaCountermeasures" }, { ISRAEL, "Upgrade_NamerArmor" },
		{ RUSSIA, "Upgrade_AmericaCountermeasures" }, { CHINA, "Upgrade_ChinaAircraftArmor" },
		{ IRAN, "Upgrade_AmericaSentryDroneGun" }, { IRAN, "Upgrade_AmericaCountermeasures" },
	};

	struct Order { Int good; UnsignedInt due; };				///< one per player, good < 0 = none

	Order s_orders[MAX_PLAYER_COUNT];
	Bool s_built[MAX_PLAYER_COUNT][COUNT] = {};				///< has the building that this good needs, looked up twice a second
	UnsignedInt s_repairAgain[MAX_PLAYER_COUNT] = {}, s_smokeAgain[MAX_PLAYER_COUNT] = {};
	Bool s_on = FALSE;																///< the Rubizh map
	std::vector<NameKeyType> s_hidden;								///< sorted

	Player *playerAt( Int index ) { return index >= 0 && index < ThePlayerList->getPlayerCount() ? ThePlayerList->getNthPlayer(index) : nullptr; }

	Bool isArmy( const Player *player, const char *army ) { return player->getPlayerTemplate() && player->getPlayerTemplate()->getSide().compareNoCase(army) == 0; }

	const UpgradeTemplate *findUpgrade( const char *name )
	{
		const UpgradeTemplate *u = name && TheUpgradeCenter ? TheUpgradeCenter->findUpgrade(name) : nullptr;
		return u || !name || !TheUpgradeCenter ? u : TheUpgradeCenter->findUpgrade(UANames_ours(name));
	}

	const ThingTemplate *findBuilding( const char *name )
	{
		const ThingTemplate *t = TheThingFactory->findTemplate(name, FALSE);
		return t ? t : TheThingFactory->findTemplate(UANames_ours(name), FALSE);
	}

	const UpgradeTemplate *upgradeOf( Int good )
	{
		const CommandButton *b = UAShop_button(good);
		return b ? b->getUpgradeTemplate() : nullptr;
	}

	Bool shopper( const Player *player ) { return s_on && player && player->isPlayerActive() && UAHud_side(player) != 0; }

	Bool stands( const Object *obj )
	{
		return !obj->isEffectivelyDead() && !obj->isDestroyed() && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !obj->testStatus(OBJECT_STATUS_SOLD);
	}

	const ThingTemplate *mineKind() { return findBuilding("ChinaStandardMine"); }

	/// where the mines of a building lie: in a ring around it, whatever army built it
	Real ringOf( const Object *building ) { return building->getGeometryInfo().getBoundingCircleRadius() + 14.0f; }
	Int ringCount( const Object *building ) { return max(8, REAL_TO_INT(2.0f * PI * ringOf(building) / MINE_STEP)); }

	/// a building can be mined again once half of its ring is gone
	Bool wantsMines( const Object *building )
	{
		const ThingTemplate *kind = mineKind();
		Int lie = 0;
		for (const Object *o = kind ? TheGameLogic->getFirstObject() : nullptr; o; o = o->getNextObject())
			lie += o->getProducerID() == building->getID() && o->getTemplate()->isEquivalentTo(kind) && !o->isEffectivelyDead() ? 1 : 0;
		return kind && 2 * lie < ringCount(building);
	}

	/// one mine, not in water, on a cliff or under another building that one can click (the slabs of the bases are structures too)
	Bool layMine( const Object *building, Coord3D at )
	{
		if (TheTerrainLogic->isUnderwater(at.x, at.y) || TheTerrainLogic->isCliffCell(at.x, at.y))
			return FALSE;
		const ThingTemplate *kind = mineKind();
		ObjectIterator *touching = ThePartitionManager->iteratePotentialCollisions(&at, kind->getTemplateGeometryInfo(), 0.0f);
		MemoryPoolObjectHolder hold(touching);
		for (Object *o = touching->first(); o; o = touching->next())
			if (o != building && o->isKindOf(KINDOF_STRUCTURE) && o->isKindOf(KINDOF_SELECTABLE) && UAHud_side(o->getControllingPlayer()) != 0)
			{
				if (UASelfTest_on())
					fprintf(stderr, "[SHOP] no mine under %s\n", o->getTemplate()->getName().str());
				return FALSE;
			}
		at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
		Object *mine = TheThingFactory->newObject(kind, building->getControllingPlayer()->getDefaultTeam());
		mine->setPosition(&at);
		mine->setOrientation(building->getOrientation());
		mine->setProducer(building);
		for (BehaviorModule **m = mine->getBehaviorModules(); *m; ++m)
			if (LandMineInterface *land = (*m)->getLandMineInterface())
			{
				land->setScootParms(*building->getPosition(), at);
				break;
			}
		return TRUE;
	}

	void makeHidden()
	{
		s_hidden.clear();
		const auto hide = [](const char *name)
		{
			s_hidden.push_back(TheNameKeyGenerator->nameToKey(name));
			s_hidden.push_back(TheNameKeyGenerator->nameToKey(UANames_ours(name)));
		};
		for (Int i = 0; i < COUNT; ++i)
		{
			if (const UpgradeTemplate *u = upgradeOf(i))
				s_hidden.push_back(u->getUpgradeNameKey());
			for (const char *more : GOODS[i].more)
				if (more)
					hide(more);
		}
		for (const char *name : GONE)
			hide(name);
		for (const char *name : MINES)
			hide(name);
		std::sort(s_hidden.begin(), s_hidden.end());
		s_hidden.erase(std::unique(s_hidden.begin(), s_hidden.end()), s_hidden.end());
	}

	/// the buildings that stand; an upgrade of one building (the drones of the factory) goes to every such building, later ones too
	void lookForBuildings()
	{
		static const ThingTemplate *s_kinds[COUNT] = {};
		for (Int i = 0; i < COUNT; ++i)
			s_kinds[i] = findBuilding(GOODS[i].building);
		memset(s_built, 0, sizeof(s_built));
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			const Player *p = obj->isKindOf(KINDOF_STRUCTURE) ? obj->getControllingPlayer() : nullptr;
			if (!p || !p->getPlayerTemplate() || !stands(obj))
				continue;
			for (Int i = 0; i < COUNT; ++i)
			{
				if (!s_kinds[i] || !isArmy(p, GOODS[i].army) || !obj->getTemplate()->isEquivalentTo(s_kinds[i]))
					continue;
				s_built[p->getPlayerIndex()][i] = TRUE;
				const UpgradeTemplate *u = upgradeOf(i);
				if (u && u->getUpgradeType() == UPGRADE_TYPE_OBJECT && p->hasUpgradeComplete(u) && !obj->hasUpgrade(u))
					obj->giveUpgrade(u);
			}
		}
	}

	void complete( Player *player, Int good )
	{
		const UpgradeTemplate *u = upgradeOf(good);
		if (!u)
			return;
		player->addUpgrade(u, UPGRADE_STATUS_COMPLETE);
		for (const char *more : GOODS[good].more)
			if (const UpgradeTemplate *m = findUpgrade(more))
				if (!player->hasUpgradeComplete(m))
					player->addUpgrade(m, UPGRADE_STATUS_COMPLETE);
		TheScriptEngine->notifyOfCompletedUpgrade(player->getPlayerIndex(), u->getUpgradeName(), INVALID_ID);
		if (UASelfTest_on())
			fprintf(stderr, "[SHOP] player %d has %s, frame %u\n", player->getPlayerIndex(), u->getUpgradeName().str(), TheGameLogic->getFrame());
		if (player->isLocalPlayer())
		{
			UnicodeString t;
			t.format(UA_T(L"%ls: \u0443\u0436\u0435 \u0434\u0456\u0454", L"%ls: ready"), UAShop_name(good).str());
			UAFeed_say(UAFEED_GOOD, TRUE, t);
			if (TheEva)
				TheEva->setShouldPlay(EVA_UpgradeComplete);
		}
	}

	Bool buy( Player *player, Int good )
	{
		const UAShopState state = UAShop_state(player, good);
		if (state == UASHOP_POOR && player->isLocalPlayer() && TheEva)
			TheEva->setShouldPlay(EVA_InsufficientFunds);
		if (state != UASHOP_FOR_SALE)
			return FALSE;
		Order& o = s_orders[player->getPlayerIndex()];
		player->getMoney()->withdraw(UAShop_price(player, good));
		player->addUpgrade(upgradeOf(good), UPGRADE_STATUS_IN_PRODUCTION);
		o.good = good;
		o.due = TheGameLogic->getFrame() + ROAD;
		if (UASelfTest_on())
			fprintf(stderr, "[SHOP] player %d buys %s for %d, frame %u\n", player->getPlayerIndex(), upgradeOf(good)->getUpgradeName().str(), UAShop_price(player, good), TheGameLogic->getFrame());
		return TRUE;
	}

	void mine( Player *player, Object *building )
	{
		if (!UAShop_canMine(player, building))
			return;
		if ((Int)player->getMoney()->countMoney() < UASHOP_MINES_PRICE)
		{
			if (player->isLocalPlayer() && TheEva)
				TheEva->setShouldPlay(EVA_InsufficientFunds);
			return;
		}
		const Int count = ringCount(building);
		Int laid = 0;
		for (Int i = 0; i < count; ++i)
		{
			const Real a = 2.0f * PI * i / count;
			Coord3D where = *building->getPosition();
			where.x += ringOf(building) * Cos(a);
			where.y += ringOf(building) * Sin(a);
			laid += layMine(building, where) ? 1 : 0;
		}
		if (laid == 0)
			return;
		player->getMoney()->withdraw(UASHOP_MINES_PRICE);
		if (UASelfTest_on())
			fprintf(stderr, "[SHOP] player %d mines %s, %d of %d, frame %u\n", player->getPlayerIndex(), building->getTemplate()->getName().str(), laid, count, TheGameLogic->getFrame());
		if (player->isLocalPlayer() && TheInGameUI)
		{
			Coord3D at = *building->getPosition();
			at.z += building->getGeometryInfo().getMaxHeightAbovePosition();
			TheInGameUI->addFloatingText(UnicodeString(UA_T(L"\u0417\u0430\u043c\u0456\u043d\u043e\u0432\u0430\u043d\u043e", L"Mined")), &at, GameMakeColor(242, 181, 58, 255));
		}
	}

	/// machines in the circle that lack health: his own first, then those of his friends, the worst hit first
	void repair( Player *player, const Coord3D& where )
	{
		struct Hurt { Bool own; Real health; Object *machine; };
		UnsignedInt& again = s_repairAgain[player->getPlayerIndex()];
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (frame < again)
			return;
		std::vector<Hurt> hurt;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			const BodyModuleInterface *body = obj->isKindOf(KINDOF_VEHICLE) && !obj->isKindOf(KINDOF_AIRCRAFT) && stands(obj) ? obj->getBodyModule() : nullptr;
			if (!body || !obj->getControllingPlayer() || UAHud_side(obj->getControllingPlayer()) != UAHud_side(player) || body->getHealth() >= body->getMaxHealth())
				continue;
			const Real dx = obj->getPosition()->x - where.x, dy = obj->getPosition()->y - where.y;
			if (dx * dx + dy * dy <= UASHOP_REPAIR_RADIUS * UASHOP_REPAIR_RADIUS)
				hurt.push_back(Hurt{ obj->getControllingPlayer() == player, body->getHealth() / body->getMaxHealth(), obj });
		}
		if (hurt.empty())
		{
			if (player->isLocalPlayer() && TheInGameUI)
				TheInGameUI->message(UnicodeString(UA_T(L"\u0422\u0443\u0442 \u043d\u0435\u043c\u0430 \u0447\u043e\u0433\u043e \u043b\u0430\u0433\u043e\u0434\u0438\u0442\u0438", L"Nothing to repair here")));
			return;
		}
		if ((Int)player->getMoney()->countMoney() < UASHOP_REPAIR_PRICE)
		{
			if (player->isLocalPlayer() && TheEva)
				TheEva->setShouldPlay(EVA_InsufficientFunds);
			return;
		}
		std::sort(hurt.begin(), hurt.end(), []( const Hurt& a, const Hurt& b )
			{ return a.own != b.own ? a.own : a.health != b.health ? a.health < b.health : a.machine->getID() < b.machine->getID(); });
		player->getMoney()->withdraw(UASHOP_REPAIR_PRICE);
		again = frame + REPAIR_AGAIN;
		for (size_t i = 0; i < hurt.size() && i < MOST_REPAIRED; ++i)
		{
			Object *machine = hurt[i].machine;
			const Real points = machine->getBodyModule()->getMaxHealth() * REPAIRED;
			machine->attemptHealing(points, nullptr);
			UAHelp_repaired(player, machine, points);
			const Bool seen = player->isLocalPlayer() || machine->getControllingPlayer()->isLocalPlayer();
			if (seen && TheInGameUI)
			{
				Coord3D at = *machine->getPosition();
				at.z += 22.0f;
				TheInGameUI->addFloatingText(UnicodeString(UA_T(L"\u041f\u043e\u043b\u0430\u0433\u043e\u0434\u0436\u0435\u043d\u043e", L"Repaired")), &at, GameMakeColor(140, 214, 104, 255));
			}
		}
		if (UASelfTest_on())
			fprintf(stderr, "[SHOP] player %d repairs %d machines, frame %u\n", player->getPlayerIndex(), min((Int)hurt.size(), (Int)MOST_REPAIRED), frame);
	}

	void smoke( Player *player, const Coord3D& where )
	{
		UnsignedInt& again = s_smokeAgain[player->getPlayerIndex()];
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (frame < again)
			return;
		if ((Int)player->getMoney()->countMoney() < UASHOP_SMOKE_PRICE)
		{
			if (player->isLocalPlayer() && TheEva)
				TheEva->setShouldPlay(EVA_InsufficientFunds);
			return;
		}
		player->getMoney()->withdraw(UASHOP_SMOKE_PRICE);
		again = frame + SMOKE_AGAIN;
		UAField_smoke(player, where);
		if (UASelfTest_on())
			fprintf(stderr, "[SHOP] player %d lays smoke at %.0f %.0f, frame %u\n", player->getPlayerIndex(), where.x, where.y, frame);
	}

	Bool notHere( const Player *player, const wchar_t *why )
	{
		if (player->isLocalPlayer() && TheInGameUI)
			TheInGameUI->message(UnicodeString(why));
		return FALSE;
	}

	const wchar_t *hushedText() { return UA_T(L"\u0422\u0443\u0442 \u0433\u043b\u0443\u0448\u0430\u0442\u044c \u0437\u0432\u02bc\u044f\u0437\u043e\u043a: \u0437\u0430\u0447\u0435\u043a\u0430\u0439 \u043a\u0456\u043b\u044c\u043a\u0430 \u0441\u0435\u043a\u0443\u043d\u0434", L"The enemy jams this place: wait a few seconds"); }

	/// a strong good, see UAStrong.h; paid only if it works
	Bool strong( Player *player, Int good, const Coord3D& where )
	{
		const UAShopState state = UAShop_state(player, good);
		if (state == UASHOP_POOR && player->isLocalPlayer() && TheEva)
			TheEva->setShouldPlay(EVA_InsufficientFunds);
		if (state != UASHOP_FOR_SALE)
			return FALSE;
		switch (UAStrong_use(player, good, where))
		{
			case UASTRONG_NOBODY: return notHere(player, UA_T(L"\u0423 \u043a\u043e\u043b\u0456 \u043d\u0435\u043c\u0430 \u043a\u043e\u043c\u0443 \u0434\u043e\u043f\u043e\u043c\u043e\u0433\u0442\u0438", L"There is nobody to help in the circle"));
			case UASTRONG_SWARM_FLIES: return notHere(player, UA_T(L"\u0420\u0456\u0439 \u0442\u0432\u043e\u0454\u0457 \u0441\u0442\u043e\u0440\u043e\u043d\u0438 \u0432\u0436\u0435 \u0432 \u043f\u043e\u0432\u0456\u0442\u0440\u0456", L"Your side already has a swarm in the air"));
			case UASTRONG_HUSHED: return notHere(player, hushedText());
			default: break;
		}
		player->getMoney()->withdraw(UAShop_price(player, good));
		if (UASelfTest_on())
			fprintf(stderr, "[SHOP] player %d uses strong good %d at %.0f %.0f, frame %u\n", player->getPlayerIndex(), good, where.x, where.y, TheGameLogic->getFrame());
		return TRUE;
	}

	/// one of the two guns for the main tank, see UAGun.h
	Bool gun( Player *player, Int good )
	{
		const UAShopState state = UAShop_state(player, good);
		if (state == UASHOP_POOR && player->isLocalPlayer() && TheEva)
			TheEva->setShouldPlay(EVA_InsufficientFunds);
		if (state != UASHOP_FOR_SALE)
			return FALSE;
		player->getMoney()->withdraw(UAShop_price(player, good));
		UAGun_order(player, good);
		if (UASelfTest_on())
			fprintf(stderr, "[SHOP] player %d buys gun %d, frame %u\n", player->getPlayerIndex(), good, TheGameLogic->getFrame());
		return TRUE;
	}

	/// the building that the tanks come from is looked up with the goods that need it too
	Bool gunBuilding( const Player *player )
	{
		const char *building = UAGun_building(player);
		for (Int i = 0; building && i < COUNT; ++i)
			if (isArmy(player, GOODS[i].army) && strcmp(GOODS[i].building, building) == 0)
				return s_built[player->getPlayerIndex()][i];
		return FALSE;
	}

	/// A bot helps its own group: smoke over troops under fire, repair for machines that are badly hit.
	/// Its friends in the circle get their part of it.
	void botHelps( Player *player, Bool withSmoke )
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		const Int price = withSmoke ? UASHOP_SMOKE_PRICE : UASHOP_REPAIR_PRICE;
		if (frame < (withSmoke ? s_smokeAgain : s_repairAgain)[player->getPlayerIndex()] || (Int)player->getMoney()->countMoney() < price + BOT_FIELD_SPARE)
			return;
		std::vector<Coord3D> need;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->getControllingPlayer() != player || obj->isKindOf(KINDOF_AIRCRAFT) || !obj->isKindOf(KINDOF_CAN_ATTACK) || !(obj->isKindOf(KINDOF_VEHICLE) || (withSmoke && obj->isKindOf(KINDOF_INFANTRY))) || !stands(obj))
				continue;
			const BodyModuleInterface *body = obj->getBodyModule();
			const UnsignedInt *hit = body ? body->getLastDamageTimestamp() : nullptr;
			if (body && (withSmoke ? hit && *hit != 0xffffffff && *hit + 2 * SECOND >= frame : body->getHealth() < 0.6f * body->getMaxHealth()))
				need.push_back(*obj->getPosition());
		}
		const Real reach = withSmoke ? UAFIELD_SMOKE_RADIUS : UASHOP_REPAIR_RADIUS;
		Int best = -1, most = withSmoke ? BOT_GROUP : BOT_GROUP - 1;
		for (size_t i = 0; i < need.size(); ++i)
		{
			Int n = 0;
			for (const Coord3D& other : need)
				if (sqr(other.x - need[i].x) + sqr(other.y - need[i].y) <= reach * reach)
					++n;
			if (n > most)
			{
				most = n;
				best = (Int)i;
			}
		}
		if (best < 0)
			return;
		if (withSmoke)
			smoke(player, need[best]);
		else
			repair(player, need[best]);
	}

	/// a bot uses a strong good when a whole group gains by it
	void botStrong( Player *player )
	{
		Int own[UASTRONG_OWN];
		const Int n = UAStrong_goods(player, own);
		for (Int i = 0; i < n; ++i)
		{
			Coord3D where;
			if (UAShop_state(player, own[i]) == UASHOP_FOR_SALE && (Int)player->getMoney()->countMoney() >= UAShop_price(player, own[i]) + BOT_FIELD_SPARE
				&& UAStrong_botWants(player, own[i], &where) && strong(player, own[i], where))
				return;
		}
	}

	/// the first good that a rich bot can have; it learns to capture by its own plan (UAOtaman)
	void botShops( Player *player )
	{
		for (Int i = 0; i < COUNT; ++i)
		{
			if (GOODS[i].text == CAPTURE || !isArmy(player, GOODS[i].army) || UAShop_state(player, i) != UASHOP_FOR_SALE)
				continue;
			const Int price = UAShop_price(player, i);
			if ((Int)player->getMoney()->countMoney() < price + BOT_SPARE || (player->uaGetAI() && !UAOtaman::maySpend(*player->uaGetAI(), price)))
				continue;
			buy(player, i);
			return;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void UAShop_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0;
	const Bool jumped = frame != s_last + 1;		// another match or a loaded one
	s_last = frame;
	const Bool was = s_on;
	s_on = TheScriptEngine && TheScriptEngine->getCounter("RzA6Clock") != nullptr;
	if (s_on && (!was || jumped))
	{
		makeHidden();
		if (TheControlBar)
			TheControlBar->markUIDirty();
	}
	if (!s_on || !ThePlayerList || !TheUpgradeCenter)
		return;
	if (jumped)
	{
		// what was on the way is not saved: a loaded game delivers it at once
		for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
		{
			s_orders[i].good = -1;
			s_repairAgain[i] = s_smokeAgain[i] = 0;
			Player *p = playerAt(i);
			for (Int k = 0; p && p->getPlayerTemplate() && k < COUNT; ++k)
				if (isArmy(p, GOODS[k].army) && upgradeOf(k) && p->hasUpgradeInProduction(upgradeOf(k)))
					complete(p, k);
		}
		lookForBuildings();
	}
	if (frame % (SECOND / 2) == 3)
		lookForBuildings();

	for (Int i = 0; i < ThePlayerList->getPlayerCount() && i < MAX_PLAYER_COUNT; ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (!shopper(p))
			continue;
		if (s_orders[i].good >= 0 && frame >= s_orders[i].due)
		{
			const Int good = s_orders[i].good;
			s_orders[i].good = -1;
			complete(p, good);
		}
		if (frame % SECOND == 9)
			for (const auto& f : FREE)
			{
				const UpgradeTemplate *u = isArmy(p, f.army) ? findUpgrade(f.upgrade) : nullptr;
				if (u && !p->hasUpgradeComplete(u))
					p->addUpgrade(u, UPGRADE_STATUS_COMPLETE);
			}
		if (p->getPlayerType() == PLAYER_COMPUTER && frame >= BOT_FROM && frame % BOT_LOOK == (UnsignedInt)(13 + i))
			botShops(p);
		if (p->getPlayerType() == PLAYER_COMPUTER && frame >= BOT_FROM && frame % (3 * SECOND) == (UnsignedInt)(31 + i))
			botHelps(p, frame / (3 * SECOND) % 2 == 0);
		if (p->getPlayerType() == PLAYER_COMPUTER && frame >= BOT_FROM && frame % (4 * SECOND) == (UnsignedInt)(47 + i))
			botStrong(p);
	}
}

//-------------------------------------------------------------------------------------------------
void UAShop_order( Player *player, Int good, ObjectID target, const Coord3D& where )
{
	if (!shopper(player))
		return;
	if (good == UASHOP_MINES)
		mine(player, TheGameLogic->findObjectByID(target));
	else if (UAStrong_is(good))
		strong(player, good, where);
	else if (UAGun_is(good))
		gun(player, good);
	else if ((good == UASHOP_REPAIR || good == UASHOP_SMOKE) && UAStrong_hushed(player, where))
		notHere(player, hushedText());
	else if (good == UASHOP_REPAIR)
		repair(player, where);
	else if (good == UASHOP_SMOKE)
		smoke(player, where);
	else
		buy(player, good);
}

Bool UAShop_hides( const UpgradeTemplate *upgrade )
{
	// before the first frame of a match the answer would come from the last one
	return s_on && upgrade && TheGameLogic && TheGameLogic->getFrame() > 0 && std::binary_search(s_hidden.begin(), s_hidden.end(), upgrade->getUpgradeNameKey());
}

Bool UAShop_buy( Player *player, const UpgradeTemplate *upgrade )
{
	if (!shopper(player) || !upgrade)
		return FALSE;
	for (Int i = 0; i < COUNT; ++i)
		if (isArmy(player, GOODS[i].army) && upgradeOf(i) == upgrade)
			return buy(player, i);
	return FALSE;
}

Bool UAShop_canMine( const Player *player, const Object *building )
{
	return building && building->isKindOf(KINDOF_STRUCTURE) && UAHud_side(building->getControllingPlayer()) == UAHud_side(player) && UAHud_side(player) != 0 && stands(building) && wantsMines(building);
}

//-------------------------------------------------------------------------------------------------
Int UAShop_goods( const Player *player, Int out[UASHOP_OWN] )
{
	Int n = 0;
	for (Int i = 0; player && player->getPlayerTemplate() && i < COUNT && n < UASHOP_OWN; ++i)
		if (isArmy(player, GOODS[i].army) && upgradeOf(i))
			out[n++] = i;
	return n;
}

UAShopState UAShop_state( const Player *player, Int good, Int *framesLeft )
{
	if (framesLeft)
		*framesLeft = 0;
	if (!shopper(player))
		return UASHOP_NOTHING;
	const Int money = (Int)player->getMoney()->countMoney();
	if (good == UASHOP_MINES)
		return money >= UASHOP_MINES_PRICE ? UASHOP_FOR_SALE : UASHOP_POOR;
	if (good == UASHOP_REPAIR || good == UASHOP_SMOKE)
	{
		const UnsignedInt frame = TheGameLogic->getFrame(), again = (good == UASHOP_REPAIR ? s_repairAgain : s_smokeAgain)[player->getPlayerIndex()];
		if (frame >= again)
			return money >= UAShop_price(player, good) ? UASHOP_FOR_SALE : UASHOP_POOR;
		if (framesLeft)
			*framesLeft = (Int)(again - frame);
		return UASHOP_WAIT;
	}
	if (UAStrong_is(good))
	{
		Int own[UASTRONG_OWN];
		const Int n = UAStrong_goods(player, own);
		if (std::find(own, own + n, good) == own + n)
			return UASHOP_NOTHING;
		const UnsignedInt frame = TheGameLogic->getFrame(), ready = UAStrong_readyAt(player, good);
		if (frame >= ready)
			return money >= UAStrong_price(good) ? UASHOP_FOR_SALE : UASHOP_POOR;
		if (framesLeft)
			*framesLeft = (Int)(ready - frame);
		return UASHOP_WAIT;
	}
	if (UAGun_is(good))
	{
		if (!UAGun_sold(player))
			return UASHOP_NOTHING;
		const Int coming = UAGun_coming(player, framesLeft);
		if (coming == good)
			return UASHOP_COMING;
		if (framesLeft)
			*framesLeft = 0;
		if (UAGun_of(player) == good)
			return UASHOP_BOUGHT;
		if (coming)
			return UASHOP_BUSY;
		if (!gunBuilding(player))
			return UASHOP_BUILDING;
		return money >= UAGUN_PRICE ? UASHOP_FOR_SALE : UASHOP_POOR;
	}
	const UpgradeTemplate *u = good >= 0 && good < COUNT && isArmy(player, GOODS[good].army) ? upgradeOf(good) : nullptr;
	if (!u)
		return UASHOP_NOTHING;
	if (player->hasUpgradeComplete(u))
		return UASHOP_BOUGHT;
	const Order& o = s_orders[player->getPlayerIndex()];
	if (o.good == good)
	{
		if (framesLeft)
			*framesLeft = max(1, (Int)(o.due - TheGameLogic->getFrame()));
		return UASHOP_COMING;
	}
	const UpgradeTemplate *before = findUpgrade(GOODS[good].after);
	if (before && !player->hasUpgradeComplete(before))
		return UASHOP_AFTER;
	if (!s_built[player->getPlayerIndex()][good])
		return UASHOP_BUILDING;
	if (o.good >= 0)
		return UASHOP_BUSY;
	return money >= UAShop_price(player, good) ? UASHOP_FOR_SALE : UASHOP_POOR;
}

Int UAShop_price( const Player *player, Int good )
{
	if (good == UASHOP_MINES)
		return UASHOP_MINES_PRICE;
	if (good == UASHOP_REPAIR)
		return UASHOP_REPAIR_PRICE;
	if (good == UASHOP_SMOKE)
		return UASHOP_SMOKE_PRICE;
	if (UAStrong_is(good))
		return UAStrong_price(good);
	if (UAGun_is(good))
		return UAGUN_PRICE;
	const UpgradeTemplate *u = upgradeOf(good);
	return !u ? 0 : GOODS[good].price > 0 ? GOODS[good].price : u->calcCostToBuild(const_cast<Player *>(player));
}

const CommandButton *UAShop_button( Int good )
{
	if (good < 0 || good >= COUNT || !TheControlBar)
		return nullptr;
	const CommandButton *b = TheControlBar->findCommandButton(GOODS[good].button);
	return b ? b : TheControlBar->findCommandButton(UANames_ours(GOODS[good].button));
}

Bool UAShop_strong( Int good )
{
	if (UAStrong_is(good))
		return TRUE;
	if (good < 0 || good >= COUNT)
		return FALSE;
	switch (GOODS[good].text)
	{
		case UA_FAR: case US_CREWS: case NT_50: case IL_EXPORT: case RF_TANKS: case CN_NATION: case KP_NUKE: case IN_GUARD: return TRUE;
		default: return FALSE;
	}
}

const char *UAShop_picture( Int good )
{
	const char *const STRONG[] = { "UA_ShopEvacuate", "UA_ShopIron", "UA_ShopSwarm", "UA_ShopDome", "UA_ShopHush" };
	if (UAStrong_is(good))
		return STRONG[good - UASTRONG_FIRST];
	if (UAGun_is(good))
		return good == UAGUN_LONG ? "UA_ShopLongGun" : "UA_ShopBurstGun";
	return good == UASHOP_MINES ? "UA_ShopMines" : good == UASHOP_REPAIR ? "UA_ShopRepair" : good == UASHOP_SMOKE ? "UA_ShopSmoke" : good >= 0 && good < COUNT ? GOODS[good].picture : nullptr;
}

namespace
{
	/// names are short: they stand under a picture; the arrow of a picture says «for all your troops»
	const wchar_t *textOf( Int text, Bool words )
	{
		switch (text)
		{
			case UASHOP_MINES: return !words ? UA_T(L"\u041c\u0456\u043d\u0438", L"Mines")
				: UA_T(L"\u041e\u0431\u0435\u0440\u0438 \u043d\u0430 \u043a\u0430\u0440\u0442\u0456 \u0441\u0432\u043e\u044e \u0431\u0443\u0434\u0456\u0432\u043b\u044e \u0430\u0431\u043e \u0431\u0443\u0434\u0456\u0432\u043b\u044e \u0434\u0440\u0443\u0433\u0430: \u043d\u0430\u0432\u043a\u043e\u043b\u043e \u043d\u0435\u0457 \u043b\u044f\u0436\u0443\u0442\u044c \u043c\u0456\u043d\u0438.", L"Pick your own building or a friend\u2019s on the map: mines will lie around it.");
			case UASHOP_REPAIR: return !words ? UA_T(L"\u0420\u0435\u043c\u043e\u043d\u0442", L"Repair")
				: UA_T(L"\u041b\u0430\u0433\u043e\u0434\u0438\u0442\u044c \u0434\u043e \u0448\u0435\u0441\u0442\u0438 \u043c\u0430\u0448\u0438\u043d \u0443 \u043a\u043e\u043b\u0456 \u043d\u0430 \u0442\u0440\u0435\u0442\u0438\u043d\u0443 \u043c\u0456\u0446\u043d\u043e\u0441\u0442\u0456, \u0442\u0432\u043e\u0457\u0445 \u0456 \u0434\u0440\u0443\u0437\u0456\u0432.", L"Repairs up to six vehicles in the circle by a third of their health, yours and friends\u2019.");
			case UASHOP_SMOKE: return !words ? UA_T(L"\u0414\u0438\u043c", L"Smoke")
				: UA_T(L"12 \u0441\u0435\u043a\u0443\u043d\u0434 \u0432\u0456\u0439\u0441\u044c\u043a\u0430 \u0432 \u043a\u043e\u043b\u0456 \u043e\u0442\u0440\u0438\u043c\u0443\u044e\u0442\u044c \u043d\u0430 25% \u043c\u0435\u043d\u0448\u0435 \u0448\u043a\u043e\u0434\u0438, \u0442\u0432\u043e\u0457 \u0439 \u0434\u0440\u0443\u0437\u0456\u0432.", L"For 12 seconds troops in the circle take 25% less damage, yours and friends\u2019.");
			case UASTRONG_EVACUATE: return !words ? UA_T(L"\u0415\u0432\u0430\u043a\u0443\u0430\u0446\u0456\u044f", L"Evacuation")
				: UA_T(L"\u0417\u0430 3 \u0441\u0435\u043a\u0443\u043d\u0434\u0438 \u0437\u0430\u0431\u0438\u0440\u0430\u0454 \u0437 \u0431\u043e\u044e \u0434\u043e \u0448\u0435\u0441\u0442\u0438 \u043f\u043e\u0431\u0438\u0442\u0438\u0445 \u043c\u0430\u0448\u0438\u043d \u0434\u0440\u0443\u0437\u0456\u0432 \u0456 \u0442\u0432\u043e\u0457\u0445 \u0434\u043e\u0434\u043e\u043c\u0443 \u0439 \u043b\u0430\u0433\u043e\u0434\u0438\u0442\u044c \u0457\u0445. \u0423 \u0446\u0456 \u0441\u0435\u043a\u0443\u043d\u0434\u0438 \u0432\u043e\u0440\u043e\u0433 \u0431\u0430\u0447\u0438\u0442\u044c \u043a\u043e\u043b\u043e.", L"In 3 seconds takes up to six damaged vehicles of your friends and yours home and repairs them. The enemy sees the circle in these seconds.");
			case UASTRONG_IRON: return !words ? UA_T(L"\u0417\u0430\u043b\u0456\u0437\u043d\u0438\u0439 \u043d\u0430\u043a\u0430\u0437", L"Iron order")
				: UA_T(L"8 \u0441\u0435\u043a\u0443\u043d\u0434 \u0432\u0456\u0439\u0441\u044c\u043a\u0430 \u0434\u0440\u0443\u0433\u0430 \u0432 \u043a\u043e\u043b\u0456 \u043d\u0435 \u0433\u0438\u043d\u0443\u0442\u044c, \u0430\u043b\u0435 \u0439 \u043d\u0435 \u0440\u0443\u0445\u0430\u044e\u0442\u044c\u0441\u044f. \u0422\u0432\u043e\u0457\u0445 \u0432\u0456\u0439\u0441\u044c\u043a \u0432\u0456\u043d \u043d\u0435 \u0440\u044f\u0442\u0443\u0454.", L"For 8 seconds a friend\u2019s troops in the circle do not die, but do not move either. It does not save your own.");
			case UASTRONG_SWARM: return !words ? UA_T(L"\u0420\u0456\u0439", L"Swarm")
				: UA_T(L"12 \u0434\u0440\u043e\u043d\u0456\u0432 \u043b\u0435\u0442\u044f\u0442\u044c \u0434\u043e\u0440\u043e\u0433\u043e\u044e \u0432\u0456\u0434 \u0442\u0432\u043e\u0457\u0445 \u0432\u043e\u0440\u0456\u0442 \u0456 \u043a\u0438\u0434\u0430\u044e\u0442\u044c\u0441\u044f \u043d\u0430 \u0432\u043e\u0440\u043e\u0436\u0443 \u0442\u0435\u0445\u043d\u0456\u043a\u0443. \u0407\u0445 \u0441\u043f\u0438\u043d\u044f\u044e\u0442\u044c \u0441\u0456\u0442\u043a\u0438, \u0433\u043b\u0443\u0448\u0456\u043d\u043d\u044f \u0439 \u0437\u0435\u043d\u0456\u0442\u043a\u0438.", L"12 drones fly down the road from your gate and dive at enemy vehicles. Nets, jamming and anti-air stop them.");
			case UASTRONG_NET: return !words ? UA_T(L"\u041d\u0435\u0431\u0435\u0441\u043d\u0430 \u0441\u0456\u0442\u043a\u0430", L"Sky net")
				: UA_T(L"12 \u0441\u0435\u043a\u0443\u043d\u0434 \u0437\u0431\u0438\u0432\u0430\u0454 \u0432\u043e\u0440\u043e\u0436\u0456 \u0440\u0430\u043a\u0435\u0442\u0438 \u0439 \u0434\u0440\u043e\u043d\u0438 \u043d\u0430\u0434 \u043a\u043e\u043b\u043e\u043c. \u0421\u043d\u0430\u0440\u044f\u0434\u0438 \u0433\u0430\u0440\u043c\u0430\u0442 \u0456 \u043a\u0443\u043b\u0456 \u043f\u0440\u043e\u043b\u0456\u0442\u0430\u044e\u0442\u044c.", L"For 12 seconds shoots down enemy missiles and drones above the circle. Shells and bullets pass.");
			case UASTRONG_HUSH: return !words ? UA_T(L"\u0413\u043b\u0443\u0448\u0430\u043a", L"Silencer")
				: UA_T(L"10 \u0441\u0435\u043a\u0443\u043d\u0434 \u0432\u043e\u0440\u043e\u0433 \u0443 \u043a\u043e\u043b\u0456 \u043d\u0435 \u043c\u043e\u0436\u0435 \u043d\u0456 \u0437\u0434\u0456\u0431\u043d\u043e\u0441\u0442\u0435\u0439, \u043d\u0456 \u0434\u0438\u043c\u0443, \u043d\u0456 \u0440\u0435\u043c\u043e\u043d\u0442\u0443. \u0423\u0441\u0456 \u0434\u0440\u043e\u043d\u0438 \u0432 \u043a\u043e\u043b\u0456 \u043f\u0430\u0434\u0430\u044e\u0442\u044c, \u0442\u0432\u043e\u0457 \u0442\u0435\u0436.", L"For 10 seconds the enemy in the circle has no abilities, no smoke and no repair. All drones in it fall, yours too.");
			case UAGUN_LONG: return !words ? UA_T(L"\u0414\u043e\u0432\u0433\u0430 \u0433\u0430\u0440\u043c\u0430\u0442\u0430", L"Long gun")
				: UA_T(L"\u0417\u0430 \u0445\u0432\u0438\u043b\u0438\u043d\u0443 \u0432\u0441\u0456 \u0442\u0432\u043e\u0457 \u0422-64 \u0431\u2019\u044e\u0442\u044c \u0442\u0435\u0445\u043d\u0456\u043a\u0443 \u043d\u0430 \u0447\u0432\u0435\u0440\u0442\u044c \u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0435.", L"In a minute all your T-64s hit vehicles a quarter harder.");
			case UAGUN_BURST: return !words ? UA_T(L"\u0424\u0443\u0433\u0430\u0441\u043d\u0430 \u0433\u0430\u0440\u043c\u0430\u0442\u0430", L"High-explosive gun")
				: UA_T(L"\u0417\u0430 \u0445\u0432\u0438\u043b\u0438\u043d\u0443 \u0432\u0441\u0456 \u0442\u0432\u043e\u0457 \u0422-64 \u043a\u043e\u0441\u044f\u0442\u044c \u043f\u0456\u0445\u043e\u0442\u0443 \u0439 \u043b\u0430\u043c\u0430\u044e\u0442\u044c \u043e\u043a\u043e\u043f\u0438, \u0430\u043b\u0435 \u043f\u0440\u043e\u0442\u0438 \u0442\u0430\u043d\u043a\u0456\u0432 \u043c\u0430\u0439\u0436\u0435 \u0432\u0434\u0432\u0456\u0447\u0456 \u0441\u043b\u0430\u0431\u0448\u0456.", L"In a minute all your T-64s mow down infantry and break trenches, but are only about half as strong against tanks.");
			case CAPTURE: return !words ? UA_T(L"\u0417\u0430\u0445\u043e\u043f\u043b\u0435\u043d\u043d\u044f", L"Capture")
				: UA_T(L"\u041f\u0456\u0445\u043e\u0442\u0430 \u043c\u043e\u0436\u0435 \u0437\u0430\u0439\u043d\u044f\u0442\u0438 \u0432\u0438\u0448\u043a\u0438, \u0441\u0442\u0430\u0440\u0438\u0439 \u0440\u0430\u0434\u0430\u0440, \u0441\u0442\u0430\u0440\u0443 \u0433\u0430\u0440\u043c\u0430\u0442\u0443 \u0439 \u0432\u043e\u0440\u043e\u0436\u0456 \u0431\u0443\u0434\u0456\u0432\u043b\u0456.", L"Infantry can take derricks, the old radar, the old gun and enemy buildings.");
			case UA_FPV: return !words ? UA_T(L"FPV-\u0434\u0440\u043e\u043d\u0438", L"FPV drones")
				: UA_T(L"\u0417\u0430\u0432\u043e\u0434 \u0434\u0440\u043e\u043d\u0456\u0432 \u043f\u043e\u0447\u0438\u043d\u0430\u0454 \u043f\u0440\u043e\u0434\u0430\u0432\u0430\u0442\u0438 FPV-\u0434\u0440\u043e\u043d\u0438: +150 $ \u043d\u0430 \u0445\u0432\u0438\u043b\u0438\u043d\u0443.", L"The drone factory starts to sell FPV drones: +150 $ a minute.");
			case UA_NIGHT: return !words ? UA_T(L"\u0411\u043e\u043c\u0431\u0435\u0440\u0438", L"Bombers")
				: UA_T(L"\u0417\u0430\u0432\u043e\u0434 \u0434\u0440\u043e\u043d\u0456\u0432 \u043f\u0440\u043e\u0434\u0430\u0454 \u0449\u0435 \u0439 \u0432\u0430\u0436\u043a\u0456 \u043d\u0456\u0447\u043d\u0456 \u0434\u0440\u043e\u043d\u0438: +250 $ \u043d\u0430 \u0445\u0432\u0438\u043b\u0438\u043d\u0443.", L"The drone factory also sells heavy night drones: +250 $ a minute.");
			case UA_FAR: return !words ? UA_T(L"\u0414\u0430\u043b\u0435\u043a\u0456 \u0434\u0440\u043e\u043d\u0438", L"Far drones")
				: UA_T(L"\u0417\u0430\u0432\u043e\u0434 \u0434\u0440\u043e\u043d\u0456\u0432 \u043f\u0440\u043e\u0434\u0430\u0454 \u0449\u0435 \u0439 \u0434\u0430\u043b\u0435\u043a\u043e\u0431\u0456\u0439\u043d\u0456 \u0434\u0440\u043e\u043d\u0438: +400 $ \u043d\u0430 \u0445\u0432\u0438\u043b\u0438\u043d\u0443.", L"The drone factory also sells long-range drones: +400 $ a minute.");
			case UA_ROCKET: return !words ? UA_T(L"\u0420\u0430\u043a\u0435\u0442\u0438 \u0411\u041c\u041f", L"IFV missiles")
				: UA_T(L"\u0411\u041c\u041f \u0456 \u043c\u0430\u0448\u0438\u043d\u0438 \u0441\u0443\u043f\u0440\u043e\u0432\u043e\u0434\u0443 \u0441\u0442\u0440\u0456\u043b\u044f\u044e\u0442\u044c \u043f\u0440\u043e\u0442\u0438\u0442\u0430\u043d\u043a\u043e\u0432\u043e\u044e \u0440\u0430\u043a\u0435\u0442\u043e\u044e.", L"IFVs and escort vehicles fire an anti-tank missile.");
			case US_SUPPLY: return !words ? UA_T(L"\u041f\u043e\u0441\u0442\u0430\u0447\u0430\u043d\u043d\u044f", L"Supply")
				: UA_T(L"\u0413\u0435\u043b\u0456\u043a\u043e\u043f\u0442\u0435\u0440\u0438 \u0439 \u0434\u0440\u043e\u043d\u0438 \u043f\u043e\u0441\u0442\u0430\u0447\u0430\u043d\u043d\u044f \u043f\u0440\u0438\u0432\u043e\u0437\u044f\u0442\u044c \u043d\u0430 10% \u0431\u0456\u043b\u044c\u0448\u0435.", L"Supply helicopters and drones bring in 10% more.");
			case US_CREWS: return !words ? UA_T(L"\u0415\u043b\u0456\u0442\u0430", L"Elite")
				: UA_T(L"\u0422\u0430\u043d\u043a\u0438 \u043e\u0442\u0440\u0438\u043c\u0443\u044e\u0442\u044c +25% \u0431\u0440\u043e\u043d\u0456, \u0430 \u0432\u0441\u0456 \u0432\u0456\u0439\u0441\u044c\u043a\u0430 \u0432\u0434\u0432\u0456\u0447\u0456 \u0448\u0432\u0438\u0434\u0448\u0435 \u043d\u0430\u0431\u0438\u0440\u0430\u044e\u0442\u044c \u0434\u043e\u0441\u0432\u0456\u0434.", L"Tanks get +25% armour, and all troops gain experience twice as fast.");
			case US_TOW: return !words ? UA_T(L"\u0420\u0430\u043a\u0435\u0442\u0438 TOW", L"TOW")
				: UA_T(L"\u00ab\u0425\u0430\u043c\u0432\u0456\u00bb \u0441\u0442\u0440\u0456\u043b\u044f\u0454 \u0440\u0430\u043a\u0435\u0442\u0430\u043c\u0438 \u043f\u043e \u0437\u0435\u043c\u043b\u0456 \u0439 \u043f\u043e \u043f\u043e\u0432\u0456\u0442\u0440\u044e.", L"The Humvee fires missiles at ground and air targets.");
			case US_AIR: return !words ? UA_T(L"\u0422\u043e\u0447\u043d\u0456 \u0443\u0434\u0430\u0440\u0438", L"Air strikes")
				: UA_T(L"\u0420\u0430\u043a\u0435\u0442\u0438 \u043b\u0456\u0442\u0430\u043a\u0456\u0432 \u0431\u2019\u044e\u0442\u044c \u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0435 \u0439 \u0432\u0438\u0431\u0438\u0432\u0430\u044e\u0442\u044c \u043f\u0456\u0445\u043e\u0442\u0443 \u0437 \u0431\u0443\u0434\u0456\u0432\u0435\u043b\u044c, \u0443\u0434\u0430\u0440\u043d\u0456 \u0433\u0435\u043b\u0456\u043a\u043e\u043f\u0442\u0435\u0440\u0438 \u0434\u0430\u044e\u0442\u044c \u0437\u0430\u043b\u043f.", L"Aircraft missiles hit harder and clear garrisons, attack helicopters fire a barrage.");
			case NT_35: return !words ? UA_T(L"\u0412\u043d\u0435\u0441\u043a\u0438 3,5%", L"Pledge 3.5%")
				: UA_T(L"\u041a\u0440\u0430\u0457\u043d\u0438 \u0434\u0430\u044e\u0442\u044c 350 $ \u043d\u0430 \u0445\u0432\u0438\u043b\u0438\u043d\u0443 \u0439 \u0449\u0435 87 $ \u0437\u0430 \u043a\u043e\u0436\u043d\u0443 \u0442\u043e\u0447\u043a\u0443, \u044f\u043a\u0443 \u0442\u0440\u0438\u043c\u0430\u0454\u0442\u0435 \u0442\u0438 \u0430\u0431\u043e \u0434\u0440\u0443\u0437\u0456.", L"The countries give 350 $ a minute and 87 $ more for each point you or your friends hold.");
			case NT_50: return !words ? UA_T(L"\u0412\u043d\u0435\u0441\u043a\u0438 5%", L"Pledge 5%")
				: UA_T(L"\u041a\u0440\u0430\u0457\u043d\u0438 \u0434\u0430\u044e\u0442\u044c 500 $ \u043d\u0430 \u0445\u0432\u0438\u043b\u0438\u043d\u0443 \u0439 \u0449\u0435 125 $ \u0437\u0430 \u043a\u043e\u0436\u043d\u0443 \u0442\u043e\u0447\u043a\u0443, \u044f\u043a\u0443 \u0442\u0440\u0438\u043c\u0430\u0454\u0442\u0435 \u0442\u0438 \u0430\u0431\u043e \u0434\u0440\u0443\u0437\u0456.", L"The countries give 500 $ a minute and 125 $ more for each point you or your friends hold.");
			case NT_ENGINE: return !words ? UA_T(L"\u0414\u0432\u0438\u0433\u0443\u043d\u0438", L"Engines")
				: UA_T(L"\u0423\u0441\u044f \u043a\u043e\u043b\u0456\u0441\u043d\u0430 \u0442\u0435\u0445\u043d\u0456\u043a\u0430 \u0457\u0437\u0434\u0438\u0442\u044c \u0448\u0432\u0438\u0434\u0448\u0435.", L"All wheeled vehicles drive faster.");
			case NT_SHELL: return !words ? UA_T(L"\u0422\u043e\u0447\u043d\u0430 \u0437\u0431\u0440\u043e\u044f", L"Precision")
				: UA_T(L"\u0421\u043d\u0430\u0440\u044f\u0434\u0438 K-9 \u0432\u043b\u0443\u0447\u0430\u044e\u0442\u044c \u0456 \u0432 \u0442\u0435, \u0449\u043e \u0440\u0443\u0445\u0430\u0454\u0442\u044c\u0441\u044f, \u0430 \u0440\u0430\u043a\u0435\u0442\u0438 \u043b\u0456\u0442\u0430\u043a\u0456\u0432 \u0431\u2019\u044e\u0442\u044c \u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0435.", L"K-9 shells also hit moving targets, and aircraft missiles hit harder.");
			case IL_EXPORT: return !words ? UA_T(L"\u0415\u043a\u0441\u043f\u043e\u0440\u0442", L"Arms export")
				: UA_T(L"\u0421\u0432\u0456\u0442 \u043a\u0443\u043f\u0443\u0454 \u043f\u0435\u0440\u0435\u0432\u0456\u0440\u0435\u043d\u0443 \u0437\u0431\u0440\u043e\u044e: \u0432\u0456\u0434 250 \u0434\u043e 1100 $ \u043d\u0430 \u0445\u0432\u0438\u043b\u0438\u043d\u0443. \u0411\u0456\u043b\u044c\u0448\u0435 \u0437\u043d\u0438\u0449\u0438\u0448 \u0432\u043e\u0440\u043e\u0436\u043e\u0457 \u0442\u0435\u0445\u043d\u0456\u043a\u0438, \u0431\u0456\u043b\u044c\u0448\u0435 \u043f\u043b\u0430\u0442\u044f\u0442\u044c.", L"The world buys proven weapons: 250 to 1100 $ a minute. The more enemy vehicles you destroy, the more it pays.");
			case IL_BODY: return !words ? UA_T(L"\u0411\u0440\u043e\u043d\u0435\u0436\u0438\u043b\u0435\u0442\u0438", L"Body armour")
				: UA_T(L"\u041f\u0456\u0445\u043e\u0442\u0443 \u0432\u0430\u0436\u0447\u0435 \u0432\u0431\u0438\u0442\u0438 \u043a\u0443\u043b\u044f\u043c\u0438, \u0432\u043e\u0433\u043d\u0435\u043c \u0456 \u0441\u043d\u0430\u0439\u043f\u0435\u0440\u0430\u043c.", L"Infantry is harder to kill with bullets, fire and snipers.");
			case IL_MACHBET: return !words ? UA_T(L"\u041c\u0430\u0445\u0431\u0435\u0442", L"Machbet")
				: UA_T(L"\u00ab\u041c\u0430\u0445\u0431\u0435\u0442\u00bb \u0437\u0431\u0438\u0432\u0430\u0454 \u043b\u0456\u0442\u0430\u043a\u0438 \u0440\u0430\u043a\u0435\u0442\u0430\u043c\u0438.", L"The Machbet shoots planes down with missiles.");
			case RF_TANKS: return !words ? UA_T(L"\u0411\u0440\u043e\u043d\u044f \u0442\u0430\u043d\u043a\u0456\u0432", L"Tank armour")
				: UA_T(L"\u0422\u0430\u043d\u043a\u0438 \u043e\u0442\u0440\u0438\u043c\u0443\u044e\u0442\u044c \u0431\u0456\u043b\u044c\u0448\u0435 \u043c\u0456\u0446\u043d\u043e\u0441\u0442\u0456, \u0431\u0440\u043e\u043d\u044e \u043f\u0440\u043e\u0442\u0438 \u0440\u0430\u043a\u0435\u0442 \u0456 \u0441\u0456\u0442\u043a\u0443 \u043d\u0430 \u0432\u0435\u0436\u0456.", L"Tanks get more health, armour against rockets and a cage on the turret.");
			case RF_TUNGUSKA: return !words ? UA_T(L"\u0417\u0435\u043d\u0456\u0442\u043a\u0438", L"Anti-air")
				: UA_T(L"\u0417\u0435\u043d\u0456\u0442\u043d\u0430 \u043c\u0430\u0448\u0438\u043d\u0430 \u0441\u0442\u0440\u0456\u043b\u044f\u0454 \u0449\u0435 \u0439 \u0440\u0430\u043a\u0435\u0442\u0430\u043c\u0438 \u043f\u043e \u043b\u0456\u0442\u0430\u043a\u0430\u0445.", L"The anti-air vehicle also fires missiles at planes.");
			case RF_GRENADES: return !words ? UA_T(L"\u0417\u0431\u0440\u043e\u044f \u0411\u0422\u0420", L"APC weapons")
				: UA_T(L"\u0411\u0422\u0420 \u043e\u0442\u0440\u0438\u043c\u0443\u0454 \u0433\u0440\u0430\u043d\u0430\u0442\u043e\u043c\u0435\u0442 \u043f\u0440\u043e\u0442\u0438 \u043f\u0456\u0445\u043e\u0442\u0438, \u0430 \u0411\u041c\u041f \u043f\u0440\u043e\u0442\u0438\u0442\u0430\u043d\u043a\u043e\u0432\u0443 \u0440\u0430\u043a\u0435\u0442\u0443.", L"The APC gets a grenade launcher against infantry, the IFV an anti-tank missile.");
			case CN_NATION: return !words ? UA_T(L"\u0421\u0442\u0440\u0456\u0439", L"Formation")
				: UA_T(L"\u041f\u0456\u0445\u043e\u0442\u0430 \u0439 \u0442\u0430\u043d\u043a\u0438, \u0449\u043e \u0432\u043e\u044e\u044e\u0442\u044c \u0433\u0443\u0440\u0442\u043e\u043c, \u0431\u2019\u044e\u0442\u044c \u043d\u0430 25% \u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0435, \u0430 \u0433\u0443\u0447\u043d\u043e\u043c\u043e\u0432\u0446\u0456 \u0434\u043e\u043f\u043e\u043c\u0430\u0433\u0430\u044e\u0442\u044c \u0431\u0456\u043b\u044c\u0448\u0435.", L"Infantry and tanks fighting together hit 25% harder, loudspeakers help more.");
			case CN_NAPALM: return !words ? UA_T(L"\u0412\u043e\u0433\u043d\u0435\u0441\u0443\u043c\u0456\u0448", L"Napalm")
				: UA_T(L"\u0423\u0441\u044f \u0432\u043e\u0433\u043d\u044f\u043d\u0430 \u0437\u0431\u0440\u043e\u044f \u0437\u0430\u0432\u0434\u0430\u0454 \u043d\u0430 25% \u0431\u0456\u043b\u044c\u0448\u0435 \u0448\u043a\u043e\u0434\u0438.", L"All fire weapons do 25% more damage.");
			case CN_HACK: return !words ? UA_T(L"\u0417\u043b\u0430\u043c", L"Hack")
				: UA_T(L"\u0427\u0430\u0441 \u0432\u0456\u0434 \u0447\u0430\u0441\u0443 \u043f\u043e\u043a\u0430\u0437\u0443\u0454 \u0437\u0435\u043c\u043b\u044e \u043d\u0430\u0432\u043a\u043e\u043b\u043e \u0432\u0441\u0456\u0445 \u0432\u043e\u0440\u043e\u0433\u0456\u0432.", L"From time to time shows the ground around all enemies.");
			case IN_FLEET: return !words ? UA_T(L"\u0422\u0456\u043d\u044c\u043e\u0432\u0438\u0439 \u0444\u043b\u043e\u0442", L"Shadow fleet")
				: UA_T(L"\u041a\u043e\u0436\u0435\u043d \u043d\u0430\u0444\u0442\u043e\u0432\u0438\u0439 \u0446\u0435\u043d\u0442\u0440 \u0434\u0430\u0454 630 $ \u043d\u0430 \u0445\u0432\u0438\u043b\u0438\u043d\u0443 \u0437\u0430\u043c\u0456\u0441\u0442\u044c 450.", L"Each oil centre pays 630 $ a minute instead of 450.");
			case IN_LINE: return !words ? UA_T(L"\u0428\u0430\u0445\u0435\u0434\u0438", L"Shaheds")
				: UA_T(L"\u041c\u0430\u0448\u0438\u043d\u0430 \u0437 \u00ab\u0428\u0430\u0445\u0435\u0434\u0430\u043c\u0438\u00bb \u0433\u043e\u0442\u043e\u0432\u0430 \u0434\u043e \u043d\u043e\u0432\u043e\u0433\u043e \u0437\u0430\u043b\u043f\u0443 \u0437\u0430 26 \u0441\u0435\u043a\u0443\u043d\u0434 \u0437\u0430\u043c\u0456\u0441\u0442\u044c 40.", L"The Shahed truck is ready for a new salvo in 26 seconds instead of 40.");
			case IN_ROCKETS: return !words ? UA_T(L"\u0420\u0430\u043a\u0435\u0442\u043d\u0438\u043a\u0438", L"Missile men")
				: UA_T(L"\u0423\u0441\u0456 \u0440\u0430\u043a\u0435\u0442\u0438 \u0437\u0430\u0432\u0434\u0430\u044e\u0442\u044c \u043d\u0430 25% \u0431\u0456\u043b\u044c\u0448\u0435 \u0448\u043a\u043e\u0434\u0438, \u0430 \u0411\u041c\u041f \u043e\u0442\u0440\u0438\u043c\u0443\u0454 \u043f\u0440\u043e\u0442\u0438\u0442\u0430\u043d\u043a\u043e\u0432\u0443 \u0440\u0430\u043a\u0435\u0442\u0443.", L"All missiles do 25% more damage, and the IFV gets an anti-tank missile.");
			case IN_GUARD: return !words ? UA_T(L"\u0413\u0432\u0430\u0440\u0434\u0456\u044f", L"The Guard")
				: UA_T(L"\u0413\u0432\u0430\u0440\u0434\u0456\u044f \u0456 \u0444\u0435\u0434\u0430\u0457\u043d\u0438 \u043d\u0435\u0432\u0438\u0434\u0438\u043c\u0456, \u043f\u043e\u043a\u0438 \u043d\u0435 \u0441\u0442\u0440\u0456\u043b\u044f\u044e\u0442\u044c, \u0430 \u0422-72 \u043e\u0442\u0440\u0438\u043c\u0443\u0454 +25% \u0431\u0440\u043e\u043d\u0456.", L"The Guard and the Fedayeen stay hidden while they do not shoot, and the T-72 gets +25% armour.");
			case KP_CONTRACT: return !words ? UA_T(L"\u041a\u043e\u043d\u0442\u0440\u0430\u043a\u0442", L"Contract")
				: UA_T(L"\u041a\u043e\u0436\u0435\u043d \u0437\u0430\u0432\u043e\u0434 \u0442\u0435\u0445\u043d\u0456\u043a\u0438 \u0434\u0430\u0454 250 $ \u043d\u0430 \u0445\u0432\u0438\u043b\u0438\u043d\u0443, \u0440\u0430\u0445\u0443\u044e\u0442\u044c\u0441\u044f \u0434\u043e \u0447\u043e\u0442\u0438\u0440\u044c\u043e\u0445.", L"Each war factory pays 250 $ a minute, up to four count.");
			case KP_URANIUM: return !words ? UA_T(L"\u0423\u0440\u0430\u043d", L"Uranium")
				: UA_T(L"\u0422\u0430\u043d\u043a \u00ab\u0427\u0445\u043e\u043d\u043c\u0430\u00bb \u0437\u0430\u0432\u0434\u0430\u0454 \u043d\u0430 25% \u0431\u0456\u043b\u044c\u0448\u0435 \u0448\u043a\u043e\u0434\u0438.", L"The Chonma-ho does 25% more damage.");
			case KP_NUKE: return !words ? UA_T(L"\u0411\u043e\u0454\u0433\u043e\u043b\u043e\u0432\u043a\u0430", L"Warhead")
				: UA_T(L"\u0420\u0430\u043a\u0435\u0442\u0438 SCUD \u043d\u0435\u0441\u0443\u0442\u044c \u043c\u0430\u043b\u0438\u0439 \u044f\u0434\u0435\u0440\u043d\u0438\u0439 \u0437\u0430\u0440\u044f\u0434.", L"SCUD missiles carry a small nuclear charge.");
			case KP_MISSILES: return !words ? UA_T(L"\u0417\u0435\u043d\u0456\u0442\u043a\u0438", L"Anti-air")
				: UA_T(L"\u0417\u0435\u043d\u0456\u0442\u043d\u0456 \u0440\u0430\u043a\u0435\u0442\u0438 \u00ab\u0427\u0445\u043e\u043d\u043c\u0438\u00bb \u0439 Type 63 \u043b\u0435\u0442\u044f\u0442\u044c \u0434\u0430\u043b\u0456 \u0439 \u0447\u0430\u0441\u0442\u0456\u0448\u0435.", L"The anti-air missiles of the Chonma-ho and Type 63 fly farther and more often.");
		}
		return L"";
	}
}

UnicodeString UAShop_name( Int good ) { return UnicodeString(textOf(good >= UASHOP_MINES ? good : GOODS[good].text, FALSE)); }
UnicodeString UAShop_words( Int good ) { return UnicodeString(textOf(good >= UASHOP_MINES ? good : GOODS[good].text, TRUE)); }

UnicodeString UAShop_missing( Int good )
{
	const Player *me = ThePlayerList->getLocalPlayer();
	if (UAGun_is(good) && UAGun_building(me))
	{
		const ThingTemplate *factory = findBuilding(UAGun_building(me));
		return factory ? factory->getDisplayName() : UnicodeString::TheEmptyString;
	}
	if (good < 0 || good >= COUNT)
		return UnicodeString::TheEmptyString;
	const UpgradeTemplate *before = findUpgrade(GOODS[good].after);
	if (before && !me->hasUpgradeComplete(before))
		for (Int i = 0; i < COUNT; ++i)
			if (upgradeOf(i) == before)
				return UAShop_name(i);
	const ThingTemplate *building = findBuilding(GOODS[good].building);
	return building ? building->getDisplayName() : UnicodeString::TheEmptyString;
}

//-------------------------------------------------------------------------------------------------
Int UAShop_find( const Player *player, const char *upgrade )
{
	for (Int i = 0; player && player->getPlayerTemplate() && i < COUNT; ++i)
		if (isArmy(player, GOODS[i].army) && upgradeOf(i) && (upgradeOf(i)->getUpgradeName() == upgrade || upgradeOf(i)->getUpgradeName() == UANames_ours(upgrade)))
			return i;
	return -1;
}

void UAShop_dump()
{
	Int bad = 0;
	for (Int i = 0; i < COUNT; ++i)
	{
		const Good& g = GOODS[i];
		Bool more = TRUE;
		for (const char *m : g.more)
			more = more && (!m || findUpgrade(m));
		if (UAShop_button(i) && upgradeOf(i) && more && findBuilding(g.building) && (!g.after || findUpgrade(g.after)))
			continue;
		++bad;
		fprintf(stderr, "[SHOP] MISSING for %s: %s, %s\n", g.army, g.button, g.building);
	}
	fprintf(stderr, "[SHOP] %d goods, %d with something missing, %d upgrades hidden\n", COUNT, bad, (Int)s_hidden.size());
}
