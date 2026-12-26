// UA build, Rubizh map: while a building is being placed, thin lines on the ground show the borders of everything near it, the
// ways out of the factories, and why a place is refused (UABorders.cpp). Green: free. Yellow: it may stand, but vehicles will not
// get through. Red: not here. Only a picture on this computer: the rules are in BuildAssistant and UATraffic.
#pragma once

#include <vector>
#include "Common/BuildAssistant.h"

class Drawable;
class Object;
class ThingTemplate;

struct UABorderLine
{
	enum Colour { PLAIN, FREE, TIGHT, SHUT };
	struct Point { float x, y, z; };
	std::vector<Point> at;			///< on the ground, close together
	std::vector<Point> inner;		///< as many: the inner edge of a breath of colour; empty = none
	bool closed = true, dashed = false;
	Colour colour = PLAIN;
	float strong = 1.0f;
};

/// Around the question whether the building at the pointer may stand there (InGameUI::update)
void UABorders_begin( const ThingTemplate *plan, const Coord3D& at, Real angle );
void UABorders_end( LegalBuildCode code );
/// the building goes with the pointer in every picture, the question is asked in every second one
void UABorders_move( const Coord3D& at, Real angle );
void UABorders_off();
/// "this thing is in the way"; TRUE: these lines show it, the old coloured squares are not needed
Bool UABorders_blocker( const Object *obj );
Bool UABorders_active();

const std::vector<UABorderLine>& UABorders_lines();		///< call once for every picture
void UABorders_drawWords();								///< the reason, under the building; over the map, under the pointer
