// UA build: help between friends on the Rubizh map, see UACoalition.h. The panel is in UAHud.cpp.
// Game logic: runs the same way on every computer, nothing here depends on who sits at this one except the texts.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <vector>

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/Radar.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/UALang.h"
#include "GameClient/Drawable.h"
#include "GameClient/Eva.h"
#include "GameClient/FXList.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAGuide.h"
#include "GameClient/UAHud.h"
#include "GameClient/UASkin.h"
#include "GameClient/UASignal.h"
#include "GameLogic/AI.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/SpecialPowerCompletionDie.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UAArmies.h"
#include "GameLogic/UACoalition.h"
#include "GameLogic/Weapon.h"
#include "GameClient/UASelfTest.h"

namespace
{
	const UnsignedInt SECOND = LOGICFRAMES_PER_SECOND;
	// sending
	const UnsignedInt ROAD = 20 * SECOND;									///< from the order to the machine at the sender's base
	const size_t MOST_ORDERS = 3;													///< of one sender on the way
	// marking
	const UnsignedInt MARKED = 20 * SECOND, MARK_AGAIN = 35 * SECOND, MARK_LOOK = 15;
	const Real MARK_SIGHT = 90.0f, MARK_BONUS = 1.15f;
	const UnsignedInt BOT_MARKS = 120 * SECOND;						///< seldom, else the messages of two bots fill the screen
	const Int BOT_MARKS_FROM = 1500;												///< $
	const Real BOT_MARKS_NEAR = 300.0f;
	// strike: about half of a superweapon
	const Int FULL = 6 * 60 * SECOND;											///< one point a frame
	const Int KILL_POINTS = 10 * SECOND;									///< for each 1000 $ of enemy destroyed
	const UnsignedInt ASK_LASTS = 20 * SECOND, BOT_AGREES = 2 * SECOND, LAUNCH_DELAY = 2 * SECOND, BETWEEN = 15;
	const Int MISSILES = 4;
	const char *const LAUNCHER = "NT_StrikeLauncher";		///< its missile rises, turns over the map and dives

	struct Goods { const char *army; const char *things[UACOALITION_ITEMS]; };	///< a tank, artillery, air defence or a helicopter
	const Goods GOODS[] =
	{
		{ "America",									{ "AmericaTankCrusader", "AmericaVehicleTomahawk", "AmericaVehicleComanche" } },
		{ "AmericaAirForceGeneral",		{ "BD_Type10Tank", "BD_BalisticMissileLauncher", "BD_Avenger" } },
		{ "GLAToxinGeneral",					{ "Ukraine_T64", "UkraineHimars", "UkraineShilkaTank" } },
		{ "AmericaSuperWeaponGeneral",{ "DF_MerkavaTank", "DF_MLRS", "DF_Apache" } },
		{ "China",										{ "ChinaTankBattleMaster", "ChinaVehicleInfernoCannon", "ChinaTankGattling" } },
		{ "ChinaNukeGeneral",					{ "NorthKorea_Chonmaho", "NorthKorea_BMD20", "NorthKorea_ZSU57_2" } },
		{ "ChinaTankGeneral",					{ "RU_T72", "RU_GradRocketLauncher", "RU_Tunguska" } },
		{ "GLADemolitionGeneral",			{ "Baath_LionOfBabylon", "Baath_Orkan", "Baath_Shilka" } },
	};

	struct Delivery { Int from, to; const ThingTemplate *thing; Int paid; UnsignedInt due; };
	struct Mark { ObjectID id; Int side; UnsignedInt until, again; Bool sees; Real x, y; PlayerMaskType eyes; };
	struct Strike { Int charge; Int asker; Coord3D where; UnsignedInt until, agrees; Int missiles; UnsignedInt next; };

	struct Flying { ObjectID id; Coord3D at; };

	std::vector<Delivery> s_deliveries;
	std::vector<Flying> s_flying;													///< self-test only
	Mark s_marks[MAX_PLAYER_COUNT] = {};
	Strike s_strikes[3] = {};
	// quick signals: at most four in twelve seconds from one player, a second apart. They change nothing else in the game
	enum { SIGNALS = 4 };
	const Int SIGNALS_IN = 12 * LOGICFRAMES_PER_SECOND, SIGNAL_GAP = LOGICFRAMES_PER_SECOND;
	UnsignedInt s_signals[MAX_PLAYER_COUNT][SIGNALS] = {};		///< frames of the last ones, the newest first
	PlayerMaskType s_masks[3] = {};												///< players of a side
	Bool s_factory[MAX_PLAYER_COUNT][UACOALITION_ITEMS] = {};	///< has the building that makes this machine, looked up once a second

	Player *playerAt( Int index ) { return index >= 0 && index < ThePlayerList->getPlayerCount() ? ThePlayerList->getNthPlayer(index) : nullptr; }

	void say( Int side, UAFeedKind mine, const UnicodeString& text, const WideChar *enemy = nullptr )
	{
		const Int here = UAHud_side(ThePlayerList->getLocalPlayer());
		if (here == side)
			UAFeed_say(mine, TRUE, text);
		else if (here != 0 && enemy)
			UAFeed_say(UAFEED_BAD, TRUE, UnicodeString(enemy));
	}

	UnicodeString named( const WideChar *format, const Player *who )
	{
		UnicodeString t;
		t.format(format, UACoalition_name(who).str());
		return t;
	}

	/// the oldest command center of a player, else the oldest building
	Object *homeOf( const Player *player )
	{
		Object *home = nullptr;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->getControllingPlayer() != player || !obj->isKindOf(KINDOF_STRUCTURE) || obj->isEffectivelyDead() || obj->isDestroyed()
					|| obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
				continue;
			const Bool centre = obj->isKindOf(KINDOF_COMMANDCENTER), best = home && home->isKindOf(KINDOF_COMMANDCENTER);
			if (!home || (centre && !best) || (centre == best && obj->getID() < home->getID()))
				home = obj;
		}
		return home;
	}

	Bool sells( const AsciiString& commandSet, const ThingTemplate *thing )
	{
		const CommandSet *set = TheControlBar->findCommandSet(commandSet);
		for (Int i = 0; set && i < MAX_COMMANDS_PER_SET; ++i)
		{
			const CommandButton *button = set->getCommandButton(i);
			if (button && button->getCommandType() == GUI_COMMAND_UNIT_BUILD && button->getThingTemplate() && button->getThingTemplate()->isEquivalentTo(thing))
				return TRUE;
		}
		return FALSE;
	}

	/// canBuild knows nothing of the factory: a tank must not be for sale in the first second of the match
	void lookForFactories()
	{
		const ThingTemplate *things[MAX_PLAYER_COUNT][UACOALITION_ITEMS] = {};
		for (Int p = 0; p < MAX_PLAYER_COUNT; ++p)
			for (Int k = 0; k < UACOALITION_ITEMS; ++k)
			{
				s_factory[p][k] = FALSE;
				things[p][k] = p < ThePlayerList->getPlayerCount() && UACoalition_on(ThePlayerList->getNthPlayer(p)) ? UACoalition_item(ThePlayerList->getNthPlayer(p), k) : nullptr;
			}
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!obj->isKindOf(KINDOF_STRUCTURE) || !obj->getControllingPlayer() || obj->isEffectivelyDead() || obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->testStatus(OBJECT_STATUS_SOLD))
				continue;
			const Int p = obj->getControllingPlayer()->getPlayerIndex();
			for (Int k = 0; k < UACOALITION_ITEMS; ++k)
				if (things[p][k] && !s_factory[p][k])
					s_factory[p][k] = sells(obj->getCommandSetString(), things[p][k]) || sells(obj->getTemplate()->friend_getCommandSetString(), things[p][k]);
		}
	}

	Bool spotNear( const Object *home, Real from, Real to, Coord3D *out )
	{
		FindPositionOptions options;
		options.minRadius = from;
		options.maxRadius = to;
		if (ThePartitionManager->findPositionAround(home->getPosition(), &options, out))
			return TRUE;
		*out = *home->getPosition();
		return FALSE;
	}

	void giveBack( const Delivery& d )
	{
		Player *from = playerAt(d.from);
		if (!from)
			return;
		from->getMoney()->deposit(d.paid, FALSE, FALSE);
		if (from->isLocalPlayer())		// "The machine did not get there, the money is back"
			UAFeed_say(UAFEED_NOTE, TRUE, UnicodeString(UA_T(L"\u0422\u0435\u0445\u043d\u0456\u043a\u0430 \u043d\u0435 \u0434\u043e\u0457\u0445\u0430\u043b\u0430, \u0433\u0440\u043e\u0448\u0456 \u043f\u043e\u0432\u0435\u0440\u043d\u0443\u0442\u043e", L"The vehicle did not get there, money returned")));
	}

	/// it appears at the base of the sender and drives to the friend
	void arrive( const Delivery& d )
	{
		Player *from = playerAt(d.from), *to = playerAt(d.to);
		Object *there = to && to->isPlayerActive() ? homeOf(to) : nullptr;
		Object *here = from && from->isPlayerActive() ? homeOf(from) : nullptr;
		if (!there || !to->canBuildMoreOfType(d.thing))
		{
			giveBack(d);
			return;
		}
		Coord3D start, end;
		spotNear(here ? here : there, 70.0f, 320.0f, &start);
		spotNear(there, 70.0f, 320.0f, &end);
		Object *machine = TheThingFactory->newObject(d.thing, to->getDefaultTeam());
		if (!machine)
		{
			giveBack(d);
			return;
		}
		machine->setPosition(&start);
		// not atan2f: Mac and Windows round it differently, and this is part of the match
		Coord2D toward;
		toward.x = end.x - start.x;
		toward.y = end.y - start.y;
		machine->setOrientation(toward.toAngle());
		to->onUnitCreated(there, machine);
		if (AIUpdateInterface *ai = machine->getAIUpdateInterface())
			ai->aiMoveToPosition(&end, CMD_FROM_SCRIPT);
		if (UASelfTest_on())
			fprintf(stderr, "[COALITION] %s from player %d to player %d at %.0f %.0f, frame %u\n", d.thing->getName().str(), d.from, d.to, start.x, start.y, TheGameLogic->getFrame());
		if (to->isLocalPlayer())
		{
			UnicodeString t;		// "Help from %ls is coming: %ls"
			t.format(UA_T(L"\u0414\u043e\u043f\u043e\u043c\u043e\u0433\u0430 \u0432\u0456\u0434 %ls \u0432\u0436\u0435 \u0457\u0434\u0435: %ls", L"Help from %ls is on the way: %ls"), UACoalition_name(from).str(), d.thing->getDisplayName().str());
			UAFeed_say(UAFEED_GOOD, TRUE, t);
			if (TheRadar)
				TheRadar->createEvent(&start, RADAR_EVENT_INFORMATION, 6.0f);
		}
	}

	void look( Mark& m, Bool on )
	{
		if (m.sees)
			ThePartitionManager->undoShroudReveal(m.x, m.y, MARK_SIGHT, m.eyes);
		m.sees = FALSE;
		const Object *obj = on ? TheGameLogic->findObjectByID(m.id) : nullptr;
		if (!obj)
			return;
		m.x = obj->getPosition()->x;
		m.y = obj->getPosition()->y;
		m.eyes = s_masks[m.side];
		ThePartitionManager->doShroudReveal(m.x, m.y, MARK_SIGHT, m.eyes);
		m.sees = TRUE;
	}

	void launch( Int side )
	{
		Strike& s = s_strikes[side];
		s.charge = 0;
		s.until = s.agrees = 0;
		s.missiles = MISSILES;
		s.next = TheGameLogic->getFrame() + LAUNCH_DELAY;
		if (UASelfTest_on())
			fprintf(stderr, "[COALITION] strike of side %d at %.0f %.0f, frame %u\n", side, s.where.x, s.where.y, TheGameLogic->getFrame());
		// "Joint strike! The missiles are flying" / "The enemy launches a joint strike!"
		say(side, UAFEED_GOOD, UnicodeString(UA_T(L"\u0421\u043f\u0456\u043b\u044c\u043d\u0438\u0439 \u0443\u0434\u0430\u0440! \u0420\u0430\u043a\u0435\u0442\u0438 \u043b\u0435\u0442\u044f\u0442\u044c", L"Joint strike! Missiles away")),
			UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u0437\u0430\u0432\u0434\u0430\u0454 \u0441\u043f\u0456\u043b\u044c\u043d\u043e\u0433\u043e \u0443\u0434\u0430\u0440\u0443!", L"The enemy launches a joint strike!"));
	}

	/// One missile rises from the roof of this building. A building without a launch bone cannot fire the weapon itself:
	/// the missile would leave it level with the ground and blow up in the own base.
	void rise( const WeaponTemplate *weapon, const Object *home, const Coord3D& target )
	{
		Object *missile = TheThingFactory->newObject(weapon->getProjectileTemplate(), home->getControllingPlayer()->getDefaultTeam());
		if (!missile)
			return;
		missile->setProducer(home);
		if (SpecialPowerCompletionDie *die = missile->findSpecialPowerCompletionDie())
			die->setCreator(INVALID_ID);		// no special power waits for it
		Coord3D start = *home->getPosition();
		start.z += home->getGeometryInfo().getMaxHeightAbovePosition() + 12.0f;
		Matrix3D up(true);
		up.buildTransformMatrix(Vector3(start.x, start.y, start.z), Vector3(0.0f, 0.0f, 1.0f));
		missile->setTransformMatrix(&up);
		if (missile->getDrawable())
			missile->getDrawable()->setDrawableHidden(false);
		for (BehaviorModule **u = missile->getBehaviorModules(); *u; ++u)
			if (ProjectileUpdateInterface *flight = (*u)->getProjectileUpdateInterface())
			{
				flight->projectileFireAtObjectOrPosition(nullptr, &target, weapon, weapon->getProjectileExhaust(LEVEL_REGULAR));
				break;
			}
		FXList::doFXPos(weapon->getFireFX(LEVEL_REGULAR), &start, &up);
		AudioEventRTS sound = weapon->getFireSound();
		sound.setPosition(&start);
		TheAudio->addAudioEvent(&sound);
		if (UASelfTest_on())
		{
			const Flying f = { missile->getID(), start };
			s_flying.push_back(f);
			fprintf(stderr, "[COALITION] missile from %.0f %.0f %.0f, frame %u\n", start.x, start.y, start.z, TheGameLogic->getFrame());
		}
	}

	void shoot( Int side )
	{
		Strike& s = s_strikes[side];
		const WeaponTemplate *weapon = TheWeaponStore->findWeaponTemplate(LAUNCHER);
		// from the base of who asked, else of a friend
		const Object *source = playerAt(s.asker) ? homeOf(playerAt(s.asker)) : nullptr;
		for (Int i = 0; !source && i < ThePlayerList->getPlayerCount(); ++i)
			if (UAHud_side(ThePlayerList->getNthPlayer(i)) == side)
				source = homeOf(ThePlayerList->getNthPlayer(i));
		if (weapon && weapon->getProjectileTemplate() && source)
		{
			static const Real SPREAD[MISSILES][2] = { { 0.0f, 0.0f }, { 32.0f, 14.0f }, { -30.0f, 18.0f }, { 4.0f, -34.0f } };
			Coord3D target = s.where;
			target.x += SPREAD[MISSILES - s.missiles][0];
			target.y += SPREAD[MISSILES - s.missiles][1];
			target.z = TheTerrainLogic->getGroundHeight(target.x, target.y);
			rise(weapon, source, target);
		}
		else if (UASelfTest_on())
			fprintf(stderr, "[COALITION] strike without %s\n", weapon ? "a base" : "a weapon");
		--s.missiles;
		s.next = TheGameLogic->getFrame() + BETWEEN;
	}

	/// self-test: where the missiles come down
	void watchFlying()
	{
		for (size_t i = 0; i < s_flying.size();)
		{
			const Object *missile = TheGameLogic->findObjectByID(s_flying[i].id);
			if (missile && !missile->isEffectivelyDead())
			{
				s_flying[i].at = *missile->getPosition();
				++i;
				continue;
			}
			fprintf(stderr, "[COALITION] missile down near %.0f %.0f %.0f, frame %u\n", s_flying[i].at.x, s_flying[i].at.y, s_flying[i].at.z, TheGameLogic->getFrame());
			s_flying.erase(s_flying.begin() + i);
		}
	}

	Bool isWaiting( const Strike& s ) { return s.until != 0; }

	void send( Player *player, Player *to, Int which )
	{
		if (!to || !UACoalition_canSend(player, to, which))
			return;
		const ThingTemplate *thing = UACoalition_item(player, which);
		Delivery d;
		d.from = player->getPlayerIndex();
		d.to = to->getPlayerIndex();
		d.thing = thing;
		d.paid = thing->calcCostToBuild(player);
		d.due = TheGameLogic->getFrame() + ROAD;
		player->getMoney()->withdraw(d.paid);
		s_deliveries.push_back(d);
		if (player->isLocalPlayer())
		{
			UnicodeString t;		// "Sent to %ls: %ls"
			t.format(UA_T(L"\u041d\u0430\u0434\u0456\u0441\u043b\u0430\u043d\u043e \u0434\u043b\u044f %ls: %ls", L"Sent to %ls: %ls"), UACoalition_name(to).str(), thing->getDisplayName().str());
			UAFeed_say(UAFEED_NOTE, TRUE, t);
		}
	}

	void mark( Player *player, Int side, Object *target )
	{
		Mark& m = s_marks[player->getPlayerIndex()];
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (frame < m.again || !UACoalition_canMark(player, target))
			return;
		look(m, FALSE);
		m.id = target->getID();
		m.side = side;
		m.until = frame + MARKED;
		m.again = frame + MARK_AGAIN;
		look(m, TRUE);
		if (UASelfTest_on())
			fprintf(stderr, "[COALITION] player %d marks %s, frame %u\n", player->getPlayerIndex(), target->getTemplate()->getName().str(), frame);
		// "%ls marked a target: hit it, the damage is higher"
		say(side, UAFEED_NOTE, named(UA_T(L"%ls: \u0446\u0456\u043b\u044c \u043f\u043e\u0437\u043d\u0430\u0447\u0435\u043d\u043e, \u0431\u0438\u0439\u0442\u0435 \u0440\u0430\u0437\u043e\u043c!", L"%ls: target marked, hit it together!"), player));
		if (TheRadar && UAHud_side(ThePlayerList->getLocalPlayer()) == side)
			TheRadar->createEvent(target->getPosition(), RADAR_EVENT_INFORMATION, 6.0f);
	}

	/// a bot shows its friends the dearest enemy thing next to one of their machines
	void botMarks( Player *player, Int side )
	{
		struct Target { Object *obj; Int worth; };
		std::vector<Target> targets;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			const Player *owner = obj->getControllingPlayer();
			const Int worth = owner && UAHud_side(owner) == 3 - side ? obj->getTemplate()->calcCostToBuild(owner) : 0;
			if (worth >= BOT_MARKS_FROM && UACoalition_canMark(player, obj))
				targets.push_back(Target{ obj, worth });
		}
		std::sort(targets.begin(), targets.end(), []( const Target& a, const Target& b ) { return a.worth != b.worth ? a.worth > b.worth : a.obj->getID() < b.obj->getID(); });
		for (size_t i = 0; i < targets.size() && i < 8; ++i)
			for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				const Player *owner = obj->getControllingPlayer();
				if (!owner || owner == player || !obj->isKindOf(KINDOF_VEHICLE) || !obj->isKindOf(KINDOF_CAN_ATTACK) || obj->isEffectivelyDead() || UAHud_side(owner) != side)
					continue;
				const Real dx = obj->getPosition()->x - targets[i].obj->getPosition()->x, dy = obj->getPosition()->y - targets[i].obj->getPosition()->y;
				if (dx * dx + dy * dy > BOT_MARKS_NEAR * BOT_MARKS_NEAR)
					continue;
				mark(player, side, targets[i].obj);
				return;
			}
	}

	void ask( Player *player, Int side, const Coord3D& where )
	{
		Strike& s = s_strikes[side];
		if (s.charge < FULL || isWaiting(s) || s.missiles > 0)
			return;
		Region3D world;
		TheTerrainLogic->getExtent(&world);
		if (!(where.x >= world.lo.x && where.x <= world.hi.x && where.y >= world.lo.y && where.y <= world.hi.y))
			return;
		s.where = where;
		s.where.z = TheTerrainLogic->getGroundHeight(where.x, where.y);
		s.asker = player->getPlayerIndex();
		Player *others[UACOALITION_FRIENDS];
		const Int n = UACoalition_friends(player, others);
		if (n == 0)
		{
			launch(side);
			return;
		}
		const UnsignedInt frame = TheGameLogic->getFrame();
		s.until = frame + ASK_LASTS;
		s.agrees = 0;
		for (Int i = 0; i < n; ++i)
			if (others[i]->getPlayerType() == PLAYER_COMPUTER)
				s.agrees = frame + BOT_AGREES;
		say(side, UAFEED_NOTE, named(UA_T(L"%ls \u043f\u0440\u043e\u043f\u043e\u043d\u0443\u0454 \u0441\u043f\u0456\u043b\u044c\u043d\u0438\u0439 \u0443\u0434\u0430\u0440", L"%ls proposes a joint strike"), player));		// "%ls offers a joint strike"
		if (TheRadar && UAHud_side(ThePlayerList->getLocalPlayer()) == side)
			TheRadar->createEvent(&s.where, RADAR_EVENT_INFORMATION, 6.0f);
	}
}

//-------------------------------------------------------------------------------------------------
void UACoalition_order( Player *player, Int order, Int a, Int b, const Coord3D& where )
{
	if (!UACoalition_on(player))
		return;
	const Int side = UAHud_side(player);
	switch (order)
	{
		case UACOALITION_SEND:
			send(player, playerAt(a), b);
			UAGuide_sent(player);
			break;
		case UACOALITION_MARK:
			mark(player, side, TheGameLogic->findObjectByID((ObjectID)a));
			break;
		case UACOALITION_ASK:
			ask(player, side, where);
			break;
		case UACOALITION_AGREE:
			if (isWaiting(s_strikes[side]) && s_strikes[side].asker != player->getPlayerIndex())
				launch(side);
			break;
		case UACOALITION_SIGNAL:
			if (a >= 0 && a < UASIGNAL_COUNT && UACoalition_signalWait(player) == 0)
			{
				UnsignedInt *last = s_signals[player->getPlayerIndex()];
				for (Int i = SIGNALS - 1; i > 0; --i)
					last[i] = last[i - 1];
				last[0] = TheGameLogic->getFrame();
				UASignal_show(player, a, where);
			}
			break;
		case UACOALITION_LOOK:
			UASkin_set(player, a);
			break;
	}
}

//-------------------------------------------------------------------------------------------------
void UACoalition_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0;
	const Bool jumped = frame != s_last + 1;		// another match or a loaded one; what is on the way is not saved
	s_last = frame;
	if (frame < 5 || jumped)
	{
		s_deliveries.clear();
		s_flying.clear();
		for (Mark& m : s_marks)
			m = Mark();
		for (Strike& s : s_strikes)
			s = Strike();
		memset(s_signals, 0, sizeof(s_signals));
		UASignal_reset();
		return;
	}
	if (!ThePlayerList)
		return;
	if (frame % SECOND == 5)		// the map tells the sides in its first seconds
	{
		for (PlayerMaskType& mask : s_masks)
			mask = PLAYERMASK_NONE;
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			if (const Int side = UAHud_side(ThePlayerList->getNthPlayer(i)))
				s_masks[side] |= ThePlayerList->getNthPlayer(i)->getPlayerMask();
		lookForFactories();
	}

	for (size_t i = 0; i < s_deliveries.size();)
	{
		if (frame < s_deliveries[i].due)
		{
			++i;
			continue;
		}
		const Delivery d = s_deliveries[i];
		s_deliveries.erase(s_deliveries.begin() + i);
		arrive(d);
	}

	watchFlying();

	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		if (frame % BOT_MARKS == 60 * SECOND + (UnsignedInt)i * 8 * SECOND)
		{
			Player *p = ThePlayerList->getNthPlayer(i);
			if (p && p->getPlayerType() == PLAYER_COMPUTER && UACoalition_on(p))
				botMarks(p, UAHud_side(p));
		}

	for (Mark& m : s_marks)
	{
		if (m.until == 0)
			continue;
		const Object *target = TheGameLogic->findObjectByID(m.id);
		if (frame >= m.until || !target || target->isEffectivelyDead())
		{
			look(m, FALSE);
			m.until = 0;
		}
		else if (frame % MARK_LOOK == 0 && (target->getPosition()->x != m.x || target->getPosition()->y != m.y))
			look(m, TRUE);
	}

	for (Int side = 1; side <= 2; ++side)
	{
		Strike& s = s_strikes[side];
		if (s_masks[side] == PLAYERMASK_NONE)
			continue;
		if (isWaiting(s))
		{
			const Player *asker = playerAt(s.asker);
			if (s.agrees != 0 && frame >= s.agrees)
				launch(side);
			else if (frame >= s.until || !asker || !asker->isPlayerActive())
			{
				s.until = s.agrees = 0;
				// "Nobody agreed to the joint strike"
				say(side, UAFEED_NOTE, UnicodeString(UA_T(L"\u0421\u043f\u0456\u043b\u044c\u043d\u0438\u0439 \u0443\u0434\u0430\u0440 \u043d\u0456\u0445\u0442\u043e \u043d\u0435 \u043f\u0456\u0434\u0442\u0440\u0438\u043c\u0430\u0432", L"Nobody backed the joint strike")));
			}
		}
		else if (s.missiles > 0)
		{
			if (frame >= s.next)
				shoot(side);
		}
		else if (s.charge < FULL && ++s.charge >= FULL)
			// "The joint strike is ready"
			say(side, UAFEED_GOOD, UnicodeString(UA_T(L"\u0421\u043f\u0456\u043b\u044c\u043d\u0438\u0439 \u0443\u0434\u0430\u0440 \u0433\u043e\u0442\u043e\u0432\u0438\u0439: \u043a\u043d\u043e\u043f\u043a\u0430 \u00ab\u0428\u0442\u0430\u0431\u00bb", L"Joint strike ready: the \"HQ\" button")));
	}
}

//-------------------------------------------------------------------------------------------------
Real UACoalition_damage( const Object *victim, const DamageInfoInput& in, Real amount )
{
	if (amount <= 0.0f || in.m_damageType == DAMAGE_HEALING)
		return amount;
	for (const Mark& m : s_marks)
	{
		if (m.until == 0 || m.id != victim->getID())
			continue;
		PlayerMaskType from = in.m_sourcePlayerMask;
		if (from == PLAYERMASK_NONE)
		{
			const Object *source = TheGameLogic->findObjectByID(in.m_sourceID);
			if (source && source->getControllingPlayer())
				from = source->getControllingPlayer()->getPlayerMask();
		}
		if ((from & s_masks[m.side]) != 0)
			return amount * MARK_BONUS;			// two marks do not add up
	}
	return amount;
}

//-------------------------------------------------------------------------------------------------
void UACoalition_killed( const Player *killer, const Object *victim )
{
	const Player *owner = victim ? victim->getControllingPlayer() : nullptr;
	const Int side = killer ? UAHud_side(killer) : 0;
	if (side == 0 || !owner || UAHud_side(owner) != 3 - side)
		return;															// creeps of the lanes do not count
	Strike& s = s_strikes[side];
	if (s.charge < FULL && !isWaiting(s) && s.missiles == 0)
		s.charge = min(FULL - 1, s.charge + max(0, victim->getTemplate()->calcCostToBuild(owner)) * KILL_POINTS / 1000);
}

//-------------------------------------------------------------------------------------------------
Bool UACoalition_on( const Player *player ) { return player && player->isPlayerActive() && UAHud_side(player) != 0; }

UnicodeString UACoalition_name( const Player *player )
{
	const PlayerTemplate *army = player->getPlayerTemplate();
	if (player->getPlayerType() != PLAYER_COMPUTER || !army)
		return const_cast<Player *>(player)->getPlayerDisplayName();
	const UAArmy *ours = UAArmies_find(army);
	if (ours && ours->label)
		return UnicodeString(ours->label);
	AsciiString label;		// the same text as in the lobby
	label.format("SIDE:%s", army->getSide().str());
	return TheGameText->fetch(label);
}

Int UACoalition_friends( const Player *player, Player *out[UACOALITION_FRIENDS] )
{
	const Int side = UAHud_side(player);
	Int n = 0;
	for (Int i = 0; side != 0 && n < UACOALITION_FRIENDS && i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (p && p != player && p->isPlayerActive() && UAHud_side(p) == side)
			out[n++] = p;
	}
	return n;
}

const ThingTemplate *UACoalition_item( const Player *player, Int which )
{
	if (!player || !player->getPlayerTemplate() || which < 0 || which >= UACOALITION_ITEMS)
		return nullptr;
	for (const Goods& g : GOODS)
		if (player->getPlayerTemplate()->getSide().compareNoCase(g.army) == 0)
			return TheThingFactory->findTemplate(g.things[which], FALSE);
	return nullptr;
}

Bool UACoalition_canMake( const Player *player, Int which )
{
	const ThingTemplate *thing = UACoalition_item(player, which);
	return thing && s_factory[player->getPlayerIndex()][which] && player->canBuild(thing);
}

Bool UACoalition_canSend( Player *player, const Player *to, Int which )
{
	const ThingTemplate *thing = UACoalition_item(player, which);
	if (!thing || !to || to == player || !UACoalition_on(player) || !UACoalition_on(to) || UAHud_side(player) != UAHud_side(to) || !UACoalition_canMake(player, which))
		return FALSE;
	size_t onTheWay = 0;
	for (const Delivery& d : s_deliveries)
		onTheWay += d.from == player->getPlayerIndex();
	return onTheWay < MOST_ORDERS && (Int)player->getMoney()->countMoney() >= thing->calcCostToBuild(player);
}

Bool UACoalition_canMark( const Player *player, const Object *target )
{
	if (!target || !UACoalition_on(player) || target->isEffectivelyDead() || target->isDestroyed() || UAHud_sideOfObject(target) != 3 - UAHud_side(player))
		return FALSE;
	// not a missile or a shell on its way
	if (!target->isKindOf(KINDOF_INFANTRY) && !target->isKindOf(KINDOF_VEHICLE) && !target->isKindOf(KINDOF_AIRCRAFT) && !target->isKindOf(KINDOF_STRUCTURE))
		return FALSE;
	return target->getShroudedStatus(player->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR
		&& (!target->testStatus(OBJECT_STATUS_STEALTHED) || target->testStatus(OBJECT_STATUS_DETECTED));
}

Bool UACoalition_hasMarked( const Player *player, const Object *target )
{
	const Mark& m = s_marks[player->getPlayerIndex()];
	return m.until != 0 && m.id == target->getID();
}

Int UACoalition_markWait( const Player *player )
{
	const UnsignedInt again = player ? s_marks[player->getPlayerIndex()].again : 0, frame = TheGameLogic->getFrame();
	return again > frame ? (Int)(again - frame) : 0;
}

Int UACoalition_signalWait( const Player *player )
{
	if (!player)
		return 0;
	const UnsignedInt *last = s_signals[player->getPlayerIndex()], frame = TheGameLogic->getFrame();
	const Int gap = last[0] != 0 ? (Int)(last[0] + SIGNAL_GAP) - (Int)frame : 0;
	const Int full = last[SIGNALS - 1] != 0 ? (Int)(last[SIGNALS - 1] + SIGNALS_IN) - (Int)frame : 0;
	return max(0, max(gap, full));
}

Real UACoalition_charge( const Player *player ) { return (Real)s_strikes[UAHud_side(player)].charge / FULL; }
Int UACoalition_chargeLeft( const Player *player ) { return FULL - s_strikes[UAHud_side(player)].charge; }

const Player *UACoalition_asks( Int side, Coord3D *where )
{
	if (side < 1 || side > 2 || !isWaiting(s_strikes[side]))
		return nullptr;
	if (where)
		*where = s_strikes[side].where;
	return playerAt(s_strikes[side].asker);
}

Int UACoalition_marks( Int side, UACoalitionMark out[UACOALITION_FRIENDS + 1] )
{
	Int n = 0;
	for (const Mark& m : s_marks)
	{
		const Object *obj = side != 0 && m.until != 0 && m.side == side && n <= UACOALITION_FRIENDS ? TheGameLogic->findObjectByID(m.id) : nullptr;
		if (obj)
			out[n++] = UACoalitionMark{ obj, (Int)(m.until - TheGameLogic->getFrame()) };
	}
	return n;
}

void UACoalition_fill( Int side )
{
	if (side == 1 || side == 2)
		s_strikes[side].charge = FULL;
}
