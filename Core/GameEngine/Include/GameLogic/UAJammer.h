// UA build: the electronic warfare jammer («РЕБ») against small drones, sold in the Rubizh shop. A machine that carries it
// makes FPV drones veer off and blow up beside it: not always, and less often for the bigger one-strike drones.
#pragma once

#include "Lib/BaseType.h"

class Object;
class Player;
class SpecialPowerTemplate;
class ThingTemplate;

enum { UAJAMMER_PRICE = 400, UAJAMMER_TANKS = 4 };
enum { UAJAMMER_STRONG = 65, UAJAMMER_WEAK = 35 };		///< percent of drones that miss: FPV, then Lancet and the like

// ---- game logic, the same on every computer
Bool UAJammer_isPower( const SpecialPowerTemplate *power );
Bool UAJammer_fits( const Object *obj );								///< a heavy machine without a jammer
void UAJammer_buy( Player *player, const Coord3D *where );				///< up to UAJAMMER_TANKS of his tanks in the circle, as long as there is money
void UAJammer_logicUpdate();											///< bots with money to spare buy jammers too

/// percent chance that this drone misses this victim, 0 = the victim has no jammer or this is not a small drone
Int UAJammer_chance( const ThingTemplate *drone, const Object *victim );
/// rolls the dice of the game logic (only if there is a chance at all); on a miss gives a point on the ground beside the victim
Bool UAJammer_misses( const ThingTemplate *drone, const Object *victim, const Coord3D *from, Real blastRadius, Coord3D *beside );
Bool UAJammer_isDrone( const ThingTemplate *kind );			///< a small one-strike drone that a radio leads
void UAJammer_say( const Object *victim );								///< «РЕБ» over the machine, on the screen of its owner
