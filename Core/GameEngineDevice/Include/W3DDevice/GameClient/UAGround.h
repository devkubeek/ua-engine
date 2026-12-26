// UA build: ragged edges between two kinds of ground (UAGround.cpp) instead of straight lines from corner to corner.
#pragma once

struct IDirect3DTexture8;

struct UAGroundLook
{
	IDirect3DTexture8 *land;		///< all kinds of ground in one picture
	IDirect3DTexture8 *clouds;		///< null: none
	IDirect3DTexture8 *lightMap;	///< null: none
	IDirect3DTexture8 *noise;		///< of W3DPostProcess
	float cloudX, cloudY;			///< how far the clouds have moved
	bool smooth, smoothFar;			///< bilinear, trilinear
};

/// Puts the program on for vertices with colour (alpha: how much of the upper ground) and two coordinates.
/// over: a third ground that is laid over the two, first coordinate only. FALSE: draw the old way.
bool UAGround_begin(const UAGroundLook &look, bool over);
/// Takes it off. The caller has to tell W3D that states of the device have changed.
void UAGround_end();
void UAGround_release();
