// UA build: the game tests itself. With UA_SELFTEST=<file> it starts without showing a window, plays our map with bots
// and carries out the lines of the file: look at places, switch night and rain, press things, save pictures, quit.
// Used by tools/gfx/selftest.sh on the developer's Mac before a new build goes out. Without the variable nothing here runs.

#include "Precompiled/PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/ActionManager.h"
#include "WWLib/UAUsed.h"
#include "Common/OptionPreferences.h"
#include "Common/FramePacer.h"
#include "Common/GameEngine.h"
#include "Common/NameKeyGenerator.h"
#include "Common/GameState.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "GameClient/UASettings.h"
#include "GameClient/Gadget.h"
#include "GameClient/UAAnnounce.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/UAFeed.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Shell.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/UACamera.h"
#include "GameClient/UAArmory.h"
#include "GameClient/UAGuide.h"
#include "GameClient/UASkin.h"
#include "GameClient/UAHud.h"
#include "GameClient/UASignal.h"
#include "GameClient/UASelfTest.h"
#include "W3DDevice/GameClient/W3DPostProcess.h"
#include "GameClient/UAMusic.h"
#include "GameClient/UAWeather.h"
#include "GameClient/UAMoment.h"
#include "GameClient/UAMenu.h"
#include "GameClient/View.h"
#include "Common/PlayerTemplate.h"
#include "Common/ThingTemplate.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameLogic/UATraffic.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/UACoalition.h"
#include "GameLogic/UAMud.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Object.h"
#include "Common/ThingFactory.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/UAOtaman.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Weapon.h"
#include "Common/SpecialPower.h"
#include "Common/Upgrade.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/UACage.h"
#include "GameLogic/UAJammer.h"
#include "GameLogic/UASalvo.h"
#include "GameLogic/UAShop.h"
#include "GameLogic/UAGun.h"
#include "GameLogic/UAStrong.h"
#include "GameLogic/UASuperReset.h"
#include "GameClient/TerrainVisual.h"
#include "W3DDevice/GameClient/W3DShroud.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#ifdef __APPLE__
#include <mach/mach.h>
#endif

extern void reallyDoStart();
Bool UASelfTest_hudHidden = FALSE;
Int UASelfTest_sameStates = 0;
extern SDL_Window *TheSDL3Window;

namespace
{
	std::vector<std::string> s_lines;
	size_t s_next = 0;
	Int s_wait = 0, s_drawn = 0;
	UnsignedInt s_until = 0, s_speedFrame = 0;
	UnsignedInt s_rare = 0;		// "rare": while "until" waits, only one frame of so many is drawn (a computer without a graphics card draws two in a second)
	Uint64 s_speedFrom = 0;
	Bool s_read = FALSE, s_starting = FALSE;
	std::string s_window;
	Int s_patience = 0, s_shots = 0, s_clip = 0;
	Real s_glide[6] = {};				// "glide": x y zoom of the camera, and their step for each picture of a clip
	Real s_follow = 0.0f;
	Bool s_join = FALSE, s_outOfStep = FALSE;
	struct Birth { const ThingTemplate *what; Player *owner; Real x, y; };
	std::vector<Birth> s_born;	// "spawn" and "foe", for the next frame of the match
	Int s_people = 0;
	UnsignedInt s_stateAt = 0;

	// the match that is being set up: over the network or against bots only
	GameInfo *lobby()
	{
		return TheLAN && TheLAN->GetMyGame() ? (GameInfo *)TheLAN->GetMyGame() : (GameInfo *)TheSkirmishGameInfo;
	}

	void lobbyChanged()
	{
		if (!TheLAN || !TheLAN->GetMyGame())
			return;
		TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
		lanUpdateSlotList();
	}

	Int objects()
	{
		Int n = 0;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			++n;
		return n;
	}

	// "heat": where the ground units of a match spend their time, squares of 100 units, one look every two seconds
	enum { HEAT_SIDE = 46, HEAT_KINDS = 3 };
	Int s_heat[HEAT_KINDS][HEAT_SIDE][HEAT_SIDE];		// armies of the players, waves, armies in a fight
	Bool s_heatOn = FALSE;
	UnsignedInt s_heatAt = 0, s_heatLooks = 0;

	void watchHeat()
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (!s_heatOn || !TheGameLogic->isInGame() || frame / 60 == s_heatAt)
			return;
		s_heatAt = frame / 60;
		++s_heatLooks;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if ((!o->isKindOf(KINDOF_INFANTRY) && !o->isKindOf(KINDOF_VEHICLE)) || o->isKindOf(KINDOF_AIRCRAFT) || o->isEffectivelyDead() || o->isContained())
				continue;
			const Player *p = o->getControllingPlayer();
			const Int x = (Int)(o->getPosition()->x / 100.0f), y = (Int)(o->getPosition()->y / 100.0f);
			if (!p || p == ThePlayerList->getNeutralPlayer() || UAHud_sideOfObject(o) == 0 || x < 0 || y < 0 || x >= HEAT_SIDE || y >= HEAT_SIDE)
				continue;
			const Bool army = p->getPlayerTemplate() && p->getPlayerTemplate()->isPlayableSide();
			++s_heat[army ? 0 : 1][y][x];
			const AIUpdateInterface *ai = o->getAIUpdateInterface();
			if (army && ai && ai->getCurrentVictim())
				++s_heat[2][y][x];
		}
	}

	void printHeat()
	{
		static const char *const kinds[HEAT_KINDS] = { "army", "waves", "fight" };
		fprintf(stderr, "[SELFTEST] HEAT %u looks until frame %u\n", s_heatLooks, TheGameLogic->getFrame());
		for (Int k = 0; k < HEAT_KINDS; ++k)
			for (Int y = 0; y < HEAT_SIDE; ++y)
			{
				std::string row;
				for (Int x = 0; x < HEAT_SIDE; ++x)
					row += " " + std::to_string(s_heat[k][y][x]);
				fprintf(stderr, "[SELFTEST] HEAT %s %d:%s\n", kinds[k], y, row.c_str());
			}
	}

	// a match over the network: both copies print the same lines as long as they play the same match
	void watchNetwork()
	{
		if (!TheNetwork || !TheGameLogic->isInGame())
			return;
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (frame % 600 == 0 && frame != s_stateAt)
		{
			s_stateAt = frame;
			fprintf(stderr, "[SELFTEST] NET frame %u: %d things, random %08X, states compared and equal %d\n", frame, objects(),
				GetGameLogicRandomSeedCRC(), UASelfTest_sameStates);
		}
		if (TheNetwork->sawCRCMismatch() && !s_outOfStep)
		{
			s_outOfStep = TRUE;
			fprintf(stderr, "[SELFTEST] NET OUT OF STEP at frame %u\n", frame);
		}
	}

	// "pan": one line for each drawn frame, printed as a summary
	struct PanFrame { Real ms, way, ground, zoom; };
	std::vector<PanFrame> s_pan;
	Coord3D s_panFrom = { 0.0f, 0.0f, 0.0f };
	Int s_panKey = 0, s_panHold = 0, s_panLeft = 0;

	void panKey( Bool down )
	{
		GameMessage *m = TheMessageStream->appendMessage(down ? GameMessage::MSG_RAW_KEY_DOWN : GameMessage::MSG_RAW_KEY_UP);
		m->appendIntegerArgument(s_panKey);
		m->appendIntegerArgument(down ? KEY_STATE_DOWN : KEY_STATE_UP);
	}

	void panStep()
	{
		const Coord3D at = TheTacticalView->getPosition();
		const Real dx = at.x - s_panFrom.x, dy = at.y - s_panFrom.y;
		s_pan.push_back({ TheFramePacer->getUpdateTime() * 1000.0f, sqrtf(dx * dx + dy * dy), at.z, TheTacticalView->getZoom() });
		s_panFrom = at;
		if (--s_panLeft == s_panHold && s_panKey)
			panKey(FALSE);
		if (s_panLeft > 0)
			return;
		// Uneven: how much the way changes from one frame to the next, in % of the whole way. A soft start and stop alone
		// give a few %; 0 is a perfectly even slide.
		Real way = 0.0f, change = 0.0f, worst = 0.0f, ms = 0.0f, msWorst = 0.0f, zoomWorst = 0.0f, groundWorst = 0.0f;
		for (size_t i = 0; i < s_pan.size(); ++i)
		{
			way += s_pan[i].way;
			ms += s_pan[i].ms;
			msWorst = max(msWorst, s_pan[i].ms);
			if (!i)
				continue;
			const Real d = fabsf(s_pan[i].way - s_pan[i - 1].way);
			change += d;
			worst = max(worst, d);
			zoomWorst = max(zoomWorst, (Real)fabsf(s_pan[i].zoom - s_pan[i - 1].zoom));
			groundWorst = max(groundWorst, (Real)fabsf(s_pan[i].ground - s_pan[i - 1].ground));
		}
		fprintf(stderr, "[SELFTEST] PAN smooth %d: %d frames, way %.0f, uneven %.1f%%, worst change of a step %.2f, ms %.2f worst %.2f, "
			"worst step of ground %.3f, of zoom %.5f\n", UACamera::s_on ? 1 : 0, (Int)s_pan.size(), way, way > 0.0f ? 100.0f * change / way : 0.0f,
			worst, ms / s_pan.size(), msWorst, groundWorst, zoomWorst);
		s_pan.clear();
	}

	void mouse( Real x, Real y, Uint32 type, Uint8 button = SDL_BUTTON_LEFT, Uint8 clicks = 1 )
	{
		int w = 0, h = 0;
		SDL_GetWindowSize(TheSDL3Window, &w, &h);
		SDL_Event e;
		SDL_zero(e);
		e.type = type;
		if (type == SDL_EVENT_MOUSE_MOTION)
		{
			e.motion.windowID = SDL_GetWindowID(TheSDL3Window);
			e.motion.x = x * w;
			e.motion.y = y * h;
		}
		else
		{
			e.button.windowID = SDL_GetWindowID(TheSDL3Window);
			e.button.button = button;
			e.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
			e.button.clicks = clicks;
			e.button.x = x * w;
			e.button.y = y * h;
		}
		SDL_PushEvent(&e);
	}
}

Bool UASelfTest_on()
{
	static const char *s_file = getenv("UA_SELFTEST");
	return s_file && *s_file;
}

// Models look up their guns and seats only inside the update of the match. A thing made outside of it, by the drawn frame,
// shows its muzzle flash all the time and has its gunner in the wrong place.
void UASelfTest_logic()
{
	// UA_HEAT=<frames>: the count of "heat" in a match without a picture (-headless), printed every so many frames
	static const Int s_heatEvery = getenv("UA_HEAT") ? atoi(getenv("UA_HEAT")) : 0;
	if (s_heatEvery > 0 && TheGameLogic->isInGame())
	{
		s_heatOn = TRUE;
		watchHeat();
		if (TheGameLogic->getFrame() > 0 && TheGameLogic->getFrame() % s_heatEvery == 0)
			printHeat();
	}
	for (const Birth &b : s_born)
	{
		Coord3D at;
		at.set(b.x, b.y, TheTerrainLogic->getGroundHeight(b.x, b.y));
		if (Object *o = TheThingFactory->newObject(b.what, b.owner->getDefaultTeam()))
		{
			// on a bridge, not in the river below it
			at.z += 100.0f;
			const PathfindLayerEnum layer = TheTerrainLogic->getHighestLayerForDestination(&at);
			at.z = TheTerrainLogic->getLayerHeight(b.x, b.y, layer);
			o->setLayer(layer);
			o->setPosition(&at);
		}
	}
	s_born.clear();
}

void UASelfTest_update()
{
	if (!UASelfTest_on() || !TheGameLogic || !TheShell || !TheFramePacer)
		return;
	if (!s_read)
	{
		s_read = TRUE;
		std::ifstream in(getenv("UA_SELFTEST"));
		for (std::string line; std::getline(in, line);)
			if (!line.empty() && line[0] != '#')
				s_lines.push_back(line);
		fprintf(stderr, "[SELFTEST] %d lines\n", (Int)s_lines.size());
	}
	++s_drawn;
	if (s_rare)
		TheGameClient->setDrawingEnabled(s_until <= TheGameLogic->getFrame() + 1 || TheGameLogic->getFrame() % s_rare == 0);
	watchNetwork();
	watchHeat();
	if (s_panLeft > 0)
	{
		panStep();
		return;
	}
	if (s_follow && s_drawn % 3 == 0)
	{
		// the camera glides after the bots
		static Coord3D s_at = { 0.0f, 0.0f, 0.0f };
		Coord3D to;
		if (UAOtaman::camera(&to))
		{
			if (s_at.x == 0.0f)
				s_at = to;
			s_at.x += (to.x - s_at.x) * 0.06f;
			s_at.y += (to.y - s_at.y) * 0.06f;
			TheTacticalView->lookAt(&s_at);
			TheTacticalView->setZoom(s_follow);
		}
	}
	if (s_clip > 0)
	{
		if (s_glide[2] > 0.0f)
		{
			for (Int i = 0; i < 3; ++i)
				s_glide[i] += s_glide[i + 3];
			Coord3D at;
			at.set(s_glide[0], s_glide[1], 0.0f);
			TheTacticalView->lookAt(&at);
			TheTacticalView->setZoom(s_glide[2]);
		}
		UASelfTest_shot = -(++s_shots);
		if (--s_clip == 0)
		{
			W3DShroud::s_uaFogStep = 0.0f;
			TheFramePacer->enableLogicTimeScale(TRUE);
			s_wait = 3;
		}
		return;
	}
	if (s_wait > 0)
	{
		--s_wait;
		return;
	}
	if (s_starting)
	{
		// the match has really begun
		if (!TheGameLogic->isInGame() || TheGameLogic->isInShellGame() || TheGameLogic->getFrame() < 20 || TheGameLogic->getFrame() > 600)
			return;
		s_starting = FALSE;
	}
	if (s_join || s_people > 0)
	{
		// a match of the other copy in the list; enough people who pressed "ready"
		Bool there = FALSE;
		if (s_join && TheLAN)
		{
			if (LANGameInfo *game = TheLAN->LookupGameByListOffset(0))
			{
				TheLAN->RequestGameJoin(game);
				there = TRUE;
			}
		}
		else if (s_people > 0 && TheLAN && TheLAN->GetMyGame())
		{
			Int ready = 0;
			for (Int i = 0; i < MAX_SLOTS; ++i)
				if (const GameSlot *g = TheLAN->GetMyGame()->getConstSlot(i))
					ready += g->isHuman() && (i == 0 || g->isAccepted()) ? 1 : 0;
			there = ready >= s_people;
		}
		if (!there)
		{
			if (++s_patience < 6000)
				return;
			fprintf(stderr, "[SELFTEST] nobody came\n");
			s_next = s_lines.size();
		}
		s_join = FALSE;
		s_people = 0;
		s_patience = 0;
		s_wait = 30;
		return;
	}
	if (!s_window.empty())
	{
		if (!TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey(AsciiString(s_window.c_str()))))
		{
			if (++s_patience < 3000)
				return;
			fprintf(stderr, "[SELFTEST] no window %s\n", s_window.c_str());
			s_next = s_lines.size();
		}
		s_window.clear();
		s_patience = 0;
		s_wait = 30;
		return;
	}
	if (s_until > 0 && TheGameLogic->getFrame() < s_until && !UAMoment_holds())	// a match that is over does not go on to that frame
		return;
	s_until = 0;
	if (s_next >= s_lines.size())
	{
		if (!TheGameEngine->getQuitting())
			fprintf(stderr, "[SELFTEST] done\n");
		TheGameEngine->setQuitting(TRUE);
		return;
	}

	std::istringstream line(s_lines[s_next++]);
	std::string what;
	line >> what;
	fprintf(stderr, "[SELFTEST] frame %u: %s\n", TheGameLogic->getFrame(), s_lines[s_next - 1].c_str());
	Real x = 0.0f, y = 0.0f, z = 0.0f;
	if (what == "wait")					// drawn frames
		line >> s_wait;
	else if (what == "window")			// wait until this window is there
		line >> s_window;
	else if (what == "until")			// frame of the game
		line >> s_until;
	else if (what == "rare")			// n: during "until" draw only every n-th frame, 0 = all
	{
		line >> s_rare;
		TheGameClient->setDrawingEnabled(TRUE);
	}
	else if (what == "menu")
	{
		std::string name;
		line >> name;
		TheShell->push(AsciiString(name.c_str()));
	}
	else if (what == "start")
	{
		reallyDoStart();
		s_starting = TRUE;
	}
	else if (what == "host")			// from the lobby of the network game: our own match
	{
		if (TheLAN)
			TheLAN->RequestGameCreate(L"", FALSE);
	}
	else if (what == "join")			// the first match in the list
		s_join = TRUE;
	else if (what == "people")			// how many people must be there and ready
		line >> s_people;
	else if (what == "begun")			// go on when the match runs, after "press" on the start button
		s_starting = TRUE;
	else if (what == "order" || what == "go")	// beginning of a name or *, x y: all of his go there and fight ("go": a plain move), sent like a click, so it works over the network
	{
		std::string name;
		line >> name >> x >> y;
		if (name == "*")
			name.clear();
		GameMessage *group = nullptr;
		Int n = 0;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getControllingPlayer() == ThePlayerList->getLocalPlayer() && !o->isEffectivelyDead() && strncmp(o->getTemplate()->getName().str(), name.c_str(), name.size()) == 0
				&& o->getAIUpdateInterface() && !o->isKindOf(KINDOF_STRUCTURE))
			{
				if (!group)
				{
					group = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
					group->appendBooleanArgument(TRUE);
				}
				group->appendObjectIDArgument(o->getID());
				++n;
			}
		if (group)
		{
			Coord3D at;
			at.set(x, y, TheTerrainLogic->getGroundHeight(x, y));
			TheMessageStream->appendMessage(what == "go" ? GameMessage::MSG_DO_MOVETO : GameMessage::MSG_DO_ATTACKMOVETO)->appendLocationArgument(at);
		}
		fprintf(stderr, "[SELFTEST] ORDER to %d of %s\n", n, name.empty() ? "all" : name.c_str());
	}
	else if (what == "save")			// the match goes into a file in the folder of the self-test
	{
		const Int before = objects();
		const UnsignedInt frame = TheGameLogic->getFrame();
		const SaveResult r = TheGameState->saveGame("ua_selftest.sav", L"self-test", SAVE_FILE_TYPE_NORMAL);
		fprintf(stderr, "[SELFTEST] SAVE code %d, frame %u, %d things\n", (Int)r.saveCode, frame, before);
	}
	else if (what == "load")			// and comes back
	{
		AvailableGameInfo info;
		info.filename = "ua_selftest.sav";
		info.next = info.prev = nullptr;
		SaveCode code = SC_INVALID;
		try
		{
			TheGameState->getSaveGameInfoFromFile(info.filename, &info.saveGameInfo);
			code = TheGameState->loadGame(info);
		}
		catch (...)
		{
			fprintf(stderr, "[SELFTEST] LOAD could not read the file\n");
		}
		fprintf(stderr, "[SELFTEST] LOAD code %d, frame %u, %d things\n", (Int)code, TheGameLogic->getFrame(), objects());
	}
	else if (what == "fast")			// speed of the game, 30 = normal
	{
		Int fps = 30;
		line >> fps;
		TheFramePacer->setFramesPerSecondLimit(fps > 60 ? 1000 : 60);
		TheFramePacer->setLogicTimeScaleFps(fps);
		TheFramePacer->enableLogicTimeScale(TRUE);
	}
	else if (what == "cap")				// most frames a second, the speed of the game stays. Measure frame time with "cap 1000"
	{
		Int fps = 60;
		line >> fps;
		TheFramePacer->setFramesPerSecondLimit(fps);
		TheFramePacer->setLogicTimeScaleFps(30);
		TheFramePacer->enableLogicTimeScale(TRUE);
	}
	else if (what == "reveal")
		ThePartitionManager->revealMapForPlayerPermanently(ThePlayerList->getLocalPlayer()->getPlayerIndex());
	else if (what == "hud")			// 0: no panels and labels
	{
		line >> x;
		UASelfTest_hudHidden = x == 0.0f;
	}
	else if (what == "look")			// world x y, zoom
	{
		line >> x >> y >> z;
		Coord3D at;
		at.set(x, y, 0.0f);
		TheTacticalView->lookAt(&at);
		if (z > 0.0f)
			TheTacticalView->setZoom(z);
	}
	else if (what == "camera")			// angle pitch in degrees, field of view in degrees (0 = as it is): for pictures
	{
		line >> x >> y >> z;
		TheTacticalView->setAngle(x * PI / 180.0f);
		TheTacticalView->setPitch(y * PI / 180.0f);
		if (z > 0.0f)
			TheTacticalView->setFieldOfView(z * PI / 180.0f);
	}
	else if (what == "night" || what == "rain")
	{
		line >> x;
		UAWeather_force(what == "night", x);
	}
	else if (what == "music")			// 0 calm, 1 tension, 2 battle, -1 as in the game, 9 = the arkan of a long streak
	{
		line >> x;
		if (x > 8.0f)
			UAMusic_streak();
		else
			UAMusic_force((Int)x);
	}
	else if (what == "hour")			// place of the sun or the moon, 0..1
	{
		line >> x;
		UAWeather_forceHour(x);
	}
	else if (what == "freeze")			// 0/1: the match stands still
	{
		line >> x;
		TheGameLogic->setGamePaused(x > 0.0f, FALSE, FALSE);
	}
	else if (what == "show")			// scene | depth | shade | water | all: what the next pictures show; the first three are for tools/gfx/replay.py
	{
		std::string name;
		line >> name;
		if (TheW3DPostProcess)
			TheW3DPostProcess->show(name == "scene" ? 1 : name == "depth" ? 2 : name == "shade" ? 3 : name == "water" ? 4 : 0);
	}
	else if (what == "mood")			// fog, cloudy, gold, dusk or flash, 0..1; below 0 = as in the game
	{
		std::string name;
		line >> name >> x;
		UAWeather_forceMood(name.c_str(), x);
	}
	else if (what == "effect")			// name as in Options.ini, 0 or 1: a part of our picture off or on
	{
		std::string name;
		line >> name >> x;
		for (Int i = 0; i < UALOOK_COUNT; ++i)
			if (name == UALook_name(i))
				UALook_set(i, x > 0.0f);
	}
	else if (what == "deep")			// 0..1: deeper, cooler shadows (UAShadowDepth in Options.ini)
	{
		line >> x;
		UALook_setDeep(x);
	}
	else if (what == "hull")			// 0..1: vehicles and soldiers keep the colour of their paint (UAHullColour in Options.ini)
	{
		line >> x;
		UALook_setHull(x);
	}
	else if (what == "grass")			// percent of the tufts, only for this run
	{
		line >> x;
		OptionPreferences pref;
		UASettings_setGrassAmount(pref, (Int)x);
	}
	else if (what == "bots")			// army of all bots, before start
	{
		std::string name;
		line >> name;
		for (Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i)
			if (ThePlayerTemplateStore->getNthPlayerTemplate(i)->getName() == name.c_str())
				for (Int k = 0; k < MAX_SLOTS; ++k)
					if (lobby()->getSlot(k) && lobby()->getSlot(k)->isAI())
						lobby()->getSlot(k)->setPlayerTemplate(i);
		lobbyChanged();
	}
	else if (what == "spawn" || what == "foe" || what == "give")	// name x y: for the player at this computer / for his enemy / "give 0 name x y": for that slot, the same one on every computer of a network match (put an "until" before it)
	{
		std::string name;
		Int slot = 0;
		if (what == "give")
			line >> slot;
		line >> name >> x >> y;
		const ThingTemplate *t = TheThingFactory->findTemplate(AsciiString(name.c_str()));
		Player *owner = ThePlayerList->getLocalPlayer();
		for (Int i = 0; what == "foe" && i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player *p = ThePlayerList->getNthPlayer(i);
			if (p->getPlayerTemplate() && p->getPlayerTemplate()->isPlayableSide() && ThePlayerList->getLocalPlayer()->getRelationship(p->getDefaultTeam()) == ENEMIES)
				owner = p;
		}
		if (what == "give")
		{
			AsciiString seat;
			seat.format("player%d", slot);
			owner = ThePlayerList->findPlayerWithNameKey(TheNameKeyGenerator->nameToKey(seat));
		}
		if (t && owner)
			s_born.push_back({ t, owner, x, y });
	}
	else if (what == "legal")			// name x0 y0 x1 y1 step [degrees]: for every place of this field the answer of the rules, a row = one y. . free, digits = LegalBuildCode, letters below = UATrafficWhy
	{
		std::string name;
		Real x1, y1, step = 20.0f, turn = 0.0f;
		line >> name >> x >> y >> x1 >> y1 >> step >> turn;
		const ThingTemplate *t = TheThingFactory->findTemplate(AsciiString(name.c_str()));
		Int count[16] = {}, soft = 0, all = 0;
		for (Real v = y1; t && v >= y; v -= step)
		{
			std::string row;
			for (Real u = x; u <= x1; u += step)
			{
				Coord3D at;
				at.set(u, v, TheTerrainLogic->getGroundHeight(u, v));
				UATraffic_note().why = UATRAFFIC_FREE;
				const Int code = (Int)TheBuildAssistant->isLocationLegalToBuild(&at, t, turn * PI / 180.0f, BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP, nullptr, ThePlayerList->getLocalPlayer());
				const Int why = (Int)UATraffic_note().why;
				++count[code & 15];
				++all;
				soft += code == LBC_OK && why != 0;
				row += code == LBC_OK ? (why ? (char)('a' + why) : '.') : code == LBC_NO_CLEAR_PATH ? (char)('A' + why) : (char)('0' + code);
			}
			fprintf(stderr, "[LEGAL] %5.0f %s\n", v, row.c_str());
		}
		fprintf(stderr, "[LEGAL] %s: %d places, free %d (of them with a warning %d), ground %d, slope %d, things %d, way %d, unseen %d, supplies %d\n", name.c_str(), all, count[0], soft, count[1], count[2], count[3], count[4], count[5], count[6]);
		TheTerrainVisual->removeAllBibs();
	}
	else if (what == "plan")			// worker, building: as if its button was pressed; then "mouse" and "drag"
	{
		std::string who, name;
		line >> who >> name;
		const ThingTemplate *t = TheThingFactory->findTemplate(AsciiString(name.c_str()));
		for (Object *o = TheGameLogic->getFirstObject(); o && t; o = o->getNextObject())
			if (o->getTemplate()->getName() == who.c_str() && o->getControllingPlayer() == ThePlayerList->getLocalPlayer() && o->getDrawable())
			{
				TheInGameUI->placeBuildAvailable(t, o->getDrawable());
				break;
			}
		fprintf(stderr, "[SELFTEST] plan %s %s: %d\n", who.c_str(), name.c_str(), (Int)(TheInGameUI->getPendingPlaceType() != nullptr));
	}
	else if (what == "place")			// name x y [degrees]: may this building stand here? If so, it stands
	{
		std::string name;
		Real turn = 0.0f;
		line >> name >> x >> y >> turn;
		const ThingTemplate *t = TheThingFactory->findTemplate(AsciiString(name.c_str()));
		Player *me = ThePlayerList->getLocalPlayer();
		Coord3D at;
		at.set(x, y, TheTerrainLogic->getGroundHeight(x, y));
		const UnsignedInt before = timeGetTime();
		const LegalBuildCode code = t ? TheBuildAssistant->isLocationLegalToBuild(&at, t, turn * PI / 180.0f,
			BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP, nullptr, me) : LBC_GENERIC_FAILURE;
		fprintf(stderr, "[SELFTEST] PLACE %s %.0f %.0f: %s (code %d, %u ms)\n", name.c_str(), x, y, code == LBC_OK ? "yes" : "NO", (Int)code, timeGetTime() - before);
		if (code == LBC_OK)
		{
			Object *o = TheThingFactory->newObject(t, me->getDefaultTeam());
			o->setPosition(&at);
			o->setOrientation(turn * PI / 180.0f);
			TheAI->pathfinder()->addObjectToPathfindMap(o);
			// as after a worker: without this a supply building is unknown to the pickups and nobody unloads there
			for (BehaviorModule **m = o->getBehaviorModules(); *m; ++m)
				if (CreateModuleInterface *create = (*m)->getCreate())
					create->onBuildComplete();
		}
		TheTerrainVisual->removeAllBibs();
	}
	else if (what == "garrison")		// name x y: every soldier of this kind within 150 goes into the house nearest to the point
	{
		std::string name;
		line >> name >> x >> y;
		Object *house = nullptr;
		Real best = 1e12f;
		std::vector<Object *> men;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			const Real d = sqr(o->getPosition()->x - x) + sqr(o->getPosition()->y - y);
			if (name == o->getTemplate()->getName().str() && d < sqr(150.0f) && !o->isContained())
				men.push_back(o);
			else if (d < best && o->isKindOf(KINDOF_STRUCTURE) && o->getContain() && o->getContain()->isGarrisonable() && o->getContain()->getContainCount() == 0)
			{
				best = d;
				house = o;
			}
		}
		Int in = 0;
		for (Object *man : men)
			if (house && house->getContain()->isValidContainerFor(man, TRUE))
			{
				house->getContain()->addToContain(man);
				++in;
			}
		fprintf(stderr, "[SELFTEST] GARRISON %d of %d %s into %s at %.0f %.0f\n", in, (Int)men.size(), name.c_str(), house ? house->getTemplate()->getName().str() : "nothing",
			house ? house->getPosition()->x : 0.0f, house ? house->getPosition()->y : 0.0f);
	}
	else if (what == "supers")			// name: every bot gets this building behind its command center, ready to fire
	{
		std::string name;
		line >> name;
		const ThingTemplate *t = TheThingFactory->findTemplate(AsciiString(name.c_str()));
		for (Int i = 0; t && i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player *p = ThePlayerList->getNthPlayer(i);
			const Object *home = p->getPlayerType() == PLAYER_COMPUTER && p->getPlayerTemplate() && p->getPlayerTemplate()->isPlayableSide() ? UAOtaman::home(p) : nullptr;
			if (!home)
				continue;
			Object *o = TheThingFactory->newObject(t, p->getDefaultTeam());
			Coord3D at = *home->getPosition();
			at.y += 150.0f;
			o->setPosition(&at);
			for (BehaviorModule **m = o->getBehaviorModules(); *m; ++m)
				if (SpecialPowerModuleInterface *sp = (*m)->getSpecialPower())
				{
					sp->setReadyFrame(TheGameLogic->getFrame() + 30);
					fprintf(stderr, "[SELFTEST] SUPER %s for player %d: %s\n", name.c_str(), i, sp->getPowerName().str());
				}
		}
	}
	else if (what == "salvo")			// how many gate towers of each side fire six rockets
		fprintf(stderr, "[SELFTEST] SALVO West %d, East %d\n", UASalvo_towers(1), UASalvo_towers(2));
	else if (what == "shop")			// open 0/1/2 (2 = the lower half too) | info | dump | buy upgrade | mines building (* = any of the side) | repair x y | smoke x y; orders are sent like clicks, so they work over the network
	{
		std::string job, name;
		line >> job;
		Player *me = ThePlayerList->getLocalPlayer();
		Int good = -1;
		ObjectID target = INVALID_ID;
		Coord3D at;
		at.zero();
		if (job == "open")
		{
			line >> name;
			UAHud_shopShow(name != "0", name == "2");
		}
		else if (job == "dump")
			UAShop_dump();
		else if (job == "buy")
		{
			line >> name;
			good = UAShop_find(me, name.c_str());
			fprintf(stderr, "[SELFTEST] SHOP %s: good %d, state %d\n", name.c_str(), good, (Int)UAShop_state(me, good));
		}
		else if (job == "mines")
		{
			line >> name;
			for (Object *o = TheGameLogic->getFirstObject(); o && good < 0; o = o->getNextObject())
				if ((name == "*" || strncmp(o->getTemplate()->getName().str(), name.c_str(), name.size()) == 0) && UAShop_canMine(me, o))
				{
					good = UASHOP_MINES;
					target = o->getID();
				}
		}
		else if (job == "repair" || job == "smoke")
		{
			line >> at.x >> at.y;
			good = job == "smoke" ? UASHOP_SMOKE : UASHOP_REPAIR;
		}
		else if (job == "strong")			// evacuate = 0, iron, swarm, net, hush = 4
		{
			Int which = 0;
			line >> which >> at.x >> at.y;
			good = UASTRONG_FIRST + which;
		}
		else if (job == "gun")			// 0 = long, 1 = high explosive
		{
			Int which = 0;
			line >> which;
			good = UAGUN_FIRST + which;
		}
		else if (job == "rival")			// the same goods, used at once and for nothing by the first enemy (this computer only)
		{
			Int which = 0;
			line >> which >> at.x >> at.y;
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			{
				Player *p = ThePlayerList->getNthPlayer(i);
				if (UAHud_side(p) == 0 || UAHud_side(p) == UAHud_side(me))
					continue;
				fprintf(stderr, "[SELFTEST] rival %d: %d\n", i, (Int)UAStrong_use(p, UASTRONG_FIRST + which, at));
				break;
			}
		}
		else if (job == "info")			// what every player has and can buy
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			{
				const Player *p = ThePlayerList->getNthPlayer(i);
				Int goods[UASHOP_OWN];
				for (Int k = UAHud_side(p) ? UAShop_goods(p, goods) - 1 : -1; k >= 0; --k)
					fprintf(stderr, "[SELFTEST] SHOP player %d %s: %s %d $, state %d\n", i, p->getPlayerTemplate()->getSide().str(),
						UAShop_button(goods[k])->getUpgradeTemplate()->getUpgradeName().str(), UAShop_price(p, goods[k]), (Int)UAShop_state(p, goods[k]));
			}
		if (good >= 0)
		{
			GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_UA_SHOP);
			msg->appendIntegerArgument(good);
			msg->appendObjectIDArgument(target);
			msg->appendLocationArgument(at);
		}
	}
	else if (what == "cages")			// how many of his machines have one
	{
		Int have = 0, fit = 0;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getControllingPlayer() == ThePlayerList->getLocalPlayer())
			{
				have += o->uaHasCage() ? 1 : 0;
				fit += UACage_fits(o) ? 1 : 0;
			}
		fprintf(stderr, "[SELFTEST] CAGES %d, without one %d\n", have, fit);
	}
	else if (what == "jammers")			// how many of his machines have one
	{
		Int have = 0, fit = 0;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getControllingPlayer() == ThePlayerList->getLocalPlayer())
			{
				have += o->uaHasJammer() ? 1 : 0;
				fit += UAJammer_fits(o) ? 1 : 0;
			}
		fprintf(stderr, "[SELFTEST] JAMMERS %d, without one %d\n", have, fit);
	}
	else if (what == "jam")				// x y: the machine nearest to this place gets a jammer, whoever owns it (this computer only, not for network matches)
	{
		line >> x >> y;
		Object *best = nullptr;
		Real bestGap = 1e12f;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			const Real dx = o->getPosition()->x - x, dy = o->getPosition()->y - y;
			if (o->isKindOf(KINDOF_VEHICLE) && !o->isKindOf(KINDOF_AIRCRAFT) && !o->isEffectivelyDead() && dx * dx + dy * dy < bestGap)
			{
				best = o;
				bestGap = dx * dx + dy * dy;
			}
		}
		if (best)
			best->uaSetJammer(TRUE);
		fprintf(stderr, "[SELFTEST] JAM %s %u\n", best ? best->getTemplate()->getName().str() : "-", best ? (UnsignedInt)best->getID() : 0u);
	}
	else if (what == "tough")			// name health: every such thing gets that much health, so it outlives a row of drones (not for network matches)
	{
		std::string name;
		Real health = 0.0f;
		line >> name >> health;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getTemplate()->getName() == name.c_str() && o->getBodyModule())
				o->getBodyModule()->setMaxHealth(health, FULLY_HEAL);
	}
	else if (what == "jambuy")			// x y: buys jammers there as a click in the shop does, so it works over the network
	{
		line >> x >> y;
		const CommandButton *button = TheControlBar ? TheControlBar->findCommandButton("Command_UAPanelJammer") : nullptr;
		const Object *beacon = button ? UAShortcut_findObject(button) : nullptr;
		if (beacon)
		{
			Coord3D at;
			at.set(x, y, TheTerrainLogic->getGroundHeight(x, y));
			GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_DO_SPECIAL_POWER_AT_LOCATION);
			msg->appendIntegerArgument(button->getSpecialPowerTemplate()->getID());
			msg->appendLocationArgument(at);
			msg->appendRealArgument(0.0f);
			msg->appendObjectIDArgument(INVALID_ID);
			msg->appendIntegerArgument(button->getOptions());
			msg->appendObjectIDArgument(beacon->getID());
		}
		fprintf(stderr, "[SELFTEST] JAMBUY button %d, beacon %d\n", button != nullptr, beacon != nullptr);
	}
	else if (what == "attack")			// name of his, name of the target: every one of his shoots at the nearest one
	{
		std::string mine, foe;
		line >> mine >> foe;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o->getControllingPlayer() != ThePlayerList->getLocalPlayer() || o->getTemplate()->getName() != mine.c_str() || !o->getAIUpdateInterface())
				continue;
			Object *best = nullptr;
			Real bestGap = 1e12f;
			for (Object *t = TheGameLogic->getFirstObject(); t; t = t->getNextObject())
			{
				const Real dx = t->getPosition()->x - o->getPosition()->x, dy = t->getPosition()->y - o->getPosition()->y;
				if (t->getTemplate()->getName() == foe.c_str() && !t->isEffectivelyDead() && dx * dx + dy * dy < bestGap)
				{
					best = t;
					bestGap = dx * dx + dy * dy;
				}
			}
			if (best)
				o->getAIUpdateInterface()->aiAttackObject(best, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
	}
	else if (what == "make")			// factory unit [how many]: his first such building gets the order, sent like a click, so it works over the network
	{
		std::string shop, unit;
		Int n = 1;
		line >> shop >> unit >> n;
		const ThingTemplate *t = TheThingFactory->findTemplate(AsciiString(unit.c_str()));
		Object *o = TheGameLogic->getFirstObject();
		while (o && (o->getControllingPlayer() != ThePlayerList->getLocalPlayer() || o->isEffectivelyDead() || o->getTemplate()->getName() != shop.c_str()))
			o = o->getNextObject();
		ProductionUpdateInterface *pu = o ? o->getProductionUpdateInterface() : nullptr;
		const Int code = pu && t ? (Int)TheBuildAssistant->canMakeUnit(o, t) : -1;
		if (code == CANMAKE_OK)
		{
			GameMessage *group = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
			group->appendBooleanArgument(TRUE);
			group->appendObjectIDArgument(o->getID());
			for (Int i = 0; i < n; ++i)
			{
				GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_QUEUE_UNIT_CREATE);
				msg->appendIntegerArgument(t->getTemplateID());
				msg->appendIntegerArgument(pu->requestUniqueUnitID());
			}
		}
		fprintf(stderr, "[SELFTEST] MAKE %d %s in %s: code %d (0 = yes), money %u\n", n, unit.c_str(), shop.c_str(), code, ThePlayerList->getLocalPlayer()->getMoney()->countMoney());
	}
	else if (what == "work")			// name build plan x y | name dock target (* = nearest supplies) | name clear mine: his first such worker does a job
	{
		std::string name, job, thing;
		line >> name >> job >> thing >> x >> y;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			AIUpdateInterface *ai = o->getAIUpdateInterface();
			if (!ai || o->isEffectivelyDead() || o->getControllingPlayer() != ThePlayerList->getLocalPlayer() || o->getTemplate()->getName() != name.c_str())
				continue;
			const char *result = "nothing";
			if (job == "build")
			{
				Coord3D at;
				at.set(x, y, TheTerrainLogic->getGroundHeight(x, y));
				const ThingTemplate *plan = TheThingFactory->findTemplate(AsciiString(thing.c_str()));
				// sent like a click, so that every computer of a network match does it; what he may not do is told here
				static char why[64];
				const Int code = plan ? (Int)TheBuildAssistant->canMakeUnit(o, plan) : -1;
				const Int legal = plan ? (Int)TheBuildAssistant->isLocationLegalToBuild(&at, plan, 0.0f,
					BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::CLEAR_PATH | BuildAssistant::NO_OBJECT_OVERLAP | BuildAssistant::SHROUD_REVEALED, o, nullptr) : -1;
				snprintf(why, sizeof(why), "may he %d, place %d (0 = yes)", code, legal);
				result = why;
				if (code == CANMAKE_OK && legal == LBC_OK)
				{
					GameMessage *group = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
					group->appendBooleanArgument(TRUE);
					group->appendObjectIDArgument(o->getID());
					GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_DOZER_CONSTRUCT);
					msg->appendIntegerArgument(plan->getTemplateID());
					msg->appendLocationArgument(at);
					msg->appendRealArgument(0.0f);
				}
			}
			else if (job == "clear")
			{
				o->setWeaponSetFlag(WEAPONSET_MINE_CLEARING_DETAIL);
				result = "looks for mines";
			}
			Object *best = nullptr;
			Real bestGap = 1e12f;
			for (Object *t = TheGameLogic->getFirstObject(); job != "build" && t; t = t->getNextObject())
			{
				const Real dx = t->getPosition()->x - o->getPosition()->x, dy = t->getPosition()->y - o->getPosition()->y;
				if ((thing == "*" ? t->isKindOf(KINDOF_SUPPLY_SOURCE) : t->getTemplate()->getName() == thing.c_str()) && !t->isEffectivelyDead() && dx * dx + dy * dy < bestGap)
				{
					best = t;
					bestGap = dx * dx + dy * dy;
				}
			}
			if (best && job == "dock")
			{
				ai->aiDock(best, CMD_FROM_PLAYER);
				result = "carries";
			}
			else if (best && job == "clear")
				ai->aiAttackObject(best, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER);
			fprintf(stderr, "[SELFTEST] WORK %s %s %s: %s\n", name.c_str(), job.c_str(), thing.c_str(), result);
			break;
		}
	}
	else if (what == "upgrade")			// object, upgrade: at once and for nothing
	{
		std::string name, up;
		line >> name >> up;
		const UpgradeTemplate *u = TheUpgradeCenter->findUpgrade(up.c_str());
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (u && o->getControllingPlayer() == ThePlayerList->getLocalPlayer() && o->getTemplate()->getName() == name.c_str())
				o->giveUpgrade(u);
	}
	else if (what == "capture")			// unit, name of a building on the map: his nearest such soldier captures it (upgrade given for nothing); * = it is his at once
	{
		std::string who, name;
		line >> who >> name;
		Player *me = ThePlayerList->getLocalPlayer();
		Object *building = nullptr, *man = nullptr;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getName() == name.c_str())
				building = o;
		Real most = 0.0f;
		for (Object *o = TheGameLogic->getFirstObject(); o && building; o = o->getNextObject())
		{
			if (o->getControllingPlayer() != me || o->isEffectivelyDead() || o->getTemplate()->getName() != who.c_str())
				continue;
			const Coord3D& a = *o->getPosition(), & b = *building->getPosition();
			const Real d = (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y);
			if (!man || d < most)
			{
				man = o;
				most = d;
			}
		}
		const char *result = building ? "no such soldier" : "no such building";
		if (building && who == "*")
		{
			building->setTeam(me->getDefaultTeam());
			result = "his at once";
		}
		else if (man)
		{
			if (const UpgradeTemplate *u = TheUpgradeCenter->findUpgrade("Upgrade_InfantryCaptureBuilding"))
				man->giveUpgrade(u);
			SpecialPowerModuleInterface *power = man->findSpecialPowerModuleInterface(SPECIAL_INFANTRY_CAPTURE_BUILDING);
			result = !power ? "he cannot capture" : TheActionManager->canCaptureBuilding(man, building, CMD_FROM_SCRIPT) ? "on his way" : "refused";
			if (power)
				power->doSpecialPowerAtObject(building, COMMAND_FIRED_BY_SCRIPT);
		}
		fprintf(stderr, "[SELFTEST] capture %s %s: %s\n", who.c_str(), name.c_str(), result);
	}
	else if (what == "kill")				// object [percent] [mine|foe]: all of them die here, whoever owns them (wrecks, bridges)
	{
		std::string name, whose;
		Real left = 0.0f;					// with a number: only damaged down to that share of the health, in percent
		line >> name >> left >> whose;
		std::vector<Object *> all;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getTemplate()->getName() == name.c_str() && !o->isEffectivelyDead() && (whose.empty() || (UAHud_sideOfObject(o) == UAHud_side(ThePlayerList->getLocalPlayer())) == (whose == "mine")))
				all.push_back(o);
		for (Object *o : all)
		{
			if (left <= 0.0f)
			{
				o->kill();
				continue;
			}
			DamageInfo hit;
			hit.in.m_damageType = DAMAGE_UNRESISTABLE;
			hit.in.m_deathType = DEATH_NORMAL;
			hit.in.m_sourceID = INVALID_ID;
			hit.in.m_amount = o->getBodyModule()->getHealth() - o->getBodyModule()->getMaxHealth() * left / 100.0f;
			if (hit.in.m_amount > 0.0f)
				o->attemptDamage(&hit);
		}
		fprintf(stderr, "[SELFTEST] killed %d %s\n", (int)all.size(), name.c_str());
	}
	else if (what == "select")
	{
		std::string name;
		line >> name;
		TheInGameUI->deselectAllDrawables();
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getControllingPlayer() == ThePlayerList->getLocalPlayer() && o->getTemplate()->getName() == name.c_str() && o->getDrawable())
				TheInGameUI->selectDrawable(o->getDrawable());
	}
	else if (what == "voice")			// name select|move|attack: his first such thing answers as to a click, nothing is ordered
	{
		std::string name, kind;
		line >> name >> kind;
		const GameMessage::Type type = kind == "move" ? GameMessage::MSG_DO_MOVETO : kind == "attack" ? GameMessage::MSG_DO_ATTACK_OBJECT : GameMessage::MSG_CREATE_SELECTED_GROUP;
		Object *found = nullptr;
		for (Object *o = TheGameLogic->getFirstObject(); o && !found; o = o->getNextObject())
			if (o->getControllingPlayer() == ThePlayerList->getLocalPlayer() && o->getTemplate()->getName() == name.c_str() && o->getDrawable())
				found = o;
		fprintf(stderr, "[SELFTEST] voice %s %s%s\n", name.c_str(), kind.c_str(), found ? "" : ": no such thing");
		if (found)
		{
			DrawableList list;
			list.push_back(found->getDrawable());
			pickAndPlayUnitVoiceResponse(&list, type);
		}
	}
	else if (what == "who")				// where are they, how are they
	{
		std::string name;
		line >> name;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getTemplate()->getName() == name.c_str())
			{
				const AIUpdateInterface *ai = o->getAIUpdateInterface();
				const Object *v = ai ? ai->getCurrentVictim() : nullptr;
				fprintf(stderr, "[SELFTEST] %s at %.0f %.0f %.0f health %.0f victim %s, frame %u, soft %d, spins %d, speed %.2f of %.2f\n", name.c_str(), o->getPosition()->x, o->getPosition()->y, o->getPosition()->z,
					o->getBodyModule()->getHealth(), v ? v->getTemplate()->getName().str() : "-", TheGameLogic->getFrame(),
					(int)UAMud_soft(o->getPosition()->x, o->getPosition()->y), (int)UAMud_spins(o), o->getPhysics() ? o->getPhysics()->getVelocityMagnitude() : 0.0f, ai ? ai->getCurLocomotorSpeed() : 0.0f);
			}
	}
	else if (what == "count")			// what every player owns
	{
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player *p = ThePlayerList->getNthPlayer(i);
			std::string all;
			std::map<std::string, Int> own;
			for (Object *o = TheGameLogic->getFirstObject(); p->getPlayerTemplate() && p->getPlayerTemplate()->isPlayableSide() && o; o = o->getNextObject())
				if (o->getControllingPlayer() == p && (o->isKindOf(KINDOF_STRUCTURE) || o->isKindOf(KINDOF_DOZER)) && !o->isEffectivelyDead())
					++own[std::string(o->getTemplate()->getName().str()) + (o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) ? "(building)" : "")];
			for (const auto& a : own)
				all += " " + a.first + "x" + std::to_string(a.second);
			if (!all.empty())
				fprintf(stderr, "[SELFTEST] player %d %s $%u:%s\n", i, p->getPlayerTemplate()->getName().str(), p->getMoney()->countMoney(), all.c_str());
			if (!all.empty() && p->uaGetAI())
				UAOtaman::print(*p->uaGetAI());
		}
		std::map<std::string, Int> stands;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->isKindOf(KINDOF_STRUCTURE) && !o->isEffectivelyDead() && strncmp(o->getName().str(), "Rz", 2) == 0 && strncmp(o->getTemplate()->getName().str(), "UA_Rubizh", 9) == 0 && o->getBodyModule())
				stands[o->getName().str()] = (Int)(100.0f * o->getBodyModule()->getHealth() / o->getBodyModule()->getMaxHealth());
		std::string all;
		for (const auto& a : stands)
			all += " " + a.first.substr(2) + "=" + std::to_string(a.second);
		fprintf(stderr, "[SELFTEST] stands%s\n", all.c_str());
	}
	else if (what == "army")			// slot, army of that player, before start (the host decides, also in a network match)
	{
		Int slot = 0;
		std::string name;
		line >> slot >> name;
		for (Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i)
			if (lobby()->getSlot(slot) && ThePlayerTemplateStore->getNthPlayerTemplate(i)->getName() == name.c_str())
				lobby()->getSlot(slot)->setPlayerTemplate(i);
		lobbyChanged();
	}
	else if (what == "level")			// slot, state (2 easy, 3 normal, 4 hard, 6 Otaman), before start
	{
		Int slot = 0, state = 0;
		line >> slot >> state;
		if (lobby()->getSlot(slot))
			lobby()->getSlot(slot)->setState((SlotState)state);
		lobbyChanged();
	}
	else if (what == "sound")			// is the announcement of the winner still heard
		fprintf(stderr, "[SELFTEST] rain sounds %d, finale %d sounds %d frames left %d\n", (int)UAWeather_rainSounds(), (int)UAFeed_isFinale(), (int)UAFeed_finaleSounds(), (int)UAFeed_finaleFramesLeft());
	else if (what == "press")			// a button by its name in the layout
	{
		std::string name;
		line >> name;
		GameWindow *w = TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey(AsciiString(name.c_str())));
		if (w)
			TheWindowManager->winSendSystemMsg(w->winGetOwner(), GBM_SELECTED, (WindowMsgData)w, w->winGetWindowId());
		else
			fprintf(stderr, "[SELFTEST] no button %s\n", name.c_str());
	}
	else if (what == "lose")				// he alone gives up and watches the others play on
		TheMessageStream->appendMessage(GameMessage::MSG_SELF_DESTRUCT)->appendBooleanArgument(TRUE);
	else if (what == "destroy")			// name given by the map: that thing is gone
	{
		std::string name;
		line >> name;
		if (Object *o = TheScriptEngine->getUnitNamed(AsciiString(name.c_str())))
		{
			if (o->getBodyModule())				// the headquarters are safe in the first minutes
				o->getBodyModule()->setIndestructible(FALSE);
			o->kill();
		}
		else
			fprintf(stderr, "[SELFTEST] no %s\n", name.c_str());
	}
	else if (what == "find")			// beginning of a name: look at the first such thing
	{
		std::string name;
		line >> name >> z;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (strncmp(o->getTemplate()->getName().str(), name.c_str(), name.size()) == 0)
			{
				fprintf(stderr, "[SELFTEST] %s at %.0f %.0f\n", o->getTemplate()->getName().str(), o->getPosition()->x, o->getPosition()->y);
				TheTacticalView->lookAt(o->getPosition());
				if (z > 0.0f)
					TheTacticalView->setZoom(z);
				break;
			}
	}
	else if (what == "staff")			// open 0/1 | charge | info | agree | send friend(0..) item | mark name (* = any enemy in sight) | ask x y; orders are sent like clicks, so they work over the network
	{
		std::string job, name;
		line >> job;
		Player *me = ThePlayerList->getLocalPlayer(), *friends[UACOALITION_FRIENDS];
		const Int side = UAHud_side(me), n = UACoalition_friends(me, friends);
		Int order = -1, a = 0, b = 0;
		Coord3D at;
		at.zero();
		if (job == "open")
		{
			line >> a;
			UAHud_staffShow(a != 0);
		}
		else if (job == "charge")		// not for network matches
			UACoalition_fill(side);
		else if (job == "agree")
			order = UACOALITION_AGREE;
		else if (job == "send")
		{
			line >> a >> b;
			if (a >= 0 && a < n)
			{
				a = friends[a]->getPlayerIndex();
				order = UACOALITION_SEND;
			}
		}
		else if (job == "ask")
		{
			line >> at.x >> at.y;
			order = UACOALITION_ASK;
		}
		else if (job == "mark")
		{
			line >> name;
			for (Object *o = TheGameLogic->getFirstObject(); o && order < 0; o = o->getNextObject())
				if ((name == "*" || strncmp(o->getTemplate()->getName().str(), name.c_str(), name.size()) == 0) && UACoalition_canMark(me, o))
				{
					a = o->getID();
					order = UACOALITION_MARK;
				}
		}
		if (order >= 0)
		{
			GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_UA_COALITION);
			msg->appendIntegerArgument(order);
			msg->appendIntegerArgument(a);
			msg->appendIntegerArgument(b);
			msg->appendLocationArgument(at);
		}
		fprintf(stderr, "[SELFTEST] STAFF %s: side %d, friends %d, order %d, charge %.3f, mark in %d, asks %d\n", job.c_str(), side, n, order,
			UACoalition_charge(me), UACoalition_markWait(me), UACoalition_asks(side, nullptr) != nullptr);
		if (job == "info")					// the machines that every player here could send
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			{
				Player *p = ThePlayerList->getNthPlayer(i);
				for (Int k = 0; UAHud_side(p) != 0 && k < UACOALITION_ITEMS; ++k)
				{
					const ThingTemplate *t = UACoalition_item(p, k);
					fprintf(stderr, "[SELFTEST] STAFF player %d %s: %s %d $, may build %d\n", i, p->getPlayerTemplate()->getSide().str(), t ? t->getName().str() : "NONE",
						t ? t->calcCostToBuild(p) : 0, (int)UACoalition_canMake(p, k));
				}
			}
	}
	else if (what == "signal")			// number (UASignal.h), x y: a quick signal to the friends, sent over the network
	{
		Int kind = 0;
		Coord3D at;
		at.zero();
		line >> kind >> at.x >> at.y;
		UASignal_send(kind, at);
		fprintf(stderr, "[SELFTEST] SIGNAL %d at frame %u, wait %d\n", kind, TheGameLogic->getFrame(), UACoalition_signalWait(ThePlayerList->getLocalPlayer()));
	}
	else if (what == "tick")			// 1 | 0: hold the key left of 1 (wheel of signals) or let it go
	{
		line >> x;
		SDL_Event e;
		SDL_zero(e);
		e.type = x != 0.0f ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
		e.key.windowID = SDL_GetWindowID(TheSDL3Window);
		e.key.scancode = SDL_SCANCODE_GRAVE;
		e.key.key = SDLK_GRAVE;
		e.key.down = x != 0.0f;
		SDL_PushEvent(&e);
		s_wait = 0;
	}
	else if (what == "power" || what == "anypower")	// object, special power, x y: his first such object uses it there. "anypower": the first one of anybody, the same on every computer of a network match (put an "until" before it)
	{
		std::string name, power;
		line >> name >> power >> x >> y;
		const SpecialPowerTemplate *t = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(power.c_str()));
		for (Object *o = TheGameLogic->getFirstObject(); o && t; o = o->getNextObject())
			if ((what == "anypower" || o->getControllingPlayer() == ThePlayerList->getLocalPlayer()) && o->getTemplate()->getName() == name.c_str())
				if (SpecialPowerModuleInterface *m = o->getSpecialPowerModule(t))
				{
					Coord3D at;
					at.set(x, y, TheTerrainLogic->getGroundHeight(x, y));
					m->setReadyFrame(TheGameLogic->getFrame());
					m->doSpecialPowerAtLocation(&at, 0.0f, 0);
					fprintf(stderr, "[SELFTEST] power used\n");
					break;
				}
	}
	else if (what == "follow")			// zoom: the camera goes with the bots «Отаман», 0 = stop
		line >> s_follow;
	else if (what == "slots")
	{
		for (Int k = 0; k < MAX_SLOTS; ++k)
			if (const GameSlot *g = lobby()->getSlot(k))
				fprintf(stderr, "[SELFTEST] slot %d state %d team %d start %d\n", k, (Int)g->getState(), g->getTeamNumber(), g->getStartPos());
	}
	else if (what == "seen")			// x y: does the player at this computer see this place now
	{
		line >> x >> y;
		Coord3D at;
		at.set(x, y, 0.0f);
		fprintf(stderr, "[SELFTEST] SEEN %.0f %.0f: %s\n", x, y, ThePartitionManager->getShroudStatusForPlayer(ThePlayerList->getLocalPlayer()->getPlayerIndex(), &at) == CELLSHROUD_CLEAR ? "yes" : "NO");
	}
	else if (what == "sightinfo")
		UASight_print();
	else if (what == "sight")			// 0/1, before "start": woods and hills close the view
	{
		line >> x;
		TheSkirmishGameInfo->setSight(x != 0.0f);
	}
	else if (what == "used")			// "used on" starts to count files, models and pictures; "used" writes used.txt beside the script
	{
		std::string on;
		line >> on;
		if (on == "on")
			UAUsed::On = true;
		else
			UAUsed::write((std::string(getenv("UA_SELFTEST")) + ".used").c_str());
	}
	else if (what == "cash")
	{
		Int n = 0;
		line >> n;
		Money m;
		m.setStartingCash(n);
		TheSkirmishGameInfo->setStartingCash(m);
	}
	else if (what == "prize")
		UASuperReset_give(ThePlayerList->getLocalPlayer());
	else if (what == "mouse")			// parts of the window
	{
		line >> x >> y;
		mouse(x, y, SDL_EVENT_MOUSE_MOTION);
		s_wait = 3;
	}
	else if (what == "double")			// x y: the second press of a double click, put a "click" at the same place before it
	{
		line >> x >> y;
		mouse(x, y, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 2);
		mouse(x, y, SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT, 2);
		s_wait = 6;
	}
	else if (what == "down")			// x y: the left button goes down there and stays, to see the pressed look
	{
		line >> x >> y;
		mouse(x, y, SDL_EVENT_MOUSE_MOTION);
		mouse(x, y, SDL_EVENT_MOUSE_BUTTON_DOWN);
		s_wait = 6;
	}
	else if (what == "click")
	{
		line >> x >> y;
		mouse(x, y, SDL_EVENT_MOUSE_MOTION);
		mouse(x, y, SDL_EVENT_MOUSE_BUTTON_DOWN);
		mouse(x, y, SDL_EVENT_MOUSE_BUTTON_UP);
		s_wait = 6;
	}
	else if (what == "key")				// 1 | 0 down or up, then the name of the key as SDL calls it. Hold "Left Ctrl" for a few frames before the next key
	{
		std::string name;
		line >> x;
		std::getline(line >> std::ws, name);
		SDL_Event e;
		SDL_zero(e);
		e.type = x != 0.0f ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
		e.key.windowID = SDL_GetWindowID(TheSDL3Window);
		e.key.scancode = SDL_GetScancodeFromName(name.c_str());
		e.key.key = SDL_GetKeyFromScancode(e.key.scancode, SDL_KMOD_NONE, false);
		e.key.down = x != 0.0f;
		SDL_PushEvent(&e);
		s_wait = 3;
	}
	else if (what == "drag")			// down | move | up, x y of the left button: placing and turning a building
	{
		std::string part;
		line >> part >> x >> y;
		mouse(x, y, SDL_EVENT_MOUSE_MOTION);
		if (part != "move")
			mouse(x, y, part == "down" ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP);
		s_wait = 6;
	}
	else if (what == "plan")			// name of a building (-: none): it hangs at the mouse and waits for a place, as after its button; then "drag move"
	{
		std::string name;
		line >> name;
		const ThingTemplate *t = name == "-" ? nullptr : TheThingFactory->findTemplate(AsciiString(name.c_str()));
		Drawable *mine = nullptr;
		for (Drawable *d = TheGameClient->firstDrawable(); d && !mine; d = d->getNextDrawable())
			if (d->getObject() && d->getObject()->getControllingPlayer() == ThePlayerList->getLocalPlayer() && d->isKindOf(KINDOF_STRUCTURE))
				mine = d;
		TheInGameUI->placeBuildAvailable(t, mine);
		s_wait = 6;
	}
	else if (what == "wheel")			// notches, up = closer, then x y of the mouse
	{
		int w = 0, h = 0;
		SDL_GetWindowSize(TheSDL3Window, &w, &h);
		line >> z >> x >> y;
		SDL_Event e;
		SDL_zero(e);
		e.type = SDL_EVENT_MOUSE_WHEEL;
		e.wheel.windowID = SDL_GetWindowID(TheSDL3Window);
		e.wheel.y = z;
		e.wheel.mouse_x = x * w;
		e.wheel.mouse_y = y * h;
		SDL_PushEvent(&e);
		s_wait = 6;
	}
	else if (what == "alt")				// 1 | 0: hold the Alt key or let it go, as from the keyboard
	{
		line >> x;
		SDL_Event e;
		SDL_zero(e);
		e.type = x != 0.0f ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
		e.key.windowID = SDL_GetWindowID(TheSDL3Window);
		e.key.scancode = SDL_SCANCODE_LALT;
		e.key.key = SDLK_LALT;
		e.key.mod = x != 0.0f ? SDL_KMOD_LALT : SDL_KMOD_NONE;
		e.key.down = x != 0.0f;
		SDL_PushEvent(&e);
		s_wait = 6;
	}
	else if (what == "turn")			// down | up of the wheel button at x y; angle = print where the camera looks
	{
		std::string part;
		line >> part;
		if (part == "angle")
			fprintf(stderr, "[SELFTEST] camera angle %.3f pitch %.3f\n", TheTacticalView->getAngle(), TheTacticalView->getPitch());
		else if (part == "keys")
		{
			TheMessageStream->appendMessage(GameMessage::MSG_META_BEGIN_CAMERA_ROTATE_LEFT);
			TheMessageStream->appendMessage(GameMessage::MSG_META_ALT_CAMERA_ROTATE_RIGHT);
		}
		else
		{
			line >> x >> y;
			mouse(x, y, SDL_EVENT_MOUSE_MOTION);
			mouse(x, y, part == "down" ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_MIDDLE);
		}
		s_wait = 6;
	}
	else if (what == "announce")		// number of the announcement (UAAnnounce.cpp), at once
	{
		line >> x;
		UAAnnounce_test((Int)x);
	}
	else if (what == "guide")			// ask 1/2 | page n | close | battle 1/2 | step n | hint n (UAGuide.cpp)
	{
		std::string part;
		Int n = 0;
		line >> part >> n;
		UAGuide_test(part.c_str(), n);
	}
	else if (what == "skin")				// faction, number of the look (UASkin.h): chosen, whether earned or not; in a match alone the machines change at once
	{
		std::string faction;
		Int look = 0;
		line >> faction >> look;
		UASkin_testAll();
		UASkin_choose(AsciiString(faction.c_str()), look);
		if (TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() && !TheGameLogic->isInMultiplayerGame())
			UASkin_set(ThePlayerList->getLocalPlayer(), look);		// at once; a match tells its look only at the start
	}
	else if (what == "armory")			// army 0..7, kind 0..4, place, weather 0..4, turn in degrees, zoom 0.6..2.4 if wanted (UAArmory.cpp)
	{
		Int army = 0, kind = 0, place = 0, weather = 0;
		Real turn = 0.0f;
		line >> army >> kind >> place >> weather >> turn;
		Real zoom = 1.0f;
		if (!(line >> zoom))
			zoom = 1.0f;
		UAArmory_test(army, kind, place, weather, turn, zoom);
	}
	else if (what == "empty")			// 1: the hall without its machine, 0: as ever
	{
		line >> x;
		UASelfTest_empty = x != 0;
	}
	else if (what == "clip")			// number: so many frames in a row as pictures, one frame of the logic each. 60 a second make a film at double speed
	{
		line >> s_clip;
		W3DShroud::s_uaFogStep = 1.0f / 60.0f;
		TheFramePacer->enableLogicTimeScale(FALSE);
	}
	else if (what == "glide")			// x y zoom, step of each for every picture: how the camera goes in the next clips; "glide 0 0 0": it stands
	{
		for (Real &g : s_glide)
			g = 0.0f;
		for (Real &g : s_glide)
			line >> g;
		if (s_glide[2] > 0.0f)
		{
			Coord3D at;
			at.set(s_glide[0], s_glide[1], 0.0f);
			TheTacticalView->lookAt(&at);
			TheTacticalView->setZoom(s_glide[2]);
		}
	}
	else if (what == "fog")				// 1: as it is, 0: the fog of the stock game, to compare
	{
		line >> x;
		W3DShroud::s_uaPlainFog = x == 0;
	}
	else if (what == "shot")
	{
		UASelfTest_shot = -(++s_shots);
		s_wait = 3;
	}
	else if (what == "series")			// how many: pictures that go on by themselves, for the loading screens
	{
		Int every = 0;
		line >> UASelfTest_series >> every;
		if (every > 0)
			UASelfTest_every = every;
	}
	else if (what == "speed")			// first call starts the clock, the next one prints
	{
		const Uint64 now = SDL_GetTicksNS();
		if (s_speedFrom)
			fprintf(stderr, "[SELFTEST] SPEED %.2f ms a frame\n", (now - s_speedFrom) / 1e6 / max(1, s_drawn));
#ifdef __APPLE__
		task_vm_info_data_t mem;
		mach_msg_type_number_t words = TASK_VM_INFO_COUNT;
		if (task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&mem, &words) == KERN_SUCCESS)
			fprintf(stderr, "[SELFTEST] MEMORY %d MB, most so far %d MB\n", (int)(mem.phys_footprint >> 20), (int)(mem.ledger_phys_footprint_peak >> 20));
#endif
		s_speedFrom = now;
		s_drawn = 0;
	}
	else if (what == "heat")			// first call starts the count of where the units are, the next ones print it (tools/map_heat.py draws it)
	{
		if (s_heatOn)
			printHeat();
		s_heatOn = TRUE;
	}
	else if (what == "height")			// wanted height of the camera over the ground, its limits and the real one
		fprintf(stderr, "[SELFTEST] HEIGHT %.0f (%.0f to %.0f), camera over the ground %.0f\n", TheTacticalView->getHeightAboveGround(),
			TheTacticalView->getMinHeightAboveGround(), TheTacticalView->getMaxHeightAboveGround(), TheTacticalView->getCurrentHeightAboveGround());
	else if (what == "bookmark")		// save | go: place of the camera, like Ctrl+F1 and F1
	{
		std::string part;
		line >> part;
		TheMessageStream->appendMessage(part == "save" ? GameMessage::MSG_META_SAVE_VIEW1 : GameMessage::MSG_META_VIEW_VIEW1);
		s_wait = 6;
	}
	else if (what == "smoothcam")		// 0/1: the stock camera or ours
	{
		line >> x;
		UACamera::s_on = x != 0.0f;
	}
	else if (what == "pan")				// up | down | left | right | in | out, drawn frames: hold an arrow key or turn the wheel, print how even it was
	{
		std::string dir;
		Int frames = 90;
		line >> dir >> frames;
		s_panKey = dir == "up" ? KEY_UP : dir == "down" ? KEY_DOWN : dir == "left" ? KEY_LEFT : dir == "right" ? KEY_RIGHT : 0;
		if (s_panKey)
			panKey(TRUE);
		else
			TheTacticalView->userZoom(dir == "in" ? -60.0f : 60.0f);
		s_panHold = 60;							// the roll-out is measured too
		s_panLeft = max(1, frames) + s_panHold;
		s_panFrom = TheTacticalView->getPosition();
	}
	else if (what == "leave")			// a key for the start of the game or the picture at the end of a match
		UAMoment_press();
	else if (what == "page")				// -1 "Play", 0 and more a battle of "My battles", -2 the replay of the first one
	{
		Int page = 0;
		line >> page;
		UAMenu_test(page);
		s_wait = 10;
	}
	else if (what == "moment")			// -1 off, 0 start of the game, 1 victory West, 2 victory East, 3 defeat West, 4 defeat East; second
	{
		Int kind = -1;
		Real second = 0.0f;
		line >> kind >> second;
		UAMoment_test(kind, second);
	}
	else if (what == "leave")				// out of the match as from its menu: the score screen follows
		TheGameLogic->exitGame();
	else if (what == "quit")
		s_next = s_lines.size();
}
