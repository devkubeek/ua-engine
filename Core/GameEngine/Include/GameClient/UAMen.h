// UA build: the men who wait in the living pictures of the main screen: they stand, lean and sit, breathe, shift their weight, look round

#pragma once

#include "Lib/BaseType.h"

enum UAMenScene
{
	UAMEN_VICTORY_WEST,
	UAMEN_VICTORY_EAST,
	UAMEN_DEFEAT_WEST,
	UAMEN_DEFEAT_EAST,
	UAMEN_DAWN,
	UAMEN_COUNT
};

/// Draws the men `from` to `to` of a scene, far ones first. (x, y, w, h): where the whole picture of the scene lies on the screen.
/// flight: second of the pass of the aircraft, which comes back after `every` seconds; below 0: there are none in this scene.
/// FALSE: the pictures are not in this mod
Bool UAMen_draw( UAMenScene scene, Real t, Real flight, Real every, Real x, Real y, Real w, Real h, Color color, Int from = 0, Int to = 99 );
