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
#include "GameClient/UAMood.h"
#include "W3DDevice/GameClient/UASky.h"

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
	/// the alpha of the picture is to say how much smoke covers a place; haveCover: from now on it does
	bool wantsCover() const;
	void haveCover() { m_haveCover = true; }
	DWORD glowShader() const { return m_ps[PS_GLOW]; }	///< for fire and flashes; 0 where it was refused

	/// UA build: the projection of the world (as Direct3D has it) and the part of the screen it fills, 0..1
	void setCamera(const float *projection, float left, float top, float right, float bottom);

	enum { PS_AO, PS_AO_BLUR, PS_DOWN, PS_BRIGHT, PS_BLUR, PS_FINAL, PS_EDGES, PS_LIGHT,
	       PS_SUN, PS_SUN_WET, PS_AIR, PS_SMEAR, PS_MIRROR, PS_MIRROR_RIVER, PS_LIT, PS_LIT_RIVER, PS_LIT_WET, PS_AVERAGE, PS_SHADE, PS_GLOW, PS_SHOW, PS_BEAM, PS_GRIME, PS_COUNT };

	/// UA build: a lamp seen from the camera: to the right, up, away from the eye; colour 0..1
	struct Lamp { float x, y, z, radius, r, g, b; float height = 0.0f; };	///< height above the ground: its light is seen in the air under it, 0 = not
	void setLamps(const Lamp *lamps, int count, float power = 1.0f);	///< for the next picture only

	/// UA build: mud on a vehicle. Its box in the world: middle of the bottom, axes of length 1, half length, half width, height
	struct Dirty { float at[3], along[3], side[3], up[3], size[3], amount; unsigned int who; };
	void setDirty(const Dirty *vehicles, int count);	///< for the next picture only, needs setSky

	/// UA build: the open air of the Rubizh map. Without it the picture stays as it was before (menus, other maps).
	struct Sky
	{
		float right[3], up[3], away[3], eye[3];	///< the camera in the world
		float sun[3];			///< towards the sun or the moon, length 1
		float seconds;
		float middle;			///< distance to what is in the middle of the picture
		float water;			///< height of the river
		float river[2];			///< the part of the screen that shows it, left and right 0..1; the same twice: none of it
		UAMood mood;
		float glitter[3];		///< where the light on water and wet ground comes from
		IDirect3DTexture8 *sight = nullptr;	///< what the player sees, as it is drawn on the land: white, darker, black
		float sightScale[2] = {};	///< world to this texture
	};
	void show(int what) { m_show = what; }	///< self-test: 1 the world before all this, 2 its depth, 3 the shadows of the sun, 0 the finished picture. tools/gfx/replay.py tries new colours on them
	void setSky(const Sky &sky);	///< for the next picture only

	/// UA build: the shadow map: the land as the sun sees it, without perspective. Its middle is at 'eye', which is in front of everything.
	struct SunView { float right[3], up[3], away[3], eye[3]; float width, height, depth; };
	enum { SUN_MAP = 2048 };
	/// two maps of what stands still, of which one is in use while the other is being made, and one of what moves
	enum { SUN_STILL = 0, SUN_MOVING = 2, SUN_MAPS = 3 };
	bool beginSunMap(int map, bool clear);	///< before beginScene. TRUE: draw what throws a shadow, then call endSunMap
	void endSunMap();
	bool haveSunMap() const { return m_haveSunMap; }	///< for this picture: the old shadows stay off
	void dropSunMap() { m_haveSunMap = false; }
	bool useSunMap(int still, const SunView &view);	///< for the next picture; the map of what moves has to have the same view. FALSE: a map is missing
	IDirect3DTexture8 *noise() { return makeNoise() ? m_noise : nullptr; }	///< four kinds of soft noise, repeats

private:
	bool initShaders();
	enum { RT_SCENE, RT_FINAL, RT_AO, RT_AO_TMP, RT_SOFT, RT_TMP, RT_GLOW, RT_WIDE, RT_WIDE_TMP, RT_LIGHT,
	       RT_LIT, RT_SUN, RT_SUN_TMP, RT_MIRROR, RT_MEAN, RT_AIR, RT_COUNT };
	enum { MAX_LAMPS = 160, MAX_DIRTY = 64 };
	struct Target { IDirect3DTexture8 *texture; IDirect3DSurface8 *surface; int width, height; };

	void constant(int reg, const float *v);
	void texel(int width, int height);
	void fill(Target &to, DWORD colour);
	void blur(Target &what, Target &tmp, float spread);
	void pass(Target &to, int shader, IDirect3DTexture8 *t0, bool smooth, IDirect3DTexture8 *t1 = nullptr, IDirect3DTexture8 *t2 = nullptr,
	          IDirect3DTexture8 *t3 = nullptr, IDirect3DTexture8 *t4 = nullptr, IDirect3DTexture8 *t5 = nullptr);
	void drawLamps();
	void drawDirt(float night, float rain);
	void drawBeams(Target &to, float strength);
	void lightenUnderSmoke(Target &to, DWORD colour, DWORD channels);
	bool drawSky(const UASkyLook &look);
	bool makeNoise();
	void quadStates();
	void quad(int shader, int width, int height, IDirect3DTexture8 **textures, int count, bool smooth, const float *part = nullptr);	///< part: left, right 0..1

	bool m_initialized;
	bool m_isSceneActive;
	bool m_haveCover;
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
	Dirty m_dirty[MAX_DIRTY];
	int m_dirtyCount;
	int m_show;
	IDirect3DTexture8 *m_givenShade;	///< tools/gfx/bench.cpp: shadows of a recorded picture
	float m_lampPower;			///< fires shine by day too, but the sun is stronger
	float m_vertex[4];			///< colour of the corners of the next pass, for programs that need more numbers

	SunView m_sunView;
	bool m_haveSunMap;
	int m_sunStill;
	bool m_sunDrawn[SUN_MAPS];
	IDirect3DTexture8 *m_sunDepth[SUN_MAPS], *m_sunColour;
	IDirect3DSurface8 *m_sunDepthSurface[SUN_MAPS], *m_sunColourSurface;

	Sky m_sky;
	bool m_haveSky;
	float m_wet, m_skySeconds;		///< the ground gets wet and dries slowly
	IDirect3DTexture8 *m_noise;
};

extern W3DPostProcess *TheW3DPostProcess;

class Vector3;
bool uaSunDirection(Vector3 *sun);	///< UA build: towards the sun or the moon (W3DDisplay.cpp); false: this map has none
