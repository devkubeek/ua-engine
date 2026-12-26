// UA build, Rubizh map: the strong goods of the shop. Each changes a fight for a few seconds, everybody sees where it works,
// and each has an answer. An army sells two of the five, so three friends together have more than any of them alone.
// Buying and prices go through UAShop.h; here is what they do. Game logic, the same on every computer.
#pragma once

#include "Lib/BaseType.h"

class DamageInfoInput;
class Object;
class Player;
class SpecialPowerTemplate;
class ThingTemplate;

/// numbers of goods, see UAShop.h
enum { UASTRONG_FIRST = 1010, UASTRONG_EVACUATE = UASTRONG_FIRST, UASTRONG_IRON, UASTRONG_SWARM, UASTRONG_NET, UASTRONG_HUSH, UASTRONG_END, UASTRONG_OWN = 2 };
enum UAStrongResult { UASTRONG_DONE, UASTRONG_NOBODY, UASTRONG_SWARM_FLIES, UASTRONG_HUSHED };

inline Bool UAStrong_is( Int good ) { return good >= UASTRONG_FIRST && good < UASTRONG_END; }

void UAStrong_logicUpdate();
Int UAStrong_goods( const Player *player, Int out[UASTRONG_OWN] );
Int UAStrong_price( Int good );
Real UAStrong_radius( Int good );
UnsignedInt UAStrong_readyAt( const Player *player, Int good );			///< frame; the first ten minutes of a match have no strong goods
UAStrongResult UAStrong_use( Player *player, Int good, const Coord3D& where );	///< UASTRONG_DONE = it works and must be paid

Bool UAStrong_botWants( const Player *player, Int good, Coord3D *where );	///< a place where it would help a lot now

Bool UAStrong_hushed( const Player *player, const Coord3D& where );	///< an enemy keeps this place silent: no abilities, no help from the shop
Bool UAStrong_hushed( const Object *obj );
Real UAStrong_damage( const Object *victim, const DamageInfoInput& in, Real amount );	///< the iron order: nobody dies

struct UAFieldCircle;
Int UAStrong_circles( UAFieldCircle out[], Int most );					///< what lies on the ground now, both sides see it
