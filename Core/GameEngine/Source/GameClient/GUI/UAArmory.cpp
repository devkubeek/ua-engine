// UA build: the screen "Armies", see UAArmory.h

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventInfo.h"
#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/file.h"
#include "Common/FileSystem.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/Mouse.h"
#include "GameClient/UAArmory.h"
#include "GameClient/UADiorama.h"
#include "GameClient/UAFront.h"
#include "GameClient/UALang.h"
#include "GameClient/UASkin.h"
#include "GameClient/UAScenes.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UAStyle.h"
#include "GameLogic/Armor.h"
#include "GameLogic/ArmorSet.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ActiveBody.h"
#include "GameLogic/Weapon.h"

#include <algorithm>
#include <math.h>
#include <map>
#include <string>
#include <vector>

UADioramaDraw g_uaDioramaDraw = nullptr;
UADioramaTile g_uaDioramaTile = nullptr;
UADioramaLooks g_uaDioramaLooks = nullptr;
UADioramaGear g_uaDioramaGear = nullptr;
extern GameWindow *g_uaMenuOverlay;		// MainMenu.cpp

namespace
{
	using namespace uakit;

	enum Kind { MEN, LAND, AIR, DRONES, BASE, KINDS };
	enum { ARMIES = 8, AXES = 6 };

	struct Army
	{
		const char *faction;				///< its sign is UA_Army_<faction>
		Bool west;
		const WideChar *name, *nameEn;
		const WideChar *strong, *strongEn;	///< the advantage: one sentence that a newcomer understands
		const WideChar *weak, *weakEn;
		const WideChar *beside, *besideEn;	///< a friend of its own side that makes up for it
		Real axes[AXES];					///< 2 weakest .. 5 best of the eight, made by tools/armory/strength.py
		const char *things[KINDS];			///< names of the rules, the most telling one first
	};

	const Army LIST[ARMIES] =
	{
		{ "FactionGLAToxinGeneral", TRUE, L"\u0423\u043a\u0440\u0430\u0457\u043d\u0430", L"Ukraine",
			L"\u041d\u0430\u0439\u043c\u0456\u0446\u043d\u0456\u0448\u0430 \u043e\u0431\u043e\u0440\u043e\u043d\u0430 \u0439 \u0441\u0432\u043e\u0457 \u0434\u0440\u043e\u043d\u0438. \u0417\u0430\u0432\u043e\u0434 \u0434\u0440\u043e\u043d\u0456\u0432 \u0437\u0430\u0440\u043e\u0431\u043b\u044f\u0454 \u0433\u0440\u043e\u0448\u0456, \u043f\u043e\u043a\u0438 \u043d\u0456\u0447\u043e\u0433\u043e \u043d\u0435 \u0431\u0443\u0434\u0443\u0454.", L"The toughest defence and drones of its own. The drone factory earns money while it builds nothing.",
			L"\u0413\u0440\u043e\u0448\u0435\u0439 \u043c\u0430\u043b\u043e, \u0434\u043e\u043a\u0438 \u043d\u0435 \u0441\u0442\u043e\u0457\u0442\u044c \u0437\u0430\u0432\u043e\u0434 \u0434\u0440\u043e\u043d\u0456\u0432.", L"Little money until the drone factory stands.",
			L"\u041d\u0410\u0422\u041e \u0431\u02bc\u0454 \u0437\u0434\u0430\u043b\u0435\u043a\u0443, \u043f\u043e\u043a\u0438 \u0442\u0438 \u0442\u0440\u0438\u043c\u0430\u0454\u0448 \u043b\u0456\u043d\u0456\u044e.", L"NATO strikes from afar while you hold.",
			{ 3.5f, 3.6f, 3.6f, 3.0f, 5.0f, 2.0f }, {
			"Ukraine_Soldier Ukraine_JavelinMissile Ukraine_StingerMissile UkraineRPGTrooper UA_InterceptorCrew UA_MortarCrew Ukraine_MilitiaRifleman",
			"DonatedTankLeopard2 Ukraine_T64 DonatedM1A1Abrams Ukraine_BMP2 UA_L200Technical UkraineHimars DonatedM109 KN_Gvozdika KN_DozerB UkraineShilkaTank DonatedGepardAA UA_IrisT Ukraine_TroopTransport Ukraine_TroopCrawler Ukraine_Radar UkTractorBuilder",
			"UA_F16 UkGhostOFKyiv UkJetMig29 UkJetSu27 UkMi24",
			"UA_FpvDrone UA_NightBomber UA_Bayraktar UA_ScoutDrone UA_UgvGun UA_UgvFlak UA_UgvMine UA_CargoDrone",
			"KN_CommandCenter Ukraine_NewsTent Ukraine_Warehouse Ukraine_MilitiaOutpost UkraineAirfield Ukraine_DonationBin Chem_GLASupplyStash UkrainePowerPlant UA_Okop KN_FireBase UA_Flamingo" } },
		{ "FactionAmerica", TRUE, L"\u0421\u0428\u0410", L"USA",
			L"\u0411\u02bc\u0454 \u0437 \u043d\u0435\u0431\u0430 \u043d\u0430 \u0432\u0438\u043a\u043b\u0438\u043a: \u0433\u0430\u043d\u0448\u0438\u043f, \u0448\u0442\u0443\u0440\u043c\u043e\u0432\u0438\u043a\u0438 \u0439 \u0434\u0435\u0441\u0430\u043d\u0442. \u041d\u0430\u0439\u043a\u0440\u0430\u0449\u0430 \u043f\u0456\u0445\u043e\u0442\u0430 \u0417\u0430\u0445\u043e\u0434\u0443.", L"Strikes from the sky on call: gunship, attack jets, paratroopers. The best infantry of the West.",
			L"\u0422\u0435\u0445\u043d\u0456\u043a\u0430 \u0434\u043e\u0440\u043e\u0433\u0430, \u0434\u0430\u043b\u0435\u043a\u043e\u0457 \u0430\u0440\u0442\u0438\u043b\u0435\u0440\u0456\u0457 \u043e\u0431\u043c\u0430\u043b\u044c.", L"Dear vehicles, little long artillery.",
			L"\u0423\u043a\u0440\u0430\u0457\u043d\u0430 \u0434\u0430\u0454 \u0431\u0440\u043e\u043d\u044e \u0439 \u043c\u0456\u0446\u043d\u0443 \u043e\u0431\u043e\u0440\u043e\u043d\u0443.", L"Ukraine brings armour and a firm defence.",
			{ 4.8f, 2.0f, 3.5f, 2.0f, 3.8f, 3.8f }, {
			"AmericaInfantryRanger AmericaInfantryMissileDefender UsManScout UsManLeadSaboteur UsManSpillTech",
			"UsVM1A2 AmericaTankCrusader UsTankGuardTank AmericaVehicleHumvee AmericaVehicleTomahawk UsTankAirGuard UsTankHeatRay UsVMedic",
			"UsJetHiddenFighter UsJetEagle UsJetInterceptor UsJetDashBomber AmericaVehicleComanche UsVCargoHeli",
			"AM_Reaper AM_Fury AM_Marker UsVPostDrone AM_SupplyDrone",
			"AmericaCommandCenter AmericaBarracks AmericaWarFactory AmericaAirfield AmericaSupplyCenter AmericaStrategyCenter AmericaPatriotBattery AmericaFireBase AmericaPowerPlant AmericaSupplyDropZone AmericaParticleCannonUplink" } },
		{ "FactionAmericaAirForceGeneral", TRUE, L"\u041d\u0410\u0422\u041e", L"NATO",
			L"\u0420\u0430\u043d\u043e \u043c\u0430\u0454 \u0433\u0440\u043e\u0448\u0456 \u0439 \u0431\u02bc\u0454 \u0437\u0434\u0430\u043b\u0435\u043a\u0443. \u0421\u043e\u044e\u0437\u043d\u0438\u043a\u0438 \u043f\u043b\u0430\u0442\u044f\u0442\u044c \u0437\u0430 \u043a\u043e\u0436\u043d\u0443 \u0442\u043e\u0447\u043a\u0443, \u044f\u043a\u0443 \u0442\u0440\u0438\u043c\u0430\u0454 \u0432\u0430\u0448 \u0431\u0456\u043a.", L"Rich early and strikes from afar. The allies pay for every point your side holds.",
			L"\u0414\u043e\u0445\u0456\u0434 \u043c\u0430\u0454 \u0441\u0442\u0435\u043b\u044e: \u0434\u043e\u0432\u0433\u0438\u0439 \u0431\u0456\u0439 \u043d\u0435 \u0434\u043b\u044f \u043d\u0435\u0457.", L"Income has a ceiling: no long battles.",
			L"\u0421\u0428\u0410 \u0434\u043e\u0434\u0430\u044e\u0442\u044c \u043f\u0456\u0445\u043e\u0442\u0443 \u0439 \u043d\u0435\u0431\u043e.", L"The USA adds infantry and the sky.",
			{ 2.0f, 3.5f, 2.0f, 3.1f, 3.2f, 4.6f }, {
			"AirFUsManRifles AirFUsManRocketRocketeer AirFUsManLeadSaboteur",
			"BD_Type10Tank BDM60 BDType16 BDAAV BDType82 BD_BalisticMissileLauncher BDK9Thunder BD_Avenger AirFUsTankHeatRay BDWhiteTiger",
			"BDF16 BDF15J BDF5TigerII AirFUsVRaidHeli BDNinja AFGUsVCargoHeli",
			"NT_Link NT_Vector NT_Hornet NT_Themis",
			"AirF_AmericaCommandCenter AirF_AmericaBarracks AirF_AmericaWarFactory AirF_AmericaAirfield AirF_AmericaSupplyCenter AirF_AmericaStrategyCenter AirF_AmericaPatriotBattery AirF_AmericaFireBase AirF_AmericaPowerPlant AirF_AmericaSupplyDropZone AirF_AmericaParticleCannonUplink" } },
		{ "FactionAmericaSuperWeaponGeneral", TRUE, L"\u0406\u0437\u0440\u0430\u0457\u043b\u044c", L"Israel",
			L"\u0411\u0435\u0440\u0435\u0436\u0435 \u043a\u043e\u0436\u043d\u0443 \u043c\u0430\u0448\u0438\u043d\u0443: \u0437\u0430\u0445\u0438\u0441\u0442 \u0437\u0431\u0438\u0432\u0430\u0454 \u0440\u0430\u043a\u0435\u0442\u0438, \u0442\u044f\u0433\u0430\u0447 \u0437\u0430\u0431\u0438\u0440\u0430\u0454 \u043f\u0456\u0434\u0431\u0438\u0442\u0456 \u0442\u0430\u043d\u043a\u0438, \u0430 \u043d\u0435\u0431\u043e \u043f\u0440\u0438\u043a\u0440\u0438\u0442\u0435.", L"Every machine is kept alive: its shield shoots missiles down, a tractor recovers tanks, the sky is covered.",
			L"\u0422\u043e\u043d\u0435 \u0432 \u043d\u0430\u0442\u043e\u0432\u043f\u0456 \u0434\u0435\u0448\u0435\u0432\u0438\u0445 \u043c\u0430\u0448\u0438\u043d.", L"Drowns in a crowd of cheap machines.",
			L"\u0421\u0428\u0410 \u0441\u043f\u0438\u043d\u044f\u044e\u0442\u044c \u043d\u0430\u0442\u043e\u0432\u043f \u043f\u0456\u0445\u043e\u0442\u043e\u044e \u0439 \u0433\u0430\u043d\u0448\u0438\u043f\u043e\u043c.", L"The USA stops crowds with its gunship.",
			{ 2.8f, 3.5f, 3.5f, 2.1f, 4.8f, 2.8f }, {
			"IsRecruit IsRocketMan IsSniper",
			"IsMerkavaIV DF_MerkavaTank IsMerkavaII IsNamer IsM113Wire IsSquadBus DF_MLRS IsRoundBarrels IsMachbet IL_Jaguar IsHeavyRadar IsCollectorV SupWUsVCargoHeli",
			"IsF-35 IsFalcon IsEagle IsSoufa DF_Apache IsDarkHawk",
			"IL_Hermes IL_Harop IL_Rooster",
			"SupW_AmericaCommandCenter SupW_AmericaBarracks SupW_AmericaWarFactory SupW_AmericaAirfield SupW_AmericaSupplyCenter SupW_AmericaStrategyCenter SupW_AmericaPatriotBattery SupW_AmericaFireBase DF_FieldHospital DF_Tunnel SupW_AmericaPowerPlant SupW_AmericaSupplyDropZone SupW_AmericaParticleCannonUplink" } },
		{ "FactionChina", FALSE, L"\u041a\u0438\u0442\u0430\u0439", L"China",
			L"\u041d\u0430\u0439\u0431\u0430\u0433\u0430\u0442\u0448\u0430 \u0430\u0440\u043c\u0456\u044f \u0437 \u043d\u0430\u0439\u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0438\u043c \u043d\u0435\u0431\u043e\u043c. \u0425\u0430\u043a\u0435\u0440\u0438 \u043f\u0440\u0438\u043d\u043e\u0441\u044f\u0442\u044c \u0433\u0440\u043e\u0448\u0456, \u0432\u0435\u043b\u0438\u043a\u0456 \u0434\u0440\u043e\u043d\u0438 \u0457\u0445 \u0432\u0438\u0442\u0440\u0430\u0447\u0430\u044e\u0442\u044c.", L"The richest army with the strongest sky. Hackers bring the money, great drones spend it.",
			L"\u0421\u043b\u0430\u0431\u043a\u0430 \u043e\u0431\u043e\u0440\u043e\u043d\u0430 \u0432\u0456\u0434 \u043b\u0456\u0442\u0430\u043a\u0456\u0432.", L"Weak against enemy aircraft.",
			L"\u041a\u041d\u0414\u0420 \u0442\u0440\u0438\u043c\u0430\u0454 \u0444\u0440\u043e\u043d\u0442, \u043f\u043e\u043a\u0438 \u0442\u0438 \u0431\u02bc\u0454\u0448 \u0437 \u043d\u0435\u0431\u0430.", L"North Korea holds the front below you.",
			{ 2.1f, 3.2f, 5.0f, 2.6f, 2.0f, 5.0f }, {
			"CnManConscripts CnManTankStriker ChinaInfantryHacker CnManDarkHacker",
			"ChinaTankBattleMaster CN_ZBD04A CnVATGMTruck CnVQN506 ChinaTankGattling CnVSquadCarrier ChinaVehicleInfernoCannon CnVAtomLauncher CnTankECM CnVRadioPost",
			"CN_JetJ16 CnJetMIG CnVHeavyHeli",
			"CN_JiuTian CN_GJ11 CN_WingLoong CN_Blowfish CN_RobotWolf",
			"ChinaCommandCenter ChinaBarracks ChinaWarFactory ChinaAirfield ChinaSupplyCenter ChinaInternetCenter ChinaPropagandaCenter CnRotaryGun ChinaBunker ChinaSpeakerTower ChinaPowerPlant ChinaNuclearMissileLauncher" } },
		{ "FactionChinaTankGeneral", FALSE, L"\u0420\u043e\u0441\u0456\u044f", L"Russia",
			L"\u0411\u0435\u0440\u0435 \u043c\u0430\u0441\u043e\u044e: \u0434\u0435\u0448\u0435\u0432\u0456 \u0442\u0430\u043d\u043a\u0438 \u0439 \u0431\u0435\u0437\u043f\u043b\u0430\u0442\u043d\u0456 \u0445\u0432\u0438\u043b\u0456 \u043f\u0456\u0445\u043e\u0442\u0438. \u041d\u0430\u0444\u0442\u0430 \u043f\u043b\u0430\u0442\u0438\u0442\u044c \u0437\u0430 \u043a\u043e\u0436\u043d\u0443 \u0443\u0442\u0440\u0438\u043c\u0430\u043d\u0443 \u0442\u043e\u0447\u043a\u0443.", L"Wins by mass: cheap tanks and free waves of infantry. Oil pays for every point it holds.",
			L"\u0423\u0434\u0430\u0440 \u043f\u043e \u043d\u0430\u0444\u0442\u043e\u0432\u043e\u043c\u0443 \u0446\u0435\u043d\u0442\u0440\u0443 \u0441\u043f\u0438\u043d\u044f\u0454 \u0433\u0440\u043e\u0448\u0456.", L"A strike at the oil centre stops its money.",
			L"\u041a\u041d\u0414\u0420 \u043d\u0430\u043a\u0440\u0438\u0432\u0430\u0454 \u0444\u0440\u043e\u043d\u0442 \u0434\u0430\u043b\u0435\u043a\u0438\u043c\u0438 \u0433\u0430\u0440\u043c\u0430\u0442\u0430\u043c\u0438.", L"North Korea covers it with long guns.",
			{ 3.1f, 4.4f, 3.6f, 3.2f, 3.9f, 3.5f }, {
			"Russia_Soldier RuRPGTrooper RF_FpvCrew",
			"RUT90A RU_T72 RUT80 RUBMP2 RUBTRBus RUBMOT RU_Gvozdika RU_GradRocketLauncher RU_Smerch RU_Burantino RUAtomLauncher RU_Tunguska RUS300 RUEMCTruck RURadarVan Tank_ChinaInfantryHacker",
			"RUSu57Hidden RuJetSu34 RuJetSu27 RuJetMig29 RuJetSU24 RUMi24",
			"RF_Lancet RF_Orlan RF_Uran",
			"RU_RussianCommandCenter RU_Barracks RU_TankWarehouse RU_MissileFactory RU_Airfield Tank_ChinaSupplyCenter Tank_ChinaInternetCenter RU_ResearchCenter RURocketTrench RUTurretDefense Russia_Powerplant" } },
		{ "FactionGLADemolitionGeneral", FALSE, L"\u0406\u0440\u0430\u043d", L"Iran",
			L"\u0414\u0456\u0441\u0442\u0430\u0454 \u043d\u0430\u0439\u0434\u0430\u043b\u0456: \u0437\u0430\u043b\u043f\u0438 \u00ab\u0428\u0430\u0445\u0435\u0434\u0456\u0432\u00bb \u0432\u0438\u0441\u043d\u0430\u0436\u0443\u044e\u0442\u044c \u043e\u0431\u043e\u0440\u043e\u043d\u0443, \u0437\u0430 \u043d\u0438\u043c\u0438 \u043b\u0435\u0442\u044f\u0442\u044c \u0431\u0430\u043b\u0456\u0441\u0442\u0438\u0447\u043d\u0456 \u0440\u0430\u043a\u0435\u0442\u0438.", L"The longest reach: salvos of Shaheds wear the defence down, ballistic missiles follow.",
			L"\u0413\u0440\u043e\u0448\u0456 \u043b\u0438\u0448\u0435 \u0437 \u043d\u0430\u0444\u0442\u0438, \u043d\u0435\u0431\u043e \u043f\u0440\u0438\u043a\u0440\u0438\u0442\u0435 \u0441\u043b\u0430\u0431\u043e.", L"Money only from oil, a thinly covered sky.",
			L"\u041a\u0438\u0442\u0430\u0439 \u0442\u0440\u0438\u043c\u0430\u0454 \u043d\u0435\u0431\u043e, \u043f\u043e\u043a\u0438 \u0442\u0438 \u0441\u0442\u0440\u0456\u043b\u044f\u0454\u0448.", L"China holds the sky while you fire.",
			{ 5.0f, 4.1f, 3.2f, 5.0f, 2.7f, 3.9f }, {
			"IrRepublicanWatch IrRepublicanWatchRPG IrSoldier IrRPG IN_FpvCrew IrZafir",
			"Baath_LionOfBabylon IrT62 IrT55 IrBMP1 IrSquadBus IN_ShahedTruck IrBallisticLauncher Baath_Orkan IrGvozdika Baath_Shilka IrKub IrRadar",
			"IrJetMig29 IrMig21 IrSu25 ARMi24",
			"IN_Mohajer IN_Ababil",
			"BaathIraqcommandcenter BaathIraqBarracks BaathIraqwarfactory BaathIraqairfield BaathIraqsupplydepo BaathIraqOilSupply BaathIraqSaddamPalace BaathIraqStingerSite BaathIraqbunker BaathIraqPowerPlant BaathIraqScudStorm" } },
		{ "FactionChinaNukeGeneral", FALSE, L"\u041a\u041d\u0414\u0420", L"North Korea",
			L"\u0422\u0438\u0441\u043d\u0435 \u043d\u0430\u0442\u043e\u0432\u043f\u043e\u043c: \u0434\u0435\u0448\u0435\u0432\u0456 \u0442\u0430\u043d\u043a\u0438 \u043f\u043e\u043f\u0435\u0440\u0435\u0434\u0443, \u043d\u0430\u0439\u0434\u043e\u0432\u0448\u0456 \u0433\u0430\u0440\u043c\u0430\u0442\u0438 \u043f\u043e\u0437\u0430\u0434\u0443. \u0425\u0430\u043a\u0435\u0440\u0438 \u0442\u044f\u0433\u043d\u0443\u0442\u044c \u0447\u0443\u0436\u0456 \u0433\u0440\u043e\u0448\u0456.", L"Presses with a crowd: cheap tanks in front, the longest guns behind. Hackers draw the enemy's money.",
			L"\u0421\u043b\u0430\u0431\u043a\u0430 \u0432 \u043d\u0435\u0431\u0456, \u0433\u0430\u0440\u043c\u0430\u0442\u0438 \u0431\u0435\u0437\u0437\u0430\u0445\u0438\u0441\u043d\u0456 \u0437\u0431\u043b\u0438\u0437\u044c\u043a\u0430.", L"Weak in the air, guns helpless up close.",
			L"\u041a\u0438\u0442\u0430\u0439 \u0437\u0430\u043a\u0440\u0438\u0432\u0430\u0454 \u043d\u0435\u0431\u043e, \u044f\u043a\u043e\u0433\u043e \u0431\u0440\u0430\u043a\u0443\u0454 \u0442\u043e\u0431\u0456.", L"China has the sky that you lack.",
			{ 3.9f, 5.0f, 2.7f, 4.4f, 4.3f, 3.5f }, {
			"NKpGunner NKpTankStriker NKRecoillessRifle NKpOfficer NKpSecretAgent NorthKorea_Hacker",
			"NKpTO55 NorthKorea_Chonmaho NKpPT76 NKpType63 NKpSquadCarrier KP_Koksan NorthKorea_BMD20 NKpRocketLauncher NKpAtomLauncher NorthKorea_ZSU57_2 NKpZPU",
			"NKpJ6 NKpHeavyHeli",
			"KP_Saetbyol KP_Target KP_Paju",
			"NorthKorea_CommandCenter NorthKorea_Barracks NorthKorea_WarFactory NorthKorea_Airfield Nuke_ChinaSupplyCenter NorthKorea_InternetCenter NorthKorea_PropagandaCenter NorthKorea_ResearchCenter NorthKorea_SAM NorthKorea_TurretBunker NorthKorea_SpeakerTower NorthKorea_RadarStation NorthKorea_PowerPlant" } },
	};

	const Int STEEL = 0x56624a, PLATE = 0x0a0e08, SOFT_WEST = 0xa9c9ff, SOFT_EAST = 0xffb39c;

	GameWindow *s_page = nullptr;
	Int s_army = 0, s_kind = LAND, s_place = 0;
	UADioramaWeather s_weather = UADIO_EVENING;
	Int s_gear = 0;						// what the soldiers of the army wear besides, UAWEAR_GLASSES and so on
	Int s_better = 0;					// which of the looks of the machine, 0 = plain
	Int s_look = UASKIN_PLAIN;			// shown on the field; an earned one is also kept
	Bool s_skins = FALSE;				// the column shows the skins in place of the text
	Bool s_told = FALSE;				// it tells of the army and not of the machine
	Real s_skinsAt = 0.0f, s_buttonAt = 0.0f, s_betterAt = 0.0f;
	Real s_yaw = 0.0f, s_pitch = 0.13f, s_zoom = 1.0f, s_zoomTo = 1.0f;
	Bool s_dragged = FALSE, s_touched = FALSE, s_steady = FALSE, s_bare = FALSE;		// bare: only the picture, for the tiles (tools/armory/tiles.py)
	ICoord2D s_dragAt = { 0, 0 };
	UnsignedInt s_drawn = 0;
	UAFrontEntry s_wanted = UAFRONT_NOTHING;
	std::map<std::string, DisplayString *> s_blocks;

	/// what a row shows; kept until the army or the kind changes
	/// what the map of Rubizh changes in the rules: pictures and texts of buttons, the body of a few units. It is only read here,
	/// the rules themselves must stay as they are until a match begins
	struct Change { std::string image, label, name, model, animation; };
	std::map<std::string, Change> s_buttons, s_bodies;

	void readMap()
	{
		static Bool s_done = FALSE;
		if (s_done)
			return;
		s_done = TRUE;
		File *file = TheFileSystem->openFile("Maps\\UA Rubizh 2\\map.ini", File::READ | File::BINARY);
		if (!file)
			return;
		const Int size = file->size();
		char *data = file->readEntireAndClose();
		const std::string all(data, size);
		delete[] data;
		Change *now = nullptr;
		for (size_t from = 0; from < all.size(); )
		{
			size_t to = all.find('\n', from);
			if (to == std::string::npos)
				to = all.size();
			std::string line = all.substr(from, to - from);
			from = to + 1;
			line = line.substr(0, line.find(';'));
			const size_t start = line.find_first_not_of(" \t\r");
			if (start == std::string::npos)
				continue;
			char key[64] = "", value[128] = "";
			sscanf(line.c_str() + start, "%63[^= \t\r]%*[= \t]%127s", key, value);
			if (line[0] != ' ' && line[0] != '\t')
			{
				now = !strcmp(key, "CommandButton") ? &s_buttons[value] : !strcmp(key, "Object") ? &s_bodies[value] : nullptr;
				continue;
			}
			if (!now)
				continue;
			if (!strcmp(key, "ButtonImage"))
				now->image = value;
			else if (!strcmp(key, "DescriptLabel"))
				now->label = value;
			else if (!strcmp(key, "DisplayName"))
				now->name = value;
			else if (!strcmp(key, "Model") && now->model.empty())
				now->model = value;
			else if (!strcmp(key, "IdleAnimation") && now->animation.empty())
				now->animation = value;
		}
	}

	const Change *changeOf( const std::map<std::string, Change>& list, const AsciiString& name )
	{
		std::map<std::string, Change>::const_iterator it = list.find(name.str());
		return it == list.end() ? nullptr : &it->second;
	}

	struct Thing
	{
		const Change *change;		///< of its body, mostly null
		UnicodeString name;
		const ThingTemplate *thing;
		const Image *icon;
		UnicodeString about;
		Int price, health, range;
		Bool atAir;
		UnicodeString beats, fears;
		std::vector<std::string> looks;	///< models: plain, then bought better; empty = only one
		Real axes[AXES];			///< 0..1 among all of its kind in the eight armies: armour, fire, range, speed, sight, price (cheap = 1)
	};
	std::vector<Thing> s_row;
	Int s_rowArmy = -1, s_rowKind = -1;

	const Army& army() { return LIST[s_army]; }

	/// the main tanks, in the order of the armies: the soldiers lean at them
	const char *const TANKS[ARMIES] = { "Ukraine_T64", "UsVM1A2", "BD_Type10Tank", "IsMerkavaIV", "ChinaTankBattleMaster", "RUT90A", "Baath_LionOfBabylon", "NorthKorea_Chonmaho" };
	const ThingTemplate *s_man = nullptr;		// the one who was chosen last
	Int s_manArmy = -1;

	/// several lines in a column; returns the height in units
	Real block( const char *key, const UnicodeString& string, FontKind kind, Real size, Real x, Real y, Real w, Color color, Bool shadow, Real most = 0.0f )
	{
		static const char *const NAMES[] = { "UAInter", "UAInterBold", "UAOswald" };
		DisplayString *&d = s_blocks[key];
		if (!d)
			d = TheDisplayStringManager->newDisplayString();
		GameFont *font = TheFontLibrary->getFont(AsciiString(NAMES[kind]), max(6, REAL_TO_INT(size * scale() * 0.75f + 0.5f)), FALSE);
		if (font && d->getFont() != font)
			d->setFont(font);
		// lines are cut here: the wrap of the engine begins each new line with the space
		static std::map<std::string, std::pair<UnicodeString, Int> > s_cut;
		std::pair<UnicodeString, Int>& was = s_cut[key];
		Int tw = 0, th = 0;
		if (d->getText().isEmpty() || was.first.compare(string) != 0 || was.second != px(w))
		{
			was.first = string;
			was.second = px(w);
			std::wstring line, all, word;
			for (const WideChar *c = string.str(); ; ++c)
			{
				if (*c && *c != L' ' && *c != L'\n')
				{
					word += (wchar_t)*c;
					continue;
				}
				const std::wstring longer = line.empty() ? word : line + L" " + word;
				d->setText(UnicodeString((const WideChar *)longer.c_str()));
				d->getSize(&tw, &th);
				if (tw > px(w) && !line.empty())
				{
					all += line + L"\n";
					line = word;
				}
				else
					line = longer;
				word.clear();
				if (*c != L' ')
				{
					all += line;
					line.clear();
					if (!*c)
						break;
					all += L"\n";
				}
			}
			d->setText(UnicodeString((const WideChar *)all.c_str()));
		}
		d->getSize(&tw, &th);
		IRegion2D clip;			// a string keeps the last one, there is no way to take it off
		clip.lo.x = clip.lo.y = 0; clip.hi.x = TheDisplay->getWidth(); clip.hi.y = TheDisplay->getHeight();
		if (most > 0.0f && th > px(most))
			clip.hi.y = top() + px(y + most);
		d->setClipRegion(&clip);
		if (shadow)
			d->draw(left() + px(x) + max(1, px(1.2f)), top() + px(y) + max(1, px(1.2f)), GameMakeColor(0, 0, 0, 170), GameMakeColor(0, 0, 0, 0));
		d->draw(left() + px(x), top() + px(y), color, GameMakeColor(0, 0, 0, 0));
		return min(most > 0.0f ? most : 10000.0f, th / scale());
	}

	const CommandButton *buttonOf( const ThingTemplate *thing )
	{
		for (const CommandButton *b = TheControlBar ? TheControlBar->getCommandButtons() : nullptr; b; b = b->getNext())
			if ((b->getCommandType() == GUI_COMMAND_UNIT_BUILD || b->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT) && b->getThingTemplate() && b->getThingTemplate()->getName().compare(thing->getName()) == 0)
				return b;
		return nullptr;
	}

	/// some units are only a name for several bodies; the first one speaks for all
	const ThingTemplate *bodyOf( const ThingTemplate *thing )
	{
		const ThingTemplate *body = thing->getBuildVariations().empty() ? nullptr : TheThingFactory->findTemplate(thing->getBuildVariations()[0], FALSE);
		return body ? body : thing;
	}

	void add( UnicodeString& list, const UnicodeString& word )
	{
		if (!list.isEmpty())
			list.concat(L", ");
		list.concat(word);
	}

	/// what its first weapon hurts most, from the armour of the rules
	void findPrey( Thing& t, const WeaponTemplate *w )
	{
		if (t.atAir)
			add(t.beats, UA_T(L"\u043b\u0456\u0442\u0430\u043a\u0438", L"aircraft"));
		if (!w || !(w->getAntiMask() & WEAPON_ANTI_GROUND))
			return;
		static const char *const ARMOR[4] = { "Soldier", "Wheels", "Tracks", "Building" };
		Real hurt[4], most = 0.0f;
		for (Int i = 0; i < 4; ++i)
		{
			const ArmorTemplate *a = TheArmorStore->findArmorTemplate(ARMOR[i]);
			hurt[i] = a ? a->adjustDamage(w->getDamageType(), 100.0f) : 0.0f;
			most = max(most, hurt[i]);
		}
		if (most < 1.0f)
			return;
		Bool on[4];
		for (Int i = 0; i < 4; ++i)
			on[i] = hurt[i] >= most * 0.6f;
		if (on[0] && on[1] && on[2] && on[3])
		{
			add(t.beats, UA_T(L"\u0443\u0441\u0435 \u043d\u0430 \u0437\u0435\u043c\u043b\u0456", L"all on the ground"));
			return;
		}
		if (on[0])
			add(t.beats, UA_T(L"\u043f\u0456\u0445\u043e\u0442\u0443", L"infantry"));
		if (on[2])
			add(t.beats, UA_T(L"\u0442\u0435\u0445\u043d\u0456\u043a\u0443", L"vehicles"));
		else if (on[1])
			add(t.beats, UA_T(L"\u043b\u0435\u0433\u043a\u0443 \u0442\u0435\u0445\u043d\u0456\u043a\u0443", L"light vehicles"));
		if (on[3])
			add(t.beats, UA_T(L"\u0431\u0443\u0434\u0456\u0432\u043b\u0456", L"buildings"));
	}

	void findHunter( Thing& t, const ThingTemplate *body )
	{
		if (t.thing->isKindOf(KINDOF_AIRCRAFT))
		{
			t.fears = UA_T(L"\u041f\u041f\u041e, \u0432\u0438\u043d\u0438\u0449\u0443\u0432\u0430\u0447\u0456\u0432", L"air defence, fighters");
			return;
		}
		ArmorSetFlags plain;
		const ArmorTemplateSet *set = body->findArmorTemplateSet(plain);
		const ArmorTemplate *armor = set ? set->getArmorTemplate() : nullptr;
		if (!armor)
			return;
		static const DamageType KIND_OF[6] = { DAMAGE_INFANTRY_MISSILE, DAMAGE_ARMOR_PIERCING, DAMAGE_EXPLOSION, DAMAGE_FLAME, DAMAGE_SNIPER, DAMAGE_SMALL_ARMS };
		const UnicodeString names[6] = { UnicodeString(UA_T(L"\u0440\u0430\u043a\u0435\u0442", L"rockets")), UnicodeString(UA_T(L"\u0441\u043d\u0430\u0440\u044f\u0434\u0456\u0432", L"tank shells")), UnicodeString(UA_T(L"\u0430\u0440\u0442\u0438\u043b\u0435\u0440\u0456\u0457", L"artillery")),
			UnicodeString(UA_T(L"\u0432\u043e\u0433\u043d\u044e", L"fire")), UnicodeString(UA_T(L"\u0441\u043d\u0430\u0439\u043f\u0435\u0440\u0456\u0432", L"snipers")), UnicodeString(UA_T(L"\u043a\u0443\u043b\u044c", L"bullets")) };
		Int first = -1;
		for (Int round = 0; round < 2; ++round)
		{
			Int best = -1;
			Real most = 60.0f;
			for (Int i = 0; i < 6; ++i)
			{
				const Real hurt = armor->adjustDamage(KIND_OF[i], 100.0f);
				if (i != first && hurt > most)
				{
					best = i;
					most = hurt;
				}
			}
			if (best < 0)
				break;
			add(t.fears, names[best]);
			first = best;
		}
	}

	void measure( Thing& t )
	{
		t.health = t.range = 0;
		t.atAir = FALSE;
		const ThingTemplate *body = bodyOf(t.thing);
		const ModuleInfo& modules = body->getBehaviorModuleInfo();
		for (Int i = 0; i < modules.getCount(); ++i)
			if (const ActiveBodyModuleData *data = dynamic_cast<const ActiveBodyModuleData *>(modules.getNthData(i)))
				t.health = REAL_TO_INT(data->m_maxHealth);
		WeaponSetFlags plain;
		const WeaponTemplateSet *set = body->findWeaponTemplateSet(plain);
		const WeaponTemplate *chief = nullptr;
		WeaponBonus none;
		for (Int slot = 0; set && slot < WEAPONSLOT_COUNT; ++slot)
			if (const WeaponTemplate *w = set->getNth((WeaponSlotType)slot))
			{
				const Int reach = REAL_TO_INT(w->getAttackRange(none));
				if (w->getPrimaryDamage(none) <= 0.0f && !w->getProjectileTemplate())
					continue;
				if (reach < 5000)
					t.range = max(t.range, reach);
				t.atAir |= (w->getAntiMask() & (WEAPON_ANTI_AIRBORNE_VEHICLE | WEAPON_ANTI_AIRBORNE_INFANTRY)) != 0;
				if (!chief && w->getPrimaryDamage(none) > 0.0f)
					chief = w;
			}
		findPrey(t, chief);
		findHunter(t, body);
	}

	/// what a body can do, in the units of the rules
	struct Power { Real of[AXES]; };
	Power powerOf( const ThingTemplate *thing )
	{
		Power p = {};
		const ThingTemplate *body = bodyOf(thing);
		p.of[5] = -(Real)thing->friend_getBuildCost();
		p.of[4] = body->friend_calcVisionRange();
		const ModuleInfo& modules = body->getBehaviorModuleInfo();
		for (Int i = 0; i < modules.getCount(); ++i)
		{
			if (const ActiveBodyModuleData *data = dynamic_cast<const ActiveBodyModuleData *>(modules.getNthData(i)))
				p.of[0] = data->m_maxHealth;
			else if (const AIUpdateModuleData *ai = dynamic_cast<const AIUpdateModuleData *>(modules.getNthData(i)))
				if (const LocomotorTemplateVector *ways = ai->findLocomotorTemplateVector(LOCOMOTORSET_NORMAL))
					for (const LocomotorTemplate *way : *ways)
						if (Locomotor *moves = way ? TheLocomotorStore->newLocomotor(way) : nullptr)
						{
							p.of[3] = max(p.of[3], moves->getMaxSpeedForCondition(BODY_PRISTINE));
							deleteInstance(moves);
						}
		}
		ArmorSetFlags bare;
		const ArmorTemplateSet *worn = body->findArmorTemplateSet(bare);
		if (const ArmorTemplate *armor = worn ? worn->getArmorTemplate() : nullptr)
		{
			static const DamageType HITS[5] = { DAMAGE_INFANTRY_MISSILE, DAMAGE_ARMOR_PIERCING, DAMAGE_EXPLOSION, DAMAGE_FLAME, DAMAGE_SMALL_ARMS };
			Real through = 0.0f;
			for (DamageType hit : HITS)
				through += armor->adjustDamage(hit, 20.0f);
			p.of[0] *= 100.0f / max(5.0f, through);
		}
		WeaponSetFlags plain;
		WeaponBonus none;
		const WeaponTemplateSet *set = body->findWeaponTemplateSet(plain);
		for (Int slot = 0; set && slot < WEAPONSLOT_COUNT; ++slot)
			if (const WeaponTemplate *w = set->getNth((WeaponSlotType)slot))
			{
				const Real hurt = w->getPrimaryDamage(none), reach = w->getAttackRange(none);
				if (hurt <= 0.0f && !w->getProjectileTemplate())
					continue;
				if (reach < 5000.0f)
					p.of[2] = max(p.of[2], reach);
				const Int clip = max(1, w->getClipSize());
				const Real frames = (Real)max(1, w->getDelayBetweenShots(none)) * (clip - 1) + max(w->getClipReloadTime(none), w->getDelayBetweenShots(none));
				p.of[1] = max(p.of[1], hurt * clip / max(15.0f, frames));
			}
		return p;
	}

	/// its place among all of its kind in the eight armies; what it cannot do at all stays 0
	void rank( Thing& t )
	{
		static std::vector<Power> s_all;
		static Int s_kindOf = -1;
		static const void *s_rules = nullptr;		// read anew when the rules are
		if (s_kindOf != s_kind || s_rules != TheThingFactory->findTemplate(AsciiString(TANKS[0]), FALSE))
		{
			s_kindOf = s_kind;
			s_rules = TheThingFactory->findTemplate(AsciiString(TANKS[0]), FALSE);
			s_all.clear();
			for (const Army& a : LIST)
			{
				const std::string names = a.things[s_kind];
				for (size_t from = 0, to; from < names.size(); from = to + 1)
				{
					to = min(names.find(' ', from), names.size());
					if (const ThingTemplate *thing = TheThingFactory->findTemplate(AsciiString(names.substr(from, to - from).c_str()), FALSE))
						s_all.push_back(powerOf(thing));
				}
			}
		}
		const Power own = powerOf(t.thing);
		for (Int i = 0; i < AXES; ++i)
		{
			Real below = 0.0f;
			for (const Power& p : s_all)
				below += p.of[i] < own.of[i] ? 1.0f : p.of[i] == own.of[i] ? 0.5f : 0.0f;
			t.axes[i] = own.of[i] == 0.0f ? 0.0f : 0.12f + 0.88f * min(1.0f, below / max(1.0f, (Real)s_all.size() - 0.5f));
		}
	}

	/// the texts of the buttons are written for the shop; here the beginning is enough: a sentence, or two if the first is very short
	UnicodeString oneSentence( const UnicodeString& text )
	{
		UnicodeString made;
		Int length = 0;
		for (const WideChar *c = text.str(); *c && *c != L'\n'; ++c)
		{
			made.concat(*c);
			++length;
			if (*c == L'.' && (c[1] == L' ' || !c[1]) && length >= 32)
				break;
		}
		while (!made.isEmpty() && (made.str()[made.getLength() - 1] == L' ' || made.str()[made.getLength() - 1] == L'\r'))
			made.removeLastChar();
		if (s_kind != BASE && made.getLength() > 118)		// three lines are kept for it
		{
			const std::wstring all(made.str());
			const size_t end = all.rfind(L',', 118);
			if (end != std::wstring::npos && end > 40)
				made.set(all.substr(0, end).c_str());
		}
		if (!made.isEmpty() && !wcschr(L".!?", made.str()[made.getLength() - 1]))
			made.concat(L'.');
		return made;
	}

	/// the looks a machine gets in a match once it is bought better: what stands on the switch, and the name while that look is shown
	struct Better { const char *model, *tag; const WideChar *nameUA, *nameEN; };
	const Better BETTER[] = {
		{ "CN_ZTZ96A", "ZTZ-96A", L"", L"" },
		{ "CN_ZTZ96B", "ZTZ-96B", L"\u0422\u0430\u043d\u043a ZTZ-96B", L"ZTZ-96B Tank" },
		{ "CN_ZTZ99A", "ZTZ-99A", L"\u0422\u0430\u043d\u043a ZTZ-99A", L"ZTZ-99A Tank" },
		{ "CN_PGZ95", "PGZ-95", L"", L"" },
		{ "CN_PGL625", "PGL-625", L"\u0417\u0435\u043d\u0456\u0442\u043a\u0430 PGL-625", L"PGL-625 Air Defence" },
		{ "CN_PCL181", "PCL-181", L"", L"" },
		{ "CN_PLZ05A", "PLZ-05A", L"\u0413\u0430\u0443\u0431\u0438\u0446\u044f PLZ-05A", L"PLZ-05A Howitzer" },
		{ "CN_ATGM", "CSK-181", L"", L"" },
		{ "CN_HJ10", "HJ-10", L"\u0420\u0430\u043a\u0435\u0442\u0438 HJ-10", L"HJ-10 Missiles" },
		{ "CN_DF15", "DF-15B", L"", L"" },
		{ "CN_DF17", "DF-17", L"\u0420\u0430\u043a\u0435\u0442\u0430 DF-17", L"DF-17 Missile" },
		{ "CN_QN506", "QN-506", L"", L"" },
		{ "CN_VN20", "VN-20", L"\u0412\u0430\u0436\u043a\u0430 \u0411\u041c\u041f VN-20", L"VN-20 Heavy IFV" },
		{ "CN_ZBL08", "ZBL-08", L"", L"" },
		{ "CN_ZSL10", "ZSL-10", L"\u0422\u0440\u0430\u043d\u0441\u043f\u043e\u0440\u0442\u0435\u0440 ZSL-10", L"ZSL-10 Carrier" },
	};

	const Better *betterOf( const std::string& model )
	{
		for (const Better& b : BETTER)
			if (!_stricmp(b.model, model.c_str()))
				return &b;
		return nullptr;
	}

	void findLooks( Thing& t )
	{
		AsciiString models[UADIO_LOOKS];
		const Int n = g_uaDioramaLooks && !(t.change && !t.change->model.empty()) ? g_uaDioramaLooks(t.thing, models) : 0;
		for (Int i = 0; i < n; ++i)
			if (betterOf(models[i].str()))
				t.looks.push_back(models[i].str());
		if (n > 1 && (Int)t.looks.size() != n)		// one without a name: the numbers would not fit any more
			t.looks.clear();
		if (t.looks.size() < 2)
			t.looks.clear();
		if (UASelfTest_on())
			for (Int i = 0; n > 1 && i < n; ++i)
				printf("SELFTEST armory: %s look %d %s%s\n", t.thing->getName().str(), i, models[i].str(), betterOf(models[i].str()) ? "" : " HAS NO NAME");
	}

	void fillRow()
	{
		static Bool s_listed = getenv("UA_ABOUT") == nullptr;		// every text of the screen into the log
		if (!s_listed)
		{
			s_listed = TRUE;
			const Int wasArmy = s_army, wasKind = s_kind;
			for (Int i = 0; i < ARMIES * KINDS; ++i)
			{
				s_army = i / KINDS;
				s_kind = i % KINDS;
				fillRow();
				for (const Thing& t : s_row)
				{
					AsciiString name, about, beats, fears;
					name.translate(t.name);
					about.translate(t.about);
					beats.translate(t.beats);
					fears.translate(t.fears);
					printf("ABOUT %d|%s|%s|%d|%s|%s|%s\n", s_kind, t.thing->getName().str(), name.str(), t.about.getLength(), about.str(), beats.str(), fears.str());
				}
			}
			s_army = wasArmy;
			s_kind = wasKind;
		}
		if (s_rowArmy == s_army && s_rowKind == s_kind)
			return;
		s_rowArmy = s_army;
		s_rowKind = s_kind;
		s_row.clear();
		std::string names = army().things[s_kind];
		for (size_t from = 0; from < names.size(); )
		{
			size_t to = names.find(' ', from);
			if (to == std::string::npos)
				to = names.size();
			const std::string name = names.substr(from, to - from);
			from = to + 1;
			const ThingTemplate *thing = TheThingFactory->findTemplate(AsciiString(name.c_str()), FALSE);
			if (!thing)
			{
				if (UASelfTest_on())
					printf("SELFTEST armory: the rules have no %s\n", name.c_str());
				continue;
			}
			Thing t;
			t.thing = thing;
			t.price = thing->friend_getBuildCost();
			const CommandButton *b = buttonOf(thing);
			t.icon = b && b->getButtonImage() ? b->getButtonImage() : thing->getButtonImage() ? thing->getButtonImage() : thing->getSelectedPortraitImage();
			readMap();
			t.change = changeOf(s_bodies, thing->getName());
			t.name = t.change && !t.change->name.empty() ? TheGameText->fetch(t.change->name.c_str()) : thing->getDisplayName();
			const Change *onButton = b ? changeOf(s_buttons, b->getName()) : nullptr;
			if (onButton && !onButton->image.empty())
				if (const Image *newer = TheMappedImageCollection->findImageByName(AsciiString(onButton->image.c_str())))
					t.icon = newer;
			if (const Image *tile = TheMappedImageCollection->findImageByName(AsciiString(("UA_Ar_" + name).c_str())))
				t.icon = tile;					// in the light of the hall
			if (onButton && !onButton->label.empty())
				t.about = oneSentence(TheGameText->fetch(onButton->label.c_str()));
			else if (b && b->getDescriptionLabel().isNotEmpty())
				t.about = oneSentence(TheGameText->fetch(b->getDescriptionLabel()));
			else if (!strncmp(name.c_str(), "Donated", 7))
				t.about = UA_T(L"\u041f\u0440\u0438\u043b\u0456\u0442\u0430\u0454 \u043b\u0435\u043d\u0434-\u043b\u0456\u0437\u043e\u043c, \u043d\u0430 \u0437\u0430\u0432\u043e\u0434\u0456 \u043d\u0435 \u0431\u0443\u0434\u0443\u0454\u0442\u044c\u0441\u044f.", L"Comes by lend-lease from the air, no factory builds it.");
			findLooks(t);
			measure(t);
			rank(t);
			if (UASelfTest_on())
			{
				printf("SELFTEST armory: %s armour %.2f fire %.2f range %.2f speed %.2f sight %.2f price %.2f\n", name.c_str(), t.axes[0], t.axes[1], t.axes[2], t.axes[3], t.axes[4], t.axes[5]);
				AsciiString beats, fears;
				beats.translate(t.beats);
				fears.translate(t.fears);
				printf("SELFTEST armory: %s $%d hp %d range %d icon %d about %d | %s | %s\n", name.c_str(), t.price, t.health, t.range, t.icon != nullptr, t.about.getLength(), beats.str(), fears.str());
			}
			s_row.push_back(t);
		}
		s_place = max(0, min((Int)s_row.size() - 1, s_place));
	}

	void turnTo()
	{
		s_zoomTo = 1.0f;
		if (!s_touched)
			s_yaw = -0.90f;
	}

	void choose( Int newArmy, Int kind, Int place )
	{
		s_army = max(0, min((Int)ARMIES - 1, newArmy));
		s_look = UASkin_chosen(army().faction);
		s_gear = UASkin_gear(army().faction);
		if ((kind == MEN) != (s_kind == MEN))
			s_zoomTo = 1.0f;
		s_kind = max(0, min((Int)KINDS - 1, kind));
		s_place = place;
		s_better = 0;
		fillRow();
	}

	// ---- where things stand, 1280 x 720
	struct Box { Real x, y, w, h; };
	Bool over( const Box& b ) { return isOver(b.x, b.y, b.w, b.h); }
	Box armyBox( Int i ) { return { 165.0f + i * 116.0f + (i > 3 ? 28.0f : 0.0f), 74.0f, 110.0f, 38.0f }; }
	Box kindBox( Int i ) { return { 40.0f + i * 92.0f, 556.0f, 86.0f, 32.0f }; }
	Box lookBox( Int i ) { return { 41.0f + (i & 1) * 124.0f, s_skinsAt + (i >> 1) * 90.0f, 116.0f, 82.0f }; }
	Box skinsBox() { return { 221.0f, s_buttonAt, 120.0f, 30.0f }; }
	const Box COUNTRY = { 32.0f, 122.0f, 318.0f, 64.0f };		// the line of the army over the machine
	Box weatherBox( Int i ) { return { 880.0f + i * 72.0f, 556.0f, 72.0f, 32.0f }; }
	Box thingBox( Int i ) { return { 40.0f + i * 72.0f, 598.0f, 64.0f, 64.0f }; }
	const Box BACK = { 40.0f, 676.0f, 90.0f, 30.0f };

	/// what stands at the left goes when the machine is brought near, it would lie on its hull
	Real s_ink = 1.0f;
	Color ink( Int hex, Int alpha = 255 ) { return rgb(hex, (Int)(alpha * s_ink)); }

	typedef const WideChar *const Names[AXES][2];
	Names OF_ARMY = { { L"\u041f\u0456\u0445\u043e\u0442\u0430", L"Infantry" }, { L"\u0422\u0435\u0445\u043d\u0456\u043a\u0430", L"Vehicles" }, { L"\u041d\u0435\u0431\u043e", L"Air" },
			{ L"\u0414\u0430\u043b\u0435\u043a\u0438\u0439 \u0432\u043e\u0433\u043e\u043d\u044c", L"Long fire" }, { L"\u041e\u0431\u043e\u0440\u043e\u043d\u0430", L"Defence" }, { L"\u0413\u0440\u043e\u0448\u0456", L"Money" } };
	Names OF_MACHINE = { { L"\u0411\u0440\u043e\u043d\u044f", L"Armour" }, { L"\u0412\u043e\u0433\u043e\u043d\u044c", L"Fire" }, { L"\u0414\u0430\u043b\u044c\u043d\u0456\u0441\u0442\u044c", L"Range" }, { L"\u0428\u0432\u0438\u0434\u043a\u0456\u0441\u0442\u044c", L"Speed" }, { L"\u041e\u0433\u043b\u044f\u0434", L"Sight" }, { L"\u0426\u0456\u043d\u0430", L"Price" } };

	/// six strengths, 0..1. middle: a thin line to compare with, or null
	void drawFigure( Real cx, Real cy, Real r, Names& names, const Real *axes, const Real *middle )
	{
		static Real s_now[AXES] = { 0 };
		static UnsignedInt s_last = 0;
		const UnsignedInt now = timeGetTime();
		const Real way = min(1.0f, (now - s_last) / 1000.0f * 9.0f);
		s_last = now;
		ICoord2D at[AXES], mid[AXES], edge[AXES];
		const ICoord2D centre = { left() + px(cx), top() + px(cy) };
		Int best = 0;
		for (Int i = 0; i < AXES; ++i)
		{
			s_now[i] += (axes[i] - s_now[i]) * way;
			if (axes[i] > axes[best])
				best = i;
			const Real turn = (i * 60.0f - 90.0f) * (Real)PI / 180.0f, c = cosf(turn), s = sinf(turn);
			const Real a = r * s_now[i], m = middle ? r * middle[i] : 0.0f;
			at[i].x = centre.x + px(c * a); at[i].y = centre.y + px(s * a);
			mid[i].x = centre.x + px(c * m); mid[i].y = centre.y + px(s * m);
			edge[i].x = centre.x + px(c * r); edge[i].y = centre.y + px(s * r);
		}
		for (Int i = 0; i < AXES; ++i)
			TheDisplay->uaDrawTriangle(centre, edge[i], edge[(i + 1) % AXES], ink(PLATE, 190));
		for (Int ring = 1; ring <= 3; ++ring)
			for (Int i = 0; i < AXES; ++i)
			{
				const ICoord2D &a = edge[i], &b = edge[(i + 1) % AXES];
				TheDisplay->drawLine(centre.x + (a.x - centre.x) * ring / 3, centre.y + (a.y - centre.y) * ring / 3, centre.x + (b.x - centre.x) * ring / 3, centre.y + (b.y - centre.y) * ring / 3,
					max(1.0f, scale()), ink(STEEL, ring == 3 ? 230 : 110));
			}
		for (Int i = 0; i < AXES; ++i)
			TheDisplay->drawLine(centre.x, centre.y, edge[i].x, edge[i].y, max(1.0f, scale()), ink(STEEL, 90));
		for (Int i = 0; i < AXES; ++i)
			TheDisplay->uaDrawTriangle(centre, at[i], at[(i + 1) % AXES], ink(AMBER, 88));
		for (Int i = 0; middle && i < AXES; ++i)
			TheDisplay->drawLine(mid[i].x, mid[i].y, mid[(i + 1) % AXES].x, mid[(i + 1) % AXES].y, max(1.0f, scale()), ink(TEXT, 105));
		for (Int i = 0; i < AXES; ++i)
			TheDisplay->drawLine(at[i].x, at[i].y, at[(i + 1) % AXES].x, at[(i + 1) % AXES].y, max(1.0f, 2.0f * scale()), ink(BRIGHT));
		for (Int i = 0; i < AXES; ++i)
		{
			char key[16];
			snprintf(key, sizeof(key), "arm_axis%d", i);
			const Bool lit = axes[i] >= axes[best] - 0.036f;
			const Real turn = (i * 60.0f - 90.0f) * (Real)PI / 180.0f, x = cx + cosf(turn) * (r + 9.0f), y = cy + sinf(turn) * (r + 13.0f);
			const Int align = i == 0 || i == 3 ? 0 : i < 3 ? -1 : 1;
			const UnicodeString name(UA_T(names[i][0], names[i][1]));
			text(key, name, lit ? STRONG : BODY, 14.0f, align == 0 ? x - 80.0f : align < 0 ? x : x - 160.0f, y - 10.0f, 160.0f, 20.0f, align, lit ? ink(BRIGHT) : ink(TEXT), TRUE);
		}
	}

	void drawArmies()
	{
		for (Int i = 0; i < ARMIES; ++i)
		{
			const Army& a = LIST[i];
			const Box b = armyBox(i);
			char key[16];
			snprintf(key, sizeof(key), "arm_a%d", i);
			const Bool on = i == s_army;
			const Real warm = glow(key, on || over(b));
			const Int camp = a.west ? 0x4e8af0 : 0xde4a38;
			fill(b.x, b.y, b.w, b.h, rgb(on ? 0x1b2016 : PLATE, on ? 245 : 214));
			fill(b.x + 4.0f, b.y + b.h - 5.0f, b.w - 8.0f, 2.0f, rgb(camp, on ? 255 : 150));
			edge(b.x, b.y, b.w, b.h, warm, on);
			AsciiString sign;
			sign.format("UA_Army_%s", a.faction);
			if (const Image *image = TheMappedImageCollection->findImageByName(sign))
				TheDisplay->drawImage(image, left() + px(b.x + 6.0f), top() + px(b.y + 5.0f), left() + px(b.x + 32.0f), top() + px(b.y + 31.0f));
			text(key, UnicodeString(UALang_english() && i == 7 ? L"N. Korea" : UA_T(a.name, a.nameEn)), TITLE, 17.0f, b.x + 37.0f, b.y, b.w - 38.0f, b.h - 2.0f, -1, on ? rgb(BRIGHT) : rgb(TEXT, 205 + (Int)(50 * warm)), TRUE);
		}
	}

	/// the first sentence about the army; of a long one what stands before the colon
	UnicodeString inShort( const Army& a )
	{
		std::wstring all(UA_T(a.strong, a.strongEn));
		all = all.substr(0, min(all.find(L'.'), all.size()));
		if (all.size() > 44 && all.find(L':') != std::wstring::npos)
			all = all.substr(0, all.find(L':'));
		return UnicodeString((all + L".").c_str());
	}

	/// one small line about the army; a click opens all there is to know, in the place of the machine
	Real drawCountry()
	{
		const Army& a = army();
		const Real warm = glow("arm_land", over(COUNTRY));
		if (warm > 0.02f && s_ink > 0.95f)
			rowLight(COUNTRY.x, COUNTRY.y, COUNTRY.w, COUNTRY.h, warm);
		AsciiString sign;
		sign.format("UA_Army_%s", a.faction);
		if (const Image *image = TheMappedImageCollection->findImageByName(sign))
			TheDisplay->drawImage(image, left() + px(41.0f), top() + px(128.0f), left() + px(67.0f), top() + px(154.0f), ink(0xffffff));
		text("arm_name", UnicodeString(UA_T(a.name, a.nameEn)), TITLE, 23.0f, 76.0f, 126.0f, 230.0f, 30.0f, -1, s_told || warm > 0.5f ? ink(BRIGHT) : ink(TEXT), s_ink > 0.95f);
		// an arrow: down there is more, up it closes
		const Real x = 331.0f, y = 141.0f, h = s_told ? -4.0f : 4.0f;
		const ICoord2D tip = { left() + px(x), top() + px(y + h) }, one = { left() + px(x - 7.0f), top() + px(y - h) }, two = { left() + px(x + 7.0f), top() + px(y - h) };
		TheDisplay->uaDrawTriangle(s_told ? two : one, s_told ? one : two, tip, ink(warm > 0.5f || s_told ? BRIGHT : MUTED));
		if (s_told)
			return 164.0f;
		return 157.0f + block("arm_short", inShort(a), BODY, 14.0f, 41.0f, 157.0f, 300.0f, ink(TEXT, 215), s_ink > 0.95f);
	}

	void drawAbout( Real y )
	{
		const Army& a = army();
		y += block("arm_strong", UnicodeString(UA_T(a.strong, a.strongEn)), STRONG, 17.0f, 41.0f, y, 306.0f, ink(TEXT), s_ink > 0.95f);
		Real own[AXES], middle[AXES];
		for (Int i = 0; i < AXES; ++i)
		{
			Real sum = 0.0f;
			for (const Army& one : LIST)
				sum += one.axes[i];
			own[i] = (a.axes[i] - 0.8f) / 4.2f;
			middle[i] = (sum / (Real)ARMIES - 0.8f) / 4.2f;
		}
		y = max(270.0f, y + 26.0f);
		drawFigure(190.0f, y + 70.0f, 66.0f, OF_ARMY, own, middle);
		y += 166.0f;
		text("arm_weakT", UnicodeString(UA_T(L"\u0421\u043b\u0430\u0431\u043a\u0435 \u043c\u0456\u0441\u0446\u0435", L"Weak spot")), STRONG, 14.0f, 41.0f, y, 200.0f, 18.0f, -1, ink(0xff9b86), s_ink > 0.95f);
		y += 18.0f + block("arm_weak", UnicodeString(UA_T(a.weak, a.weakEn)), BODY, 14.0f, 41.0f, y + 18.0f, 310.0f, ink(TEXT), s_ink > 0.95f) + 5.0f;
		text("arm_sideT", UnicodeString(UA_T(L"\u0414\u043e\u0431\u0440\u0435 \u043f\u043e\u0440\u0443\u0447", L"Good beside it")), STRONG, 14.0f, 41.0f, y, 200.0f, 18.0f, -1, ink(a.west ? SOFT_WEST : SOFT_EAST), s_ink > 0.95f);
		block("arm_side", UnicodeString(UA_T(a.beside, a.besideEn)), BODY, 14.0f, 41.0f, y + 18.0f, 310.0f, ink(TEXT), s_ink > 0.95f);
	}

	// ---- what a soldier can put on. One choice for all soldiers of the army, as with the paints of the machines
	struct Wear { Int bit; const WideChar *name, *nameEn; };
	const Wear WEARS[] = {
		{ UAWEAR_GLASSES, L"\u041e\u043a\u0443\u043b\u044f\u0440\u0438", L"Glasses" },
		{ UAWEAR_GOGGLES, L"\u0417\u0430\u0445\u0438\u0441\u043d\u0430 \u043c\u0430\u0441\u043a\u0430", L"Goggles" },
		{ UAWEAR_NIGHT, L"\u041d\u0456\u0447\u043d\u0435 \u0431\u0430\u0447\u0435\u043d\u043d\u044f", L"Night vision" },
		{ UAWEAR_HELMET, L"\u0406\u043d\u0448\u0438\u0439 \u0448\u043e\u043b\u043e\u043c", L"Other helmet" },
	};
	enum { WEAR_COUNT = 4 };
	Box wearBox( Int i ) { return { 41.0f, s_skinsAt + i * 42.0f, 240.0f, 36.0f }; }

	Int gearOf( Int worn )
	{
		if (s_kind != MEN || s_row.empty() || !g_uaDioramaGear)
			return 0;
		const Thing& t = s_row[s_place];
		return g_uaDioramaGear(t.thing, t.change && !t.change->model.empty() ? t.change->model.c_str() : nullptr, worn);
	}

	void drawWears( Real y )
	{
		s_skinsAt = y;
		const Int there = gearOf(s_gear);
		for (Int i = 0; i < WEAR_COUNT; ++i)
		{
			const Box b = wearBox(i);
			const Bool can = (there & WEARS[i].bit) != 0, on = can && (s_gear & WEARS[i].bit) != 0;
			char key[16];
			snprintf(key, sizeof(key), "arm_w%d", i);
			const Real warm = can ? glow(key, over(b)) : 0.0f;
			fill(b.x, b.y, b.w, b.h, rgb(0x141a10, 170 + (Int)(60 * warm)));
			frame(b.x + 10.0f, b.y + 10.0f, 16.0f, 16.0f, rgb(on ? BRIGHT : can ? TEXT : STEEL));
			if (on)
				fill(b.x + 14.0f, b.y + 14.0f, 8.0f, 8.0f, rgb(BRIGHT));
			text(key, UnicodeString(UA_T(WEARS[i].name, WEARS[i].nameEn)), STRONG, 15.0f, b.x + 38.0f, b.y, b.w - 44.0f, b.h, -1, rgb(on || warm > 0.5f ? BRIGHT : can ? TEXT : MUTED));
			edge(b.x, b.y, b.w, b.h, warm, on);
		}
		block("arm_look", UnicodeString(UA_T(L"\u041e\u0434\u0438\u043d \u0432\u0438\u0431\u0456\u0440 \u0434\u043b\u044f \u0432\u0441\u0456\u0445 \u0431\u0456\u0439\u0446\u0456\u0432 \u0430\u0440\u043c\u0456\u0457. \u041b\u0438\u0448\u0435 \u0432\u0438\u0433\u043b\u044f\u0434, \u0441\u0438\u043b\u0438 \u043d\u0435 \u0434\u043e\u0434\u0430\u0454.", L"One choice for all soldiers of the army. Only looks, no strength.")), BODY, 14.0f, 41.0f, wearBox(WEAR_COUNT - 1).y + 46.0f, 300.0f, rgb(TEXT), TRUE);
	}

	Bool wear( Int i )
	{
		const Int bit = WEARS[i].bit;
		if (!(gearOf(s_gear) & bit))
			return FALSE;
		s_gear ^= bit;
		if (s_gear & bit & (UAWEAR_GLASSES | UAWEAR_GOGGLES))			// both cover the eyes
			s_gear &= ~((UAWEAR_GLASSES | UAWEAR_GOGGLES) & ~bit);
		UASkin_wear(army().faction, s_gear);
		return TRUE;
	}

	Bool skinned() { return s_kind == MEN ? gearOf(0) != 0 : s_kind != BASE && s_kind != BASE && UASkin_has(army().faction); }

	/// the paints of the army on the machine that is looked at; one that is not earned yet can be tried on, but does not go into a match
	Real drawSkins( UADiorama what, Real y )
	{
		s_skinsAt = y;
		Int asked = s_look;
		for (Int i = 0; i < UASKIN_COUNT; ++i)
			if (over(lookBox(i)))
				asked = i;
		for (Int i = 0; i < UASKIN_COUNT; ++i)
		{
			const Box b = lookBox(i);
			char key[16];
			snprintf(key, sizeof(key), "arm_l%d", i);
			const Bool open = UASkin_earned(army().faction, i);
			const Real warm = glow(key, over(b)), low = 21.0f, high = b.h - low;
			what.ground = rgb(0x59624e);
			what.groundHigh = rgb(0x6c7662);
			fill(b.x, b.y, b.w, high, what.ground);
			fill(b.x, b.y, b.w, high * 0.55f, what.groundHigh);
			if (g_uaDioramaTile)
			{
				what.color = UASkin_color(what.color, i);
				g_uaDioramaTile(what, i, left() + px(b.x), top() + px(b.y), px(b.w), px(high));
			}
			if (!open)
			{
				fill(b.x, b.y, b.w, high, rgb(0x0a0e08, 80 - (Int)(60 * warm)));
				fill(b.x, b.y, 24.0f, 22.0f, rgb(0x0a0e08, 215));
				frame(b.x + 8.0f, b.y + 4.0f, 8.0f, 8.0f, rgb(BRIGHT));		// a small lock, no rim
				fill(b.x + 6.0f, b.y + 9.0f, 12.0f, 9.0f, rgb(BRIGHT));
			}
			fill(b.x, b.y + high, b.w, low, rgb(0x141a10));
			snprintf(key, sizeof(key), "arm_n%d", i);
			text(key, UASkin_name(army().faction, i), STRONG, 14.0f, b.x, b.y + high, b.w, low, 0, i == s_look ? rgb(BRIGHT) : open ? rgb(TEXT) : rgb(MUTED));
			edge(b.x, b.y, b.w, b.h, warm, i == s_look);
		}
		const Box last = lookBox(UASKIN_COUNT - 1);
		const UnicodeString todo = UASkin_howTo(army().faction, asked);
		block("arm_look", todo.isEmpty() ? UnicodeString(UA_T(L"\u041e\u0434\u0438\u043d \u0441\u043a\u0456\u043d \u043d\u0430 \u0432\u0441\u044e \u0442\u0435\u0445\u043d\u0456\u043a\u0443 \u0430\u0440\u043c\u0456\u0457", L"One skin for all vehicles of the army")) : todo, BODY, 14.0f, last.x - 124.0f, last.y + last.h + 8.0f, 300.0f, todo.isEmpty() ? rgb(MUTED) : rgb(BRIGHT), FALSE);
		return last.y + last.h + 8.0f + 38.0f;
	}

	/// changes the text of the card for the skins and back; it stays in its place, so that a second press undoes the first
	void drawButton( Real y )
	{
		s_buttonAt = y;
		const Box b = skinsBox();
		const Real warm = glow("arm_skins", over(b));
		const Real down = plate(b.x, b.y, b.w, b.h, warm, DARK, (Int)(255 * s_ink));
		text("arm_skins", s_skins ? UnicodeString(UA_T(L"\u041e\u043f\u0438\u0441", L"Description")) : UnicodeString(UA_T(L"\u0421\u043a\u0456\u043d\u0438", L"Skins")), TITLE, 17.0f, b.x, b.y + down, b.w, b.h, 0, ink(BRIGHT));
	}

	/// a small switch under the name: the machine as built, then as it looks once bought better
	Box betterBox( Int i, Int all ) { return { 41.0f + i * 300.0f / all, s_betterAt, 300.0f / all - 6.0f, 24.0f }; }
	void drawBetter( const Thing& t, Real y )
	{
		s_betterAt = y;
		const Int all = (Int)t.looks.size();
		for (Int i = 0; i < all; ++i)
		{
			const Box b = betterBox(i, all);
			char key[16];
			snprintf(key, sizeof(key), "arm_b%d", i);
			const Real warm = glow(key, over(b));
			UnicodeString tag;
			tag.translate(AsciiString(betterOf(t.looks[i])->tag));
			fill(b.x, b.y, b.w, b.h, ink(0x141a10, i == s_better ? 235 : 150));
			fill(b.x, b.y + b.h - 2.0f, b.w, 2.0f, ink(i == s_better ? BRIGHT : STEEL, i == s_better ? 255 : 120 + (Int)(120 * warm)));
			text(key, tag, STRONG, 14.0f, b.x, b.y, b.w, b.h - 2.0f, 0, ink(i == s_better || warm > 0.5f ? BRIGHT : TEXT));
		}
	}

	/// the machine: everything written stands in the left column, the rest of the screen is its own
	void drawMachine( const Thing& t, const UADiorama& what, Real y )
	{
		const Real x = 41.0f, w = 300.0f;
		const Bool shadow = s_ink > 0.95f;
		fill(x, y, w, 1.0f, ink(STEEL, 200));
		Real at = y + 7.0f;
		const Bool several = t.looks.size() > 1;
		const Better *bought = several && s_better > 0 && s_better < (Int)t.looks.size() ? betterOf(t.looks[s_better]) : nullptr;
		const UnicodeString name = bought ? UnicodeString(UA_T(bought->nameUA, bought->nameEN)) : t.name;
		text("arm_tName", name, TITLE, 25.0f * min(1.0f, max(0.62f, 22.0f / max(1, name.getLength()))), x, at, w, 36.0f, -1, ink(BRIGHT), shadow);
		at += 39.0f;
		UnicodeString price;
		price.format(L"%d $", t.price);
		if (t.price > 0)
			text("arm_price", price, STRONG, 19.0f, x, at, 150.0f, skinned() ? 30.0f : 24.0f, -1, ink(BRIGHT), shadow);
		if (skinned())
			drawButton(at);
		if (skinned() || t.price > 0)
			at += skinned() ? 38.0f : 29.0f;
		if (several)
		{
			drawBetter(t, at);
			at += 29.0f;
		}
		if (s_skins && skinned())
		{
			if (s_kind == MEN)
				drawWears(at + 4.0f);
			else
				drawSkins(what, at + 4.0f);
			return;
		}
		// what it is good against and what it should keep away from: only whole words of a long list
		struct Fact { const WideChar *ukrainian, *english; UnicodeString value; };
		UnicodeString health, range;
		health.format(L"%d", t.health);
		range.format(L"%d", t.range);
		const Fact FACTS[] = { { L"\u041c\u0456\u0446\u043d\u0456\u0441\u0442\u044c", L"Health", t.health > 1 ? health : UnicodeString() }, { L"\u0414\u0430\u043b\u044c\u043d\u0456\u0441\u0442\u044c", L"Range", t.range > 20 ? range : UnicodeString() },
			{ L"\u041d\u0438\u0449\u0438\u0442\u044c", L"Beats", t.beats }, { L"\u0411\u043e\u0457\u0442\u044c\u0441\u044f", L"Fears", t.fears } };
		// the figure and the four rows have one place for every machine; the text has three lines above them
		const Bool figure = s_kind != BASE;
		const UnicodeString about = bought ? UnicodeString(UA_T(L"\u0422\u0430\u043a\u0430 \u043c\u0430\u0448\u0438\u043d\u0430 \u043f\u0456\u0441\u043b\u044f \u043f\u043e\u043a\u0440\u0430\u0449\u0435\u043d\u043d\u044f \u0432 \u0431\u043e\u044e. \u0426\u0438\u0444\u0440\u0438 \u043d\u0438\u0436\u0447\u0435 \u0434\u043b\u044f \u0437\u0432\u0438\u0447\u0430\u0439\u043d\u043e\u0457.", L"This machine once upgraded in a match. The numbers below are of the plain one.")) : t.about;
		if (!about.isEmpty())
			at += block("arm_about", about, BODY, 14.0f, x, at, w, ink(TEXT), shadow, figure ? 54.0f : 176.0f) + 12.0f;
		if (figure)
		{
			drawFigure(x + w * 0.5f, several ? 412.0f : 396.0f, several ? 36.0f : 50.0f, OF_MACHINE, t.axes, nullptr);		// the switch takes a line
			at = 472.0f;
		}
		Int line = 0;
		for (const Fact& f : FACTS)
			if (!f.value.isEmpty())
			{
				char key[16];
				snprintf(key, sizeof(key), "arm_f%d", line);
				text(key, UnicodeString(UA_T(f.ukrainian, f.english)), BODY, 14.0f, x, at, 120.0f, 18.0f, -1, ink(MUTED), shadow);
				snprintf(key, sizeof(key), "arm_v%d", line++);
				UnicodeString value = f.value;
				if (value.getLength() > 31)
				{
					const std::wstring all(value.str());
					value.set(all.substr(0, all.rfind(L',', 31)).c_str());
				}
				text(key, value, STRONG, 14.0f, x + 80.0f, at, w - 80.0f, 18.0f, 1, ink(TEXT), shadow);
				at += 19.0f;
			}
	}

	void drawColumn( const UADiorama& what )
	{
		// what is written goes when the machine is brought near, it would lie on its hull; the skins stay, somebody looks closely at them
		s_ink = s_kind == MEN || (s_skins && skinned() && !s_told) ? 1.0f : 1.0f - min(1.0f, max(0.0f, (s_zoom - 1.12f) / 0.33f));
		if (s_ink < 0.02f)
			return;
		const Real y = drawCountry() + 9.0f;
		if (s_told)
			drawAbout(y);
		else if (!s_row.empty())
			drawMachine(s_row[s_place], what, y);
	}

	void tab( const char *key, const Box& b, const UnicodeString& name, Bool on, Real size )
	{
		const Real warm = glow(key, on || over(b));
		if (on)
			fill(b.x, b.y, b.w, 2.0f, rgb(AMBER));
		text(key, name, TITLE, size, b.x, b.y, b.w, b.h, 0, on ? rgb(BRIGHT) : rgb(TEXT, 190 + (Int)(65 * warm)), TRUE);
	}

	void drawRow()
	{
		static const WideChar *const KINDS_[KINDS][2] = { { L"\u041f\u0456\u0445\u043e\u0442\u0430", L"Infantry" }, { L"\u0422\u0435\u0445\u043d\u0456\u043a\u0430", L"Vehicles" }, { L"\u0410\u0432\u0456\u0430\u0446\u0456\u044f", L"Aircraft" }, { L"\u0414\u0440\u043e\u043d\u0438", L"Drones" }, { L"\u0411\u0430\u0437\u0430", L"Base" } };
		static const WideChar *const WEATHER[UADIO_COUNT][2] = { { L"\u0414\u0435\u043d\u044c", L"Day" }, { L"\u0412\u0435\u0447\u0456\u0440", L"Evening" }, { L"\u041d\u0456\u0447", L"Night" }, { L"\u0414\u043e\u0449", L"Rain" }, { L"\u0422\u0443\u043c\u0430\u043d", L"Fog" } };
		char key[24];
		for (Int i = 0; i < KINDS; ++i)
		{
			snprintf(key, sizeof(key), "arm_k%d", i);
			tab(key, kindBox(i), UnicodeString(UA_T(KINDS_[i][0], KINDS_[i][1])), i == s_kind, 18.0f);
		}
		for (Int i = 0; i < UADIO_COUNT; ++i)
		{
			snprintf(key, sizeof(key), "arm_w%d", i);
			tab(key, weatherBox(i), UnicodeString(UA_T(WEATHER[i][0], WEATHER[i][1])), i == (Int)s_weather, 18.0f);
		}
		for (Int i = 0; i < (Int)s_row.size(); ++i)
		{
			const Box b = thingBox(i);
			snprintf(key, sizeof(key), "arm_t%d", i);
			const Real warm = glow(key, over(b));
			fill(b.x, b.y, b.w, b.h, rgb(0x20251b, 235));
			if (s_row[i].icon)
			{
				const Int c = i == s_place ? 255 : 200 + (Int)(55 * warm);
				TheDisplay->drawImage(s_row[i].icon, left() + px(b.x), top() + px(b.y), left() + px(b.x + b.w), top() + px(b.y + b.h), GameMakeColor(c, c, c, 255));
			}
			edge(b.x, b.y, b.w, b.h, warm, i == s_place);
		}
		text("arm_back", UnicodeString(UA_T(L"\u041d\u0430\u0437\u0430\u0434", L"Back")), TITLE, 18.0f, BACK.x, BACK.y, BACK.w, BACK.h, -1, over(BACK) ? rgb(BRIGHT) : rgb(TEXT), TRUE);
		text("arm_help", UnicodeString(UA_T(L"\u0422\u044f\u0433\u043d\u0438 \u043c\u0438\u0448\u0435\u044e, \u0449\u043e\u0431 \u043f\u043e\u043a\u0440\u0443\u0442\u0438\u0442\u0438. \u041a\u043e\u043b\u0456\u0449\u0430\u0442\u043a\u043e \u043d\u0430\u0431\u043b\u0438\u0436\u0430\u0454.", L"Drag to turn. The wheel comes closer.")), BODY, 14.0f, 340.0f, BACK.y, 600.0f, BACK.h, 0, rgb(MUTED), TRUE);
	}

	/// the text stands on dark: left column and the lower edge
	void drawShade()
	{
		UAScene_veil(0.58f, 0.36f);
		const Int H = TheDisplay->getHeight(), from = H * (s_kind == MEN ? 62 : 70) / 100, steps = max(1, (H - from) / 2);		// fine steps, wide ones are seen as stripes on a white cloud
		for (Int i = 0; i < steps; ++i)
		{
			const Int y0 = from + (H - from) * i / steps, y1 = from + (H - from) * (i + 1) / steps;
			TheDisplay->drawFillRect(0, y0, TheDisplay->getWidth(), y1 - y0, GameMakeColor(5, 7, 5, min(212, 330 * (i + 1) / steps)));
		}
	}

	void follow()
	{
		const UnsignedInt now = timeGetTime();
		const Real dt = min(0.1f, (now - s_drawn) / 1000.0f);
		s_drawn = now;
		if (s_dragged && TheMouse)
		{
			const MouseIO *m = TheMouse->getMouseStatus();
			s_yaw += (m->pos.x - s_dragAt.x) * 0.0085f / scale();
			s_pitch = min(0.75f, max(0.04f, s_pitch + (m->pos.y - s_dragAt.y) * 0.004f / scale()));
			s_dragAt = m->pos;
		}
		else if (!s_touched && !s_steady && !UAScene_calm())
			s_yaw += s_kind == MEN ? 0.0f : dt * 0.16f;			// it turns by itself until somebody takes it
		if (s_kind == MEN)
		{
			// the side at which he leans comes to the front the short way, and stays there
			const Real best = -0.64f, turn = 2.0f * (Real)PI, off = s_yaw - best - turn * floorf((s_yaw - best) / turn + 0.5f), kept = min(0.55f, max(-0.45f, off));
			s_yaw = best + off + (kept - off) * min(1.0f, dt * 5.0f);
		}
		s_zoom += (s_zoomTo - s_zoom) * min(1.0f, dt * 9.0f);
	}

	/// a quiet loop of the hall: comes and goes softly, follows the volume of the effects
	struct Murmur
	{
		const char *name;
		AudioHandle handle;
		Real level, told;

		void stop()
		{
			if (handle && TheAudio)
				TheAudio->removeAudioEvent(handle);
			handle = 0;
			level = told = 0.0f;
		}

		void run( Real want, Real dt )
		{
			const AudioEventInfo *info = TheAudio ? TheAudio->findAudioEventInfo(name) : nullptr;
			if (!info)
				return;
			level = level < want ? min(want, level + dt * 0.6f) : max(want, level - dt * 0.9f);
			if (level < 0.03f)
			{
				if (want <= 0.0f && handle)
					stop();
				return;
			}
			if (!handle || fabsf(level - told) > 0.02f)
				TheAudio->setAudioEventVolumeOverride(name, info->m_volume * (told = level));
			if (!handle)
			{
				AudioEventRTS loop(name);
				handle = TheAudio->addAudioEvent(&loop);
				if (getenv("UA_SELFTEST"))
					fprintf(stderr, "[SELFTEST] sound %s: %s\n", name, TheAudio->isCurrentlyPlaying(handle) ? "plays" : "waits");
			}
		}
	};
	Murmur s_wind = { "UA_HallWind", 0, 0.0f, 0.0f }, s_rain = { "UA_HallRain", 0, 0.0f, 0.0f };
	UnsignedInt s_gunsAt = 0;		// when the front is heard from far away the next time

	void hear( const UADiorama& what )
	{
		static UnsignedInt s_heard = 0;
		const UnsignedInt now = timeGetTime();
		const Real dt = min(0.1f, (now - s_heard) / 1000.0f);
		s_heard = now;
		const Bool hall = what.thing && !what.house && !what.flies;
		s_wind.run(!hall ? 0.0f : what.weather == UADIO_RAIN ? 1.0f : what.weather == UADIO_FOG ? 0.45f : 0.7f, dt);
		s_rain.run(hall && what.weather == UADIO_RAIN ? 1.0f : 0.0f, dt);
		if (!s_gunsAt || !hall)
			s_gunsAt = now + 14000;
		else if ((Int)(now - s_gunsAt) >= 0 && TheAudio && TheAudio->findAudioEventInfo("UA_HallGuns"))
		{
			AudioEventRTS guns("UA_HallGuns");
			TheAudio->addAudioEvent(&guns);
			s_gunsAt = now + 26000 + (now * 7919u >> 4) % 30000;
		}
	}

	void hush()
	{
		s_wind.stop();
		s_rain.stop();
		s_gunsAt = 0;
	}

	void pageDraw( GameWindow *, WinInstanceData * )
	{
		fillRow();
		follow();
		UADiorama what;
		what.thing = s_row.empty() ? nullptr : s_row[s_place].thing;
		what.weather = s_weather;
		what.yaw = s_yaw;
		what.pitch = s_pitch;
		what.zoom = s_zoom;
		what.look = s_row.empty() || s_row[s_place].looks.empty() ? 0 : s_better;
		what.color = UASkin_color(army().west ? 0xFF2458E8 : 0xFFD8291C, s_look);
		what.model = !s_row.empty() && s_row[s_place].change && !s_row[s_place].change->model.empty() ? s_row[s_place].change->model.c_str() : nullptr;
		what.animation = what.model && !s_row[s_place].change->animation.empty() ? s_row[s_place].change->animation.c_str() : nullptr;
		// a soldier is shown at the main tank of his army; that tank has him beside it too
		readMap();
		const ThingTemplate *tank = TheThingFactory->findTemplate(AsciiString(TANKS[s_army]), FALSE);
		what.man = nullptr;
		what.manModel = what.manAnimation = nullptr;
		what.manNear = FALSE;
		if (s_kind == MEN && tank && !s_row.empty())
		{
			s_man = s_row[s_place].thing;
			s_manArmy = s_army;
			what.manNear = TRUE;
			what.thing = tank;
			const Change *change = changeOf(s_bodies, tank->getName());
			what.model = change && !change->model.empty() ? change->model.c_str() : nullptr;
			what.animation = what.model && !change->animation.empty() ? change->animation.c_str() : nullptr;
		}
		if (what.thing && what.thing == tank && s_manArmy == s_army && s_man)
		{
			what.man = s_man;
			const Change *change = changeOf(s_bodies, s_man->getName());
			what.manModel = change && !change->model.empty() ? change->model.c_str() : nullptr;
			what.manAnimation = what.manModel && !change->animation.empty() ? change->animation.c_str() : nullptr;
		}
		what.gear = s_gear;
		what.house = s_kind == BASE;
		what.flies = what.thing && what.thing->isKindOf(KINDOF_AIRCRAFT);
		what.calm = UAScene_calm() || s_steady;
		hear(what);
		if (!what.thing || !g_uaDioramaDraw)
			TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), GameMakeColor(14, 18, 12, 255));
		else
			g_uaDioramaDraw(what);
		if (s_bare)
			return;
		drawShade();
		UAFront_drawRow(UAFRONT_ARMIES);
		drawArmies();
		drawColumn(what);
		drawRow();
	}

	void close()
	{
		if (s_page)
			TheWindowManager->winDestroy(s_page);
	}

	/// TRUE: something was under the pointer
	Bool press()
	{
		for (Int i = 0; i < ARMIES; ++i)
			if (over(armyBox(i)))
			{
				choose(i, s_kind, 0);
				return TRUE;
			}
		for (Int i = 0; i < KINDS; ++i)
			if (over(kindBox(i)))
			{
				s_told = FALSE;
				choose(s_army, i, 0);
				return TRUE;
			}
		const Bool written = s_ink > 0.3f;
		if (written && over(COUNTRY))
		{
			s_told = !s_told;
			return TRUE;
		}
		if (written && !s_told && skinned() && !s_row.empty() && over(skinsBox()))
		{
			s_skins = !s_skins;
			return TRUE;
		}
		if (written && !s_told && !s_row.empty())
			for (Int i = 0, all = (Int)s_row[s_place].looks.size(); i < all; ++i)
				if (over(betterBox(i, all)))
				{
					s_better = i;
					return TRUE;
				}
		if (s_skins && !s_told && s_kind == MEN && skinned())
			for (Int i = 0; i < WEAR_COUNT; ++i)
				if (over(wearBox(i)) && wear(i))
					return TRUE;
		if (s_skins && !s_told && s_kind != MEN && skinned() && !s_row.empty())
			for (Int i = 0; i < UASKIN_COUNT; ++i)
				if (over(lookBox(i)))
				{
					s_look = i;
					UASkin_choose(army().faction, i);
					return TRUE;
				}
		for (Int i = 0; i < UADIO_COUNT; ++i)
			if (over(weatherBox(i)))
			{
				s_weather = (UADioramaWeather)i;
				return TRUE;
			}
		for (Int i = 0; i < (Int)s_row.size(); ++i)
			if (over(thingBox(i)))
			{
				s_told = FALSE;
				choose(s_army, s_kind, i);
				return TRUE;
			}
		return FALSE;
	}

	WindowMsgHandledType pageInput( GameWindow *, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		if (msg == GWM_LEFT_DOWN)
		{
			// screens and entries change on the release, as in the rest of the menu; here it is chosen or taken hold of
			if (press())
				click();
			else if (!over(BACK) && UAFront_rowAt() == UAFRONT_NOTHING && TheMouse)
			{
				s_dragged = s_touched = TRUE;
				s_dragAt = TheMouse->getMouseStatus()->pos;
			}
		}
		else if (msg == GWM_LEFT_UP)
		{
			if (s_dragged)
				s_dragged = FALSE;
			else if (over(BACK))
			{
				click();
				close();
			}
			else
			{
				const UAFrontEntry at = UAFront_rowAt();
				if (at != UAFRONT_NOTHING && at != UAFRONT_ARMIES)
				{
					s_wanted = at;
					close();
					if (g_uaMenuOverlay)		// the main screen lies below and takes the entry from here
						TheWindowManager->winSendInputMsg(g_uaMenuOverlay, GWM_LEFT_UP, 0, 0);
				}
			}
		}
		else if (msg == GWM_WHEEL_UP)
			s_zoomTo = min(2.4f, s_zoomTo * 1.15f);
		else if (msg == GWM_WHEEL_DOWN)
			s_zoomTo = max(0.6f, s_zoomTo / 1.15f);
		return msg == GWM_CHAR ? MSG_IGNORED : MSG_HANDLED;
	}

	WindowMsgHandledType pageSystem( GameWindow *window, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		if (msg == GWM_DESTROY && (window == s_page || !s_page))
		{
			s_page = nullptr;
			s_dragged = FALSE;
			hush();
			if (TheDisplayStringManager)
				for (std::map<std::string, DisplayString *>::iterator it = s_blocks.begin(); it != s_blocks.end(); ++it)
					TheDisplayStringManager->freeDisplayString(it->second);
			s_blocks.clear();
			UADiorama nothing = {};
			if (g_uaDioramaDraw)
				g_uaDioramaDraw(nothing);
		}
		return msg == GWM_DESTROY ? MSG_HANDLED : MSG_IGNORED;
	}
}

void UAArmory_open()
{
	if (s_page || !TheWindowManager || !TheDisplay || !TheThingFactory)
		return;
	s_man = nullptr;
	s_page = TheWindowManager->winCreate(nullptr, WIN_STATUS_ENABLED | WIN_STATUS_NO_FOCUS, 0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), pageSystem, nullptr);
	if (!s_page)
		return;
	s_page->winSetInputFunc(pageInput);
	s_page->winSetDrawFunc(pageDraw);
	TheWindowManager->winSetModal(s_page);
	s_rowArmy = -1;					// the rules may have been read anew since then
	s_touched = s_dragged = FALSE;
	s_drawn = timeGetTime();
	s_look = UASkin_chosen(army().faction);
	s_gear = UASkin_gear(army().faction);
	s_better = 0;
	s_skins = s_told = FALSE;
	turnTo();
}

UAFrontEntry UAArmory_takeEntry()
{
	const UAFrontEntry was = s_wanted;
	s_wanted = UAFRONT_NOTHING;
	return was;
}

Bool UAArmory_isOpen() { return s_page != nullptr; }

Bool UAArmory_key( UnsignedByte key )
{
	if (key != KEY_ESC || !s_page)
		return FALSE;
	close();
	return TRUE;
}

void UAArmory_test( Int which, Int kind, Int place, Int weather, Real turn, Real zoom )
{
	UAArmory_open();
	s_steady = TRUE;
	choose(which, kind, place);
	s_weather = (UADioramaWeather)max(0, min((Int)UADIO_COUNT - 1, weather % 10));
	s_gear = weather / 10;		// 10 = glasses, 20 = goggles, 40 = night sight, 80 = the other helmet; not kept
	s_yaw = turn * (Real)PI / 180.0f;
	s_bare = zoom < 0.0f;
	s_told = fabsf(zoom - 1.01f) < 0.002f;		// 1.01 = the text of the army is open, 1.02 = the skins
	s_skins = zoom > 1.018f && zoom < 1.034f;
	s_look = s_skins ? (Int)((zoom - 1.02f) * 250.0f + 0.5f) : 0;		// 1.024, 1.028, 1.032 = tried on
	s_better = zoom > 1.038f && zoom < 1.054f ? (Int)((zoom - 1.04f) * 250.0f + 0.5f) : 0;		// 1.044, 1.048 = bought better
	s_zoom = s_zoomTo = fabsf(zoom);
}
