// UA build: the strike scout starts from the catapult in the yard of the drone factory. Without rockets it flies home, comes down on the landing cross
// by parachute, gets new rockets and starts again. In the air it is an ordinary aircraft with a WINGS locomotor.
// Game logic: runs the same way on every computer. The state is not saved: after a load it follows from the look of the drone (held, height).

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <map>
#include <vector>
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UAScout.h"

namespace
{
	const char *SCOUT = "UA_ScoutDrone", *FACTORY = "Ukraine_NewsTent";
	enum State { FLIES, GOES_HOME, FALLS, ON_CROSS, ON_RAIL, STARTS };
	struct Rec { State state; UnsignedInt since; ObjectID factory; };
	std::map<ObjectID, Rec> s_scouts;
	UnsignedInt s_last = 0;

	// places in the yard, units, X to the front of the factory (tools/dronefactory/factory.py, 5 units a metre)
	const Coord3D CROSS = { 48.5f, -18.0f, 3.2f }, RAIL = { 15.3f, -29.0f, 7.6f };	///< the drone stands on the carriage at the low end
	const Real RAIL_PITCH = 14.0f * PI / 180.0f, RAIL_LENGTH = 26.0f;
	const Real OPEN_AT = 55.0f;				///< how near the cross the parachute opens
	const Real FALL_SPEED = 0.75f;			///< units a frame, about four seconds from its height
	const Real START_SPEED = 2.4f;			///< units a frame at the end of the rail, more than MinSpeed of the locomotor
	const UnsignedInt REARM = 8 * LOGICFRAMES_PER_SECOND, READY = 2 * LOGICFRAMES_PER_SECOND, START = 22;

	Bool stands( const Object *obj )
	{
		return obj && !obj->isEffectivelyDead() && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !obj->testStatus(OBJECT_STATUS_SOLD);
	}

	/// the factory it belongs to; when that one is gone, the nearest of the same player
	Object *home( const Object *scout, Rec& rec )
	{
		Object *own = TheGameLogic->findObjectByID(rec.factory);
		if (stands(own) && own->getControllingPlayer() == scout->getControllingPlayer())
			return own;
		Object *best = nullptr;
		Real nearest = 1e12f;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->getTemplate()->getName() != FACTORY || !stands(obj) || obj->getControllingPlayer() != scout->getControllingPlayer())
				continue;
			const Real dx = obj->getPosition()->x - scout->getPosition()->x, dy = obj->getPosition()->y - scout->getPosition()->y, d = dx * dx + dy * dy;
			if (d < nearest)
			{
				nearest = d;
				best = obj;
			}
		}
		rec.factory = best ? best->getID() : INVALID_ID;
		return best;
	}

	Coord3D place( const Object *factory, const Coord3D& at )
	{
		const Real a = factory->getOrientation(), c = Cos(a), s = Sin(a);
		Coord3D p;
		p.x = factory->getPosition()->x + at.x * c - at.y * s;
		p.y = factory->getPosition()->y + at.x * s + at.y * c;
		p.z = factory->getPosition()->z + at.z;
		return p;
	}

	void hold( Object *scout )
	{
		if (!scout->isDisabledByType(DISABLED_HELD))
			scout->setDisabled(DISABLED_HELD);
		if (scout->getPhysics())
			scout->getPhysics()->resetDynamicPhysics();
	}

	/// on the rail, so many units from the low end, nose up
	void onRail( Object *scout, const Object *factory, Real along )
	{
		Coord3D at = RAIL;
		at.x += along * Cos(RAIL_PITCH);
		at.z += along * Sin(RAIL_PITCH);
		const Coord3D p = place(factory, at);
		Matrix3D m(true);
		m.Set_Translation(Vector3(p.x, p.y, p.z));
		m.Rotate_Z(factory->getOrientation());
		m.Rotate_Y(-RAIL_PITCH);
		scout->setTransformMatrix(&m);
	}

	Bool railIsFree( ObjectID self, ObjectID factory )
	{
		for (const auto& it : s_scouts)
			if (it.first != self && it.second.factory == factory && (it.second.state == ON_RAIL || it.second.state == STARTS))
				return FALSE;
		return TRUE;
	}

	void change( Rec& rec, State state )
	{
		rec.state = state;
		rec.since = TheGameLogic->getFrame();
	}

	void release( Object *scout, Rec& rec )
	{
		scout->clearModelConditionState(MODELCONDITION_PARACHUTING);
		if (scout->isDisabledByType(DISABLED_HELD))
			scout->clearDisabled(DISABLED_HELD);
		change(rec, FLIES);
	}

	void live( Object *scout, Rec& rec )
	{
		AIUpdateInterface *ai = scout->getAIUpdateInterface();
		Object *factory = home(scout, rec);
		const UnsignedInt passed = TheGameLogic->getFrame() - rec.since;
		if (!factory)
		{
			// nowhere to land: those in the yard are lost with it, those in the air stay there as eyes
			if (rec.state == ON_CROSS || rec.state == ON_RAIL || rec.state == STARTS)
				scout->kill();
			else if (rec.state != FLIES)
				release(scout, rec);
			return;
		}
		const Coord3D cross = place(factory, CROSS);
		switch (rec.state)
		{
			case FLIES:
				if (scout->isOutOfAmmo())
				{
					change(rec, GOES_HOME);
					ai->aiMoveToPosition(&cross, CMD_FROM_AI);
				}
				break;

			case GOES_HOME:
			{
				if (!scout->isOutOfAmmo())
				{
					change(rec, FLIES);
					break;
				}
				const Real dx = cross.x - scout->getPosition()->x, dy = cross.y - scout->getPosition()->y;
				if (dx * dx + dy * dy < OPEN_AT * OPEN_AT)
				{
					change(rec, FALLS);
					ai->aiIdle(CMD_FROM_AI);
					hold(scout);
					scout->setModelConditionState(MODELCONDITION_PARACHUTING);
				}
				else if (passed % (2 * LOGICFRAMES_PER_SECOND) == 0 && passed > 0)
					ai->aiMoveToPosition(&cross, CMD_FROM_AI);		// an order of the player may send it elsewhere, but it has no rockets
				break;
			}

			case FALLS:
			{
				hold(scout);
				Coord3D p = *scout->getPosition();
				const Real left = p.z - cross.z, step = left > FALL_SPEED ? FALL_SPEED / left : 1.0f;		// straight to the cross
				p.x += (cross.x - p.x) * step;
				p.y += (cross.y - p.y) * step;
				p.z = left > FALL_SPEED ? p.z - FALL_SPEED : cross.z;
				scout->setPosition(&p);
				scout->setOrientation(scout->getOrientation());		// level
				if (left <= FALL_SPEED)
				{
					scout->clearModelConditionState(MODELCONDITION_PARACHUTING);
					change(rec, ON_CROSS);
				}
				break;
			}

			case ON_CROSS:
				hold(scout);
				if (passed >= (scout->isOutOfAmmo() ? REARM : 1u) && railIsFree(scout->getID(), rec.factory))
				{
					scout->reloadAllAmmo(TRUE);
					if (BodyModuleInterface *body = scout->getBodyModule())
						scout->attemptHealing(body->getMaxHealth(), scout);
					change(rec, ON_RAIL);
					onRail(scout, factory, 0.0f);
				}
				break;

			case ON_RAIL:
				hold(scout);
				onRail(scout, factory, 0.0f);
				if (passed >= READY)
					change(rec, STARTS);
				break;

			case STARTS:
			{
				const Real t = (Real)passed / START;
				hold(scout);
				onRail(scout, factory, RAIL_LENGTH * min(1.0f, t * t));
				if (passed < START)
					break;
				release(scout, rec);
				const Real a = factory->getOrientation();
				Coord3D v;
				v.x = START_SPEED * Cos(a) * Cos(RAIL_PITCH);
				v.y = START_SPEED * Sin(a) * Cos(RAIL_PITCH);
				v.z = START_SPEED * Sin(RAIL_PITCH);
				if (scout->getPhysics())
				{
					scout->getPhysics()->setAllowToFall(FALSE);
					scout->getPhysics()->addVelocityTo(&v);
				}
				// to the rally point, or a little way out of the yard
				const ExitInterface *door = factory->getObjectExitInterface();
				const Coord3D *rally = door ? door->getRallyPoint() : nullptr;
				const Coord3D out = { 260.0f, 0.0f, 0.0f };
				const Coord3D to = rally ? *rally : place(factory, out);
				ai->aiMoveToPosition(&to, CMD_FROM_AI);
				break;
			}
		}
	}
}

void UAScout_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame < s_last || frame > s_last + 1)			// another match or a loaded one
		s_scouts.clear();
	s_last = frame;

	std::map<ObjectID, Rec> seen;
	std::vector<Object *> all;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getTemplate()->getName() != SCOUT || obj->isEffectivelyDead() || !obj->getAIUpdateInterface())
			continue;
		Rec rec = { FLIES, frame, INVALID_ID };
		const auto it = s_scouts.find(obj->getID());
		if (it != s_scouts.end())
			rec = it->second;
		else if (!obj->isSignificantlyAboveTerrain())
			rec.state = ON_CROSS;							// new from the gate, or it stood in the yard when the game was saved
		else if (obj->isDisabledByType(DISABLED_HELD))
			rec.state = FALLS;
		seen[obj->getID()] = rec;
		all.push_back(obj);
	}
	s_scouts.swap(seen);
	for (Object *obj : all)
		live(obj, s_scouts[obj->getID()]);
}
