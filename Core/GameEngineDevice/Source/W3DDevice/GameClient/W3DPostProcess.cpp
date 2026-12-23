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
#include "W3DDevice/GameClient/UALightShaders.h"
#include "W3DDevice/GameClient/UAShaders.h"
#include "W3DDevice/GameClient/UAWater.h"
#include "W3DDevice/GameClient/UASmoke.h"
#include "W3DDevice/GameClient/UARuts.h"
#include "Common/GlobalData.h"
#include "GameClient/Display.h"
#include "GameClient/UAWeather.h"
#include "GameClient/Water.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/ww3d.h"

#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>

W3DPostProcess *TheW3DPostProcess = nullptr;

struct PostQuadVertex1 {
	float x, y, z, rhw;
	float u0, v0;
};
struct PostQuadVertexC { float x, y, z, rhw; DWORD colour; float u0, v0; };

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
		{ "Sun", UALightShaders::Sun }, { "SunWet", UALightShaders::SunWet }, { "Air", UALightShaders::Air }, { "Smear", UALightShaders::Smear },
		{ "Mirror", UALightShaders::Mirror }, { "MirrorRiver", UALightShaders::MirrorRiver }, { "Lit", UALightShaders::Lit }, { "LitRiver", UALightShaders::LitRiver }, { "LitWet", UALightShaders::LitWet },
		{ "Average", UALightShaders::Average }, { "Shade", UALightShaders::Shade }, { "Glow", UALightShaders::Glow }, { "Show", UALightShaders::Show }, { "Beam", UALightShaders::Beam },
		{ "Grime", UALightShaders::Grime },
	};
}

W3DPostProcess::W3DPostProcess()
	: m_initialized(false)
	, m_isSceneActive(false)
	, m_haveCover(false)
	, m_show(0)
	, m_givenShade(nullptr)
	, m_lampPower(1.0f)
	, m_vertex()
	, m_haveCamera(false)
	, m_sceneWidth(0)
	, m_sceneHeight(0)
	, m_sceneDepthTexture(nullptr)
	, m_sceneDepthSurface(nullptr)
	, m_savedRenderTarget(nullptr)
	, m_savedDepthBuffer(nullptr)
	, m_lampCount(0)
	, m_dirtyCount(0)
	, m_haveSunMap(false)
	, m_sunStill(0)
	, m_sunDrawn()
	, m_sunDepth()
	, m_sunColour(nullptr)
	, m_sunDepthSurface()
	, m_sunColourSurface(nullptr)
	, m_haveSky(false)
	, m_wet(0.0f)
	, m_skySeconds(-1.0f)
	, m_noise(nullptr)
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
	if (m_noise) { m_noise->Release(); m_noise = nullptr; }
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

	for (int i = 0; i < SUN_MAPS; ++i)
	{
		if (m_sunDepthSurface[i]) { m_sunDepthSurface[i]->Release(); m_sunDepthSurface[i] = nullptr; }
		if (m_sunDepth[i]) { m_sunDepth[i]->Release(); m_sunDepth[i] = nullptr; }
		m_sunDrawn[i] = false;
	}
	if (m_sunColourSurface) { m_sunColourSurface->Release(); m_sunColourSurface = nullptr; }
	if (m_sunColour) { m_sunColour->Release(); m_sunColour = nullptr; }
	m_haveSunMap = false;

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
	static const int SHRINK[RT_COUNT] = { 1, 1, 2, 2, 4, 4, 4, 16, 16, 2, 1, 2, 2, 2, 16, 2 };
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

	m_haveCover = false;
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
	// the middle of the view is not the middle of the picture: the ground goes on behind the control bar (W3DView::updateViewPlane)
	m_viewMoveX = -tx - left * m_viewScaleX - projection[8] * side * tx;
	m_viewMoveY = ty - top * m_viewScaleY - projection[9] * side * ty;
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

	Target &soft = m_target[RT_SOFT], &tmp = m_target[RT_TMP], &glow = m_target[RT_GLOW], &wide = m_target[RT_WIDE], &wideTmp = m_target[RT_WIDE_TMP];
	const bool glowOn = UALook_on(UALOOK_GLOW) && TheGlobalData->isPostProcessBloom() && m_ps[PS_BRIGHT] && m_ps[PS_BLUR];

	const UAMood &mood = m_sky.mood;
	if (!m_haveSky)
		m_sky.mood = UAMood();
	const float night = mood.night, rain = mood.rain;
	UASkyLook look;
	UASky_of(mood, &look);

	pDev->SetRenderState(D3DRS_ZENABLE, FALSE);

	// the lamps of the night and the fires, half size
	const bool lamps = m_lampCount > 0 && m_sceneDepthTexture && m_haveCamera && m_ps[PS_LIGHT];
	if (lamps)
		drawLamps();
	else
		fill(m_target[RT_LIGHT], 0xff000000);

	// 0. sun, clouds, mist and wet ground
	drawDirt(night, rain);
	Target &scene = m_target[drawSky(look) ? RT_LIT : RT_SCENE];
	m_haveSky = false;
	m_lampCount = 0;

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
	if (corners)
		lightenUnderSmoke(m_target[RT_AO], 0xffffffff, 0x7);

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

	// 3. all together, with the colours of the hour. With the sun on, large light and shade carry the picture, not sharpened detail
	const bool sunOn = UALook_on(UALOOK_SUN);
	{
		const float dull = 1.0f - 0.16f * rain;
		const float on = lamps ? 1.0f : 0.0f;
		const float dim = (UALook_on(UALOOK_SUN) ? 0.62f : 1.0f) * m_lampPower;	// the picture under them is brighter then
		const float c3[4] = { 3.7f * dim * on, 3.0f * dim * on, 1.7f * dim * on, 0.0f };
		constant(3, c3);
		const float c4[4] = { 0.0f, 0.75f + 0.65f * night, corners ? (sunOn ? 0.55f : 0.95f) - (sunOn ? 0.10f : 0.25f) * night : 0.0f, sunOn ? 0.0f : 0.28f };
		const float c5[4] = { 0.93f - 0.05f * night, 0.98f - 0.01f * night, 1.08f + 0.06f * night, (1.06f - 0.06f * night) * dull };	// tint of the shadows, saturation
		// with the sun on, the table of the sky says it
		const float s5[4] = { look.darkTint[0], look.darkTint[1], look.darkTint[2], look.colour };
		const float s6[4] = { look.lightTint[0], look.lightTint[1], look.lightTint[2], look.contrast };
		const float c6[4] = { 1.05f - 0.04f * night, 1.01f, 0.94f + 0.08f * night, 0.26f - 0.12f * rain };								// tint of the lights, contrast
		const float c7[4] = { sunOn ? look.bright : 1.06f + 0.10f * night, 0.55f, 0.0f, 0.0f };																// brightness, darker corners of the screen
		constant(4, c4); constant(5, sunOn ? s5 : c5); constant(6, sunOn ? s6 : c6); constant(7, c7);
		if (m_show != 3)	// the shadows wait there
			pass(m_target[RT_FINAL], PS_FINAL, scene.texture, true, m_target[RT_AO].texture, soft.texture, glow.texture, wide.texture, m_target[RT_LIGHT].texture);
	}

	if (m_show && m_ps[PS_SHOW] && m_sceneDepthTexture)
	{
		pDev->SetRenderTarget(m_savedRenderTarget, nullptr);
		D3DVIEWPORT8 vp = { 0, 0, (DWORD)m_sceneWidth, (DWORD)m_sceneHeight, 0.0f, 1.0f };
		pDev->SetViewport(&vp);
		const float as[4] = { m_show == 2 ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f };
		constant(0, as);
		IDirect3DTexture8 *t[1] = { m_show == 1 ? m_target[RT_SCENE].texture : m_show == 2 ? m_sceneDepthTexture : m_target[RT_FINAL].texture };
		quad(PS_SHOW, m_sceneWidth, m_sceneHeight, t, 1, false);
		if (m_show == 2)
		{
			fprintf(stderr, "[SELFTEST] SCENE %d %d", m_sceneWidth, m_sceneHeight);
			const float a[8] = { m_depthA, m_depthB, m_viewScaleX, m_viewScaleY, m_viewMoveX, m_viewMoveY, m_uvPerUnitX, m_uvPerUnitY };
			for (float v : a)
				fprintf(stderr, " %.9g", v);
			for (size_t i = 0; i < sizeof(Sky) / sizeof(float); ++i)
				fprintf(stderr, " %.9g", ((const float *)&m_sky)[i]);
			fprintf(stderr, "\n");
			if (const char *test = getenv("UA_SELFTEST"))
				UAWater_saveGround((std::string(test) + ".ground").c_str());
		}
	}
	else	// 4. smooth edges, a little sharper inside, to the screen
	{
		texel(m_sceneWidth, m_sceneHeight);
		const float c4[4] = { sunOn ? -0.18f : 0.35f, 0.0f, 0.0f, 0.0f };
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

void W3DPostProcess::setLamps(const Lamp *lamps, int count, float power)
{
	m_lampPower = power;
	m_lampCount = std::min(count, (int)MAX_LAMPS);
	if (m_lampCount > 0)
		memcpy(m_lamps, lamps, m_lampCount * sizeof(Lamp));
}

void W3DPostProcess::setDirty(const Dirty *vehicles, int count)
{
	m_dirtyCount = std::min(count, (int)MAX_DIRTY);
	if (m_dirtyCount > 0)
		memcpy(m_dirty, vehicles, m_dirtyCount * sizeof(Dirty));
}

/// A rectangle of the picture around every muddy vehicle; the depth says what lies inside of its box
void W3DPostProcess::drawDirt(float night, float rain)
{
	const int count = m_dirtyCount;
	m_dirtyCount = 0;
	if (count <= 0 || !m_haveSky || !m_haveCamera || !m_sceneDepthTexture || !m_ps[PS_GRIME] || !UALook_on(UALOOK_WET) || !makeNoise())
		return;
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	Target &to = m_target[RT_SCENE];
	pDev->SetRenderTarget(to.surface, nullptr);
	D3DVIEWPORT8 vp = { 0, 0, (DWORD)to.width, (DWORD)to.height, 0.0f, 1.0f };
	pDev->SetViewport(&vp);
	const Sky &k = m_sky;
	const float c0[4] = { m_depthA, m_depthB, 0.0f, 0.0f }, c1[4] = { m_viewScaleX, m_viewScaleY, m_viewMoveX, m_viewMoveY };
	const float light = (1.0f - 0.55f * night) * (1.0f - 0.12f * rain);
	const float c7[4] = { 0.300f * light, 0.232f * light, 0.162f * light, 0.0f };
	constant(0, c0); constant(1, c1); constant(7, c7);
	IDirect3DTexture8 *textures[2] = { m_sceneDepthTexture, m_noise };
	for (int i = 0; i < 2; ++i)
	{
		pDev->SetTexture(i, textures[i]);
		pDev->SetTextureStageState(i, D3DTSS_ADDRESSU, i ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
		pDev->SetTextureStageState(i, D3DTSS_ADDRESSV, i ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
		pDev->SetTextureStageState(i, D3DTSS_MINFILTER, i ? D3DTEXF_LINEAR : D3DTEXF_POINT);
		pDev->SetTextureStageState(i, D3DTSS_MAGFILTER, i ? D3DTEXF_LINEAR : D3DTEXF_POINT);
		pDev->SetTextureStageState(i, D3DTSS_MIPFILTER, i ? D3DTEXF_LINEAR : D3DTEXF_NONE);
		pDev->SetTextureStageState(i, D3DTSS_TEXCOORDINDEX, i);
		pDev->SetTextureStageState(i, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	}
	quadStates();
	pDev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
	pDev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	pDev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	pDev->SetRenderState(D3DRS_COLORWRITEENABLE, 0x7);
	pDev->SetPixelShader(m_ps[PS_GRIME]);
	pDev->SetVertexShader(D3DFVF_XYZRHW | D3DFVF_TEX1);

	const float *camera[3] = { k.right, k.up, k.away };
	for (int i = 0; i < count; ++i)
	{
		const Dirty &d = m_dirty[i];
		const float *axis[3] = { d.along, d.side, d.up };
		// the eight corners on the screen
		float u0 = 1.0f, v0 = 1.0f, u1 = 0.0f, v1 = 0.0f;
		bool behind = false;
		for (int n = 0; n < 8; ++n)
		{
			float p[3], q[3];
			for (int a = 0; a < 3; ++a)
				p[a] = d.at[a] - k.eye[a] + d.along[a] * (n & 1 ? d.size[0] : -d.size[0]) + d.side[a] * (n & 2 ? d.size[1] : -d.size[1]) + d.up[a] * (n & 4 ? d.size[2] : 0.0f);
			for (int a = 0; a < 3; ++a)
				q[a] = p[0] * camera[a][0] + p[1] * camera[a][1] + p[2] * camera[a][2];
			if (q[2] < 5.0f)
			{
				behind = true;
				break;
			}
			const float u = (q[0] / q[2] - m_viewMoveX) / m_viewScaleX, v = (q[1] / q[2] - m_viewMoveY) / m_viewScaleY;
			u0 = std::min(u0, u); u1 = std::max(u1, u);
			v0 = std::min(v0, v); v1 = std::max(v1, v);
		}
		u0 = std::max(0.0f, u0); v0 = std::max(0.0f, v0); u1 = std::min(1.0f, u1); v1 = std::min(1.0f, v1);
		if (behind || u0 >= u1 || v0 >= v1)
			continue;
		const float scale[3] = { 1.0f / d.size[0], 1.0f / d.size[1], 1.0f / d.size[2] };
		for (int r = 0; r < 3; ++r)
		{
			const float *a = axis[r];
			float row[4];
			for (int c = 0; c < 3; ++c)
				row[c] = (a[0] * camera[c][0] + a[1] * camera[c][1] + a[2] * camera[c][2]) * scale[r];
			row[3] = (a[0] * (k.eye[0] - d.at[0]) + a[1] * (k.eye[1] - d.at[1]) + a[2] * (k.eye[2] - d.at[2])) * scale[r];
			constant(3 + r, row);
		}
		const float c2[4] = { d.size[0] / 52.0f, d.size[1] / 52.0f, d.size[2] / 52.0f, (d.who * 97 % 256) / 256.0f };
		const float c6[4] = { 0.10f + 0.38f * d.amount, std::min(0.84f, d.amount * 1.6f), 0.0f, 0.0f };
		constant(2, c2); constant(6, c6);
		const float x0 = u0 * to.width - 0.5f, x1 = u1 * to.width - 0.5f, y0 = v0 * to.height - 0.5f, y1 = v1 * to.height - 0.5f;
		const PostQuadVertex1 v[4] = { { x0, y0, 0.0f, 1.0f, u0, v0 }, { x1, y0, 0.0f, 1.0f, u1, v0 }, { x0, y1, 0.0f, 1.0f, u0, v1 }, { x1, y1, 0.0f, 1.0f, u1, v1 } };
		pDev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(PostQuadVertex1));
	}
	pDev->SetPixelShader(0);
	pDev->SetTexture(0, nullptr);
	pDev->SetTexture(1, nullptr);
	pDev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
	pDev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
}

void W3DPostProcess::setSky(const Sky &sky)
{
	m_sky = sky;
	m_haveSky = true;
}

/// clouds, mist, puddles and ripples come from one tile of soft noise: four different pictures in its four channels
bool W3DPostProcess::makeNoise()
{
	if (m_noise)
		return true;
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	enum { SIZE = 256 };
	if (FAILED(pDev->CreateTexture(SIZE, SIZE, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &m_noise)) || !m_noise)
	{
		m_noise = nullptr;
		return false;
	}

	std::vector<float> value(SIZE * SIZE);
	std::vector<unsigned char> pixels(SIZE * SIZE * 4);
	for (int channel = 0; channel < 4; ++channel)
	{
		static const int CELLS[4] = { 4, 5, 8, 6 };
		float low = 1e9f, high = -1e9f;
		for (int y = 0; y < SIZE; ++y)
			for (int x = 0; x < SIZE; ++x)
			{
				float sum = 0.0f, weight = 1.0f;
				for (int octave = 0; octave < 5; ++octave, weight *= 0.5f)
				{
					const int cells = CELLS[channel] << octave;
					const float px = (float)x * cells / SIZE, py = (float)y * cells / SIZE;
					const int ix = (int)px, iy = (int)py;
					float fx = px - ix, fy = py - iy;
					fx = fx * fx * (3.0f - 2.0f * fx);
					fy = fy * fy * (3.0f - 2.0f * fy);
					float corner[4];
					for (int c = 0; c < 4; ++c)
					{
						unsigned int h = (unsigned int)((ix + (c & 1)) % cells) * 374761393u + (unsigned int)((iy + (c >> 1)) % cells) * 668265263u
							+ (unsigned int)(channel * 16 + octave) * 2246822519u;
						h = (h ^ (h >> 13)) * 1274126177u;
						h ^= h >> 16;
						corner[c] = (h & 0xffff) / 65535.0f;
					}
					const float a = corner[0] + (corner[1] - corner[0]) * fx, b = corner[2] + (corner[3] - corner[2]) * fx;
					sum += (a + (b - a) * fy) * weight;
				}
				value[y * SIZE + x] = sum;
				low = std::min(low, sum);
				high = std::max(high, sum);
			}
		for (int i = 0; i < SIZE * SIZE; ++i)
			pixels[i * 4 + channel] = (unsigned char)((value[i] - low) / (high - low) * 255.0f + 0.5f);
	}

	int size = SIZE;
	for (unsigned int level = 0; level < m_noise->GetLevelCount(); ++level)
	{
		D3DLOCKED_RECT r;
		if (FAILED(m_noise->LockRect(level, &r, nullptr, 0)))
			break;
		for (int y = 0; y < size; ++y)
			for (int x = 0; x < size; ++x)
			{
				const unsigned char *from = &pixels[(y * size + x) * 4];
				((DWORD *)((char *)r.pBits + y * r.Pitch))[x] = D3DCOLOR_ARGB(from[3], from[0], from[1], from[2]);
			}
		m_noise->UnlockRect(level);
		const int half = std::max(1, size / 2);
		if (size > 1)
			for (int y = 0; y < half; ++y)
				for (int x = 0; x < half; ++x)
					for (int c = 0; c < 4; ++c)
						pixels[(y * half + x) * 4 + c] = (unsigned char)((pixels[(y * 2 * size + x * 2) * 4 + c] + pixels[(y * 2 * size + x * 2 + 1) * 4 + c]
							+ pixels[((y * 2 + 1) * size + x * 2) * 4 + c] + pixels[((y * 2 + 1) * size + x * 2 + 1) * 4 + c] + 2) / 4);
		size = half;
	}
	return true;
}

bool W3DPostProcess::beginSunMap(int map, bool clear)
{
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	// the picture itself must be able to use the map: the depth texture comes with the first picture
	if (!pDev || !m_ps[PS_SHADE] || !m_ps[PS_SUN] || !m_ps[PS_SUN_WET] || !m_sceneDepthTexture || !UALook_on(UALOOK_SUN)
		|| !TheGlobalData || !TheGlobalData->isEnablePostProcessing())
		return false;
	if (!m_sunColour)
	{
		static bool s_refused = false;
		if (s_refused)
			return false;
		bool good = SUCCEEDED(pDev->CreateTexture(SUN_MAP, SUN_MAP, 1, D3DUSAGE_RENDERTARGET, D3DFMT_R5G6B5, D3DPOOL_DEFAULT, &m_sunColour)) && m_sunColour;
		for (int i = 0; i < SUN_MAPS && good; ++i)
			good = SUCCEEDED(pDev->CreateTexture(SUN_MAP, SUN_MAP, 1, D3DUSAGE_DEPTHSTENCIL, FORMAT_INTZ, D3DPOOL_DEFAULT, &m_sunDepth[i])) && m_sunDepth[i];
		if (!good)
		{
			fprintf(stderr, "[POST_PROCESS] The shadow map was refused, the old shadows stay\n");
			s_refused = true;
			for (int i = 0; i < SUN_MAPS; ++i)
				if (m_sunDepth[i]) { m_sunDepth[i]->Release(); m_sunDepth[i] = nullptr; }
			if (m_sunColour) { m_sunColour->Release(); m_sunColour = nullptr; }
			return false;
		}
		for (int i = 0; i < SUN_MAPS; ++i)
			m_sunDepth[i]->GetSurfaceLevel(0, &m_sunDepthSurface[i]);
		m_sunColour->GetSurfaceLevel(0, &m_sunColourSurface);
	}

	if (m_savedRenderTarget) { m_savedRenderTarget->Release(); m_savedRenderTarget = nullptr; }
	if (m_savedDepthBuffer) { m_savedDepthBuffer->Release(); m_savedDepthBuffer = nullptr; }
	pDev->GetRenderTarget(&m_savedRenderTarget);
	pDev->GetDepthStencilSurface(&m_savedDepthBuffer);
	pDev->GetViewport(&m_savedViewport);
	if (!m_savedRenderTarget || FAILED(pDev->SetRenderTarget(m_sunColourSurface, m_sunDepthSurface[map])))
	{
		if (m_savedRenderTarget) pDev->SetRenderTarget(m_savedRenderTarget, m_savedDepthBuffer);
		if (m_savedRenderTarget) { m_savedRenderTarget->Release(); m_savedRenderTarget = nullptr; }
		if (m_savedDepthBuffer) { m_savedDepthBuffer->Release(); m_savedDepthBuffer = nullptr; }
		return false;
	}
	D3DVIEWPORT8 vp = { 0, 0, SUN_MAP, SUN_MAP, 0.0f, 1.0f };
	pDev->SetViewport(&vp);
	if (clear)
		pDev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0, 1.0f, 0);
	m_sunDrawn[map] = true;
	return true;
}

void W3DPostProcess::endSunMap()
{
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	if (!pDev || !m_savedRenderTarget)
		return;
	pDev->SetRenderTarget(m_savedRenderTarget, m_savedDepthBuffer);
	pDev->SetViewport(&m_savedViewport);
	m_savedRenderTarget->Release(); m_savedRenderTarget = nullptr;
	if (m_savedDepthBuffer) { m_savedDepthBuffer->Release(); m_savedDepthBuffer = nullptr; }
}

bool W3DPostProcess::useSunMap(int still, const SunView &view)
{
	m_haveSunMap = m_sunDrawn[still] && m_sunDrawn[SUN_MOVING] && view.width > 0.0f && view.height > 0.0f && view.depth > 0.0f;
	m_sunStill = still;
	m_sunView = view;
	return m_haveSunMap;
}

/// the world under a sun: writes RT_LIT. FALSE: nothing was done and the plain picture has to be used
// the light of the street lamps in the damp air: a soft cone under every one of them
void W3DPostProcess::drawBeams(Target &to, float strength)
{
	if (!m_ps[PS_BEAM] || strength <= 0.0f)
		return;
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	const float down[3] = { -m_sky.right[2], -m_sky.up[2], -m_sky.away[2] };
	bool begun = false;
	for (int i = 0; i < m_lampCount; ++i)
	{
		const Lamp &l = m_lamps[i];
		if (l.height <= 0.0f || l.z < 60.0f)
			continue;
		// two columns from the lamp to the ground; they are widest at the bottom, where nothing is left of the light
		PostQuadVertexC v[9];
		for (int row = 0; row < 3; ++row)
		{
			const float way = row * 0.5f, z = l.z + down[2] * l.height * way, half = 1.2f + l.height * 0.62f * way;
			const float left = strength * (row == 0 ? 1.0f : row == 1 ? 0.50f : 0.0f);
			for (int side = 0; side < 3; ++side)
			{
				const float x = l.x + down[0] * l.height * way + (side - 1) * half, y = l.y + down[1] * l.height * way;
				const float u = (x / z - m_viewMoveX) / m_viewScaleX, w = (y / z - m_viewMoveY) / m_viewScaleY, k = side == 1 ? left : 0.0f;
				v[row * 3 + side] = { u * to.width - 0.5f, w * to.height - 0.5f, 0.0f, 1.0f,
				                      D3DCOLOR_COLORVALUE(std::min(1.0f, l.r * k), std::min(1.0f, l.g * k), std::min(1.0f, l.b * k), 0.0f), u, w };
			}
		}
		if (v[1].u0 < -0.1f || v[1].u0 > 1.1f || v[1].v0 < -0.2f || v[1].v0 > 1.1f)
			continue;
		if (!begun)
		{
			begun = true;
			pDev->SetRenderTarget(to.surface, nullptr);
			D3DVIEWPORT8 vp = { 0, 0, (DWORD)to.width, (DWORD)to.height, 0.0f, 1.0f };
			pDev->SetViewport(&vp);
			pDev->SetTexture(0, m_sceneDepthTexture);
			pDev->SetTextureStageState(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
			pDev->SetTextureStageState(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
			pDev->SetTextureStageState(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
			quadStates();
			pDev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
			pDev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
			pDev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
			pDev->SetPixelShader(m_ps[PS_BEAM]);
			pDev->SetVertexShader(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
		}
		const float at[4] = { l.z, 0.0f, 0.0f, 0.0f };
		constant(6, at);
		static const int CORNERS[24] = { 0, 1, 3, 1, 4, 3, 1, 2, 4, 2, 5, 4, 3, 4, 6, 4, 7, 6, 4, 5, 7, 5, 8, 7 };
		PostQuadVertexC t[24];
		for (int c = 0; c < 24; ++c)
			t[c] = v[CORNERS[c]];
		pDev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 8, t, sizeof(PostQuadVertexC));
	}
	if (begun)
	{
		pDev->SetPixelShader(0);
		pDev->SetTexture(0, nullptr);
		pDev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
	}
}

bool W3DPostProcess::drawSky(const UASkyLook &look)
{
	const bool sunOn = UALook_on(UALOOK_SUN), airOn = UALook_on(UALOOK_AIR), wetOn = UALook_on(UALOOK_WET);
	if (!m_haveSky || !m_haveCamera || !m_sceneDepthTexture || !(sunOn || airOn || wetOn))
		return false;
	for (int i = PS_SUN; i <= PS_AVERAGE; ++i)	// the shadow map is not a must
		if (!m_ps[i])
			return false;
	if (!makeNoise())
		return false;

	const Sky &k = m_sky;
	const float night = k.mood.night, rain = k.mood.rain;
	// wet in some seconds, dry again in a minute
	const float passed = k.seconds - m_skySeconds;
	if (m_skySeconds < 0.0f || passed < 0.0f || passed > 5.0f)
		m_wet = rain;
	else
		m_wet = rain > m_wet ? std::min(rain, m_wet + passed / 8.0f) : std::max(rain, m_wet - passed / 80.0f);
	m_skySeconds = k.seconds;
	const float wet = wetOn ? m_wet : 0.0f;
	// close to the ground the air is clear: the player looks at the troops there
	const float airy = std::min(1.0f, std::max(0.0f, (k.middle - 300.0f) / 500.0f));
	float mapScale = 0.0f, mapMove = 0.0f;
	UAWater_sun(k.sun);	// before the next line: it makes the texture anew, a pointer from before it would be to freed memory
	IDirect3DTexture8 *heights = UAWater_heights(&mapScale, &mapMove);
	const bool puddles = wet > 0.02f && heights;
	IDirect3DTexture8 *battle = nullptr, *marks = nullptr;
	const bool air = airOn && heights && UASmoke_step(k.seconds, mapScale, mapMove, rain, &battle, &marks);
	const bool river = airOn && heights && k.river[1] > k.river[0] && look.mirror > 0.02f;
	static bool s_told = false;
	if (rain > 0.9f && !s_told && getenv("UA_SELFTEST") && m_wet > 0.5f)
	{
		s_told = true;
		fprintf(stderr, "[POST_PROCESS] rain: wet %.2f, puddles %d, heights %d (%.6f %.6f), water %.1f\n", wet, (int)puddles, heights != nullptr, mapScale, mapMove, k.water);
	}

	Target &sun = m_target[RT_SUN], &sunTmp = m_target[RT_SUN_TMP], &soft = m_target[RT_SOFT], &mean = m_target[RT_MEAN], &hangs = m_target[RT_AIR];
	float toSun[3];
	toSun[0] = k.sun[0] * k.right[0] + k.sun[1] * k.right[1] + k.sun[2] * k.right[2];
	toSun[1] = k.sun[0] * k.up[0] + k.sun[1] * k.up[1] + k.sun[2] * k.up[2];
	toSun[2] = k.sun[0] * k.away[0] + k.sun[1] * k.away[1] + k.sun[2] * k.away[2];

	// how bright the surroundings are
	texel(m_sceneWidth, m_sceneHeight);
	pass(soft, PS_DOWN, m_target[RT_SCENE].texture, true);
	texel(soft.width, soft.height);
	pass(mean, PS_AVERAGE, soft.texture, true);
	blur(mean, m_target[RT_WIDE_TMP], 1.0f);

	// small shadows, clouds, burnt and wet ground
	const float c0[4] = { m_depthA, m_depthB, k.seconds, 1.0f / std::max(700.0f, k.middle) };
	const float c1[4] = { m_viewScaleX, m_viewScaleY, m_viewMoveX, m_viewMoveY };
	const float c3[4] = { k.right[0], k.up[0], k.away[0], k.eye[0] };
	const float c4[4] = { k.right[1], k.up[1], k.away[1], k.eye[1] };
	const float c5[4] = { k.right[2], k.up[2], k.away[2], k.eye[2] };
	const float c6[4] = { toSun[0], toSun[1], toSun[2], sunOn ? look.strength : 0.0f };
	const float c7[4] = { k.water + 10.0f, 0.0f, airOn ? look.clouds : 0.0f, wet };
	constant(0, c0); constant(1, c1); constant(3, c3); constant(4, c4); constant(5, c5); constant(6, c6); constant(7, c7);
	if (m_haveSunMap)
	{
		// from the view of the camera straight to the map
		const SunView &s = m_sunView;
		const float *axis[3] = { s.right, s.up, s.away };
		const float scale[3] = { 1.0f / s.width, -1.0f / s.height, 1.0f / s.depth }, move[3] = { 0.5f + 0.5f / SUN_MAP, 0.5f + 0.5f / SUN_MAP, 0.0f };
		for (int i = 0; i < 3; ++i)
		{
			const float *a = axis[i];
			const float row[4] = { (a[0] * k.right[0] + a[1] * k.right[1] + a[2] * k.right[2]) * scale[i],
			                       (a[0] * k.up[0] + a[1] * k.up[1] + a[2] * k.up[2]) * scale[i],
			                       (a[0] * k.away[0] + a[1] * k.away[1] + a[2] * k.away[2]) * scale[i],
			                       (a[0] * (k.eye[0] - s.eye[0]) + a[1] * (k.eye[1] - s.eye[1]) + a[2] * (k.eye[2] - s.eye[2])) * scale[i] + move[i] };
			constant(3 + i, row);
		}
		const float unit[4] = { 1.0f / s.width, 1.0f / s.height, 1.0f / s.depth, look.soft }, size[4] = { (float)sunTmp.width, (float)sunTmp.height, std::max(0.1f, k.sun[2]), 0.0f };
		constant(2, unit); constant(6, size);
		pass(sunTmp, PS_SHADE, m_sceneDepthTexture, false, m_sunDepth[SUN_MOVING], m_sunDepth[m_sunStill]);
		constant(3, c3); constant(4, c4); constant(5, c5); constant(6, c6);
	}
	else
		fill(sunTmp, 0xffffccff);	// green: as level land
	if (m_show == 3)
	{
		const float plain[4] = {};
		constant(0, plain);
		pass(m_target[RT_FINAL], PS_SHOW, sunTmp.texture, false);
		constant(0, c0);
	}
	const float c2[4] = { k.glitter[0], k.glitter[1], mapScale, mapMove };
	constant(2, c2);
	pass(sun, puddles ? PS_SUN_WET : PS_SUN, m_sceneDepthTexture, false, m_noise, heights, air ? marks : nullptr, m_givenShade ? m_givenShade : sunTmp.texture, puddles ? UARuts_texture() : nullptr);
	const float across[4] = { 1.0f / sun.width, 0.0f, 0.0f, 0.0f }, down[4] = { 0.0f, 1.0f / sun.height, 0.0f, 0.0f };
	constant(2, across);
	pass(sunTmp, PS_SMEAR, sun.texture, true, m_sceneDepthTexture);
	constant(2, down);
	pass(sun, PS_SMEAR, sunTmp.texture, true, m_sceneDepthTexture);
	lightenUnderSmoke(sun, 0xffadadad, D3DCOLORWRITEENABLE_RED);

	// haze, fog, smoke and dust
	if (air)
	{
		// fog and smoke are as dark as the land under them where the player does not see
		const float sight[4] = { k.sight ? k.sightScale[0] : 0.0f, k.sight ? k.sightScale[1] : 0.0f, mapScale, mapMove };
		constant(2, sight);
		if (!k.sight)
			fill(m_target[RT_MIRROR], 0xffffffff);
		const float haze[4] = { look.haze[0], look.haze[1], look.haze[2], look.far_ };
		const float fog[4] = { look.fog[0], look.fog[1], look.fog[2], k.water };
		constant(6, haze); constant(7, fog);
		// wet ground steams a little when the rain is over
		m_vertex[0] = std::max(look.fogThick, 0.30f * m_wet * (1.0f - rain)) * (0.55f + 0.45f * airy);
		m_vertex[1] = look.fogTop;
		m_vertex[2] = look.fogTorn;
		m_vertex[3] = std::min(1.0f, look.smoke);
		pass(hangs, PS_AIR, m_sceneDepthTexture, false, m_noise, battle, m_target[RT_LIGHT].texture, heights, k.sight ? k.sight : m_target[RT_MIRROR].texture);
		drawBeams(hangs, 1.4f * night * (0.13f + 0.20f * rain + 0.20f * k.mood.fog));
	}
	else
		fill(hangs, 0);
	constant(2, c2);

	// what puddles and the river mirror
	const bool mirror = puddles || river;
	if (mirror)
	{
		const float grey = 1.0f - 0.60f * night;
		const float water[4] = { 0.34f * grey, 0.38f * grey, 0.43f * grey, river ? look.mirror : 0.0f };
		const float light[4] = { k.water + 10.0f, look.glints * wet, std::max(0.74f, k.glitter[2]), 0.0f };	// on the ground nearer than on the river, or they would leave the picture at the top
		constant(6, water); constant(7, light);
		if (!puddles)
			fill(m_target[RT_MIRROR], 0);
		Target &to = m_target[RT_MIRROR];
		LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
		pDev->SetRenderTarget(to.surface, nullptr);
		D3DVIEWPORT8 vp = { 0, 0, (DWORD)to.width, (DWORD)to.height, 0.0f, 1.0f };
		pDev->SetViewport(&vp);
		IDirect3DTexture8 *t[4] = { m_sceneDepthTexture, m_noise, m_target[RT_SCENE].texture, sun.texture };
		quad(puddles ? PS_MIRROR : PS_MIRROR_RIVER, to.width, to.height, t, 4, false, puddles ? nullptr : k.river);
	}

	// all of it on the picture
	{
		float sx = toSun[0], sy = -toSun[1];
		const float length = sqrtf(sx * sx + sy * sy);
		if (length > 0.001f) { sx /= length; sy /= length; }
		const float l2[4] = { 1.0f / m_sceneWidth, 1.0f / m_sceneHeight, sunOn ? 0.80f : 0.0f, sunOn ? 0.55f : 0.0f };
		const float l3[4] = { sx / m_sceneWidth, sy / m_sceneHeight, 0.0f, sunOn ? 0.12f : 0.0f };
		const float l4[4] = { sunOn ? look.beam[0] : 1.0f, sunOn ? look.beam[1] : 1.0f, sunOn ? look.beam[2] : 1.0f, 0.92f };	// sunlight, colourfulness
		const float l5[4] = { look.shade[0], look.shade[1], look.shade[2], look.lift };		// in the shadow
		const float l7[4] = { wet, 0.50f + 0.24f * std::max(night, 0.7f * rain), 0.0f, 0.0f };	// at night no sky shines in it, and dark earth would be a black stain
		constant(2, l2); constant(3, l3); constant(4, l4); constant(5, l5); constant(7, l7);
		pass(m_target[RT_LIT], puddles ? PS_LIT_WET : mirror ? PS_LIT_RIVER : PS_LIT, m_target[RT_SCENE].texture, true, sun.texture, mean.texture,
		     mirror ? m_target[RT_MIRROR].texture : nullptr, hangs.texture);
	}
	return true;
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

bool W3DPostProcess::wantsCover() const
{
	return m_isSceneActive && !m_haveCover && (UALook_on(UALOOK_SUN) || UALook_on(UALOOK_CORNERS));
}

/// where smoke covers the picture, the shadows that the depth buffer knows of lie below it
void W3DPostProcess::lightenUnderSmoke(Target &to, DWORD colour, DWORD channels)
{
	if (!m_haveCover)
		return;
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	pDev->SetRenderTarget(to.surface, nullptr);
	D3DVIEWPORT8 vp = { 0, 0, (DWORD)to.width, (DWORD)to.height, 0.0f, 1.0f };
	pDev->SetViewport(&vp);
	quadStates();
	pDev->SetRenderState(D3DRS_COLORWRITEENABLE, channels);
	pDev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
	pDev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	pDev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	pDev->SetTexture(0, m_target[RT_SCENE].texture);
	pDev->SetTexture(1, nullptr);
	pDev->SetTextureStageState(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	pDev->SetTextureStageState(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	pDev->SetTextureStageState(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
	pDev->SetTextureStageState(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
	pDev->SetTextureStageState(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	pDev->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
	pDev->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	pDev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
	pDev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
	pDev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
	pDev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
	pDev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
	pDev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
	pDev->SetPixelShader(0);
	pDev->SetVertexShader(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
	const float x1 = (float)to.width - 0.5f, y1 = (float)to.height - 0.5f;
	struct { float x, y, z, rhw; DWORD colour; float u, v; } v[4] = {
		{ -0.5f, -0.5f, 0.0f, 1.0f, colour, 0.0f, 0.0f }, { x1, -0.5f, 0.0f, 1.0f, colour, 1.0f, 0.0f },
		{ -0.5f, y1, 0.0f, 1.0f, colour, 0.0f, 1.0f }, { x1, y1, 0.0f, 1.0f, colour, 1.0f, 1.0f } };
	pDev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(v[0]));
	pDev->SetTexture(0, nullptr);
	pDev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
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
void W3DPostProcess::quad(int shader, int width, int height, IDirect3DTexture8 **textures, int count, bool smooth, const float *part)
{
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	int used = 0;
	for (int i = 0; i < count; ++i)
	{
		pDev->SetTexture(i, textures[i]);
		if (!textures[i])
			continue;
		used = i + 1;
		const bool depth = textures[i] == m_sceneDepthTexture || textures[i] == m_sunDepth[SUN_MOVING] || textures[i] == m_sunDepth[m_sunStill];
		const DWORD filter = depth || (i == 0 && !smooth) ? D3DTEXF_POINT : D3DTEXF_LINEAR;
		const bool noise = textures[i] == m_noise;
		pDev->SetTextureStageState(i, D3DTSS_ADDRESSU, noise ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
		pDev->SetTextureStageState(i, D3DTSS_ADDRESSV, noise ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
		pDev->SetTextureStageState(i, D3DTSS_MINFILTER, filter);
		pDev->SetTextureStageState(i, D3DTSS_MAGFILTER, filter);
		pDev->SetTextureStageState(i, D3DTSS_MIPFILTER, noise ? D3DTEXF_LINEAR : D3DTEXF_NONE);
	}
	for (int i = 0; i < 4; ++i)
	{
		pDev->SetTextureStageState(i, D3DTSS_TEXCOORDINDEX, i);
		pDev->SetTextureStageState(i, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	}

	quadStates();

	// half a pixel back: Direct3D 9 pixel centres are on whole numbers
	const float left = part ? part[0] : 0.0f, right = part ? part[1] : 1.0f;
	const float x0 = left * width - 0.5f, x1 = right * width - 0.5f, y1 = (float)height - 0.5f;
	const DWORD colour = D3DCOLOR_COLORVALUE(m_vertex[0], m_vertex[1], m_vertex[2], m_vertex[3]);
	PostQuadVertexC v[4] = {
		{ x0, -0.5f, 0.0f, 1.0f, colour, left, 0.0f },
		{ x1, -0.5f, 0.0f, 1.0f, colour, right, 0.0f },
		{ x0, y1, 0.0f, 1.0f, colour, left, 1.0f },
		{ x1, y1, 0.0f, 1.0f, colour, right, 1.0f }
	};
	pDev->SetPixelShader(m_ps[shader]);
	pDev->SetVertexShader(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
	pDev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(PostQuadVertexC));
	pDev->SetPixelShader(0);
	for (int i = 0; i < used; ++i)
		pDev->SetTexture(i, nullptr);
}
