// UA build, Rubizh map: soft ground in the rain, see UAMud.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/MapObject.h"
#include "Common/RandomValue.h"
#include "Common/TerrainTypes.h"
#include "GameClient/TerrainRoads.h"
#include "GameClient/TerrainVisual.h"
#include "GameClient/UAWeather.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UAMud.h"

#include <vector>

namespace
{
	// The one switch of the balance. TRUE: rain does not slow vehicles down on roads, asphalt and concrete.
	// FALSE: as before the mud: 0.7 and 0.8 there, too; the mud, the ruts and the spinning stay where they are.
	const Bool FIRM_ROADS = TRUE;
	const Real TRACKS_ROAD = FIRM_ROADS ? 1.0f : 0.7f, WHEELS_ROAD = FIRM_ROADS ? 1.0f : 0.8f;

	enum { CELL = 10 };								///< world units, as the ground of the map
	enum { TURN = 210, SPIN_CHANCE = 60, SPIN_SHORTEST = 20, SPIN_LONGER = 16 };	///< once in a turn of 7 seconds a vehicle may spin, in logic frames
	// with the spinning the average stays what it was before the mud had places: tracks 0.7, wheels 0.8
	const Real TRACKS = 0.74f, WHEELS = 0.84f, TRACKS_SPIN = 0.40f, WHEELS_SPIN = 0.40f;

	std::vector<UnsignedByte> s_soft;				///< per cell: 0 = firm, 1 = earth, 2 = grass
	Int s_wide = 0, s_high = 0;
	Bool s_known = FALSE;

	/// Whole numbers only: the same cells on every kind of processor
	void pave( Int ax, Int ay, Int bx, Int by, Int half )
	{
		const Int64 ex = bx - ax, ey = by - ay, length = ex * ex + ey * ey, reach = (Int64)half * half;
		const Int x0 = max(0, (min(ax, bx) - half) / CELL), x1 = min(s_wide - 1, (max(ax, bx) + half) / CELL);
		const Int y0 = max(0, (min(ay, by) - half) / CELL), y1 = min(s_high - 1, (max(ay, by) + half) / CELL);
		for (Int y = y0; y <= y1; ++y)
			for (Int x = x0; x <= x1; ++x)
			{
				const Int64 px = x * CELL + CELL / 2 - ax, py = y * CELL + CELL / 2 - ay, along = px * ex + py * ey;
				Bool on;
				if (along <= 0)
					on = px * px + py * py <= reach;
				else if (along >= length)
					on = (px - ex) * (px - ex) + (py - ey) * (py - ey) <= reach;
				else
				{
					const Int64 off = px * ey - py * ex;
					on = off * off <= reach * length;
				}
				if (on)
					s_soft[y * s_wide + x] = 0;
			}
	}

	void learn()
	{
		s_known = TRUE;
		Region3D all;
		TheTerrainLogic->getExtent(&all);
		s_wide = REAL_TO_INT_FLOOR(all.hi.x / CELL);
		s_high = REAL_TO_INT_FLOOR(all.hi.y / CELL);
		if (s_wide <= 0 || s_high <= 0 || !TheTerrainVisual)
		{
			s_wide = s_high = 0;
			return;
		}
		s_soft.assign(s_wide * s_high, 0);
		Int soft = 0;
		const TerrainType *last = nullptr;		// neighbours are mostly the same ground, so the names are read rarely
		UnsignedByte lastSoft = 0;
		for (Int y = 0; y < s_high; ++y)
			for (Int x = 0; x < s_wide; ++x)
			{
				TerrainType *kind = TheTerrainVisual->getTerrainTile(x * CELL + CELL * 0.5f, y * CELL + CELL * 0.5f);
				if (kind != last)
				{
					const char *name = kind ? kind->getName().str() : "";
					lastSoft = strstr(name, "Grass") ? 2 : strstr(name, "Dirt") ? 1 : 0;
					last = kind;
				}
				s_soft[y * s_wide + x] = lastSoft;
			}
		// roads lie on the ground as strips of their own, below them the map still says "grass"
		for (MapObject *a = MapObject::getFirstMapObject(); a; a = a->getNext())
		{
			MapObject *b = a->getNext();
			if (!b || !a->getFlag(FLAG_ROAD_POINT1) || !b->getFlag(FLAG_ROAD_POINT2))
				continue;
			TerrainRoadType *road = TheTerrainRoads ? TheTerrainRoads->findRoad(a->getName()) : nullptr;
			const Int half = road ? REAL_TO_INT_FLOOR(road->getRoadWidth()) * 45 / 100 : 15;
			pave(REAL_TO_INT_FLOOR(a->getLocation()->x), REAL_TO_INT_FLOOR(a->getLocation()->y), REAL_TO_INT_FLOOR(b->getLocation()->x), REAL_TO_INT_FLOOR(b->getLocation()->y), half);
		}
		UnsignedInt sum = 2166136261u;
		for (UnsignedByte s : s_soft)
		{
			soft += s != 0;
			sum = (sum ^ s) * 16777619u;
		}
		fprintf(stderr, "[UAMUD] %d of %d cells are soft, checksum %08x\n", soft, s_wide * s_high, sum);	// has to be equal on every computer
	}

	Int kindAt( Real x, Real y )
	{
		if (!s_known)
			learn();
		const Int cx = REAL_TO_INT_FLOOR(x / CELL), cy = REAL_TO_INT_FLOOR(y / CELL);
		return cx >= 0 && cy >= 0 && cx < s_wide && cy < s_high ? s_soft[cy * s_wide + cx] : 0;
	}

	Bool inMud( const Object *obj )
	{
		return UAWeather_mud() && obj->getLayer() == LAYER_GROUND && UAMud_soft(obj->getPosition()->x, obj->getPosition()->y);
	}

	/// the moments come from the number of the vehicle and the frame
	Bool spinsNow( const Object *obj )
	{
		const UnsignedInt id = (UnsignedInt)obj->getID(), at = TheGameLogic->getFrame() + id * 37u, in = at % TURN;
		UnsignedInt h = (id * 374761393u + (at / TURN) * 668265263u + GetGameLogicRandomSeed());
		h = (h ^ (h >> 13)) * 1274126177u;
		h ^= h >> 16;
		if (h % 100 >= SPIN_CHANCE)
			return FALSE;
		const UnsignedInt lasts = SPIN_SHORTEST + (h >> 8) % SPIN_LONGER, begins = (h >> 14) % (TURN - lasts);
		return in >= begins && in < begins + lasts;
	}
}

void UAMud_newGame()
{
	s_known = FALSE;
	s_soft.clear();
	s_wide = s_high = 0;
}

Bool UAMud_soft( Real x, Real y )
{
	return kindAt(x, y) != 0;
}

Bool UAMud_turf( Real x, Real y )
{
	return kindAt(x, y) == 2;
}

void UAMud_speed( const Object *obj, Int appearance, Real *now, Real *usual )
{
	*now = *usual = 1.0f;
	const Bool tracks = appearance == LOCO_TREADS, wheels = appearance == LOCO_WHEELS_FOUR || appearance == LOCO_MOTORCYCLE;
	if ((!tracks && !wheels) || !UAWeather_mud())
		return;
	if (!inMud(obj))
	{
		*now = *usual = tracks ? TRACKS_ROAD : WHEELS_ROAD;
		return;
	}
	*usual = tracks ? TRACKS : WHEELS;
	*now = !spinsNow(obj) ? *usual : tracks ? TRACKS_SPIN : WHEELS_SPIN;
}

Bool UAMud_spins( const Object *obj )
{
	return inMud(obj) && spinsNow(obj);
}
