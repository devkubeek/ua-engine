// UA build: names of the rules that the engine asks for, before and after their renaming (tools of the rules, names.txt).
// The code uses the older ones; ourName gives the new one, or the same if there is none. Both sets of rules work.

#pragma once

#include <string.h>

inline const char *UANames_ours( const char *older )
{
	static const char *const NAMES[][2] =
	{
		{ "ChinaStandardMine", "CnStandardMine" },
		{ "Command_UAPow_UpgradeGLARebelCaptureBuilding", "Button_UACaptiveBetterDigFighterCaptureBuilding" },
		{ "Command_UpgradeAmericaAdvancedTraining", "Button_BetterUsNewerDrill" },
		{ "Command_UpgradeAmericaLaserMissiles", "Button_BetterUsRayMissiles" },
		{ "Command_UpgradeAmericaRangerCaptureBuilding", "Button_BetterUsRiflesCaptureBuilding" },
		{ "Command_UpgradeAmericaSupplyLines", "Button_BetterUsStoresLines" },
		{ "Command_UpgradeAmericaTOWMissile", "Button_BetterUsWireRocket" },
		{ "Command_UpgradeBTRGrenadeLauncher", "Button_BetterBTRGrenadeLauncher" },
		{ "Command_UpgradeBaath_IraqCamouflage", "Button_BetterIrHide" },
		{ "Command_UpgradeBlueDragonsGuidedShell", "Button_BetterBlueDragonsGuidedRound" },
		{ "Command_UpgradeBlueDragonsImprovedEngine", "Button_BetterBlueDragonsImprovedEngine" },
		{ "Command_UpgradeBodyArmor", "Button_BetterBodyArmor" },
		{ "Command_UpgradeChinaBlackNapalm", "Button_BetterCnDarkFireMix" },
		{ "Command_UpgradeChinaNationalism", "Button_BetterCnPride" },
		{ "Command_UpgradeChinaRedguardCaptureBuilding", "Button_BetterCnConscriptsCaptureBuilding" },
		{ "Command_UpgradeChinaSatelliteHackTwo", "Button_BetterCnOrbitTapTwo" },
		{ "Command_UpgradeChinaUraniumShells", "Button_BetterCnDenseShells" },
		{ "Command_UpgradeGLAAPRockets", "Button_BetterGLAAPRockets" },
		{ "Command_UpgradeGLARebelCaptureBuilding", "Button_BetterDigFighterCaptureBuilding" },
		{ "Command_UpgradeMBTUpgrade", "Button_BetterMBTBetter" },
		{ "Command_UpgradeMachbetMissile", "Button_BetterMachbetRocket" },
		{ "Command_UpgradeNukeWarhead", "Button_BetterAtomWarhead" },
		{ "Command_UpgradeStrela2Missile", "Button_BetterStrela2Rocket" },
		{ "Command_UpgradeTunguskaMissile", "Button_BetterTunguskaRocket" },
		{ "Command_UpgradeUADronesFPV", "Button_BetterUADronesFPV" },
		{ "Command_UpgradeUADronesFar", "Button_BetterUADronesFar" },
		{ "Command_UpgradeUADronesNight", "Button_BetterUADronesNight" },
		{ "Command_UpgradeUkraineBMPRocket", "Button_BetterUkBMPRocket" },
		{ "Nuke_Upgrade_ChinaFusionReactors", "Work_AtomCnFusionReactors" },
		{ "Upgrade_AmericaAdvancedControlRods", "Work_UsNewerSteadyRods" },
		{ "Upgrade_AmericaBunkerBusters", "Work_UsDugoutBusters" },
		{ "Upgrade_AmericaCompositeArmor", "Work_UsPlatedArmor" },
		{ "Upgrade_AmericaCountermeasures", "Work_UsFlares" },
		{ "Upgrade_AmericaDroneArmor", "Work_UsDroneArmor" },
		{ "Upgrade_AmericaLaserMissiles", "Work_UsRayMissiles" },
		{ "Upgrade_AmericaMOAB", "Work_UsVacuum" },
		{ "Upgrade_AmericaRangerFlashBangGrenade", "Work_UsRiflesStunBombGrenade" },
		{ "Upgrade_AmericaSentryDroneGun", "Work_UsPostDroneGun" },
		{ "Upgrade_ChinaAircraftArmor", "Work_CnAircraftArmor" },
		{ "Upgrade_ChinaMines", "Work_CnMines" },
		{ "Upgrade_ChinaNeutronShells", "Work_CnBurstShells" },
		{ "Upgrade_ChinaRadar", "Work_CnRadar" },
		{ "Upgrade_ChinaSubliminalMessaging", "Work_CnDeepTalk" },
		{ "Upgrade_ComancheRocketPods", "Work_RaidHeliRocketPods" },
		{ "Upgrade_FalconImprovedAfterBurner", "Work_FalconImprovedAfterBurner" },
		{ "Upgrade_GLAAPBullets", "Work_GLAAPBullets" },
		{ "Upgrade_GLAInfantryRebelBoobyTrapAttack", "Work_DigManFighterBoobyTrapStrike" },
		{ "Upgrade_GLARadarVanScan", "Work_DigRadarVanScan" },
		{ "Upgrade_IDFConscriptGear", "Work_IsRecruitGear" },
		{ "Upgrade_IraqBMPRocket", "Work_IrBMPRocket" },
		{ "Upgrade_IraqChemArmor", "Work_IrGsArmor" },
		{ "Upgrade_IraqPatriotism", "Work_IrPatriotism" },
		{ "Upgrade_MerkavaMissileDefense", "Work_MerkavaRocketDefense" },
		{ "Upgrade_NamerArmor", "Work_NamerArmor" },
		{ "Upgrade_UkraineChemArmor", "Work_UkGsArmor" },
	};
	for (const auto& n : NAMES)
		if (older && strcmp(n[0], older) == 0)
			return n[1];
	return older;
}
