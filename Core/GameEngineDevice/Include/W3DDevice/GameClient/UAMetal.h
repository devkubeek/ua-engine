// UA build: relief, gloss and a mirrored sky on the large models of the screen "Armies". Program: tools/gfx/shaders.py, machine().
#pragma once

#include "WWMath/matrix3d.h"
#include "WWMath/vector3.h"

#include <functional>

struct IDirect3DBaseTexture8;

struct UAMetalLight
{
	Vector3 toSun, sun, toBack, back, ambient;		// directions in the world, colours
	Vector3 above, horizon, below;					// what the metal mirrors: the sky, its lower edge, the land
	bool posed = false;							// skinned meshes stand as their relief was baked (the leaning soldier): it may be used
	IDirect3DBaseTexture8 *round_ = nullptr;		// a picture of all that is round the machine instead of these three, see tools/armory/hall
	Real gloss = 1.0f, sky = 1.0f, open_ = 1.0f;	// open_: more than 1 lifts what lies in the shade without a direction
	IDirect3DBaseTexture8 *shade = nullptr;			// depth, as the sun sees the machine; null: nothing shades itself
	Vector3 shadeRight, shadeUp, shadeAway, shadeFrom;	// where that map lies: its middle is in front of everything
	Real shadeWide = 1.0f, shadeDeep = 1.0f;
};

/// between the two every mesh with a texture "<name>HD" or "<name>HDTm" is drawn with it, if there is a relief "..Nm" beside it. camera: its place in the world
void uaMetalBegin( const UAMetalLight& light, const Matrix3D& camera );
void uaMetalEnd();

/// TRUE: some model with a relief is in memory, so the map of the sun is worth drawing
Bool uaMetalWorn();

/// asks for the relief that belongs to this texture. FALSE: it is still being read
Bool uaMetalReady( const char *texture );

/// large reliefs leave the memory, except those whose texture is still worn
void uaMetalDrop( const std::function<Bool( const char *texture )>& worn );
void uaMetalRelease();
