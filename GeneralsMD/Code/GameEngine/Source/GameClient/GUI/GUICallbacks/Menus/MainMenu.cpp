/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: MainMenu.cpp /////////////////////////////////////////////////////////////////////////////
// Author: Colin Day, October 2001
// Description: Main menu window callbacks
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#if defined(SAGE_USE_GAMESPY)
#include "gamespy/ghttp/ghttp.h"
#endif

#include "Common/GameEngine.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "Common/RandomValue.h"
#include "Common/OptionPreferences.h"
#include "Common/version.h"
#include "Common/SkirmishPreferences.h"
#include "Common/PlayerTemplate.h"
#include "Common/GameLOD.h"
#include "GameClient/AnimateWindowManager.h"
#include "GameClient/UAGuide.h"
#include "GameClient/UAMoment.h"
#include "GameClient/UALang.h"
#include "GameClient/ExtendedMessageBox.h"
#include "GameClient/MessageBox.h"
#include "GameClient/Display.h"
#include "GameClient/WindowLayout.h"
#include "GameClient/Gadget.h"
#include "GameClient/GameText.h"
#include "GameClient/HeaderTemplate.h"
#include "GameClient/MapUtil.h"
#include "GameClient/Shell.h"
#include "GameClient/UAScreens.h"
#include "GameClient/ShellHooks.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Keyboard.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/Mouse.h"
#include "GameClient/Image.h"
#include "GameClient/WindowVideoManager.h"
#include "GameClient/CampaignManager.h"
#include "GameClient/HotKey.h"
#include "GameClient/GameClient.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/ScriptEngine.h"
#if defined(SAGE_USE_GAMESPY)
#include "GameNetwork/GameSpyOverlay.h"
#endif
#include "GameClient/GameWindowTransitions.h"
#include "GameNetwork/GameInfo.h"
#include "GameClient/ChallengeGenerals.h"
#include "GeneralsX/AI/AIStrategyRegistry.h"

#if defined(SAGE_USE_GAMESPY)
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/PeerThread.h"
#include "GameNetwork/GameSpy/BuddyThread.h"
#endif

#include "GameNetwork/DownloadManager.h"
#if defined(SAGE_USE_GAMESPY)
#include "GameNetwork/GameSpy/MainMenuUtils.h"
#endif

#include "GameClient/InGameUI.h"

// GeneralsX @feature BenderAI 21/04/2026 In-game update checker for tagged release builds
#ifdef SAGE_UPDATE_CHECK
#include "Common/UpdateChecker.h"
#include "GameClient/GadgetPushButton.h"
#include <SDL3/SDL.h>
#endif

// GeneralsX @feature GeneralsOnline NGMP browser-based login
#ifdef SAGE_USE_NGMP
#include "GameNetwork/GeneralsOnline/OnlineServices_Manager.h"
#include "GameNetwork/GeneralsOnline/NGMP_Helpers.h"
#include "GameNetwork/GameSpyOverlay.h"
#endif

// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////

enum
{
	DROPDOWN_NONE = 0,
	DROPDOWN_SINGLE,
	DROPDOWN_MULTIPLAYER,
	DROPDOWN_MAIN,
	DROPDOWN_LOADREPLAY,
	DROPDOWN_DIFFICULTY,

	DROPDOWN_COUNT
};

static Bool raiseMessageBoxes = TRUE;
static Bool campaignSelected = FALSE;
#if defined(RTS_DEBUG) || defined RTS_PROFILE_LEGACY
static NameKeyType campaignID = NAMEKEY_INVALID;
static GameWindow *buttonCampaign = nullptr;
#ifdef TEST_COMPRESSION
static GameWindow *buttonCompressTest = nullptr;
void DoCompressTest();
#endif // TEST_COMPRESSION
#endif


// window ids -------------------------------------------------------------------------------------
static NameKeyType mainMenuID = NAMEKEY_INVALID;
static NameKeyType skirmishID = NAMEKEY_INVALID;
// GeneralsX @feature fbraz3 18/09/2026 Enable Steam Custom Mission button
static NameKeyType buttonCustomMissionID = NAMEKEY_INVALID;
static NameKeyType onlineID = NAMEKEY_INVALID;
static NameKeyType networkID = NAMEKEY_INVALID;
static NameKeyType optionsID = NAMEKEY_INVALID;
// GeneralsX @feature fbraz3 14/10/2026 GeneralsX options menu button
static NameKeyType generalsxID = NAMEKEY_INVALID;
static NameKeyType exitID = NAMEKEY_INVALID;
static NameKeyType motdID = NAMEKEY_INVALID;
static NameKeyType worldBuilderID = NAMEKEY_INVALID;
static NameKeyType getUpdateID = NAMEKEY_INVALID;
static NameKeyType buttonTRAININGID = NAMEKEY_INVALID;
static NameKeyType buttonChallengeID = NAMEKEY_INVALID;
static NameKeyType buttonUSAID = NAMEKEY_INVALID;
static NameKeyType buttonGLAID = NAMEKEY_INVALID;
static NameKeyType buttonChinaID = NAMEKEY_INVALID;
static NameKeyType buttonUSARecentSaveID = NAMEKEY_INVALID;
static NameKeyType buttonUSALoadGameID = NAMEKEY_INVALID;
static NameKeyType buttonGLARecentSaveID = NAMEKEY_INVALID;
static NameKeyType buttonGLALoadGameID = NAMEKEY_INVALID;
static NameKeyType buttonChinaRecentSaveID = NAMEKEY_INVALID;
static NameKeyType buttonChinaLoadGameID = NAMEKEY_INVALID;
static NameKeyType buttonSinglePlayerID = NAMEKEY_INVALID;
static NameKeyType buttonMultiPlayerID = NAMEKEY_INVALID;
static NameKeyType buttonMultiBackID = NAMEKEY_INVALID;
static NameKeyType buttonSingleBackID = NAMEKEY_INVALID;
static NameKeyType buttonLoadReplayBackID = NAMEKEY_INVALID;
static NameKeyType buttonReplayID = NAMEKEY_INVALID;
static NameKeyType buttonLoadReplayID = NAMEKEY_INVALID;
static NameKeyType buttonLoadID = NAMEKEY_INVALID;
static NameKeyType buttonCreditsID = NAMEKEY_INVALID;
static NameKeyType buttonEasyID = NAMEKEY_INVALID;
static NameKeyType buttonMediumID = NAMEKEY_INVALID;
static NameKeyType buttonHardID = NAMEKEY_INVALID;
static NameKeyType buttonDiffBackID = NAMEKEY_INVALID;


// window pointers --------------------------------------------------------------------------------
static GameWindow *parentMainMenu = nullptr;
static GameWindow *buttonSinglePlayer = nullptr;
static GameWindow *buttonMultiPlayer = nullptr;
static GameWindow *buttonSkirmish = nullptr;
// GeneralsX @feature fbraz3 18/09/2026 Enable Steam Custom Mission button
static GameWindow *buttonCustomMission = nullptr;
static GameWindow *buttonOnline = nullptr;
static GameWindow *buttonNetwork = nullptr;
static GameWindow *buttonOptions = nullptr;
static GameWindow *buttonExit = nullptr;
static GameWindow *buttonMOTD = nullptr;
static GameWindow *buttonWorldBuilder = nullptr;
static GameWindow *mainMenuMovie = nullptr;
static GameWindow *getUpdate = nullptr;
#ifdef SAGE_UPDATE_CHECK
static GameWindow *updateNotifyButton = nullptr;  // GeneralsX @feature BenderAI 21/04/2026 Dynamically created update notification button
static AsciiString s_updateLatestTag;             // Tag of available update
#if defined(SAGE_USE_NGMP)
// GeneralsX @feature fbraz3 07/10/2026 Online flow update check gating and cancellation handling
static Bool s_waitingUpdateCheckBeforeOnline = FALSE;
static void cancelUpdateCheckBeforeOnline()
{
	s_waitingUpdateCheckBeforeOnline = FALSE;
	ClearGSMessageBoxes();
}
#endif
#endif
static GameWindow *buttonTRAINING = nullptr;
static GameWindow *buttonChallenge = nullptr;
static GameWindow *buttonUSA = nullptr;
static GameWindow *buttonGLA = nullptr;
static GameWindow *buttonChina = nullptr;
static GameWindow *buttonUSARecentSave = nullptr;
static GameWindow *buttonUSALoadGame = nullptr;
static GameWindow *buttonGLARecentSave = nullptr;
static GameWindow *buttonGLALoadGame = nullptr;
static GameWindow *buttonChinaRecentSave = nullptr;
static GameWindow *buttonChinaLoadGame = nullptr;
static GameWindow *buttonReplay = nullptr;
static GameWindow *buttonLoadReplay = nullptr;
static GameWindow *buttonLoad = nullptr;
static GameWindow *buttonCredits = nullptr;
static GameWindow *buttonEasy = nullptr;
static GameWindow *buttonMedium = nullptr;
static GameWindow *buttonHard = nullptr;
// GeneralsX @refactor fbraz3 17/12/2026 Dynamically injected modular AI difficulty buttons for General's Challenge
struct ChallengeAIButton
{
	GameWindow *window;
	NameKeyType id;
	GeneralsX::AI::AIStrategyType type;
	AsciiString decoratedName;
};
static std::vector<ChallengeAIButton> s_challengeAIButtons;
static Bool s_customAIDiffExpanded = FALSE;
static Int s_customAIDiffDeltaY = 0;
static GameWindow *buttonDiffBack = nullptr;
static GameWindow *dropDownWindows[DROPDOWN_COUNT];

static Bool buttonPushed = FALSE;
static Bool isShuttingDown = FALSE;
static Bool startGame = FALSE;
static Int	initialGadgetDelay = 210;
// GeneralsX @bugfix BenderAI 31/03/2026 Keep fallback credit label tied to main menu lifecycle so it does not leak into gameplay.
static GameWindow *fallbackCreditLabel = nullptr;
extern Bool g_uaQuickStart;
static GameWindow *uaMenuLabels[3] = { nullptr, nullptr, nullptr };   // UA build: Rubizh title, subtitle and news

enum
{
	SHOW_NONE = 0,
	SHOW_TRAINING,
	SHOW_USA,
	SHOW_GLA,
	SHOW_CHINA,
	SHOW_SKIRMISH,
	SHOW_FRAMES_LIMIT = 20
};

static Int showFade = FALSE;
static Int dropDown = DROPDOWN_NONE;
static Int pendingDropDown = DROPDOWN_NONE;
static AnimateWindowManager *localAnimateWindowManager = nullptr;
static Bool notShown = TRUE;
static Bool FirstTimeRunningTheGame = TRUE;

static Bool showLogo = FALSE;
static Int  showFrames = 0;
static Int  showSide = SHOW_NONE;
static Bool logoIsShown = FALSE;
static Bool justEntered = FALSE;
static Bool launchChallengeMenu = FALSE;

static Bool dontAllowTransitions = FALSE;

const Int /*TIME_OUT = 15,*/ CORNER = 10;
void AcceptResolution();
void DeclineResolution();
GameWindow *resAcceptMenu = nullptr;
extern DisplaySettings oldDispSettings, newDispSettings;
extern AsciiString UAOldResolution;
extern Bool dispChanged;
//static time_t timeStarted = 0, currentTime = 0;

void diffReverseSide();
void HandleCanceledDownload( Bool resetDropDown )
{
	buttonPushed = FALSE;
	if (resetDropDown)
	{
		dropDownWindows[DROPDOWN_MAIN]->winHide(FALSE);
		TheTransitionHandler->setGroup("MainMenuDefaultMenuLogoFade");
	}
}

//-------------------------------------------------------------------------------------------------
/** This is called when a shutdown is complete for this menu */
//-------------------------------------------------------------------------------------------------

static void showSelectiveButtons( Int show )
{
	buttonUSARecentSave->winHide(!(show == SHOW_USA ));
	buttonUSALoadGame->winHide(!(show == SHOW_USA ));
	buttonGLARecentSave->winHide(!(show == SHOW_GLA ));
	buttonGLALoadGame->winHide(!(show == SHOW_GLA ));
	buttonChinaRecentSave->winHide(!(show == SHOW_CHINA ));
	buttonChinaLoadGame->winHide(!(show == SHOW_CHINA ));
}

static void quitCallback()
{
	buttonPushed = TRUE;
	TheScriptEngine->signalUIInteract(TheShellHookNames[SHELL_SCRIPT_HOOK_MAIN_MENU_EXIT_SELECTED]);
	TheShell->pop();
	TheGameEngine->setQuitting( TRUE );



	//if (!TheGameLODManager->didMemPass())
	{
		//GIANT CRAPTACULAR HACK ALERT!!!!  On sytems with little memory, we skip all normal exit code
//		//and let Windows clean up the mess.  This reduces exit times from minutes to seconds.
//		//8-19-03. MW
//		delete TheGameClient;
//		_exit(EXIT_SUCCESS);

//  THE CRAP IS NOW EVEN MORE TACULAR
//  NOW WE PERSUADE THE MEMORYPOOLMANAGER TO RETURN STUPID FROM ITS FREE()
//    if (TheMemoryPoolFactory) TheMemoryPoolFactory->prepareForMinSpecShutDown();

	}
	if (TheGameLogic->isInGame())
		TheGameLogic->exitGame();
}


void setupGameStart(AsciiString mapName, GameDifficulty diff)
{
	TheCampaignManager->setGameDifficulty(diff);

	if (launchChallengeMenu)
	{
		if (TheChallengeGenerals)
			TheChallengeGenerals->setCurrentDifficulty(diff);

		campaignSelected = TRUE;
		TheShell->push( "Menus/ChallengeMenu.wnd" );
		TheTransitionHandler->reverse("MainMenuDifficultyMenuTraining");
	}
	else
	{
		startGame = TRUE;
		TheWritableGlobalData->m_pendingFile = mapName;
		TheShell->reverseAnimatewindow();
		TheTransitionHandler->setGroup("FadeWholeScreen");
	}
}

void prepareCampaignGame(GameDifficulty diff)
{
	dontAllowTransitions = TRUE;
	OptionPreferences pref;
	pref.setCampaignDifficulty(diff);
	pref.write();
	TheScriptEngine->setGlobalDifficulty(diff);

	buttonPushed = FALSE;
	TheTransitionHandler->reverse("MainMenuDifficultyMenuBack");
	setupGameStart(TheCampaignManager->getCurrentMap(), diff );
}
static void doGameStart()
{
	startGame = FALSE;

	if (TheGameLogic->isInGame())
		TheGameLogic->clearGameData();

	// send a message to the logic for a new game
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_NEW_GAME );
	msg->appendIntegerArgument(GAME_SINGLE_PLAYER);
	msg->appendIntegerArgument(TheCampaignManager->getGameDifficulty());
	msg->appendIntegerArgument(TheCampaignManager->getRankPoints());
	InitRandom(0);

	isShuttingDown = TRUE;
}

static void setDifficultyMenuCustomAIVisible( Bool show );

static void destroyDifficultyMenuCustomAIButtons()
{
	setDifficultyMenuCustomAIVisible( FALSE );
	for( size_t i = 0; i < s_challengeAIButtons.size(); ++i )
	{
		if( s_challengeAIButtons[i].window )
			TheWindowManager->winDestroy( s_challengeAIButtons[i].window );
	}
	s_challengeAIButtons.clear();
	s_customAIDiffExpanded = FALSE;
	s_customAIDiffDeltaY = 0;
}

static const ChallengeAIButton *findChallengeAIButtonByID( Int id )
{
	if( id == NAMEKEY_INVALID )
		return nullptr;
	for( size_t i = 0; i < s_challengeAIButtons.size(); ++i )
	{
		if( (Int)s_challengeAIButtons[i].id == id )
			return &s_challengeAIButtons[i];
	}
	return nullptr;
}

extern GameWindow *g_uaMenuOverlay;   // UA build: GameWindowManager.cpp

static void shutdownComplete( WindowLayout *layout )
{
	isShuttingDown = FALSE;
	g_uaMenuOverlay = nullptr;
	UAMoment_photoOver();
	for (Int uaI = 0; uaI < 3; ++uaI)
	{
		if (uaMenuLabels[uaI])
		{
			TheWindowManager->winDestroy(uaMenuLabels[uaI]);
			uaMenuLabels[uaI] = nullptr;
		}
	}
	if (fallbackCreditLabel)
	{
		TheWindowManager->winDestroy(fallbackCreditLabel);
		fallbackCreditLabel = nullptr;
	}
	// GeneralsX @bugfix fbraz3 12/05/2026 Collapse difficulty panel geometry before destroying injected AI buttons so reused layouts do not accumulate offsets
	destroyDifficultyMenuCustomAIButtons();

	// hide the layout
	layout->hide( TRUE );

	// our shutdown is complete
	TheShell->shutdownComplete( layout );

}



/*
static void TimetToFileTime( time_t t, LPFILETIME pft )
{
	LONGLONG ll = Int32x32To64(t, 10000000) + 116444736000000000;
	pft->dwLowDateTime = (DWORD) ll;
	pft->dwHighDateTime = ll >>32;
}
*/

void initialHide()
{
GameWindow *win = nullptr;
	win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionGLA"));
	if(win)
		win->winHide(TRUE);
	win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionChina"));
	if(win)
		win->winHide(TRUE);
	win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionUS"));
	if(win)
		win->winHide(TRUE);
	win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinGrowMarker"));
	if(win)
		win->winHide(TRUE);
	win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionTraining"));
	if(win)
		win->winHide(TRUE);
	win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionTrainingSmall"));
	if(win)
		win->winHide(TRUE);
	win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionTrainingMedium"));
	if(win)
		win->winHide(TRUE);

	win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionSkirmish"));
	if(win)
		win->winHide(TRUE);
	win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionSkirmishSmall"));
	if(win)
		win->winHide(TRUE);
	win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionSkirmishMedium"));
	if(win)
		win->winHide(TRUE);

	win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionUS"));
	if(win)
		win->winHide(TRUE);
	win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionUSSmall"));
	if(win)
		win->winHide(TRUE);
	win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionUSMedium"));
	if(win)
		win->winHide(TRUE);

	win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionGLA"));
	if(win)
		win->winHide(TRUE);
	win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionGLASmall"));
	if(win)
		win->winHide(TRUE);
	win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionGLAMedium"));
	if(win)
		win->winHide(TRUE);

	win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionChina"));
	if(win)
		win->winHide(TRUE);
	win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionChinaSmall"));
	if(win)
		win->winHide(TRUE);
	win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionChinaMedium"));
	if(win)
		win->winHide(TRUE);

}

// GeneralsX @tweak BenderAI 31/03/2026 Print fixed project watermark in optional main-menu LabelVersion widget.
static void initLabelVersion()
{
	NameKeyType versionID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:LabelVersion" );
	GameWindow *labelVersion = TheWindowManager->winGetWindowFromId( nullptr, versionID );
	UnicodeString creditText;
	if (TheVersion) {
		creditText = TheVersion->getUnicodeProjectWatermark();
	} else {
		creditText.translate("GeneralsX - Multiplatform C&C Generals");
	}

	if (labelVersion)
	{
		GadgetStaticTextSetText( labelVersion, creditText );
		return;
	}

	if (!fallbackCreditLabel && TheWindowManager && parentMainMenu)
	{
		if (TheDisplay)
		{
			WinInstanceData instData;
			TextData textData;
			instData.init();
			memset(&textData, 0, sizeof(textData));
			textData.centered = 0;

			instData.m_style = GWS_STATIC_TEXT | GWS_MOUSE_TRACK;
			instData.m_textLabelString = "GeneralsXCreditLabel";

			// GeneralsX @feature ClaudeCode 22/11/2026 Relative to the main menu parent, which spans the UI layout rect.
			const Int width = TheDisplay->getUILayoutWidth() - 16;
			const Int height = 28;
			const Int x = 8;
			const Int y = TheDisplay->getHeight() - height - 8;

			// GeneralsX @feature BenderAI 31/03/2026 Fallback credit label when MainMenu.wnd lacks LabelVersion.
			fallbackCreditLabel = TheWindowManager->gogoGadgetStaticText(parentMainMenu,
				WIN_STATUS_ENABLED,
				x, y,
				width, height,
				&instData,
				&textData,
				nullptr,
				FALSE);

			if (fallbackCreditLabel)
			{
				// GeneralsX @tweak BenderAI 31/03/2026 Keep fallback watermark subtle and aligned to bottom-left target placement.
				int baseSize = 12;
				float scaleY = TheDisplay ? ((float)TheDisplay->getHeight() / 600.0f) : 1.0f;
				int scaledSize = (scaleY > 1.0f) ? (int)(baseSize * scaleY * 0.70f) : baseSize;
				if (scaledSize < baseSize) scaledSize = baseSize;
				fallbackCreditLabel->winSetFont(TheWindowManager->winFindFont("Arial", scaledSize, FALSE));
				fallbackCreditLabel->winSetEnabledTextColors(GameMakeColor(255, 220, 60, 255), GameMakeColor(0, 0, 0, 0));
				GadgetStaticTextSetText(fallbackCreditLabel, creditText);
			}
		}
	}
}

// UA build: the main screen of RUBIZH, drawn by code over the stock menu: a living scene (UAScenes) and the entries on the left
#include "GameClient/UAScenes.h"
#include "GameClient/UAStyle.h"
#include "GameClient/UAUpdate.h"
#include "GameClient/UAFront.h"
#include "GameClient/UAArmory.h"
#include "GameClient/UAScreens.h"
#include "GameClient/UAMenu.h"

static Int s_uaMenuChoice = 0;		// what the skirmish screen does: 1 a fresh setup of the Rubizh map, 2 the setup of the last time, 0 decided by Shift
extern Bool g_uaStartLast;			// SkirmishGameOptionsMenu.cpp: starts that setup at once
static Int s_uaTopFrames = 0;		// keep the overlay above the stock menu while its fade-in runs

enum UAEntry { UAE_BATTLE, UAE_LAST, UAE_FRIENDS, UAE_ARMIES, UAE_BATTLES, UAE_GUIDE, UAE_SETTINGS, UAE_EXIT, UAE_COUNT, UAE_BOTS, UAE_CONTINUE };		// the last two are on the page "Play"
// x, y, width, height of 1280 x 720
static const Real UA_ENTRY[UAE_COUNT][4] = { {69,212,313,88}, {69,306,313,52}, {69,384,313,44}, {69,432,313,44}, {69,480,313,44}, {69,528,313,44}, {69,576,313,44}, {69,624,313,44} };
static Bool s_uaHasLast = FALSE;
static UnicodeString s_uaLastText;
static Int s_uaEntry = -1;			// under the pointer

// "Ukraine, 3 on 3" of the saved setup
static void uaReadLastSetup()
{
	s_uaHasLast = FALSE;
	SkirmishPreferences prefs;
	const AsciiString slots = prefs.getSlotList();
	if (slots.isEmpty() || !ThePlayerTemplateStore)
		return;
	SkirmishGameInfo *game = NEW SkirmishGameInfo;
	game->init();
	if (ParseAsciiStringToGameInfo(game, slots))
	{
		Int side[2] = { 0, 0 }, mine = -1;
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			const GameSlot *slot = game->getConstSlot(i);
			if (!slot || !slot->isOccupied() || slot->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER)
				continue;
			if (slot->isHuman())
				mine = slot->getPlayerTemplate();
			if (slot->getTeamNumber() == 0 || slot->getTeamNumber() == 1)
				++side[slot->getTeamNumber()];
		}
		if (side[0] > 0 && side[1] > 0)
		{
			const PlayerTemplate *army = mine >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate(mine) : nullptr;
			const UnicodeString name = army ? army->getDisplayName() : UnicodeString(UA_T(L"\u0412\u0438\u043f\u0430\u0434\u043a\u043e\u0432\u0430 \u0430\u0440\u043c\u0456\u044f", L"Random army"));
			s_uaLastText.format(UA_T(L"%ls \u00b7 %d \u043d\u0430 %d", L"%ls \u00b7 %d on %d"), name.str(), side[0], side[1]);
			s_uaHasLast = TRUE;
		}
	}
	delete game;
}

/// without a last battle its row is closed
static Real uaEntryY( Int i ) { return UA_ENTRY[i][1] - (i > UAE_LAST && !s_uaHasLast ? 52.0f : 0.0f); }

/// what "once more" of the front screen starts, empty = nothing to repeat
static const UnicodeString& uaAgain() { return s_uaHasLast ? s_uaLastText : UnicodeString::TheEmptyString; }

static Int uaEntryAt()
{
	for (Int i = 0; i < UAE_COUNT; ++i)
		if ((i != UAE_LAST || s_uaHasLast) && uakit::isOver(UA_ENTRY[i][0], uaEntryY(i), UA_ENTRY[i][2], UA_ENTRY[i][3]))
			return i;
	return -1;
}

static void uaMenuDraw( GameWindow *window, WinInstanceData *instData )
{
	using namespace uakit;
	if (!TheDisplay || !TheMappedImageCollection)
		return;
	if (UAFront_has())
	{
		UAFront_draw(uaAgain());
		UAUpdate_draw();
		return;
	}
	s_uaEntry = uaEntryAt();
	if (!UAScene_draw(UASCENE_DAWN))
		TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), GameMakeColor(14, 18, 12, 255));
	UAScene_veil(0.86f, 0.52f);

	if (const Image *logo = TheMappedImageCollection->findImageByName("UA_SLogo"))
		TheDisplay->drawImage(logo, left() + px(69.0f), top() + px(58.0f), left() + px(69.0f + 348.0f), top() + px(58.0f + 87.0f));

	// the battle: the one yellow button
	const Real *e = UA_ENTRY[UAE_BATTLE];
	const Real warm = glow("battle", s_uaEntry == UAE_BATTLE);
	fill(e[0], e[1], e[2], e[3], GameMakeColor(242 + (Int)(13 * warm), 181 + (Int)(24 * warm), 58 + (Int)(47 * warm), 255));
	frame(e[0], e[1], e[2], e[3], rgb(0xffd27a));
	text("battle", UnicodeString(UA_T(L"\u0413\u0420\u0410\u0422\u0418", L"PLAY")), TITLE, 40.0f, e[0] + 19.0f + 4.0f * warm, e[1] + 4.0f, 280.0f, 54.0f, -1, rgb(INK));
	text("battle2", UnicodeString(UA_T(L"\u043e\u043d\u043b\u0430\u0439\u043d \u0430\u0431\u043e \u043f\u0440\u043e\u0442\u0438 \u0431\u043e\u0442\u0456\u0432", L"online or against bots")), BODY, 16.0f, e[0] + 20.0f + 4.0f * warm, e[1] + 57.0f, 290.0f, 22.0f, -1, rgb(0x33290c));

	if (s_uaHasLast)
	{
		e = UA_ENTRY[UAE_LAST];
		const Real on = glow("last", s_uaEntry == UAE_LAST);
		fill(e[0], e[1], e[2], e[3], GameMakeColor(12 + (Int)(40 * on), 16 + (Int)(38 * on), 12 + (Int)(16 * on), 215));
		frame(e[0], e[1], e[2], e[3], on > 0.5f ? rgb(AMBER) : rgb(0x6e7e52, 150));
		text("last", UnicodeString(UA_T(L"\u042f\u043a \u043c\u0438\u043d\u0443\u043b\u043e\u0433\u043e \u0440\u0430\u0437\u0443", L"Same as last time")), STRONG, 16.0f, e[0] + 20.0f, e[1] + 5.0f, 250.0f, 22.0f, -1, rgb(BRIGHT));
		text("last2", s_uaLastText, BODY, 15.0f, e[0] + 20.0f, e[1] + 27.0f, 260.0f, 20.0f, -1, rgb(TEXT));
		// a small triangle: starts at once
		const Int cx = left() + px(e[0] + e[2] - 32.0f + 3.0f * on), cy = top() + px(e[1] + e[3] * 0.5f), half = px(7.0f);
		for (Int i = 0; i < half * 2; ++i)
			TheDisplay->drawFillRect(cx + i, cy - half + i / 2, 1, max(1, (half - i / 2) * 2), rgb(AMBER));
	}

	const UnicodeString names[UAE_COUNT] = { UnicodeString::TheEmptyString, UnicodeString::TheEmptyString,
		UnicodeString(UA_T(L"\u041e\u041d\u041b\u0410\u0419\u041d", L"ONLINE")), UnicodeString(UA_T(L"\u0410\u0420\u041c\u0406\u0407", L"ARMIES")), UnicodeString(UA_T(L"\u041c\u041e\u0407 \u0411\u041e\u0407", L"MY BATTLES")),
		UnicodeString(UA_T(L"\u042f\u041a \u0413\u0420\u0410\u0422\u0418", L"HOW TO PLAY")), UnicodeString(UA_T(L"\u041d\u0410\u041b\u0410\u0428\u0422\u0423\u0412\u0410\u041d\u041d\u042f", L"SETTINGS")), UnicodeString(UA_T(L"\u0412\u0418\u0419\u0422\u0418", L"EXIT")) };
	for (Int i = UAE_FRIENDS; i < UAE_COUNT; ++i)
	{
		char key[16];
		snprintf(key, sizeof(key), "entry%d", i);
		e = UA_ENTRY[i];
		const Real on = glow(key, s_uaEntry == i);
		if (on > 0.02f)
			fill(e[0], uaEntryY(i) + e[3] * 0.5f - 15.0f * on, 4.0f, 30.0f * on, rgb(AMBER));
		text(key, names[i], TITLE, 28.0f, e[0] + 19.0f + 5.0f * on, uaEntryY(i), e[2], e[3], -1,
			GameMakeColor(239 + (Int)(16 * on), 236 - (Int)(38 * on), 226 - (Int)(136 * on), i == UAE_EXIT && on < 0.5f ? 190 : 255), TRUE);
	}
	UAUpdate_draw();
}

WindowMsgHandledType MainMenuInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );   // below

static WindowMsgHandledType uaMenuInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
{
	// the stock menu below still has to wake up on the first mouse move
	if (msg == GWM_MOUSE_POS && notShown)
		return MainMenuInput(parentMainMenu, msg, mData1, mData2);
	if (msg != GWM_LEFT_UP)
		return (msg == GWM_LEFT_DOWN || msg == GWM_LEFT_DRAG || msg == GWM_RIGHT_DOWN || msg == GWM_RIGHT_UP) ? MSG_HANDLED : MSG_IGNORED;
	if (!TheMouse || !parentMainMenu)
		return MSG_HANDLED;
	UAFrontEntry above = UAArmory_takeEntry();		// pressed on the stone over the armies
	if (above == UAFRONT_NOTHING)
	{
		above = UAMenu_takeEntry();										// or on the page "Play"
		if (above == UAFRONT_NOTHING)
			UAMenu_forget(TRUE);
	}
	if (above == UAFRONT_NOTHING && UAUpdate_isOver())
	{
		uakit::click();
		if (UAUpdate_request())	// the starter waits for the game to close, installs and starts it again
		{
			UAUpdate_shutdown();
			quitCallback();
		}
		return MSG_HANDLED;
	}
	GameWindow *target = nullptr;
	Int entry = above == UAFRONT_NOTHING ? uaEntryAt() : -1;
	if (UAFront_has() || above != UAFRONT_NOTHING)
	{
		const UAFrontEntry at = above != UAFRONT_NOTHING ? above : UAFront_at(uaAgain());
		switch (at)
		{
			case UAFRONT_PLAY: entry = UAE_BATTLE; break;
			case UAFRONT_AGAIN: entry = UAE_LAST; break;
			case UAFRONT_FRIENDS: entry = UAE_FRIENDS; break;
			case UAFRONT_BOTS: entry = UAE_BOTS; break;
			case UAFRONT_CONTINUE: entry = UAE_CONTINUE; break;
			case UAFRONT_ARMIES: entry = UAE_ARMIES; break;
			case UAFRONT_BATTLES: entry = UAE_BATTLES; break;
			case UAFRONT_GUIDE: entry = UAE_GUIDE; break;
			case UAFRONT_SETTINGS: entry = UAE_SETTINGS; break;
			case UAFRONT_EXIT: entry = UAE_EXIT; break;
			default: entry = -1; break;
		}
		if (at != UAFRONT_NOTHING && entry < 0)
			uakit::click();
		if (at >= UAFRONT_MARK)
			UAFront_show(at - UAFRONT_MARK);
		else if (at == UAFRONT_TABLE)
			UAMenu_battles(UAFront_battle());
		else if (at == UAFRONT_HINTS)
			UAGuide_firstBattle();
	}
	if (entry >= 0)
		uakit::click();
	switch (entry)
	{
		case UAE_BATTLE: UAMenu_play(); break;
		case UAE_BOTS: s_uaMenuChoice = 1; target = buttonSinglePlayer; break;
		case UAE_LAST: s_uaMenuChoice = 2; g_uaStartLast = TRUE; target = buttonSinglePlayer; break;
		case UAE_FRIENDS:	// everybody in a match needs the same version
			if (UAUpdate_available())
				UAUpdate_remind();
			else
				target = buttonNetwork;
			break;   // LAN lobby, over the internet through our relay (UARelay.cpp)
		case UAE_CONTINUE: target = buttonLoad; break;
		case UAE_BATTLES: UAMenu_battles(); break;
		case UAE_ARMIES: UAArmory_open(); break;
		case UAE_GUIDE: UAGuide_open(); break;
		case UAE_SETTINGS: target = buttonOptions; break;
		case UAE_EXIT: target = buttonExit; break;
		default: break;
	}
	if (target && !buttonPushed)
		dontAllowTransitions = FALSE;		// the fade of the stock menu runs unseen below ours and must not swallow the click
	if (target)
	{
		if (target != buttonExit)		// that one brings a question, not a screen
			UAFront_leave();
		TheWindowManager->winSendSystemMsg(parentMainMenu, GBM_SELECTED, (WindowMsgData)target, target->winGetWindowId());
	}
	return MSG_HANDLED;
}

static GameWindow *uaMenuOverlay()
{
	if (!TheDisplay || !TheWindowManager || !TheMappedImageCollection || !UAStyle_on())
		return nullptr;
	uaReadLastSetup();
	GameWindow *w = TheWindowManager->winCreate(nullptr, WIN_STATUS_ENABLED, 0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), nullptr, nullptr);
	if (w)
	{
		w->winSetDrawFunc(uaMenuDraw);
		w->winSetInputFunc(uaMenuInput);
		w->winBringToTop();
		s_uaTopFrames = 90;
		g_uaMenuOverlay = w;
		UAMenu_back();		// from a page that "Play" had opened
		if (TheMouse)
			TheMouse->setVisibility(TRUE);   // no shell map loads behind the menu any more, and loading it used to show the pointer
	}
	g_uaMenuOverlay = w;
	return w;
}

// UA build: a text label of the Rubizh main menu, placed by fractions of the UI layout width and screen height
static GameWindow *uaMenuLabel( Real fx, Real fy, Real fw, Real fh, Int fontSize, Bool bold, Color color, const UnicodeString &text )
{
	if (!TheDisplay || !TheWindowManager || !parentMainMenu)
		return nullptr;
	WinInstanceData instData;
	TextData textData;
	instData.init();
	memset(&textData, 0, sizeof(textData));
	textData.centered = 0;
	instData.m_style = GWS_STATIC_TEXT;
	instData.m_textLabelString = "UARubizhMenuLabel";
	const Int W = TheDisplay->getUILayoutWidth(), H = TheDisplay->getHeight();
	GameWindow *w = TheWindowManager->gogoGadgetStaticText(parentMainMenu, WIN_STATUS_ENABLED,
		(Int)(fx * W), (Int)(fy * H), (Int)(fw * W), (Int)(fh * H), &instData, &textData, nullptr, FALSE);
	if (w)
	{
		Real scale = (Real)H / 600.0f;
		w->winSetFont(TheWindowManager->winFindFont("Arial", (Int)(fontSize * (scale > 1.0f ? scale : 1.0f)), bold));
		w->winSetEnabledTextColors(color, GameMakeColor(0, 0, 0, 255));
		GadgetStaticTextSetText(w, text);
	}
	return w;
}

// GeneralsX @bugfix fbraz3 20/11/2026 Dynamically inject ButtonGeneralsX instead of overriding MainMenu.wnd in generalsx.big
static GameWindow *createGeneralsXMainMenuButton( GameWindow *buttonCredits, GameWindow *buttonExit, NameKeyType generalsxID )
{
	if (!buttonCredits || !buttonExit || !TheWindowManager)
		return nullptr;

	GameWindow *earthMap = buttonCredits->winGetParent();
	if (!earthMap)
		return nullptr;

	ICoord2D credPos, credSize, exitPos;
	buttonCredits->winGetPosition( &credPos.x, &credPos.y );
	buttonCredits->winGetSize( &credSize.x, &credSize.y );
	buttonExit->winGetPosition( &exitPos.x, &exitPos.y );

	Int deltaY = exitPos.y - credPos.y;
	if (deltaY <= 0)
		deltaY = credSize.y + 4;

	if (GameWindow *mapBorder = earthMap->winGetParent())
	{
		ICoord2D mapSize;
		mapBorder->winGetSize( &mapSize.x, &mapSize.y );
		mapBorder->winSetSize( mapSize.x, mapSize.y + deltaY );
	}

	ICoord2D earthSize;
	earthMap->winGetSize( &earthSize.x, &earthSize.y );
	earthMap->winSetSize( earthSize.x, earthSize.y + deltaY );

	buttonCredits->winSetPosition( credPos.x, credPos.y + deltaY );
	buttonExit->winSetPosition( exitPos.x, exitPos.y + deltaY );

	WinInstanceData instData;
	instData.init();
	if (WinInstanceData *credInst = buttonCredits->winGetInstanceData())
	{
		instData = *credInst;
		instData.m_text = nullptr;
		instData.m_tooltip = nullptr;
		instData.m_videoBuffer = nullptr;
	}
	instData.m_id = generalsxID;
	instData.m_decoratedNameString = "MainMenu.wnd:ButtonGeneralsX";
	instData.m_textLabelString = "GUI:GeneralsXOptions";
	instData.m_tooltipString.clear();

	GameWindow *btnGX = TheWindowManager->gogoGadgetPushButton(
		earthMap,
		buttonCredits->winGetStatus(),
		credPos.x, credPos.y,
		credSize.x, credSize.y,
		&instData,
		nullptr,
		FALSE );

	if (btnGX && buttonCredits->winGetFont())
		btnGX->winSetFont( buttonCredits->winGetFont() );

	return btnGX;
}

// GeneralsX @refactor fbraz3 17/12/2026 Dynamically inject challenge-enabled AI difficulty buttons into MainMenu difficulty panel
static void createChallengeDifficultyButtons( GameWindow *btnMedium, GameWindow *btnHard, GameWindow *btnBack )
{
	if (!btnMedium || !btnHard || !btnBack || !TheWindowManager || !TheNameKeyGenerator)
		return;

	GameWindow *diffParent = btnHard->winGetParent();
	if (!diffParent)
		return;

	ICoord2D medPos, hardPos, hardSize, backPos;
	btnMedium->winGetPosition( &medPos.x, &medPos.y );
	btnHard->winGetPosition( &hardPos.x, &hardPos.y );
	btnHard->winGetSize( &hardSize.x, &hardSize.y );
	btnBack->winGetPosition( &backPos.x, &backPos.y );

	Int deltaY = hardPos.y - medPos.y;
	if (deltaY <= 0)
		deltaY = backPos.y - hardPos.y;
	if (deltaY <= 0)
		deltaY = hardSize.y + 4;
	s_customAIDiffDeltaY = deltaY;

	Int count = 0;
	const GeneralsX::AI::AIStrategyDescriptor *const *strategies = GeneralsX::AI::getRegisteredAIStrategies( count );
	Int slotIndex = 0;
	for (Int i = 0; i < count; ++i)
	{
		const GeneralsX::AI::AIStrategyDescriptor *desc = strategies[i];
		if (!desc || !desc->challengeEnabled || !desc->challengeLabel)
			continue;

		AsciiString decoratedName;
		decoratedName.format("MainMenu.wnd:ButtonAI_%s", desc->id ? desc->id : "custom");
		NameKeyType btnID = TheNameKeyGenerator->nameToKey( decoratedName.str() );
		if (GameWindow *existing = TheWindowManager->winGetWindowFromId( parentMainMenu, btnID ))
			TheWindowManager->winDestroy( existing );

		WinInstanceData instData;
		instData.init();
		if (WinInstanceData *hardInst = btnHard->winGetInstanceData())
		{
			instData = *hardInst;
			instData.m_text = nullptr;
			instData.m_tooltip = nullptr;
			instData.m_videoBuffer = nullptr;
		}
		instData.m_id = btnID;
		instData.m_decoratedNameString = decoratedName;
		instData.m_textLabelString.clear();
		instData.m_tooltipString.clear();

		const Int btnY = hardPos.y + deltaY * (slotIndex + 1);
		GameWindow *btn = TheWindowManager->gogoGadgetPushButton(
			diffParent,
			btnHard->winGetStatus(),
			hardPos.x, btnY,
			hardSize.x, hardSize.y,
			&instData,
			nullptr,
			FALSE );

		if (btn)
		{
			if (btnHard->winGetFont())
				btn->winSetFont( btnHard->winGetFont() );
			GadgetButtonSetText( btn, UnicodeString( desc->challengeLabel ) );
			btn->winHide( TRUE );

			if (TheTransitionHandler)
			{
				TheTransitionHandler->addWindowToGroup("MainMenuDifficultyMenuTraining", decoratedName.str(), BUTTON_TRANSITION_FLASH, 4 + slotIndex);
				TheTransitionHandler->addWindowToGroup("MainMenuDifficultyMenuTrainingBack", decoratedName.str(), TRANSITION_FLASH, 0);
				TheTransitionHandler->addWindowToGroup("MainMenuDifficultyMenuBack", decoratedName.str(), TRANSITION_FLASH, 0);
			}

			ChallengeAIButton entry;
			entry.window = btn;
			entry.id = btnID;
			entry.type = desc->type;
			entry.decoratedName = decoratedName;
			s_challengeAIButtons.push_back( entry );
			++slotIndex;
		}
	}
}

static void setDifficultyMenuCustomAIVisible( Bool show )
{
	if (s_challengeAIButtons.empty() || !buttonHard || !buttonDiffBack || s_customAIDiffDeltaY <= 0)
		return;

	GameWindow *diffParent = buttonHard->winGetParent();
	GameWindow *mapBorder = diffParent ? diffParent->winGetParent() : nullptr;
	const Int totalOffset = s_customAIDiffDeltaY * (Int)s_challengeAIButtons.size();

	if (show && !s_customAIDiffExpanded)
	{
		if (mapBorder)
		{
			ICoord2D mapSize;
			mapBorder->winGetSize( &mapSize.x, &mapSize.y );
			mapBorder->winSetSize( mapSize.x, mapSize.y + totalOffset );
		}
		if (diffParent)
		{
			ICoord2D parentSize;
			diffParent->winGetSize( &parentSize.x, &parentSize.y );
			diffParent->winSetSize( parentSize.x, parentSize.y + totalOffset );
		}

		ICoord2D hardPos, backPos;
		buttonHard->winGetPosition( &hardPos.x, &hardPos.y );
		buttonDiffBack->winGetPosition( &backPos.x, &backPos.y );
		buttonDiffBack->winSetPosition( backPos.x, backPos.y + totalOffset );
		for (size_t i = 0; i < s_challengeAIButtons.size(); ++i)
		{
			if (s_challengeAIButtons[i].window)
				s_challengeAIButtons[i].window->winSetPosition( hardPos.x, hardPos.y + s_customAIDiffDeltaY * (Int)(i + 1) );
		}
		s_customAIDiffExpanded = TRUE;
	}
	else if (!show && s_customAIDiffExpanded)
	{
		if (mapBorder)
		{
			ICoord2D mapSize;
			mapBorder->winGetSize( &mapSize.x, &mapSize.y );
			mapBorder->winSetSize( mapSize.x, mapSize.y - totalOffset );
		}
		if (diffParent)
		{
			ICoord2D parentSize;
			diffParent->winGetSize( &parentSize.x, &parentSize.y );
			diffParent->winSetSize( parentSize.x, parentSize.y - totalOffset );
		}

		ICoord2D backPos;
		buttonDiffBack->winGetPosition( &backPos.x, &backPos.y );
		buttonDiffBack->winSetPosition( backPos.x, backPos.y - totalOffset );
		s_customAIDiffExpanded = FALSE;
	}

	if (!show)
	{
		for (size_t i = 0; i < s_challengeAIButtons.size(); ++i)
		{
			if (s_challengeAIButtons[i].window)
				s_challengeAIButtons[i].window->winHide( TRUE );
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** Initialize the main menu */
//-------------------------------------------------------------------------------------------------
void MainMenuInit( WindowLayout *layout, void *userData )
{
	TheWritableGlobalData->m_breakTheMovie = FALSE;

	TheShell->showShellMap(TRUE);
	TheMouse->setVisibility(TRUE);
	//winVidManager = NEW WindowVideoManager;
	buttonPushed = FALSE;
	isShuttingDown = FALSE;
	startGame = FALSE;
	dropDown = DROPDOWN_NONE;
	pendingDropDown = DROPDOWN_NONE;
	Int i = 0;
	for(; i < DROPDOWN_COUNT; ++i)
		dropDownWindows[i] = nullptr;

	// get ids for our windows
	mainMenuID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:MainMenuParent" );
//	campaignID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonCampaign" );
	skirmishID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonSkirmish" );
	// GeneralsX @feature fbraz3 18/09/2026 Enable Steam Custom Mission button
	buttonCustomMissionID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonCustomMission" );
	onlineID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonOnline" );
	networkID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonNetwork" );
	optionsID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonOptions" );
	// GeneralsX @feature fbraz3 14/10/2026 GeneralsX options menu button
	generalsxID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonGeneralsX" );
	exitID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonExit" );
	motdID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonMOTD" );
	worldBuilderID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonWorldBuilder" );
	getUpdateID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonGetUpdate" );
//	buttonTRAININGID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonTRAINING" );
	buttonChallengeID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonChallenge" );
	buttonUSAID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonUSA" );
	buttonGLAID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonGLA" );
	buttonChinaID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonChina" );
	buttonUSARecentSaveID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonUSARecentSave" );
	buttonUSALoadGameID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonUSALoadGame" );
	buttonGLARecentSaveID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonGLARecentSave" );
	buttonGLALoadGameID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonGLALoadGame" );
	buttonChinaRecentSaveID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonChinaRecentSave" );
	buttonChinaLoadGameID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonChinaLoadGame" );
	buttonSinglePlayerID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonSinglePlayer" );
	buttonMultiPlayerID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonMultiplayer" );
	buttonMultiBackID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonMultiBack" );
	buttonSingleBackID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonSingleBack" );
	buttonLoadReplayBackID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonLoadReplayBack" );
	buttonReplayID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonReplay" );
	buttonLoadReplayID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonLoadReplay" );
	buttonLoadID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonLoadGame" );
	buttonCreditsID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonCredits" );

	buttonEasyID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonEasy" );
	buttonMediumID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonMedium" );
	buttonHardID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonHard" );
	buttonDiffBackID = TheNameKeyGenerator->nameToKey( "MainMenu.wnd:ButtonDiffBack" );

	// get pointers to the window buttons
	parentMainMenu = TheWindowManager->winGetWindowFromId( nullptr, mainMenuID );
	//buttonCampaign = TheWindowManager->winGetWindowFromId( parentMainMenu, campaignID );
	buttonSinglePlayer = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonSinglePlayerID );
	buttonMultiPlayer = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonMultiPlayerID );
	buttonSkirmish = TheWindowManager->winGetWindowFromId( parentMainMenu, skirmishID );
	// GeneralsX @feature fbraz3 18/09/2026 Enable Steam Custom Mission button
	buttonCustomMission = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonCustomMissionID );
	buttonOnline = TheWindowManager->winGetWindowFromId( parentMainMenu, onlineID );
#if !defined(SAGE_USE_GAMESPY) && !defined(SAGE_USE_NGMP)
	if (buttonOnline)
		buttonOnline->winEnable(FALSE);
#endif
	buttonNetwork = TheWindowManager->winGetWindowFromId( parentMainMenu, networkID );
	buttonOptions = TheWindowManager->winGetWindowFromId( parentMainMenu, optionsID );
	buttonExit = TheWindowManager->winGetWindowFromId( parentMainMenu, exitID );
#if defined(__EMSCRIPTEN__)
	if (buttonExit)
		buttonExit->winHide(TRUE);
#endif
	buttonMOTD = TheWindowManager->winGetWindowFromId( parentMainMenu, motdID );
	buttonWorldBuilder = TheWindowManager->winGetWindowFromId( parentMainMenu, worldBuilderID );
	buttonReplay = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonReplayID );
	buttonLoadReplay = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonLoadReplayID );
	buttonLoad = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonLoadID );
	buttonCredits = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonCreditsID );
	GameWindow *btnGX = TheWindowManager->winGetWindowFromId( parentMainMenu, generalsxID );
	if (!btnGX)
	{
		btnGX = createGeneralsXMainMenuButton( buttonCredits, buttonExit, generalsxID );
	}
	if (btnGX)
	{
		UnicodeString ustr = TheGameText->fetch("GUI:GeneralsXOptions");
		GadgetButtonSetText(btnGX, ustr);

		// GeneralsX @feature fbraz3 14/10/2026 Register ButtonGeneralsX in main menu transitions
		if (TheTransitionHandler)
		{
			TheTransitionHandler->addWindowToGroup("MainMenuDefaultMenu", "MainMenu.wnd:ButtonGeneralsX", BUTTON_TRANSITION_FLASH, 11);
			TheTransitionHandler->addWindowToGroup("MainMenuDefaultMenuLogoFade", "MainMenu.wnd:ButtonGeneralsX", BUTTON_TRANSITION_FLASH, 11);
			TheTransitionHandler->addWindowToGroup("MainMenuDefaultMenuBack", "MainMenu.wnd:ButtonGeneralsX", TRANSITION_FLASH, 0);
		}
	}

	buttonEasy = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonEasyID );
	buttonMedium = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonMediumID );
	buttonHard = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonHardID );
	buttonDiffBack = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonDiffBackID );
	destroyDifficultyMenuCustomAIButtons();
	createChallengeDifficultyButtons( buttonMedium, buttonHard, buttonDiffBack );

	getUpdate = TheWindowManager->winGetWindowFromId( parentMainMenu, getUpdateID );
//	buttonTRAINING = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonTRAININGID );
	buttonChallenge = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonChallengeID );
	buttonUSA = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonUSAID );
	buttonGLA = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonGLAID );
	buttonChina = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonChinaID );
	buttonUSARecentSave = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonUSARecentSaveID );
	buttonUSALoadGame = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonUSALoadGameID );
	buttonGLARecentSave = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonGLARecentSaveID );
	buttonGLALoadGame = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonGLALoadGameID );
	buttonChinaRecentSave = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonChinaRecentSaveID );
	buttonChinaLoadGame = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonChinaLoadGameID );

	dropDownWindows[DROPDOWN_SINGLE] = TheWindowManager->winGetWindowFromId( parentMainMenu, TheNameKeyGenerator->nameToKey( "MainMenu.wnd:MapBorder" ));
	dropDownWindows[DROPDOWN_MULTIPLAYER] = TheWindowManager->winGetWindowFromId( parentMainMenu, TheNameKeyGenerator->nameToKey( "MainMenu.wnd:MapBorder1" ) );
	dropDownWindows[DROPDOWN_MAIN] = TheWindowManager->winGetWindowFromId( parentMainMenu, TheNameKeyGenerator->nameToKey( "MainMenu.wnd:MapBorder2" ) );
	dropDownWindows[DROPDOWN_LOADREPLAY] = TheWindowManager->winGetWindowFromId( parentMainMenu, TheNameKeyGenerator->nameToKey( "MainMenu.wnd:MapBorder3" ) );
	dropDownWindows[DROPDOWN_DIFFICULTY] = TheWindowManager->winGetWindowFromId( parentMainMenu, TheNameKeyGenerator->nameToKey( "MainMenu.wnd:MapBorder4" ) );
	for(i = 1; i < DROPDOWN_COUNT; ++i)
		dropDownWindows[i]->winHide(TRUE);

	initialHide();

	showSelectiveButtons(SHOW_NONE);
	// Set up the version number
#if defined(RTS_DEBUG) || defined RTS_PROFILE_LEGACY
	WinInstanceData instData;
#ifdef TEST_COMPRESSION
	instData.init();
	BitSet( instData.m_style, GWS_PUSH_BUTTON | GWS_MOUSE_TRACK );
	instData.m_textLabelString = "Debug: Compress/Decompress Maps";
	instData.setTooltipText(L"Only Used in Debug and Internal!");
	buttonCompressTest = TheWindowManager->gogoGadgetPushButton( parentMainMenu,
																									 WIN_STATUS_ENABLED | WIN_STATUS_IMAGE,
																									 25, 175,
																									 400, 400,
																									 &instData, nullptr, TRUE );
#endif // TEST_COMPRESSION

	instData.init();
	BitSet( instData.m_style, GWS_PUSH_BUTTON | GWS_MOUSE_TRACK );
	instData.m_textLabelString = "Debug: Load Map";

	instData.setTooltipText(L"Only Used in Debug and Internal!");
	buttonCampaign = TheWindowManager->gogoGadgetPushButton( parentMainMenu,
																									 WIN_STATUS_ENABLED,
																									 25, 54,
																									 180, 26,
																									 &instData, nullptr, TRUE );
#endif

	initLabelVersion();

	//TheShell->registerWithAnimateManager(buttonCampaign, WIN_ANIMATION_SLIDE_LEFT, TRUE, 800);
	//TheShell->registerWithAnimateManager(buttonSkirmish, WIN_ANIMATION_SLIDE_LEFT, TRUE, 600);
//	TheShell->registerWithAnimateManager(buttonSinglePlayer, WIN_ANIMATION_SLIDE_LEFT, TRUE, 400);
//	TheShell->registerWithAnimateManager(buttonMultiPlayer, WIN_ANIMATION_SLIDE_LEFT, TRUE, 200);
//	TheShell->registerWithAnimateManager(buttonOptions, WIN_ANIMATION_SLIDE_LEFT, TRUE, 1);
//	TheShell->registerWithAnimateManager(buttonExit, WIN_ANIMATION_SLIDE_RIGHT, TRUE, 1);
//
	layout->hide( FALSE );

	/*
	if (!checkedForUpdate)
	{
		DWORD state = 0;
		Bool isConnected = InternetGetConnectedState(&state, 0);
		if (isConnected && !(state & INTERNET_CONNECTION_MODEM_BUSY))
		{
			// wohoo - we're connected!  fire off a check for updates
			checkedForUpdate = TRUE;
			DEBUG_LOG(("Looking for a patch for productID=%d, versionStr=%s, distribution=%d",
				gameProductID, gameVersionUniqueIDStr, gameDistributionID));
			ptCheckForPatch( gameProductID, gameVersionUniqueIDStr, gameDistributionID, patchAvailableCallback, PTFalse, nullptr );
			//ptCheckForPatch( productID, versionUniqueIDStr, distributionID, mapPackAvailableCallback, PTFalse, nullptr );
		}
	}
	if (getUpdate != nullptr)
	{
		getUpdate->winHide( TRUE );
		//getUpdate->winEnable( FALSE );
	}
	/**/

	// GeneralsX @feature BenderAI 21/04/2026 Start background GitHub release check for tagged builds
#ifdef SAGE_UPDATE_CHECK
	UpdateChecker::start();
#endif

#if defined(SAGE_USE_GAMESPY)
	if (TheGameSpyPeerMessageQueue && !TheGameSpyPeerMessageQueue->isConnected())
	{
		DEBUG_LOG(("Tearing down GameSpy from MainMenuInit()"));
#ifndef SAGE_USE_NGMP
		TearDownGameSpy();
#endif
	}
#endif
	if (TheMapCache)
		TheMapCache->updateCache();

	/*
	if (MOTDBuffer && buttonMOTD)
	{
		buttonMOTD->winHide(FALSE);
	}
	*/

	TheShell->loadScheme("MainMenu");
	raiseMessageBoxes = TRUE;

//	if(!localAnimateWindowManager)
//		localAnimateWindowManager = NEW AnimateWindowManager;

	//pendingDropDown =DROPDOWN_MAIN;


	GameWindow *rule = TheWindowManager->winGetWindowFromId( parentMainMenu, TheNameKeyGenerator->nameToKey( "MainMenu.wnd:MainMenuRuler" ) );
	if(rule)
		rule->winHide(TRUE);
	campaignSelected = FALSE;
//	dropDownWindows[DROPDOWN_MAIN]->winHide(FALSE);
	if(FirstTimeRunningTheGame)
	{
		TheMouse->setVisibility(FALSE);

		TheTransitionHandler->reverse("FadeWholeScreen");
		FirstTimeRunningTheGame  = FALSE;
	}
	else
	{
		showFade = TRUE;
		justEntered = TRUE;
		initialGadgetDelay = 2;
		if(rule)
		rule->winHide(FALSE);
	}

	// UA build: the main menu of the Rubizh game: one button straight into a battle with bots, one to play with friends
	{
		GameWindow *single = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonSinglePlayerID );
		if (single)
			GadgetButtonSetText( single, UnicodeString(UA_T(L"\u0428\u0412\u0418\u0414\u041a\u0418\u0419 \u0411\u0406\u0419", L"QUICK BATTLE")) );
		GameWindow *multi = TheWindowManager->winGetWindowFromId( parentMainMenu, buttonMultiPlayerID );
		if (multi)
			GadgetButtonSetText( multi, UnicodeString(UA_T(L"\u041e\u041d\u041b\u0410\u0419\u041d", L"ONLINE")) );
		GameWindow *version = TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "MainMenu.wnd:LabelVersion" ) );
		if (version)
			GadgetStaticTextSetText( version, UnicodeString(UA_T(L"\u0420\u0423\u0411\u0406\u0416 \u00b7 \u0440\u0443\u0448\u0456\u0439 UA \u00b7 F9 \u2014 \u043f\u0430\u0443\u0437\u0430", L"RUBIZH \u00b7 UA engine \u00b7 F9 \u2014 pause")) );
	}

	layout->bringForward();
	// set keyboard focus to main parent
	TheWindowManager->winSetFocus( parentMainMenu );
	if (!uaMenuLabels[0])
	{
		uaMenuLabels[0] = uaMenuOverlay();
	}
	if (!uaMenuLabels[0])
	{
			uaMenuLabels[0] = uaMenuLabel(0.05f, 0.06f, 0.45f, 0.12f, 44, TRUE, GameMakeColor(242, 181, 58, 255), UnicodeString(UA_T(L"\u0420\u0423\u0411\u0406\u0416", L"RUBIZH")));
			uaMenuLabels[1] = uaMenuLabel(0.05f, 0.17f, 0.45f, 0.05f, 14, FALSE, GameMakeColor(232, 230, 220, 255), UnicodeString(UA_T(L"\u0417\u0430\u0445\u0456\u0434 \u043f\u0440\u043e\u0442\u0438 \u0421\u0445\u043e\u0434\u0443 \u00b7 \u0442\u0440\u0438 \u043b\u0456\u043d\u0456\u0457 \u00b7 \u0430\u0435\u0440\u043e\u0434\u0440\u043e\u043c \u00b7 \u00ab\u0422\u0440\u0438\u043c\u0430\u0442\u0438 \u0440\u0443\u0431\u0456\u0436\u00bb", L"West against East \u00b7 three lanes \u00b7 airfield \u00b7 \u201cHold the line\u201d")));
			uaMenuLabels[2] = uaMenuLabel(0.05f, 0.23f, 0.45f, 0.05f, 11, FALSE, GameMakeColor(169, 176, 154, 255), UnicodeString(UA_T(L"\u0428\u0432\u0438\u0434\u043a\u0438\u0439 \u0431\u0456\u0439: \u043e\u0434\u0440\u0430\u0437\u0443 \u0432 \u0433\u0440\u0443 \u043d\u0430 \u043d\u0430\u0448\u0456\u0439 \u043a\u0430\u0440\u0442\u0456 \u00b7 Shift+\u043a\u043b\u0456\u043a \u2014 \u0441\u0432\u043e\u0457 \u043d\u0430\u043b\u0430\u0448\u0442\u0443\u0432\u0430\u043d\u043d\u044f \u00b7 F9 \u2014 \u043f\u0430\u0443\u0437\u0430", L"Quick battle: straight into a game on our map \u00b7 Shift+click \u2014 your own settings \u00b7 F9 \u2014 pause")));
		}


}

//-------------------------------------------------------------------------------------------------
/** Main menu shutdown method */
//-------------------------------------------------------------------------------------------------
void MainMenuShutdown( WindowLayout *layout, void *userData )
{
	if (!startGame)
		isShuttingDown = TRUE;
	// UA build: the Rubizh menu stays on screen while the stock menu plays its closing animation underneath;
	// shutdownComplete() takes it away. Only the plain text labels (no overlay) go now.
	if (!g_uaMenuOverlay || startGame)
	{
		g_uaMenuOverlay = nullptr;
		for (Int uaI = 0; uaI < 3; ++uaI)
		{
			if (uaMenuLabels[uaI])
			{
				TheWindowManager->winDestroy(uaMenuLabels[uaI]);
				uaMenuLabels[uaI] = nullptr;
			}
		}
	}
	if (fallbackCreditLabel)
	{
		TheWindowManager->winDestroy(fallbackCreditLabel);
		fallbackCreditLabel = nullptr;
	}
	// GeneralsX @bugfix fbraz3 12/05/2026 Collapse difficulty panel geometry before destroying injected AI buttons so reused layouts do not accumulate offsets
	destroyDifficultyMenuCustomAIButtons();

#ifdef SAGE_UPDATE_CHECK
	// GeneralsX @bugfix BenderAI 21/04/2026 Destroy the update notification button on
	// shutdown so the pointer cannot dangle if the main menu is reopened in the same session.
	if (updateNotifyButton)
	{
		TheWindowManager->winDestroy(updateNotifyButton);
		updateNotifyButton = nullptr;
	}
#if defined(SAGE_USE_NGMP)
	if (s_waitingUpdateCheckBeforeOnline)
	{
		s_waitingUpdateCheckBeforeOnline = FALSE;
		ClearGSMessageBoxes();
	}
#endif
#endif

#if defined(SAGE_USE_GAMESPY)
	CancelPatchCheckCallback();
#endif

	// if we are shutting down for an immediate pop, skip the animations
	Bool popImmediate = *(Bool *)userData;

//	if(winVidManager)
	//		delete winVidManager;
	//	winVidManager = nullptr;


	if( popImmediate )
	{
//		if(localAnimateWindowManager)
//		{
//			delete localAnimateWindowManager;
//			localAnimateWindowManager = nullptr;
//		}
		shutdownComplete( layout );
		return;

	}

	if (!startGame)
		TheShell->reverseAnimatewindow();
	//TheShell->reverseAnimatewindow();
//	if(localAnimateWindowManager && dropDown != DROPDOWN_NONE)
//		localAnimateWindowManager->reverseAnimateWindow();
}

#if !defined(SAGE_USE_GAMESPY) && !defined(SAGE_USE_NGMP)
Bool DontShowMainMenu = FALSE;
#else
extern Bool DontShowMainMenu;
#endif

////////////////////////////////////////////////////////////////////////////
//Allows the user to confirm the change, goes back to the previous mode
//if the time to change expires.
////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
// Accept Resolution callback method
//-------------------------------------------------------------------------------------------------
void AcceptResolution()
{
	//Keep new settings and bail with setting the display changed flag
	//set to off
	oldDispSettings = newDispSettings;
	dispChanged = FALSE;
}

//-------------------------------------------------------------------------------------------------
// Decline Resolution callback method
//-------------------------------------------------------------------------------------------------
void DeclineResolution()
{
	//Revert back to old resolution and reset all necessary
	//parts of the shell

	if (TheDisplay->setDisplayMode(oldDispSettings.xRes, oldDispSettings.yRes,
										oldDispSettings.bitDepth, oldDispSettings.windowed))
	{
		dispChanged = FALSE;
		newDispSettings = oldDispSettings;

		TheWritableGlobalData->m_xResolution = newDispSettings.xRes;
		TheWritableGlobalData->m_yResolution = newDispSettings.yRes;

		TheHeaderTemplateManager->onResolutionChanged();
		TheMouse->onResolutionChanged();

		OptionPreferences optionPref;
		optionPref["Resolution"] = UAOldResolution;
		optionPref.write();

		TheShell->recreateWindowLayouts();

		TheInGameUI->recreateControlBar();
	}
}

//-------------------------------------------------------------------------------------------------
// Accept/Decline Resolution dialog method
//-------------------------------------------------------------------------------------------------
void DoResolutionDialog()
{
	//Bring up a dialog to accept the resolution chosen in the options menu
	UnicodeString resolutionNew;

	UnicodeString resTimerString = TheGameText->fetch("GUI:Resolution");

	resolutionNew.format(L": %dx%d\n", newDispSettings.xRes , newDispSettings.yRes);

	resTimerString.concat(resolutionNew);


	resAcceptMenu = TheWindowManager->gogoMessageBox( CORNER, CORNER, -1, -1,MSG_BOX_OK | MSG_BOX_CANCEL ,
																									 TheGameText->fetch("GUI:Resolution"),
																									 resTimerString, nullptr, nullptr, AcceptResolution,
																									 DeclineResolution);
}

/* This function is not being currently used because we do not need a timer on the
// dialog box.
//-------------------------------------------------------------------------------------------------
//ResolutionDialogUpdate() - if resolution dialog box is shown, this must count 10 seconds for
//	accepting resolution changes otherwise we go back to previous display settings
//-------------------------------------------------------------------------------------------------
void ResolutionDialogUpdate()
{
	if (timeStarted == 0 && currentTime == 0)
	{
		timeStarted = currentTime = time(nullptr);
	}
	else
	{
		currentTime = time(nullptr);
	}

	if ( ( currentTime - timeStarted ) >= TIME_OUT)
	{
		currentTime = timeStarted = 0;
		DeclineResolution();
	}
	//------------------------------------------------------------------------------------------------------
	// Used for debugging purposes
	//------------------------------------------------------------------------------------------------------
	DEBUG_LOG(("Resolution Timer :  started at %d,  current time at %d, frameTicker is %d", timeStarted,
							time(nullptr) , currentTime));
}
*/

//-------------------------------------------------------------------------------------------------
/** Main menu update method */
//-------------------------------------------------------------------------------------------------
void DownloadMenuUpdate( WindowLayout *layout, void *userData );
void MainMenuUpdate( WindowLayout *layout, void *userData )
{
	// The stock menu comes up after ours when it fades in, so ours is lifted for a while; never over a page that was opened
	// meanwhile: it would be hidden and still take every click. Once that page is gone ours is lifted again.
	static Bool s_uaCovered = FALSE;
	if (TheWindowManager->uaHasModal())
		s_uaCovered = TRUE;
	else if ((s_uaTopFrames > 0 || s_uaCovered) && uaMenuLabels[0] && !uaMenuLabels[0]->winIsHidden())
	{
		s_uaCovered = FALSE;
		uaMenuLabels[0]->winBringToTop();
	}
	if (s_uaTopFrames > 0)
		--s_uaTopFrames;
	if( TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() )
	{
		return;
	}
	if (s_uaTopFrames == 0 && !TheWindowManager->uaHasModal() && uaMenuLabels[0] && !uaMenuLabels[0]->winIsHidden() && !buttonPushed && TheShell->isAnimFinished())
		UAGuide_ask();
	if(DontShowMainMenu && justEntered)
		justEntered = FALSE;

#if defined(SAGE_USE_NGMP)
	if (NGMP_OnlineServicesManager::getInstance().isLoggedIn()) {
		if (buttonPushed) {
			buttonPushed = FALSE; 
			dontAllowTransitions = FALSE;
			std::string username = NGMP_OnlineServicesManager::getInstance().getUsername();
			int64_t userId = NGMP_OnlineServicesManager::getInstance().getUserId();
			if (TheGameSpyInfo) {
				TheGameSpyInfo->setLocalName(AsciiString(username.c_str()));
				TheGameSpyInfo->setLocalProfileID(static_cast<Int>(userId));
			}
			TheShell->push("Menus/WOLWelcomeMenu.wnd");
		}
	} else if (!NGMP_OnlineServicesManager::getInstance().isWaitingBrowserLogin()) {
		// GeneralsX @bugfix fbraz3 12/09/2026 Restore main menu UI if browser login was cancelled or failed
		if (buttonPushed && dropDown == DROPDOWN_NONE) {
			for (Int i = 0; i < DROPDOWN_COUNT; ++i) {
				if (dropDownWindows[i]) {
					dropDownWindows[i]->winHide(i != DROPDOWN_MAIN);
				}
			}
			TheTransitionHandler->remove("MainMenuMultiPlayerMenuTransitionToNext");
			HandleCanceledDownload(TRUE);
			dontAllowTransitions = FALSE;
			if (parentMainMenu) {
				TheWindowManager->winSetFocus(parentMainMenu);
			}
		}
	}
#endif

	// GeneralsX @feature BenderAI 21/04/2026 Poll background update check; create dynamic button when update found
#ifdef SAGE_UPDATE_CHECK
	if (updateNotifyButton == nullptr)
	{
		const char* latestTag = nullptr;
		if (UpdateChecker::poll(&latestTag) && latestTag != nullptr && TheDisplay && parentMainMenu)
		{
			s_updateLatestTag = latestTag;

			const Int btnW = 260;
			const Int btnH = 26;
			const Int margin = 8;
			// GeneralsX @feature ClaudeCode 22/11/2026 Relative to the main menu parent, which spans the UI layout rect.
			const Int x = TheDisplay->getUILayoutWidth()  - btnW - margin;
			const Int y = TheDisplay->getHeight() - btnH - margin;

			WinInstanceData instData;
			instData.init();
			BitSet(instData.m_style, GWS_PUSH_BUTTON | GWS_MOUSE_TRACK);

			UnicodeString btnText;
			btnText.format(L"Update available: %hs - click to download", latestTag);
			instData.setTooltipText(btnText);

			AsciiString labelKey = "GeneralsXUpdateNotify";
			instData.m_textLabelString = labelKey;

			updateNotifyButton = TheWindowManager->gogoGadgetPushButton(
				parentMainMenu,
				WIN_STATUS_ENABLED,
				x, y, btnW, btnH,
				&instData, nullptr, TRUE);

			if (updateNotifyButton)
			{
				int baseSize = 10;
				float scaleY = TheDisplay ? ((float)TheDisplay->getHeight() / 600.0f) : 1.0f;
				int scaledSize = (scaleY > 1.0f) ? (int)(baseSize * scaleY * 0.70f) : baseSize;
				if (scaledSize < baseSize) scaledSize = baseSize;
				GameFont* font = TheWindowManager->winFindFont("Arial", scaledSize, FALSE);
				if (font)
					updateNotifyButton->winSetFont(font);

				UnicodeString displayText;
				displayText.format(L"Update available: %hs", latestTag);
				GadgetButtonSetText(updateNotifyButton, displayText);
			}
		}
	}

#if defined(SAGE_USE_NGMP)
	// GeneralsX @feature fbraz3 07/10/2026 Poll pending update check before transitioning to Online
	if (s_waitingUpdateCheckBeforeOnline)
	{
		if (UpdateChecker::isDone())
		{
			s_waitingUpdateCheckBeforeOnline = FALSE;
			ClearGSMessageBoxes();

			if (UpdateChecker::hasUpdate())
			{
				UnicodeString msg(L"A newer version of GeneralsX is available. You must update before playing online.");
				const char* tag = UpdateChecker::getLatestTag();
				if (tag && tag[0] != '\0')
				{
					char buf[256];
					snprintf(buf, sizeof(buf), "A newer version of GeneralsX (%s) is available. You must update before playing online.", tag);
					msg = NGMP::UTF8ToUnicode(buf);
				}
				GSMessageBoxOk(UnicodeString(L"Update Required"), msg, []() {
					const char* url = UpdateChecker::getReleasesUrl();
					if (url)
					{
						NGMP::OpenURL(url);
					}
				});
			}
			else
			{
				dontAllowTransitions = TRUE;
				buttonPushed = TRUE;
				dropDownWindows[DROPDOWN_MULTIPLAYER]->winHide(FALSE);
				TheTransitionHandler->reverse("MainMenuMultiPlayerMenuTransitionToNext");
				NGMP_OnlineServicesManager::getInstance().init();
				if (!NGMP_OnlineServicesManager::getInstance().isLoggedIn())
				{
					NGMP_OnlineServicesManager::getInstance().beginLogin();
				}
				dropDown = DROPDOWN_NONE;
			}
		}
	}
#endif
#endif

	if (TheDownloadManager && !TheDownloadManager->isDone())
	{
		TheDownloadManager->update();
		DownloadMenuUpdate(layout, userData);
	}

	/* This is also commented for the same reason as the top
	if (dispChanged)
	{
		ResolutionDialogUpdate();
		return;
	}
	*/

	if(justEntered)
	{
		if(initialGadgetDelay == 1)
		{
			TheTransitionHandler->setGroup("MainMenuDefaultMenuLogoFade");
			TheWindowManager->winSetFocus( parentMainMenu );
			initialGadgetDelay = 2;
			justEntered = FALSE;
		}
		else
			initialGadgetDelay--;
	}

	if(dontAllowTransitions && TheTransitionHandler->isFinished())
		dontAllowTransitions = FALSE;

	if(showLogo && dontAllowTransitions == FALSE)
	{
//		if(showFrames == SHOW_FRAMES_LIMIT)
//		{
//			TheTransitionHandler->remove("MainMenuSinglePlayerMenu");
			switch (showSide) {
			case SHOW_TRAINING:
				TheTransitionHandler->setGroup("MainMenuFactionTraining");
				break;
			case SHOW_CHINA:
				TheTransitionHandler->setGroup("MainMenuFactionChina");
				break;
			case SHOW_GLA:
				TheTransitionHandler->setGroup("MainMenuFactionGLA");
				break;
			case SHOW_USA:
				TheTransitionHandler->setGroup("MainMenuFactionUS");
				break;
			case SHOW_SKIRMISH:
				TheTransitionHandler->setGroup("MainMenuFactionSkirmish");
				break;
			}
			showLogo = FALSE;
//			showFrames = 0;
//			logoIsShown = TRUE;
//		}
//		else
//			showFrames++;
	}

//	if(showFade)
//	{
//		showFade = FALSE;
//		TheTransitionHandler->reverse("FadeWholeScreen");
//	}
////
//	if (notShown)
//	{
//		if(initialGadgetDelay == 1)
//		{
//			dropDownWindows[DROPDOWN_MAIN]->winHide(FALSE);
//			TheTransitionHandler->setGroup("MainMenuFade", TRUE);
//			TheTransitionHandler->setGroup("MainMenuDefaultMenu");
//			TheMouse->setVisibility(TRUE);
//			initialGadgetDelay = 2;
//			notShown = FALSE;
//		}
//		else
//			initialGadgetDelay--;
//	}

#if defined(SAGE_USE_GAMESPY) || defined(SAGE_USE_NGMP)
	if (raiseMessageBoxes)
	{
		RaiseGSMessageBox();
		raiseMessageBoxes = FALSE;
	}
#endif

#if defined(SAGE_USE_GAMESPY)
	HTTPThinkWrapper();
	GameSpyUpdateOverlays();
#elif defined(SAGE_USE_NGMP)
	GameSpyUpdateOverlays();
#endif
//	if(localAnimateWindowManager)
//		localAnimateWindowManager->update();
//	if(localAnimateWindowManager && pendingDropDown != DROPDOWN_NONE && localAnimateWindowManager->isFinished())
//	{
//		localAnimateWindowManager->reset();
//		if(dropDown != DROPDOWN_NONE)
//			dropDownWindows[dropDown]->winHide(TRUE);
//		dropDown = pendingDropDown;
//		dropDownWindows[dropDown]->winHide(FALSE);
//		localAnimateWindowManager->registerGameWindow(dropDownWindows[dropDown],WIN_ANIMATION_SLIDE_TOP_FAST,TRUE,1,1);
//		//buttonPushed = FALSE;
//		pendingDropDown = DROPDOWN_NONE;
//	}
//	else if(localAnimateWindowManager && dropDown == DROPDOWN_NONE && pendingDropDown == DROPDOWN_NONE && localAnimateWindowManager->isReversed() && localAnimateWindowManager->isFinished())
//	{
//		localAnimateWindowManager->reset();
//		for(Int i = 1; i < DROPDOWN_COUNT; ++i)
//			dropDownWindows[i]->winHide(TRUE);
//	}





	if (startGame && TheShell->isAnimFinished() && TheTransitionHandler->isFinished())
	{
		doGameStart();
	}

	// We'll only be successful if we've requested to
	if(isShuttingDown && TheShell->isAnimFinished() && TheTransitionHandler->isFinished())
	{
		shutdownComplete(layout);
	}


	// We'll only be successful if we've requested to
//	if(TheShell->isAnimReversed() && TheShell->isAnimFinished())
//		shutdownComplete( layout );

//	if(winVidManager)
//		winVidManager->update();

}

//-------------------------------------------------------------------------------------------------
/** Main menu input callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType MainMenuInput( GameWindow *window, UnsignedInt msg,
																		WindowMsgData mData1, WindowMsgData mData2 )
{
	if(!notShown)
		return MSG_IGNORED;

	switch( msg )
	{
		// --------------------------------------------------------------------------------------------
		case GWM_MOUSE_POS:
		{
			// TheSuperHackers @tweak 26/02/2026 Show mouse and menu immediately when shellmap is disabled.
			Bool doShow = !TheGlobalData->m_shellMapOn;

			if (!doShow)
			{
				ICoord2D mouse;
				mouse.x = mData1 & 0xFFFF;
				mouse.y = mData1 >> 16;

				static Int mousePosX = mouse.x;
				static Int mousePosY = mouse.y;

				doShow = abs(mouse.x - mousePosX) > 20 || abs(mouse.y - mousePosY) > 20;
			}

			if (doShow)
			{
				initialGadgetDelay = 1;
				dropDownWindows[DROPDOWN_MAIN]->winHide(FALSE);
				TheTransitionHandler->setGroup("MainMenuFade", TRUE);
				TheTransitionHandler->setGroup("MainMenuDefaultMenu");
				TheMouse->setVisibility(TRUE);
				notShown = FALSE;
				return MSG_HANDLED;
			}

			break;
		}

		// --------------------------------------------------------------------------------------------
		case GWM_CHAR:
		{
			initialGadgetDelay = 1;
			dropDownWindows[DROPDOWN_MAIN]->winHide(FALSE);
			TheTransitionHandler->setGroup("MainMenuFade", TRUE);
			TheTransitionHandler->setGroup("MainMenuDefaultMenu");
			TheMouse->setVisibility(TRUE);
			notShown = FALSE;
			return MSG_HANDLED;
		}
	}

	return MSG_IGNORED;
}

void PrintOffsetsFromControlBarParent();
//-------------------------------------------------------------------------------------------------
/** Main menu window system callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType MainMenuSystem( GameWindow *window, UnsignedInt msg,
										 WindowMsgData mData1, WindowMsgData mData2 )
{
	static Bool triedToInitWOLAPI = FALSE;
	static Bool canInitWOLAPI = FALSE;

	switch( msg )
	{

		//---------------------------------------------------------------------------------------------
		case GWM_CREATE:
		{
#if defined(SAGE_USE_GAMESPY)
			ghttpStartup();
#endif
			break;
		}

		//---------------------------------------------------------------------------------------------
		case GWM_DESTROY:
		{
#if defined(SAGE_USE_GAMESPY)
			ghttpCleanup();
			DEBUG_LOG(("Tearing down GameSpy from MainMenuSystem(GWM_DESTROY)"));
#ifndef SAGE_USE_NGMP
			TearDownGameSpy();
#endif
			StopAsyncDNSCheck(); // kill off the async DNS check thread in case it is still running
#endif
			break;

		}

		// --------------------------------------------------------------------------------------------
		case GWM_INPUT_FOCUS:
		{

			// if we're givin the opportunity to take the keyboard focus we must say we want it
			if( mData1 == TRUE )
				*(Bool *)mData2 = TRUE;

			break;

		}
		//---------------------------------------------------------------------------------------------
		case GBM_MOUSE_ENTERING:
		{
			GameWindow *control = (GameWindow *)mData1;
			Int controlID = control->winGetWindowId();
			if(controlID == onlineID)
			{
				TheScriptEngine->signalUIInteract(TheShellHookNames[SHELL_SCRIPT_HOOK_MAIN_MENU_ONLINE_HIGHLIGHTED]);
			}
			else if(controlID == networkID)
			{
				TheScriptEngine->signalUIInteract(TheShellHookNames[SHELL_SCRIPT_HOOK_MAIN_MENU_NETWORK_HIGHLIGHTED]);
			}
			else if(controlID == optionsID)
			{
				TheScriptEngine->signalUIInteract(TheShellHookNames[SHELL_SCRIPT_HOOK_MAIN_MENU_OPTIONS_HIGHLIGHTED]);
			}
			else if(controlID == exitID)
			{
				TheScriptEngine->signalUIInteract(TheShellHookNames[SHELL_SCRIPT_HOOK_MAIN_MENU_EXIT_HIGHLIGHTED]);
			}
			else if(controlID == buttonChallengeID)
			{
				if(dontAllowTransitions && !campaignSelected)
				{
					showLogo = TRUE;
					showSide = SHOW_TRAINING;
				}

				if(campaignSelected || dontAllowTransitions)
					break;

				TheTransitionHandler->setGroup("MainMenuFactionTraining");
			}
/*			else if(controlID == buttonTRAININGID)
			{
				if(dontAllowTransitions && !campaignSelected)
				{
					showLogo = TRUE;
					showSide = SHOW_TRAINING;
				}

				if(campaignSelected || dontAllowTransitions)
					break;
				//TheTransitionHandler->remove("MainMenuSinglePlayerMenu");

				TheTransitionHandler->setGroup("MainMenuFactionTraining");

				//showSelectiveButtons(SHOW_NONE);
			}
*/			else if(controlID == skirmishID)
			{
				if(dontAllowTransitions && !campaignSelected)
				{
					showLogo = TRUE;
					showSide = SHOW_SKIRMISH;
				}

				if(campaignSelected || dontAllowTransitions)
					break;
				//TheTransitionHandler->remove("MainMenuSinglePlayerMenu");

				TheTransitionHandler->setGroup("MainMenuFactionSkirmish");
				//showSelectiveButtons(SHOW_NONE);
			}

			else if(controlID == buttonUSAID)
			{
				if(dontAllowTransitions && !campaignSelected)
				{
					showLogo = TRUE;
					showSide = SHOW_USA;
				}

				if(campaignSelected || dontAllowTransitions)
					break;
				//TheTransitionHandler->remove("MainMenuSinglePlayerMenu");

				TheTransitionHandler->setGroup("MainMenuFactionUS");
//				showLogo = TRUE;
//				showFrames = 0;
//				showSide = SHOW_USA;

			}
			else if(controlID == buttonGLAID)
			{
				if(dontAllowTransitions && !campaignSelected)
				{
					showLogo = TRUE;
					showSide = SHOW_GLA;
				}

				if(campaignSelected || dontAllowTransitions)
					break;
				//TheTransitionHandler->remove("MainMenuSinglePlayerMenu");
				TheTransitionHandler->setGroup("MainMenuFactionGLA");
//				showLogo = TRUE;
//				showFrames = 0;
//				showSide = SHOW_GLA;
			}
			else if(controlID == buttonChinaID)
			{
				if(dontAllowTransitions && !campaignSelected)
				{
					showLogo = TRUE;
					showSide = SHOW_CHINA;
				}
				if(campaignSelected || dontAllowTransitions)
					break;
				//TheTransitionHandler->remove("MainMenuSinglePlayerMenu");
				TheTransitionHandler->setGroup("MainMenuFactionChina");
//				showLogo = TRUE;
//				showFrames = 0;
//				showSide = SHOW_CHINA;
			}

		break;
		}
		//---------------------------------------------------------------------------------------------
		case GBM_MOUSE_LEAVING:
		{
			GameWindow *control = (GameWindow *)mData1;
			Int controlID = control->winGetWindowId();

			if(controlID == onlineID)
			{
				TheScriptEngine->signalUIInteract(TheShellHookNames[SHELL_SCRIPT_HOOK_MAIN_MENU_ONLINE_UNHIGHLIGHTED]);
			}
			else if(controlID == networkID)
			{
				TheScriptEngine->signalUIInteract(TheShellHookNames[SHELL_SCRIPT_HOOK_MAIN_MENU_NETWORK_UNHIGHLIGHTED]);
			}
			else if(controlID == optionsID)
			{
				TheScriptEngine->signalUIInteract(TheShellHookNames[SHELL_SCRIPT_HOOK_MAIN_MENU_OPTIONS_UNHIGHLIGHTED]);
			}
			else if(controlID == exitID)
			{
				TheScriptEngine->signalUIInteract(TheShellHookNames[SHELL_SCRIPT_HOOK_MAIN_MENU_EXIT_UNHIGHLIGHTED]);
			}
			else if(controlID == buttonChallengeID)
			{
				if(dontAllowTransitions && !campaignSelected && showLogo)
				{
					showLogo = FALSE;
					showSide = SHOW_NONE;
				}

				if(campaignSelected || dontAllowTransitions)
					break;

				// we'll just use the training logo anim for now
				TheTransitionHandler->reverse("MainMenuFactionTraining");
			}
/*			else if(controlID == buttonTRAININGID)
			{
				if(dontAllowTransitions && !campaignSelected && showLogo)
				{
					showLogo = FALSE;
					showSide = SHOW_NONE;
				}

				if(campaignSelected || dontAllowTransitions)
					break;
				TheTransitionHandler->reverse("MainMenuFactionTraining");

				//showSelectiveButtons(SHOW_NONE);
			}
*/			else if(controlID == skirmishID)
			{
				if(dontAllowTransitions && !campaignSelected && showLogo)
				{
					showLogo = FALSE;
					showSide = SHOW_NONE;
				}
				if(campaignSelected || dontAllowTransitions)
					break;
				TheTransitionHandler->reverse("MainMenuFactionSkirmish");
				//showSelectiveButtons(SHOW_NONE);
			}
			else if(controlID == buttonUSAID)
			{
				if(dontAllowTransitions && !campaignSelected && showLogo)
				{
					showLogo = FALSE;
					showSide = SHOW_NONE;
				}
				if(campaignSelected || dontAllowTransitions)
					break;
				TheTransitionHandler->reverse("MainMenuFactionUS");

				//showSelectiveButtons(SHOW_NONE);
			}
			else if(controlID == buttonGLAID)
			{
				if(dontAllowTransitions && !campaignSelected && showLogo)
				{
					showLogo = FALSE;
					showSide = SHOW_NONE;
				}
				if(campaignSelected || dontAllowTransitions)
					break;
				TheTransitionHandler->reverse("MainMenuFactionGLA");
				//showSelectiveButtons(SHOW_NONE);
			}
			else if(controlID == buttonChinaID)
			{
				if(dontAllowTransitions && !campaignSelected && showLogo)
				{
					showLogo = FALSE;
					showSide = SHOW_NONE;
				}
				if(campaignSelected || dontAllowTransitions)
					break;
				TheTransitionHandler->reverse("MainMenuFactionChina");
				//showSelectiveButtons(SHOW_NONE);
			}
		break;
		}
		//---------------------------------------------------------------------------------------------
		case GBM_SELECTED:
		{

			GameWindow *control = (GameWindow *)mData1;
			Int controlID = control->winGetWindowId();

			if(buttonPushed)
				break;
#if defined(RTS_DEBUG) || defined RTS_PROFILE_LEGACY
			if( control == buttonCampaign )
			{
				buttonPushed = TRUE;
				TheShell->push("Menus/MapSelectMenu.wnd");
				// As soon as we have a campaign, add it in here!;
			}
#ifdef TEST_COMPRESSION
			else if( control == buttonCompressTest )
			{
				DoCompressTest();
			}
#endif // TEST_COMPRESSION
			else
#endif

			// don't allow mouse click slop that occurs during transitions to unset this flag
			if (TheTransitionHandler->isFinished() &&
				controlID != buttonEasyID && controlID != buttonMediumID && controlID != buttonHardID && !findChallengeAIButtonByID(controlID))
			{
				// this toggle must only be reset if one of these buttons have not been pressed
				// ...the difficulty selection behavior must have a chance to act upon this toggle
				launchChallengeMenu = FALSE;
			}


			if( controlID == buttonSinglePlayerID )
			{
				if(dontAllowTransitions)
					break;
				// UA build: quick start on the Rubizh map with bots; Shift+click opens the full skirmish setup
				g_uaQuickStart = s_uaMenuChoice ? (s_uaMenuChoice == 1) : !(TheKeyboard && TheKeyboard->isShift());
				s_uaMenuChoice = 0;
				dontAllowTransitions = TRUE;
				buttonPushed = TRUE;
				dropDownWindows[DROPDOWN_MAIN]->winHide(FALSE);
				TheTransitionHandler->reverse("MainMenuDefaultMenu");
				TheShell->push( "Menus/SkirmishGameOptionsMenu.wnd" );
				TheScriptEngine->signalUIInteract(TheShellHookNames[SHELL_SCRIPT_HOOK_MAIN_MENU_SKIRMISH_SELECTED]);
			}
			else if( controlID == buttonSingleBackID )
			{
				if(campaignSelected || dontAllowTransitions)
					break;
				buttonPushed = FALSE;
				dropDownWindows[DROPDOWN_MAIN]->winHide(FALSE);
				TheTransitionHandler->remove("MainMenuSinglePlayerMenu");
				TheTransitionHandler->reverse("MainMenuSinglePlayerMenuBack");
				TheTransitionHandler->setGroup("MainMenuDefaultMenu");
				dontAllowTransitions = TRUE;
			}
			else if( controlID == buttonMultiBackID )
			{
				if (uaMenuLabels[0])
					uaMenuLabels[0]->winHide(FALSE);
				if(dontAllowTransitions)
					break;
				dontAllowTransitions = TRUE;
				buttonPushed = FALSE;
				dropDownWindows[DROPDOWN_MAIN]->winHide(FALSE);
				TheTransitionHandler->remove("MainMenuMultiPlayerMenu");
				TheTransitionHandler->reverse("MainMenuMultiPlayerMenuReverse");
				TheTransitionHandler->setGroup("MainMenuDefaultMenu");
			}
			else if( controlID == buttonLoadReplayBackID )
			{
				if(dontAllowTransitions)
					break;
				dontAllowTransitions = TRUE;
				buttonPushed = FALSE;
				dropDownWindows[DROPDOWN_MAIN]->winHide(FALSE);
				TheTransitionHandler->remove("MainMenuLoadReplayMenu");
				TheTransitionHandler->reverse("MainMenuLoadReplayMenuBack");
				TheTransitionHandler->setGroup("MainMenuDefaultMenu");
			}

			else if( control == buttonCredits )
			{
				if(dontAllowTransitions)
					break;
				dontAllowTransitions = TRUE;
				buttonPushed = TRUE;
				TheShell->push("Menus/CreditsMenu.wnd" );
				dropDownWindows[DROPDOWN_MAIN]->winHide(FALSE);
				TheTransitionHandler->reverse("MainMenuDefaultMenu");
			}
			else if( controlID == buttonMultiPlayerID)
			{
				if(dontAllowTransitions)
					break;
				dontAllowTransitions = TRUE;
				//buttonPushed = TRUE;
				buttonPushed = FALSE;
				dropDownWindows[DROPDOWN_MULTIPLAYER]->winHide(FALSE);
				TheTransitionHandler->remove("MainMenuDefaultMenu");
				TheTransitionHandler->reverse("MainMenuDefaultMenuBack");
				TheTransitionHandler->setGroup("MainMenuMultiPlayerMenu");
			}
			else if( controlID == buttonLoadReplayID)
			{
				if(dontAllowTransitions)
					break;
				dontAllowTransitions = TRUE;
				//buttonPushed = TRUE;
				buttonPushed = FALSE;
				dropDownWindows[DROPDOWN_LOADREPLAY]->winHide(FALSE);
				TheTransitionHandler->remove("MainMenuDefaultMenu");
				TheTransitionHandler->reverse("MainMenuDefaultMenuBack");
				TheTransitionHandler->setGroup("MainMenuLoadReplayMenu");
			}
			else if( controlID == buttonLoadID )
			{
				if(dontAllowTransitions)
					break;
				dontAllowTransitions = TRUE;
//				SaveLoadLayoutType layoutType = SLLT_LOAD_ONLY;
//        WindowLayout *saveLoadMenuLayout = TheShell->getSaveLoadMenuLayout();
//				DEBUG_ASSERTCRASH( saveLoadMenuLayout, ("Unable to get save load menu layout.") );
//				saveLoadMenuLayout->runInit( &layoutType );
//				saveLoadMenuLayout->hide( FALSE );
//				saveLoadMenuLayout->bringForward();
				buttonPushed = TRUE;
				dropDownWindows[DROPDOWN_LOADREPLAY]->winHide(FALSE);
				TheTransitionHandler->reverse("MainMenuLoadReplayMenuBackTransition");
				TheShell->push("Menus/SaveLoad.wnd");

			}
			else if( controlID == buttonReplayID )
			{
				if(dontAllowTransitions)
					break;
				dontAllowTransitions = TRUE;
				buttonPushed = TRUE;
				dropDownWindows[DROPDOWN_LOADREPLAY]->winHide(FALSE);
				TheTransitionHandler->reverse("MainMenuLoadReplayMenuBackTransition");
				TheShell->push("Menus/ReplayMenu.wnd");
			}
			else if( controlID == skirmishID )
			{
				if(campaignSelected || dontAllowTransitions)
					break;
				buttonPushed = TRUE;
				campaignSelected = TRUE;
				dropDownWindows[DROPDOWN_SINGLE]->winHide(FALSE);
				TheTransitionHandler->remove("MainMenuFactionSkirmish");

				TheTransitionHandler->reverse("MainMenuSinglePlayerMenuBackSkirmish");
#ifdef _CAMPEA_DEMO
				TheCampaignManager->setCampaign( "MD_CAMPEA_DEMO" );
/*
				TheTransitionHandler->setGroup("MainMenuDifficultyMenuUS");
				logoIsShown = FALSE;
				showLogo = FALSE;
				showSide = SHOW_USA;
*/
				prepareCampaignGame(DIFFICULTY_NORMAL);
				break;
#endif
				TheShell->push( "Menus/SkirmishGameOptionsMenu.wnd" );
				TheScriptEngine->signalUIInteract(TheShellHookNames[SHELL_SCRIPT_HOOK_MAIN_MENU_SKIRMISH_SELECTED]);
			}
			// GeneralsX @feature fbraz3 18/09/2026 Enable Steam Custom Mission button
			else if( controlID == buttonCustomMissionID )
			{
				if(campaignSelected || dontAllowTransitions)
					break;
				buttonPushed = TRUE;
				campaignSelected = TRUE;
				if (dropDownWindows[DROPDOWN_SINGLE])
					dropDownWindows[DROPDOWN_SINGLE]->winHide(FALSE);
				TheTransitionHandler->remove("MainMenuFactionSkirmish");

				if (TheTransitionHandler && TheTransitionHandler->hasGroup("MainMenuSinglePlayerMenuBackCustomMission"))
					TheTransitionHandler->reverse("MainMenuSinglePlayerMenuBackCustomMission");
				else if (TheTransitionHandler)
					TheTransitionHandler->reverse("MainMenuSinglePlayerMenuBackSkirmish");

				TheShell->push( "Menus/MapSelectMenu.wnd" );
			}
			else if( controlID == onlineID )
			{
				if(dontAllowTransitions)
					break;

#if defined(SAGE_USE_NGMP) && defined(SAGE_UPDATE_CHECK)
				// GeneralsX @feature fbraz3 07/10/2026 Require latest game version and gate Online button until update check finishes
				if (!NGMP::IsDevelopment()) {
					if (UpdateChecker::hasUpdate()) {
						UnicodeString msg(L"A newer version of GeneralsX is available. You must update before playing online.");
						const char* tag = UpdateChecker::getLatestTag();
						if (tag && tag[0] != '\0') {
							char buf[256];
							snprintf(buf, sizeof(buf), "A newer version of GeneralsX (%s) is available. You must update before playing online.", tag);
							msg = NGMP::UTF8ToUnicode(buf);
						}
						ClearGSMessageBoxes();
						GSMessageBoxOk(UnicodeString(L"Update Required"), msg, []() {
							const char* url = UpdateChecker::getReleasesUrl();
							if (url) {
								NGMP::OpenURL(url);
							}
						});
						break;
					}
					else if (!UpdateChecker::isDone()) {
						s_waitingUpdateCheckBeforeOnline = TRUE;
						ClearGSMessageBoxes();
						GSMessageBoxCancel(TheGameText->fetch("GUI:CheckingForPatches"),
						                   TheGameText->fetch("GUI:CheckingForPatches"),
						                   cancelUpdateCheckBeforeOnline);
						break;
					}
				}
#endif

				dontAllowTransitions = TRUE;
				buttonPushed = TRUE;
				dropDownWindows[DROPDOWN_MULTIPLAYER]->winHide(FALSE);
				TheTransitionHandler->reverse("MainMenuMultiPlayerMenuTransitionToNext");

#if defined(SAGE_USE_NGMP)
				// GeneralsX @feature GeneralsOnline - Silent refresh token login with browser fallback
				NGMP_OnlineServicesManager::getInstance().init();
				if (!NGMP_OnlineServicesManager::getInstance().isLoggedIn()) {
					NGMP_OnlineServicesManager::getInstance().beginLogin();
				}
#elif defined(SAGE_USE_GAMESPY)
				StartPatchCheck();
#endif
//				localAnimateWindowManager->reverseAnimateWindow();
				dropDown = DROPDOWN_NONE;

			}
			else if( controlID == networkID )
			{
				if(dontAllowTransitions)
					break;
				dontAllowTransitions = TRUE;
				buttonPushed = TRUE;
				dropDownWindows[DROPDOWN_MULTIPLAYER]->winHide(FALSE);
				TheTransitionHandler->reverse("MainMenuMultiPlayerMenuTransitionToNext");
				TheShell->push( "Menus/LanLobbyMenu.wnd" );

				TheScriptEngine->signalUIInteract(TheShellHookNames[SHELL_SCRIPT_HOOK_MAIN_MENU_NETWORK_SELECTED]);
			}
			else if( controlID == optionsID )
			{
				if(dontAllowTransitions)
					break;
				dontAllowTransitions = TRUE;
				//buttonPushed = TRUE;
				TheScriptEngine->signalUIInteract(TheShellHookNames[SHELL_SCRIPT_HOOK_MAIN_MENU_OPTIONS_SELECTED]);

				// load the options menu
				WindowLayout *optLayout = TheShell->getOptionsLayout(TRUE);
				DEBUG_ASSERTCRASH(optLayout != nullptr, ("unable to get options menu layout"));
				optLayout->runInit();
				optLayout->hide(FALSE);
				optLayout->bringForward();
			}
			// GeneralsX @feature fbraz3 14/10/2026 Open GeneralsX options menu
			else if ( controlID == generalsxID )
			{
				if (dontAllowTransitions)
					break;
				dontAllowTransitions = TRUE;
				TheShell->push( "Menus/GeneralsXMenu.wnd" );
				dropDownWindows[DROPDOWN_MAIN]->winHide( FALSE );
				TheTransitionHandler->reverse( "MainMenuDefaultMenu" );
			}
			else if( controlID == worldBuilderID )
			{
#if defined RTS_DEBUG
				if(_spawnl(_P_NOWAIT,"WorldBuilderD.exe","WorldBuilderD.exe", nullptr) < 0)
					MessageBoxOk(TheGameText->fetch("GUI:WorldBuilder"), TheGameText->fetch("GUI:WorldBuilderLoadFailed"),nullptr);
#else
				if(_spawnl(_P_NOWAIT,"WorldBuilder.exe","WorldBuilder.exe", nullptr) < 0)
					MessageBoxOk(TheGameText->fetch("GUI:WorldBuilder"), TheGameText->fetch("GUI:WorldBuilderLoadFailed"),nullptr);
#endif
			}
			else if( controlID == getUpdateID )
			{
#ifdef SAGE_UPDATE_CHECK
				// GeneralsX @feature BenderAI 21/04/2026 Open GitHub releases page instead of legacy GameSpy patch download
				SDL_OpenURL("https://github.com/fbraz3/GeneralsX/releases");
#elif defined(SAGE_USE_GAMESPY)
				StartDownloadingPatches();
#endif
			}
#ifdef SAGE_UPDATE_CHECK
			else if( updateNotifyButton != nullptr && control == updateNotifyButton )
			{
				// GeneralsX @feature BenderAI 21/04/2026 Dynamic update button click -> open releases page
				SDL_OpenURL("https://github.com/fbraz3/GeneralsX/releases");
			}
#endif
			else if( controlID == exitID )
			{
				// If we ever want to add a dialog before we exit out of the game, uncomment this line and kill the quitCallback() line below.
//#if defined(RTS_DEBUG)
				if (TheGlobalData->m_windowed)
				{
					quitCallback();
//#else
				}
				else
				{
					QuitMessageBoxYesNo(TheGameText->fetch("GUI:QuitPopupTitle"), TheGameText->fetch("GUI:QuitPopupMessage"),quitCallback,nullptr);
					UAScreens_leaveQuestion(FALSE);	// UA build
				}
//#endif

			}
			else if(controlID == buttonChallengeID)
			{
				if(campaignSelected || dontAllowTransitions)
					break;

				// set up for the difficulty select into challenge menu
				setDifficultyMenuCustomAIVisible(TRUE);
				TheTransitionHandler->setGroup("MainMenuFactionTraining");
				GameWindow *win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionTraining"));
				if(win)
					win->winHide(TRUE);
				TheTransitionHandler->reverse("MainMenuSinglePlayerMenuBackTraining");
				TheTransitionHandler->setGroup("MainMenuDifficultyMenuTraining");
				campaignSelected = TRUE;
				showLogo = FALSE;
				showSide = SHOW_TRAINING;
				launchChallengeMenu = TRUE;
			}


// This button has been removed for the mission disk -June 2003
/*			else if(controlID == buttonTRAININGID)
			{
				if(campaignSelected || dontAllowTransitions)
					break;
				TheCampaignManager->setCampaign( "TRAINING" );
				TheTransitionHandler->setGroup("MainMenuFactionTraining");
				TheTransitionHandler->remove("MainMenuFactionTraining", TRUE);
				GameWindow *win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionTraining"));
				if(win)
					win->winHide(TRUE);
				TheTransitionHandler->reverse("MainMenuSinglePlayerMenuBackTraining");
				TheTransitionHandler->setGroup("MainMenuDifficultyMenuTraining");
				campaignSelected = TRUE;
				showLogo = FALSE;
				showSide = SHOW_TRAINING;

//				setupGameStart(TheCampaignManager->getCurrentMap());
			}
*/			else if(controlID == buttonUSAID)
			{
				if(campaignSelected || dontAllowTransitions)
					break;
				setDifficultyMenuCustomAIVisible(FALSE);
				TheCampaignManager->setCampaign( "USA" );
#ifdef _CAMPEA_DEMO
				TheCampaignManager->setCampaign( "MD_USA_1_DEMO" );
#endif
				TheTransitionHandler->setGroup("MainMenuFactionUS");
				TheTransitionHandler->remove("MainMenuFactionUS", TRUE);
				GameWindow *win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionUS"));
				if(win)
					win->winHide(TRUE);
				TheTransitionHandler->reverse("MainMenuSinglePlayerMenuBackUS");
				TheTransitionHandler->setGroup("MainMenuDifficultyMenuUS");
				campaignSelected = TRUE;
				logoIsShown = FALSE;
				showLogo = FALSE;
				showSide = SHOW_USA;
//				launchChallengeMenu = FALSE;
//				WindowLayout *layout = nullptr;
//				layout = TheWindowManager->winCreateLayout( "Menus/DifficultySelect.wnd" );
//				layout->runInit();
//				layout->hide( FALSE );
//				layout->bringForward();

//				setupGameStart(TheCampaignManager->getCurrentMap());
			}
			else if(controlID == buttonGLAID)
			{
				if(campaignSelected || dontAllowTransitions)
					break;
				setDifficultyMenuCustomAIVisible(FALSE);
				TheCampaignManager->setCampaign( "GLA" );
#ifdef _CAMPEA_DEMO
				TheCampaignManager->setCampaign( "MD_USA_2_DEMO" );
#endif
				TheTransitionHandler->setGroup("MainMenuFactionGLA");
				TheTransitionHandler->remove("MainMenuFactionGLA", TRUE);
				GameWindow *win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionGLA"));
				if(win)
					win->winHide(TRUE);
				TheTransitionHandler->reverse("MainMenuSinglePlayerMenuBackGLA");
				TheTransitionHandler->setGroup("MainMenuDifficultyMenuGLA");
				campaignSelected = TRUE;
				logoIsShown = FALSE;
				showLogo = FALSE;
				showSide = SHOW_GLA;
//				launchChallengeMenu = FALSE;
//				WindowLayout *layout = nullptr;
//				layout = TheWindowManager->winCreateLayout( "Menus/DifficultySelect.wnd" );
//				layout->runInit();
//				layout->hide( FALSE );
//				layout->bringForward();

//				setupGameStart(TheCampaignManager->getCurrentMap());
			}
			else if(controlID == buttonChinaID)
			{
				if(campaignSelected || dontAllowTransitions)
					break;
				setDifficultyMenuCustomAIVisible(FALSE);
				TheCampaignManager->setCampaign( "China" );
#ifdef _CAMPEA_DEMO
				TheCampaignManager->setCampaign( "MD_GLA_3_DEMO" );
#endif
				TheTransitionHandler->setGroup("MainMenuFactionChina");
				TheTransitionHandler->remove("MainMenuFactionChina", TRUE);
				GameWindow *win = TheWindowManager->winGetWindowFromId(parentMainMenu, TheNameKeyGenerator->nameToKey("MainMenu.wnd:WinFactionChina"));
				if(win)
					win->winHide(TRUE);
				TheTransitionHandler->reverse("MainMenuSinglePlayerMenuBackChina");
				TheTransitionHandler->setGroup("MainMenuDifficultyMenuChina");
				campaignSelected = TRUE;
				logoIsShown = FALSE;
				showLogo = FALSE;
				showSide = SHOW_CHINA;
//				launchChallengeMenu = FALSE;
//				WindowLayout *layout = nullptr;
//				layout = TheWindowManager->winCreateLayout( "Menus/DifficultySelect.wnd" );
//				layout->runInit();
//				layout->hide( FALSE );
//				layout->bringForward();

//				setupGameStart(TheCampaignManager->getCurrentMap());
			}
			else if(controlID == buttonEasyID)
			{
				if(dontAllowTransitions)
					break;

				if (TheChallengeGenerals)
					TheChallengeGenerals->setAIStrategyType(GeneralsX::AI::AIStrategyType::Retail);
				prepareCampaignGame(DIFFICULTY_EASY);
			}
			else if(controlID == buttonMediumID)
			{
				if(dontAllowTransitions)
					break;

				if (TheChallengeGenerals)
					TheChallengeGenerals->setAIStrategyType(GeneralsX::AI::AIStrategyType::Retail);
				prepareCampaignGame(DIFFICULTY_NORMAL);
			}
			else if(controlID == buttonHardID)
			{
				if(dontAllowTransitions)
					break;

				if (TheChallengeGenerals)
					TheChallengeGenerals->setAIStrategyType(GeneralsX::AI::AIStrategyType::Retail);
				prepareCampaignGame(DIFFICULTY_HARD);
			}
			else if(const ChallengeAIButton *aiBtn = findChallengeAIButtonByID(controlID))
			{
				if(dontAllowTransitions)
					break;

				if (TheChallengeGenerals)
					TheChallengeGenerals->setAIStrategyType(aiBtn->type);
				prepareCampaignGame(DIFFICULTY_HARD);
			}
			else if(controlID == buttonDiffBackID)
			{
				if(dontAllowTransitions)
					break;
				dontAllowTransitions = TRUE;
				TheCampaignManager->setCampaign( AsciiString::TheEmptyString );
				diffReverseSide();
				campaignSelected = FALSE;
			}


			break;

		}

		//---------------------------------------------------------------------------------------------
		default:
			return MSG_IGNORED;

	}

	return MSG_HANDLED;

}

void diffReverseSide()
{
	switch (showSide) {
	case SHOW_TRAINING:
		TheTransitionHandler->reverse("MainMenuDifficultyMenuTrainingBack");
		TheTransitionHandler->setGroup("MainMenuSinglePlayerTrainingMenuFromDiff");
		break;
	case SHOW_USA:
		TheTransitionHandler->reverse("MainMenuDifficultyMenuUSBack");
		TheTransitionHandler->setGroup("MainMenuSinglePlayerUSAMenuFromDiff");
		break;
	case SHOW_GLA:
		TheTransitionHandler->reverse("MainMenuDifficultyMenuGLABack");
		TheTransitionHandler->setGroup("MainMenuSinglePlayerGLAMenuFromDiff");
		break;
	case SHOW_CHINA:
		TheTransitionHandler->reverse("MainMenuDifficultyMenuChinaBack");
		TheTransitionHandler->setGroup("MainMenuSinglePlayerChinaMenuFromDiff");

		break;
	}
}
