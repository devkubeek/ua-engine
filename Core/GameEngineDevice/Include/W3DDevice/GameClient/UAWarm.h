// UA build: what the first minutes of a match need is made behind the load screen (UAWarm.cpp), not in the first pictures.
// Only the look: nothing here changes the game itself, so computers may do more or less of it and still stay in step.
#pragma once

#include "Lib/BaseType.h"
#include "GameClient/Display.h"

/// TRUE while the world is drawn below the load screen: a full picture, the load screen lies on top of it
Bool UAWarm_sceneBelow();

/// scene: the world is ready to be drawn (not so while a saved game is loaded). progress gets 0..1 and draws the load screen.
void UAWarm_run( Bool scene, Display::WarmUpProgress progress );
