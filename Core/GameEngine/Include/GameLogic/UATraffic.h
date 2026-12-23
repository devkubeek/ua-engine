// UA build, Rubizh map: nobody gets stuck in the base (UATraffic.cpp). The roads from the gates stay free, no building may cut off a part
// of the base, and vehicles of one side that stand in each other's way drive through.
#pragma once

#include <vector>
#include "Lib/BaseType.h"

class ThingTemplate;

/// a place that a bot keeps for a large building
struct UAKeptPlace { const ThingTemplate *plan; Coord3D at; Real angle; };
void UAOtaman_keptPlaces( std::vector<UAKeptPlace>& all );			///< UAOtaman.cpp

// ---- game logic, the same on every computer
Bool UATraffic_onRoad( const ThingTemplate *plan, const Coord3D *at, Real angle );			///< the building would stand on a road of the base
Bool UATraffic_shutsOff( const ThingTemplate *plan, const Coord3D *at, Real angle, Bool bot );		///< vehicles could no longer reach something they reach now; a bot counts the kept places as built
void UATraffic_letShut( Bool let );			///< for one question of a bot about the place of its superweapon
void UATraffic_logicUpdate();
