// UA build: mud under the vehicles, see UARuts.h. Program: tools/gfx/shaders.py, mud().
// The map says where the earth is churned and how deep; clods come from a small tile, prints of tracks and tyres are strips on top.
#include "W3DDevice/GameClient/UARuts.h"
#include "WW3D2/dx8wrapper.h"
#include "W3DDevice/GameClient/UALightShaders.h"

#include <algorithm>
#include <map>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <vector>

namespace
{
	enum { MAP_SIZE = 3072, COARSE = 575, MOST_THROWN = 700, TEX = 32, CLODS = 512, PRINT = 128, PRINTS = 3000 };
	const float COARSE_CELL = UARUTS_SIDE / COARSE;
	const float DRY_STEP = 2.4f;			// seconds until dry ruts lose one of 255 parts: one pass is gone in 3 minutes, a busy way in 10
	const float PRINT_LIFE = 90.0f;			// seconds, the rain washes prints away
	const float CLOD_SIDE = 48.0f, PRINT_SIDE = 8.0f;	// world units of one tile
	const float FALL = 62.0f;				// how fast thrown mud comes down again

	struct Corner { float x, y, z, rhw; DWORD colour; };
	struct Vertex { float x, y, z; DWORD colour; float u, v; };
	struct Last { float x, y, sideX, sideY, z[2], outer[2], along, deep, carried; };
	struct Print { Last from, to; float half, wide, strong, before, born; bool tracks; };		///< a piece of both ruts of a vehicle
	struct Clod { float at[3], speed[3], size, age, life; float tone; };

	std::vector<UARutStep> s_steps;
	std::vector<Corner> s_corners;
	std::vector<Vertex> s_out;
	std::vector<Clod> s_thrown;
	std::map<unsigned int, Last> s_last;
	std::vector<unsigned char> s_coarse;
	std::vector<Print> s_prints;			///< a ring, the oldest are replaced
	size_t s_nextPrint = 0;
	IDirect3DTexture8 *s_map = nullptr, *s_drop = nullptr, *s_clods = nullptr, *s_print = nullptr;
	IDirect3DSurface8 *s_surface = nullptr;
	DWORD s_shader = 0;
	int s_warm = 0;						// pictures that are still drawn only to warm up
	bool s_refused = false, s_any = false, s_fresh = false;
	float s_seconds = -1.0f, s_dry = 0.0f, s_wet = 0.0f, s_thrownAt = -1.0f, s_left = 0.0f;

	LPDIRECT3DDEVICE8 device() { return DX8Wrapper::_Get_D3D_Device8(); }
	float clamp01( float v ) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

	bool makeClods();
	bool makePrint();

	bool ready()
	{
		LPDIRECT3DDEVICE8 dev = device();
		if (!dev || s_refused)
			return false;
		if (!s_map)
		{
			if (FAILED(dev->CreateTexture(MAP_SIZE, MAP_SIZE, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &s_map)) || !s_map)
			{
				s_map = nullptr;
				s_refused = true;
				fprintf(stderr, "[RUTS] the map was refused\n");
				return false;
			}
			s_map->GetSurfaceLevel(0, &s_surface);
			s_fresh = true;
		}
		if (!makeClods() || !makePrint())
		{
			s_refused = true;
			fprintf(stderr, "[RUTS] the pictures were refused\n");
			return false;
		}
		if (!s_shader && FAILED(dev->CreatePixelShader(UALightShaders::Mud, &s_shader)))
		{
			s_shader = 0;
			s_refused = true;
			fprintf(stderr, "[RUTS] the program was refused\n");
			return false;
		}
		return true;
	}

	unsigned int mix( unsigned int h )
	{
		h = (h ^ (h >> 13)) * 1274126177u;
		return h ^ (h >> 16);
	}
	float part( unsigned int h, int shift ) { return (h >> shift & 255) / 255.0f; }

	/// all levels of a picture whose four channels are 0..1; it repeats on both sides
	bool fillTexture( IDirect3DTexture8 *to, std::vector<float> &p, int size )
	{
		for (unsigned int level = 0; level < to->GetLevelCount(); ++level)
		{
			D3DLOCKED_RECT r;
			if (FAILED(to->LockRect(level, &r, nullptr, 0)))
				return false;
			for (int y = 0; y < size; ++y)
				for (int x = 0; x < size; ++x)
				{
					const float *c = &p[(y * size + x) * 4];
					((DWORD *)((char *)r.pBits + y * r.Pitch))[x] = D3DCOLOR_COLORVALUE(clamp01(c[0]), clamp01(c[1]), clamp01(c[2]), clamp01(c[3]));
				}
			to->UnlockRect(level);
			const int half = size / 2;
			for (int y = 0; y < half; ++y)
				for (int x = 0; x < half; ++x)
					for (int c = 0; c < 4; ++c)
						p[(y * half + x) * 4 + c] = 0.25f * (p[(y * 2 * size + x * 2) * 4 + c] + p[(y * 2 * size + x * 2 + 1) * 4 + c]
							+ p[((y * 2 + 1) * size + x * 2) * 4 + c] + p[((y * 2 + 1) * size + x * 2 + 1) * 4 + c]);
			size = std::max(1, half);
		}
		return true;
	}

	/// churned earth: thousands of lumps lying on each other. Red and green: slope, blue: height, alpha: tone
	bool makeClods()
	{
		if (s_clods)
			return true;
		if (FAILED(device()->CreateTexture(CLODS, CLODS, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &s_clods)) || !s_clods)
		{
			s_clods = nullptr;
			return false;
		}
		std::vector<float> height(CLODS * CLODS, 0.0f), tone(CLODS * CLODS, 0.5f);
		static const struct { int count; float smallest, largest, high; } KINDS[4] = { { 60, 22, 40, 0.55f }, { 420, 8, 17, 0.62f }, { 2600, 3, 7, 0.42f }, { 7000, 1.4f, 3, 0.26f } };
		unsigned int seed = 7;
		for (int kind = 0; kind < 4; ++kind)
			for (int i = 0; i < KINDS[kind].count; ++i)
			{
				const unsigned int h = mix(++seed * 374761393u), g = mix(h + 668265263u);
				const float cx = (h & 0xffff) / 65536.0f * CLODS, cy = (h >> 16) / 65536.0f * CLODS;
				const float r = KINDS[kind].smallest + (KINDS[kind].largest - KINDS[kind].smallest) * part(g, 0) * part(g, 0);
				const float turn = part(g, 8) * 6.2832f, c = cosf(turn), n = sinf(turn), flat = 1.0f + 0.9f * part(g, 16), light = part(g, 24);
				const float at = height[((int)cy & (CLODS - 1)) * CLODS + ((int)cx & (CLODS - 1))] * 0.55f;
				const int span = (int)r + 1;
				for (int y = -span; y <= span; ++y)
					for (int x = -span; x <= span; ++x)
					{
						const float u = (x * c + y * n) / r, v = (y * c - x * n) / r * flat;
						const float bent = u * u * (1.0f + 0.35f * v) + v * v + 0.22f * u * v;	// not a plain egg
						if (bent >= 1.0f)
							continue;
						const int to = (((int)cy + y) & (CLODS - 1)) * CLODS + (((int)cx + x) & (CLODS - 1));
						const float top = at + KINDS[kind].high * std::min(1.0f, 1.5f * sqrtf(1.0f - bent)) * (0.55f + 0.45f * light);
						if (top > height[to])
						{
							height[to] = top;
							tone[to] = 0.25f + 0.6f * light;
						}
					}
			}
		float highest = 0.01f;
		for (float v : height)
			highest = std::max(highest, v);
		std::vector<float> p(CLODS * CLODS * 4);
		for (int y = 0; y < CLODS; ++y)
			for (int x = 0; x < CLODS; ++x)
			{
				float *o = &p[(y * CLODS + x) * 4];
				const float *row = &height[y * CLODS];
				o[0] = 0.5f + (row[(x - 1) & (CLODS - 1)] - row[(x + 1) & (CLODS - 1)]) * 1.6f;
				o[1] = 0.5f + (height[((y - 1) & (CLODS - 1)) * CLODS + x] - height[((y + 1) & (CLODS - 1)) * CLODS + x]) * 1.6f;
				o[2] = row[x] / highest;
				o[3] = tone[y * CLODS + x];
			}
		return fillTexture(s_clods, p, CLODS);
	}

	/// left half: pads of a track, right half: blocks of a tyre. Grey 0.5 changes nothing, the picture is multiplied with twice of it
	bool makePrint()
	{
		if (s_print)
			return true;
		if (FAILED(device()->CreateTexture(PRINT, PRINT, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &s_print)) || !s_print)
		{
			s_print = nullptr;
			return false;
		}
		std::vector<float> h(PRINT * PRINT), p(PRINT * PRINT * 4);
		for (int y = 0; y < PRINT; ++y)
			for (int x = 0; x < PRINT; ++x)
			{
				const bool tyre = x >= PRINT / 2;
				const float u = ((x & (PRINT / 2 - 1)) + 0.5f) / (PRINT / 2) * 2.0f - 1.0f, a = fabsf(u);	// -1..1 over the rut
				float along = (float)y / PRINT * (tyre ? 8.0f : 5.0f) + (tyre ? a * 1.1f + (u > 0 ? 0.5f : 0.0f) : 0.0f);
				along -= floorf(along);
				const float bar = clamp01((0.30f - fabsf(along - 0.5f)) * 9.0f);
				const float over = tyre ? clamp01((a - 0.10f) * 14.0f) * clamp01((0.80f - a) * 9.0f) : clamp01((a - 0.07f) * 14.0f) * clamp01((0.86f - a) * 12.0f);
				h[y * PRINT + x] = bar * over;	// how deep the pad went in
			}
		for (int y = 0; y < PRINT; ++y)
			for (int x = 0; x < PRINT; ++x)
			{
				const float in = h[y * PRINT + x], before = h[((y - 2) & (PRINT - 1)) * PRINT + x];
				const float grey = 0.5f - 0.24f * in + 0.34f * std::max(0.0f, before - in);
				for (int c = 0; c < 4; ++c)
					p[(y * PRINT + x) * 4 + c] = grey;
			}
		return fillTexture(s_print, p, PRINT);
	}

	Corner corner( float x, float y, float red, float green, float blue )
	{
		const float k = MAP_SIZE / UARUTS_SIDE;
		const Corner c = { x * k - 0.5f, y * k - 0.5f, 0.0f, 1.0f, D3DCOLOR_COLORVALUE(clamp01(red), clamp01(green), clamp01(blue), 1.0f) };
		return c;
	}

	/// a ribbon from one place to the next with a height of the colours at every corner of its cut
	void ribbon( const Last &a, const Last &b, const float *acrossA, const float *acrossB, const float *red, const float *green, float blue, int count, const float strong[2], const float churned[2] )
	{
		for (int i = 0; i + 1 < count; ++i)
		{
			const float left = green[i] > 0.0f ? blue : 0.0f, right = green[i + 1] > 0.0f ? blue : 0.0f;
			const Corner q[4] = {
				corner(a.x + a.sideX * acrossA[i], a.y + a.sideY * acrossA[i], red[i] * strong[0], green[i] * churned[0], left * churned[0]),
				corner(a.x + a.sideX * acrossA[i + 1], a.y + a.sideY * acrossA[i + 1], red[i + 1] * strong[0], green[i + 1] * churned[0], right * churned[0]),
				corner(b.x + b.sideX * acrossB[i], b.y + b.sideY * acrossB[i], red[i] * strong[1], green[i] * churned[1], left * churned[1]),
				corner(b.x + b.sideX * acrossB[i + 1], b.y + b.sideY * acrossB[i + 1], red[i + 1] * strong[1], green[i + 1] * churned[1], right * churned[1]) };
			s_corners.push_back(q[0]); s_corners.push_back(q[1]); s_corners.push_back(q[2]);
			s_corners.push_back(q[2]); s_corners.push_back(q[1]); s_corners.push_back(q[3]);
		}
	}

	/// earth pushed out to the side: a small pyramid of green
	void lump( float x, float y, float size, float green, float blue )
	{
		const Corner top = corner(x, y, 0.0f, green, blue);
		static const float RING[5][2] = { { 1, 0.2f }, { 0.1f, 1 }, { -0.9f, 0.3f }, { -0.3f, -1 }, { 1, 0.2f } };
		for (int i = 0; i < 4; ++i)
		{
			s_corners.push_back(top);
			s_corners.push_back(corner(x + RING[i][0] * size, y + RING[i][1] * size, 0.0f, 0.0f, 0.0f));
			s_corners.push_back(corner(x + RING[i + 1][0] * size, y + RING[i + 1][1] * size, 0.0f, 0.0f, 0.0f));
		}
	}

	void trample( float x, float y, float amount )
	{
		const int cx = (int)(x / COARSE_CELL), cy = (int)(y / COARSE_CELL);
		if (cx < 0 || cy < 0 || cx >= COARSE || cy >= COARSE)
			return;
		unsigned char &c = s_coarse[cy * COARSE + cx];
		c = (unsigned char)std::min(255.0f, c + amount * 255.0f);
	}

	float print( float churned ) { return std::min(1.0f, churned * 1.8f) * (0.55f + 0.45f * churned); }

	void press( const UARutStep &s )
	{
		const unsigned int h = mix((unsigned int)(int)(s.x * 7.0f) * 374761393u + (unsigned int)(int)(s.y * 7.0f) * 668265263u + s.who);
		Last now = { s.x, s.y, -s.dirY, s.dirX, { s.z[0], s.z[1] }, { 1.5f + 5.5f * part(h, 0) * part(h, 0), 1.5f + 5.5f * part(h, 8) * part(h, 8) }, 0.0f, s.deep, s.carried };
		std::map<unsigned int, Last>::iterator found = s_last.find(s.who);
		const float dx = found == s_last.end() ? 0.0f : now.x - found->second.x, dy = found == s_last.end() ? 0.0f : now.y - found->second.y;
		if (found == s_last.end() && s_last.size() >= 1024)
		{
			s_last.clear();		// the dead of a long match
			found = s_last.end();
		}
		if (found == s_last.end() || s.begins || dx * dx + dy * dy > 40.0f * 40.0f)
		{
			now.deep = now.carried = 0.0f;	// the first piece grows out of nothing
			s_last[s.who] = now;
			return;
		}
		const Last &old = found->second;
		now.along = old.along + sqrtf(dx * dx + dy * dy) / PRINT_SIDE;
		now.along -= now.along > 1000.0f ? 1000.0f : 0.0f;

		// One pass only marks the ground. The next ones over the same place add to it: deeper, and wider because the borders are thin.
		const float half = s.gap * 0.5f, w = s.wide * 0.5f, red = 0.30f, green = 0.40f, thin = green * 0.35f;
		float across[2][14];
		for (int end = 0; end < 2; ++end)
		{
			const Last &l = end ? now : old;
			const float a[14] = { -half - w - l.outer[1] - 4.0f, -half - w - l.outer[1] * 0.5f, -half - w, -half - w * 0.6f, -half + w * 0.6f, -half + w, -half + w + 2.0f,
			                      half - w - 2.0f, half - w, half - w * 0.6f, half + w * 0.6f, half + w, half + w + l.outer[0] * 0.5f, half + w + l.outer[0] + 4.0f };
			memcpy(across[end], a, sizeof(a));
		}
		const float reds[14] = { 0, 0, 0, red, red, 0, 0, 0, 0, red, red, 0, 0, 0 };
		const float greens[14] = { 0, thin, green * 0.8f, green, green, green * 0.8f, thin, thin, green * 0.8f, green, green, green * 0.8f, thin, 0 };
		const float blue = s.turf ? 0.30f : 0.0f;
		const float strong[2] = { old.deep, now.deep }, churned[2] = { std::max(old.deep, old.carried * 0.75f), std::max(now.deep, now.carried * 0.75f) };
		ribbon(old, now, across[0], across[1], reds, greens, blue, 14, strong, churned);
		for (int side = 0; side < 2; ++side)
			if (part(h, 16 + side * 8) < 0.12f + 0.55f * churned[1])
			{
				const float out = (side ? -1.0f : 1.0f) * (half + w + 1.0f + 4.0f * part(h, 4 + side * 8));
				lump(now.x + now.sideX * out, now.y + now.sideY * out, 1.6f + 2.6f * part(h, 12), 0.42f * churned[1], blue * churned[1]);
			}
		for (int side = -1; side <= 1; side += 2)
			trample(now.x + now.sideX * half * side, now.y + now.sideY * half * side, 0.40f * s.deep);

		const Print p = { old, now, half, w * 1.12f, print(churned[1]) * (0.72f + 0.28f * part(h, 20)), print(churned[0]), s_seconds, s.tracks };
		if (s_prints.size() < PRINTS)
			s_prints.push_back(p);
		else
		{
			s_prints[s_nextPrint] = p;
			s_nextPrint = (s_nextPrint + 1) % PRINTS;
		}
		found->second = now;
	}

	void state( const DWORD (*list)[2], int count )
	{
		for (int i = 0; i < count; ++i)
			device()->SetRenderState((D3DRENDERSTATETYPE)list[i][0], list[i][1]);
	}

	/// x and y of the world as coordinates of a stage: position seen from the camera, back into the world
	void worldCoordinates( int stage, float scale, float move )
	{
		LPDIRECT3DDEVICE8 dev = device();
		D3DMATRIX view, to = {};
		dev->GetTransform(D3DTS_VIEW, &view);
		for (int out = 0; out < 2; ++out)
		{
			to.m[3][out] = move;
			for (int i = 0; i < 3; ++i)
			{
				to.m[i][out] = scale * view.m[out][i];
				to.m[3][out] -= scale * view.m[3][i] * view.m[out][i];
			}
		}
		to.m[2][2] = to.m[3][3] = 1.0f;
		dev->SetTransform((D3DTRANSFORMSTATETYPE)(D3DTS_TEXTURE0 + stage), &to);
		dev->SetTextureStageState(stage, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_CAMERASPACEPOSITION);
		dev->SetTextureStageState(stage, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT2);
	}

	/// a lump with ragged edges
	bool makeDrop()
	{
		if (s_drop)
			return true;
		if (FAILED(device()->CreateTexture(TEX, TEX, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &s_drop)) || !s_drop)
			return false;
		D3DLOCKED_RECT r;
		if (FAILED(s_drop->LockRect(0, &r, nullptr, 0)))
			return false;
		for (int y = 0; y < TEX; ++y)
			for (int x = 0; x < TEX; ++x)
			{
				const float u = (x + 0.5f) / TEX * 2.0f - 1.0f, v = (y + 0.5f) / TEX * 2.0f - 1.0f, turn = atan2f(v, u);
				const float edge = 0.66f + 0.14f * sinf(turn * 3.0f + 0.7f) + 0.10f * sinf(turn * 7.0f);
				const float a = clamp01((edge - sqrtf(u * u + v * v)) * 5.0f);
				((DWORD *)((char *)r.pBits + y * r.Pitch))[x] = (DWORD)(a * 255.0f + 0.5f) << 24 | 0xffffff;
			}
		s_drop->UnlockRect(0);
		return true;
	}
}

void UARuts_step( const UARutStep &step )
{
	if (s_steps.size() < 1024)
		s_steps.push_back(step);
}

void UARuts_update( float seconds, float wet )
{
	const float passed = s_seconds < 0.0f || seconds < s_seconds || seconds > s_seconds + 2.0f ? 0.0f : seconds - s_seconds;
	s_seconds = seconds;
	s_wet = wet;
	const bool warm = s_warm > 0;
	if (warm)
		--s_warm;
	if (s_steps.empty() && !s_any && !warm)
		return;
	if (!ready())
	{
		s_steps.clear();
		return;
	}
	if (s_coarse.empty())
		s_coarse.assign(COARSE * COARSE, 0);

	s_corners.clear();
	for (const UARutStep &s : s_steps)
		press(s);
	s_steps.clear();

	s_dry = wet > 0.10f ? 0.0f : s_dry + passed;
	const bool dries = (s_dry >= DRY_STEP && s_any) || warm;
	const bool pressed = !s_corners.empty();
	if (warm && !pressed)
	{
		// black on black: the graphics card gets its programs now, not in the first rain
		lump(10.0f, 10.0f, 2.0f, 0.0f, 0.0f);
	}
	if (s_corners.empty() && !dries && !s_fresh)
		return;

	LPDIRECT3DDEVICE8 dev = device();
	IDirect3DSurface8 *target = nullptr, *depth = nullptr;
	D3DVIEWPORT8 viewport;
	dev->GetRenderTarget(&target);
	dev->GetDepthStencilSurface(&depth);
	dev->GetViewport(&viewport);
	if (target && SUCCEEDED(dev->SetRenderTarget(s_surface, nullptr)))
	{
		const D3DVIEWPORT8 all = { 0, 0, MAP_SIZE, MAP_SIZE, 0.0f, 1.0f };
		dev->SetViewport(&all);
		if (s_fresh)
			dev->Clear(0, nullptr, D3DCLEAR_TARGET, 0xff000000, 1.0f, 0);
		s_fresh = false;
		static const DWORD STATES[][2] = {
			{ D3DRS_ZENABLE, FALSE }, { D3DRS_ZWRITEENABLE, FALSE }, { D3DRS_LIGHTING, FALSE }, { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_FOGENABLE, FALSE },
			{ D3DRS_STENCILENABLE, FALSE }, { D3DRS_ALPHATESTENABLE, FALSE }, { D3DRS_FILLMODE, D3DFILL_SOLID }, { D3DRS_COLORWRITEENABLE, 0x7 },
			{ D3DRS_ALPHABLENDENABLE, TRUE }, { D3DRS_SRCBLEND, D3DBLEND_ONE }, { D3DRS_DESTBLEND, D3DBLEND_ONE },
		};
		state(STATES, sizeof(STATES) / sizeof(STATES[0]));
		dev->SetPixelShader(0);
		dev->SetTexture(0, nullptr);
		dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
		dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
		dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
		dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
		dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
		dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
		dev->SetVertexShader(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
		if (dries)
		{
			const int parts = warm ? 0 : std::min(20, (int)(s_dry / DRY_STEP));
			s_dry -= parts * DRY_STEP;
			const DWORD c = 0xff000000u | (DWORD)parts * 0x010101u;
			const float e = MAP_SIZE - 0.5f;
			const Corner q[4] = { { -0.5f, -0.5f, 0, 1, c }, { e, -0.5f, 0, 1, c }, { -0.5f, e, 0, 1, c }, { e, e, 0, 1, c } };
			dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_REVSUBTRACT);
			dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(Corner));
			dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
			s_left -= parts;
			for (unsigned char &g : s_coarse)
				g = (unsigned char)std::max(0, g - parts);
		}
		if (!s_corners.empty())
		{
			for (size_t i = 0; i < s_corners.size(); i += 30000)
				dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, (UINT)(std::min<size_t>(30000, s_corners.size() - i) / 3), &s_corners[i], sizeof(Corner));
			s_left = pressed ? 255.0f : std::max(s_left, 1.0f);
		}
		s_any = s_left > 0.0f && !(warm && s_warm == 0 && s_left <= 1.0f);
		dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
		dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
		dev->SetRenderState(D3DRS_ZENABLE, TRUE);
		dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
		dev->SetRenderTarget(target, depth);
		dev->SetViewport(&viewport);
	}
	if (target) target->Release();
	if (depth) depth->Release();
}

IDirect3DTexture8 *UARuts_texture()
{
	return s_any && !s_fresh ? s_map : nullptr;
}

void UARuts_warm()
{
	s_warm = 4;
}

bool UARuts_at( float x, float y )
{
	if (!s_any || s_coarse.empty() || x < 0.0f || y < 0.0f || x >= UARUTS_SIDE || y >= UARUTS_SIDE)
		return false;
	return s_coarse[std::min((int)COARSE - 1, (int)(y / COARSE_CELL)) * COARSE + std::min((int)COARSE - 1, (int)(x / COARSE_CELL))] > 100;
}

bool UARuts_begin( IDirect3DTexture8 *noise, const float sun[3] )
{
	if (!noise || !UARuts_texture() || !s_shader)
		return false;
	LPDIRECT3DDEVICE8 dev = device();
	IDirect3DTexture8 *textures[3] = { s_map, s_clods, noise };
	for (int i = 0; i < 3; ++i)
	{
		dev->SetTexture(i, textures[i]);
		dev->SetTextureStageState(i, D3DTSS_ADDRESSU, i ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
		dev->SetTextureStageState(i, D3DTSS_ADDRESSV, i ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
		dev->SetTextureStageState(i, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		dev->SetTextureStageState(i, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		dev->SetTextureStageState(i, D3DTSS_MIPFILTER, i ? D3DTEXF_LINEAR : D3DTEXF_NONE);
	}
	worldCoordinates(0, 1.0f / UARUTS_SIDE, 0.0f);
	worldCoordinates(1, 1.0f / CLOD_SIDE, 0.0f);
	worldCoordinates(2, 1.0f / 315.0f, 0.0f);
	const float flat = std::max(0.05f, sqrtf(sun[0] * sun[0] + sun[1] * sun[1]));
	const float c0[4] = { 1.0f / MAP_SIZE, 0.0f, 1.0f, s_wet }, c1[4] = { sun[0] / flat, sun[1] / flat, 0.16f, 0.0f };
	dev->SetPixelShaderConstant(0, c0, 1);
	dev->SetPixelShaderConstant(1, c1, 1);
	static const DWORD STATES[][2] = {
		{ D3DRS_ALPHABLENDENABLE, TRUE }, { D3DRS_SRCBLEND, D3DBLEND_SRCALPHA }, { D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA }, { D3DRS_ALPHATESTENABLE, FALSE },
		{ D3DRS_ZENABLE, TRUE }, { D3DRS_ZFUNC, D3DCMP_LESSEQUAL }, { D3DRS_ZWRITEENABLE, FALSE }, { D3DRS_COLORWRITEENABLE, 0x7 },
	};
	state(STATES, sizeof(STATES) / sizeof(STATES[0]));
	dev->SetPixelShader(s_shader);
	return true;
}

void UARuts_end()
{
	LPDIRECT3DDEVICE8 dev = device();
	dev->SetPixelShader(0);
	dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
	dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
	dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
	for (int i = 0; i < 3; ++i)
	{
		dev->SetTexture(i, nullptr);
		dev->SetTextureStageState(i, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
		dev->SetTextureStageState(i, D3DTSS_TEXCOORDINDEX, i);
	}
}

void UARuts_prints( float x, float y, float reach )
{
	if (!s_print)
		return;
	s_out.clear();
	if (s_warm > 0)
	{
		const Vertex v = { x, y, -500.0f, 0x00ffffff, 0.0f, 0.0f };
		s_out.assign(6, v);
	}
	for (const Print &p : s_prints)
	{
		const float dx = p.to.x - x, dy = p.to.y - y, age = s_seconds - p.born;
		if (dx * dx + dy * dy > reach * reach || age > PRINT_LIFE || age < 0.0f)
			continue;
		const float fade = std::min(1.0f, (PRINT_LIFE - age) / (PRINT_LIFE * 0.6f));
		const DWORD colours[2] = { (DWORD)(clamp01(p.before * fade) * 255.0f) << 24 | 0xffffff, (DWORD)(clamp01(p.strong * fade) * 255.0f) << 24 | 0xffffff };
		const float u = p.tracks ? 0.0f : 0.5f, back = floorf(p.from.along);
		for (int side = 0; side < 2; ++side)
		{
			const float middle = side ? -p.half : p.half;
			Vertex q[4];
			for (int k = 0; k < 4; ++k)
			{
				const Last &l = k & 2 ? p.to : p.from;
				const float out = middle + (k & 1 ? p.wide : -p.wide);
				q[k].x = l.x + l.sideX * out;
				q[k].y = l.y + l.sideY * out;
				q[k].z = l.z[side] + 0.30f;
				q[k].colour = colours[k >> 1];
				q[k].u = u + (k & 1 ? 0.496f : 0.004f);
				q[k].v = l.along - back;
			}
			s_out.push_back(q[0]); s_out.push_back(q[1]); s_out.push_back(q[2]);
			s_out.push_back(q[2]); s_out.push_back(q[1]); s_out.push_back(q[3]);
		}
	}
	if (s_out.empty())
		return;
	LPDIRECT3DDEVICE8 dev = device();
	D3DMATRIX world;
	dev->GetTransform(D3DTS_WORLD, &world);
	const float one[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
	dev->SetTransform(D3DTS_WORLD, (const D3DMATRIX *)one);
	static const DWORD STAGE[][2] = {
		{ D3DTSS_COLOROP, D3DTOP_BLENDDIFFUSEALPHA }, { D3DTSS_COLORARG1, D3DTA_TEXTURE }, { D3DTSS_COLORARG2, D3DTA_TFACTOR },
		{ D3DTSS_ALPHAOP, D3DTOP_SELECTARG1 }, { D3DTSS_ALPHAARG1, D3DTA_DIFFUSE },
		{ D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP }, { D3DTSS_ADDRESSV, D3DTADDRESS_WRAP },
		{ D3DTSS_MINFILTER, D3DTEXF_LINEAR }, { D3DTSS_MAGFILTER, D3DTEXF_LINEAR }, { D3DTSS_MIPFILTER, D3DTEXF_LINEAR },
		{ D3DTSS_TEXCOORDINDEX, 0 }, { D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE },
	};
	static const DWORD STATES[][2] = {
		{ D3DRS_LIGHTING, FALSE }, { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_FOGENABLE, FALSE }, { D3DRS_SPECULARENABLE, FALSE },
		{ D3DRS_ZENABLE, TRUE }, { D3DRS_ZFUNC, D3DCMP_LESSEQUAL }, { D3DRS_ZWRITEENABLE, FALSE }, { D3DRS_ZBIAS, 8 },
		{ D3DRS_ALPHATESTENABLE, FALSE }, { D3DRS_ALPHABLENDENABLE, TRUE }, { D3DRS_SRCBLEND, D3DBLEND_DESTCOLOR }, { D3DRS_DESTBLEND, D3DBLEND_SRCCOLOR },
		{ D3DRS_TEXTUREFACTOR, 0xff808080 }, { D3DRS_COLORWRITEENABLE, 0x7 },
	};
	dev->SetPixelShader(0);
	dev->SetVertexShader(D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1);
	dev->SetTexture(0, s_print);
	dev->SetTexture(1, nullptr);
	for (const DWORD *s : STAGE)
		dev->SetTextureStageState(0, (D3DTEXTURESTAGESTATETYPE)s[0], s[1]);
	dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
	dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
	state(STATES, sizeof(STATES) / sizeof(STATES[0]));
	dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, (UINT)(s_out.size() / 3), &s_out[0], sizeof(Vertex));
	dev->SetTexture(0, nullptr);
	dev->SetRenderState(D3DRS_ZBIAS, 0);
	dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
	dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
	dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
	dev->SetTransform(D3DTS_WORLD, &world);
}

void UARuts_throw( const float at[3], const float speed[3], float size, unsigned int seed )
{
	if (s_thrown.size() >= MOST_THROWN)
		return;
	unsigned int h = seed * 2654435761u;
	h ^= h >> 15;
	Clod c;
	for (int i = 0; i < 3; ++i)
	{
		c.at[i] = at[i];
		c.speed[i] = speed[i];
	}
	c.size = size;
	c.age = 0.0f;
	c.life = 0.35f + 0.45f * (h & 255) / 255.0f;
	c.tone = 0.75f + 0.5f * (h >> 8 & 255) / 255.0f;
	s_thrown.push_back(c);
}

void UARuts_drawThrown( const float view[16], const float projection[16], const float light[3], float seconds )
{
	const float passed = s_thrownAt < 0.0f || seconds < s_thrownAt || seconds > s_thrownAt + 0.25f ? 0.0f : seconds - s_thrownAt;
	s_thrownAt = seconds;
	if ((s_thrown.empty() && s_warm <= 0) || !device() || !makeDrop())
		return;
	s_out.clear();
	size_t kept = 0;
	for (size_t i = 0; i < s_thrown.size(); ++i)
	{
		Clod c = s_thrown[i];
		c.age += passed;
		if (c.age >= c.life)
			continue;
		c.speed[2] -= FALL * passed;
		for (int n = 0; n < 3; ++n)
			c.at[n] += c.speed[n] * passed;
		s_thrown[kept++] = c;

		// longer along its way, as seen by the camera
		const float right[3] = { view[0], view[4], view[8] }, up[3] = { view[1], view[5], view[9] };
		float vx = c.speed[0] * right[0] + c.speed[1] * right[1] + c.speed[2] * right[2], vy = c.speed[0] * up[0] + c.speed[1] * up[1] + c.speed[2] * up[2];
		const float v = sqrtf(vx * vx + vy * vy);
		vx = v > 0.01f ? vx / v : 1.0f;
		vy = v > 0.01f ? vy / v : 0.0f;
		const float along = c.size * (1.0f + std::min(1.6f, v * 0.035f)), over = c.size * 0.75f;
		const float fade = std::min(1.0f, (c.life - c.age) * 6.0f);
		const DWORD colour = D3DCOLOR_COLORVALUE(clamp01(0.20f * c.tone * light[0]), clamp01(0.15f * c.tone * light[1]), clamp01(0.10f * c.tone * light[2]), 0.92f * fade);
		Vertex q[4];
		for (int k = 0; k < 4; ++k)
		{
			const float a = k & 1 ? along : -along, b = k & 2 ? over : -over;
			const float x = vx * a - vy * b, y = vy * a + vx * b;
			q[k].x = c.at[0] + right[0] * x + up[0] * y;
			q[k].y = c.at[1] + right[1] * x + up[1] * y;
			q[k].z = c.at[2] + right[2] * x + up[2] * y;
			q[k].colour = colour;
			q[k].u = k & 1 ? 1.0f : 0.0f;
			q[k].v = k & 2 ? 1.0f : 0.0f;
		}
		s_out.push_back(q[0]); s_out.push_back(q[1]); s_out.push_back(q[2]);
		s_out.push_back(q[2]); s_out.push_back(q[1]); s_out.push_back(q[3]);
	}
	s_thrown.resize(kept);
	if (s_warm > 0 && s_out.empty())
	{
		const Vertex v = { 0.0f, 0.0f, -500.0f, 0x00ffffff, 0.0f, 0.0f };
		s_out.assign(6, v);
	}
	if (s_out.empty())
		return;

	LPDIRECT3DDEVICE8 dev = device();
	D3DMATRIX world, oldView, oldProjection;
	dev->GetTransform(D3DTS_WORLD, &world);
	dev->GetTransform(D3DTS_VIEW, &oldView);
	dev->GetTransform(D3DTS_PROJECTION, &oldProjection);
	const float one[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
	dev->SetTransform(D3DTS_WORLD, (const D3DMATRIX *)one);
	dev->SetTransform(D3DTS_VIEW, (const D3DMATRIX *)view);
	dev->SetTransform(D3DTS_PROJECTION, (const D3DMATRIX *)projection);
	static const DWORD STAGE[][2] = {
		{ D3DTSS_COLOROP, D3DTOP_SELECTARG2 }, { D3DTSS_COLORARG1, D3DTA_TEXTURE }, { D3DTSS_COLORARG2, D3DTA_DIFFUSE },
		{ D3DTSS_ALPHAOP, D3DTOP_MODULATE }, { D3DTSS_ALPHAARG1, D3DTA_TEXTURE }, { D3DTSS_ALPHAARG2, D3DTA_DIFFUSE },
		{ D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP }, { D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP },
		{ D3DTSS_MINFILTER, D3DTEXF_LINEAR }, { D3DTSS_MAGFILTER, D3DTEXF_LINEAR }, { D3DTSS_MIPFILTER, D3DTEXF_NONE },
		{ D3DTSS_TEXCOORDINDEX, 0 }, { D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE },
	};
	dev->SetPixelShader(0);
	dev->SetVertexShader(D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1);
	dev->SetTexture(0, s_drop);
	dev->SetTexture(1, nullptr);
	for (const DWORD *s : STAGE)
		dev->SetTextureStageState(0, (D3DTEXTURESTAGESTATETYPE)s[0], s[1]);
	dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
	dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
	static const DWORD STATES[][2] = {
		{ D3DRS_LIGHTING, FALSE }, { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_FOGENABLE, FALSE }, { D3DRS_SPECULARENABLE, FALSE },
		{ D3DRS_ZENABLE, TRUE }, { D3DRS_ZFUNC, D3DCMP_LESSEQUAL }, { D3DRS_ZWRITEENABLE, FALSE }, { D3DRS_STENCILENABLE, FALSE },
		{ D3DRS_ALPHATESTENABLE, FALSE }, { D3DRS_ALPHABLENDENABLE, TRUE }, { D3DRS_SRCBLEND, D3DBLEND_SRCALPHA }, { D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA },
		{ D3DRS_FILLMODE, D3DFILL_SOLID }, { D3DRS_COLORWRITEENABLE, 0x7 },
	};
	state(STATES, sizeof(STATES) / sizeof(STATES[0]));
	dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, (UINT)(s_out.size() / 3), &s_out[0], sizeof(Vertex));
	dev->SetTexture(0, nullptr);
	dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
	dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
	dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
	dev->SetTransform(D3DTS_WORLD, &world);
	dev->SetTransform(D3DTS_VIEW, &oldView);
	dev->SetTransform(D3DTS_PROJECTION, &oldProjection);
}

void UARuts_clear()
{
	s_steps.clear();
	s_thrown.clear();
	s_last.clear();
	s_prints.clear();
	s_nextPrint = 0;
	std::fill(s_coarse.begin(), s_coarse.end(), (unsigned char)0);
	s_any = false;
	s_fresh = true;
	s_left = 0.0f;
	s_seconds = -1.0f;
}

void UARuts_release()
{
	LPDIRECT3DDEVICE8 dev = device();
	if (s_surface) s_surface->Release();
	if (s_map) s_map->Release();
	if (s_drop) s_drop->Release();
	if (s_clods) s_clods->Release();
	if (s_print) s_print->Release();
	if (dev && s_shader) dev->DeletePixelShader(s_shader);
	s_surface = nullptr;
	s_map = s_drop = s_clods = s_print = nullptr;
	s_shader = 0;
	s_refused = false;
	UARuts_clear();
}
