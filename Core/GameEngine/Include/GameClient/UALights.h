// UA build, Rubizh map: everything that shines at night (UALights.cpp). Only the look, nothing here touches the game logic.
#pragma once

#include "Lib/BaseType.h"

struct UALight
{
	Coord3D pos;
	Real radius;
	Real r, g, b;			///< with the hour of the day in it
	Real halo;				///< size of the shine around the lamp itself, 0 = none
};

Int UALights_collect( Real night, UALight *out, Int most );	///< lights near the camera
void UALights_forget();										///< a new match
