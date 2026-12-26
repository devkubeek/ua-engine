// UA build, Rubizh map: health above troops and plates with numbers above groups of them. Drawing only, the game does not
// know about it. A bar stands above what is damaged, selected or pointed at, or above all while Alt is held.
// A plate stands above a group of the same side that stands together: what it is made of, how many, and how many are badly hurt.
#pragma once

#include "Lib/BaseType.h"

class Drawable;
struct IRegion2D;

/// every picture, for each thing on the screen that its player may see, with the place of its health bar.
/// TRUE = its bar is drawn here and not by the caller
Bool UABars_add( const Drawable *draw, const IRegion2D *region );
/// once a picture, after all of them
void UABars_draw();
/// a match ended
void UABars_reset();

/// what a machine or soldier is, also for the tiles of the units
enum UATroop { UATROOP_INFANTRY, UATROOP_TANK, UATROOP_VEHICLE, UATROOP_ARTILLERY, UATROOP_DRONE, UATROOP_AIRCRAFT, UATROOP_COUNT, UATROOP_NONE = -1 };
Int UABars_troopOf( const class Object *obj );
/// its sign, an outline in one colour; the side of the square in pixels
void UABars_sign( Int troop, Int x, Int y, Int size, Int color );
/// a triangle with an exclamation mark: somebody here is nearly lost
void UABars_warning( Int x, Int y, Int size, Int color );
