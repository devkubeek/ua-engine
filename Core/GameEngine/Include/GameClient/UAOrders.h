// UA build: a short answer on the ground to an order to go: steel arrows fly in to the point and a ring runs out from it.
// Only a picture on this computer, for the player's own orders. The game marks them, W3DDisplay draws them (UAOrders in W3DDevice).
#pragma once

#include "Lib/BaseType.h"

struct UAOrder
{
	enum Kind { GO, ATTACK_GO };
	Coord3D at;				///< on the ground, on a bridge or on the water
	Coord3D up;				///< the ground's normal
	Kind kind;
	UnsignedInt start;		///< timeGetTime
};

enum { UAORDERS_MOST = 8, UAORDER_LIFE = 620 };		///< at once; milliseconds

/// FALSE: this game keeps the arrows of its own files (classic Generals)
Bool UAOrders_on();
void UAOrders_mark( const Coord3D &at, UAOrder::Kind kind );
/// the orders that are still to be seen, returns how many
Int UAOrders_list( const UAOrder **out );
