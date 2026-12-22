// UA build: the look of the water. The program is written in tools/gfx/water_ps.py (pixel shader 2.x).

#include "W3DDevice/GameClient/UAWater.h"
#include "WW3D2/dx8wrapper.h"
#include "W3DDevice/GameClient/UAShaders.h"

#include <math.h>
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
				int p = 7;
				for (int k = 0; k < 4; ++k, p *= 2, amp *= 0.46f)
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
				o[2] = byte(0.5f - dx * 4.5f);
				o[1] = byte(0.5f - dy * 4.5f);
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
	std::vector<unsigned char> px((size_t)w * h * 4);
	for (int i = 0; i < w * h; ++i)
	{
		px[(size_t)i * 4] = px[(size_t)i * 4 + 1] = px[(size_t)i * 4 + 2] = data[i];
		px[(size_t)i * 4 + 3] = 255;
	}
	s_ground = upload(px, w, h, false);
	s_stamp = stamp;
	s_map[0] = 1.0f / (cell * w);
	s_map[1] = 1.0f / (cell * h);
	s_map[2] = (border + 0.5f) / w;
	s_map[3] = (border + 0.5f) / h;
	s_scale = heightScale * 255.0f;
}

bool UAWater_ready()
{
	LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
	if (!dev || s_refused || !s_ground)
		return false;
	if (!s_shader && FAILED(dev->CreatePixelShader(UAShaders::Water, &s_shader)))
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
	const float d = look.night, r = look.rain;
	const float *l = look.light;
	const float dry = 1.0f - 0.55f * r;
	const float c[8][4] = {
		{ look.eye[0], look.eye[1], look.eye[2], look.seconds },
		{ s_map[0], s_map[1], s_map[2], s_map[3] },
		{ look.sun[0], look.sun[1], look.sun[2], 0.26f + 0.16f * r },
		{ (1.00f - 0.45f * d) * dry, (0.93f - 0.30f * d) * dry, (0.78f - 0.02f * d) * dry, s_scale },
		{ 0.62f * l[0], 0.72f * l[1], 0.80f * l[2], 0.0f },
		{ 0.24f * l[0], 0.40f * l[1], 0.60f * l[2], r },
		{ 0.30f * l[0], 0.45f * l[1], 0.38f * l[2], 0.0f },
		{ 0.095f * l[0], 0.205f * l[1], 0.205f * l[2], 0.0f },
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
