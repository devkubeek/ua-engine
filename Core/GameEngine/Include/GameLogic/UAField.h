// UA build, Rubizh map: goods of the shop that work on the battlefield for a short time, in a circle, for the troops of a
// player and of his friends alike. Now: the smoke screen. The same effect never adds up.
// Game logic, the same on every computer; UAField_circles only reads.
#pragma once

#include "Lib/BaseType.h"

class DamageInfoInput;
class Object;
class Player;

const Real UAFIELD_SMOKE_RADIUS = 120.0f;

struct UAFieldCircle { Coord3D at; Real radius; Int side; };

void UAField_logicUpdate();
void UAField_smoke( const Player *player, const Coord3D& where );
Real UAField_damage( const Object *victim, const DamageInfoInput& in, Real amount );	///< what comes through the smoke
void UAField_stopped( const Object *victim );																				///< a real hit, not an estimate: whoever laid the smoke has helped
Int UAField_circles( UAFieldCircle out[], Int most );
