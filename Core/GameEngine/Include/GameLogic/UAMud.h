// UA build, Rubizh map: soft ground in the rain (UAMud.cpp). On grass and earth vehicles are slower and now and then their wheels or
// tracks spin for about a second; on roads, asphalt, concrete and bridges they drive as in dry weather. Nobody gets stuck.
// Only the rules are here, the picture is in UARuts.h.
#pragma once

#include "Lib/BaseType.h"

class Object;

// ---- game logic, the same on every computer: follows from the map, the frame and the seed of the match, nothing is stored
void UAMud_newGame();							///< another map may have been loaded
Bool UAMud_soft( Real x, Real y );				///< grass or earth, not a road
Bool UAMud_turf( Real x, Real y );				///< a meadow
/// Shares of the normal speed, by LocomotorAppearance: at this moment, and without the spinning (what a group or a pursuer reckons with)
void UAMud_speed( const Object *obj, Int appearance, Real *now, Real *usual );
Bool UAMud_spins( const Object *obj );			///< its wheels or tracks spin at this moment
