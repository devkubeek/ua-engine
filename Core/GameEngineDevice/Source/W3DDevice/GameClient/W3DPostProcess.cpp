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
		{ "Blur", UAShaders::Blur }, { "Final", UAShaders::Final }, { "Edges", UALightShaders::Edges },
		{ "Light", UAShaders::Light },
		{ "Sun", UALightShaders::Sun }, { "SunWet", UALightShaders::SunWet }, { "Air", UALightShaders::Air }, { "Smear", UALightShaders::Smear },
		{ "Mirror", UALightShaders::Mirror }, { "MirrorRiver", UALightShaders::MirrorRiver }, { "Lit", UALightShaders::Lit }, { "LitRiver", UALightShaders::LitRiver }, { "LitWet", UALightShaders::LitWet },
		{ "Average", UALightShaders::Average }, { "Shade", UALightShaders::Shade }, { "Glow", UALightShaders::Glow }, { "Show", UALightShaders::Show }, { "Beam", UALightShaders::Beam },
		{ "Grime", UALightShaders::Grime }, { "Grain", UALightShaders::Grain }, { "Flame", UALightShaders::Flame }, { "Flames", UALightShaders::Flames }, { "Plume", UALightShaders::Plume }, { "Plumes", UALightShaders::Plumes }, { "Foam", UALightShaders::Foam },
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
	, m_flameCount(0)
	, m_plumeCount(0)
	, m_puff(nullptr)
	, m_heat(nullptr)
	, m_haveWater(false)
	, m_waterDepth(nullptr)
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
	if (m_puff) { m_puff->Release(); m_puff = nullptr; }
	if (m_heat) { m_heat->Release(); m_heat = nullptr; }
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
	if (m_waterDepth) { m_waterDepth->Release(); m_waterDepth = nullptr; }
	releaseCanvas();
	m_haveSunMap = m_haveWater = false;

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
	static const int SHRINK[RT_COUNT] = { 1, 1, 2, 2, 4, 4, 4, 16, 16, 2, 1, 2, 2, 2, 16, 2, 3, 2 };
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
	// deeper, colder shadows and a warmer sun, as bright as before; the night stays as it is. Under a closed sky everything is shadow: there only a little
	const float deep = UALook_deep() * (1.0f - night) * (1.0f - 0.65f * std::max(std::max(rain, mood.cloudy), mood.fog));
	const float evening = std::max(mood.gold, mood.dusk), kept = 1.0f + 0.12f * deep * evening;		// long shadows cover half of the land in the evening: there they get colder rather than darker
	look.shade[0] *= (1.0f - 0.36f * deep) * kept;
	look.shade[1] *= (1.0f - 0.22f * deep) * kept;
	look.shade[2] *= (1.0f - 0.02f * deep) * kept;
	look.lift *= 1.0f + 0.6f * (1.0f - evening) * deep;		// dark troops in the shadow stay in sight; in the evening this would only make them flat, there they get light of their own (RTS3DScene)
	const float warm = deep * (1.0f - 0.6f * evening);		// (the evening is golden already)
	look.beam[0] *= 1.0f + 0.05f * warm;
	look.beam[2] *= 1.0f - 0.16f * warm;

	pDev->SetRenderState(D3DRS_ZENABLE, FALSE);

	// the lamps of the night and the fires, half size
	const bool lamps = m_lampCount > 0 && m_sceneDepthTexture && m_haveCamera && m_ps[PS_LIGHT];
	if (lamps)
		drawLamps();
	else
		fill(m_target[RT_LIGHT], 0xff000000);

	// 0. sun, clouds, mist and wet ground
	drawDirt(night, rain);
	const bool skyDrawn = drawSky(look);
	Target &scene = m_target[skyDrawn ? RT_LIT : RT_SCENE];
	drawPlumes(scene);
	drawFlames(scene);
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
		const float across[4] = { 1.0f / m_target[RT_AO].width, 0.0f, 1.0f, 0.0f }, down[4] = { 0.0f, 1.0f / m_target[RT_AO].height, 1.0f, 0.0f };
		const int blur = m_ps[PS_SMEAR] ? PS_SMEAR : PS_AO_BLUR;	// the first one knows leaves
		constant(2, across);
		pass(m_target[RT_AO_TMP], blur, m_target[RT_AO].texture, true, m_sceneDepthTexture);
		constant(2, down);
		pass(m_target[RT_AO], blur, m_target[RT_AO_TMP].texture, true, m_sceneDepthTexture);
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
		const float c4[4] = { 0.0f, 0.75f + 0.65f * night, corners ? (sunOn ? 0.78f + 0.16f * deep : 0.95f) - 0.25f * night : 0.0f, sunOn ? 0.0f : 0.28f };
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
		IDirect3DTexture8 *t[1] = { m_show == 1 ? m_target[RT_SCENE].texture : m_show == 2 ? m_sceneDepthTexture : m_show == 4 ? m_target[RT_WATER].texture : m_target[RT_FINAL].texture };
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
		const float c4[4] = { 0.48f, 0.0f, 0.0f, 0.0f };
		constant(4, c4);
		const bool grain = skyDrawn && UALook_on(UALOOK_GRAIN) && m_ps[PS_GRAIN];
		pDev->SetRenderTarget(m_savedRenderTarget, nullptr);
		D3DVIEWPORT8 vp = { 0, 0, (DWORD)m_sceneWidth, (DWORD)m_sceneHeight, 0.0f, 1.0f };
		pDev->SetViewport(&vp);
		IDirect3DTexture8 *t[1] = { m_target[RT_FINAL].texture };
		quad(PS_EDGES, m_sceneWidth, m_sceneHeight, t, 1, true);
		if (grain)
		{
			// another grain 24 times a second, as on film: at every frame it would shimmer, and slower it would lie on the glass like dirt
			const int turn = (int)(fmodf(m_sky.seconds, 600.0f) * 24.0f);
			const float g0[4] = { (float)m_sceneWidth, (float)m_sceneHeight, (float)(turn * 37 % 991), (float)(turn * 61 % 977) }, g1[4] = { 0.020f, 0.0f, 0.0f, 0.0f };
			constant(0, g0); constant(1, g1);
			t[0] = soft.texture;
			quad(PS_GRAIN, m_sceneWidth, m_sceneHeight, t, 1, true, nullptr, true);
			pDev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
		}
	}

	// Restore original render target, depth buffer, and viewport for 2D UI rendering
	pDev->SetRenderTarget(m_savedRenderTarget, m_savedDepthBuffer);
	pDev->SetViewport(&m_savedViewport);

	if (m_savedRenderTarget) { m_savedRenderTarget->Release(); m_savedRenderTarget = nullptr; }
	if (m_savedDepthBuffer) { m_savedDepthBuffer->Release(); m_savedDepthBuffer = nullptr; }

	DX8Wrapper::Invalidate_Cached_Render_States();
	return true;
}

void W3DPostProcess::releaseCanvas()
{
	if (m_canvasDepth) m_canvasDepth->Release();
	for (Target *t : { &m_canvas, &m_canvasSoft, &m_canvasKept, &m_canvasFar[0], &m_canvasFar[1] })
	{
		if (t->surface) t->surface->Release();
		if (t->texture) t->texture->Release();
		*t = Target();
	}
	m_canvasDepth = nullptr;
	m_canvasFull = false;
	if (m_canvasOn)
		DX8Wrapper::Set_Canvas(0, 0);
	m_canvasOn = false;
}

bool W3DPostProcess::beginCanvas(float grow)
{
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	if (!pDev || !TheDisplay || !m_ps[PS_EDGES] || m_isSceneActive || m_canvasOn || pDev->TestCooperativeLevel() != D3D_OK)
		return false;
	const int width = (int)(TheDisplay->getWidth() * grow + 0.5f), height = (int)(TheDisplay->getHeight() * grow + 0.5f);
	if (width < 1 || height < 1)
		return false;
	if (!m_canvas.surface || m_canvas.width != width || m_canvas.height != height)
	{
		const Target tried = { nullptr, nullptr, width, height };
		if (m_canvas.width == width && m_canvas.height == height)
			return false;		// it was refused before
		releaseCanvas();
		bool made = true;
		for (Target *t : { &m_canvas, &m_canvasSoft, &m_canvasKept })
			made = made && SUCCEEDED(pDev->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &t->texture)) && t->texture
				&& SUCCEEDED(t->texture->GetSurfaceLevel(0, &t->surface));
		if (!made || FAILED(pDev->CreateDepthStencilSurface(width, height, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, &m_canvasDepth)))
		{
			fprintf(stderr, "[POST_PROCESS] No large picture of %dx%d\n", width, height);
			releaseCanvas();
			m_canvas = tried;
			return false;
		}
		m_canvas.width = m_canvasSoft.width = m_canvasKept.width = width;
		m_canvas.height = m_canvasSoft.height = m_canvasKept.height = height;
	}

	if (m_savedRenderTarget) { m_savedRenderTarget->Release(); m_savedRenderTarget = nullptr; }
	if (m_savedDepthBuffer) { m_savedDepthBuffer->Release(); m_savedDepthBuffer = nullptr; }
	pDev->GetRenderTarget(&m_savedRenderTarget);
	pDev->GetDepthStencilSurface(&m_savedDepthBuffer);
	pDev->GetViewport(&m_savedViewport);
	if (!m_savedRenderTarget || FAILED(pDev->SetRenderTarget(m_canvas.surface, m_canvasDepth)))
	{
		if (m_savedRenderTarget) { m_savedRenderTarget->Release(); m_savedRenderTarget = nullptr; }
		if (m_savedDepthBuffer) { m_savedDepthBuffer->Release(); m_savedDepthBuffer = nullptr; }
		return false;
	}
	D3DVIEWPORT8 vp = { 0, 0, (DWORD)width, (DWORD)height, 0.0f, 1.0f };
	pDev->SetViewport(&vp);
	pDev->Clear(0, nullptr, D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0, 1.0f, 0);
	DX8Wrapper::Set_Canvas(width, height);
	m_canvasOn = true;
	return true;
}

void W3DPostProcess::softenCanvas(float amount, float full, float none)
{
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	if (!m_canvasOn || !m_ps[PS_BLUR] || amount <= 0.01f)
		return;
	for (Target &t : m_canvasFar)
		if (!t.surface)
		{
			t.width = std::max(1, m_canvas.width / 3);
			t.height = std::max(1, m_canvas.height / 3);
			if (FAILED(pDev->CreateTexture(t.width, t.height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &t.texture)) || !t.texture || FAILED(t.texture->GetSurfaceLevel(0, &t.surface)))
				return;
		}
	const float still[4] = { 0.33f / m_canvas.width, 0.0f, 0.0f, 0.0f };
	constant(2, still);
	pass(m_canvasFar[0], PS_BLUR, m_canvas.texture, true);
	blur(m_canvasFar[0], m_canvasFar[1], 0.8f * amount);
	blur(m_canvasFar[0], m_canvasFar[1], 1.5f * amount);

	const float rows[3] = { 0.0f, std::min(1.0f, std::max(0.0f, full)), std::min(1.0f, std::max(0.0f, none)) }, most = std::min(1.0f, amount * 2.5f), much[3] = { most, most, 0.0f };
	layOver(m_canvasFar[0], rows, much);
}

/// what lies over the canvas, as much of it as is said for three rows of the picture (0 = top, 1 = bottom)
void W3DPostProcess::layOver(const Target &what, const float *rows, const float *much)
{
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	pDev->SetRenderTarget(m_canvas.surface, m_canvasDepth);
	const D3DVIEWPORT8 whole = { 0, 0, (DWORD)m_canvas.width, (DWORD)m_canvas.height, 0.0f, 1.0f };
	pDev->SetViewport(&whole);
	quadStates();
	pDev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
	pDev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	pDev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	pDev->SetTexture(0, what.texture);
	pDev->SetTexture(1, nullptr);
	pDev->SetTextureStageState(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	pDev->SetTextureStageState(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	pDev->SetTextureStageState(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
	pDev->SetTextureStageState(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
	pDev->SetTextureStageState(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	pDev->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
	pDev->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	pDev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
	pDev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
	pDev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
	pDev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
	pDev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
	pDev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
	pDev->SetPixelShader(0);
	pDev->SetVertexShader(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
	const float x1 = m_canvas.width - 0.5f;
	PostQuadVertexC v[6];
	for (int i = 0; i < 3; ++i)
	{
		const DWORD c = D3DCOLOR_COLORVALUE(1.0f, 1.0f, 1.0f, much[i]);
		const float y = rows[i] * m_canvas.height - 0.5f;
		v[2 * i] = { -0.5f, y, 0.0f, 1.0f, c, 0.0f, rows[i] };
		v[2 * i + 1] = { x1, y, 0.0f, 1.0f, c, 1.0f, rows[i] };
	}
	pDev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 4, v, sizeof(PostQuadVertexC));
	pDev->SetTexture(0, nullptr);
	pDev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
	DX8Wrapper::Invalidate_Cached_Render_States();
}

bool W3DPostProcess::keepCanvas()
{
	if (!m_canvasOn || !m_canvasFull || !m_canvasKept.surface)
		return false;
	std::swap(m_canvas, m_canvasKept);		// it still holds the last picture, nothing was drawn on it yet
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	pDev->SetRenderTarget(m_canvas.surface, m_canvasDepth);
	const D3DVIEWPORT8 whole = { 0, 0, (DWORD)m_canvas.width, (DWORD)m_canvas.height, 0.0f, 1.0f };
	pDev->SetViewport(&whole);
	pDev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0xff000000, 1.0f, 0);
	return true;
}

void W3DPostProcess::fadeCanvas(float much)
{
	if (!m_canvasOn || !m_canvasKept.texture || much <= 0.0f)
		return;
	const float rows[3] = { 0.0f, 0.5f, 1.0f }, same[3] = { std::min(1.0f, much), std::min(1.0f, much), std::min(1.0f, much) };
	layOver(m_canvasKept, rows, same);
}

void W3DPostProcess::endCanvas(const int *part, const float *edges)
{
	if (!m_canvasOn)
		return;
	m_canvasOn = false;
	m_canvasFull = true;
	DX8Wrapper::Set_Canvas(0, 0);
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	const int width = TheDisplay->getWidth(), height = TheDisplay->getHeight();
	// the steps are smoothed while they are small; then a point of the screen lies between the points of the larger picture, so the filter takes the mean of them
	texel(m_canvas.width, m_canvas.height);
	const float plain[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	constant(4, plain);
	const float all[4] = { part ? (float)part[0] / width : 0.0f, part ? (float)part[1] / height : 0.0f, part ? (float)(part[0] + part[2]) / width : 1.0f, part ? (float)(part[1] + part[3]) / height : 1.0f };
	const float *in = edges ? edges : all;
	IDirect3DTexture8 *large[1] = { m_canvas.texture };
	const D3DVIEWPORT8 larger = { 0, 0, (DWORD)m_canvas.width, (DWORD)m_canvas.height, 0.0f, 1.0f };
	pDev->SetRenderTarget(m_canvasSoft.surface, nullptr);
	pDev->SetViewport(&larger);
	const float rimX = 4.0f / width, rimY = 4.0f / height;		// the filter below looks a little over the edge
	const float inAcross[2] = { std::max(0.0f, in[0] - rimX), std::min(1.0f, in[2] + rimX) }, inDown[2] = { std::max(0.0f, in[1] - rimY), std::min(1.0f, in[3] + rimY) };
	quad(PS_EDGES, m_canvas.width, m_canvas.height, large, 1, true, inAcross, false, inDown);
	pDev->SetRenderTarget(m_savedRenderTarget, m_savedDepthBuffer);
	texel(width, height);
	const float sharp[4] = { 0.18f, 0.0f, 0.0f, 0.0f };
	constant(4, sharp);
	IDirect3DTexture8 *t[1] = { m_canvasSoft.texture };
	const D3DVIEWPORT8 whole = { 0, 0, (DWORD)width, (DWORD)height, 0.0f, 1.0f };
	pDev->SetViewport(&whole);
	// the smoothed middle, and round it four strips of the picture as it was drawn
	const float strips[5][4] = { { in[0], in[1], in[2], in[3] }, { all[0], all[1], all[2], in[1] }, { all[0], in[3], all[2], all[3] }, { all[0], in[1], in[0], in[3] }, { in[2], in[1], all[2], in[3] } };
	for (int i = 0; i < 5; ++i)
	{
		const float across[2] = { strips[i][0], strips[i][2] }, down[2] = { strips[i][1], strips[i][3] };
		if (across[1] > across[0] && down[1] > down[0])
			quad(PS_EDGES, width, height, i ? large : t, 1, true, across, false, down);
	}
	pDev->SetViewport(&m_savedViewport);
	if (m_savedRenderTarget) { m_savedRenderTarget->Release(); m_savedRenderTarget = nullptr; }
	if (m_savedDepthBuffer) { m_savedDepthBuffer->Release(); m_savedDepthBuffer = nullptr; }
	DX8Wrapper::Invalidate_Cached_Render_States();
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

bool W3DPostProcess::beginSunMap(int map, bool clear, bool menu)
{
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	// the picture itself must be able to use the map: the depth texture comes with the first picture
	if (!pDev || !menu && (!m_ps[PS_SHADE] || !m_ps[PS_SUN] || !m_ps[PS_SUN_WET] || !m_sceneDepthTexture || !UALook_on(UALOOK_SUN)
		|| !TheGlobalData || !TheGlobalData->isEnablePostProcessing()))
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

bool W3DPostProcess::beginMachineMap()
{
	m_keptTarget = m_savedRenderTarget;
	m_keptDepth = m_savedDepthBuffer;
	m_keptViewport = m_savedViewport;
	m_savedRenderTarget = nullptr;
	m_savedDepthBuffer = nullptr;
	m_keptWide = m_keptHigh = 0;
	DX8Wrapper::Get_Canvas(m_keptWide, m_keptHigh);
	if (beginSunMap(SUN_MOVING, true, true))
	{
		DX8Wrapper::Set_Canvas(SUN_MAP, SUN_MAP);
		return true;
	}
	endMachineMap();
	return false;
}

void W3DPostProcess::endMachineMap()
{
	endSunMap();
	m_sunDrawn[SUN_MOVING] = false;		// a match draws its own
	m_savedRenderTarget = m_keptTarget;
	m_savedDepthBuffer = m_keptDepth;
	m_savedViewport = m_keptViewport;
	m_keptTarget = m_keptDepth = nullptr;
	DX8Wrapper::Set_Canvas(m_keptWide, m_keptHigh);
}

bool W3DPostProcess::useSunMap(int still, const SunView &view)
{
	m_haveSunMap = m_sunDrawn[still] && m_sunDrawn[SUN_MOVING] && view.width > 0.0f && view.height > 0.0f && view.depth > 0.0f;
	m_sunStill = still;
	m_sunView = view;
	return m_haveSunMap;
}

bool W3DPostProcess::beginWater()
{
	m_haveWater = false;
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	Target &to = m_target[RT_WATER];
	if (!pDev || !to.surface || !m_sceneDepthTexture || !m_ps[PS_MIRROR] || !m_ps[PS_MIRROR_RIVER] || !TheGlobalData || !TheGlobalData->isEnablePostProcessing())
		return false;
	if (!m_waterDepth && (FAILED(pDev->CreateDepthStencilSurface(to.width, to.height, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, &m_waterDepth)) || !m_waterDepth))
	{
		m_waterDepth = nullptr;
		return false;
	}
	if (m_savedRenderTarget) { m_savedRenderTarget->Release(); m_savedRenderTarget = nullptr; }
	if (m_savedDepthBuffer) { m_savedDepthBuffer->Release(); m_savedDepthBuffer = nullptr; }
	pDev->GetRenderTarget(&m_savedRenderTarget);
	pDev->GetDepthStencilSurface(&m_savedDepthBuffer);
	pDev->GetViewport(&m_savedViewport);
	if (!m_savedRenderTarget || FAILED(pDev->SetRenderTarget(to.surface, m_waterDepth)))
	{
		if (m_savedRenderTarget)
			pDev->SetRenderTarget(m_savedRenderTarget, m_savedDepthBuffer);
		endSunMap();
		return false;
	}
	D3DVIEWPORT8 vp = { 0, 0, (DWORD)to.width, (DWORD)to.height, 0.0f, 1.0f };
	pDev->SetViewport(&vp);
	pDev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
	pDev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0, 1.0f, 0);
	// the alpha says later where anything is: models must not write into it
	pDev->SetRenderState(D3DRS_COLORWRITEENABLE, 0x7);
	return true;
}

void W3DPostProcess::endWater()
{
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	if (!pDev || !m_savedRenderTarget)
		return;
	const Target &to = m_target[RT_WATER];
	D3DVIEWPORT8 vp = { 0, 0, (DWORD)to.width, (DWORD)to.height, 0.0f, 1.0f };
	pDev->SetViewport(&vp);
	// alpha 1 wherever something was drawn: there the depth is nearer than the farthest
	quadStates();
	pDev->SetRenderState(D3DRS_ZENABLE, TRUE);
	pDev->SetRenderState(D3DRS_ZFUNC, D3DCMP_GREATER);
	pDev->SetRenderState(D3DRS_COLORWRITEENABLE, 0x8);
	pDev->SetTexture(0, nullptr);
	pDev->SetTexture(1, nullptr);
	pDev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
	pDev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
	pDev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
	pDev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
	pDev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
	pDev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
	pDev->SetPixelShader(0);
	pDev->SetVertexShader(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
	const float x1 = (float)to.width - 0.5f, y1 = (float)to.height - 0.5f;
	const struct { float x, y, z, rhw; DWORD colour; } v[4] = {
		{ -0.5f, -0.5f, 1.0f, 1.0f, 0xffffffff }, { x1, -0.5f, 1.0f, 1.0f, 0xffffffff }, { -0.5f, y1, 1.0f, 1.0f, 0xffffffff }, { x1, y1, 1.0f, 1.0f, 0xffffffff } };
	pDev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(v[0]));
	pDev->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	pDev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
	pDev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
	endSunMap();
	m_haveWater = true;
}

/// the world under a sun: writes RT_LIT. FALSE: nothing was done and the plain picture has to be used
// the light of the street lamps in the damp air: a soft cone under every one of them
/// UA build: the shape of a puff of flame and the colours of the heat, made once
bool W3DPostProcess::makeFlames()
{
	if (m_puff && m_heat)
		return true;
	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	enum { SIZE = 128, STEPS = 256, CELLS = 5 };
	D3DLOCKED_RECT r;
	if (!m_puff)
	{
		if (FAILED(pDev->CreateTexture(SIZE, SIZE, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &m_puff)) || !m_puff)
		{
			m_puff = nullptr;
			return false;
		}
		std::vector<float> value(SIZE * SIZE);
		for (int y = 0; y < SIZE; ++y)
			for (int x = 0; x < SIZE; ++x)
			{
				float n[2] = { 0.0f, 0.0f };
				for (int kind = 0; kind < 2; ++kind)
					for (int octave = 0; octave < 4; ++octave)
					{
						const float px = (float)x * (CELLS << octave) / SIZE, py = (float)y * (CELLS << octave) / SIZE;
						const int ix = (int)px, iy = (int)py;
						float fx = px - ix, fy = py - iy, corner[4];
						fx = fx * fx * (3.0f - 2.0f * fx);
						fy = fy * fy * (3.0f - 2.0f * fy);
						for (int c = 0; c < 4; ++c)
						{
							unsigned int h = (unsigned int)(ix + (c & 1)) * 374761393u + (unsigned int)(iy + (c >> 1)) * 668265263u + (unsigned int)(kind * 8 + octave + 3) * 2246822519u;
							h = (h ^ (h >> 13)) * 1274126177u;
							corner[c] = ((h ^ (h >> 16)) & 0xffff) / 65535.0f;
						}
						const float a = corner[0] + (corner[1] - corner[0]) * fx, b = corner[2] + (corner[3] - corner[2]) * fx;
						n[kind] += (a + (b - a) * fy) * (0.533f / (1 << octave));
					}
				const float u = (x + 0.5f) / SIZE * 2.0f - 1.0f, v = (y + 0.5f) / SIZE * 2.0f - 1.0f, away = sqrtf(u * u + v * v);
				const float body = std::min(1.0f, std::max(0.0f, (0.92f - away + (n[0] - 0.5f) * 0.9f) * 1.7f)) * std::min(1.0f, std::max(0.0f, (1.0f - away) * 6.0f));
				value[y * SIZE + x] = powf(body, 1.4f) * std::min(1.0f, 0.35f + 1.1f * n[1]);
			}
		int size = SIZE;
		for (unsigned int level = 0; level < m_puff->GetLevelCount(); ++level)
		{
			if (FAILED(m_puff->LockRect(level, &r, nullptr, 0)))
				break;
			for (int y = 0; y < size; ++y)
				for (int x = 0; x < size; ++x)
					((DWORD *)((char *)r.pBits + y * r.Pitch))[x] = 0x01010101u * (DWORD)(value[y * size + x] * 255.0f + 0.5f);
			m_puff->UnlockRect(level);
			const int half = std::max(1, size / 2);
			if (size > 1)
				for (int y = 0; y < half; ++y)
					for (int x = 0; x < half; ++x)
						value[y * half + x] = (value[y * 2 * size + x * 2] + value[y * 2 * size + x * 2 + 1] + value[(y * 2 + 1) * size + x * 2] + value[(y * 2 + 1) * size + x * 2 + 1]) * 0.25f;
			size = half;
		}
	}
	if (FAILED(pDev->CreateTexture(STEPS, 1, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &m_heat)) || !m_heat || FAILED(m_heat->LockRect(0, &r, nullptr, 0)))
	{
		if (m_heat) { m_heat->Release(); m_heat = nullptr; }
		return false;
	}
	// how hot, colour, how much of what is behind it it covers. The colours are multiplied already: at the edges flames are only light
	static const float RAMP[7][5] = {
		{ 0.00f, 0.30f, 0.05f, 0.01f, 0.00f }, { 0.12f, 0.62f, 0.13f, 0.02f, 0.10f }, { 0.35f, 0.92f, 0.27f, 0.03f, 0.44f }, { 0.75f, 1.00f, 0.44f, 0.07f, 0.80f },
		{ 1.25f, 1.00f, 0.64f, 0.16f, 0.94f }, { 1.90f, 1.00f, 0.80f, 0.36f, 0.98f }, { 2.80f, 1.00f, 0.94f, 0.70f, 1.00f } };
	for (int i = 0; i < STEPS; ++i)
	{
		const float hot = i * 2.8f / (STEPS - 1);
		int n = 0;
		while (n < 5 && hot > RAMP[n + 1][0])
			++n;
		const float k = std::min(1.0f, (hot - RAMP[n][0]) / (RAMP[n + 1][0] - RAMP[n][0]));
		float c[4];
		for (int j = 0; j < 4; ++j)
			c[j] = RAMP[n][j + 1] + (RAMP[n + 1][j + 1] - RAMP[n][j + 1]) * k;
		((DWORD *)r.pBits)[i] = D3DCOLOR_COLORVALUE(c[0] * c[3], c[1] * c[3], c[2] * c[3], c[3] * (0.62f + 0.36f * c[3]));
	}
	m_heat->UnlockRect(0);
	return true;
}

void W3DPostProcess::setFlames(const Flame *places, int count)
{
	m_flameCount = std::min(std::max(0, count), (int)MAX_FLAMES);
	if (m_flameCount > 0)
		memcpy(m_flames, places, m_flameCount * sizeof(Flame));
}

/// Flames that lie on what burns. Every place gives off puffs, whose way follows from the time alone, so nothing has to be kept. First only their heat is
/// added up, half size; then the sum gets its colour, or many flames in one place would burn out to white.
void W3DPostProcess::drawFlames(Target &to)
{
	const int count = m_flameCount;
	m_flameCount = 0;
	if (count <= 0 || !m_haveSky || !m_haveCamera || !m_sceneDepthTexture || !m_ps[PS_FLAME] || !m_ps[PS_FLAMES] || !makeNoise() || !makeFlames())
		return;
	const Sky &k = m_sky;
	struct Corner { float x, y, z, rhw; DWORD colour; float u0, v0, u1, v1; };
	static std::vector<Corner> corners;
	struct Batch { int first, count; float side, up, away; unsigned int seed; };
	static std::vector<Batch> batches;
	corners.clear();
	batches.clear();

	const auto seen = [&](const float *p, float *q) {
		const float d[3] = { p[0] - k.eye[0], p[1] - k.eye[1], p[2] - k.eye[2] };
		q[0] = d[0] * k.right[0] + d[1] * k.right[1] + d[2] * k.right[2];
		q[1] = d[0] * k.up[0] + d[1] * k.up[1] + d[2] * k.up[2];
		q[2] = d[0] * k.away[0] + d[1] * k.away[1] + d[2] * k.away[2];
	};
	const auto part = [](unsigned int a, unsigned int b) {
		unsigned int h = a * 374761393u + b * 668265263u + 0x9e3779b9u;
		h = (h ^ (h >> 13)) * 1274126177u;
		return ((h ^ (h >> 16)) & 0xffff) / 65536.0f;
	};

	// far away a few larger puffs do, and the whole battle has no more than so many
	static int puffs[MAX_FLAMES];
	static float at[MAX_FLAMES][3];
	int all = 0;
	for (int i = 0; i < count; ++i)
	{
		seen(m_flames[i].at, at[i]);
		const float z = at[i][2], u = (at[i][0] / std::max(1.0f, z) - m_viewMoveX) / m_viewScaleX, v = (at[i][1] / std::max(1.0f, z) - m_viewMoveY) / m_viewScaleY;
		puffs[i] = z < 40.0f || u < -0.1f || u > 1.1f || v < -0.1f || v > 1.3f || m_flames[i].power <= 0.02f ? 0 : (int)(13.0f * std::min(1.0f, std::max(0.35f, 520.0f / z)) + 0.5f);
		all += puffs[i];
	}
	if (all == 0)
		return;
	const float fewer = std::min(1.0f, (float)MAX_PUFFS / all);

	float left = 1.0f, right = 0.0f, top = 1.0f, bottom = 0.0f;
	Target &heat = m_target[RT_SUN_TMP];
	for (int i = 0; i < count; ++i)
	{
		const Flame &f = m_flames[i];
		const int n = puffs[i] ? std::max(2, (int)(puffs[i] * fewer)) : 0;
		if (n == 0)
			continue;
		if (batches.empty() || i == 0 || f.thing != m_flames[i - 1].thing)
			batches.push_back({ (int)corners.size(), 0, at[i][0], at[i][1], at[i][2], (unsigned int)f.thing });
		const float hot = f.power * powf(13.0f / n, 0.75f) * 0.15f, larger = powf(13.0f / n, 0.25f);
		for (int j = 0; j < n; ++j)
		{
			const float life = 0.55f + 0.38f * part(f.seed + j, 1), turns = k.seconds / life + part(f.seed + j, 2);
			const unsigned int born = f.seed + j * 7919u + (unsigned int)(int)turns * 104729u;
			const float t = turns - floorf(turns), way = 6.2832f * part(born, 3), out = sqrtf(part(born, 4)) * f.wide;
			const float rise = f.high * (0.75f + 0.5f * part(born, 5)) * powf(t, 1.6f), age = t * life;
			// the wind leans them, and a thing that moves leaves them behind
			const float lean = 0.26f * rise, stray = (part(born, 6) - 0.5f) * 0.5f * rise;
			const float p[3] = { f.at[0] + cosf(way) * out + lean * 0.90f + stray * k.right[0] - f.move[0] * age,
			                     f.at[1] + sinf(way) * out + lean * 0.45f + stray * k.right[1] - f.move[1] * age,
			                     f.at[2] + rise - f.move[2] * age };
			float q[3];
			seen(p, q);
			if (q[2] < 40.0f)
				continue;
			const float size = (1.35f + 0.65f * part(born, 7)) * (f.wide + 0.9f) * larger * (0.72f + 0.45f * std::min(1.0f, t * 4.0f)) * (1.0f - 0.62f * powf(t, 1.5f));
			const float half = size * 0.43f, low = size * 0.62f, high = size * 0.88f;
			const float power = hot * std::min(1.0f, t * 9.0f) * powf(1.0f - t, 0.8f);
			// a little closer to the eye than they are, or half of each would be inside what burns
			const float away = std::max(40.0f, q[2] - 2.0f - 0.4f * size), sixteenth = std::min(255.0f, floorf(away / 16.0f));
			const DWORD colour = D3DCOLOR_COLORVALUE(sixteenth / 255.0f, std::min(1.0f, (away - sixteenth * 16.0f) / 16.0f), 0.0f, std::min(1.0f, power));
			const float turn = (part(born, 8) - 0.5f) * 1.6f, c = cosf(turn), s = sinf(turn), flip = born & 1 ? 1.0f : -1.0f;
			Corner v[4];
			for (int e = 0; e < 4; ++e)
			{
				const float a = e & 1 ? 1.0f : -1.0f, b = e & 2 ? -1.0f : 1.0f;
				const float u = ((q[0] + a * half) / q[2] - m_viewMoveX) / m_viewScaleX, w = ((q[1] + (b > 0.0f ? high : -low)) / q[2] - m_viewMoveY) / m_viewScaleY;
				v[e] = { u * heat.width - 0.5f, w * heat.height - 0.5f, 0.0f, 1.0f, colour, 0.5f + 0.5f * flip * (a * c - b * s) * 0.92f, 0.5f - 0.5f * (a * s + b * c) * 0.92f, u, w };
				left = std::min(left, u); right = std::max(right, u);
				top = std::min(top, w); bottom = std::max(bottom, w);
			}
			static const int ORDER[6] = { 0, 1, 2, 2, 1, 3 };
			for (int e : ORDER)
				corners.push_back(v[e]);
			batches.back().count += 2;
		}
	}
	left = std::max(0.0f, left - 0.004f); right = std::min(1.0f, right + 0.004f);
	top = std::max(0.0f, top - 0.004f); bottom = std::min(1.0f, bottom + 0.004f);
	if (corners.empty() || left >= right || top >= bottom)
		return;

	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	fill(heat, 0xff000000);
	D3DVIEWPORT8 vp = { 0, 0, (DWORD)heat.width, (DWORD)heat.height, 0.0f, 1.0f };
	pDev->SetViewport(&vp);
	const auto bind = [&](int i, IDirect3DTexture8 *texture, bool repeat, bool smooth, bool mips) {
		pDev->SetTexture(i, texture);
		pDev->SetTextureStageState(i, D3DTSS_ADDRESSU, repeat ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
		pDev->SetTextureStageState(i, D3DTSS_ADDRESSV, repeat ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
		pDev->SetTextureStageState(i, D3DTSS_MINFILTER, smooth ? D3DTEXF_LINEAR : D3DTEXF_POINT);
		pDev->SetTextureStageState(i, D3DTSS_MAGFILTER, smooth ? D3DTEXF_LINEAR : D3DTEXF_POINT);
		pDev->SetTextureStageState(i, D3DTSS_MIPFILTER, mips ? D3DTEXF_LINEAR : D3DTEXF_NONE);
		pDev->SetTextureStageState(i, D3DTSS_TEXCOORDINDEX, i);
		pDev->SetTextureStageState(i, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	};
	bind(0, m_puff, false, true, true);
	bind(1, m_sceneDepthTexture, false, false, false);
	bind(2, m_noise, true, true, true);
	quadStates();
	pDev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
	pDev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
	pDev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
	pDev->SetRenderState(D3DRS_COLORWRITEENABLE, 0x7);
	pDev->SetPixelShader(m_ps[PS_FLAME]);
	pDev->SetVertexShader(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX2);
	const float c0[4] = { m_depthA, m_depthB, 0.0f, 0.0f };
	constant(0, c0);
	for (const Batch &b : batches)
	{
		if (b.count == 0)
			continue;
		const float c2[4] = { m_viewScaleX * b.away, m_viewScaleY * b.away, m_viewMoveX * b.away - b.side, m_viewMoveY * b.away - b.up };
		const float c3[4] = { -fmodf(k.seconds * 0.55f, 1.0f), -fmodf(k.seconds * 0.95f, 1.0f), 0.28f, part(b.seed, 9) };
		constant(2, c2); constant(3, c3);
		pDev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, b.count, &corners[b.first], sizeof(Corner));
	}

	// the colours, only where something burns
	pDev->SetRenderTarget(to.surface, nullptr);
	vp = { 0, 0, (DWORD)to.width, (DWORD)to.height, 0.0f, 1.0f };
	pDev->SetViewport(&vp);
	const bool smoke = m_haveCover && &to != &m_target[RT_SCENE];
	const float c4[4] = { smoke ? 0.40f : 0.0f, 0.0f, 0.0f, 0.0f };
	constant(4, c4);
	// the noise is as large as if it stood where the middle of the picture does; every tongue is about a quarter of a tank wide
	const float distance = std::max(200.0f, k.middle), units = m_viewScaleX * distance;
	const float c2[4] = { units / 26.0f, m_viewScaleY * distance / 44.0f, 0.0f, 0.0f };
	const float c3[4] = { -fmodf(k.seconds * 0.60f, 1.0f), -fmodf(k.seconds * 1.05f, 1.0f), 3.2f / units, 3.6f / (m_viewScaleY * distance) };
	constant(2, c2); constant(3, c3);
	bind(3, m_noise, true, true, true);
	bind(0, heat.texture, false, true, false);
	bind(1, m_heat, false, true, false);
	bind(2, smoke ? m_target[RT_SCENE].texture : m_puff, false, true, false);
	pDev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	pDev->SetPixelShader(m_ps[PS_FLAMES]);
	pDev->SetVertexShader(D3DFVF_XYZRHW | D3DFVF_TEX1);
	const float x0 = left * to.width - 0.5f, x1 = right * to.width - 0.5f, y0 = top * to.height - 0.5f, y1 = bottom * to.height - 0.5f;
	const PostQuadVertex1 v[4] = { { x0, y0, 0.0f, 1.0f, left, top }, { x1, y0, 0.0f, 1.0f, right, top }, { x0, y1, 0.0f, 1.0f, left, bottom }, { x1, y1, 0.0f, 1.0f, right, bottom } };
	pDev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(PostQuadVertex1));

	pDev->SetPixelShader(0);
	for (int i = 0; i < 4; ++i)
		pDev->SetTexture(i, nullptr);
	pDev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
	pDev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
}

void W3DPostProcess::setPlumes(const Plume *plumes, int count)
{
	m_plumeCount = std::min(std::max(0, count), (int)MAX_PLUMES);
	if (m_plumeCount > 0)
		memcpy(m_plumes, plumes, m_plumeCount * sizeof(Plume));
}

/// Tall thin smoke over wrecks: puffs that rise, widen and lean with the wind. Half size first, then once over the picture.
void W3DPostProcess::drawPlumes(Target &to)
{
	const int count = m_plumeCount;
	m_plumeCount = 0;
	if (count <= 0 || !m_haveSky || !m_haveCamera || !m_sceneDepthTexture || !m_ps[PS_PLUME] || !m_ps[PS_PLUMES] || !makeNoise() || !makeFlames())
		return;
	const Sky &k = m_sky;
	struct Corner { float x, y, z, rhw; DWORD colour; float u0, v0, u1, v1; };
	static std::vector<Corner> corners;
	struct Batch { int first, count; float side, up, away, age; unsigned int seed; };
	static std::vector<Batch> batches;
	corners.clear();
	batches.clear();
	const auto seen = [&](const float *p, float *q) {
		const float d[3] = { p[0] - k.eye[0], p[1] - k.eye[1], p[2] - k.eye[2] };
		q[0] = d[0] * k.right[0] + d[1] * k.right[1] + d[2] * k.right[2];
		q[1] = d[0] * k.up[0] + d[1] * k.up[1] + d[2] * k.up[2];
		q[2] = d[0] * k.away[0] + d[1] * k.away[1] + d[2] * k.away[2];
	};
	const auto part = [](unsigned int a, unsigned int b) {
		unsigned int h = a * 374761393u + b * 668265263u + 0x9e3779b9u;
		h = (h ^ (h >> 13)) * 1274126177u;
		return ((h ^ (h >> 16)) & 0xffff) / 65536.0f;
	};
	const auto smooth = [](float a, float b, float x) {
		const float t = std::min(1.0f, std::max(0.0f, (x - a) / (b - a)));
		return t * t * (3.0f - 2.0f * t);
	};

	// the farthest first
	static float at[MAX_PLUMES][3];
	static int order[MAX_PLUMES];
	for (int i = 0; i < count; ++i)
	{
		seen(m_plumes[i].at, at[i]);
		order[i] = i;
	}
	std::sort(order, order + count, [&](int a, int b) { return at[a][2] > at[b][2]; });

	const float dull = std::max(k.mood.rain, k.mood.cloudy), wind = 0.30f + 0.34f * dull;
	const float LIFE = 9.0f;
	float left = 1.0f, right = 0.0f, top = 1.0f, bottom = 0.0f;
	Target &half = m_target[RT_SUN_TMP];
	for (int o = 0; o < count; ++o)
	{
		const Plume &f = m_plumes[order[o]];
		const float *foot = at[order[o]];
		if (foot[2] < 60.0f || f.shown <= 0.01f)
			continue;
		const float high = 200.0f * powf(f.size, 0.6f);
		const int n = std::max(14, (int)(30.0f * std::min(1.0f, 620.0f / foot[2]) + 0.5f));
		batches.push_back({ (int)corners.size(), 0, foot[0], foot[1], foot[2], f.age, f.seed });
		// the oldest puffs are the highest and nearest to the eye: they come last
		const float turns = f.age / LIFE * n;
		const int newest = (int)floorf(turns);
		for (int j = 0; j < n; ++j)
		{
			const int which = newest - j;
			const float t = (turns - which) / n, born = which * LIFE / n;
			if (t >= 1.0f || born < 0.0f || born > f.lasts)
				continue;
			const unsigned int seed = f.seed + (unsigned int)which * 104729u;
			const float strong = smooth(-1.0f, 3.5f, born) * (1.0f - smooth(f.lasts * 0.62f, f.lasts, born));
			if (strong <= 0.01f)
				continue;
			// a wreck that burns out sends its smoke less high
			const float rise = high * (0.55f + 0.45f * strong) * powf(t, 0.86f);
			const float stray = 3.0f + 20.0f * t, sway = sinf(f.age * 0.35f - t * 5.0f + (float)(f.seed & 63)) * 13.0f * t;
			const float lean = wind * rise * (0.55f + 0.75f * t);
			const float p[3] = { f.at[0] + lean * 0.90f - sway * 0.45f + (part(seed, 1) - 0.5f) * stray * f.size,
			                     f.at[1] + lean * 0.45f + sway * 0.90f + (part(seed, 2) - 0.5f) * stray * f.size,
			                     f.at[2] + 3.0f + rise };
			float q[3];
			seen(p, q);
			if (q[2] < 60.0f)
				continue;
			const float size = (5.0f + 23.0f * powf(t, 0.75f)) * (0.85f + 0.3f * part(seed, 3)) * powf(f.size, 0.7f);
			// thick at the foot, gone at the top; and nothing hangs right before the eye when the camera is low
			const float thick = 0.80f * strong * f.shown * smooth(0.0f, 0.05f, t) * powf(1.0f - t, 0.85f) * smooth(90.0f, 230.0f, q[2]);
			if (thick < 0.008f)
				continue;
			const float glow = smooth(0.16f, 0.0f, t) * (1.0f - smooth(9.0f, 14.0f, f.age)) * 0.5f;
			const float light = f.light * 0.5f * (0.72f + 0.28f * t);
			const float away = std::max(60.0f, q[2] - 0.35f * size), sixteenth = std::min(255.0f, floorf(away / 16.0f));
			const DWORD colour = D3DCOLOR_COLORVALUE(sixteenth / 255.0f, std::min(1.0f, (away - sixteenth * 16.0f) / 16.0f), glow > 0.02f ? 0.5f + glow : light, std::min(1.0f, thick));
			const float wider = 0.90f + 0.25f * part(seed, 4), pick = 0.42f + 0.08f * part(seed, 5);
			Corner v[4];
			for (int e = 0; e < 4; ++e)
			{
				const float a = e & 1 ? 1.0f : -1.0f, b = e & 2 ? -1.0f : 1.0f;
				const float u = ((q[0] + a * size * wider) / q[2] - m_viewMoveX) / m_viewScaleX, w = ((q[1] + b * size) / q[2] - m_viewMoveY) / m_viewScaleY;
				v[e] = { u * half.width - 0.5f, w * half.height - 0.5f, 0.0f, 1.0f, colour, 0.5f + a * pick, 0.5f - b * pick, u, w };
				left = std::min(left, u); right = std::max(right, u);
				top = std::min(top, w); bottom = std::max(bottom, w);
			}
			static const int ORDER[6] = { 0, 1, 2, 2, 1, 3 };
			for (int e : ORDER)
				corners.push_back(v[e]);
			batches.back().count += 2;
		}
	}
	left = std::max(0.0f, left - 0.006f); right = std::min(1.0f, right + 0.006f);
	top = std::max(0.0f, top - 0.006f); bottom = std::min(1.0f, bottom + 0.006f);
	if (corners.empty() || left >= right || top >= bottom)
		return;

	LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
	fill(half, 0x00000000);
	D3DVIEWPORT8 vp = { 0, 0, (DWORD)half.width, (DWORD)half.height, 0.0f, 1.0f };
	pDev->SetViewport(&vp);
	const auto bind = [&](int i, IDirect3DTexture8 *texture, bool repeat, bool soft, bool mips) {
		pDev->SetTexture(i, texture);
		pDev->SetTextureStageState(i, D3DTSS_ADDRESSU, repeat ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
		pDev->SetTextureStageState(i, D3DTSS_ADDRESSV, repeat ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
		pDev->SetTextureStageState(i, D3DTSS_MINFILTER, soft ? D3DTEXF_LINEAR : D3DTEXF_POINT);
		pDev->SetTextureStageState(i, D3DTSS_MAGFILTER, soft ? D3DTEXF_LINEAR : D3DTEXF_POINT);
		pDev->SetTextureStageState(i, D3DTSS_MIPFILTER, mips ? D3DTEXF_LINEAR : D3DTEXF_NONE);
		pDev->SetTextureStageState(i, D3DTSS_TEXCOORDINDEX, i);
		pDev->SetTextureStageState(i, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	};
	bind(0, m_puff, false, true, true);
	bind(1, m_sceneDepthTexture, false, false, false);
	bind(2, m_noise, true, true, true);
	quadStates();
	pDev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
	pDev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
	pDev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	pDev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
	pDev->SetPixelShader(m_ps[PS_PLUME]);
	pDev->SetVertexShader(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX2);
	const float c0[4] = { m_depthA, m_depthB, 0.0f, 0.0f };
	// the side towards the sun, as the camera sees it; never quite from behind, or all of it would be flat
	float sx = k.sun[0] * k.right[0] + k.sun[1] * k.right[1] + k.sun[2] * k.right[2], sy = k.sun[0] * k.up[0] + k.sun[1] * k.up[1] + k.sun[2] * k.up[2];
	const float length = std::max(0.05f, sqrtf(sx * sx + sy * sy));
	const float c4[4] = { sx / length * 0.085f, -sy / length * 0.085f, 2.6f, 0.0f };
	const float night = k.mood.night, warm = std::max(k.mood.gold, k.mood.dusk) * (1.0f - night), day = 1.0f - 0.74f * night, flat = 1.0f - 0.30f * dull;
	const float c5[4] = { (0.36f + 0.10f * warm) * day * flat, (0.335f - 0.03f * warm) * day * flat, (0.31f - 0.10f * warm + 0.12f * night) * day * flat, 0.0f };
	const float c6[4] = { 0.050f * day, 0.052f * day, 0.062f * day, 0.0f };
	constant(0, c0); constant(4, c4); constant(5, c5); constant(6, c6);
	for (const Batch &b : batches)
	{
		if (b.count == 0)
			continue;
		const float c2[4] = { m_viewScaleX * b.away, m_viewScaleY * b.away, m_viewMoveX * b.away - b.side, m_viewMoveY * b.away - b.up };
		const float c3[4] = { -fmodf(b.age * 0.27f, 1.0f), -fmodf(b.age * 0.60f, 1.0f), 0.10f, part(b.seed, 9) };
		constant(2, c2); constant(3, c3);
		pDev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, b.count, &corners[b.first], sizeof(Corner));
	}

	pDev->SetRenderTarget(to.surface, nullptr);
	vp = { 0, 0, (DWORD)to.width, (DWORD)to.height, 0.0f, 1.0f };
	pDev->SetViewport(&vp);
	const float distance = std::max(200.0f, k.middle), wide = m_viewScaleX * distance, tall = m_viewScaleY * distance;
	const float c2[4] = { wide / 34.0f, tall / 34.0f, 0.0f, 0.0f };
	const float c3[4] = { 0.0f, -fmodf(batches[0].age * 0.45f, 1.0f), 5.0f / wide, 5.0f / tall };
	constant(2, c2); constant(3, c3);
	bind(0, half.texture, false, true, false);
	bind(1, m_noise, true, true, true);
	pDev->SetRenderState(D3DRS_COLORWRITEENABLE, 0x7);
	pDev->SetPixelShader(m_ps[PS_PLUMES]);
	pDev->SetVertexShader(D3DFVF_XYZRHW | D3DFVF_TEX1);
	const float x0 = left * to.width - 0.5f, x1 = right * to.width - 0.5f, y0 = top * to.height - 0.5f, y1 = bottom * to.height - 0.5f;
	const PostQuadVertex1 v[4] = { { x0, y0, 0.0f, 1.0f, left, top }, { x1, y0, 0.0f, 1.0f, right, top }, { x0, y1, 0.0f, 1.0f, left, bottom }, { x1, y1, 0.0f, 1.0f, right, bottom } };
	pDev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(PostQuadVertex1));

	pDev->SetPixelShader(0);
	for (int i = 0; i < 3; ++i)
		pDev->SetTexture(i, nullptr);
	pDev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
	pDev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
}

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

	Target &sun = m_target[RT_SUN], &sunTmp = m_target[RT_SUN_TMP], &shade = m_target[RT_SHADE], &soft = m_target[RT_SOFT], &mean = m_target[RT_MEAN], &hangs = m_target[RT_AIR];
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
	const float c7[4] = { k.water + 10.0f, k.mist + 0.9f, airOn ? look.clouds : 0.0f, wet };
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
		pass(shade, PS_SHADE, m_sceneDepthTexture, false, m_sunDepth[SUN_MOVING], m_sunDepth[m_sunStill]);
		constant(3, c3); constant(4, c4); constant(5, c5); constant(6, c6);
	}
	else
		fill(shade, 0x00ffccff);	// green: as level land
	if (m_show == 3)
	{
		const float plain[4] = {};
		constant(0, plain);
		pass(m_target[RT_FINAL], PS_SHOW, shade.texture, false);
		constant(0, c0);
	}
	const float c2[4] = { k.glitter[0], k.glitter[1], mapScale, mapMove };
	constant(2, c2);
	pass(sun, puddles ? PS_SUN_WET : PS_SUN, m_sceneDepthTexture, false, m_noise, heights, air ? marks : nullptr, m_givenShade ? m_givenShade : shade.texture, puddles ? UARuts_texture() : nullptr);
	// twice, first with wide steps: among leaves the light of single pixels goes, that of whole boughs stays
	for (int step = 2; step > 0; --step)
	{
		const float across[4] = { step / (float)sun.width, 0.0f, 1.0f, 0.0f }, down[4] = { 0.0f, step / (float)sun.height, 1.0f, 0.0f };
		constant(2, across);
		pass(sunTmp, PS_SMEAR, sun.texture, true, m_sceneDepthTexture);
		constant(2, down);
		pass(sun, PS_SMEAR, sunTmp.texture, true, m_sceneDepthTexture);
	}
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
		const float fog[4] = { look.fog[0], look.fog[1], look.fog[2], k.mist };
		constant(6, haze); constant(7, fog);
		// wet ground steams a little when the rain is over
		m_vertex[0] = std::max(look.fogThick, 0.16f * m_wet * (1.0f - rain)) * (0.55f + 0.45f * airy);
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
	const bool mirror = puddles || (river && m_haveWater);
	if (mirror)
	{
		const float grey = 1.0f - 0.60f * night - 0.06f * rain * (1.0f - night);
		const float water[4] = { 0.34f * grey, 0.38f * grey, 0.43f * grey, river ? look.mirror : 0.0f };
		const float light[4] = { k.water + 10.0f, look.glints * wet, std::max(0.74f, k.glitter[2]), m_haveWater ? 1.0f : 0.0f };	// on the ground nearer than on the river, or they would leave the picture at the top
		constant(6, water); constant(7, light);
		if (!puddles)
			fill(m_target[RT_MIRROR], 0);
		Target &to = m_target[RT_MIRROR];
		LPDIRECT3DDEVICE8 pDev = DX8Wrapper::_Get_D3D_Device8();
		pDev->SetRenderTarget(to.surface, nullptr);
		D3DVIEWPORT8 vp = { 0, 0, (DWORD)to.width, (DWORD)to.height, 0.0f, 1.0f };
		pDev->SetViewport(&vp);
		IDirect3DTexture8 *t[5] = { m_sceneDepthTexture, m_noise, m_target[RT_SCENE].texture, sun.texture, m_haveWater ? m_target[RT_WATER].texture : hangs.texture };
		quad(puddles ? PS_MIRROR : PS_MIRROR_RIVER, to.width, to.height, t, 5, false, puddles ? nullptr : k.river);
	}

	// all of it on the picture
	{
		float sx = toSun[0], sy = -toSun[1];
		const float length = sqrtf(sx * sx + sy * sy);
		if (length > 0.001f) { sx /= length; sy /= length; }
		const float l2[4] = { 1.0f / m_sceneWidth, 1.0f / m_sceneHeight, sunOn ? 0.80f : 0.0f, sunOn ? 0.20f : 0.0f };
		const float l3[4] = { sx / m_sceneWidth, sy / m_sceneHeight, 0.0f, sunOn ? 0.12f : 0.0f };
		const float l4[4] = { sunOn ? look.beam[0] * m_between[0] : 1.0f, sunOn ? look.beam[1] * m_between[1] : 1.0f, sunOn ? look.beam[2] * m_between[2] : 1.0f, 0.92f };	// sunlight, colourfulness
		const float l5[4] = { look.shade[0] * m_between[0], look.shade[1] * m_between[1], look.shade[2] * m_between[2], look.lift };		// in the shadow
		const float low = std::min(1.0f, std::max(0.0f, (look.beam[0] / look.beam[2] - 1.65f) / 0.45f));		// how golden the sun is
		const float l7[4] = { wet, 0.66f + 0.14f * std::max(night, 0.15f * rain), 0.30f + 0.38f * night, sunOn ? 0.32f * low * (1.0f - night) : 0.0f };	// at night no sky shines in it, and dark earth would be a black stain
		// vehicles and soldiers keep the colour of their paint: the light for the pale autumn land would bleach it
		const float plain = 0.30f * l4[0] + 0.59f * l4[1] + 0.11f * l4[2];
		const float l6[4] = { sunOn && m_haveSunMap && !m_givenShade ? (1.0f - night) * UALook_hull() : 0.0f, 0.72f * (plain + (l4[0] - plain) * 0.32f), 0.728f * (plain + (l4[1] - plain) * 0.36f), 0.72f * (plain + (l4[2] - plain) * 0.45f) };
		constant(2, l2); constant(3, l3); constant(4, l4); constant(5, l5); constant(6, l6); constant(7, l7);
		pass(m_target[RT_LIT], puddles ? PS_LIT_WET : mirror ? PS_LIT_RIVER : PS_LIT, m_target[RT_SCENE].texture, true, sun.texture, mean.texture,
		     mirror ? m_target[RT_MIRROR].texture : nullptr, hangs.texture, shade.texture);
	}

	// white water: a pass of its own, for in rain the shader of the mirror is full
	if (river && m_ps[PS_FOAM])
	{
		const float light = (1.0f - 0.74f * night) * (1.0f - 0.16f * rain * (1.0f - night));
		const float white[4] = { 0.70f * light, 0.72f * light, 0.72f * light, 0.58f }, at[4] = { k.water + 10.0f, 0.0f, k.upRiver[0], k.upRiver[1] };
		constant(1, c1); constant(3, c3); constant(4, c4); constant(5, c5); constant(6, white); constant(7, at);
		Target &to = m_target[RT_LIT];
		IDirect3DTexture8 *t[5] = { m_sceneDepthTexture, m_noise, sun.texture, hangs.texture, mean.texture };
		quad(PS_FOAM, to.width, to.height, t, 5, false, k.river, true);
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
void W3DPostProcess::quad(int shader, int width, int height, IDirect3DTexture8 **textures, int count, bool smooth, const float *part, bool blend, const float *rows)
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
	if (blend)
	{
		pDev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
		pDev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
		pDev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	}

	// half a pixel back: Direct3D 9 pixel centres are on whole numbers
	const float left = part ? part[0] : 0.0f, right = part ? part[1] : 1.0f, top = rows ? rows[0] : 0.0f, bottom = rows ? rows[1] : 1.0f;
	const float x0 = left * width - 0.5f, x1 = right * width - 0.5f, y0 = top * height - 0.5f, y1 = bottom * height - 0.5f;
	const DWORD colour = D3DCOLOR_COLORVALUE(m_vertex[0], m_vertex[1], m_vertex[2], m_vertex[3]);
	PostQuadVertexC v[4] = {
		{ x0, y0, 0.0f, 1.0f, colour, left, top },
		{ x1, y0, 0.0f, 1.0f, colour, right, top },
		{ x0, y1, 0.0f, 1.0f, colour, left, bottom },
		{ x1, y1, 0.0f, 1.0f, colour, right, bottom }
	};
	pDev->SetPixelShader(m_ps[shader]);
	pDev->SetVertexShader(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
	pDev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(PostQuadVertexC));
	pDev->SetPixelShader(0);
	for (int i = 0; i < used; ++i)
		pDev->SetTexture(i, nullptr);
}
