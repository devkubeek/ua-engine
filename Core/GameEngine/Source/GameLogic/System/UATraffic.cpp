// UA build, Rubizh map: nobody gets stuck in the base. See UATraffic.h.
// Game logic: runs the same way on every computer, and nothing is kept between two questions about a place.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <map>
#include <vector>

#include "Common/ThingTemplate.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UATraffic.h"

namespace
{
	// the bases of UA Rubizh 2 (mapgen/base_layout.py), the East one is the mirror of the West one
	const Real MAP_SIDE = 4600.0f, BASE_Y = 2234.0f, BASE_RX = 975.0f, BASE_RY = 1008.0f;
	// the roads: from every gate to the junction and up to the headquarters
	const Real ROADS[7][4] = {
		{ 972.8f, 2304.6f, 729.6f, 2287.0f }, { 729.6f, 2287.0f, 542.4f, 2256.2f },
		{ 573.2f, 3049.5f, 429.9f, 2845.7f }, { 429.9f, 2845.7f, 542.4f, 2256.2f },
		{ 701.5f, 1534.3f, 526.1f, 1709.3f }, { 526.1f, 1709.3f, 542.4f, 2256.2f },
		{ 542.4f, 2256.2f, 332.4f, 2256.2f } };
	const Real HALF_ROAD = 32.0f;

	// a part of the pathfinding grid around one base, in cells of 10 units
	enum { GW = 104, GH = 212, GY = 118, CAR = 4, POCKET = 12, CELLS = 460 };
	const Real REACH = 40.0f;						///< from the middle of a vehicle to the wall it stands at

	const UnsignedInt LOOK = LOGICFRAMES_PER_SECOND / 2, STUCK = 3 * LOGICFRAMES_PER_SECOND;
	const Int THROUGH = 2 * LOGICFRAMES_PER_SECOND;

	struct Still { Coord3D at; UnsignedInt since; Int tries; };
	std::map<ObjectID, Still> s_still;
	Bool s_letShut = FALSE;

	Bool rubizh() { return TheScriptEngine && TheScriptEngine->getCounter("RzA6Clock") != nullptr; }

	Bool inBase( Real x, Real y, Bool east )
	{
		if (east)
		{
			x = MAP_SIDE - x;
			y = MAP_SIDE - y;
		}
		const Real u = x / BASE_RX, v = (y - BASE_Y) / BASE_RY;
		return x > 0.0f && u * u + v * v < 1.0f;
	}

	/// the ground under a building, wider by the given border
	struct Print
	{
		Real x, y, c, s, major, minor;
		Bool box;
		Print( const GeometryInfo& geo, const Coord3D& at, Real angle )
			: x(at.x), y(at.y), c((Real)Cos(angle)), s((Real)Sin(angle)), major(geo.getMajorRadius()), minor(geo.getMinorRadius()), box(geo.getGeomType() == GEOMETRY_BOX) { }
		Bool has( Real px, Real py, Real border ) const
		{
			const Real dx = px - x, dy = py - y;
			if (!box)
				return dx * dx + dy * dy < (major + border) * (major + border);
			return fabsf(dx * c + dy * s) < major + border && fabsf(dy * c - dx * s) < minor + border;
		}
	};

	/// every place of the base a vehicle can get to from the roads; a place = the lower left cell of a square of CAR cells
	struct Ground
	{
		std::vector<UnsignedByte> open, fits, seen;

		void cellAt( Int i, Int j, Bool east, Int *cx, Int *cy ) const
		{
			*cx = east ? CELLS - 1 - i : i;
			*cy = east ? CELLS - 1 - (j + GY) : j + GY;
		}
		/// the middle of the vehicle in the world
		void place( Int i, Int j, Bool east, Real *x, Real *y ) const
		{
			*x = (i + CAR * 0.5f) * PATHFIND_CELL_SIZE_F;
			*y = (j + GY + CAR * 0.5f) * PATHFIND_CELL_SIZE_F;
			if (east)
			{
				*x = MAP_SIDE - *x;
				*y = MAP_SIDE - *y;
			}
		}
		void look( Bool east, const Print *plan, const std::vector<Print>& kept )
		{
			open.assign(GW * GH, 0);
			fits.assign(GW * GH, 0);
			seen.assign(GW * GH, 0);
			Pathfinder *paths = TheAI->pathfinder();
			for (Int j = 0; j < GH; ++j)
				for (Int i = 0; i < GW; ++i)
				{
					Int cx, cy;
					cellAt(i, j, east, &cx, &cy);
					const Real x = (cx + 0.5f) * PATHFIND_CELL_SIZE_F, y = (cy + 0.5f) * PATHFIND_CELL_SIZE_F;
					if (!inBase(x, y, east))
						continue;
					PathfindCell *cell = paths->getCell(LAYER_GROUND, cx, cy);
					if (!cell || (cell->getType() != PathfindCell::CELL_CLEAR && cell->getType() != PathfindCell::CELL_RUBBLE))
						continue;
					Bool free = !(plan && plan->has(x, y, 3.0f));
					for (size_t k = 0; free && k < kept.size(); ++k)
						free = !kept[k].has(x, y, 3.0f);
					open[j * GW + i] = free;
				}
			for (Int j = 0; j + CAR <= GH; ++j)
				for (Int i = 0; i + CAR <= GW; ++i)
				{
					Bool all = TRUE;
					for (Int v = 0; v < CAR && all; ++v)
						for (Int u = 0; u < CAR && all; ++u)
							all = open[(j + v) * GW + i + u] != 0;
					fits[j * GW + i] = all;
				}
			std::vector<Int> todo;
			for (const Real *r : ROADS)
				for (Int k = 0; k <= 40; ++k)
				{
					const Int i = REAL_TO_INT_FLOOR((r[0] + (r[2] - r[0]) * k / 40.0f) / PATHFIND_CELL_SIZE_F) - CAR / 2;
					const Int j = REAL_TO_INT_FLOOR((r[1] + (r[3] - r[1]) * k / 40.0f) / PATHFIND_CELL_SIZE_F) - CAR / 2 - GY;
					push(i, j, todo);
				}
			while (!todo.empty())
			{
				const Int at = todo.back(), i = at % GW, j = at / GW;
				todo.pop_back();
				push(i + 1, j, todo);
				push(i - 1, j, todo);
				push(i, j + 1, todo);
				push(i, j - 1, todo);
			}
		}
		void push( Int i, Int j, std::vector<Int>& todo )
		{
			if (i < 0 || j < 0 || i >= GW || j >= GH || !fits[j * GW + i] || seen[j * GW + i])
				return;
			seen[j * GW + i] = 1;
			todo.push_back(j * GW + i);
		}
		/// can a vehicle stand at this building
		Bool at( const Print& what, Bool east ) const
		{
			for (Int j = 0; j < GH; ++j)
				for (Int i = 0; i < GW; ++i)
					if (seen[j * GW + i])
					{
						Real x, y;
						place(i, j, east, &x, &y);
						if (what.has(x, y, REACH))
							return TRUE;
					}
			return FALSE;
		}
		Bool close( Real px, Real py, Bool east ) const
		{
			for (Int j = 0; j < GH; ++j)
				for (Int i = 0; i < GW; ++i)
					if (seen[j * GW + i])
					{
						Real x, y;
						place(i, j, east, &x, &y);
						if ((x - px) * (x - px) + (y - py) * (y - py) < REACH * REACH)
							return TRUE;
					}
			return FALSE;
		}
	};
}

Bool UATraffic_onRoad( const ThingTemplate *plan, const Coord3D *at, Real angle )
{
	if (!rubizh() || !plan->isKindOf(KINDOF_STRUCTURE))
		return FALSE;
	const Print print(plan->getTemplateGeometryInfo(), *at, angle);
	const Bool east = at->x > MAP_SIDE * 0.5f;
	for (const Real *r : ROADS)
		for (Int k = 0; k <= 60; ++k)
		{
			const Real x = r[0] + (r[2] - r[0]) * k / 60.0f, y = r[1] + (r[3] - r[1]) * k / 60.0f;
			if (print.has(east ? MAP_SIDE - x : x, east ? MAP_SIDE - y : y, HALF_ROAD))
				return TRUE;
		}
	return FALSE;
}

Bool UATraffic_shutsOff( const ThingTemplate *plan, const Coord3D *at, Real angle, Bool bot )
{
	if (s_letShut || !rubizh() || !TheAI || !plan->isKindOf(KINDOF_STRUCTURE) || plan->getTemplateGeometryInfo().getIsSmall())
		return FALSE;
	const Bool east = at->x > MAP_SIDE * 0.5f;
	if (!inBase(at->x, at->y, east))
		return FALSE;
	const Print print(plan->getTemplateGeometryInfo(), *at, angle);
	static Ground was, will;
	std::vector<Print> kept;
	if (bot)
	{
		std::vector<UAKeptPlace> places;
		UAOtaman_keptPlaces(places);
		for (const UAKeptPlace& k : places)
		{
			const Real reach = print.major + k.plan->getTemplateGeometryInfo().getMajorRadius();
			const Real dx = k.at.x - at->x, dy = k.at.y - at->y;
			if ((k.at.x > MAP_SIDE * 0.5f) == (east != FALSE) && (k.plan != plan || dx * dx + dy * dy > reach * reach))		// not the place it is meant for
				kept.push_back(Print(k.plan->getTemplateGeometryInfo(), k.at, k.angle));
		}
	}
	was.look(east, nullptr, kept);
	will.look(east, &print, kept);
	for (const Print& k : kept)
		if (was.at(k, east) && !will.at(k, east))
			return TRUE;

	// the new building itself, and the side where its units come out
	if (was.at(print, east) && !will.at(print, east))
		return TRUE;
	if (plan->isKindOf(KINDOF_FS_WARFACTORY) || plan->isKindOf(KINDOF_FS_BARRACKS))
	{
		const Real out = print.major + 30.0f;
		if (!will.close(at->x + print.c * out, at->y + print.s * out, east))
			return TRUE;
	}

	// a yard that nobody can get into or out of any more
	Int lost = 0;
	for (Int k = 0; k < GW * GH; ++k)
		if (was.seen[k] && will.fits[k] && !will.seen[k] && ++lost >= POCKET)
			return TRUE;

	// the buildings that stand already
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!obj->isKindOf(KINDOF_STRUCTURE) || obj->isKindOf(KINDOF_UNATTACKABLE) || obj->isEffectivelyDead() || obj->getGeometryInfo().getIsSmall())
			continue;
		const Coord3D pos = *obj->getPosition();
		if (!inBase(pos.x, pos.y, east))
			continue;
		const Real far_ = print.major + print.minor + obj->getGeometryInfo().getBoundingCircleRadius() + 120.0f;
		if ((pos.x - at->x) * (pos.x - at->x) + (pos.y - at->y) * (pos.y - at->y) > far_ * far_)
			continue;				// what is far away is covered by the yards
		const Print his(obj->getGeometryInfo(), pos, obj->getOrientation());
		if (was.at(his, east) && !will.at(his, east))
			return TRUE;
		const ExitInterface *door = obj->getObjectExitInterface();
		Coord3D out;
		if (door && door->getNaturalRallyPoint(out, FALSE) && was.close(out.x, out.y, east) && !will.close(out.x, out.y, east))
			return TRUE;
	}
	return FALSE;
}

void UATraffic_letShut( Bool let )
{
	s_letShut = let;
}

void UATraffic_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame < 5)
		s_still.clear();
	if (frame % LOOK != 7 || !rubizh())
		return;
	std::map<ObjectID, Still> now;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		AIUpdateInterface *ai = obj->getAIUpdateInterface();
		if (!ai || !obj->isKindOf(KINDOF_VEHICLE) || obj->isKindOf(KINDOF_AIRCRAFT) || obj->isEffectivelyDead() || !ai->isMoving() || ai->isAttacking())
			continue;
		const Coord3D pos = *obj->getPosition();
		if (!inBase(pos.x, pos.y, pos.x > MAP_SIDE * 0.5f))
			continue;
		Still s;
		s.at = pos;
		s.since = frame;
		s.tries = 0;
		const std::map<ObjectID, Still>::const_iterator old = s_still.find(obj->getID());
		if (old != s_still.end() && (old->second.at.x - pos.x) * (old->second.at.x - pos.x) + (old->second.at.y - pos.y) * (old->second.at.y - pos.y) < 8.0f * 8.0f)
			s = old->second;
		if (frame - s.since >= STUCK)
		{
			// it wants to go and does not: the others no longer hold it for a moment
			ai->setIgnoreCollisionTime(THROUGH);
			s.since = frame;
			++s.tries;
			if (UASelfTest_on())
			{
				ICoord2D c;
				TheAI->pathfinder()->worldToCell(&pos, &c);
				PathfindCell *cell = TheAI->pathfinder()->getCell(LAYER_GROUND, c.x, c.y);
				const Path *path = ai->getPath();
				fprintf(stderr, "[TRAFFIC] %d s %s %d at %.0f %.0f drives through, try %d, state %d, cell %d, path %d to %.0f %.0f, waits %d\n", (Int)(frame / LOGICFRAMES_PER_SECOND), obj->getTemplate()->getName().str(), (Int)obj->getID(), pos.x, pos.y, s.tries,
					(Int)ai->getCurrentStateID(), cell ? (Int)cell->getType() : -1, path ? 1 : 0, ai->getGoalPosition()->x, ai->getGoalPosition()->y, (Int)ai->isWaitingForPath());
			}
			if (s.tries >= 3)
			{
				// it stands in something, such as a building that was put on it: to the nearest free place
				Coord3D out = pos;
				if (TheAI->pathfinder()->adjustToPossibleDestination(obj, ai->getLocomotorSet(), &out) && (out.x != pos.x || out.y != pos.y))
				{
					out.z = TheTerrainLogic->getGroundHeight(out.x, out.y);
					obj->setPosition(&out);
				}
				s.tries = 0;
			}
		}
		now[obj->getID()] = s;
	}
	s_still.swap(now);
}
