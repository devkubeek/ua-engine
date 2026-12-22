// UA build: the look of the water (UAWater.cpp): ripples, sky in the water, a bottom that shows through, foam at the shore.
#pragma once

struct UAWaterLook
{
	float eye[3];			///< the camera, world
	float sun[3];			///< towards the sun or the moon, length 1
	float light[3];			///< how bright and which colour the day is, about 1 at noon
	float night, rain;		///< 0..1
	float seconds;			///< for the movement
};

/// The ground under the water: 8 bit heights, w x h points. Copied again only when the stamp changes.
void UAWater_ground(const unsigned char *data, int w, int h, int border, float cell, float heightScale, unsigned int stamp);
/// Puts the water program on; the vertices then carry u1,v1 = world x,y and u2 = world z. FALSE: draw the old way.
bool UAWater_begin(const UAWaterLook &look);
void UAWater_end();
bool UAWater_ready();
void UAWater_release();
