// UA build: draws the rings of UARange.h into the picture of the world (UARings.cpp).
// The triangles are made here without the graphics card, so tools/range can draw them over a picture of the game.
#pragma once

#include "GameClient/UABorders.h"
#include "GameClient/UARange.h"

#include <algorithm>
#include <math.h>
#include <vector>

struct UARingsLook
{
	float view[16], projection[16];	///< as Direct3D has them: row vectors
	float eye[3];					///< the camera, world
	float power;					///< 0..1
	float bright;					///< 1 by day, less at night
	int height;						///< of the picture in pixels
};

struct UARingsVertex { float x, y, z; unsigned int colour; };

/// The line has the same width in pixels everywhere: a ribbon that faces the camera. It is pulled a little towards the eye, which
/// does not move it on the screen, but keeps grass and small bumps from cutting it. Houses, trees and hills still cover it.
inline void UARings_build( const UARingsLook &k, const std::vector<UARangeRing> &rings, std::vector<UARingsVertex> &out )
{
	enum { N = UARangeRing::POINTS, ROWS = 6 };
	const float PULL = 15.0f, TURN = 6.2831853f / N;
	const float pixel = 2.0f / (k.projection[5] * k.height), scale = std::max(1.0f, k.height / 1080.0f);	// world units of a pixel at distance 1
	// across the line, in pixels of a 1080 screen: a soft dark rim, then the light
	static const float ACROSS[ROWS] = { -3.4f, -1.3f, -0.75f, 0.75f, 1.3f, 3.4f };
	static const float RIM[ROWS] = { 0.0f, 0.42f, 0.95f, 0.95f, 0.42f, 0.0f };
	static const bool LIGHT[ROWS] = { false, false, true, true, false, false };
	static const float COLOURS[2][3] = { { 0.93f, 0.47f, 0.36f }, { 0.34f, 0.86f, 0.60f } };	// theirs, ours

	struct Point { float line[ROWS][3], inside[3]; bool seen; };
	Point p[N];
	out.clear();
	for (const UARangeRing &r : rings)
	{
		const float *c = COLOURS[r.mine ? 1 : 0];
		for (int i = 0; i < N; ++i)
		{
			const float cs = cosf(TURN * i), sn = sinf(TURN * i);
			const float at[3] = { r.x + cs * r.radius, r.y + sn * r.radius, r.z[i] + 1.5f };
			float to[3] = { k.eye[0] - at[0], k.eye[1] - at[1], k.eye[2] - at[2] };
			const float away = std::max(1.0f, sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]));
			for (float &t : to) t /= away;

			// is it in the picture? With a border, so that the pieces at the edge are whole
			float v[3];
			for (int j = 0; j < 3; ++j)
				v[j] = at[0] * k.view[j] + at[1] * k.view[4 + j] + at[2] * k.view[8 + j] + k.view[12 + j];
			const float w = v[2] * k.projection[11] + k.projection[15];
			const float sx = v[0] * k.projection[0] + v[2] * k.projection[8], sy = v[1] * k.projection[5] + v[2] * k.projection[9];
			p[i].seen = w > 5.0f && fabsf(sx) < w * 1.25f && fabsf(sy) < w * 1.35f;

			const float dz = (r.z[(i + 1) % N] - r.z[(i + N - 1) % N]) / (2.0f * TURN * r.radius);
			const float along[3] = { -sn, cs, dz };
			float side[3] = { along[1] * to[2] - along[2] * to[1], along[2] * to[0] - along[0] * to[2], along[0] * to[1] - along[1] * to[0] };
			const float l = std::max(0.001f, sqrtf(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]));
			const float pull = std::min(PULL, away * 0.3f), unit = pixel * scale * (away - pull) / l;
			for (int row = 0; row < ROWS; ++row)
				for (int j = 0; j < 3; ++j)
					p[i].line[row][j] = at[j] + to[j] * pull + side[j] * unit * ACROSS[row];
			const float in = std::max(1.0f, r.radius - UARANGE_GLOW);
			const float low[3] = { r.x + cs * in, r.y + sn * in, r.inner[i] + 1.5f };
			for (int j = 0; j < 3; ++j)
				p[i].inside[j] = low[j] + to[j] * pull;
		}
		for (int i = 0; i < N; ++i)
		{
			const int n = (i + 1) % N;
			if (!p[i].seen && !p[n].seen)
				continue;
			const float strong[2] = { r.strong[i] * k.power, r.strong[n] * k.power };
			struct Paint
			{
				static unsigned int of( const float *c, float light, float alpha )
				{
					unsigned int v = (unsigned int)(std::min(1.0f, std::max(0.0f, alpha)) * 255.0f + 0.5f) << 24;
					for (int j = 0; j < 3; ++j)
						v |= (unsigned int)(std::min(1.0f, c[j] * light) * 255.0f + 0.5f) << (16 - 8 * j);
					return v;
				}
			};
			const auto quad = [&out]( const float *a, unsigned int ca, const float *b, unsigned int cb, const float *d, unsigned int cd, const float *e, unsigned int ce )
			{
				const UARingsVertex q[4] = { { a[0], a[1], a[2], ca }, { b[0], b[1], b[2], cb }, { d[0], d[1], d[2], cd }, { e[0], e[1], e[2], ce } };
				out.push_back(q[0]); out.push_back(q[1]); out.push_back(q[2]);
				out.push_back(q[2]); out.push_back(q[1]); out.push_back(q[3]);
			};
			// a breath of colour on the inner side: which side of the line is dangerous
			quad(p[i].line[2], Paint::of(c, k.bright, 0.16f * strong[0] * strong[0]), p[n].line[2], Paint::of(c, k.bright, 0.16f * strong[1] * strong[1]),
				p[i].inside, Paint::of(c, k.bright, 0.0f), p[n].inside, Paint::of(c, k.bright, 0.0f));
			for (int row = 0; row + 1 < ROWS; ++row)
				quad(p[i].line[row], Paint::of(c, LIGHT[row] ? k.bright : 0.10f, RIM[row] * strong[0]), p[n].line[row], Paint::of(c, LIGHT[row] ? k.bright : 0.10f, RIM[row] * strong[1]),
					p[i].line[row + 1], Paint::of(c, LIGHT[row + 1] ? k.bright : 0.10f, RIM[row + 1] * strong[0]), p[n].line[row + 1], Paint::of(c, LIGHT[row + 1] ? k.bright : 0.10f, RIM[row + 1] * strong[1]));
		}
	}
}

/// The borders of buildings while one is being placed: the same line, open or closed, whole or in dashes.
inline void UARings_build( const UARingsLook &k, const std::vector<UABorderLine> &lines, std::vector<UARingsVertex> &out )
{
	enum { ROWS = 6 };
	const float PULL = 12.0f;
	const float pixel = 2.0f / (k.projection[5] * k.height), scale = std::max(1.0f, k.height / 1080.0f);
	static const float ACROSS[ROWS] = { -4.6f, -2.0f, -1.4f, 1.4f, 2.0f, 4.6f };
	static const float RIM[ROWS] = { 0.0f, 0.55f, 1.0f, 1.0f, 0.55f, 0.0f };
	static const float COLOURS[4][3] = { { 0.94f, 0.93f, 0.89f }, { 0.25f, 0.85f, 0.22f }, { 0.97f, 0.73f, 0.22f }, { 0.93f, 0.33f, 0.25f } };	// UABorderLine::Colour

	struct Point { float line[ROWS][3], inside[3]; bool seen; };
	static std::vector<Point> p;
	out.clear();
	const auto paint = []( const float *c, float light, float alpha )
	{
		unsigned int v = (unsigned int)(std::min(1.0f, std::max(0.0f, alpha)) * 255.0f + 0.5f) << 24;
		for (int j = 0; j < 3; ++j)
			v |= (unsigned int)(std::min(1.0f, c[j] * light) * 255.0f + 0.5f) << (16 - 8 * j);
		return v;
	};
	const auto quad = [&out]( const float *a, unsigned int ca, const float *b, unsigned int cb, const float *d, unsigned int cd, const float *e, unsigned int ce )
	{
		const UARingsVertex q[4] = { { a[0], a[1], a[2], ca }, { b[0], b[1], b[2], cb }, { d[0], d[1], d[2], cd }, { e[0], e[1], e[2], ce } };
		out.push_back(q[0]); out.push_back(q[1]); out.push_back(q[2]);
		out.push_back(q[2]); out.push_back(q[1]); out.push_back(q[3]);
	};
	for (const UABorderLine &l : lines)
	{
		const int n = (int)l.at.size();
		if (n < 2)
			continue;
		const bool glow = l.inner.size() == l.at.size();
		p.resize(n);
		for (int i = 0; i < n; ++i)
		{
			const int before = i > 0 ? i - 1 : l.closed ? n - 1 : 0, after = i + 1 < n ? i + 1 : l.closed ? 0 : n - 1;
			const float at[3] = { l.at[i].x, l.at[i].y, l.at[i].z + 1.5f };
			float to[3] = { k.eye[0] - at[0], k.eye[1] - at[1], k.eye[2] - at[2] };
			const float away = std::max(1.0f, sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]));
			for (float &t : to) t /= away;
			float v[3];
			for (int j = 0; j < 3; ++j)
				v[j] = at[0] * k.view[j] + at[1] * k.view[4 + j] + at[2] * k.view[8 + j] + k.view[12 + j];
			const float w = v[2] * k.projection[11] + k.projection[15];
			const float sx = v[0] * k.projection[0] + v[2] * k.projection[8], sy = v[1] * k.projection[5] + v[2] * k.projection[9];
			p[i].seen = w > 5.0f && fabsf(sx) < w * 1.25f && fabsf(sy) < w * 1.35f;
			float along[3] = { l.at[after].x - l.at[before].x, l.at[after].y - l.at[before].y, l.at[after].z - l.at[before].z };
			const float m = std::max(0.001f, sqrtf(along[0] * along[0] + along[1] * along[1] + along[2] * along[2]));
			for (float &t : along) t /= m;
			const float side[3] = { along[1] * to[2] - along[2] * to[1], along[2] * to[0] - along[0] * to[2], along[0] * to[1] - along[1] * to[0] };
			const float s = std::max(0.001f, sqrtf(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]));
			const float pull = std::min(PULL, away * 0.3f), unit = pixel * scale * (away - pull) / s;
			for (int row = 0; row < ROWS; ++row)
				for (int j = 0; j < 3; ++j)
					p[i].line[row][j] = at[j] + to[j] * pull + side[j] * unit * ACROSS[row];
			if (glow)
			{
				p[i].inside[0] = l.inner[i].x + to[0] * pull;
				p[i].inside[1] = l.inner[i].y + to[1] * pull;
				p[i].inside[2] = l.inner[i].z + 1.5f + to[2] * pull;
			}
		}
		const float *c = COLOURS[l.colour];
		for (int i = 0; i + (l.closed ? 0 : 1) < n; ++i)
		{
			const int j = (i + 1) % n;
			if ((!p[i].seen && !p[j].seen) || (l.dashed && i % 2 == 1))
				continue;
			const float strong = l.strong * k.power;
			if (glow)
				quad(p[i].line[2], paint(c, k.bright, 0.30f * strong), p[j].line[2], paint(c, k.bright, 0.30f * strong), p[i].inside, paint(c, k.bright, 0.0f), p[j].inside, paint(c, k.bright, 0.0f));
			for (int row = 0; row + 1 < ROWS; ++row)
			{
				const bool low = row >= 2 && row <= 3, high = row + 1 >= 2 && row + 1 <= 3;
				const unsigned int ca = paint(c, low ? k.bright : 0.10f, RIM[row] * strong), cb = paint(c, high ? k.bright : 0.10f, RIM[row + 1] * strong);
				quad(p[i].line[row], ca, p[j].line[row], ca, p[i].line[row + 1], cb, p[j].line[row + 1], cb);
			}
		}
	}
}

/// Changes states of the device: the caller has to tell W3D.
void UARings_triangles( const UARingsLook &look, const std::vector<UARingsVertex> &triangles );
void UARings_draw( const UARingsLook &look, const std::vector<UARangeRing> &rings );
void UARings_draw( const UARingsLook &look, const std::vector<UABorderLine> &lines );
