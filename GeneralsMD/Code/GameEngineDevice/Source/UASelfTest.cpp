// UA build: the game tests itself. With UA_SELFTEST=<file> it starts without showing a window, plays our map with bots
// and carries out the lines of the file: look at places, switch night and rain, press things, save pictures, quit.
// Used by tools/gfx/selftest.sh on the developer's Mac before a new build goes out. Without the variable nothing here runs.

#include "Precompiled/PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/FramePacer.h"
#include "Common/GameEngine.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/Gadget.h"
#include "GameClient/UAFeed.h"
#include "GameClient/Display.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Shell.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UAWeather.h"
#include "GameClient/View.h"
#include "Common/PlayerTemplate.h"
#include "Common/ThingTemplate.h"
#include "GameNetwork/GameInfo.h"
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
#include "GameLogic/UASuperReset.h"
#include "GameClient/TerrainVisual.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

extern void reallyDoStart();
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
	Int s_patience = 0, s_shots = 0;
	Real s_follow = 0.0f;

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
	else if (what == "fast")			// speed of the game, 30 = normal
	{
		Int fps = 30;
		line >> fps;
		TheFramePacer->setFramesPerSecondLimit(fps > 60 ? 1000 : 60);
		TheFramePacer->setLogicTimeScaleFps(fps);
		TheFramePacer->enableLogicTimeScale(TRUE);
	}
	else if (what == "reveal")
		ThePartitionManager->revealMapForPlayerPermanently(ThePlayerList->getLocalPlayer()->getPlayerIndex());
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
	else if (what == "bots")			// army of all bots, before start
	{
		std::string name;
		line >> name;
		for (Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i)
			if (ThePlayerTemplateStore->getNthPlayerTemplate(i)->getName() == name.c_str())
				for (Int k = 0; k < MAX_SLOTS; ++k)
					if (TheSkirmishGameInfo->getSlot(k) && TheSkirmishGameInfo->getSlot(k)->isAI())
						TheSkirmishGameInfo->getSlot(k)->setPlayerTemplate(i);
	}
	else if (what == "spawn")			// name x y: for the player at this computer
	{
		std::string name;
		line >> name >> x >> y;
		const ThingTemplate *t = TheThingFactory->findTemplate(AsciiString(name.c_str()));
		Object *o = t ? TheThingFactory->newObject(t, ThePlayerList->getLocalPlayer()->getDefaultTeam()) : nullptr;
		Coord3D at;
		at.set(x, y, TheTerrainLogic->getGroundHeight(x, y));
		if (o)
			o->setPosition(&at);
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
				fprintf(stderr, "[SELFTEST] %s at %.0f %.0f %.0f health %.0f victim %s\n", name.c_str(), o->getPosition()->x, o->getPosition()->y, o->getPosition()->z,
					o->getBodyModule()->getHealth(), v ? v->getTemplate()->getName().str() : "-");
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
		if (TheSkirmishGameInfo->getSlot(slot))
			TheSkirmishGameInfo->getSlot(slot)->setState((SlotState)state);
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
			if (const GameSlot *g = TheSkirmishGameInfo->getSlot(k))
				fprintf(stderr, "[SELFTEST] slot %d state %d team %d start %d\n", k, (Int)g->getState(), g->getTeamNumber(), g->getStartPos());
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
	else if (what == "quit")
		s_next = s_lines.size();
}
