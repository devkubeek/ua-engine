// UA build: draws the orders of UAOrders.h: green steel arrows that fly in to the point (amber red for an attack on the way).
// The triangles are made here without the graphics card, UARings.cpp draws them. The size is the same in pixels at any zoom.
#pragma once

#include "GameClient/UAOrders.h"
#include "W3DDevice/GameClient/UARings.h"

namespace UAOrderMarks
{
	struct Colour { float r, g, b; };
	struct Flat { float x, y, h; };		///< right and away on the ground, up, in pixels of a 1080 screen

	inline float ease( float k ) { k = std::min(1.0f, std::max(0.0f, k)); return k * k * (3.0f - 2.0f * k); }
	inline Colour mix( const Colour &a, const Colour &b, float k ) { return { a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k }; }
	inline unsigned int paint( const Colour &c, float light, float alpha )
	{
		const auto byte = []( float v ) { return (unsigned int)(std::min(1.0f, std::max(0.0f, v)) * 255.0f + 0.5f); };
		return byte(alpha) << 24 | byte(c.r * light) << 16 | byte(c.g * light) << 8 | byte(c.b * light);
	}

	/// one order: its place on the ground and the triangles
	struct Pen
	{
		float at[3], right[3], away[3], up[3], unit;
		std::vector<UARingsVertex> *out;

		void corner( const Flat &p, unsigned int c ) const
		{
			UARingsVertex v;
			float *to = &v.x;
			for (int j = 0; j < 3; ++j)
				to[j] = at[j] + (right[j] * p.x + away[j] * p.y + up[j] * p.h) * unit;
			v.colour = c;
			out->push_back(v);
		}
		void quad( const Flat &a, unsigned int ca, const Flat &b, unsigned int cb, const Flat &c, unsigned int cc, const Flat &d, unsigned int cd ) const
		{
			corner(a, ca); corner(b, cb); corner(c, cc);
			corner(c, cc); corner(b, cb); corner(d, cd);
		}
	};

	/// a steel arrow head with a ridge, its tip `r` from the point; `turn` is the side it comes from
	inline void arrow( const Pen &pen, float turn, float r, float size, float high, const Colour &colour, float light, float alpha )
	{
		enum { N = 6 };
		const float cs = cosf(turn), sn = sinf(turn), half = 15.0f * size, thick = 12.0f * size, slab = 4.6f * size;
		const auto place = [&]( float u, float v, float h ) { return Flat{ u * cs - v * sn, u * sn + v * cs, h }; };
		// round the head: tip, one arm, the notch behind, the other arm
		const float outline[N][2] = { { r, 0 }, { r + half, half }, { r + half + thick * 0.72f, half * 0.96f }, { r + thick, 0 }, { r + half + thick * 0.72f, -half * 0.96f }, { r + half, -half } };
		float wide[N][2];				// where a rim one pixel wide has its corners
		for (int i = 0; i < N; ++i)
		{
			const float *a = outline[(i + N - 1) % N], *b = outline[i], *c = outline[(i + 1) % N];
			float n0[2] = { b[1] - a[1], a[0] - b[0] }, n1[2] = { c[1] - b[1], b[0] - c[0] };
			const float l0 = sqrtf(n0[0] * n0[0] + n0[1] * n0[1]), l1 = sqrtf(n1[0] * n1[0] + n1[1] * n1[1]);
			const float x = n0[0] / l0 + n1[0] / l1, y = n0[1] / l0 + n1[1] / l1, k = 2.0f / std::max(0.8f, x * x + y * y);
			wide[i][0] = -x * k; wide[i][1] = -y * k;
		}
		const auto rim = [&]( int i, float w, float h ) { return place(outline[i][0] + wide[i][0] * w, outline[i][1] + wide[i][1] * w, h); };
		static const Colour DARK = { 0.05f, 0.06f, 0.03f };
		const unsigned int none = paint(DARK, 1.0f, 0.0f), shade = paint(DARK, 1.0f, 0.42f * alpha), line = paint(DARK, 1.0f, 0.9f * alpha);
		const Flat low = place(r + thick * 0.5f, 0, 0);

		for (int i = 0; i < N; ++i)		// shadow on the ground: softer the higher the arrow flies
		{
			const int n = (i + 1) % N;
			const float soft = 3.0f + high * 0.3f;
			pen.quad(low, shade, low, shade, rim(i, 0, 0), shade, rim(n, 0, 0), shade);
			pen.quad(rim(i, 0, 0), shade, rim(n, 0, 0), shade, rim(i, soft, 0), none, rim(n, soft, 0), none);
		}
		for (int i = 0; i < N; ++i)		// the side of the plate and the dark line round it
		{
			const int n = (i + 1) % N;
			const unsigned int side = paint(colour, 0.26f * light, alpha);
			pen.quad(rim(i, 0.6f, high), side, rim(n, 0.6f, high), side, rim(i, 0.6f, high + slab), side, rim(n, 0.6f, high + slab), side);
			pen.quad(rim(i, 0, high + slab), line, rim(n, 0, high + slab), line, rim(i, 1.0f, high + slab), line, rim(n, 1.0f, high + slab), line);
			pen.quad(rim(i, 1.0f, high + slab), line, rim(n, 1.0f, high + slab), line, rim(i, 2.3f, high + slab), none, rim(n, 2.3f, high + slab), none);
		}
		for (int s = 0; s < 2; ++s)		// the two slopes of each arm take the light of the left upper side of the picture
		{
			const float *end = outline[s ? 5 : 1], *back = outline[s ? 4 : 2], ridge = high + slab * 1.5f;
			const Flat f0 = place(r, 0, high + slab), f1 = place(end[0], end[1], high + slab), k0 = place(r + thick, 0, high + slab), k1 = place(back[0], back[1], high + slab);
			const Flat m0 = place(r + thick * 0.5f, 0, ridge), m1 = place((end[0] + back[0]) * 0.5f, (end[1] + back[1]) * 0.5f, ridge);
			const float v = s ? -0.707f : 0.707f, nx = -0.707f * cs - v * sn, ny = -0.707f * sn + v * cs;	// where the front slope looks
			const float lit = nx * -0.6f + ny * 0.8f;
			const unsigned int front = paint(colour, light * (0.82f + 0.50f * lit), alpha), rear = paint(colour, light * (0.82f - 0.50f * lit), alpha);
			const unsigned int edge = paint(mix(colour, { 1, 1, 0.9f }, 0.35f), light * 1.1f, alpha);
			pen.quad(f0, front, f1, front, m0, edge, m1, edge);
			pen.quad(m0, edge, m1, edge, k0, rear, k1, rear);
		}
	}

	/// light that runs out from the point when the arrows meet
	inline void ring( const Pen &pen, float r, float width, const Colour &colour, float alpha )
	{
		enum { N = 40 };
		const unsigned int none = paint(colour, 1.0f, 0.0f), full = paint(colour, 1.0f, alpha);
		for (int i = 0; i < N; ++i)
		{
			const float a = 6.2831853f * i / N, b = 6.2831853f * (i + 1) / N;
			const auto p = []( float t, float q ) { return Flat{ cosf(t) * q, sinf(t) * q, 0.5f }; };
			const float in = std::max(0.0f, r - width);
			pen.quad(p(a, in), none, p(b, in), none, p(a, r), full, p(b, r), full);
			pen.quad(p(a, r), full, p(b, r), full, p(a, r + width * 0.45f), none, p(b, r + width * 0.45f), none);
		}
	}

	inline void build( const UARingsLook &k, const UAOrder *orders, int count, unsigned int now, std::vector<UARingsVertex> &out )
	{
		static const Colour BODY[2] = { { 0.50f, 0.72f, 0.20f }, { 0.90f, 0.36f, 0.14f } }, GLOW[2] = { { 0.76f, 0.98f, 0.36f }, { 1.0f, 0.62f, 0.26f } };
		const float PULL = 15.0f, HIT = 330.0f, scale = std::max(1.0f, k.height / 1080.0f);
		out.clear();
		for (int o = 0; o < count; ++o)
		{
			const UAOrder &order = orders[o];
			const float t = (float)(now - order.start);
			const Colour &body = BODY[order.kind], &glow = GLOW[order.kind];
			Pen pen;
			pen.out = &out;
			const float at[3] = { order.at.x, order.at.y, order.at.z + 1.5f }, up[3] = { order.up.x, order.up.y, order.up.z };
			float to[3] = { k.eye[0] - at[0], k.eye[1] - at[1], k.eye[2] - at[2] };
			const float away = std::max(1.0f, sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2])), pull = std::min(PULL, away * 0.3f);
			pen.unit = 2.0f / (k.projection[5] * k.height) * scale * (away - pull);
			// right of the picture, laid on the ground
			float side[3] = { k.view[0], k.view[4], k.view[8] };
			const float d = side[0] * up[0] + side[1] * up[1] + side[2] * up[2];
			for (int j = 0; j < 3; ++j) side[j] -= up[j] * d;
			const float l = std::max(0.001f, sqrtf(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]));
			for (int j = 0; j < 3; ++j)
			{
				pen.at[j] = at[j] + to[j] / away * pull;
				pen.right[j] = side[j] / l;
				pen.up[j] = up[j];
			}
			for (int j = 0; j < 3; ++j)
				pen.away[j] = up[(j + 1) % 3] * pen.right[(j + 2) % 3] - up[(j + 2) % 3] * pen.right[(j + 1) % 3];

			if (t > HIT * 0.8f)
			{
				const float q = std::min(1.0f, (t - HIT * 0.8f) / (UAORDER_LIFE - HIT * 0.8f)), open = 1.0f - (1.0f - q) * (1.0f - q);
				ring(pen, 6.0f + 56.0f * open, 6.0f + 9.0f * open, glow, 1.0f * k.power * (1.0f - q) * (1.0f - q) * ease(q / 0.12f));
				ring(pen, 7.0f + 5.0f * q, 13.0f, glow, 1.0f * k.power * (1.0f - q) * (1.0f - q));
			}
			for (int row = 1; row >= 0; --row)		// the second row follows close behind
			{
				const float p = std::max(0.0f, t - 75.0f * row), way = std::min(1.0f, p / HIT), q = way * way * (2.2f - 1.2f * way);
				const float r = 74.0f + (9.0f - 74.0f) * q + row * 14.0f * q, high = 20.0f * (1.0f - q) * (1.0f - q);
				const float gone = ease((t - HIT - 60.0f - 20.0f * row) / 170.0f), alpha = k.power * ease(p / 80.0f) * (1.0f - gone) * (row ? 0.75f : 1.0f);
				if (alpha <= 0.01f)
					continue;
				const Colour c = mix(body, glow, ease((q - 0.35f) / 0.65f) * (row ? 0.35f : 0.7f));
				static const int ORDER[4] = { 1, 0, 2, 3 };		// from the far one to the near one
				for (int i : ORDER)
					arrow(pen, 1.5707963f * i, r, row ? 0.8f : 1.0f, high, c, k.bright, alpha);
			}
		}
	}
}
