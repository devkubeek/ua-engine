// UA build: the heavy drone that carries supplies beside the pickups. It uses the docks without standing in their queue,
// comes down on the roof pad of the supply building (bone DRONEPAD) and hovers low over the crates it loads.
#pragma once

#include "Lib/BaseType.h"

class AIPlayer;
class Object;
class ThingTemplate;
struct Coord3D;

Bool UACargoDrone_is( const Object *obj );
Bool UACargoDrone_isPlan( const ThingTemplate *plan );
Bool UACargoDrone_pad( const Object *dock, Coord3D *at );				///< where it lands on this supply building, false = not such a building
Bool UACargoDrone_mayEnter( const Object *dock, const Object *drone );	///< no other cargo drone over this dock right now
void UACargoDrone_fly( Object *drone );									///< every update: down at a dock, up again after it
void UACargoDrone_logicUpdate();										///< every few seconds: bots buy one or two on top of their pickups
