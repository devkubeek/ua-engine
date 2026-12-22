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

// FILE: W3DPostProcess.h /////////////////////////////////////////////////////
// GeneralsX @feature fbraz3 08/10/2026 Post-processing pipeline manager for GeneralsX:
//              Offscreen scene color target management, bloom bright-pass
//              extraction & separable Gaussian blur, HDR tone mapping, and
//              FXAA edge antialiasing before UI rendering.
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Common/SubsystemInterface.h"
#include "WW3D2/dx8wrapper.h"

class W3DPostProcess : public SubsystemInterface, public DX8_CleanupHook
{
public:
	W3DPostProcess();
	virtual ~W3DPostProcess();

	virtual void init() override;
	virtual void reset() override;
	virtual void update() override;

	// DX8_CleanupHook interface
	virtual void ReleaseResources() override { releaseResources(); releaseShaders(); }
	virtual void ReAcquireResources() override { initShaders(); }

	void releaseResources();
	void releaseShaders();
	bool reacquireResources();

	// Called in W3DDisplay::draw() right before 3D world rendering begins
	bool beginScene();

	// Called in W3DDisplay::draw() right after drawViews(), before TheInGameUI->DRAW()
	bool endSceneAndApply();

	bool isPostProcessActive() const { return m_isSceneActive; }

	/// UA build: the projection of the world (as Direct3D has it) and the part of the screen it fills, 0..1
	void setCamera(const float *projection, float left, float top, float right, float bottom);

	enum { PS_AO, PS_AO_BLUR, PS_DOWN, PS_BRIGHT, PS_BLUR, PS_FINAL, PS_EDGES, PS_LIGHT, PS_COUNT };

	/// UA build: a lamp seen from the camera: to the right, up, away from the eye; colour 0..1
	struct Lamp { float x, y, z, radius, r, g, b; };
	void setLamps(const Lamp *lamps, int count);	///< for the next picture only

private:
	bool initShaders();
	enum { RT_SCENE, RT_FINAL, RT_AO, RT_AO_TMP, RT_SOFT, RT_TMP, RT_GLOW, RT_WIDE, RT_WIDE_TMP, RT_LIGHT, RT_COUNT };
	enum { MAX_LAMPS = 160 };
	struct Target { IDirect3DTexture8 *texture; IDirect3DSurface8 *surface; int width, height; };

	void constant(int reg, const float *v);
	void texel(int width, int height);
	void fill(Target &to, DWORD colour);
	void blur(Target &what, Target &tmp, float spread);
	void pass(Target &to, int shader, IDirect3DTexture8 *t0, bool smooth, IDirect3DTexture8 *t1 = nullptr, IDirect3DTexture8 *t2 = nullptr,
	          IDirect3DTexture8 *t3 = nullptr, IDirect3DTexture8 *t4 = nullptr, IDirect3DTexture8 *t5 = nullptr);
	void drawLamps();
	void quadStates();
	void quad(int shader, int width, int height, IDirect3DTexture8 **textures, int count, bool smooth);

	bool m_initialized;
	bool m_isSceneActive;
	bool m_haveCamera;

	int m_sceneWidth;
	int m_sceneHeight;
	float m_depthA, m_depthB, m_viewScaleX, m_viewScaleY, m_viewMoveX, m_viewMoveY, m_uvPerUnitX, m_uvPerUnitY;

	Target m_target[RT_COUNT];
	IDirect3DTexture8 *m_sceneDepthTexture;
	IDirect3DSurface8 *m_sceneDepthSurface;

	IDirect3DSurface8 *m_savedRenderTarget;
	IDirect3DSurface8 *m_savedDepthBuffer;
	D3DVIEWPORT8 m_savedViewport;

	DWORD m_ps[PS_COUNT];
	Lamp m_lamps[MAX_LAMPS];
	int m_lampCount;
};

extern W3DPostProcess *TheW3DPostProcess;
