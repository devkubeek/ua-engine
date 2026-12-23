// UA build: grass tufts and flowers around the camera (UAGrass.cpp). Only drawn over our own grass terrain classes
// ("UAR...Grass...", so only on the Rubizh map) and only for the picture: nothing in the game knows about it.
// UA_GRASS=0 in the environment turns it off.
#pragma once

class CameraClass;
class WorldHeightMap;

void UAGrass_draw(CameraClass &camera, WorldHeightMap *map);
void UAGrass_release();
