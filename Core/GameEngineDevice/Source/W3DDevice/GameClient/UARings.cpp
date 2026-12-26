// UA build: how far trenches shoot, lines on the ground, see UARings.h.
#include "W3DDevice/GameClient/UARings.h"
#include "WW3D2/dx8wrapper.h"

template <class Shape>
static void draw( const UARingsLook &k, const std::vector<Shape> &rings )
{
	static std::vector<UARingsVertex> s_out;
	if (k.power <= 0.0f || rings.empty())
		return;
	UARings_build(k, rings, s_out);
	UARings_triangles(k, s_out);
}

void UARings_triangles( const UARingsLook &k, const std::vector<UARingsVertex> &out )
{
	LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
	if (!dev || out.empty())
		return;

	D3DMATRIX world, view, projection;
	dev->GetTransform(D3DTS_WORLD, &world);
	dev->GetTransform(D3DTS_VIEW, &view);
	dev->GetTransform(D3DTS_PROJECTION, &projection);
	const float one[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
	dev->SetTransform(D3DTS_WORLD, (const D3DMATRIX *)one);
	dev->SetTransform(D3DTS_VIEW, (const D3DMATRIX *)k.view);
	dev->SetTransform(D3DTS_PROJECTION, (const D3DMATRIX *)k.projection);
	dev->SetPixelShader(0);
	dev->SetVertexShader(D3DFVF_XYZ | D3DFVF_DIFFUSE);
	dev->SetTexture(0, nullptr);
	dev->SetTexture(1, nullptr);
	static const DWORD STAGE[][2] = {
		{ D3DTSS_COLOROP, D3DTOP_SELECTARG1 }, { D3DTSS_COLORARG1, D3DTA_DIFFUSE }, { D3DTSS_ALPHAOP, D3DTOP_SELECTARG1 }, { D3DTSS_ALPHAARG1, D3DTA_DIFFUSE },
		{ D3DTSS_TEXCOORDINDEX, 0 }, { D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE },
	};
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
	for (const DWORD *s : STATES)
		dev->SetRenderState((D3DRENDERSTATETYPE)s[0], s[1]);
	const size_t most = 30000;
	for (size_t i = 0; i < out.size(); i += most)
		dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, (UINT)(std::min(most, out.size() - i) / 3), &out[i], sizeof(UARingsVertex));
	dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
	dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
	dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
	dev->SetTransform(D3DTS_WORLD, &world);
	dev->SetTransform(D3DTS_VIEW, &view);
	dev->SetTransform(D3DTS_PROJECTION, &projection);
}

void UARings_draw( const UARingsLook &look, const std::vector<UARangeRing> &rings )
{
	draw(look, rings);
}

void UARings_draw( const UARingsLook &look, const std::vector<UABorderLine> &lines )
{
	draw(look, lines);
}
