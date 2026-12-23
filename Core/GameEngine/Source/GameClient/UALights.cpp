// UA build, Rubizh map: everything that shines at night: street lamps, trenches and dugouts, the bases, windows of the town,
// headlights. The light itself is made by the shaders (W3DPostProcess::drawLamps), so a hundred lamps cost little.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/MapObject.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/Drawable.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALights.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UABlackout.h"

#include <unordered_map>

namespace
{
	enum Kind { STEADY, FIRE, BLINK, WINDOW };	// only the kitchen fire, the radio mast and one street lamp are not quite still

	/// a thing that shines: where the lamp hangs on it (forward, left, up), how far it reaches, colour
	struct Spec { const char *name; Real fwd, left, up, radius, r, g, b, halo; Kind kind; };
	/// signal bulbs of the drone export (tools/hangar/hangar.py has the same places): they blink by day too and light up nothing
	struct Bulb { Real fwd, left, up, r, g, b, halo, every, share, phase; };	///< period in seconds, share of it that is bright, start
	const Real HK = 1.30f, HX = -3.0f;
	const Bulb EXPORT_BULBS[] =
	{
		{ -31.0f, -26.0f, 41.4f, 1.0f, 0.16f, 0.10f, 6.0f, 1.8f, 0.45f, 0.0f },			// mast
		{ 22.6f, -13.5f, 24.5f, 1.0f, 0.62f, 0.12f, 6.0f, 1.0f, 0.40f, 0.0f },			// over the gate, by turns
		{ 22.6f, 13.5f, 24.5f, 1.0f, 0.62f, 0.12f, 6.0f, 1.0f, 0.40f, 0.5f },
		{ -33.0f, 0.0f, 26.6f, 0.70f, 0.88f, 1.0f, 4.5f, 1.6f, 0.24f, 0.00f },			// a light that runs along the roof
		{ -20.4f, 0.0f, 26.6f, 0.70f, 0.88f, 1.0f, 4.5f, 1.6f, 0.24f, 0.12f },
		{ -7.8f, 0.0f, 26.6f, 0.70f, 0.88f, 1.0f, 4.5f, 1.6f, 0.24f, 0.24f },
		{ 4.8f, 0.0f, 26.6f, 0.70f, 0.88f, 1.0f, 4.5f, 1.6f, 0.24f, 0.36f },
		{ 17.4f, 0.0f, 26.6f, 0.70f, 0.88f, 1.0f, 4.5f, 1.6f, 0.24f, 0.48f },
		{ 29.6f, -27.4f, 3.0f, 0.35f, 1.0f, 0.45f, 3.5f, 2.0f, 0.35f, 0.00f },			// round the pads
		{ 46.4f, -27.4f, 3.0f, 0.35f, 1.0f, 0.45f, 3.5f, 2.0f, 0.35f, 0.25f },
		{ 46.4f, -10.6f, 3.0f, 0.35f, 1.0f, 0.45f, 3.5f, 2.0f, 0.35f, 0.50f },
		{ 29.6f, -10.6f, 3.0f, 0.35f, 1.0f, 0.45f, 3.5f, 2.0f, 0.35f, 0.75f },
		{ 29.6f, 10.6f, 3.0f, 0.35f, 1.0f, 0.45f, 3.5f, 2.0f, 0.35f, 0.00f },
		{ 46.4f, 10.6f, 3.0f, 0.35f, 1.0f, 0.45f, 3.5f, 2.0f, 0.35f, 0.25f },
		{ 46.4f, 27.4f, 3.0f, 0.35f, 1.0f, 0.45f, 3.5f, 2.0f, 0.35f, 0.50f },
		{ 29.6f, 27.4f, 3.0f, 0.35f, 1.0f, 0.45f, 3.5f, 2.0f, 0.35f, 0.75f },
	};
	const char *EXPORT_NAME = "Ukraine_NewsTent";

	/// prize crates: a golden beat over the box, by day too, and light on the ground around it at night
	const Bulb CRATE_BULB = { 0.0f, 0.0f, 20.0f, 1.0f, 0.78f, 0.25f, 15.0f, 1.3f, 0.92f, 0.0f };
	const Spec CRATE_SPEC = { "", 0.0f, 0.0f, 26.0f, 170.0f, 1.00f, 0.80f, 0.40f, 0.0f, STEADY };

	const Spec SPECS[] =
	{
		{ "UA_RzLamp", 0.0f, 0.0f, 25.0f, 135.0f, 1.00f, 0.72f, 0.36f, 8.0f, STEADY },
		{ "UA_BdLight", 0.0f, 0.0f, 31.0f, 170.0f, 1.00f, 0.78f, 0.46f, 9.0f, STEADY },
		{ "SoccerStadiumLight", 0.0f, 0.0f, 44.0f, 210.0f, 1.00f, 0.84f, 0.56f, 11.0f, STEADY },
		{ "UA_TwFlood", 0.0f, 0.0f, 60.0f, 220.0f, 1.00f, 0.84f, 0.56f, 11.0f, STEADY },
		{ "UA_TwGuard", 0.0f, 0.0f, 40.0f, 130.0f, 0.95f, 0.78f, 0.48f, 6.0f, STEADY },
		{ "UA_TwCtrl", 0.0f, 0.0f, 50.0f, 130.0f, 0.95f, 0.82f, 0.55f, 5.0f, STEADY },
		{ "UA_TwCellar", 12.0f, 0.0f, 13.0f, 70.0f, 0.60f, 0.90f, 0.55f, 4.0f, STEADY },
		{ "UA_TwChurch", 0.0f, 0.0f, 20.0f, 90.0f, 1.00f, 0.72f, 0.38f, 0.0f, STEADY },
		{ "UA_TwMine", 0.0f, 0.0f, 62.0f, 60.0f, 0.90f, 0.12f, 0.07f, 5.0f, BLINK },
		// the lanes: a lantern at every trench, dugout and checkpoint
		{ "UA_RubizhFort", 0.0f, 0.0f, 24.0f, 115.0f, 0.95f, 0.62f, 0.28f, 4.0f, STEADY },
		{ "UA_RubizhPost", 0.0f, 0.0f, 22.0f, 110.0f, 0.95f, 0.62f, 0.28f, 4.0f, STEADY },
		{ "UA_RubizhOkop", 0.0f, 0.0f, 20.0f, 85.0f, 0.90f, 0.58f, 0.26f, 3.0f, STEADY },
		// gate towers (tools/cliff/gatewall.py has the same places): the searchlight with its spot on the road outside, lamps at the
		// foot on both sides, a red signal lamp on the radar of the launcher
		{ "UA_RubizhGateFort", 26.0f, -26.0f, 42.0f, 90.0f, 0.95f, 0.92f, 0.80f, 11.0f, STEADY },
		{ "UA_RubizhGateFort", 120.0f, -40.0f, 14.0f, 210.0f, 0.88f, 0.86f, 0.76f, 0.0f, STEADY },
		{ "UA_RubizhGateFort", 40.0f, 22.0f, 20.0f, 95.0f, 1.00f, 0.72f, 0.36f, 6.0f, STEADY },
		{ "UA_RubizhGateFort", -46.0f, 0.0f, 22.0f, 120.0f, 1.00f, 0.74f, 0.40f, 7.0f, STEADY },
		{ "UA_RubizhGateFort", -22.0f, 13.0f, 57.0f, 24.0f, 0.90f, 0.10f, 0.06f, 5.0f, BLINK },
		{ "UA_RubizhGateFortB", 26.0f, 26.0f, 42.0f, 90.0f, 0.95f, 0.92f, 0.80f, 11.0f, STEADY },
		{ "UA_RubizhGateFortB", 120.0f, 40.0f, 14.0f, 210.0f, 0.88f, 0.86f, 0.76f, 0.0f, STEADY },
		{ "UA_RubizhGateFortB", 40.0f, -22.0f, 20.0f, 95.0f, 1.00f, 0.72f, 0.36f, 6.0f, STEADY },
		{ "UA_RubizhGateFortB", -46.0f, 0.0f, 22.0f, 120.0f, 1.00f, 0.74f, 0.40f, 7.0f, STEADY },
		{ "UA_RubizhGateFortB", -22.0f, -13.0f, 57.0f, 24.0f, 0.90f, 0.10f, 0.06f, 5.0f, BLINK },
		// the bridge over the gate: a lamp under each end of the deck
		{ "UA_BpNet", 0.0f, 34.0f, 22.0f, 100.0f, 1.00f, 0.76f, 0.42f, 6.0f, STEADY },
		{ "UA_BpNet", 0.0f, -34.0f, 22.0f, 100.0f, 1.00f, 0.76f, 0.42f, 6.0f, STEADY },
		// posts on the rampart beside the gate: a searchlight at the near end, a lamp by the dugout
		{ "UA_BpSideA", 8.0f, -36.0f, 15.0f, 110.0f, 0.95f, 0.90f, 0.76f, 8.0f, STEADY },
		{ "UA_BpSideA", -12.0f, 20.0f, 14.0f, 95.0f, 1.00f, 0.70f, 0.34f, 6.0f, STEADY },
		{ "UA_BpSideB", 8.0f, 36.0f, 15.0f, 110.0f, 0.95f, 0.90f, 0.76f, 8.0f, STEADY },
		{ "UA_BpSideB", -12.0f, -20.0f, 14.0f, 95.0f, 1.00f, 0.70f, 0.34f, 6.0f, STEADY },
		// the bases
		{ "UA_RubizhHQ",				0.0f, 0.0f, 85.0f, 250.0f, 0.42f, 0.33f, 0.20f, 0.0f, STEADY },
		{ "UA_BdTents", 10.0f, 0.0f, 14.0f, 90.0f, 0.80f, 0.54f, 0.25f, 0.0f, STEADY },
		{ "UA_BdTentsE", 10.0f, 0.0f, 14.0f, 90.0f, 0.80f, 0.54f, 0.25f, 0.0f, STEADY },
		{ "UA_BdKitchen", 0.0f, 0.0f, 12.0f, 100.0f, 0.95f, 0.50f, 0.18f, 5.0f, FIRE },
		{ "UA_BdRadio", 0.0f, 0.0f, 46.0f, 60.0f, 0.60f, 0.10f, 0.07f, 5.0f, BLINK },
		{ "UA_BdMotorPool", 0.0f, 0.0f, 28.0f, 120.0f, 0.90f, 0.72f, 0.44f, 0.0f, STEADY },
		{ "UA_BdSupplies", 0.0f, 0.0f, 22.0f, 90.0f, 0.85f, 0.62f, 0.34f, 0.0f, STEADY },
		{ "UA_BdNest", 0.0f, 0.0f, 16.0f, 70.0f, 0.85f, 0.54f, 0.25f, 3.0f, STEADY },
		{ "UA_BdAA", 0.0f, 0.0f, 16.0f, 70.0f, 0.80f, 0.50f, 0.24f, 0.0f, STEADY },
		// light falls out of the gate of the drone export
		{ "Ukraine_NewsTent", 38.0f, 0.0f, 20.0f, 135.0f, 0.95f, 0.76f, 0.46f, 0.0f, STEADY },
		// the airfield
		{ "UA_AfPillbox", 0.0f, 0.0f, 22.0f, 95.0f, 0.90f, 0.42f, 0.18f, 4.0f, STEADY },
		{ "UA_AfHangar", 40.0f, 0.0f, 34.0f, 150.0f, 0.95f, 0.78f, 0.50f, 0.0f, STEADY },
		{ "UA_AfMedTower", 0.0f, 0.0f, 40.0f, 120.0f, 0.40f, 0.80f, 0.42f, 0.0f, STEADY },
		{ "GuardTower", 0.0f, 0.0f, 40.0f, 130.0f, 0.95f, 0.78f, 0.48f, 6.0f, STEADY },
	};

	/// houses that have people in them
	const char *HOUSES[] = { "StanApartment02", "GermanTownHouse1", "AsianApartmentSingle01", "GermanTownHouse2", "StanApartment01", "AsianRetailStore01",
		"ConvienceStore", "AsianOffice01", "SovietBuilding", "GasStation", "FarmHouse", "RiverHouse01", "RiverHouse02",
		"UA_TwBlock5", "UA_TwBlockS", "UA_TwBlockHit", "UA_TwTower9", "UA_TwOldA", "UA_TwShop", "UA_TwFood", "UA_TwPharm", "UA_TwPost", "UA_TwHall", "UA_TwGas",
		"UA_TwHut", "UA_TwHutB", "UA_TwHutC", "UA_TwHutT", "UA_TwHutU" };

	struct Source
	{
		Coord3D pos;
		ObjectID owner;			///< INVALID_ID = a part of the map
		Real fwd, up;			///< headlights: before the vehicle
		Real radius, r, g, b, halo;
		Kind kind;
		Int base;				///< side whose base it stands in
		Bool moves, secret;		///< secret = shown only where the player sees right now
		UnsignedInt seed;
		const Bulb *bulb;		///< a signal bulb, else null
	};
	Bool s_bulbs = FALSE;		///< there are signal bulbs: collect by day too
	std::vector<Source> s_sources;
	UnsignedInt s_when = 0;

	const Spec *specOf( const char *name )
	{
		for (const Spec& s : SPECS)
			if (strcmp(s.name, name) == 0)
				return &s;
		return nullptr;
	}

	Bool isHouse( const char *name )
	{
		for (const char *h : HOUSES)
			if (strcmp(h, name) == 0)
				return TRUE;
		return FALSE;
	}

	/// What the tables say about a kind of thing. It is asked once a second for every thing on the map, so the names are
	/// compared only the first time (that comparing took 20 ms, a visible jerk every second).
	enum What { NOTHING, CRATE, SPEC, HOUSE, MACHINE };	///< MACHINE: any other building or vehicle
	std::unordered_map<const ThingTemplate *, What> s_what;
	struct MapLamp { const char *name; Coord3D at; Real angle; };	///< a copy, so nothing hangs when the map goes away
	std::vector<MapLamp> s_mapLamps;	///< lamps that are only a part of the map
	Bool s_mapRead = FALSE;

	What whatOf( const ThingTemplate *t )
	{
		const auto found = s_what.find(t);
		if (found != s_what.end())
			return found->second;
		const char *name = t->getName().str();
		What w = NOTHING;
		if (strncmp(name, "UA_Drop", 7) == 0 || strncmp(name, "UA_AfCrate", 10) == 0)
			w = CRATE;
		else if (specOf(name))
			w = SPEC;
		else if (isHouse(name))
			w = HOUSE;
		else if (t->isKindOf(KINDOF_STRUCTURE) || t->isKindOf(KINDOF_VEHICLE))
			w = MACHINE;
		s_what[t] = w;
		return w;
	}

	void put( const Spec& s, const Coord3D& at, Real angle, ObjectID owner, Bool secret )
	{
		Source q;
		const Real c = Cos(angle), n = Sin(angle);
		q.pos.x = at.x + s.fwd * c - s.left * n;
		q.pos.y = at.y + s.fwd * n + s.left * c;
		q.pos.z = at.z + s.up;
		q.owner = owner; q.fwd = q.up = 0.0f;
		q.radius = s.radius; q.r = s.r; q.g = s.g; q.b = s.b; q.halo = s.halo; q.kind = s.kind;
		q.base = UABlackout_baseAt(&q.pos);
		q.moves = FALSE; q.secret = secret; q.bulb = nullptr;
		q.seed = (UnsignedInt)(at.x * 7.0f) * 73856093u ^ (UnsignedInt)(at.y * 7.0f) * 19349663u;
		q.seed ^= q.seed >> 15;
		s_sources.push_back(q);
	}

	/// a thing may have several lamps: one line of the table for each
	void putAll( const char *name, const Coord3D& at, Real angle, ObjectID owner, Bool secret )
	{
		for (const Spec& s : SPECS)
			if (strcmp(s.name, name) == 0)
				put(s, at, angle, owner, secret);
	}

	void look()
	{
		s_sources.clear();
		s_bulbs = FALSE;
		// lamps and decorations that the game keeps as pictures, not as things: they are known only from the map
		std::vector<const Object *> buildings;
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->isKindOf(KINDOF_STRUCTURE) && !obj->isEffectivelyDead() && UAHud_sideOfObject(obj) != 0)
				buildings.push_back(obj);
		if (!s_mapRead)
		{
			s_mapRead = TRUE;
			for (MapObject *m = MapObject::getFirstMapObject(); m; m = m->getNext())
			{
				const ThingTemplate *t = m->getThingTemplate();
				const Spec *spec = t && (t->isKindOf(KINDOF_CLEARED_BY_BUILD) || t->isKindOf(KINDOF_PROP)) ? specOf(t->getName().str()) : nullptr;
				if (spec)
					s_mapLamps.push_back({ spec->name, *m->getLocation(), m->getAngle() });
			}
		}
		for (const MapLamp& m : s_mapLamps)
		{
			Coord3D at = m.at;
			// somebody has built over it
			Bool gone = FALSE;
			for (const Object *b : buildings)
			{
				const Real dx = b->getPosition()->x - at.x, dy = b->getPosition()->y - at.y, r = b->getGeometryInfo().getMajorRadius();
				if (dx * dx + dy * dy < r * r) { gone = TRUE; break; }
			}
			if (gone)
				continue;
			at.z += TheTerrainLogic->getGroundHeight(at.x, at.y);
			putAll(m.name, at, m.angle, INVALID_ID, FALSE);
		}

		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!obj->getTemplate())
				continue;
			const What what = whatOf(obj->getTemplate());
			if (what == NOTHING)
				continue;
			const char *name = obj->getTemplate()->getName().str();
			// a crate has no health: the game counts it as dead from the start
			if (what == CRATE)
			{
				put(CRATE_SPEC, *obj->getPosition(), 0.0f, obj->getID(), FALSE);
				const Spec beat = { name, 0.0f, 0.0f, CRATE_BULB.up, 0.0f, CRATE_BULB.r, CRATE_BULB.g, CRATE_BULB.b, CRATE_BULB.halo, BLINK };
				put(beat, *obj->getPosition(), 0.0f, obj->getID(), FALSE);
				s_sources.back().bulb = &CRATE_BULB;
				s_bulbs = TRUE;
				continue;
			}
			if (obj->isEffectivelyDead() || obj->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION))
				continue;
			const Int side = UAHud_sideOfObject(obj);
			if (what == SPEC)
			{
				putAll(name, *obj->getPosition(), obj->getOrientation(), obj->getID(), side != 0);
				if (strcmp(name, EXPORT_NAME) == 0)
					for (const Bulb& u : EXPORT_BULBS)
					{
						const Spec one = { name, (u.fwd + HX) * HK, u.left * HK, u.up * HK, 0.0f, u.r, u.g, u.b, u.halo, BLINK };
						put(one, *obj->getPosition(), obj->getOrientation(), obj->getID(), TRUE);
						s_sources.back().bulb = &u;
						s_bulbs = TRUE;
					}
				continue;
			}
			const Real size = obj->getGeometryInfo().getMajorRadius();
			if (what == HOUSE)
			{
				// light falls out of the windows on two sides; some people sleep, some watch television
				const UnsignedInt h = obj->getID() * 2654435761u;
				const Bool tv = (h >> 13) % 9 == 0;
				Spec s = { name, size * 0.95f, size * 0.25f, 17.0f, size * 0.9f + 62.0f, tv ? 0.40f : 0.88f, tv ? 0.50f : 0.60f, tv ? 0.66f : 0.30f, 0.0f, WINDOW };
				if ((h >> 8) % 100 < 88)
					put(s, *obj->getPosition(), obj->getOrientation(), obj->getID(), FALSE);
				s.fwd = -s.fwd; s.left = -s.left; s.r = 0.84f; s.g = 0.56f; s.b = 0.27f;
				if ((h >> 18) % 100 < 72)
					put(s, *obj->getPosition(), obj->getOrientation(), obj->getID(), FALSE);
				continue;
			}
			if (side == 0)
				continue;
			if (obj->isKindOf(KINDOF_STRUCTURE))
			{
				if (size < 12.0f)
					continue;
				// buildings of the players: a lamp over the entrance
				const Bool shop = obj->isKindOf(KINDOF_FS_WARFACTORY) || obj->isKindOf(KINDOF_FS_AIRFIELD) || obj->isKindOf(KINDOF_FS_POWER);
				const Spec s = { name, size * 0.95f, 0.0f, 26.0f, size * 1.1f + 62.0f, 0.92f, shop ? 0.72f : 0.65f, shop ? 0.46f : 0.34f, 0.0f, STEADY };
				put(s, *obj->getPosition(), obj->getOrientation(), obj->getID(), TRUE);
			}
			else if (obj->isKindOf(KINDOF_VEHICLE) && !obj->isKindOf(KINDOF_AIRCRAFT) && !obj->isKindOf(KINDOF_DRONE))
			{
				const Spec s = { name, 0.0f, 0.0f, 8.0f, 52.0f, 0.70f, 0.60f, 0.40f, 0.0f, STEADY };
				put(s, *obj->getPosition(), 0.0f, obj->getID(), TRUE);
				s_sources.back().moves = TRUE;
				s_sources.back().fwd = size + 26.0f;
				s_sources.back().up = 9.0f;
			}
		}
	}
}

void UALights_forget()
{
	s_sources.clear();
	s_what.clear();
	s_mapLamps.clear();
	s_mapRead = FALSE;
	s_when = 0;
}

Int UALights_collect( Real night, UALight *out, Int most )
{
	// lamps go on when it is getting dark
	const Real power = min(1.0f, max(0.0f, (night - 0.35f) * 2.2f));
	const Bool day = power <= 0.0f;
	if (!TheTacticalView || !ThePlayerList || !ThePartitionManager || !TheTerrainLogic || !TheGameLogic)
		return 0;
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (s_when == 0 || frame + 1 < s_when || frame >= s_when + LOGICFRAMES_PER_SECOND)
	{
		if (frame + 1 < s_when)
			UALights_forget();	// another match
		s_when = frame + 1;
		look();
	}
	const Int me = ThePlayerList->getLocalPlayer()->getPlayerIndex(), w = TheDisplay->getWidth(), h = TheDisplay->getHeight();
	const Real t = (timeGetTime() % 3600000u) / 1000.0f;
	Int n = 0;
	for (const Source& s : s_sources)
	{
		if (n >= most)
			break;
		if (UABlackout_isDark(s.base) || (day && !s.bulb))
			continue;
		Coord3D at = s.pos;
		if (s.owner != INVALID_ID)
		{
			const Object *obj = TheGameLogic->findObjectByID(s.owner);
			if (!obj || (obj->isEffectivelyDead() && !obj->isKindOf(KINDOF_CRATE)))
				continue;
			if (s.moves)
			{
				const Drawable *d = obj->getDrawable();
				if (!d || d->isDrawableEffectivelyHidden() || obj->getContainedBy())
					continue;
				const Coord3D *p = d->getPosition();
				const Real a = d->getOrientation();
				at.x = p->x + s.fwd * Cos(a); at.y = p->y + s.fwd * Sin(a); at.z = p->z + s.up;
				if (UABlackout_isDark(UABlackout_baseAt(&at)))
					continue;
			}
		}
		ICoord2D c;
		if (TheTacticalView->worldToScreenTriReturn(&at, &c) == View::WTS_INVALID || c.x < -w / 5 || c.x > w + w / 5 || c.y < -h / 5 || c.y > h + h / 3)
			continue;
		Coord3D ground = at;
		const CellShroudStatus seen = ThePartitionManager->getShroudStatusForPlayer(me, &ground);
		if (seen == CELLSHROUD_SHROUDED || (s.secret && seen != CELLSHROUD_CLEAR))
			continue;

		if (s.bulb)
		{
			const Real beat = t / s.bulb->every + 1.0f - s.bulb->phase, part = beat - floorf(beat);
			if (part >= s.bulb->share)
				continue;
			const Real p = Sin(part / s.bulb->share * PI) * (0.75f + 0.25f * power);
			UALight& o = out[n++];
			o.pos = at;
			o.radius = 0.0f;
			o.r = s.r * p; o.g = s.g * p; o.b = s.b * p;
			o.halo = s.halo;
			continue;
		}
		Real p = power;
		const Real shift = (Real)(s.seed % 1000u) * 0.0173f;
		if (s.kind == FIRE)
			p *= 0.91f + 0.05f * Sin(t * 5.1f + shift) + 0.04f * Sin(t * 8.7f + shift * 2.3f);
		else if (s.kind == BLINK)
		{
			const Real beat = t * 0.6f + shift, part = beat - floorf(beat);
			p *= part < 0.45f ? Sin(part / 0.45f * PI) : 0.0f;
		}
		else if (s.kind == WINDOW && s.b > s.r)
			p *= 0.90f + 0.10f * Sin(t * 1.3f + shift) * Sin(t * 3.1f + shift);
		else if (s.halo > 0.0f && s.owner == INVALID_ID && s.seed % 23u == 7u)
		{
			// a tired lamp: it shines quietly and winks for a moment every ten seconds or so
			const Real beat = t * 0.09f + shift, part = beat - floorf(beat);
			if (part > 0.94f)
				p *= Sin(part * 900.0f) > 0.1f ? 1.0f : 0.25f;
		}
		if (p <= 0.01f)
			continue;
		UALight& o = out[n++];
		o.pos = at;
		o.radius = s.radius;
		// the tone of all lamps: deep amber, as from an old bulb
		o.r = s.r * p; o.g = s.g * 0.87f * p; o.b = s.b * 0.58f * p;
		o.halo = s.halo;
	}
	return n;
}
