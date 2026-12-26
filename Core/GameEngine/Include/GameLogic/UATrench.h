// UA build, Rubizh map: the line moves. A trench that has fallen can be taken: infantry of players stands at its place for 20 seconds
// with no enemy near, and it rises again on their side with half of its health. Whose trench it was at the start takes it back in 10
// seconds, and each of the three gets 300 $. Trenches pay every minute: 60 $ for an own one, 20 $ for a taken one, to every player of
// the side. The towers of the gates do not come back, and from minute 20 no trench rises any more, so a match ends.
// A trench keeps the name of the map, Rz<W|E>L<lane><number>, whoever holds it: UATrench_holds tells whether it is still with its first side.
#pragma once

#include "GameLogic/UAField.h"

class Object;

const UnsignedInt UATRENCH_LAST = 20 * 60 * LOGICFRAMES_PER_SECOND;	///< from this frame on what falls stays a ruin, for both sides
const Real UATRENCH_REACH = 95.0f;				///< that near stand those who take it

void UATrench_logicUpdate();																	///< game logic, the same on every computer
Bool UATrench_holds( const Object *trench );									///< an own trench of the side that the map gave it to
Int UATrench_circles( UAFieldCircle out[], Real done[], Int most );	///< places where somebody is taking a trench now; done = how much of it, 0..1
/// side of the start, side that has it now (0 = nobody), side that is taking it (0 = nobody), how much of it (0..1), seconds left, an enemy near stops it
struct UATrenchPlace { Coord3D at; Int first, holder, taker; Real done; Int left; Bool blocked; };
const Int UATRENCH_TAKE = 20, UATRENCH_TAKE_BACK = 10;	///< seconds
Int UATrench_places( const UATrenchPlace **out );
