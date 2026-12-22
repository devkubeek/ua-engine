// UA build: rain in the world.
//
// A square of the map around the middle of the picture is filled with drops. A drop belongs to a place of the map, not
// of the screen: when the camera moves, the rain stays where it is. A drop that leaves the square on one side comes back
// on the other, far outside the picture. All of it is only the look, the game does not know about it.

#include "W3DDevice/GameClient/UARain.h"
#include "WW3D2/dx8wrapper.h"

#include <math.h>
#include <string.h>
#include <vector>

namespace
{
	enum { NEAR_DROPS = 11500, FAR_DROPS = 26000, TW = 128, TH = 64 };
	const float NEAR_SQUARE = 1000.0f, FAR_SQUARE = 1500.0f, SKY = 210.0f, SPEED = 330.0f, SPLASH = 0.24f;	// world units, seconds; a soldier is about 10 tall
	const float WIND_X = 0.13f, WIND_Y = 0.05f;									// sideways per unit of the fall

	struct Drop { float speed, fallTime, turn, start, near01, bx, by, x, y, z; int pass, cx, cy; bool seen; };
	struct Vertex { float x, y, z; DWORD colour; float u, v; };
	std::vector<Drop> s_drops;
	std::vector<Vertex> s_out;
	IDirect3DTexture8 *s_texture = nullptr;
	float s_ground = 0.0f;

	unsigned int hash( unsigned int a, unsigned int b )
	{
		unsigned int h = a * 374761393u + b * 668265263u + 0x9e3779b9u;
		h = (h ^ (h >> 13)) * 1274126177u;
		h = (h ^ (h >> 15)) * 2246822519u;
		return h ^ (h >> 16);
	}
	float part( unsigned int h ) { return (h & 0xffff) / 65536.0f; }
	float clamp01( float v ) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

	/// left half: a streak, faint at its upper end; right half: a ring on the ground
	bool makeTexture()
	{
		if (s_texture)
			return true;
		LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
		if (FAILED(dev->CreateTexture(TW, TH, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &s_texture)) || !s_texture)
			return false;
		D3DLOCKED_RECT r;
		if (FAILED(s_texture->LockRect(0, &r, nullptr, 0)))
			return false;
		const int half = TW / 2;
		for (int y = 0; y < TH; ++y)
			for (int x = 0; x < TW; ++x)
			{
				float a;
				if (x < half)
				{
					const float u = (x + 0.5f) / half * 2.0f - 1.0f, v = (y + 0.5f) / TH;
					a = exp(-u * u * 7.0f) * (v * v) * clamp01((1.0f - v) * 14.0f);
				}
				else
				{
					const float u = (x - half + 0.5f) / half * 2.0f - 1.0f, v = (y + 0.5f) / TH * 2.0f - 1.0f, d = sqrtf(u * u + v * v);
					const float ring = (d - 0.74f) / 0.13f;
					a = exp(-ring * ring) + 0.25f * clamp01(1.0f - d * 1.4f);
					a *= clamp01((1.0f - d) * 10.0f);
				}
				unsigned char *p = (unsigned char *)r.pBits + y * r.Pitch + x * 4;
				p[0] = p[1] = p[2] = 255;
				p[3] = (unsigned char)(clamp01(a) * 255.0f + 0.5f);
			}
		s_texture->UnlockRect(0);
		return true;
	}

	void quad( const float *a, const float *b, const float *c, const float *d, DWORD colour, float u0, float u1 )
	{
		const Vertex v[4] = { { a[0], a[1], a[2], colour, u0, 0.0f }, { b[0], b[1], b[2], colour, u1, 0.0f }, { c[0], c[1], c[2], colour, u0, 1.0f }, { d[0], d[1], d[2], colour, u1, 1.0f } };
		s_out.push_back(v[0]); s_out.push_back(v[1]); s_out.push_back(v[2]);
		s_out.push_back(v[2]); s_out.push_back(v[1]); s_out.push_back(v[3]);
	}
}

void UARain_draw( const UARainLook &k, UARainPlace place )
{
	LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
	if (!dev || k.power <= 0.01f || !makeTexture())
		return;
	if (s_drops.empty())
	{
		s_drops.resize(FAR_DROPS);
		for (int i = 0; i < FAR_DROPS; ++i)
		{
			Drop &d = s_drops[i];
			d.near01 = part(hash(i, 17) >> 8);
			d.speed = SPEED * (0.85f + 0.3f * d.near01);
			d.fallTime = SKY / d.speed;
			d.turn = 1.0f / (d.fallTime + SPLASH);
			d.start = part(hash(i, 91));
			d.pass = -1;
		}
		s_out.reserve(60000);
	}

	// where the camera looks: the middle of the square
	const float ahead[3] = { -k.view[2], -k.view[6], -k.view[10] };
	float mid[2] = { k.eye[0], k.eye[1] };
	for (int i = 0; i < 2 && ahead[2] < -0.05f; ++i)
	{
		float way = (k.eye[2] - s_ground) / -ahead[2];
		if (way > 1500.0f) way = 1500.0f;
		mid[0] = k.eye[0] + ahead[0] * way;
		mid[1] = k.eye[1] + ahead[1] * way;
		float z;
		if (place(mid[0], mid[1], &z))
			s_ground = z;
	}
	const float away = sqrtf((k.eye[0] - mid[0]) * (k.eye[0] - mid[0]) + (k.eye[1] - mid[1]) * (k.eye[1] - mid[1]) + (k.eye[2] - s_ground) * (k.eye[2] - s_ground));
	// a near camera sees a small part of the map: fewer drops, equally dense
	static bool s_far = false;
	if (away > (s_far ? 480.0f : 560.0f) != s_far)
	{
		s_far = !s_far;
		for (Drop &d : s_drops)
			d.pass = -1;
	}
	const float square = s_far ? FAR_SQUARE : NEAR_SQUARE, perSquare = 1.0f / square;
	const float wide = 0.17f + away * 0.00072f;		// about the same number of pixels from every camera height

	float m[16];
	for (int i = 0; i < 4; ++i)
		for (int j = 0; j < 4; ++j)
			m[i * 4 + j] = k.view[i * 4] * k.projection[j] + k.view[i * 4 + 1] * k.projection[4 + j] + k.view[i * 4 + 2] * k.projection[8 + j] + k.view[i * 4 + 3] * k.projection[12 + j];

	const float length = sqrtf(1.0f + WIND_X * WIND_X + WIND_Y * WIND_Y);
	const float fall[3] = { WIND_X / length, WIND_Y / length, -1.0f / length };
	const int count = (int)((s_far ? FAR_DROPS : NEAR_DROPS) * k.power);
	s_out.clear();
	for (int i = 0; i < count; ++i)
	{
		Drop &d = s_drops[i];
		const double turns = k.seconds * d.turn + d.start;
		const int pass = (int)turns;
		const float t = (float)(turns - pass) / d.turn, near01 = d.near01, speed = d.speed, fallTime = d.fallTime;

		// the place in the square repeats over the whole map; take the copy that is nearest to the middle
		if (d.pass != pass)
		{
			d.bx = part(hash(i, 1000u + pass * 2u)) * square;
			d.by = part(hash(i, 1001u + pass * 2u)) * square;
		}
		const int cx = (int)((mid[0] - d.bx) * perSquare + 1000.5f) - 1000, cy = (int)((mid[1] - d.by) * perSquare + 1000.5f) - 1000;
		if (d.pass != pass || d.cx != cx || d.cy != cy)
		{
			d.pass = pass; d.cx = cx; d.cy = cy;
			d.x = d.bx + cx * square;
			d.y = d.by + cy * square;
			d.seen = place(d.x, d.y, &d.z);
		}
		if (!d.seen)
			continue;

		const bool falling = t < fallTime;
		const float left = falling ? (fallTime - t) * speed : 0.0f;		// height above the end
		const float p[3] = { d.x - WIND_X * left, d.y - WIND_Y * left, d.z + left };
		const float w = p[0] * m[3] + p[1] * m[7] + p[2] * m[11] + m[15];
		if (w < 12.0f)
			continue;
		const float sx = p[0] * m[0] + p[1] * m[4] + p[2] * m[8] + m[12], sy = p[0] * m[1] + p[1] * m[5] + p[2] * m[9] + m[13];
		if (fabsf(sx) > w * 1.08f || fabsf(sy) > w * 1.12f)
			continue;

		const float shine = falling ? (0.42f + 0.33f * near01) * clamp01(t * 12.0f) : 0.0f;
		if (falling)
		{
			const float e[3] = { p[0] - k.eye[0], p[1] - k.eye[1], p[2] - k.eye[2] };
			float s[3] = { fall[1] * e[2] - fall[2] * e[1], fall[2] * e[0] - fall[0] * e[2], fall[0] * e[1] - fall[1] * e[0] };
			const float l = sqrtf(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
			if (l < 0.001f)
				continue;
			const float half = wide * (0.7f + 0.5f * near01) / l, tail = 15.0f + 12.0f * near01;
			float a[3], b[3], c[3], q[3];
			for (int n = 0; n < 3; ++n)
			{
				const float side = s[n] * half, top = p[n] - fall[n] * tail;
				a[n] = top - side; b[n] = top + side; c[n] = p[n] - side; q[n] = p[n] + side;
			}
			quad(a, b, c, q, D3DCOLOR_COLORVALUE(0.80f * k.light[0], 0.87f * k.light[1], 0.95f * k.light[2], shine), 0.01f, 0.49f);
		}
		else
		{
			const float grow = (t - fallTime) / SPLASH, r = (0.7f + 2.3f * sqrtf(grow)) * (0.8f + 0.5f * near01), z = d.z + 0.8f;
			const float a[3] = { d.x - r, d.y + r, z }, b[3] = { d.x + r, d.y + r, z }, c[3] = { d.x - r, d.y - r, z }, q[3] = { d.x + r, d.y - r, z };
			quad(a, b, c, q, D3DCOLOR_COLORVALUE(0.86f * k.light[0], 0.91f * k.light[1], 0.97f * k.light[2], 0.80f * (1.0f - grow)), 0.51f, 0.99f);
		}
	}
	if (s_out.empty())
		return;

	D3DMATRIX world, view, projection;
	dev->GetTransform(D3DTS_WORLD, &world);
	dev->GetTransform(D3DTS_VIEW, &view);
	dev->GetTransform(D3DTS_PROJECTION, &projection);
	float one[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
	dev->SetTransform(D3DTS_WORLD, (const D3DMATRIX *)one);
	dev->SetTransform(D3DTS_VIEW, (const D3DMATRIX *)k.view);
	dev->SetTransform(D3DTS_PROJECTION, (const D3DMATRIX *)k.projection);
	dev->SetPixelShader(0);
	dev->SetVertexShader(D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1);
	dev->SetTexture(0, s_texture);
	dev->SetTexture(1, nullptr);
	const DWORD stage[][2] = {
		{ D3DTSS_COLOROP, D3DTOP_SELECTARG2 }, { D3DTSS_COLORARG1, D3DTA_TEXTURE }, { D3DTSS_COLORARG2, D3DTA_DIFFUSE },
		{ D3DTSS_ALPHAOP, D3DTOP_MODULATE }, { D3DTSS_ALPHAARG1, D3DTA_TEXTURE }, { D3DTSS_ALPHAARG2, D3DTA_DIFFUSE },
		{ D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP }, { D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP },
		{ D3DTSS_MINFILTER, D3DTEXF_LINEAR }, { D3DTSS_MAGFILTER, D3DTEXF_LINEAR }, { D3DTSS_MIPFILTER, D3DTEXF_NONE },
		{ D3DTSS_TEXCOORDINDEX, 0 }, { D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE },
	};
	for (const DWORD *s : stage)
		dev->SetTextureStageState(0, (D3DTEXTURESTAGESTATETYPE)s[0], s[1]);
	dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
	dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
	const DWORD state[][2] = {
		{ D3DRS_LIGHTING, FALSE }, { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_FOGENABLE, FALSE }, { D3DRS_SPECULARENABLE, FALSE },
		{ D3DRS_ZENABLE, TRUE }, { D3DRS_ZFUNC, D3DCMP_LESSEQUAL }, { D3DRS_ZWRITEENABLE, FALSE }, { D3DRS_STENCILENABLE, FALSE },
		{ D3DRS_ALPHATESTENABLE, FALSE }, { D3DRS_ALPHABLENDENABLE, TRUE }, { D3DRS_SRCBLEND, D3DBLEND_SRCALPHA }, { D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA },
		{ D3DRS_FILLMODE, D3DFILL_SOLID }, { D3DRS_COLORWRITEENABLE, 0x7 },
	};
	for (const DWORD *s : state)
		dev->SetRenderState((D3DRENDERSTATETYPE)s[0], s[1]);
	const size_t most = 30000;
	for (size_t i = 0; i < s_out.size(); i += most)
	{
		const size_t n = s_out.size() - i < most ? s_out.size() - i : most;
		dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, (UINT)(n / 3), &s_out[i], sizeof(Vertex));
	}
	dev->SetTexture(0, nullptr);
	dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
	dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
	dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
	dev->SetTransform(D3DTS_WORLD, &world);
	dev->SetTransform(D3DTS_VIEW, &view);
	dev->SetTransform(D3DTS_PROJECTION, &projection);
}

void UARain_release()
{
	if (s_texture)
		s_texture->Release();
	s_texture = nullptr;
}
