// UA build: mud under the vehicles in the rain, only the look of it (UARuts.cpp). What the game itself does with mud is in UAMud.h.
// A map of the ruts is kept on the graphics card: vehicles draw into it, dry weather takes it off slowly.
#pragma once

struct IDirect3DTexture8;

const float UARUTS_SIDE = 4600.0f;		///< the map of Rubizh in world units, as MUD in tools/gfx/shaders.py

/// A piece of the way of one vehicle over soft ground
struct UARutStep
{
	unsigned int who;			///< pieces of one vehicle that follow each other are joined
	float x, y, dirX, dirY;		///< where it is now and where it looks to
	float z[2];					///< the ground under its left and its right rut
	float gap, wide;			///< between the two ruts, width of one of them
	float deep;					///< 0..1, how much it churns the ground
	float carried;				///< 0..1: mud it drags along on firm ground, where deep is 0
	bool begins;				///< it was not on soft ground a moment ago
	bool tracks;				///< tracks or tyres: another print
	bool turf;					///< a meadow, whose grass gets torn
};
void UARuts_step(const UARutStep &step);

/// Once per picture, before the world is drawn: the new pieces go into the map. wet 0..1: the ground
void UARuts_update(float seconds, float wet);
IDirect3DTexture8 *UARuts_texture();	///< nullptr: there are none
void UARuts_warm();						///< at the start of a match: everything is made and drawn once, unseen, so that the first rain does not halt the game
bool UARuts_at(float x, float y);		///< churned so much that no grass stands there

/// Between these two the caller draws the ground once more, with the same corners as before
bool UARuts_begin(IDirect3DTexture8 *noise, const float sun[3]);
void UARuts_end();
/// The prints of tracks and tyres, after that; only those not farther than reach from the middle of the view
void UARuts_prints(float x, float y, float reach);

/// Mud that wheels and tracks throw up. Speeds in units a second.
void UARuts_throw(const float at[3], const float speed[3], float size, unsigned int seed);
/// Drawn into the world like the rain; view and projection as Direct3D has them, light about 1 at noon
void UARuts_drawThrown(const float view[16], const float projection[16], const float light[3], float seconds);

void UARuts_clear();					///< a new match
void UARuts_release();
