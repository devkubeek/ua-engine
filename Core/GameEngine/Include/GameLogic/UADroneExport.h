// UA build: «Експорт дронів» (object Ukraine_NewsTent): money from drones, more for every kind bought in the building.
#pragma once

#include "Lib/BaseType.h"

class Object;

Int UADroneExport_boost( const Object *obj );	///< dollars on top of every payment, -1 = not such a building
void UADroneExport_logicUpdate();				///< once per logic frame: bots buy the kinds too
