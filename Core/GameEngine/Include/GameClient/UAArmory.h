#pragma once

// UA build: the screen "Armies" of the menu. A player looks at the eight armies and everything they can send into the field: the
// strength of the army in one sentence and one figure, and each machine alive on a small field in any weather (UADiorama.h).
// Names, prices, health, range and descriptions come from the rules of the game itself, so they never grow old here.
// What an army has and how it is called strong stands in the tables of UAArmory.cpp; its figure is made by tools/armory/strength.py.

#include "Lib/BaseType.h"
#include "GameClient/UAFront.h"

void UAArmory_open();
Bool UAArmory_key( UnsignedByte key );		///< Escape. TRUE = used
Bool UAArmory_isOpen();
UAFrontEntry UAArmory_takeEntry();			///< pressed on the stone while this screen lay over the main one; asked once

/// self-test: army 0..7, kind 0..4, place in the row, weather 0..4, turn in degrees; prints what the rules do not have
void UAArmory_test( Int army, Int kind, Int place, Int weather, Real turn, Real zoom = 1.0f );
