// UA build: sparks over the fires and ash that floats through the battle.
//
// Every spark belongs to its fire: where it is follows from the time alone, so nothing has to be kept.

#include "W3DDevice/GameClient/UAEmbers.h"
#include "WW3D2/dx8wrapper.h"

#include <algorithm>
#include <math.h>
#include <vector>

namespace
{
	enum { SPARKS = 16, ASH = 12, SIZE = 16 };
	struct Vertex { float x, y, z; DWORD colour; float u, v; };
	std::vector<Vertex> s_out;
	IDirect3DTexture8 *s_texture = nullptr;

	unsigned int hash( unsigned int a, unsigned int b )
	{
		unsigned int h = a * 374761393u + b * 668265263u + 0x9e3779b9u;
		h = (h ^ (h >> 13)) * 1274126177u;
		return h ^ (h >> 16);
	}
	float part( unsigned int h ) { return (h & 0xffff) / 65536.0f; }

	/// a soft round spot
	bool makeTexture()
	{
		if (s_texture)
			return true;
		LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
		if (FAILED(dev->CreateTexture(SIZE, SIZE, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &s_texture)) || !s_texture)
		{
			s_texture = nullptr;
			return false;
		}
		D3DLOCKED_RECT r;
		if (FAILED(s_texture->LockRect(0, &r, nullptr, 0)))
			return false;
		for (int y = 0; y < SIZE; ++y)
			for (int x = 0; x < SIZE; ++x)
			{
				const float u = (x + 0.5f) / SIZE * 2.0f - 1.0f, v = (y + 0.5f) / SIZE * 2.0f - 1.0f;
				const float a = std::max(0.0f, 1.0f - u * u - v * v);
				((DWORD *)((char *)r.pBits + y * r.Pitch))[x] = (DWORD)(a * a * 255.0f + 0.5f) << 24 | 0xffffffu;
			}
		s_texture->UnlockRect(0);
		return true;
	}

	void spot( const float at[3], const float right[3], const float up[3], float size, DWORD colour )
	{
		Vertex v[4];
		for (int i = 0; i < 4; ++i)
		{
			const float a = (i & 1) ? size : -size, b = (i & 2) ? -size : size;
			v[i] = { at[0] + right[0] * a + up[0] * b, at[1] + right[1] * a + up[1] * b, at[2] + right[2] * a + up[2] * b, colour, (i & 1) ? 1.0f : 0.0f, (i & 2) ? 1.0f : 0.0f };
		}
		const int order[6] = { 0, 1, 2, 2, 1, 3 };
		for (int i : order)
			s_out.push_back(v[i]);
	}
}

void UAEmbers_draw( const UAEmbersLook &k, const UAFire *fires, int count )
{
	LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
	if (!dev || count <= 0 || !makeTexture())
		return;
	const float right[3] = { k.view[0], k.view[4], k.view[8] }, up[3] = { k.view[1], k.view[5], k.view[9] };
	s_out.clear();
	for (int f = 0; f < count; ++f)
	{
		const UAFire &fire = fires[f];
		const unsigned int seed = (unsigned int)(int)(fire.x * 3.0f) * 31u + (unsigned int)(int)(fire.y * 3.0f);
		const float away = sqrtf((fire.x - k.eye[0]) * (fire.x - k.eye[0]) + (fire.y - k.eye[1]) * (fire.y - k.eye[1]) + (fire.z - k.eye[2]) * (fire.z - k.eye[2]));
		const float pixel = away * 0.00062f;		// about a pixel, half of it to each side
		for (int i = 0; i < SPARKS + ASH; ++i)
		{
			const bool ash = i >= SPARKS;
			if (ash ? k.rain > 0.3f : i > SPARKS * (1.0f - 0.7f * k.rain))
				continue;
			const float life = ash ? 7.0f + 5.0f * part(hash(seed, i)) : 1.3f + 1.7f * part(hash(seed, i));
			const float turns = k.seconds / life + part(hash(seed, i + 100));
			const unsigned int h = hash(seed + i * 7919u, (unsigned int)(int)turns);
			const float t = turns - floorf(turns), way = 6.2832f * part(h), out = sqrtf(part(h >> 9)) * (ash ? 60.0f : 9.0f) * fire.size, s = part(h >> 5);
			const float sway = sinf(turns * 9.0f + i) * (ash ? 5.0f : 2.5f) * t;
			const float at[3] = { fire.x + cosf(way) * out + 7.0f * t * life * (ash ? 1.0f : 0.8f) + sway, fire.y + sinf(way) * out + 3.5f * t * life + sway * 0.6f,
			                      fire.z + (ash ? 14.0f + 34.0f * s + sinf(turns * 6.0f) * 6.0f : 6.0f + (26.0f + 34.0f * s) * t * (1.6f - 0.6f * t) * fire.size) };
			const float shown = std::min(1.0f, t * 8.0f) * (1.0f - t) * (ash ? 1.0f : 1.25f);
			const float glimmer = 0.72f + 0.28f * sinf(turns * 47.0f + i * 1.7f);
			if (ash)
				spot(at, right, up, pixel * (0.9f + 0.8f * s), D3DCOLOR_COLORVALUE(0.92f * k.bright, 0.90f * k.bright, 0.86f * k.bright, std::min(1.0f, shown * 0.75f)));
			else
				spot(at, right, up, pixel * (0.9f + 0.7f * s) + 0.10f, D3DCOLOR_COLORVALUE(1.0f, 0.62f + 0.26f * (1.0f - t), 0.16f + 0.36f * (1.0f - t), std::min(1.0f, shown * glimmer)));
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
		dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, (UINT)(std::min(most, s_out.size() - i) / 3), &s_out[i], sizeof(Vertex));
	dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
	dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
	dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
	dev->SetTexture(0, nullptr);
	dev->SetTransform(D3DTS_WORLD, &world);
	dev->SetTransform(D3DTS_VIEW, &view);
	dev->SetTransform(D3DTS_PROJECTION, &projection);
}

void UAEmbers_release()
{
	if (s_texture) s_texture->Release();
	s_texture = nullptr;
}
