// UA build: the two bases of the map UA Rubizh 2 (mapgen/base_layout.py) and the building yards outside their walls.
// The East side is the mirror of the West one. The same on every computer.

#pragma once

namespace UABase
{
	const Real MAP_SIDE = 4600.0f, MID_Y = 2234.0f, RX = 975.0f, RY = 1008.0f;

	inline Bool east( Real x ) { return x > MAP_SIDE * 0.5f; }

	/// inside the wall of that side
	inline Bool inside( Real x, Real y, Bool eastern )
	{
		if (eastern)
		{
			x = MAP_SIDE - x;
			y = MAP_SIDE - y;
		}
		const Real u = x / RX, v = (y - MID_Y) / RY;
		return x > 0.0f && u * u + v * v < 1.0f;
	}

	/// on one of the two yards outside the wall, north and south, at the edge of the map
	inline Bool yard( Real x, Real y, Bool eastern )
	{
		if (inside(x, y, eastern))
			return FALSE;
		if (eastern)
		{
			x = MAP_SIDE - x;
			y = MAP_SIDE - y;
		}
		return x > 0.0f && x < 580.0f && y > 760.0f && y < 3620.0f;
	}
}
