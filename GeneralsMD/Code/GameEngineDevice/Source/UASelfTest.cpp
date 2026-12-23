// UA build: the game tests itself. With UA_SELFTEST=<file> it starts without showing a window, plays our map with bots
// and carries out the lines of the file: look at places, switch night and rain, press things, save pictures, quit.
// Used by tools/gfx/selftest.sh on the developer's Mac before a new build goes out. Without the variable nothing here runs.

#include "Precompiled/PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/FramePacer.h"
#include "Common/GameEngine.h"
#include "Common/NameKeyGenerator.h"
#include "Common/GameState.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "GameClient/Gadget.h"
#include "GameClient/UAAnnounce.h"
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
#include "GameClient/UAHud.h"
#include "GameClient/UASelfTest.h"
#include "W3DDevice/GameClient/W3DPostProcess.h"
#include "GameClient/UAWeather.h"
#include "GameClient/View.h"
#include "Common/PlayerTemplate.h"
#include "Common/ThingTemplate.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameLogic/UAMud.h"
#include "GameLogic/Module/PhysicsUpdate.h"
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
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/UACage.h"
#include "GameLogic/UASalvo.h"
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
	Uint64 s_speedFrom = 0;
	Bool s_read = FALSE, s_starting = FALSE;
	std::string s_window;
	Int s_patience = 0, s_shots = 0, s_clip = 0;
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

	void mouse( Real x, Real y, Uint32 type, Uint8 button = SDL_BUTTON_LEFT )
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
			e.button.clicks = 1;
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
	for (const Birth &b : s_born)
	{
		Coord3D at;
		at.set(b.x, b.y, TheTerrainLogic->getGroundHeight(b.x, b.y));
		if (Object *o = TheThingFactory->newObject(b.what, b.owner->getDefaultTeam()))
			o->setPosition(&at);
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
	watchNetwork();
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
	if (s_until > 0 && TheGameLogic->getFrame() < s_until)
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
	else if (what == "order")			// beginning of a name or *, x y: all of his go there and fight, sent like a click, so it works over the network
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
			TheMessageStream->appendMessage(GameMessage::MSG_DO_ATTACKMOVETO)->appendLocationArgument(at);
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
	else if (what == "night" || what == "rain")
	{
		line >> x;
		UAWeather_force(what == "night", x);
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
	else if (what == "show")			// scene | depth | shade | all: what the next pictures show; the first three are for tools/gfx/replay.py
	{
		std::string name;
		line >> name;
		if (TheW3DPostProcess)
			TheW3DPostProcess->show(name == "scene" ? 1 : name == "depth" ? 2 : name == "shade" ? 3 : 0);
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
	else if (what == "spawn" || what == "foe")	// name x y: for the player at this computer / for his enemy
	{
		std::string name;
		line >> name >> x >> y;
		const ThingTemplate *t = TheThingFactory->findTemplate(AsciiString(name.c_str()));
		Player *owner = ThePlayerList->getLocalPlayer();
		for (Int i = 0; what == "foe" && i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player *p = ThePlayerList->getNthPlayer(i);
			if (p->getPlayerTemplate() && p->getPlayerTemplate()->isPlayableSide() && ThePlayerList->getLocalPlayer()->getRelationship(p->getDefaultTeam()) == ENEMIES)
				owner = p;
		}
		if (t)
			s_born.push_back({ t, owner, x, y });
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
		}
		TheTerrainVisual->removeAllBibs();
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
	else if (what == "salvo")			// presses «Залп на 6 ракет» of the shop, sent like a click, so it works over the network; prints the state before
	{
		Player *me = ThePlayerList->getLocalPlayer();
		const UASalvoState state = UASalvo_state(me);
		const CommandButton *button = TheControlBar ? TheControlBar->findCommandButton("Command_UAPanelSalvo") : nullptr;
		const Object *beacon = button ? UAShortcut_findObject(button) : nullptr;
		if (state == UASALVO_FOR_SALE && beacon)
		{
			GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_DO_SPECIAL_POWER);
			msg->appendIntegerArgument(button->getSpecialPowerTemplate()->getID());
			msg->appendIntegerArgument(button->getOptions());
			msg->appendObjectIDArgument(beacon->getID());
		}
		fprintf(stderr, "[SELFTEST] SALVO state %d, button %d, beacon %d, money %u\n", (Int)state, button != nullptr, beacon != nullptr, me->getMoney()->countMoney());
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
	else if (what == "upgrade")			// object, upgrade: at once and for nothing
	{
		std::string name, up;
		line >> name >> up;
		const UpgradeTemplate *u = TheUpgradeCenter->findUpgrade(up.c_str());
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (u && o->getControllingPlayer() == ThePlayerList->getLocalPlayer() && o->getTemplate()->getName() == name.c_str())
				o->giveUpgrade(u);
	}
	else if (what == "kill")				// object [percent]: all of them die here, whoever owns them (wrecks, bridges)
	{
		std::string name;
		Real left = 0.0f;					// with a number: only damaged down to that share of the health, in percent
		line >> name >> left;
		std::vector<Object *> all;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getTemplate()->getName() == name.c_str() && !o->isEffectivelyDead())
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
	else if (what == "destroy")			// name given by the map: that thing is gone
	{
		std::string name;
		line >> name;
		if (Object *o = TheScriptEngine->getUnitNamed(AsciiString(name.c_str())))
			o->kill();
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
	else if (what == "power")			// object, special power, x y: his first such object uses it there
	{
		std::string name, power;
		line >> name >> power >> x >> y;
		const SpecialPowerTemplate *t = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(power.c_str()));
		for (Object *o = TheGameLogic->getFirstObject(); o && t; o = o->getNextObject())
			if (o->getControllingPlayer() == ThePlayerList->getLocalPlayer() && o->getTemplate()->getName() == name.c_str())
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
	else if (what == "click")
	{
		line >> x >> y;
		mouse(x, y, SDL_EVENT_MOUSE_MOTION);
		mouse(x, y, SDL_EVENT_MOUSE_BUTTON_DOWN);
		mouse(x, y, SDL_EVENT_MOUSE_BUTTON_UP);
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
	else if (what == "clip")			// number: so many frames in a row as pictures, one frame of the logic each. 60 a second make a film at double speed
	{
		line >> s_clip;
		W3DShroud::s_uaFogStep = 1.0f / 60.0f;
		TheFramePacer->enableLogicTimeScale(FALSE);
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
	else if (what == "speed")			// first call starts the clock, the next one prints
	{
		const Uint64 now = SDL_GetTicksNS();
		if (s_speedFrom)
			fprintf(stderr, "[SELFTEST] SPEED %.2f ms a frame\n", (now - s_speedFrom) / 1e6 / max(1, s_drawn));
		s_speedFrom = now;
		s_drawn = 0;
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
	else if (what == "quit")
		s_next = s_lines.size();
}
