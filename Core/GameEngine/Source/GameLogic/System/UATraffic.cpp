// UA build, Rubizh map: nobody gets stuck in the base. See UATraffic.h.
// Game logic: runs the same way on every computer, and nothing is kept between two questions about a place.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <map>
#include <vector>

#include "Common/ThingTemplate.h"
#include "Common/UASpike.h"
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
#include "GameLogic/UABase.h"

namespace
{
	// the bases of UA Rubizh 2 (mapgen/base_layout.py), the East one is the mirror of the West one
	const Real MAP_SIDE = 4600.0f, BASE_Y = 2234.0f, BASE_RX = 975.0f, BASE_RY = 1008.0f;
	// the roads: from every gate to the junction and up to the headquarters
	const Real ROADS[7][4] = {
		{ 972.8f, 2304.6f, 729.6f, 2287.0f }, { 729.6f, 2287.0f, 542.4f, 2256.2f },
		{ 573.2f, 3049.5f, 429.9f, 2845.7f }, { 429.9f, 2845.7f, 542.4f, 2256.2f },
		{ 701.5f, 1534.3f, 526.1f, 1709.3f }, { 526.1f, 1709.3f, 542.4f, 2256.2f },
		{ 542.4f, 2256.2f, 215.0f, 2256.2f } };		// the headquarters stand at the edge of the map
	const Real HALF_ROAD = 32.0f;
	// players may build on the roads too; only these pieces stay free: behind every gate, and in front of the headquarters
	enum { GATES = 3 };
	const Real GATE_KEPT = 120.0f, HQ_KEPT = 60.0f;

	/// a place on road r, d units from its start (d < 0: from its end)
	void onWay( Int r, Real d, Real *x, Real *y )
	{
		const Real vx = ROADS[r][2] - ROADS[r][0], vy = ROADS[r][3] - ROADS[r][1], len = sqrtf(vx * vx + vy * vy);
		const Real at = (d < 0.0f ? len + d : d) / len;
		*x = ROADS[r][0] + vx * at;
		*y = ROADS[r][1] + vy * at;
	}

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
		/// what: its soft edges do not count, vehicles drive over them (the same as in Pathfinder::internal_classifyObjectFootprint)
		Print( const GeometryInfo& geo, const ThingTemplate *what, const Coord3D& at, Real angle )
			: x(at.x), y(at.y), c((Real)Cos(angle)), s((Real)Sin(angle)), major(geo.getMajorRadius()), minor(geo.getMinorRadius()), box(geo.getGeomType() == GEOMETRY_BOX)
		{
			const Real *soft = what->uaSoftEdge();
			if (!box)
				return;
			const Real u = 0.5f * (soft[1] - soft[0]), v = 0.5f * (soft[3] - soft[2]);
			x += u * c - v * s;
			y += u * s + v * c;
			major -= 0.5f * (soft[0] + soft[1]);
			minor -= 0.5f * (soft[2] + soft[3]);
		}
		Bool has( Real px, Real py, Real border ) const
		{
			const Real dx = px - x, dy = py - y;
			if (!box)
				return dx * dx + dy * dy < (major + border) * (major + border);
			return fabsf(dx * c + dy * s) < major + border && fabsf(dy * c - dx * s) < minor + border;
		}
	};

	/// every place of the base a vehicle can get to from one of its gates; a place = the lower left cell of a square of CAR cells
	struct Ground
	{
		std::vector<UnsignedByte> open, fits, seen;

		/// the cells of the base, the same for ever: 0 outside
		static const std::vector<UnsignedByte>& inside( Bool east )
		{
			static std::vector<UnsignedByte> s_inside[2];
			std::vector<UnsignedByte>& in = s_inside[east != FALSE];
			if (in.empty())
			{
				in.assign(GW * GH, 0);
				for (Int j = 0; j < GH; ++j)
					for (Int i = 0; i < GW; ++i)
					{
						const Int cx = east ? CELLS - 1 - i : i, cy = east ? CELLS - 1 - (j + GY) : j + GY;
						in[j * GW + i] = inBase((cx + 0.5f) * PATHFIND_CELL_SIZE_F, (cy + 0.5f) * PATHFIND_CELL_SIZE_F, east);
					}
			}
			return in;
		}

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
			const std::vector<UnsignedByte>& in = inside(east);
			for (Int j = 0; j < GH; ++j)
				for (Int i = 0; i < GW; ++i)
				{
					Int cx, cy;
					cellAt(i, j, east, &cx, &cy);
					if (!in[j * GW + i])
						continue;
					const Real x = (cx + 0.5f) * PATHFIND_CELL_SIZE_F, y = (cy + 0.5f) * PATHFIND_CELL_SIZE_F;
					PathfindCell *cell = paths->getCell(LAYER_GROUND, cx, cy);
					if (!cell || (cell->getType() != PathfindCell::CELL_CLEAR && cell->getType() != PathfindCell::CELL_RUBBLE))
						continue;
					Bool free = !(plan && plan->has(x, y, 3.0f));
					for (size_t k = 0; free && k < kept.size(); ++k)
						free = !kept[k].has(x, y, 3.0f);
					open[j * GW + i] = free;
				}
			// a square of CAR cells: how many free ones follow to the right, then CAR such rows on top of each other
			static UnsignedByte right[GW * GH];
			for (Int j = 0; j < GH; ++j)
				for (Int i = GW - 1, run = 0; i >= 0; --i)
				{
					run = open[j * GW + i] ? min(run + 1, (Int)CAR) : 0;
					right[j * GW + i] = (UnsignedByte)run;
				}
			for (Int i = 0; i + CAR <= GW; ++i)
				for (Int j = GH - 1, rows = 0; j >= 0; --j)
				{
					rows = right[j * GW + i] >= CAR ? rows + 1 : 0;
					fits[j * GW + i] = rows >= CAR;
				}
		}
		static Int index( Real x, Real y )
		{
			const Int i = REAL_TO_INT_FLOOR(x / PATHFIND_CELL_SIZE_F) - CAR / 2, j = REAL_TO_INT_FLOOR(y / PATHFIND_CELL_SIZE_F) - CAR / 2 - GY;
			return i < 0 || j < 0 || i >= GW || j >= GH ? -1 : j * GW + i;
		}
		/// can a vehicle that came in by the chosen gate get to the kept piece of this road
		Bool reached( Int road, Bool end ) const
		{
			for (Real d = 0.0f; d <= (end ? HQ_KEPT : GATE_KEPT); d += 5.0f)
			{
				Real x, y;
				onWay(road, end ? -d - 1.0f : d, &x, &y);
				const Int k = index(x, y);
				if (k >= 0 && seen[k])
					return TRUE;
			}
			return FALSE;
		}
		/// drives in by this gate and marks all it can reach; how many places
		Int enter( Int gate )
		{
			seen.assign(GW * GH, 0);
			std::vector<Int> todo;
			for (Real d = 0.0f; d <= GATE_KEPT; d += 5.0f)
			{
				Real x, y;
				onWay(gate * 2, d, &x, &y);
				const Int k = index(x, y);
				if (k >= 0)
					push(k % GW, k / GW, todo);
			}
			Int count = 0;
			while (!todo.empty())
			{
				const Int at = todo.back(), i = at % GW, j = at / GW;
				todo.pop_back();
				++count;
				push(i + 1, j, todo);
				push(i - 1, j, todo);
				push(i, j + 1, todo);
				push(i, j - 1, todo);
			}
			return count;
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

UATrafficNote &UATraffic_note()
{
	static UATrafficNote s_note = { UATRAFFIC_FREE, FALSE, nullptr };
	return s_note;
}

static Bool note( UATrafficWhy why, Bool forbidden, const ThingTemplate *whose = nullptr )
{
	UATrafficNote &n = UATraffic_note();
	n.why = why;
	n.forbidden = forbidden;
	n.whose = whose;
	return forbidden;
}

Real UATraffic_border( const Object *obj )
{
	const AsciiString &name = obj->getTemplate()->getName();
	if (obj->isKindOf(KINDOF_SUPPLY_SOURCE)) return 15.0f;
	if (name == "UA_RubizhFort") return 38.0f;
	if (name.startsWith("UA_RubizhGateFort")) return 22.0f;
	if (name == "UA_RubizhPost" || name == "UA_RubizhHQ") return 14.0f;
	return 0.0f;
}

/// from-to of the kept piece of road r along the road; FALSE: a player may build on all of it as long as another way is left
static Bool keptPiece( Int r, Real *from, Real *to )
{
	const Real vx = ROADS[r][2] - ROADS[r][0], vy = ROADS[r][3] - ROADS[r][1], len = sqrtf(vx * vx + vy * vy);
	const Bool hq = r == 6;
	if (!hq && !(r < GATES * 2 && r % 2 == 0))
		return FALSE;
	*from = hq ? len - HQ_KEPT : 0.0f;
	*to = hq ? len : GATE_KEPT;
	return TRUE;
}

Bool UATraffic_keptRoad( Int index, Coord3D *from, Coord3D *to, Real *half )
{
	if (index < 0 || index >= 2 * (GATES + 1) || !rubizh())
		return FALSE;
	const Int r = (index % (GATES + 1)) * 2;
	Real a = 0.0f, b = 0.0f;
	keptPiece(r, &a, &b);
	from->zero();
	to->zero();
	onWay(r, a, &from->x, &from->y);
	onWay(r, b, &to->x, &to->y);
	if (index > GATES)						// the East base is the mirror
	{
		from->x = MAP_SIDE - from->x;
		from->y = MAP_SIDE - from->y;
		to->x = MAP_SIDE - to->x;
		to->y = MAP_SIDE - to->y;
	}
	*half = HALF_ROAD;
	return TRUE;
}

Bool UATraffic_onRoad( const ThingTemplate *plan, const Coord3D *at, Real angle, Bool bot )
{
	if (!rubizh() || !plan->isKindOf(KINDOF_STRUCTURE))
		return FALSE;
	const Print print(plan->getTemplateGeometryInfo(), plan, *at, angle);
	const Bool east = at->x > MAP_SIDE * 0.5f;
	for (Int r = 0; r < 7; ++r)
	{
		const Real vx = ROADS[r][2] - ROADS[r][0], vy = ROADS[r][3] - ROADS[r][1], len = sqrtf(vx * vx + vy * vy);
		Real from = 0.0f, to = len;
		if (!bot && !keptPiece(r, &from, &to))
			continue;				// a player may build here as long as another way is left (UATraffic_shutsOff)
		for (Int k = 0; k <= 60; ++k)
		{
			Real x, y;
			onWay(r, from + (to - from) * k / 60.0f, &x, &y);
			if (print.has(east ? MAP_SIDE - x : x, east ? MAP_SIDE - y : y, HALF_ROAD))
				return note(r == 6 ? UATRAFFIC_HQ : UATRAFFIC_GATE, TRUE);
		}
	}
	return FALSE;
}

Bool UATraffic_shutsOff( const ThingTemplate *plan, const Coord3D *at, Real angle, Bool bot )
{
	UASpike spike("a way left past the building", 3.0);
	note(UATRAFFIC_FREE, FALSE);
	if (!rubizh() || !TheAI || !plan->isKindOf(KINDOF_STRUCTURE))
		return FALSE;
	const Bool east = at->x > MAP_SIDE * 0.5f;
	if (!inBase(at->x, at->y, east))
		return FALSE;
	const Print print(plan->getTemplateGeometryInfo(), plan, *at, angle);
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
				kept.push_back(Print(k.plan->getTemplateGeometryInfo(), k.plan, k.at, k.angle));
		}
	}
	was.look(east, nullptr, kept);
	will.look(east, &print, kept);
	Int gate = 0, most = -1;
	for (Int g = 0; g < GATES; ++g)			// the gate with the most ground behind it; all else is seen from there
	{
		const Int count = was.enter(g);
		if (count > most)
		{
			most = count;
			gate = g;
		}
	}
	was.enter(gate);
	will.enter(gate);

	// the gates stay joined to each other and to the headquarters, whoever builds
	for (Int g = 0; g < GATES; ++g)
		if (was.reached(g * 2, FALSE) && !will.reached(g * 2, FALSE))
			return note(UATRAFFIC_GATE, TRUE);
	if (was.reached(6, TRUE) && !will.reached(6, TRUE))
		return note(UATRAFFIC_HQ, TRUE);
	if (s_letShut)
		return FALSE;
	for (const Print& k : kept)
		if (was.at(k, east) && !will.at(k, east))
			return TRUE;

	// the side where its units come out
	const Bool small_ = plan->getTemplateGeometryInfo().getIsSmall();
	if (plan->isKindOf(KINDOF_FS_WARFACTORY) || plan->isKindOf(KINDOF_FS_BARRACKS))
	{
		const Real out = print.major + 30.0f;
		if (!will.close(at->x + print.c * out, at->y + print.s * out, east))
			return note(UATRAFFIC_OWN_DOOR, TRUE);
	}

	// From here on it is the matter of a player whether he leaves room; a bot is stopped at the first fault
	if (!small_ && was.at(print, east) && !will.at(print, east) && note(UATRAFFIC_BUILDING, bot, plan))
		return TRUE;

	// a yard that nobody can get into or out of any more
	Int lost = 0;
	for (Int k = 0; k < GW * GH; ++k)
		if (was.seen[k] && will.fits[k] && !will.seen[k] && ++lost >= POCKET)
		{
			if (note(UATRAFFIC_YARD, bot))
				return TRUE;
			break;
		}

	if (small_)
		return FALSE;				// it may stand close to a door, as before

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
		const ExitInterface *door = obj->getObjectExitInterface();
		Coord3D out;
		if (door && door->getNaturalRallyPoint(out, FALSE) && was.close(out.x, out.y, east) && !will.close(out.x, out.y, east))
		{
			// nobody may lock the machines of a factory in, not even a friend
			if (note(UATRAFFIC_DOOR, bot || obj->isKindOf(KINDOF_FS_WARFACTORY) || obj->isKindOf(KINDOF_FS_BARRACKS), obj->getTemplate()))
				return TRUE;
		}
		const Print his(obj->getGeometryInfo(), obj->getTemplate(), pos, obj->getOrientation());
		if (was.at(his, east) && !will.at(his, east) && note(UATRAFFIC_BUILDING, bot, obj->getTemplate()))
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
		if (!inBase(pos.x, pos.y, pos.x > MAP_SIDE * 0.5f) && !UABase::yard(pos.x, pos.y, UABase::east(pos.x)))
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
