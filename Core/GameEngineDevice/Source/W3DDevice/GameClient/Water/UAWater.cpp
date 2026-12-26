// UA build: the look of the water. The program is written in tools/gfx/water_ps.py (pixel shader 2.x).

#include "W3DDevice/GameClient/UAWater.h"
#include "WW3D2/dx8wrapper.h"
#include "W3DDevice/GameClient/UALightShaders.h"

#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <vector>

namespace
{
	enum { RIPPLES = 512 };
	DWORD s_shader = 0;
	bool s_refused = false;
	IDirect3DTexture8 *s_ripples = nullptr, *s_ground = nullptr;
	unsigned int s_stamp = 0;
	float s_map[4], s_scale = 0.0f;

	float noise( int x, int y, int period, unsigned int seed )
	{
		x = ((x % period) + period) % period;
		y = ((y % period) + period) % period;
		unsigned int h = (unsigned int)x * 374761393u + (unsigned int)y * 668265263u + seed * 2246822519u;
		h = (h ^ (h >> 13)) * 1274126177u;
		h ^= h >> 16;
		return (h & 0xffff) / 65535.0f;
	}

	/// smooth noise that repeats: u, v in 0..1
	float smooth( float u, float v, int period, unsigned int seed )
	{
		const float x = u * period, y = v * period;
		const int i = (int)floorf(x), j = (int)floorf(y);
		float f = x - i, g = y - j;
		f = f * f * (3.0f - 2.0f * f);
		g = g * g * (3.0f - 2.0f * g);
		const float a = noise(i, j, period, seed), b = noise(i + 1, j, period, seed), c = noise(i, j + 1, period, seed), d = noise(i + 1, j + 1, period, seed);
		return a + (b - a) * f + (c - a) * g + (a - b - c + d) * f * g;
	}

	float layers( float u, float v, int period, int count, float gain, unsigned int seed )
	{
		float sum = 0.0f, amp = 1.0f, all = 0.0f;
		for (int k = 0; k < count; ++k, period *= 2, amp *= gain)
		{
			sum += amp * smooth(u, v, period, seed + k);
			all += amp;
		}
		return sum / all;
	}

	/// a texture with all its smaller copies, 4 bytes a pixel (blue, green, red, alpha)
	IDirect3DTexture8 *upload( std::vector<unsigned char> px, int w, int h, bool mips )
	{
		IDirect3DTexture8 *tex = nullptr;
		LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
		if (FAILED(dev->CreateTexture(w, h, mips ? 0 : 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &tex)) || !tex)
			return nullptr;
		const int levels = (int)tex->GetLevelCount();
		for (int l = 0; l < levels; ++l)
		{
			D3DLOCKED_RECT r;
			if (FAILED(tex->LockRect(l, &r, nullptr, 0)))
				break;
			for (int y = 0; y < h; ++y)
				memcpy((unsigned char *)r.pBits + y * r.Pitch, &px[(size_t)y * w * 4], (size_t)w * 4);
			tex->UnlockRect(l);
			const int nw = w > 1 ? w / 2 : 1, nh = h > 1 ? h / 2 : 1;
			std::vector<unsigned char> half((size_t)nw * nh * 4);
			for (int y = 0; y < nh; ++y)
				for (int x = 0; x < nw; ++x)
					for (int k = 0; k < 4; ++k)
					{
						const int x0 = x * 2 % w, x1 = (x * 2 + 1) % w, y0 = y * 2 % h, y1 = (y * 2 + 1) % h;
						half[((size_t)y * nw + x) * 4 + k] = (unsigned char)((px[((size_t)y0 * w + x0) * 4 + k] + px[((size_t)y0 * w + x1) * 4 + k] +
							px[((size_t)y1 * w + x0) * 4 + k] + px[((size_t)y1 * w + x1) * 4 + k] + 2) / 4);
					}
			px.swap(half);
			w = nw;
			h = nh;
		}
		return tex;
	}

	std::vector<unsigned char> s_heights;	///< a copy of the land, one byte a point
	std::vector<unsigned char> s_banks[2];	///< how much of the surroundings is land, 0..255: above the river, above the ponds
	int s_size[2];
	float s_cell;							///< the side of a cell in steps of the height
	float s_shadeSun[3] = { 0.0f, 0.0f, 1.0f };

	/// A soft picture of the banks: half on the line of the bank, nothing 60 units out in the water
	void findBanks()
	{
		// steps of the height at which the water of the Rubizh map stands: the river at 2.5, the ponds at 20.6 units
		const int LEVELS[2] = { 4, 33 }, REACH = 3;
		const int w = s_size[0], h = s_size[1];
		std::vector<float> from((size_t)w * h), to((size_t)w * h);
		for (int k = 0; k < 2; ++k)
		{
			for (size_t i = 0; i < s_heights.size(); ++i)
				from[i] = s_heights[i] > LEVELS[k] ? 255.0f : 0.0f;
			for (int turn = 0; turn < 4; ++turn)	// along x, along y, and both again
			{
				const bool byX = (turn & 1) == 0;
				const int lines = byX ? h : w, along = byX ? w : h, step = byX ? 1 : w, line = byX ? w : 1;
				for (int j = 0; j < lines; ++j)
				{
					const float *in = &from[(size_t)j * line];
					float *out = &to[(size_t)j * line];
					float sum = 0.0f;
					for (int i = -REACH; i <= REACH; ++i)
						sum += in[(size_t)std::min(std::max(i, 0), along - 1) * step];
					for (int i = 0; i < along; ++i)
					{
						out[(size_t)i * step] = sum / (2 * REACH + 1);
						sum += in[(size_t)std::min(i + REACH + 1, along - 1) * step] - in[(size_t)std::max(i - REACH, 0) * step];
					}
				}
				from.swap(to);
			}
			s_banks[k].resize(from.size());
			for (size_t i = 0; i < from.size(); ++i)
				s_banks[k][i] = (unsigned char)std::min(255.0f, std::max(0.0f, from[i] + 0.5f));
		}
	}

	/// red: height of the land; green: up to this height the hills hide the sun, both in the same steps; blue and alpha: the banks of the river and of the ponds
	void uploadGround()
	{
		const int w = s_size[0], h = s_size[1];
		std::vector<float> shade(s_heights.begin(), s_heights.end());
		const float sx = s_shadeSun[0], sy = s_shadeSun[1], flat = std::max(fabsf(sx), fabsf(sy));
		if (flat > 0.05f && s_shadeSun[2] > 0.05f)
		{
			// line after line away from the sun: what hides it one step nearer hides it here too, only lower
			const bool byX = fabsf(sx) >= fabsf(sy);
			const int lines = byX ? w : h, along = byX ? h : w, step = (byX ? sx : sy) > 0.0f ? 1 : -1;
			const float side = (byX ? sy : sx) / flat, drop = s_shadeSun[2] / flat * s_cell;
			for (int k = 1; k < lines; ++k)
			{
				const int line = step > 0 ? lines - 1 - k : k, before = line + step;
				for (int i = 0; i < along; ++i)
				{
					const float at = std::min(std::max(i + side, 0.0f), along - 1.001f);
					const int i0 = (int)at;
					const float f = at - i0;
					const size_t a = byX ? (size_t)i0 * w + before : (size_t)before * w + i0, b = byX ? a + w : a + 1;
					float &here = shade[byX ? (size_t)i * w + line : (size_t)line * w + i];
					here = std::max(here, shade[a] + (shade[b] - shade[a]) * f - drop);
				}
			}
		}
		std::vector<unsigned char> px((size_t)w * h * 4);
		for (size_t i = 0; i < s_heights.size(); ++i)
		{
			px[i * 4 + 2] = s_heights[i];
			px[i * 4] = s_banks[0][i];
			px[i * 4 + 1] = (unsigned char)(shade[i] + 0.5f);
			px[i * 4 + 3] = s_banks[1][i];
		}
		s_ground = upload(px, w, h, false);
	}

	unsigned char byte( float v ) { return (unsigned char)(v < 0.0f ? 0 : v > 1.0f ? 255 : (int)(v * 255.0f + 0.5f)); }

	void makeRipples()
	{
		const int n = RIPPLES;
		std::vector<float> h((size_t)n * n);
		for (int y = 0; y < n; ++y)
			for (int x = 0; x < n; ++x)
			{
				// sharp crests: noise folded around its middle, bent by a slower noise
				const float u = (x + 0.5f) / n, v = (y + 0.5f) / n;
				const float bu = u + (layers(u, v, 4, 3, 0.5f, 11) - 0.5f) * 0.10f, bv = v + (layers(u, v, 4, 3, 0.5f, 57) - 0.5f) * 0.10f;
				float s = 0.0f, amp = 1.0f;
				int p = 11;
				for (int k = 0; k < 4; ++k, p *= 2, amp *= 0.40f)
				{
					const float q = 1.0f - fabsf(smooth(bu, bv, p, 100 + k) * 2.0f - 1.0f);
					s += amp * q * q;
				}
				h[(size_t)y * n + x] = s;
			}
		std::vector<unsigned char> px((size_t)n * n * 4);
		for (int y = 0; y < n; ++y)
			for (int x = 0; x < n; ++x)
			{
				const float dx = h[(size_t)y * n + (x + 1) % n] - h[(size_t)y * n + (x + n - 1) % n], dy = h[(size_t)((y + 1) % n) * n + x] - h[(size_t)((y + n - 1) % n) * n + x];
				const float u = (x + 0.5f) / n, v = (y + 0.5f) / n;
				unsigned char *o = &px[((size_t)y * n + x) * 4];
				o[2] = byte(0.5f - dx * 2.6f);
				o[1] = byte(0.5f - dy * 2.6f);
				const float f = 1.0f - fabsf(layers(u, v, 12, 4, 0.6f, 300) * 2.0f - 1.0f);
				o[0] = byte((f - 0.55f) * 2.2f);
				o[3] = byte((layers(u, v, 5, 5, 0.55f, 700) - 0.30f) * 2.4f);
			}
		s_ripples = upload(px, n, n, true);
	}
}

void UAWater_ground( const unsigned char *data, int w, int h, int border, float cell, float heightScale, unsigned int stamp )
{
	if (!data || w < 2 || h < 2 || (s_ground && stamp == s_stamp))
		return;
	if (s_ground)
		s_ground->Release();
	s_heights.assign(data, data + (size_t)w * h);
	s_size[0] = w;
	s_size[1] = h;
	s_cell = cell / heightScale;
	findBanks();
	uploadGround();
	s_stamp = stamp;
	s_map[0] = 1.0f / (cell * w);
	s_map[1] = 1.0f / (cell * h);
	s_map[2] = (border + 0.5f) / w;
	s_map[3] = (border + 0.5f) / h;
	s_scale = heightScale * 255.0f;
}

void UAWater_saveGround( const char *path )
{
	FILE *f = s_heights.empty() ? nullptr : fopen(path, "wb");
	if (!f)
		return;
	const int head[3] = { s_size[0], s_size[1], (int)(s_map[2] * s_size[0]) };
	fwrite(head, sizeof(head), 1, f);
	fwrite(s_heights.data(), 1, s_heights.size(), f);
	fclose(f);
}

void UAWater_sun( const float sun[3] )
{
	if (!s_ground || (fabsf(sun[0] - s_shadeSun[0]) < 0.01f && fabsf(sun[1] - s_shadeSun[1]) < 0.01f && fabsf(sun[2] - s_shadeSun[2]) < 0.01f))
		return;
	memcpy(s_shadeSun, sun, sizeof(s_shadeSun));
	IDirect3DTexture8 *old = s_ground;
	uploadGround();
	old->Release();
}

IDirect3DTexture8 *UAWater_heights( float *scale, float *move )
{
	if (!s_ground || s_map[0] != s_map[1] || s_map[2] != s_map[3])
		return nullptr;
	*scale = s_map[0];
	*move = s_map[2];
	return s_ground;
}

bool UAWater_ready()
{
	LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
	if (!dev || s_refused || !s_ground)
		return false;
	if (!s_shader && FAILED(dev->CreatePixelShader(UALightShaders::Water, &s_shader)))
	{
		s_shader = 0;
		s_refused = true;
		return false;
	}
	if (!s_ripples)
		makeRipples();
	return s_ripples != nullptr;
}

bool UAWater_begin( const UAWaterLook &look )
{
	if (!UAWater_ready())
		return false;
	LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
	dev->SetTexture(0, s_ripples);
	dev->SetTexture(1, s_ground);
	for (int i = 0; i < 2; ++i)
	{
		const DWORD edge = i == 0 ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP;
		dev->SetTextureStageState(i, D3DTSS_ADDRESSU, edge);
		dev->SetTextureStageState(i, D3DTSS_ADDRESSV, edge);
		dev->SetTextureStageState(i, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		dev->SetTextureStageState(i, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		dev->SetTextureStageState(i, D3DTSS_MIPFILTER, i == 0 ? D3DTEXF_LINEAR : D3DTEXF_NONE);
		dev->SetTextureStageState(i, D3DTSS_TEXCOORDINDEX, i);
		dev->SetTextureStageState(i, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	}
	UASkyLook sky;
	UASky_of(look.mood, &sky);
	// the light of the evening is laid over the water too and would turn it to mud: the sky in it stays cool, only the sparks are golden
	const float late = std::max(look.mood.gold, look.mood.dusk) * (1.0f - look.mood.night), cool[3] = { 0.85f, 1.02f, 1.34f };
	for (int i = 0; i < 3; ++i)
	{
		const float k = 1.0f + (cool[i] - 1.0f) * late;
		sky.low[i] *= k;
		sky.high[i] *= k;
	}
	// the water itself has the light of the day
	float l[3];
	for (int i = 0; i < 3; ++i)
		l[i] = std::min(1.1f, (sky.low[i] + sky.high[i]) * 1.25f);
	const float c[8][4] = {
		{ look.eye[0], look.eye[1], look.eye[2], look.seconds },
		{ s_map[0], s_map[1], s_map[2], s_map[3] },
		{ look.glitter[0], look.glitter[1], look.glitter[2], sky.ripples },
		{ sky.glitter[0], sky.glitter[1], sky.glitter[2], look.puffs },
		{ sky.low[0], sky.low[1], sky.low[2], look.corners },
		{ sky.high[0], sky.high[1], sky.high[2], look.mood.rain },
		{ 0.200f * l[0], 0.215f * l[1], 0.155f * l[2], 1.0f / (sky.glitterLong * sky.glitterLong) },
		{ 0.044f * l[0], 0.084f * l[1], 0.106f * l[2], 1.0f / (sky.glitterWide * sky.glitterWide) },
	};
	dev->SetPixelShaderConstant(0, c, 8);
	dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
	dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
	dev->SetPixelShader(s_shader);
	return true;
}

void UAWater_end()
{
	LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
	dev->SetPixelShader(0);
	dev->SetTexture(0, nullptr);
	dev->SetTexture(1, nullptr);
}

void UAWater_release()
{
	LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
	if (dev && s_shader)
		dev->DeletePixelShader(s_shader);
	s_shader = 0;
	s_refused = false;
	if (s_ripples) s_ripples->Release();
	if (s_ground) s_ground->Release();
	s_ripples = s_ground = nullptr;
}
