// UA build: the look of the water (UAWater.cpp): ripples, sky in the water, a bottom that shows through, foam at the shore.
#pragma once

#include "W3DDevice/GameClient/UASky.h"

struct IDirect3DTexture8;

struct UAWaterLook
{
	float eye[3];			///< the camera, world
	float glitter[3];		///< from there the sun or the moon shines on it (UASky_glitterFrom)
	UAMood mood;
	float seconds;			///< for the movement; they pass faster in wind and rain
	float puffs;			///< how clearly clouds show in it
	float corners = 0.0f;	///< 1: the colour of the vertices (fog of war) darkens the water, 0: something else does
};

const float UAWATER_POND = -100000.0f;

/// The ground under the water: 8 bit heights, w x h points. Copied again only when the stamp changes.
void UAWater_ground(const unsigned char *data, int w, int h, int border, float cell, float heightScale, unsigned int stamp);
/// Puts the water program on; the vertices then carry u1,v1 = world x,y, u2 = world z and v2 = the middle of the river at this y, or UAWATER_POND for water that does not flow. FALSE: draw the old way.
bool UAWater_begin(const UAWaterLook &look);
void UAWater_end();
bool UAWater_ready();
void UAWater_saveGround(const char *path);	///< self-test: width, height, border and the heights, for tools/gfx/bench.cpp
void UAWater_release();
/// Where the sun or the moon stands: the shadows of the hills are worked out again when it has moved (green of the heights below).
void UAWater_sun(const float sun[3]);
/// The same heights for other programs: uv = world * scale + move, height = red * 159.375. Null when there are none or the map is not square.
IDirect3DTexture8 *UAWater_heights(float *scale, float *move);
