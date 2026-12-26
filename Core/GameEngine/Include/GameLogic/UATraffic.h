// UA build, Rubizh map: nobody gets stuck in the base (UATraffic.cpp). A building may stand on a road as long as
// another way for a large vehicle is left between the gates, the headquarters and the doors of the factories. A place that
// only cuts off a yard or another building is the matter of the player: he is warned, not stopped. Bots stay stricter and keep
// the roads free. Vehicles of one side that stand in each other's way drive through.
#pragma once

#include <vector>
#include "Lib/BaseType.h"

class Object;
class ThingTemplate;

/// a place that a bot keeps for a large building
struct UAKeptPlace { const ThingTemplate *plan; Coord3D at; Real angle; };
void UAOtaman_keptPlaces( std::vector<UAKeptPlace>& all );			///< UAOtaman.cpp

// ---- game logic, the same on every computer
Bool UATraffic_onRoad( const ThingTemplate *plan, const Coord3D *at, Real angle, Bool bot );			///< it would stand on a road that has to stay free: for a player the pieces at the gates and the HQ, for a bot all
Bool UATraffic_shutsOff( const ThingTemplate *plan, const Coord3D *at, Real angle, Bool bot );		///< vehicles could no longer reach something they reach now; a bot counts the kept places as built

/// The answer to the last question of this kind: for the picture at the pointer only (UABorders.cpp), the logic never reads it
enum UATrafficWhy { UATRAFFIC_FREE, UATRAFFIC_GATE, UATRAFFIC_HQ, UATRAFFIC_OWN_DOOR, UATRAFFIC_DOOR, UATRAFFIC_BUILDING, UATRAFFIC_YARD };
struct UATrafficNote { UATrafficWhy why; Bool forbidden; const ThingTemplate *whose; };
UATrafficNote &UATraffic_note();
/// how far from its edge nothing may be built, 0 = only the building itself
Real UATraffic_border( const Object *obj );
/// a piece of a road of the base that stays free, from-to and half its width; FALSE after the last one
Bool UATraffic_keptRoad( Int index, Coord3D *from, Coord3D *to, Real *half );
void UATraffic_letShut( Bool let );			///< for one question of a bot about the place of its superweapon
void UATraffic_logicUpdate();
