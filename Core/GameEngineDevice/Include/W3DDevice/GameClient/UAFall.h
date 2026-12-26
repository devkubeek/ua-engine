#pragma once

// UA build: the fall of the headquarters at the end of a match on our map, see UAFall.cpp.

#include "Lib/BaseType.h"

/// before the world is drawn
void uaMoveFall();

/// a tall column of smoke over a place, see W3DDisplay.cpp
void uaPlumeAt( const Coord3D& at, Real size, Real lasts );
