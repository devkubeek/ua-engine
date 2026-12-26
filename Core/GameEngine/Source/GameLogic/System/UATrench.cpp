// UA build, Rubizh map: trenches that change hands, see UATrench.h.
// Game logic: runs the same way on every computer.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Scripts.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UATrench.h"

namespace
{
	enum { SIDES = 2, LANES = 3, DEEP = 3, PLACES = SIDES * LANES * DEEP };
	const Int SECOND = LOGICFRAMES_PER_SECOND, MINUTE = 60 * SECOND;
	const Int TAKE = UATRENCH_TAKE, TAKE_BACK = UATRENCH_TAKE_BACK;
	const Int PAY_OWN = 60, PAY_TAKEN = 20, PRIZE_BACK = 300;
	const UnsignedInt PRIZE_AGAIN = 3 * MINUTE;					///< the same trench brings the prize not more often
	const Real ENEMY_NEAR = 190.0f;											///< an enemy on the ground as near as this stops the work
	const Real HEALTH = 0.5f;														///< of a trench that rises again

	struct Place
	{
		Bool known;
		const ThingTemplate *kind;
		Real angle, health;
		Int done[SIDES + 1];						///< seconds of work of each side
		UnsignedInt prizeAt;						///< from this frame on taking it back brings money again
	};
	Place s_places[PLACES];
	UATrenchPlace s_shown[PLACES];		///< what the others may know about them
	UnsignedInt s_looked = 0;

	Int sideOf( Int place ) { return place / (LANES * DEEP) + 1; }
	Int laneOf( Int place ) { return place / DEEP % LANES; }
	Int across( Int lane ) { return lane == 0 ? 0 : LANES - lane; }		///< each side counts the roads from its own base

	AsciiString nameOf( Int place )
	{
		AsciiString name;
		name.format("Rz%cL%d%d", sideOf(place) == 1 ? 'W' : 'E', laneOf(place), place % DEEP);
		return name;
	}

	Real away2( const Coord3D& a, const Coord3D& b ) { return sqr(a.x - b.x) + sqr(a.y - b.y); }

	/// the scripts of the map paid 25 $ to the first side as long as the name stood; now the engine pays
	void stopScripts( Int place )
	{
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			AsciiString name;
			name.format("Rubizh pay %s player%d", nameOf(place).str(), i);
			TheScriptEngine->uaEnableScript(name, FALSE);
		}
	}

	/// a gun crew that the map sends in a late match belongs to the first side
	void crewScript( Int place, Bool on )
	{
		AsciiString name;
		name.format("Rubizh crew %s", nameOf(place).str());
		TheScriptEngine->uaEnableScript(name, on);
	}

	void payAll( Int side, Int money, const WideChar *text )
	{
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player *p = ThePlayerList->getNthPlayer(i);
			if (UAHud_side(p) != side || !p->isPlayerActive())
				continue;
			p->getMoney()->deposit(money, FALSE, FALSE);
			if (text && p->isLocalPlayer())
			{
				UnicodeString t;
				t.format(text, money);
				UAFeed_say(UAFEED_MONEY, FALSE, t);
			}
		}
	}

	void look()
	{
		for (Int i = 0; i < PLACES; ++i)
		{
			Place& p = s_places[i];
			UATrenchPlace& shown = s_shown[i];
			Object *trench = TheScriptEngine->getUnitNamed(nameOf(i));
			shown.first = sideOf(i);
			shown.holder = trench && !trench->isEffectivelyDead() ? UAHud_sideOfObject(trench) : 0;
			if (!trench || p.known)
				continue;
			p.known = TRUE;
			p.kind = trench->getTemplate();
			p.angle = trench->getOrientation();
			p.health = trench->getBodyModule()->getMaxHealth();
			shown.at = *trench->getPosition();
			stopScripts(i);
			if (UASelfTest_on())
				fprintf(stderr, "[TRENCH] %s at %.0f %.0f, looks %.2f\n", nameOf(i).str(), shown.at.x, shown.at.y, p.angle);
		}
	}

	/// a loaded match may have lost a trench before this file saw it: its place is a waypoint, the rest is as with its neighbour
	void remember()
	{
		for (Int i = 0; i < PLACES; ++i)
		{
			if (s_places[i].known)
				continue;
			AsciiString way;
			way.format("Vis%s", nameOf(i).str());
			const Waypoint *w = TheTerrainLogic->getWaypointByName(way);
			for (Int k = 0; w && k < PLACES && !s_places[i].known; ++k)
				if (s_places[k].known && sideOf(k) == sideOf(i))
				{
					s_places[i] = s_places[k];
					s_shown[i].at = *w->getLocation();
					stopScripts(i);
				}
		}
	}

	/// they stand where it will rise: a few steps out, still near enough
	void stepOut( const Coord3D& at, Int side )
	{
		const Real STEPS = 70.0f;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			AIUpdateInterface *ai = obj->getAIUpdateInterface();
			if (!ai || !obj->isMobile() || obj->isKindOf(KINDOF_AIRCRAFT) || obj->isContained() || obj->isEffectivelyDead() || UAHud_sideOfObject(obj) != side)
				continue;
			const Real d2 = away2(*obj->getPosition(), at);
			if (d2 >= sqr(STEPS - 14.0f))
				continue;
			Coord2D way;
			way.x = obj->getPosition()->x - at.x;
			way.y = obj->getPosition()->y - at.y;
			if (d2 < 1.0f)
			{
				way.x = 1.0f + (Int)obj->getID() % 3;
				way.y = (Int)obj->getID() % 5 - 2.0f;
			}
			way.normalize();
			Coord3D to;
			to.set(at.x + way.x * STEPS, at.y + way.y * STEPS, 0.0f);
			to.z = TheTerrainLogic->getGroundHeight(to.x, to.y);
			ai->aiMoveToPosition(&to, CMD_FROM_AI);
		}
	}

	void rise( Int place, Int side )
	{
		Place& p = s_places[place];
		const Coord3D at = s_shown[place].at;
		const Bool back = side == sideOf(place);
		AsciiString team;
		team.format("teamC%c%d", side == 1 ? 'W' : 'E', back ? laneOf(place) : across(laneOf(place)));
		Team *owner = TheTeamFactory->findTeam(team);
		if (!owner)
			return;
		Object *trench = TheThingFactory->newObject(p.kind, owner);
		if (!trench)
			return;
		trench->setName(nameOf(place));
		trench->setPosition(&at);
		trench->setOrientation(back ? p.angle : normalizeAngle(p.angle + PI));		// it looks at the enemy
		BodyModuleInterface *body = trench->getBodyModule();
		body->setMaxHealth(p.health, FULLY_HEAL);
		body->internalChangeHealth(-p.health * (1.0f - HEALTH));
		TheAI->pathfinder()->addObjectToPathfindMap(trench);
		TheScriptEngine->addObjectToCache(trench);
		crewScript(place, back);
		s_shown[place].holder = side;

		const UnsignedInt frame = TheGameLogic->getFrame();
		const Bool prize = back && frame >= p.prizeAt;
		if (prize)
		{
			p.prizeAt = frame + PRIZE_AGAIN;
			payAll(side, PRIZE_BACK, UA_T(L"+%d $ \u0437\u0430 \u043f\u043e\u0432\u0435\u0440\u043d\u0443\u0442\u0438\u0439 \u043e\u043a\u043e\u043f", L"+%d $ for the trench taken back"));
		}
		const Int mine = UAHud_side(ThePlayerList->getLocalPlayer());
		if (mine != 0)
			UAFeed_say(side == mine ? UAFEED_GOOD : UAFEED_BAD, TRUE, UnicodeString(side == mine
				? back ? UA_T(L"\u041c\u0438 \u043f\u043e\u0432\u0435\u0440\u043d\u0443\u043b\u0438 \u0441\u0432\u0456\u0439 \u043e\u043a\u043e\u043f", L"We took our trench back") : UA_T(L"\u041e\u043a\u043e\u043f \u0432\u043e\u0440\u043e\u0433\u0430 \u0442\u0435\u043f\u0435\u0440 \u043d\u0430\u0448", L"The enemy trench is ours now")
				: back ? UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u043f\u043e\u0432\u0435\u0440\u043d\u0443\u0432 \u0441\u0432\u0456\u0439 \u043e\u043a\u043e\u043f", L"The enemy took its trench back") : UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u0437\u0430\u0431\u0440\u0430\u0432 \u043d\u0430\u0448 \u043e\u043a\u043e\u043f", L"The enemy took our trench")));
		if (UASelfTest_on())
			fprintf(stderr, "[TRENCH] %s rises for side %d%s, frame %u\n", nameOf(place).str(), side, prize ? " with a prize" : "", frame);
	}

	/// once a second
	void work()
	{
		Bool men[PLACES][SIDES + 1] = {}, foes[PLACES][SIDES + 1] = {}, any = FALSE;
		for (Int i = 0; i < PLACES; ++i)
			any = any || (s_places[i].known && s_shown[i].holder == 0);
		if (!any)
			return;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			const Bool man = obj->isKindOf(KINDOF_INFANTRY);
			if ((!man && !obj->isKindOf(KINDOF_VEHICLE)) || obj->isKindOf(KINDOF_AIRCRAFT) || obj->isKindOf(KINDOF_DRONE) || obj->isEffectivelyDead() || obj->isContained())
				continue;
			const Int side = UAHud_sideOfObject(obj);
			if (side == 0)
				continue;
			const Bool takes = man && UAHud_side(obj->getControllingPlayer()) == side;		// the waves only fight
			for (Int i = 0; i < PLACES; ++i)
				if (s_places[i].known && s_shown[i].holder == 0)
				{
					const Real d2 = away2(*obj->getPosition(), s_shown[i].at);
					foes[i][side] = foes[i][side] || (d2 < sqr(ENEMY_NEAR) && obj->isKindOf(KINDOF_CAN_ATTACK));
					men[i][side] = men[i][side] || (takes && d2 < sqr(UATRENCH_REACH));
				}
		}
		for (Int i = 0; i < PLACES; ++i)
		{
			Place& p = s_places[i];
			s_shown[i].taker = 0;
			if (!p.known || s_shown[i].holder != 0)
			{
				p.done[1] = p.done[2] = 0;
				continue;
			}
			for (Int side = 1; side <= SIDES; ++side)
			{
				const Int need = side == sideOf(i) ? TAKE_BACK : TAKE;
				if (!men[i][side])
				{
					p.done[side] = max(0, p.done[side] - 1);
					continue;
				}
				s_shown[i].taker = side;
				s_shown[i].done = (Real)p.done[side] / need;
				s_shown[i].left = need - p.done[side];
				s_shown[i].blocked = foes[i][3 - side] ? TRUE : FALSE;
				if (foes[i][3 - side])
					continue;								// it waits until the place is quiet
				++p.done[side];
				s_shown[i].done = (Real)p.done[side] / need;
				s_shown[i].left = need - p.done[side];
				if (p.done[side] == need - 2)
					stepOut(s_shown[i].at, side);
				if (p.done[side] >= need)
				{
					p.done[1] = p.done[2] = 0;
					s_shown[i].taker = 0;
					rise(i, side);
					break;
				}
			}
		}
	}
}

void UATrench_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame % SECOND != 13)
		return;
	const Bool fresh = frame != s_looked + SECOND;			// a new match or a loaded one
	s_looked = frame;
	if (fresh)
	{
		memset(s_places, 0, sizeof(s_places));
		memset(s_shown, 0, sizeof(s_shown));
	}
	look();
	if (fresh)
		remember();
	if (frame < UATRENCH_LAST)
		work();
	else if (frame < UATRENCH_LAST + SECOND && s_places[0].known)
	{
		for (UATrenchPlace& p : s_shown)
			p.taker = 0;
	}
	if (frame % MINUTE != 13 || frame < MINUTE)
		return;
	Int pay[SIDES + 1] = {};
	for (Int i = 0; i < PLACES; ++i)
		if (s_places[i].known && s_shown[i].holder != 0)
			pay[s_shown[i].holder] += s_shown[i].holder == sideOf(i) ? PAY_OWN : PAY_TAKEN;
	for (Int side = 1; side <= SIDES; ++side)
		if (pay[side] > 0)
			payAll(side, pay[side], nullptr);
}

Bool UATrench_holds( const Object *trench )
{
	return trench && UAHud_sideOfObject(trench) == (trench->getName().str()[2] == 'W' ? 1 : 2);
}

Int UATrench_circles( UAFieldCircle out[], Real done[], Int most )
{
	Int n = 0;
	for (Int i = 0; i < PLACES && n < most; ++i)
		if (s_places[i].known && s_shown[i].taker != 0)
		{
			done[n] = s_shown[i].done;
			out[n++] = UAFieldCircle{ s_shown[i].at, UATRENCH_REACH, s_shown[i].taker };
		}
	return n;
}

Int UATrench_places( const UATrenchPlace **out )
{
	*out = s_shown;
	return s_places[0].known && TheGameLogic->getFrame() < UATRENCH_LAST ? PLACES : 0;
}
