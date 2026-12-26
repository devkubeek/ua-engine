// UA build: ragged edges between two kinds of ground. Programs: tools/gfx/shaders.py, ground().
#include "W3DDevice/GameClient/UAGround.h"
#include "WW3D2/dx8wrapper.h"
#include "W3DDevice/GameClient/UALightShaders.h"

#include <stdio.h>

namespace
{
	DWORD s_shader[2] = { 0, 0 };
	bool s_refused = false;

	bool ready( LPDIRECT3DDEVICE8 dev )
	{
		if (!dev || s_refused)
			return false;
		const DWORD *code[2] = { UALightShaders::Ground, UALightShaders::GroundOver };
		for (int i = 0; i < 2; ++i)
			if (!s_shader[i] && FAILED(dev->CreatePixelShader(code[i], &s_shader[i])))
			{
				s_shader[i] = 0;
				s_refused = true;
				fprintf(stderr, "[GROUND] program %d was refused\n", i);
				return false;
			}
		return true;
	}

	/// The coordinates of a stage are x and y of the world: position seen from the camera -> back into the world, scaled
	void worldCoordinates( LPDIRECT3DDEVICE8 dev, int stage, float scale, float moveX, float moveY )
	{
		D3DMATRIX view, to = {};
		dev->GetTransform(D3DTS_VIEW, &view);
		const float move[2] = { moveX, moveY };
		for (int out = 0; out < 2; ++out)
		{
			to.m[3][out] = move[out];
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
}

bool UAGround_begin( const UAGroundLook &look, bool over )
{
	LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
	if (!look.land || !look.noise || !ready(dev))
		return false;

	IDirect3DTexture8 *textures[5] = { look.land, over ? nullptr : look.land, look.clouds ? look.clouds : look.noise, look.lightMap ? look.lightMap : look.noise, look.noise };
	for (int i = 0; i < 5; ++i)
	{
		const bool land = i < 2;
		dev->SetTexture(i, textures[i]);
		const DWORD edge = land ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP;
		const DWORD filter = land && !look.smooth ? D3DTEXF_POINT : D3DTEXF_LINEAR;
		dev->SetTextureStageState(i, D3DTSS_ADDRESSU, edge);
		dev->SetTextureStageState(i, D3DTSS_ADDRESSV, edge);
		// the ground is seen at a slant: with a plain filter it blurs away from the camera
		dev->SetTextureStageState(i, D3DTSS_MINFILTER, land && look.smooth ? D3DTEXF_ANISOTROPIC : filter);
		if (land)
			dev->SetTextureStageState(i, D3DTSS_MAXANISOTROPY, 8);
		dev->SetTextureStageState(i, D3DTSS_MAGFILTER, filter);
		dev->SetTextureStageState(i, D3DTSS_MIPFILTER, land && !look.smoothFar ? D3DTEXF_POINT : D3DTEXF_LINEAR);
	}
	for (int i = 0; i < 2; ++i)
	{
		dev->SetTextureStageState(i, D3DTSS_TEXCOORDINDEX, i);
		dev->SetTextureStageState(i, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	}
	// both pictures cover 31.5 cells of 10, as in TerrainShader2Stage::updateNoise1
	worldCoordinates(dev, 2, 1.0f / 315.0f, look.cloudX, look.cloudY);
	worldCoordinates(dev, 3, 1.0f / 315.0f, 0.0f, 0.0f);

	const float on[4] = { look.clouds ? 1.0f : 0.0f, look.lightMap ? 1.0f : 0.0f, 0.0f, 0.0f };
	dev->SetPixelShaderConstant(0, on, 1);
	dev->SetRenderState(D3DRS_ALPHABLENDENABLE, over);
	dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
	dev->SetPixelShader(s_shader[over ? 1 : 0]);
	return true;
}

void UAGround_end()
{
	LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
	dev->SetPixelShader(0);
	dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
	for (int i = 0; i < 5; ++i)
		dev->SetTexture(i, nullptr);
	for (int i = 0; i < 4; ++i)
	{
		dev->SetTextureStageState(i, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
		dev->SetTextureStageState(i, D3DTSS_TEXCOORDINDEX, i);
	}
}

void UAGround_release()
{
	LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
	for (DWORD &shader : s_shader)
	{
		if (dev && shader)
			dev->DeletePixelShader(shader);
		shader = 0;
	}
	s_refused = false;
}
