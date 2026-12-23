/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// FILE: W3DPostProcess.cpp ///////////////////////////////////////////////////
// GeneralsX @feature fbraz3 08/10/2026 Post-processing pipeline implementation for GeneralsX.
///////////////////////////////////////////////////////////////////////////////

#include "W3DDevice/GameClient/W3DPostProcess.h"
#include "W3DDevice/GameClient/UAShaders.h"
#include "Common/GlobalData.h"
#include "GameClient/Display.h"
#include "GameClient/UAWeather.h"
#include "GameClient/Water.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/ww3d.h"

#include <algorithm>
#include <math.h>
#include <stdio.h>

W3DPostProcess *TheW3DPostProcess = nullptr;

struct PostQuadVertex1 {
	float x, y, z, rhw;
	float u0, v0;
};

// UA build: the shader pack. The programs are written in tools/gfx/shaders.py and need pixel shader 2.x, which both
// Direct3D 9 layers under the game have (DXVK on a Mac, d3d8to9 on Windows).
namespace
{
	const D3DFORMAT FORMAT_INTZ = (D3DFORMAT)MAKEFOURCC('I', 'N', 'T', 'Z');	///< depth buffer that can be read as a texture
	struct ShaderSource { const char *name; const DWORD *code; };
	const ShaderSource SOURCES[W3DPostProcess::PS_COUNT] = {
		{ "AO", UAShaders::AO }, { "AOBlur", UAShaders::AOBlur }, { "Down", UAShaders::Down }, { "Bright", UAShaders::Bright },
		{ "Blur", UAShaders::Blur }, { "Final", UAShaders::Final }, { "Edges", UAShaders::Edges },
		{ "Light", UAShaders::Light },
	};
}

W3DPostProcess::W3DPostProcess()
	: m_initialized(false)
	, m_isSceneActive(false)
	, m_haveCamera(false)
	, m_sceneWidth(0)
	, m_sceneHeight(0)
	, m_sceneDepthTexture(nullptr)
	, m_sceneDepthSurface(nullptr)
	, m_savedRenderTarget(nullptr)
	, m_savedDepthBuffer(nullptr)
	, m_lampCount(0)
{
	memset(m_ps, 0, sizeof(m_ps));
	memset(m_target, 0, sizeof(m_target));
}

W3DPostProcess::~W3DPostProcess()
{
	DX8Wrapper::RemoveCleanupHook(this);
	releaseResources();
	releaseShaders();
}

void W3DPostProcess::releaseShaders()
{
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	for (int i = 0; i < PS_COUNT; ++i)
	{
		if (pDev && m_ps[i]) pDev->DeletePixelShader(m_ps[i]);
		m_ps[i] = 0;
	}
}

void W3DPostProcess::init()
{
	if (m_initialized)
		return;

	if (TheGlobalData && TheGlobalData->m_headless)
		return;

	DX8Wrapper::AddCleanupHook(this);
	initShaders();
	m_initialized = true;
	fprintf(stderr, "[POST_PROCESS] UA shader pack is ready\n");
}

void W3DPostProcess::reset()
{
	releaseResources();
}

void W3DPostProcess::update()
{
	// No per-frame logic required outside draw
}

bool W3DPostProcess::initShaders()
{
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	if (!pDev)
		return false;

	for (int i = 0; i < PS_COUNT; ++i)
	{
		m_ps[i] = 0;
		const HRESULT hr = pDev->CreatePixelShader(SOURCES[i].code, &m_ps[i]);
		if (FAILED(hr))
		{
			m_ps[i] = 0;
			fprintf(stderr, "[POST_PROCESS] Shader %s was refused (hr=0x%08x)\n", SOURCES[i].name, (unsigned)hr);
		}
	}
	return true;
}

void W3DPostProcess::releaseResources()
{
	if (m_sceneDepthSurface) { m_sceneDepthSurface->Release(); m_sceneDepthSurface = nullptr; }
	if (m_sceneDepthTexture) { m_sceneDepthTexture->Release(); m_sceneDepthTexture = nullptr; }
	for (int i = 0; i < RT_COUNT; ++i)
	{
		if (m_target[i].surface) { m_target[i].surface->Release(); m_target[i].surface = nullptr; }
		if (m_target[i].texture) { m_target[i].texture->Release(); m_target[i].texture = nullptr; }
	}

	if (m_savedRenderTarget) { m_savedRenderTarget->Release(); m_savedRenderTarget = nullptr; }
	if (m_savedDepthBuffer) { m_savedDepthBuffer->Release(); m_savedDepthBuffer = nullptr; }

	m_isSceneActive = false;
}

bool W3DPostProcess::reacquireResources()
{
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	if (!pDev)
		return false;

	releaseResources();

	int width = TheDisplay ? TheDisplay->getWidth() : 0;
	int height = TheDisplay ? TheDisplay->getHeight() : 0;
	if (width <= 0 || height <= 0)
	{
		int bits = 32;
		bool windowed = true;
		WW3D::Get_Render_Target_Resolution(width, height, bits, windowed);
	}
	if (width <= 0 || height <= 0)
	{
		width = 800;
		height = 600;
	}

	m_sceneWidth = width;
	m_sceneHeight = height;

	// how many times smaller than the screen each picture is
	static const int SHRINK[RT_COUNT] = { 1, 1, 2, 2, 4, 4, 4, 16, 16, 2 };
	for (int i = 0; i < RT_COUNT; ++i)
	{
		Target &t = m_target[i];
		t.width = std::max(1, width / SHRINK[i]);
		t.height = std::max(1, height / SHRINK[i]);
		const HRESULT hr = pDev->CreateTexture(t.width, t.height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &t.texture);
		if (FAILED(hr))
		{
			fprintf(stderr, "[POST_PROCESS] Failed to create target %d (%dx%d, hr=0x%08x)\n", i, t.width, t.height, (unsigned)hr);
			releaseResources();
			return false;
		}
		t.texture->GetSurfaceLevel(0, &t.surface);
	}

	// The depth buffer of the world as a texture: the shadows in the corners are found from it. Without it the rest still works.
	if (SUCCEEDED(pDev->CreateTexture(width, height, 1, D3DUSAGE_DEPTHSTENCIL, FORMAT_INTZ, D3DPOOL_DEFAULT, &m_sceneDepthTexture)) && m_sceneDepthTexture)
		m_sceneDepthTexture->GetSurfaceLevel(0, &m_sceneDepthSurface);
	else
	{
		m_sceneDepthTexture = nullptr;
		HRESULT hr = pDev->CreateDepthStencilSurface(width, height, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, &m_sceneDepthSurface);
		if (FAILED(hr))
			hr = pDev->CreateDepthStencilSurface(width, height, D3DFMT_D16, D3DMULTISAMPLE_NONE, &m_sceneDepthSurface);
		if (FAILED(hr))
			m_sceneDepthSurface = nullptr;
	}
	fprintf(stderr, "[POST_PROCESS] %dx%d, depth texture: %s\n", width, height, m_sceneDepthTexture ? "yes" : "no");
	return m_sceneDepthSurface != nullptr;
}

bool W3DPostProcess::beginScene()
{
	if (!TheGlobalData || !TheGlobalData->isEnablePostProcessing())
		return false;

	if (!m_ps[PS_FINAL] || !m_ps[PS_EDGES] || !m_ps[PS_DOWN])
		return false;

	if (!TheDisplay || !TheDisplay->getFirstView())
		return false;

	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	if (!pDev || pDev->TestCooperativeLevel() != D3D_OK)
		return false;

	int curWidth = TheDisplay ? TheDisplay->getWidth() : 0;
	int curHeight = TheDisplay ? TheDisplay->getHeight() : 0;
	if (curWidth <= 0 || curHeight <= 0)
	{
		int bits = 32;
		bool windowed = true;
		WW3D::Get_Render_Target_Resolution(curWidth, curHeight, bits, windowed);
	}
	if (curWidth <= 0 || curHeight <= 0)
	{
		curWidth = m_sceneWidth > 0 ? m_sceneWidth : 800;
		curHeight = m_sceneHeight > 0 ? m_sceneHeight : 600;
	}

	if (!m_target[RT_SCENE].surface || m_sceneWidth != curWidth || m_sceneHeight != curHeight)
	{
		if (!reacquireResources())
			return false;
	}

	// Save active render target, depth stencil, and viewport
	if (m_savedRenderTarget) { m_savedRenderTarget->Release(); m_savedRenderTarget = nullptr; }
	if (m_savedDepthBuffer) { m_savedDepthBuffer->Release(); m_savedDepthBuffer = nullptr; }

	pDev->GetRenderTarget(&m_savedRenderTarget);
	pDev->GetDepthStencilSurface(&m_savedDepthBuffer);
	pDev->GetViewport(&m_savedViewport);

	if (!m_savedRenderTarget || !m_savedDepthBuffer)
	{
		if (m_savedRenderTarget) { m_savedRenderTarget->Release(); m_savedRenderTarget = nullptr; }
		if (m_savedDepthBuffer) { m_savedDepthBuffer->Release(); m_savedDepthBuffer = nullptr; }
		return false;
	}

	// always our own depth buffer: it has no multisampling and can be read afterwards
	IDirect3DSurface8 *depthToUse = m_sceneDepthSurface;
	D3DSURFACE_DESC depthDesc;
	depthToUse->GetDesc(&depthDesc);

	// Redirect rendering of the 3D world to our offscreen scene target
	HRESULT hr = pDev->SetRenderTarget(m_target[RT_SCENE].surface, depthToUse);
	if (FAILED(hr))
	{
		fprintf(stderr, "[POST_PROCESS] SetRenderTarget to sceneSurface failed (hr=0x%08x)\n", hr);
		if (m_savedRenderTarget) { m_savedRenderTarget->Release(); m_savedRenderTarget = nullptr; }
		if (m_savedDepthBuffer) { m_savedDepthBuffer->Release(); m_savedDepthBuffer = nullptr; }
		return false;
	}

	D3DVIEWPORT8 vpScene = {0, 0, (DWORD)m_sceneWidth, (DWORD)m_sceneHeight, 0.0f, 1.0f};
	pDev->SetViewport(&vpScene);

	// Clear scene surface to opaque black with alpha matching engine water transparency,
	// and clear depth/stencil buffer so 3D geometry passes depth testing.
	// GeneralsX @bugfix fbraz3 09/10/2026 Water blending uses D3DBLEND_DESTALPHA; alpha must be cleared to minWaterOpacity (0xFF)
	// GeneralsX @bugfix fbraz3 09/10/2026 Clear Z-buffer and stencil to prevent 3D geometry from failing depth test
	float destAlpha = (TheWaterTransparency != nullptr) ? TheWaterTransparency->m_minWaterOpacity : 1.0f;
	if (destAlpha < 0.0f) destAlpha = 0.0f;
	if (destAlpha > 1.0f) destAlpha = 1.0f;
	DWORD alphaVal = (DWORD)(destAlpha * 255.0f);
	D3DCOLOR clearColor = (alphaVal << 24);

	DWORD clearFlags = D3DCLEAR_TARGET;
	if (depthToUse)
	{
		clearFlags |= D3DCLEAR_ZBUFFER;
		if (depthDesc.Format == D3DFMT_D24S8 || depthDesc.Format == FORMAT_INTZ || depthDesc.Format == D3DFMT_D24X4S4 || depthDesc.Format == D3DFMT_D15S1)
		{
			clearFlags |= D3DCLEAR_STENCIL;
		}
	}
	pDev->Clear(0, nullptr, clearFlags, clearColor, 1.0f, 0);

	// GeneralsX @bugfix Mr. Meeseeks 13/10/2026 Restore depth test and write states for the 3D scene pass
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, TRUE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZWRITEENABLE, TRUE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);

	m_isSceneActive = true;
	return true;
}

void W3DPostProcess::setCamera(const float *projection, float left, float top, float right, float bottom)
{
	// Row vectors, as Direct3D has them: depth = (p[10] * z + p[14]) / (p[11] * z), with p[11] = -1 for this right handed view
	const float side = projection[11] < 0.0f ? -1.0f : 1.0f;
	const float w = right - left, h = bottom - top;
	m_haveCamera = projection[14] != 0.0f && projection[0] != 0.0f && projection[5] != 0.0f && w > 0.0f && h > 0.0f;
	if (!m_haveCamera)
		return;
	m_depthA = 1.0f / projection[14];
	m_depthB = -projection[10] * side / projection[14];
	const float tx = 1.0f / projection[0], ty = 1.0f / projection[5];
	m_viewScaleX = 2.0f * tx / w;
	m_viewScaleY = -2.0f * ty / h;
	m_viewMoveX = -tx - left * m_viewScaleX;
	m_viewMoveY = ty - top * m_viewScaleY;
	m_uvPerUnitX = w * 0.5f / tx;
	m_uvPerUnitY = h * 0.5f / ty;
}

bool W3DPostProcess::endSceneAndApply()
{
	if (!m_isSceneActive)
		return false;

	m_isSceneActive = false;

	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	if (!pDev || !m_savedRenderTarget)
		return false;

	Target &scene = m_target[RT_SCENE];
	Target &soft = m_target[RT_SOFT], &tmp = m_target[RT_TMP], &glow = m_target[RT_GLOW], &wide = m_target[RT_WIDE], &wideTmp = m_target[RT_WIDE_TMP];
	const bool glowOn = UALook_on(UALOOK_GLOW) && TheGlobalData->isPostProcessBloom() && m_ps[PS_BRIGHT] && m_ps[PS_BLUR];

	Real night = 0.0f, rain = 0.0f;
	UAWeather_look(&night, &rain);

	pDev->SetRenderState(D3DRS_ZENABLE, FALSE);

	// 1. shadows in the corners, half size
	const bool corners = UALook_on(UALOOK_CORNERS) && m_sceneDepthTexture && m_haveCamera && m_ps[PS_AO] && m_ps[PS_AO_BLUR];
	if (corners)
	{
		const float radius = 24.0f;	// world units: a soldier is about 10 tall
		const float c0[4] = { m_depthA, m_depthB, 0.0f, 0.0f };
		const float c1[4] = { m_viewScaleX, m_viewScaleY, 0.0f, 0.0f };
		const float c2[4] = { 1.0f / m_sceneWidth, 1.0f / m_sceneHeight, 0.0f, 0.0f }, c7[4] = { (float)m_sceneWidth, (float)m_sceneHeight, 0.0f, 0.0f };
		const float c3[4] = { 0.0f, 0.0f, 1.0f / (radius * radius), 3.7f };
		const float c5[4] = { m_viewMoveX, m_viewMoveY, 1.0f, 1.0f };
		const float c6[4] = { radius * m_uvPerUnitX, radius * m_uvPerUnitY, 0.0f, 0.0f };
		constant(0, c0); constant(1, c1); constant(2, c2); constant(3, c3); constant(5, c5); constant(6, c6); constant(7, c7);
		pass(m_target[RT_AO], PS_AO, m_sceneDepthTexture, false);
		const float across[4] = { 1.0f / m_target[RT_AO].width, 0.0f, 0.0f, 0.0f }, down[4] = { 0.0f, 1.0f / m_target[RT_AO].height, 0.0f, 0.0f };
		constant(2, across);
		pass(m_target[RT_AO_TMP], PS_AO_BLUR, m_target[RT_AO].texture, true, m_sceneDepthTexture);
		constant(2, down);
		pass(m_target[RT_AO], PS_AO_BLUR, m_target[RT_AO_TMP].texture, true, m_sceneDepthTexture);
	}
	else
		fill(m_target[RT_AO], 0xffffffff);

	// the lamps of the night, half size
	const bool lamps = m_lampCount > 0 && m_sceneDepthTexture && m_haveCamera && m_ps[PS_LIGHT];
	if (lamps)
		drawLamps();
	else
		fill(m_target[RT_LIGHT], 0xff000000);
	m_lampCount = 0;

	// 2. small soft copy of the picture, and the glow of what is bright: a narrow one and a wide one
	texel(scene.width, scene.height);
	pass(soft, PS_DOWN, scene.texture, true);
	if (glowOn)
	{
		const float bright[4] = { 0.80f - 0.22f * night, 0.0f, 0.0f, 0.0f };
		constant(4, bright);
		pass(glow, PS_BRIGHT, soft.texture, true);
		blur(glow, tmp, 1.0f);
		texel(glow.width, glow.height);
		pass(wide, PS_DOWN, glow.texture, true);
		blur(wide, wideTmp, 1.0f);
		blur(wide, wideTmp, 1.8f);
	}
	else
	{
		fill(glow, 0xff000000);
		fill(wide, 0xff000000);
	}
	blur(soft, tmp, 2.0f);

	// 3. all together, with the colours of the hour
	{
		const float dull = 1.0f - 0.16f * rain;
		const float on = lamps ? 1.0f : 0.0f;
		const float c3[4] = { 13.5f * on, 7.6f * on, 1.7f * on, 0.0f };
		constant(3, c3);
		const float c4[4] = { 0.0f, 0.75f + 0.65f * night, corners ? 0.95f - 0.25f * night : 0.0f, 0.28f };
		const float c5[4] = { 0.93f - 0.05f * night, 0.98f - 0.01f * night, 1.08f + 0.06f * night, (1.06f - 0.06f * night) * dull };	// tint of the shadows, saturation
		const float c6[4] = { 1.05f - 0.04f * night, 1.01f, 0.94f + 0.08f * night, 0.20f - 0.08f * rain };								// tint of the lights, contrast
		const float c7[4] = { 1.06f + 0.10f * night, 0.55f, 0.0f, 0.0f };																// brightness, darker corners of the screen
		constant(4, c4); constant(5, c5); constant(6, c6); constant(7, c7);
		pass(m_target[RT_FINAL], PS_FINAL, scene.texture, true, m_target[RT_AO].texture, soft.texture, glow.texture, wide.texture, m_target[RT_LIGHT].texture);
	}

	// 4. smooth edges, a little sharper inside, to the screen
	{
		texel(m_sceneWidth, m_sceneHeight);
		const float c4[4] = { 0.35f, 0.0f, 0.0f, 0.0f };
		constant(4, c4);
		pDev->SetRenderTarget(m_savedRenderTarget, nullptr);
		D3DVIEWPORT8 vp = { 0, 0, (DWORD)m_sceneWidth, (DWORD)m_sceneHeight, 0.0f, 1.0f };
		pDev->SetViewport(&vp);
		IDirect3DTexture8 *t[1] = { m_target[RT_FINAL].texture };
		quad(PS_EDGES, m_sceneWidth, m_sceneHeight, t, 1, true);
	}

	// Restore original render target, depth buffer, and viewport for 2D UI rendering
	pDev->SetRenderTarget(m_savedRenderTarget, m_savedDepthBuffer);
	pDev->SetViewport(&m_savedViewport);

	if (m_savedRenderTarget) { m_savedRenderTarget->Release(); m_savedRenderTarget = nullptr; }
	if (m_savedDepthBuffer) { m_savedDepthBuffer->Release(); m_savedDepthBuffer = nullptr; }

	DX8Wrapper::Invalidate_Cached_Render_States();
	return true;
}

void W3DPostProcess::constant(int reg, const float *v)
{
	DX8Wrapper::_Get_D3D_Device8()->SetPixelShaderConstant(reg, v, 1);
}

void W3DPostProcess::texel(int width, int height)
{
	const float c[4] = { 1.0f / width, 1.0f / height, 0.0f, 0.0f };
	constant(2, c);
}

void W3DPostProcess::fill(Target &to, DWORD colour)
{
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	pDev->SetRenderTarget(to.surface, nullptr);
	pDev->Clear(0, nullptr, D3DCLEAR_TARGET, colour, 1.0f, 0);
}

void W3DPostProcess::blur(Target &what, Target &tmp, float spread)
{
	const float across[4] = { spread / what.width, 0.0f, 0.0f, 0.0f }, down[4] = { 0.0f, spread / what.height, 0.0f, 0.0f };
	constant(2, across);
	pass(tmp, PS_BLUR, what.texture, true);
	constant(2, down);
	pass(what, PS_BLUR, tmp.texture, true);
}

void W3DPostProcess::pass(Target &to, int shader, IDirect3DTexture8 *t0, bool smooth, IDirect3DTexture8 *t1, IDirect3DTexture8 *t2, IDirect3DTexture8 *t3, IDirect3DTexture8 *t4, IDirect3DTexture8 *t5)
{
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	pDev->SetRenderTarget(to.surface, nullptr);
	D3DVIEWPORT8 vp = { 0, 0, (DWORD)to.width, (DWORD)to.height, 0.0f, 1.0f };
	pDev->SetViewport(&vp);
	IDirect3DTexture8 *t[6] = { t0, t1, t2, t3, t4, t5 };
	quad(shader, to.width, to.height, t, 6, smooth);
}

void W3DPostProcess::setLamps(const Lamp *lamps, int count)
{
	m_lampCount = std::min(count, (int)MAX_LAMPS);
	if (m_lampCount > 0)
		memcpy(m_lamps, lamps, m_lampCount * sizeof(Lamp));
}

void W3DPostProcess::quadStates()
{
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	pDev->SetRenderState(D3DRS_ZENABLE, FALSE);
	pDev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
	pDev->SetRenderState(D3DRS_LIGHTING, FALSE);
	pDev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
	pDev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
	pDev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
	pDev->SetRenderState(D3DRS_FOGENABLE, FALSE);
	pDev->SetRenderState(D3DRS_STENCILENABLE, FALSE);
	pDev->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
	pDev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
}

/// every lamp lights the picture from the depth buffer: only the part of the screen that it can reach is drawn
void W3DPostProcess::drawLamps()
{
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	Target &to = m_target[RT_LIGHT];
	fill(to, 0xff000000);
	D3DVIEWPORT8 vp = { 0, 0, (DWORD)to.width, (DWORD)to.height, 0.0f, 1.0f };
	pDev->SetViewport(&vp);

	const float c0[4] = { m_depthA, m_depthB, 0.0f, 0.0f }, c1[4] = { m_viewScaleX, m_viewScaleY, 0.0f, 0.0f };
	const float c2[4] = { 1.0f / m_sceneWidth, 1.0f / m_sceneHeight, 0.0f, 0.0f }, c5[4] = { m_viewMoveX, m_viewMoveY, 1.0f, 1.0f };
	const float c7[4] = { (float)m_sceneWidth, (float)m_sceneHeight, 0.0f, 0.0f };
	constant(0, c0); constant(1, c1); constant(2, c2); constant(5, c5); constant(7, c7);

	pDev->SetTexture(0, m_sceneDepthTexture);
	pDev->SetTextureStageState(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	pDev->SetTextureStageState(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	pDev->SetTextureStageState(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
	pDev->SetTextureStageState(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
	pDev->SetTextureStageState(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	pDev->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
	pDev->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	quadStates();
	pDev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
	pDev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
	pDev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
	pDev->SetPixelShader(m_ps[PS_LIGHT]);
	pDev->SetVertexShader(D3DFVF_XYZRHW | D3DFVF_TEX1);

	for (int i = 0; i < m_lampCount; ++i)
	{
		const Lamp &l = m_lamps[i];
		const float near_ = l.z - l.radius, far_ = l.z + l.radius;
		if (near_ < 10.0f)
			continue;
		// the corners of the box around the sphere, on the screen 0..1
		const float left = std::min((l.x - l.radius) / near_, (l.x - l.radius) / far_), right = std::max((l.x + l.radius) / near_, (l.x + l.radius) / far_);
		const float low = std::min((l.y - l.radius) / near_, (l.y - l.radius) / far_), high = std::max((l.y + l.radius) / near_, (l.y + l.radius) / far_);
		const float u0 = std::max(0.0f, (left - m_viewMoveX) / m_viewScaleX), u1 = std::min(1.0f, (right - m_viewMoveX) / m_viewScaleX);
		const float v0 = std::max(0.0f, (high - m_viewMoveY) / m_viewScaleY), v1 = std::min(1.0f, (low - m_viewMoveY) / m_viewScaleY);
		if (u0 >= u1 || v0 >= v1)
			continue;
		const float c3[4] = { l.x, l.y, l.z, 1.0f / (l.radius * l.radius) }, c4[4] = { l.r, l.g, l.b, 0.18f };
		constant(3, c3); constant(4, c4);
		const float x0 = u0 * to.width - 0.5f, x1 = u1 * to.width - 0.5f, y0 = v0 * to.height - 0.5f, y1 = v1 * to.height - 0.5f;
		PostQuadVertex1 v[4] = { { x0, y0, 0.0f, 1.0f, u0, v0 }, { x1, y0, 0.0f, 1.0f, u1, v0 }, { x0, y1, 0.0f, 1.0f, u0, v1 }, { x1, y1, 0.0f, 1.0f, u1, v1 } };
		pDev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(PostQuadVertex1));
	}
	pDev->SetPixelShader(0);
	pDev->SetTexture(0, nullptr);
	pDev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
}

/// one triangle pair over the whole target; only the first texture may be read without smoothing (depth)
void W3DPostProcess::quad(int shader, int width, int height, IDirect3DTexture8 **textures, int count, bool smooth)
{
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	int used = 0;
	for (int i = 0; i < count; ++i)
	{
		pDev->SetTexture(i, textures[i]);
		if (!textures[i])
			continue;
		used = i + 1;
		const bool depth = textures[i] == m_sceneDepthTexture;
		const DWORD filter = depth || (i == 0 && !smooth) ? D3DTEXF_POINT : D3DTEXF_LINEAR;
		pDev->SetTextureStageState(i, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
		pDev->SetTextureStageState(i, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
		pDev->SetTextureStageState(i, D3DTSS_MINFILTER, filter);
		pDev->SetTextureStageState(i, D3DTSS_MAGFILTER, filter);
		pDev->SetTextureStageState(i, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	}
	for (int i = 0; i < 4; ++i)
	{
		pDev->SetTextureStageState(i, D3DTSS_TEXCOORDINDEX, i);
		pDev->SetTextureStageState(i, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	}

	quadStates();

	// half a pixel back: Direct3D 9 pixel centres are on whole numbers
	const float x1 = (float)width - 0.5f, y1 = (float)height - 0.5f;
	PostQuadVertex1 v[4] = {
		{ -0.5f, -0.5f, 0.0f, 1.0f, 0.0f, 0.0f },
		{ x1, -0.5f, 0.0f, 1.0f, 1.0f, 0.0f },
		{ -0.5f, y1, 0.0f, 1.0f, 0.0f, 1.0f },
		{ x1, y1, 0.0f, 1.0f, 1.0f, 1.0f }
	};
	pDev->SetPixelShader(m_ps[shader]);
	pDev->SetVertexShader(D3DFVF_XYZRHW | D3DFVF_TEX1);
	pDev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(PostQuadVertex1));
	pDev->SetPixelShader(0);
	for (int i = 0; i < used; ++i)
		pDev->SetTexture(i, nullptr);
}
