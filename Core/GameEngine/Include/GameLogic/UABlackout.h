// UA build, Rubizh map: «Нічне маскування» (UABlackout.cpp). Once a night a side puts out all lights of its base for 10 seconds:
// enemies miss half of the shots at the base, and the flashes of its guns are not seen.
#pragma once

#include "Lib/BaseType.h"

class Object;
class Player;
class SpecialPowerTemplate;

enum UABlackoutState { UABLACKOUT_NONE, UABLACKOUT_DAY, UABLACKOUT_READY, UABLACKOUT_ON, UABLACKOUT_USED };

// ---- game logic, the same on every computer
void UABlackout_logicUpdate();
Bool UABlackout_isPower( const SpecialPowerTemplate *power );
void UABlackout_use( Player *player );
Bool UABlackout_misses( const Object *shooter, const Object *victim, Real *scatter );	///< takes a random number only while a base is dark

// ---- for the look
UABlackoutState UABlackout_state( const Player *player );
Int UABlackout_framesLeft( const Player *player );			///< while the base is dark
Bool UABlackout_isDark( Int side );							///< 1 = West, 2 = East
Int UABlackout_baseAt( const Coord3D *pos );				///< whose base this place belongs to, 0 = nobody's
Bool UABlackout_hidesFlash( const Object *shooter );		///< a shot out of a dark base, seen by an enemy
