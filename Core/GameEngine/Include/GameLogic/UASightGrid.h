// UA build, Rubizh map: what the ground lets through. Whole numbers only and no engine types, so that every computer gets the same
// answer and the rules can be tried outside the game (modtools/sight in branch mod-sources). Used by UASight.cpp.
#pragma once

#include <algorithm>
#include <cstdlib>
#include <vector>

class UASightGrid
{
public:
	// one step is 10 world units (a cell of the terrain); heights are in eighths of a unit
	enum { STEP = 10, UP = 8 };
	enum
	{
		TREE_TOP = 30 * UP,			///< how high a wood closes the view
		TREE_REACH = 28,			///< a tree closes this much around it, in world units ...
		TREES_NEEDED = 2,			///< ... where it has a neighbour: a lone tree hides nobody
		DEPTH = 45,					///< how far one can look into a wood, in world units
		SLACK = 6 * UP,				///< small bumps of the ground do not close the view
		TARGET = 8 * UP,			///< the height of what is looked at
		CLIFF = 11 * UP				///< the ground rises so much within two steps: from below nobody sees what is up there; ramps are gentler
	};

	void reset( int w, int h )
	{
		m_w = w;
		m_h = h;
		m_ground.assign((size_t)w * h, 0);
		m_trees.assign((size_t)w * h, 0);
	}
	bool empty() const { return m_ground.empty(); }
	int width() const { return m_w; }
	int height() const { return m_h; }
	void setGround( int x, int y, int eighths ) { m_ground[(size_t)y * m_w + x] = eighths; }

	/// d = 1 a tree stands here now, d = -1 it is gone. World units
	void tree( int wx, int wy, int d )
	{
		const int cx = wx / STEP, cy = wy / STEP, r = (int)TREE_REACH / (int)STEP + 1;
		for (int y = std::max(0, cy - r); y <= std::min(m_h - 1, cy + r); ++y)
			for (int x = std::max(0, cx - r); x <= std::min(m_w - 1, cx + r); ++x)
			{
				const int dx = x * STEP + STEP / 2 - wx, dy = y * STEP + STEP / 2 - wy;
				if (dx * dx + dy * dy <= TREE_REACH * TREE_REACH)
					m_trees[(size_t)y * m_w + x] = (unsigned char)(m_trees[(size_t)y * m_w + x] + d);
			}
	}
	bool wood( int x, int y ) const { return m_trees[(size_t)y * m_w + x] >= TREES_NEEDED; }

	/// from one place to another, both in world units. eye = height of the eyes over the ground, in eighths
	bool sees( int fromX, int fromY, int eye, int toX, int toY ) const
	{
		const int x0 = clampX(fromX), y0 = clampY(fromY), x1 = clampX(toX), y1 = clampY(toY);
		const int dx = x1 - x0, dy = y1 - y0, n = std::max(std::abs(dx), std::abs(dy));
		if (n <= 1)
			return true;
		const int a = ground(x0, y0) + eye, b = ground(x1, y1) + TARGET;
		// a slanted step is longer than a straight one: squares are compared, a root is not needed
		const int len2 = (dx * dx + dy * dy) * STEP * STEP;
		int deep = 0, last = ground(x0, y0), before = last;
		for (int k = 1; k <= n; ++k)
		{
			const int x = x0 + (2 * dx * k + (dx < 0 ? -n : n)) / (2 * n), y = y0 + (2 * dy * k + (dy < 0 ? -n : n)) / (2 * n);
			const int line = a * (n - k) + b * k, floor = ground(x, y);
			// who stands higher sees everything below, also at the foot of the hill; from below nobody sees what is up there
			if (k < n && (floor - SLACK) * n > (a > b ? a * n : line))
				return false;
			if (k < n && floor > a && floor - before > CLIFF)
				return false;
			before = last;
			last = floor;
			if (wood(x, y) && (floor + TREE_TOP) * n > line)
			{
				++deep;
				if ((long long)deep * deep * len2 > (long long)DEPTH * DEPTH * n * n)
					return false;
			}
		}
		return true;
	}

	/// a square of the fog of war is seen when its middle or one of four places around it is
	bool seesSquare( int fromX, int fromY, int eye, int midX, int midY, int size ) const
	{
		const int o = size / 4;
		return sees(fromX, fromY, eye, midX, midY) || sees(fromX, fromY, eye, midX - o, midY - o) || sees(fromX, fromY, eye, midX + o, midY - o)
			|| sees(fromX, fromY, eye, midX - o, midY + o) || sees(fromX, fromY, eye, midX + o, midY + o);
	}

private:
	int clampX( int v ) const { return std::max(0, std::min(m_w - 1, v / STEP)); }
	int clampY( int v ) const { return std::max(0, std::min(m_h - 1, v / STEP)); }
	int ground( int x, int y ) const { return m_ground[(size_t)y * m_w + x]; }

	int m_w = 0, m_h = 0;
	std::vector<int> m_ground;
	std::vector<unsigned char> m_trees;
};
