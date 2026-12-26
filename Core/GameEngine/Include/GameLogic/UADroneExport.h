// UA build: «Завод дронів» (object Ukraine_NewsTent): money from drones, more for every kind bought in the building.
#pragma once

#include "Lib/BaseType.h"

class Object;

Int UADroneExport_boost( const Object *obj );	///< dollars on top of every payment, -1 = not such a building
Bool UADroneExport_waits( const Object *obj );	///< the export stands still while the factory builds a machine
void UADroneExport_logicUpdate();				///< once per logic frame: bots buy the kinds too
