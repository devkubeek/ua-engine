// UA build, Rubizh map: what closes the view. See UASight.h, the rules themselves are in UASightGrid.h.
// The trees of the map are drawn by the client only, so the logic keeps its own list of them: made from the map file, not from the picture.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/MapObject.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UASight.h"
#include "GameLogic/UASightGrid.h"

namespace
{
	enum { EYE = 12 * UASightGrid::UP, EYE_HOUSE = 34 * UASightGrid::UP, EYE_TOWER = 60 * UASightGrid::UP };
	const Real TREE_MIN_HEIGHT = 10.0f;			///< bushes and reed are lower and hide nobody
	const Real TREE_RADIUS = 7.0f;				///< as in W3DTreeBuffer: the tree falls on the screen and here at the same moment
	const Real BUCKET = 100.0f;

	struct Tree { Coord3D at; Bool fallen; };

	Bool s_on = FALSE;
	UASightGrid s_grid;
	std::vector<Tree> s_trees;
	std::vector<std::vector<Int>> s_buckets;	///< trees by place, for the vehicles
	Int s_bucketsX = 0, s_bucketsY = 0;
	std::vector<Int> s_fresh;					///< fallen since the last look around
	// for the self-test, the game does not ask for them
	Int s_looks = 0, s_squares = 0, s_closed = 0, s_hidden = 0;
	Real s_ms = 0.0f;

	Bool rubizh()
	{
		AsciiString map = TheGlobalData->m_mapName;
		map.toLower();
		return strstr(map.str(), "ua rubizh 2") != nullptr;
	}

	void fell( Int i )
	{
		Tree& t = s_trees[i];
		if (t.fallen)
			return;
		t.fallen = TRUE;
		s_grid.tree(REAL_TO_INT(t.at.x), REAL_TO_INT(t.at.y), -1);
		s_fresh.push_back(i);
	}

	template <class F> void treesNear( const Coord3D& at, Real reach, F what )
	{
		const Int x0 = max(0, (Int)REAL_TO_INT_FLOOR((at.x - reach) / BUCKET)), x1 = min(s_bucketsX - 1, (Int)REAL_TO_INT_FLOOR((at.x + reach) / BUCKET));
		const Int y0 = max(0, (Int)REAL_TO_INT_FLOOR((at.y - reach) / BUCKET)), y1 = min(s_bucketsY - 1, (Int)REAL_TO_INT_FLOOR((at.y + reach) / BUCKET));
		for (Int y = y0; y <= y1; ++y)
			for (Int x = x0; x <= x1; ++x)
				for (Int i : s_buckets[y * s_bucketsX + x])
					if (!s_trees[i].fallen)
						what(i);
	}
}

void UASight_reset()
{
	s_on = FALSE;
	s_grid.reset(0, 0);
	s_trees.clear();
	s_buckets.clear();
	s_fresh.clear();
	s_bucketsX = s_bucketsY = 0;
}

void UASight_newGame( Bool wanted, Bool trees )
{
	UASight_reset();
	if (!rubizh())
		return;
	Region3D all;
	TheTerrainLogic->getExtent(&all);
	const Int w = REAL_TO_INT_FLOOR(all.hi.x / UASightGrid::STEP), h = REAL_TO_INT_FLOOR(all.hi.y / UASightGrid::STEP);
	if (w <= 0 || h <= 0)
		return;
	s_grid.reset(w, h);
	for (Int y = 0; y < h; ++y)
		for (Int x = 0; x < w; ++x)
			s_grid.setGround(x, y, REAL_TO_INT_FLOOR(TheTerrainLogic->getGroundHeight((x + 0.5f) * UASightGrid::STEP, (y + 0.5f) * UASightGrid::STEP) * UASightGrid::UP));
	s_bucketsX = REAL_TO_INT_FLOOR(all.hi.x / BUCKET) + 1;
	s_bucketsY = REAL_TO_INT_FLOOR(all.hi.y / BUCKET) + 1;
	s_buckets.resize(s_bucketsX * s_bucketsY);
	for (MapObject *o = MapObject::getFirstMapObject(); o && trees; o = o->getNext())
	{
		const ThingTemplate *plan = o->getThingTemplate();
		if (!plan || !plan->isKindOf(KINDOF_OPTIMIZED_TREE) || plan->getTemplateGeometryInfo().getMaxHeightAbovePosition() < TREE_MIN_HEIGHT)
			continue;
		Tree t;
		t.at = *o->getLocation();
		if (t.at.x < 0.0f || t.at.y < 0.0f || t.at.x >= all.hi.x || t.at.y >= all.hi.y)
			continue;
		t.at.z += TheTerrainLogic->getGroundHeight(t.at.x, t.at.y);
		t.fallen = FALSE;
		s_grid.tree(REAL_TO_INT(t.at.x), REAL_TO_INT(t.at.y), 1);
		s_buckets[REAL_TO_INT_FLOOR(t.at.y / BUCKET) * s_bucketsX + REAL_TO_INT_FLOOR(t.at.x / BUCKET)].push_back((Int)s_trees.size());
		s_trees.push_back(t);
	}
	s_on = wanted;
	s_looks = s_squares = s_closed = s_hidden = 0;
	s_ms = 0.0f;
	fprintf(stderr, "[UASIGHT] %s, %d trees\n", s_on ? "on" : "off", (Int)s_trees.size());
}

Bool UASight_on()
{
	return s_on;
}

Bool UASight_flies( const Object *obj )
{
	return obj->isAirborneTarget() || obj->isKindOf(KINDOF_PROJECTILE);
}

Bool UASight_isBlocked( const Object *viewer )
{
	// scans, pings and the like are none of these three
	return s_on && (viewer->isKindOf(KINDOF_INFANTRY) || viewer->isKindOf(KINDOF_VEHICLE) || viewer->isKindOf(KINDOF_STRUCTURE))
		&& !viewer->isKindOf(KINDOF_AIRCRAFT) && !UASight_flies(viewer);
}

Int UASight_eye( const Object *viewer )
{
	if (strstr(viewer->getTemplate()->getName().str(), "WatchTower"))
		return EYE_TOWER;
	return viewer->isKindOf(KINDOF_STRUCTURE) || viewer->getContainedBy() ? EYE_HOUSE : EYE;
}

Bool UASight_square( const Coord3D *from, Int eye, Real midX, Real midY, Real size )
{
	return s_grid.seesSquare(REAL_TO_INT(from->x), REAL_TO_INT(from->y), eye, REAL_TO_INT(midX), REAL_TO_INT(midY), REAL_TO_INT(size));
}

Bool UASight_hides( const Object *viewer, const Object *target )
{
	if (!UASight_isBlocked(viewer) || UASight_flies(target) || !(target->isKindOf(KINDOF_INFANTRY) || target->isKindOf(KINDOF_VEHICLE)))
		return FALSE;
	const Player *player = viewer->getControllingPlayer();
	if (!player || target->getShroudedStatus(player->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR)
		return FALSE;
	const Coord3D *a = viewer->getPosition(), *b = target->getPosition();
	const Real dx = a->x - b->x, dy = a->y - b->y, range = viewer->getShroudClearingRange();
	// too far to see it anyway: the rules of the stock game are enough
	if (dx * dx + dy * dy > range * range)
		return FALSE;
	const Bool hidden = !s_grid.sees(REAL_TO_INT(a->x), REAL_TO_INT(a->y), UASight_eye(viewer), REAL_TO_INT(b->x), REAL_TO_INT(b->y));
	s_hidden += hidden;
	return hidden;
}

void UASight_count( Int squares, Int closed, Real ms )
{
	++s_looks;
	s_squares += squares;
	s_closed += closed;
	s_ms += ms;
}

void UASight_print()
{
	Int fallen = 0;
	for (const Tree& t : s_trees)
		fallen += t.fallen;
	const UnsignedInt frame = max(1u, (UnsignedInt)TheGameLogic->getFrame());
	fprintf(stderr, "[UASIGHT] %s, frame %u: %d looks, %d%% of the squares closed, %.4f ms a logic frame, %d times a target was hidden, %d of %d trees fallen\n",
		s_on ? "on" : "off", frame, s_looks, s_squares ? (Int)(100.0 * s_closed / s_squares) : 0, s_ms / frame, s_hidden, fallen, (Int)s_trees.size());
}

UnsignedInt UASight_memory()
{
	// the stock five seconds would show everybody who has just gone into a wood
	return s_on ? min((UnsignedInt)LOGICFRAMES_PER_SECOND, (UnsignedInt)TheGlobalData->m_unlookPersistDuration) : TheGlobalData->m_unlookPersistDuration;
}

void UASight_moved( const Object *unit )
{
	if (s_trees.empty() || unit->getCrusherLevel() <= 1 || unit->isKindOf(KINDOF_IMMOBILE))
		return;
	const GeometryInfo& geom = unit->getGeometryInfo();
	Real reach = geom.getMajorRadius();
	if (geom.getGeomType() == GEOMETRY_BOX && reach > geom.getMinorRadius())
		reach = geom.getMinorRadius();
	reach += TREE_RADIUS;
	const Coord3D pos = *unit->getPosition();
	treesNear(pos, reach, [&]( Int i )
	{
		Coord3D d = s_trees[i].at;
		d.sub(pos);
		if (d.lengthSqr() < reach * reach)
			fell(i);
	});
}

void UASight_built( const Coord3D *pos, const GeometryInfo& geom, Real angle )
{
	if (s_trees.empty())
		return;
	const GeometryInfo tree(GEOMETRY_CYLINDER, false, 5 * TREE_RADIUS, 2 * TREE_RADIUS, 2 * TREE_RADIUS);
	treesNear(*pos, geom.getBoundingCircleRadius() + 2 * TREE_RADIUS, [&]( Int i )
	{
		if (ThePartitionManager->geomCollidesWithGeom(pos, geom, angle, &s_trees[i].at, tree, 0.0f))
			fell(i);
	});
}

void UASight_logicUpdate()
{
	if (s_fresh.empty() || TheGameLogic->getFrame() % LOGICFRAMES_PER_SECOND != 0)
		return;
	const std::vector<Int> fresh = s_fresh;
	s_fresh.clear();
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!UASight_isBlocked(obj) || obj->isEffectivelyDead())
			continue;
		const Real range = obj->getShroudClearingRange();
		if (range <= 0.0f)
			continue;
		const Coord3D *at = obj->getPosition();
		for (Int i : fresh)
		{
			const Real dx = s_trees[i].at.x - at->x, dy = s_trees[i].at.y - at->y;
			if (dx * dx + dy * dy < range * range)
			{
				obj->handlePartitionCellMaintenance();
				break;
			}
		}
	}
}

void UASight_xfer( Xfer *xfer )
{
	xfer->xferBool(&s_on);
	Int count = 0;
	for (const Tree& t : s_trees)
		count += t.fallen;
	xfer->xferInt(&count);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		for (Int k = 0; k < count; ++k)
		{
			Int i = 0;
			xfer->xferInt(&i);
			if (i >= 0 && i < (Int)s_trees.size())
				fell(i);
		}
		s_fresh.clear();		// the looks themselves are in the saved game
		return;
	}
	for (Int i = 0; i < (Int)s_trees.size(); ++i)
		if (s_trees[i].fallen)
			xfer->xferInt(&i);
}
