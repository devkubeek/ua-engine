// UA build: rain in the world (UARain.cpp). Every drop falls on its own place of the map and splashes there.
#pragma once

struct UARainLook
{
	float view[16], projection[16];	///< as Direct3D has them: row vectors
	float eye[3];					///< the camera, world
	float light[3];					///< how bright and which colour the day is, about 1 at noon
	float power;					///< 0..1
	double seconds;					///< for the movement
};

/// Where a drop that falls on x,y ends: height of the ground or of the water. FALSE: this player must not see it.
typedef bool (*UARainPlace)(float x, float y, float *z);

/// Draws the rain into the picture of the world. Changes states of the device: the caller has to tell W3D.
void UARain_draw(const UARainLook &look, UARainPlace place);
void UARain_release();
