// UA build, Rubizh map: while Alt is held, a thin line on the ground shows how far trenches and gate towers shoot (UARange.cpp).
// Only a picture on this computer: the game itself knows nothing of it. Never more than the player may know: see UARange.cpp.
#pragma once

#include <vector>

struct UARangeRing
{
	enum { POINTS = 160 };
	float x, y, radius;
	bool mine;					///< the side of the player at the screen
	float z[POINTS];			///< ground or water under the line
	float inner[POINTS];		///< the same at the inner edge of the glow
	float strong[POINTS];		///< 1 on the outer border of all rings of this side, less where the line runs inside another ring
};
const float UARANGE_GLOW = 26.0f;	///< how far the glow reaches inwards, world units

/// takes the corners out of a line that runs over a bank or a bridge; it never goes under the ground
inline void UARange_smooth( float *z )
{
	enum { N = UARangeRing::POINTS };
	float raw[N], was[N];
	for (int i = 0; i < N; ++i)
		raw[i] = z[i];
	for (int pass = 0; pass < 4; ++pass)
	{
		for (int i = 0; i < N; ++i)
			was[i] = z[i];
		for (int i = 0; i < N; ++i)
		{
			const float mean = 0.25f * (was[(i + N - 1) % N] + was[(i + 1) % N]) + 0.5f * was[i];
			z[i] = mean > raw[i] ? mean : raw[i];
		}
	}
}

/// height of the ground, the water or the bridge there: where a line lies
float UARange_ground( float x, float y );

/// Call once for every picture. Returns how visible the rings are now, 0..1: they fade in and out quickly.
float UARange_update();
const std::vector<UARangeRing>& UARange_rings();

/// circles of the goods of the shop: smoke that lies there, and the place under the mouse. Always visible, call once for every picture.
const std::vector<UARangeRing>& UARange_circles();
