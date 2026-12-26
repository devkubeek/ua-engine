#pragma once
// UA build: the picture of the fog of war. The logic opens and closes whole squares of 40 units at once; here the edge
// glides from one state to the next, a little every drawn frame, and is round and soft instead of made of squares.
// Only the picture: who sees whom is decided by PartitionManager and never asks this. No engine headers, so that
// modtools/sight/fogtry.cpp can be built without the game.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

class UAFog
{
public:
	static constexpr int FINE = 4;	// texels to one square of the logic, along each side

	void init(int w, int h, int foggedLevel)
	{
		m_w = w;
		m_h = h;
		m_fogged = std::clamp(foggedLevel, 1, 254);
		for (Layer &l : m_layers)
		{
			l.want.assign(w * h, 0.0f);
			l.now.assign(w * h, 0.0f);
			l.speed.assign(w * h, 0.0f);
			l.awake.assign(h, 1);
			l.wide.assign(w * FINE * h, 0.0f);
		}
		m_level.assign(w * h * FINE * FINE, 0);
		m_dirty.assign(h, 1);
		m_long.assign(w + 4, 0.0f);
		weights();
		m_jump = true;
		m_brightOld = true;
	}
	void clear() { m_w = m_h = 0; m_level.clear(); }
	bool ready() const { return m_w > 0; }
	int width() const { return m_w * FINE; }
	int height() const { return m_h * FINE; }

	// 0 = never seen, foggedLevel = seen before, 255 = seen now
	void want(int x, int y, int level)
	{
		if (x < 0 || y < 0 || x >= m_w || y >= m_h)
			return;
		const int i = y * m_w + x;
		m_layers[0].want[i] = std::min(level, m_fogged) / (float)m_fogged;
		m_layers[1].want[i] = std::max(0, level - m_fogged) / (float)(255 - m_fogged);
		m_layers[0].awake[y] = m_layers[1].awake[y] = 1;
	}
	// the next step goes there at once (start of the match, loaded game, whole map opened)
	void jump() { m_jump = true; }
	// everything is painted and copied again (new texture)
	void repaint()
	{
		for (Layer &l : m_layers)
			std::fill(l.awake.begin(), l.awake.end(), 1);
	}
	// the look of the stock game, squares that switch at once: only to compare
	void plain(bool on)
	{
		if (m_plain == on)
			return;
		m_plain = on;
		weights();
		repaint();
	}

	// seconds since the last drawn frame. True: some of the picture is new, see dirty()
	bool step(float seconds)
	{
		if (!ready())
			return false;
		seconds = std::clamp(seconds, 0.0f, 0.1f);
		bool any = false;
		for (Layer &l : m_layers)
			for (int y = 0; y < m_h; ++y)
			{
				if (!l.awake[y])
					continue;
				l.awake[y] = move(l, y, seconds);
				widen(l, y);
				for (int n = std::max(0, y - 2); n <= std::min(m_h - 1, y + 2); ++n)
					m_dirty[n] = 1;
				any = true;
			}
		m_jump = false;
		if (any)
			for (int y = 0; y < m_h; ++y)
				if (m_dirty[y])
					paint(y);
		m_brightOld |= any;
		return any;
	}
	// rows of squares that step() has painted; forget them when they are copied
	bool dirty(int row) const { return m_dirty[row] != 0; }
	void copied() { std::fill(m_dirty.begin(), m_dirty.end(), 0); }

	const uint8_t *row(int fineY) const { return &m_level[fineY * width()]; }
	// Is all of this piece as bright as can be? Then drawing the fog over it changes nothing. In texels, both ends included.
	// Asks in blocks, so it may say no where the truth is yes, never the other way round. Outside the map: no.
	bool allBright(int x0, int y0, int x1, int y1)
	{
		if (!ready() || x0 < 0 || y0 < 0 || x1 >= width() || y1 >= height() || x0 > x1 || y0 > y1)
			return false;
		const int across = (width() + BLOCK - 1) / BLOCK;
		if (m_brightOld)
		{
			m_brightOld = false;
			m_bright.assign(across * ((height() + BLOCK - 1) / BLOCK), 255);
			for (int y = 0; y < height(); ++y)
			{
				const uint8_t *from = row(y);
				uint8_t *to = &m_bright[y / BLOCK * across];
				for (int x = 0; x < width(); x += BLOCK, ++to)
				{
					uint64_t eight = ~(uint64_t)0;	// BLOCK texels at once
					memcpy(&eight, from + x, std::min(BLOCK, width() - x));
					if (eight != ~(uint64_t)0)
						*to = 0;
				}
			}
		}
		for (int y = y0 / BLOCK; y <= y1 / BLOCK; ++y)
			for (int x = x0 / BLOCK; x <= x1 / BLOCK; ++x)
				if (m_bright[y * across + x] != 255)
					return false;
		return true;
	}
	// x and y in squares, 0..255
	float at(float x, float y) const
	{
		if (!ready())
			return 255.0f;
		const float fx = std::clamp(x * FINE - 0.5f, 0.0f, width() - 1.001f), fy = std::clamp(y * FINE - 0.5f, 0.0f, height() - 1.001f);
		const int ix = (int)fx, iy = (int)fy;
		const float tx = fx - ix, ty = fy - iy;
		const uint8_t *a = row(iy) + ix, *b = a + width();
		return (a[0] + (a[1] - a[0]) * tx) * (1.0f - ty) + (b[0] + (b[1] - b[0]) * tx) * ty;
	}

private:
	static constexpr int BLOCK = 8;	// texels along each side of a block of allBright
	struct Layer
	{
		std::vector<float> want, now, speed;		// one for a square
		std::vector<float> wide;								// "now" with FINE texels to a square in x only
		std::vector<uint8_t> awake;							// rows that still move
	};

	// of the four squares around a texel (cubic B-spline: rounds the corners of the squares)
	void weights()
	{
		for (int i = 0; i < FINE; ++i)
		{
			const float at = (i + 0.5f) / FINE - 0.5f, t = at < 0.0f ? at + 1.0f : at, s = 1.0f - t;
			m_first[i] = at < 0.0f ? -2 : -1;
			m_weight[i][0] = s * s * s / 6.0f;
			m_weight[i][1] = (3.0f * t * t * t - 6.0f * t * t + 4.0f) / 6.0f;
			m_weight[i][2] = (3.0f * s * s * s - 6.0f * s * s + 4.0f) / 6.0f;
			m_weight[i][3] = t * t * t / 6.0f;
			if (m_plain)
			{
				m_weight[i][0] = m_weight[i][3] = 0.0f;
				m_weight[i][1] = s;
				m_weight[i][2] = t;
			}
		}
	}

	// a spring without swinging: starts softly, stops softly, takes a new goal on the way without a jerk
	bool move(Layer &l, int y, float seconds)
	{
		const float *want = &l.want[y * m_w];
		float *now = &l.now[y * m_w], *speed = &l.speed[y * m_w];
		if (m_jump || m_plain)
		{
			memcpy(now, want, m_w * sizeof(float));
			memset(speed, 0, m_w * sizeof(float));
			return false;
		}
		const float open = 8.0f, close = 5.0f;		// half way after 0.21 s and 0.34 s
		const float openLeft = std::exp(-open * seconds), closeLeft = std::exp(-close * seconds);
		float most = 0.0f;
		for (int x = 0; x < m_w; ++x)
		{
			const bool opens = want[x] > now[x];
			const float w = opens ? open : close, left = opens ? openLeft : closeLeft;
			const float d = now[x] - want[x], t = (speed[x] + w * d) * seconds;
			speed[x] = (speed[x] - w * t) * left;
			now[x] = want[x] + (d + t) * left;
			most = std::max(most, std::max(std::fabs(d), std::fabs(speed[x])));
		}
		if (most > 0.002f)
			return true;
		memcpy(now, want, m_w * sizeof(float));
		memset(speed, 0, m_w * sizeof(float));
		return false;
	}

	void widen(Layer &l, int y)
	{
		// the row with its ends repeated, so that no texel has to ask where the map ends
		const float *now = &l.now[y * m_w];
		memcpy(&m_long[2], now, m_w * sizeof(float));
		m_long[0] = m_long[1] = now[0];
		m_long[m_w + 2] = m_long[m_w + 3] = now[m_w - 1];
		float *to = &l.wide[y * width()];
		for (int i = 0; i < FINE; ++i)
		{
			const float *from = &m_long[2 + m_first[i]], *w = m_weight[i];
			for (int x = 0; x < m_w; ++x)
				to[x * FINE + i] = from[x] * w[0] + from[x + 1] * w[1] + from[x + 2] * w[2] + from[x + 3] * w[3];
		}
	}

	// a little steeper than the spline alone, so that one dark square behind a tree still shows
	float edge(float v) const
	{
		if (m_plain)
			return v;
		v = std::min(std::max((v - 0.05f) * (1.0f / 0.9f), 0.0f), 1.0f);
		return v * (0.5f + v * (1.5f - v));
	}

	void paint(int y)
	{
		const int wide = width();
		for (int i = 0; i < FINE; ++i)
		{
			const float *a[4], *b[4], *w = m_weight[i];
			for (int k = 0; k < 4; ++k)
			{
				const int from = std::clamp(y + m_first[i] + k, 0, m_h - 1) * wide;
				a[k] = &m_layers[0].wide[from];
				b[k] = &m_layers[1].wide[from];
			}
			uint8_t *to = &m_level[(y * FINE + i) * wide];
			for (int x = 0; x < wide; ++x)
			{
				const float known = a[0][x] * w[0] + a[1][x] * w[1] + a[2][x] * w[2] + a[3][x] * w[3];
				const float seen = b[0][x] * w[0] + b[1][x] * w[1] + b[2][x] * w[2] + b[3][x] * w[3];
				to[x] = (uint8_t)(int)(edge(known) * m_fogged + edge(seen) * (255 - m_fogged) + 0.5f);
			}
		}
	}

	int m_w = 0, m_h = 0, m_fogged = 127;
	bool m_jump = true, m_plain = false;
	Layer m_layers[2];								// has it been seen, is it seen now
	std::vector<uint8_t> m_level, m_dirty, m_bright;
	bool m_brightOld = true;					// m_level has changed since m_bright was made
	std::vector<float> m_long;
	int m_first[FINE];
	float m_weight[FINE][4];
};
