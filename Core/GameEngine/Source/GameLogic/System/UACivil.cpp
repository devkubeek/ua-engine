// UA build: the people of the small town and the village on the Rubizh map.
// Everybody belongs to a shelter (UA_TwCellar). In quiet times they walk from door to door, stand and talk, stay at home for a while.
// When a machine drives or something flies close by, they run to the shelter and wait there until it is quiet again.
// Nobody can shoot at them, hurt them or be stopped by them. Game logic: runs the same way on every computer.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/UACivil.h"

namespace
{
	enum { MAX_PEOPLE = 32, PER_SHELTER = 4, MAX_DOORS = 80, MAX_THREATS = 400, KINDS = 5, THINK = 10, START = 20 };
	const Real NEAR_GROUND = 190.0f, NEAR_AIR = 260.0f, HOME = 520.0f, REACHED = 20.0f;
	enum State { WALK, STAND, INDOORS, RUN, SHELTER };

	struct Person { ObjectID id; State state; UnsignedInt until, asked; Coord3D shelter, goal, seen; Bool enters; Int stood, tries; };	// seen, stood: how long he has been on one spot
	struct Place { Coord3D pos; Bool home; };

	Person s_people[MAX_PEOPLE];
	Place s_doors[MAX_DOORS];
	Coord3D s_threats[MAX_THREATS];
	Real s_threatNear[MAX_THREATS];
	Int s_peopleCount = 0, s_doorCount = 0, s_threatCount = 0;
	UnsignedInt s_last = 0;

	Real flat2( const Coord3D& a, const Coord3D& b ) { return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y); }

	Bool named( const Object *obj, const char *prefix )
	{
		return obj->getTemplate() && strncmp(obj->getTemplate()->getName().str(), prefix, strlen(prefix)) == 0;
	}

	/// houses, shops and the church; the works, tanks and towers are nobody's goal
	Bool isDoor( const Object *obj )
	{
		static const char *const DOORS[] = { "UA_TwBlock", "UA_TwTower", "UA_TwOld", "UA_TwShop", "UA_TwFood", "UA_TwPharm", "UA_TwPost", "UA_TwHall", "UA_TwGas", "UA_TwHut", "UA_TwChurch" };
		for (const char *door : DOORS)
			if (named(obj, door))
				return TRUE;
		return FALSE;
	}

	/// the ground in front of a house or a shelter
	Coord3D before( const Object *obj, Real more )
	{
		Coord3D p = *obj->getPosition();
		const Real d = obj->getGeometryInfo().getMajorRadius() + more, a = obj->getOrientation();
		p.x += Cos(a) * d;
		p.y += Sin(a) * d;
		return p;
	}

	void hide( Object *obj, Bool yes )
	{
		obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_MASKED), yes);
		if (obj->getDrawable())
			obj->getDrawable()->setDrawableHidden(yes);
	}

	void go( Person& p, Object *obj, const Coord3D& where, Bool run )
	{
		AIUpdateInterface *ai = obj->getAIUpdateInterface();
		if (!ai)
			return;
		p.goal = where;
		p.asked = TheGameLogic->getFrame();
		p.stood = 0;
		ai->chooseLocomotorSet(run ? LOCOMOTORSET_PANIC : LOCOMOTORSET_NORMAL);
		if (run)
			obj->setModelConditionState(MODELCONDITION_PANICKING);
		else
			obj->clearModelConditionState(MODELCONDITION_PANICKING);
		ai->aiMoveToPosition(&p.goal, CMD_FROM_AI);
	}

	/// another door not far from the own shelter
	void stroll( Person& p, Object *obj )
	{
		Int doors[MAX_DOORS], n = 0;
		for (Int i = 0; i < s_doorCount; ++i)
		{
			const Real d = flat2(s_doors[i].pos, *obj->getPosition());
			if (flat2(s_doors[i].pos, p.shelter) < HOME * HOME && d > 40.0f * 40.0f)
				doors[n++] = i;
		}
		Coord3D to = p.shelter;
		p.enters = FALSE;
		if (n > 0)
		{
			const Place& door = s_doors[doors[GameLogicRandomValue(0, n - 1)]];
			to = door.pos;
			p.enters = door.home && GameLogicRandomValue(0, 99) < 55;
		}
		if (!p.enters)
		{
			to.x += GameLogicRandomValueReal(-16.0f, 16.0f);
			to.y += GameLogicRandomValueReal(-16.0f, 16.0f);
		}
		p.state = WALK;
		go(p, obj, to, FALSE);
	}

	void settle()
	{
		s_peopleCount = s_doorCount = 0;
		Object *shelters[MAX_PEOPLE];
		Int count = 0;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!named(obj, "UA_Tw"))
				continue;
			if (named(obj, "UA_TwCellar"))
			{
				if (count < MAX_PEOPLE)
					shelters[count++] = obj;
			}
			else if (s_doorCount < MAX_DOORS && isDoor(obj))
			{
				s_doors[s_doorCount].pos = before(obj, 13.0f);
				s_doors[s_doorCount++].home = named(obj, "UA_TwBlock") || named(obj, "UA_TwHut") || named(obj, "UA_TwOld") || named(obj, "UA_TwTower") || named(obj, "UA_TwShop") || named(obj, "UA_TwFood");
			}
		}
		for (Int i = 0; i < count; ++i)
			for (Int k = 0; k < PER_SHELTER && s_peopleCount < MAX_PEOPLE; ++k)
			{
				AsciiString name;
				name.format("UA_TwMan%d", 1 + (i * PER_SHELTER + k * 2 + i) % KINDS);
				const ThingTemplate *tmpl = TheThingFactory->findTemplate(name);
				Object *man = tmpl ? TheThingFactory->newObject(tmpl, shelters[i]->getTeam()) : nullptr;
				if (!man)
					continue;
				Person& p = s_people[s_peopleCount++];
				p.id = man->getID();
				p.shelter = before(shelters[i], 14.0f);
				Coord3D at = p.shelter;
				at.x += GameLogicRandomValueReal(-22.0f, 22.0f);
				at.y += GameLogicRandomValueReal(-22.0f, 22.0f);
				man->setPosition(&at);
				man->setOrientation(GameLogicRandomValueReal(-PI, PI));
				man->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_COLLISIONS), TRUE);
				p.goal = at;
				p.asked = 0;
				p.seen = at;
				p.stood = p.tries = 0;
				p.enters = FALSE;
				p.state = STAND;
				p.until = TheGameLogic->getFrame() + GameLogicRandomValue(5, 240);
			}
	}

	void lookForWar()
	{
		s_threatCount = 0;
		for (Object *obj = TheGameLogic->getFirstObject(); obj && s_threatCount < MAX_THREATS; obj = obj->getNextObject())
		{
			const Bool air = obj->isKindOf(KINDOF_PROJECTILE) || obj->isKindOf(KINDOF_AIRCRAFT) || (obj->isKindOf(KINDOF_DRONE) && obj->isAboveTerrain());
			if ((!air && !obj->isKindOf(KINDOF_VEHICLE)) || obj->isEffectivelyDead())
				continue;
			s_threats[s_threatCount] = *obj->getPosition();
			s_threatNear[s_threatCount++] = air ? NEAR_AIR : NEAR_GROUND;
		}
	}

	Bool warAt( const Coord3D& pos )
	{
		for (Int i = 0; i < s_threatCount; ++i)
			if (flat2(s_threats[i], pos) < s_threatNear[i] * s_threatNear[i])
				return TRUE;
		return FALSE;
	}

	void live( Person& p, Object *obj )
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		const Coord3D pos = *obj->getPosition();
		if (p.state == SHELTER || p.state == INDOORS)
		{
			if (warAt(pos))
				p.until = max(p.until, now + GameLogicRandomValue(8, 14) * LOGICFRAMES_PER_SECOND);
			if (now >= p.until)
			{
				hide(obj, FALSE);
				stroll(p, obj);
			}
			return;
		}
		if (p.state != RUN && warAt(pos))
		{
			p.state = RUN;
			p.until = now + 25 * LOGICFRAMES_PER_SECOND;
			p.tries = 0;
			go(p, obj, p.shelter, TRUE);
			return;
		}
		const Bool there = flat2(pos, p.goal) < REACHED * REACHED, idle = now > p.asked + 45 && obj->getAIUpdateInterface() && obj->getAIUpdateInterface()->isIdle();
		p.stood = flat2(pos, p.seen) < 9.0f ? p.stood + 1 : 0;
		p.seen = pos;
		const Bool stuck = idle || p.stood >= 6;
		switch (p.state)
		{
			case RUN:
				if (there || now >= p.until || p.tries >= 2 || (stuck && flat2(pos, p.goal) < 45.0f * 45.0f))
				{
					p.state = SHELTER;
					p.until = now + GameLogicRandomValue(8, 14) * LOGICFRAMES_PER_SECOND;
					obj->clearModelConditionState(MODELCONDITION_PANICKING);
					hide(obj, TRUE);
				}
				else if (stuck)
				{
					// a machine stands in the way: into the nearest door
					Coord3D to = p.shelter;
					Real best = 1e9f;
					for (Int i = 0; i < s_doorCount; ++i)
					{
						const Real d = flat2(s_doors[i].pos, pos);
						if (s_doors[i].home && d < best) { best = d; to = s_doors[i].pos; }
					}
					++p.tries;
					go(p, obj, to, TRUE);
				}
				break;
			case WALK:
				if (there && p.enters)
				{
					p.state = INDOORS;
					p.until = now + GameLogicRandomValue(6, 25) * LOGICFRAMES_PER_SECOND;
					hide(obj, TRUE);
				}
				else if (there || stuck)
				{
					p.state = STAND;
					p.until = now + GameLogicRandomValue(4, 16) * LOGICFRAMES_PER_SECOND;
				}
				break;
			default:
				if (now >= p.until)
					stroll(p, obj);
				break;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void UACivil_logicUpdate()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < s_last)
		s_peopleCount = 0;
	s_last = now;
	if (now == START)
		settle();
	if (now <= START || s_peopleCount == 0 || now % THINK != 0)
		return;
	lookForWar();
	for (Int i = 0; i < s_peopleCount; ++i)
	{
		Object *obj = TheGameLogic->findObjectByID(s_people[i].id);
		if (obj)
			live(s_people[i], obj);
	}
}
