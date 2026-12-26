// UA build, Rubizh map: borders on the ground while a building is being placed. See UABorders.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/UABorders.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UARange.h"
#include "GameClient/UAStrikes.h"
#include "GameClient/UAWeather.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/UATraffic.h"

#include <map>

namespace
{
	const Real AROUND = 330.0f;			///< how far from the new building borders are shown
	const Real CAR = 40.0f;				///< a gap that a large vehicle passes, as in UATraffic.cpp
	const Real TOUCH = 4.0f;			///< closer than this it is a wall, not a gap
	const Real STEP = 8.0f, DASH = 6.0f, GLOW = 9.0f;

	struct Spot { Real x, y; };

	/// the ground of a building: its box with the border of the rule, and the way out in front of it
	struct Plot
	{
		Real x, y, c, s, major, minor, exit;
		Bool round;
		Plot() : x(0), y(0), c(1), s(0), major(0), minor(0), exit(0), round(FALSE) { }
		Plot( const GeometryInfo& geo, const ThingTemplate *what, const Coord3D& at, Real angle, Real border )
			: x(at.x), y(at.y), c(cosf(angle)), s(sinf(angle))
		{
			const Real wide = border + what->getFactoryExtraBibWidth();
			round = geo.getGeomType() != GEOMETRY_BOX;
			major = geo.getMajorRadius() + wide;
			minor = (round ? geo.getMajorRadius() : geo.getMinorRadius()) + wide;
			exit = what->getFactoryExitWidth();
		}
		Spot world( Real u, Real v ) const { const Spot p = { x + u * c - v * s, y + u * s + v * c }; return p; }
		/// how far a place is from the box, 0 = inside; the nearest place of the box
		Real gap( const Spot& p, Spot *near_ ) const
		{
			const Real dx = p.x - x, dy = p.y - y, u = dx * c + dy * s, v = dy * c - dx * s;
			const Real nu = max(-major, min(major, u)), nv = max(-minor, min(minor, v));
			*near_ = world(nu, nv);
			return sqrtf(sqr(u - nu) + sqr(v - nv));
		}
		/// place t (0..4) on the border of the box, one side after the other
		Spot edge( Real t ) const
		{
			const Int side = min(3, (Int)t);
			const Real f = (t - side) * 2.0f - 1.0f;
			switch (side)
			{
				case 0:		return world(major, f * minor);
				case 1:		return world(-f * major, minor);
				case 2:		return world(-major, -f * minor);
				default:	return world(f * major, -minor);
			}
		}
		/// what vehicles cannot drive over: without the soft edges of the yard (ThingTemplate::uaSoftEdge)
		Plot walls( const ThingTemplate *what ) const
		{
			Plot w = *this;
			const Real *soft = what->uaSoftEdge();
			if (round)
				return w;
			const Spot m = world(0.5f * (soft[1] - soft[0]), 0.5f * (soft[3] - soft[2]));
			w.x = m.x;
			w.y = m.y;
			w.major = max(1.0f, major - 0.5f * (soft[0] + soft[1]));
			w.minor = max(1.0f, minor - 0.5f * (soft[2] + soft[3]));
			return w;
		}
		Bool sameAs( const Plot& o ) const { return x == o.x && y == o.y && c == o.c && s == o.s && major == o.major && minor == o.minor && exit == o.exit; }
	};

	/// do two boxes of ground overlap
	Bool overlap( const Plot& a, const Plot& b )
	{
		const Plot *both[2] = { &a, &b };
		for (Int k = 0; k < 2; ++k)
		{
			const Plot& p = *both[k];
			const Plot& q = *both[1 - k];
			const Real dx = q.x - p.x, dy = q.y - p.y, cc = fabsf(p.c * q.c + p.s * q.s), ss = fabsf(p.s * q.c - p.c * q.s);
			if (fabsf(dx * p.c + dy * p.s) >= p.major + q.major * cc + q.minor * ss || fabsf(dy * p.c - dx * p.s) >= p.minor + q.major * ss + q.minor * cc)
				return FALSE;
		}
		return TRUE;
	}

	Plot wayOut( const Plot& p )
	{
		Plot w = p;
		const Spot m = p.world(p.major + p.exit * 0.5f, 0.0f);
		w.x = m.x;
		w.y = m.y;
		w.major = p.exit * 0.5f;
		w.exit = 0.0f;
		return w;
	}

	/// the narrowest gap between two boxes: its width, the middle of its two sides
	Real gapBetween( const Plot& a, const Plot& b, Spot *pa, Spot *pb )
	{
		enum { SIDE = 12, N = 4 * SIDE };
		Real best = 1e9f, d[2 * N];
		Spot from[2 * N], to[2 * N];
		for (Int i = 0; i < 2 * N; ++i)
		{
			const Real t = (Real)(i % N) / SIDE;
			from[i] = i < N ? a.edge(t) : b.edge(t);
			d[i] = (i < N ? b : a).gap(from[i], &to[i]);
			best = min(best, d[i]);
		}
		// walls side by side are equally close along a stretch: the line goes through its middle
		Spot sa = { 0, 0 }, sb = { 0, 0 };
		Int n = 0;
		for (Int i = 0; i < 2 * N; ++i)
			if (d[i] < best + 0.5f)
			{
				const Spot& onA = i < N ? from[i] : to[i];
				const Spot& onB = i < N ? to[i] : from[i];
				sa.x += onA.x; sa.y += onA.y; sb.x += onB.x; sb.y += onB.y;
				++n;
			}
		pa->x = sa.x / n; pa->y = sa.y / n; pb->x = sb.x / n; pb->y = sb.y / n;
		return best;
	}

	// ---- lines
	UABorderLine::Point onGround( const Spot& p )
	{
		const UABorderLine::Point q = { p.x, p.y, UARange_ground(p.x, p.y) };
		return q;
	}

	void stretch( UABorderLine& line, const Spot& a, const Spot& b, Real step )
	{
		const Int n = max(1, (Int)ceilf(sqrtf(sqr(b.x - a.x) + sqr(b.y - a.y)) / step));
		for (Int i = 0; i < n; ++i)
		{
			const Spot p = { a.x + (b.x - a.x) * i / n, a.y + (b.y - a.y) * i / n };
			line.at.push_back(onGround(p));
		}
	}

	void box( UABorderLine& line, const Plot& p, Bool glow )
	{
		line.closed = true;
		if (p.round)
		{
			const Int n = max(24, (Int)(2.0f * PI * p.major / STEP));
			for (Int i = 0; i < n; ++i)
			{
				const Real a = 2.0f * PI * i / n, in = max(1.0f, p.major - GLOW);
				const Spot out = p.world(cosf(a) * p.major, sinf(a) * p.major), low = p.world(cosf(a) * in, sinf(a) * in);
				line.at.push_back(onGround(out));
				if (glow)
					line.inner.push_back(onGround(low));
			}
			return;
		}
		static const Real U[4] = { 1, -1, -1, 1 }, V[4] = { 1, 1, -1, -1 };
		Spot k[4];
		for (Int i = 0; i < 4; ++i)
			k[i] = p.world(U[i] * p.major, V[i] * p.minor);
		for (Int i = 0; i < 4; ++i)
			stretch(line, k[i], k[(i + 1) % 4], STEP);
		if (glow)
		{
			const Real fu = max(0.1f, 1.0f - GLOW / p.major), fv = max(0.1f, 1.0f - GLOW / p.minor);
			for (const UABorderLine::Point& q : line.at)
			{
				const Real dx = q.x - p.x, dy = q.y - p.y, u = dx * p.c + dy * p.s, v = dy * p.c - dx * p.s;
				line.inner.push_back(onGround(p.world(u * fu, v * fv)));
			}
		}
	}

	/// the three open sides of the way out
	void doorway( UABorderLine& line, const Plot& p )
	{
		line.closed = false;
		line.dashed = true;
		const Spot a = p.world(p.major, p.minor), b = p.world(p.major + p.exit, p.minor), c = p.world(p.major + p.exit, -p.minor), d = p.world(p.major, -p.minor);
		stretch(line, a, b, DASH);
		stretch(line, b, c, DASH);
		stretch(line, c, d, DASH);
		line.at.push_back(onGround(d));
	}

	// ---- what is known of the place
	struct Near { Plot plot; UABorderLine edge, door; UnsignedInt seen; const ThingTemplate *what; };
	std::map<ObjectID, Near> s_near;
	std::vector<UABorderLine> s_lines;
	const ThingTemplate *s_plan = nullptr;
	Plot s_mine;
	Bool s_asking = FALSE;
	ObjectID s_blocker = INVALID_ID, s_asked = INVALID_ID;
	LegalBuildCode s_code = LBC_OK;
	UATrafficNote s_note = { UATRAFFIC_FREE, FALSE, nullptr };
	UnsignedInt s_look = 0;
	Bool s_narrow = FALSE;

	/// what the player may know of; the rule itself passes over the same things
	Bool counts( Object *obj, Int player )
	{
		if (!obj->isKindOf(KINDOF_STRUCTURE) && !obj->isKindOf(KINDOF_IMMOBILE))
			return FALSE;
		if (obj->isEffectivelyDead() || obj->isKindOf(KINDOF_MINE) || obj->isKindOf(KINDOF_INERT) || obj->isKindOf(KINDOF_SHRUBBERY) || TheBuildAssistant->isRemovableForConstruction(obj))
			return FALSE;
		if (obj->testStatus(OBJECT_STATUS_STEALTHED) && !obj->testStatus(OBJECT_STATUS_DETECTED) && obj->getControllingPlayer() != ThePlayerList->getLocalPlayer())
			return FALSE;
		if (obj->testStatus(OBJECT_STATUS_NO_COLLISIONS) && UATraffic_border(obj) <= 0.0f)
			return FALSE;
		const ObjectShroudStatus seen = obj->getShroudedStatus(player);
		return seen == OBJECTSHROUD_CLEAR || seen == OBJECTSHROUD_PARTIAL_CLEAR;
	}

	void lookAround()
	{
		++s_look;
		const Player *me = ThePlayerList->getLocalPlayer();
		const Int player = me->getPlayerIndex();
		Coord3D at;
		at.set(s_mine.x, s_mine.y, 0.0f);
		ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&at, AROUND, FROM_BOUNDINGSPHERE_2D);
		MemoryPoolObjectHolder hold(iter);
		for (Object *obj = iter->first(); obj; obj = iter->next())
		{
			if (!counts(obj, player))
				continue;
			Real border = UATraffic_border(obj);
			if (obj->isKindOf(KINDOF_SUPPLY_SOURCE) && s_plan->isKindOf(KINDOF_CANNOT_BUILD_NEAR_SUPPLIES))
				border = max(border, TheGlobalData->m_SupplyBuildBorder);
			const Plot plot(obj->getGeometryInfo(), obj->getTemplate(), *obj->getPosition(), obj->getOrientation(), border);
			Near& n = s_near[obj->getID()];
			n.seen = s_look;
			n.what = obj->getTemplate();
			if (n.plot.sameAs(plot))
				continue;
			n.plot = plot;
			n.edge = UABorderLine();
			n.door = UABorderLine();
			box(n.edge, plot, TRUE);
			if (plot.exit > 0.0f)
				doorway(n.door, plot);
		}
		for (std::map<ObjectID, Near>::iterator it = s_near.begin(); it != s_near.end(); )
			if (it->second.seen != s_look)
				it = s_near.erase(it);
			else
				++it;
	}

	// ---- words
	enum { TXT_REASON, TXT_MORE, TXT_COUNT };
	DisplayString *s_text[TXT_COUNT] = {};

	DisplayString *text( Int slot, const UnicodeString& t, Real size, Bool bold )
	{
		if (!s_text[slot])
			s_text[slot] = TheDisplayStringManager->newDisplayString();
		const Int points = max(8, (Int)(size * 0.75f * UAHud_scale() + 0.5f));
		GameFont *font = TheFontLibrary->getFont(AsciiString(bold ? "UAInterBold" : "UAInter"), points, FALSE);
		if (!font)
			font = TheFontLibrary->getFont(AsciiString("Arial"), points, bold);
		if (font && s_text[slot]->getFont() != font)
			s_text[slot]->setFont(font);
		if (s_text[slot]->getText().compare(t) != 0)
			s_text[slot]->setText(t);
		return s_text[slot];
	}

	UnicodeString named( const WideChar *with, const WideChar *without, const ThingTemplate *what )
	{
		if (!what || what->getDisplayName().isEmpty())
			return UnicodeString(without);
		UnicodeString t;
		t.format(with, what->getDisplayName().str());
		return t;
	}

	void reason( UnicodeString *first, UnicodeString *more )
	{
		const std::map<ObjectID, Near>::const_iterator it = s_near.find(s_blocker);
		const ThingTemplate *what = it != s_near.end() ? it->second.what : nullptr;
		switch (s_code)
		{
			case LBC_OK:
				if (s_note.why == UATRAFFIC_BUILDING)
					*first = s_note.whose == s_plan ? UnicodeString(UA_T(L"\u0421\u044e\u0434\u0438 \u0442\u0435\u0445\u043d\u0456\u043a\u0430 \u043d\u0435 \u0434\u043e\u0457\u0434\u0435", L"Vehicles will not get here")) : named(UA_T(L"\u0422\u0435\u0445\u043d\u0456\u043a\u0430 \u043d\u0435 \u0434\u043e\u0457\u0434\u0435 \u0441\u044e\u0434\u0438: %ls", L"Vehicles will not get to: %ls"), UA_T(L"\u0422\u0435\u0445\u043d\u0456\u043a\u0430 \u043d\u0435 \u043f\u0440\u043e\u0457\u0434\u0435", L"Vehicles will not get through"), s_note.whose);
				else if (s_note.why == UATRAFFIC_DOOR)
					*first = named(UA_T(L"\u0412\u0438\u0457\u0437\u0434 \u0431\u0443\u0434\u0435 \u0437\u0430\u043a\u0440\u0438\u0442\u043e: %ls", L"This shuts the way out: %ls"), UA_T(L"\u0412\u0438\u0457\u0437\u0434 \u0431\u0443\u0434\u0435 \u0437\u0430\u043a\u0440\u0438\u0442\u043e", L"This shuts a way out"), s_note.whose);
				else if (s_note.why == UATRAFFIC_YARD)
					*first = UnicodeString(UA_T(L"\u0427\u0430\u0441\u0442\u0438\u043d\u0430 \u0431\u0430\u0437\u0438 \u043b\u0438\u0448\u0438\u0442\u044c\u0441\u044f \u0431\u0435\u0437 \u043f\u0440\u043e\u0457\u0437\u0434\u0443", L"Vehicles lose a part of the base"));
				else if (s_narrow)
					*first = UnicodeString(UA_T(L"\u0412\u0443\u0437\u044c\u043a\u043e: \u0442\u0435\u0445\u043d\u0456\u043a\u0430 \u0442\u0443\u0442 \u043d\u0435 \u043f\u0440\u043e\u0457\u0434\u0435", L"Narrow: vehicles will not get through"));
				else
					return;
				*more = UnicodeString(UA_T(L"\u0411\u0443\u0434\u0443\u0432\u0430\u0442\u0438 \u043c\u043e\u0436\u043d\u0430", L"You may still build"));
				return;
			case LBC_NO_CLEAR_PATH:
				if (s_note.why == UATRAFFIC_GATE)
					*first = UnicodeString(UA_T(L"\u041b\u0438\u0448\u0438 \u043f\u0440\u043e\u0457\u0437\u0434 \u0434\u043e \u0432\u043e\u0440\u0456\u0442", L"Leave a way to the gate"));
				else if (s_note.why == UATRAFFIC_HQ)
					*first = UnicodeString(UA_T(L"\u041b\u0438\u0448\u0438 \u043f\u0440\u043e\u0457\u0437\u0434 \u0434\u043e \u0448\u0442\u0430\u0431\u0443", L"Leave a way to the HQ"));
				else if (s_note.why == UATRAFFIC_OWN_DOOR)
				{
					*first = UnicodeString(UA_T(L"\u0422\u0435\u0445\u043d\u0456\u043a\u0430 \u0437\u0432\u0456\u0434\u0441\u0438 \u043d\u0435 \u0432\u0438\u0457\u0434\u0435", L"Vehicles could not leave it"));
					*more = UnicodeString(UA_T(L"\u041f\u043e\u0432\u0435\u0440\u043d\u0438 \u0431\u0443\u0434\u0456\u0432\u043b\u044e \u0430\u0431\u043e \u043f\u043e\u0441\u0442\u0430\u0432 \u0434\u0430\u043b\u0456", L"Turn it or move it away"));
				}
				else if (s_note.why == UATRAFFIC_DOOR)
					*first = named(UA_T(L"\u0417\u0430\u043a\u0440\u0438\u0432\u0430\u0454 \u0432\u0438\u0457\u0437\u0434: %ls", L"Shuts the way out: %ls"), UA_T(L"\u0417\u0430\u043a\u0440\u0438\u0432\u0430\u0454 \u0432\u0438\u0457\u0437\u0434", L"Shuts a way out"), s_note.whose);
				else
					*first = UnicodeString(UA_T(L"\u0420\u043e\u0431\u0456\u0442\u043d\u0438\u043a \u0441\u044e\u0434\u0438 \u043d\u0435 \u0434\u0456\u0441\u0442\u0430\u043d\u0435\u0442\u044c\u0441\u044f", L"The worker cannot get here"));
				return;
			case LBC_OBJECTS_IN_THE_WAY:
				if (it != s_near.end() && !overlap(it->second.plot, s_mine))
				{
					*first = it->second.plot.exit > 0.0f && overlap(wayOut(it->second.plot), s_mine) ? named(UA_T(L"\u0422\u0443\u0442 \u0432\u0438\u0457\u0437\u0434: %ls", L"Way out of: %ls"), UA_T(L"\u0422\u0443\u0442 \u0432\u0438\u0457\u0437\u0434", L"This is a way out"), what)
						: named(UA_T(L"\u0412\u0438\u0457\u0437\u0434 \u0443\u043f\u0438\u0440\u0430\u0454\u0442\u044c\u0441\u044f: %ls", L"Its way out is blocked by: %ls"), UA_T(L"\u0412\u0438\u0457\u0437\u0434 \u0443\u043f\u0438\u0440\u0430\u0454\u0442\u044c\u0441\u044f", L"Its way out is blocked"), what);
					*more = UnicodeString(UA_T(L"\u041f\u043e\u0432\u0435\u0440\u043d\u0438 \u0431\u0443\u0434\u0456\u0432\u043b\u044e \u0430\u0431\u043e \u043f\u043e\u0441\u0442\u0430\u0432 \u0434\u0430\u043b\u0456", L"Turn it or move it away"));
				}
				else
					*first = named(UA_T(L"\u0417\u0430\u0432\u0430\u0436\u0430\u0454: %ls", L"In the way: %ls"), UA_T(L"\u041c\u0456\u0441\u0446\u0435 \u0437\u0430\u0439\u043d\u044f\u0442\u0435", L"Something is in the way"), what);
				return;
			case LBC_TOO_CLOSE_TO_SUPPLIES:
				*first = UnicodeString(UA_T(L"\u041d\u0430\u0434\u0442\u043e \u0431\u043b\u0438\u0437\u044c\u043a\u043e \u0434\u043e \u0437\u0430\u043f\u0430\u0441\u0456\u0432", L"Too close to the supplies"));
				return;
			case LBC_NOT_FLAT_ENOUGH:
				*first = UnicodeString(UA_T(L"\u041d\u0435\u0440\u0456\u0432\u043d\u0430 \u0437\u0435\u043c\u043b\u044f", L"The ground is not even"));
				return;
			case LBC_SHROUD:
				*first = UnicodeString(UA_T(L"\u0426\u044c\u043e\u0433\u043e \u043c\u0456\u0441\u0446\u044f \u043d\u0435 \u0432\u0438\u0434\u043d\u043e", L"You cannot see this place"));
				return;
			default:
				*first = UnicodeString(UA_T(L"\u0422\u0443\u0442 \u0431\u0443\u0434\u0443\u0432\u0430\u0442\u0438 \u043d\u0435 \u043c\u043e\u0436\u043d\u0430", L"Not on this ground"));
				return;
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool UABorders_active() { return s_plan != nullptr; }

void UABorders_begin( const ThingTemplate *plan, const Coord3D& at, Real angle )
{
	if (!UAWeather_active() || !ThePlayerList || !ThePlayerList->getLocalPlayer() || !plan)
	{
		UABorders_off();
		return;
	}
	s_plan = plan;
	UABorders_move(at, angle);
	s_asking = TRUE;
	s_asked = INVALID_ID;
	UATraffic_note().why = UATRAFFIC_FREE;
	UATraffic_note().forbidden = FALSE;
}

void UABorders_move( const Coord3D& at, Real angle )
{
	if (s_plan)
		s_mine = Plot(s_plan->getTemplateGeometryInfo(), s_plan, at, angle, 0.0f);
}

void UABorders_end( LegalBuildCode code )
{
	if (!s_asking)
		return;
	s_asking = FALSE;
	s_code = code;
	s_blocker = s_asked;
	s_note = UATraffic_note();
	lookAround();
}

void UABorders_off()
{
	s_plan = nullptr;
	s_asking = FALSE;
	s_blocker = INVALID_ID;
	s_near.clear();
	s_lines.clear();
	s_code = LBC_OK;
	s_note.why = UATRAFFIC_FREE;
	s_narrow = FALSE;
}

Bool UABorders_blocker( const Object *obj )
{
	if (!s_plan)
		return FALSE;
	if (s_asking && obj && s_asked == INVALID_ID)
		s_asked = obj->getID();
	return TRUE;
}

const std::vector<UABorderLine>& UABorders_lines()
{
	s_lines.clear();
	if (!UAWeather_active() || !TheGameLogic || TheGameLogic->isInShellGame())
		return s_lines;
	UAStrikes_lines(s_lines);
	if (!s_plan)
		return s_lines;
	const Bool shut = s_code != LBC_OK;
	s_narrow = FALSE;

	// the pieces of road that stay free
	Coord3D a, b;
	Real half = 0.0f;
	for (Int i = 0; UATraffic_keptRoad(i, &a, &b, &half); ++i)
	{
		Plot road;
		const Real dx = b.x - a.x, dy = b.y - a.y, len = max(1.0f, sqrtf(dx * dx + dy * dy));
		road.x = (a.x + b.x) * 0.5f;
		road.y = (a.y + b.y) * 0.5f;
		road.c = dx / len;
		road.s = dy / len;
		road.major = len * 0.5f;
		road.minor = half;
		if (sqr(road.x - s_mine.x) + sqr(road.y - s_mine.y) > sqr(AROUND))
			continue;
		UABorderLine line;
		box(line, road, FALSE);
		line.dashed = true;
		const Bool on = shut && s_code == LBC_NO_CLEAR_PATH && overlap(road, s_mine);
		line.colour = on ? UABorderLine::SHUT : UABorderLine::PLAIN;
		line.strong = on ? 1.0f : 0.5f;
		s_lines.push_back(line);
	}

	for (const std::pair<const ObjectID, Near>& it : s_near)
	{
		const Near& n = it.second;
		Spot mine, his;
		const Real gap = gapBetween(s_mine, n.plot, &mine, &his);
		const Bool blocks = shut && it.first == s_blocker;
		const Real strong = blocks ? 1.0f : 0.95f * max(0.4f, min(1.0f, 1.3f - gap / 200.0f));
		const Bool doorOnly = blocks && !overlap(n.plot, s_mine);
		s_lines.push_back(n.edge);
		s_lines.back().colour = blocks && !doorOnly ? UABorderLine::SHUT : UABorderLine::PLAIN;
		s_lines.back().strong = strong;
		if (!blocks || doorOnly)
			s_lines.back().inner.clear();
		if (!n.door.at.empty())
		{
			s_lines.push_back(n.door);
			s_lines.back().colour = doorOnly && overlap(wayOut(n.plot), s_mine) ? UABorderLine::SHUT : UABorderLine::PLAIN;
			s_lines.back().strong = strong;
		}
		Spot wall1, wall2;
		if (!shut && gap > TOUCH && gap < CAR && gapBetween(s_mine.walls(s_plan), n.plot.walls(n.what), &wall1, &wall2) < CAR)
		{
			s_narrow = TRUE;
			UABorderLine bar;
			bar.closed = false;
			bar.colour = UABorderLine::TIGHT;
			stretch(bar, mine, his, 4.0f);
			bar.at.push_back(onGround(his));
			s_lines.push_back(bar);
		}
	}

	const Bool tight = !shut && (s_narrow || s_note.why != UATRAFFIC_FREE);
	const UABorderLine::Colour colour = shut ? UABorderLine::SHUT : tight ? UABorderLine::TIGHT : UABorderLine::FREE;
	UABorderLine own;
	box(own, s_mine, TRUE);
	own.colour = colour;
	s_lines.push_back(own);
	if (s_mine.exit > 0.0f)
	{
		UABorderLine door;
		doorway(door, s_mine);
		door.colour = colour;
		s_lines.push_back(door);
	}
	return s_lines;
}

void UABorders_drawWords()
{
	if (!s_plan || !UAHud_on() || !TheTacticalView || !TheDisplay)
		return;
	UnicodeString first, more;
	reason(&first, &more);
	if (first.isEmpty())
		return;

	// under the lowest corner of the building in the picture
	const Real front = s_mine.major + s_mine.exit;
	const Spot corners[4] = { s_mine.world(front, s_mine.minor), s_mine.world(front, -s_mine.minor), s_mine.world(-s_mine.major, s_mine.minor), s_mine.world(-s_mine.major, -s_mine.minor) };
	Int low = 0, middle = 0;
	for (Int i = 0; i < 4; ++i)
	{
		Coord3D w;
		w.set(corners[i].x, corners[i].y, UARange_ground(corners[i].x, corners[i].y));
		ICoord2D s;
		if (TheTacticalView->worldToScreenTriReturn(&w, &s) == View::WTS_INVALID)
			return;
		low = i == 0 ? s.y : max(low, s.y);
		middle += s.x / 4;
	}
	const Real k = UAHud_scale();
	DisplayString *one = text(TXT_REASON, first, 22.0f, TRUE), *two = more.isEmpty() ? nullptr : text(TXT_MORE, more, 21.0f, FALSE);
	Int w1 = 0, h1 = 0, w2 = 0, h2 = 0;
	one->getSize(&w1, &h1);
	if (two)
		two->getSize(&w2, &h2);
	const Int pad = (Int)(10 * k), bar = max(3, (Int)(5 * k)), w = max(w1, w2) + 2 * pad + bar, h = h1 + h2 + 2 * (Int)(7 * k);
	const Int wide = TheDisplay->getWidth(), floor_ = (Int)(TheDisplay->getHeight() - (1080.0f - 726.0f) * k);
	const Int x = max((Int)(12 * k), min(wide - w - (Int)(12 * k), middle - w / 2)), y = max((Int)(150 * k), min(floor_ - h, low + (Int)(14 * k)));
	const Color edge = s_code == LBC_OK ? GameMakeColor(242, 181, 58, 255) : GameMakeColor(224, 96, 78, 255), shade = GameMakeColor(0, 0, 0, 200);
	TheDisplay->drawFillRect(x, y, w, h, GameMakeColor(10, 14, 8, 224));
	TheDisplay->drawOpenRect(x, y, w, h, max(1.0f, k), GameMakeColor(86, 98, 74, 255));
	TheDisplay->drawFillRect(x, y, bar, h, edge);
	one->draw(x + bar + pad, y + (Int)(7 * k), GameMakeColor(239, 236, 226, 255), shade);
	if (two)
		two->draw(x + bar + pad, y + (Int)(7 * k) + h1, GameMakeColor(185, 192, 171, 255), shade);
}
