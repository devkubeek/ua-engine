// UA build: what a battle leaves over the land. A small map of it is kept here: fights thicken it, wind carries the smoke off, time thins it.
#include "W3DDevice/GameClient/UASmoke.h"
#include "WW3D2/dx8wrapper.h"

#include <algorithm>
#include <math.h>
#include <string.h>
#include <vector>

namespace
{
	enum { GRID = 256 };
	const float STEP = 0.1f;					// seconds
	const float WIND_X = 7.0f, WIND_Y = 3.5f;	// units a second, as the clouds go

	struct Kind { float life, rise, wind; };	// seconds until a third is left; seconds until it has come; how much the wind has of it
	const Kind KINDS[UASMOKE_KINDS] = { { 13.0f, 1.6f, 1.0f }, { 6.0f, 1.2f, 1.60f }, { 30.0f, 0.8f, 0.45f }, { 7.0f, 0.4f, 0.0f }, { 200.0f, 0.5f, 0.0f } };

	struct Layer { std::vector<float> now, coming, next; int lo[2], hi[2]; bool empty; };	///< lo..hi: the part of the map that has any
	struct Puff { int kind; float x, y, amount, radius; };
	std::vector<Puff> s_new;
	Layer s_layer[UASMOKE_KINDS];
	IDirect3DTexture8 *s_air = nullptr, *s_marks = nullptr;
	float s_seconds = -1.0f;
	bool s_uploaded = false;

	void put( const Puff &p, float scale, float move )
	{
		Layer &l = s_layer[p.kind];
		const float cx = (p.x * scale + move) * GRID - 0.5f, cy = (p.y * scale + move) * GRID - 0.5f;
		const float r = std::max(1.3f, p.radius * scale * GRID);
		const int x0 = std::max(1, (int)ceilf(cx - r)), x1 = std::min(GRID - 2, (int)floorf(cx + r));
		const int y0 = std::max(1, (int)ceilf(cy - r)), y1 = std::min(GRID - 2, (int)floorf(cy + r));
		if (x0 > x1 || y0 > y1)
			return;
		for (int y = y0; y <= y1; ++y)
			for (int x = x0; x <= x1; ++x)
			{
				const float dx = (x - cx) / r, dy = (y - cy) / r, k = 1.0f - dx * dx - dy * dy;
				const int i = y * GRID + x;
				if (k > 0.0f)
					l.coming[i] = std::max(l.coming[i], std::min(1.0f - l.now[i], l.coming[i] + p.amount * k));
			}
		if (l.empty)
		{
			l.lo[0] = x0; l.lo[1] = y0; l.hi[0] = x1; l.hi[1] = y1;
			l.empty = false;
		}
		else
		{
			l.lo[0] = std::min(l.lo[0], x0); l.lo[1] = std::min(l.lo[1], y0);
			l.hi[0] = std::max(l.hi[0], x1); l.hi[1] = std::max(l.hi[1], y1);
		}
	}

	/// The borders of the map stay clear. The wind reads a little from the side it comes from, which also spreads the smoke.
	void step( Layer &l, const Kind &k, float faster, float scale )
	{
		const float ax = WIND_X * k.wind * STEP * scale * GRID, ay = WIND_Y * k.wind * STEP * scale * GRID;
		const float stays = 1.0f - STEP / k.life * faster, comes = STEP / k.rise;
		const int grow = k.wind > 0.0f ? 1 : 0;
		const int x0 = l.lo[0], y0 = l.lo[1], x1 = std::min(GRID - 2, l.hi[0] + grow), y1 = std::min(GRID - 2, l.hi[1] + grow);
		int lo[2] = { GRID, GRID }, hi[2] = { 0, 0 };
		for (int y = y0; y <= y1; ++y)
			for (int x = x0; x <= x1; ++x)
			{
				const int i = y * GRID + x;
				const float here = l.now[i];
				const float moved = here + (l.now[i - 1] - here) * ax + (l.now[i - GRID] - here) * ay;
				const float add = l.coming[i] * comes;
				l.coming[i] -= add;
				float v = std::min(1.0f, moved * stays + add);
				if (v + l.coming[i] < 0.004f)
					v = l.coming[i] = 0.0f;
				else
				{
					lo[0] = std::min(lo[0], x); lo[1] = std::min(lo[1], y);
					hi[0] = std::max(hi[0], x); hi[1] = std::max(hi[1], y);
				}
				l.next[i] = v;
			}
		for (int y = y0; y <= y1; ++y)
			memcpy(&l.now[y * GRID + x0], &l.next[y * GRID + x0], (x1 - x0 + 1) * sizeof(float));
		l.empty = lo[0] > hi[0];
		if (!l.empty)
		{
			memcpy(l.lo, lo, sizeof(lo));
			memcpy(l.hi, hi, sizeof(hi));
		}
	}

	bool upload()
	{
		D3DLOCKED_RECT a, m;
		if (FAILED(s_air->LockRect(0, &a, nullptr, 0)))
			return false;
		if (FAILED(s_marks->LockRect(0, &m, nullptr, 0)))
		{
			s_air->UnlockRect(0);
			return false;
		}
		const auto byte = [](float v) { return (DWORD)(std::min(1.0f, v) * 255.0f + 0.5f); };
		for (int y = 0; y < GRID; ++y)
		{
			DWORD *air = (DWORD *)((char *)a.pBits + y * a.Pitch), *marks = (DWORD *)((char *)m.pBits + y * m.Pitch);
			const int row = y * GRID;
			for (int x = 0; x < GRID; ++x)
			{
				const float grey = s_layer[UASMOKE_GREY].now[row + x], black = s_layer[UASMOKE_BLACK].now[row + x];
				air[x] = byte(black) << 24 | byte(grey) << 16 | byte(s_layer[UASMOKE_CLEAR].now[row + x]) << 8 | byte(s_layer[UASMOKE_DUST].now[row + x]);
				marks[x] = 0xff000000u | byte(s_layer[UASMOKE_BURNT].now[row + x]) << 16 | byte(grey * 0.6f + black) << 8;
			}
		}
		s_air->UnlockRect(0);
		s_marks->UnlockRect(0);
		return true;
	}
}

void UASmoke_add( int kind, float x, float y, float amount, float radius )
{
	if (s_new.size() < 512 && kind >= 0 && kind < UASMOKE_KINDS)
		s_new.push_back({ kind, x, y, amount, radius });
}

void UASmoke_column( float x, float y, float size, float strength, float time, bool bank )
{
	// it leans with the wind, sways and widens on its way
	const float sway = sinf(time * 0.63f + x) * 9.0f, wide = 25.0f + 11.0f * size;
	UASmoke_add(UASMOKE_BLACK, x + 10.0f, y + 5.0f + sway * 0.5f, 0.22f * strength, wide);
	UASmoke_add(UASMOKE_BLACK, x + 58.0f - sway * 0.5f, y + 29.0f + sway, (bank ? 0.06f : 0.03f) * strength, wide * 1.35f);
	if (bank)
	{
		UASmoke_add(UASMOKE_BLACK, x + 122.0f + sway, y + 61.0f - sway, 0.02f * strength, wide * 1.6f);
	}
}

bool UASmoke_step( float seconds, float scale, float move, float rain, IDirect3DTexture8 **air, IDirect3DTexture8 **marks )
{
	LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
	if (!dev || scale <= 0.0f)
	{
		s_new.clear();
		return false;
	}
	if (s_layer[0].now.empty())
		for (Layer &l : s_layer)
		{
			l.now.assign(GRID * GRID, 0.0f);
			l.coming = l.next = l.now;
			l.empty = true;
		}
	if (!s_air || !s_marks)
	{
		UASmoke_release();
		if (FAILED(dev->CreateTexture(GRID, GRID, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &s_air)) || !s_air
			|| FAILED(dev->CreateTexture(GRID, GRID, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &s_marks)) || !s_marks)
		{
			UASmoke_release();
			return false;
		}
		s_uploaded = false;
	}

	for (const Puff &p : s_new)
		put(p, scale, move);
	s_new.clear();

	// after a pause or a jump of the clock the smoke just goes on
	if (s_seconds < 0.0f || seconds < s_seconds || seconds > s_seconds + 1.0f)
		s_seconds = seconds;
	bool changed = !s_uploaded;
	while (seconds - s_seconds >= STEP)
	{
		s_seconds += STEP;
		for (int k = 0; k < UASMOKE_KINDS; ++k)
			if (!s_layer[k].empty)
			{
				step(s_layer[k], KINDS[k], k == UASMOKE_DUST ? 1.0f + 6.0f * rain : 1.0f, scale);
				changed = true;
			}
	}
	if (changed)
		s_uploaded = upload();
	*air = s_air;
	*marks = s_marks;
	return s_uploaded;
}

void UASmoke_clear()
{
	s_new.clear();
	for (Layer &l : s_layer)
	{
		std::fill(l.now.begin(), l.now.end(), 0.0f);
		std::fill(l.coming.begin(), l.coming.end(), 0.0f);
		std::fill(l.next.begin(), l.next.end(), 0.0f);
		l.empty = true;
	}
	s_uploaded = false;
}

void UASmoke_release()
{
	if (s_air) s_air->Release();
	if (s_marks) s_marks->Release();
	s_air = s_marks = nullptr;
}
