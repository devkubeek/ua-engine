// UA build: grass tufts and flowers around the camera (UAGrass.cpp). Only drawn over our own grass terrain classes
// ("UAR...Grass...", so only on the Rubizh map) and only for the picture: nothing in the game knows about it.
// How thick: "UAGrassAmount" in Options.ini (UASettings.h), or UA_GRASS=0..100 in the environment.
#pragma once

class CameraClass;
class WorldHeightMap;

/// The ground was drawn in this view: grass belongs on it.
void UAGrass_want(WorldHeightMap *map);
/// Draws it, once the models are drawn: it leaves no depth, so the flat marks on the ground would be painted over it.
void UAGrass_draw(CameraClass &camera);
void UAGrass_release();
