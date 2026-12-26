/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: W3DPropBuffer.cpp ////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//
//                       Westwood Studios Pacific.
//
//                       Confidential Information
//                Copyright (C) 2001 - All Rights Reserved
//
//-----------------------------------------------------------------------------
//
// Project:   RTS3
//
// File name: W3DPropBuffer.cpp
//
// Created:   John Ahlquist, May 2001
//
// Desc:      Draw buffer to handle all the props in a scene.
//
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
//         Includes
//-----------------------------------------------------------------------------

#include "W3DDevice/GameClient/W3DPropBuffer.h"
#include "Common/GameLOD.h"

#include <WW3D2/assetmgr.h>
#include "Common/GameUtility.h"
#include "Common/Geometry.h"
#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "WW3D2/camera.h"
#include "WW3D2/rinfo.h"
#include "WW3D2/light.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/dx8renderer.h"
#include "W3DDevice/GameClient/W3DPostProcess.h"
#include "W3DDevice/GameClient/Module/W3DPropDraw.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "GameLogic/PartitionManager.h"
#include "Common/UASpike.h"
#include "GameClient/UAWeather.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "WW3D2/Renderer.h"
#include "WW3D2/matpass.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/vertmaterial.h"

/** UA build: the depth of the flat marks, laid before their fog of war, which is drawn only where the depth is equal. The marks themselves
write none: they lie within a tenth of a unit of each other, and with depth of their own one flickered through the other as the camera moved. */
class UAMarksDepthPass : public MaterialPassClass
{
public:
	virtual void Install_Materials() const override
	{
		TextureClass *marks = WW3DAssetManager::Get_Instance()->Get_Texture("UA_DtMarks.tga");
		VertexMaterialClass *plain = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
		Renderer::Set_Material(plain);
		REF_PTR_RELEASE(plain);
		Renderer::Set_Texture(0, marks);
		REF_PTR_RELEASE(marks);
		Renderer::Set_Texture(1, nullptr);
		ShaderClass shader = ShaderClass::_PresetATestSpriteShader;
		shader.Set_Src_Blend_Func(ShaderClass::SRCBLEND_ZERO);
		shader.Set_Dst_Blend_Func(ShaderClass::DSTBLEND_ONE);
		shader.Set_Depth_Mask(ShaderClass::DEPTH_WRITE_ENABLE);
		shader.Set_Depth_Compare(ShaderClass::PASS_LEQUAL);
		Renderer::Set_Shader(shader);
	}
};

/// UA build: marks cover each other in the order they were laid in the model, whatever the camera does
static void UA_paintInOrder(RenderObjClass *robj)
{
	if (robj == nullptr)
		return;
	for (int i = 0; i < robj->Get_Num_Sub_Objects(); ++i) {
		RenderObjClass *part = robj->Get_Sub_Object(i);
		UA_paintInOrder(part);
		REF_PTR_RELEASE(part);
	}
	if (robj->Class_ID() != RenderObjClass::CLASSID_MESH)
		return;
	MeshModelClass *model = ((MeshClass *)robj)->Peek_Model();
	if (model == nullptr || model->Has_Shader_Array(0))
		return;
	ShaderClass shader = model->Get_Single_Shader(0);
	shader.Set_Depth_Mask(ShaderClass::DEPTH_WRITE_DISABLE);
	model->Set_Single_Shader(shader, 0);
}

/** UA build: the fog of war over flat marks. They are half transparent and lie on ground that has its fog already: multiplied by the whole
fog once more, pale stains turn dark. So the more of the ground shows through, the less fog comes on top.
The fog is in stage 0, set up like the one over all other props; stage 1 fades it to white by the alpha of the marks. Trees and ground set
states of stage 1 behind the back of the wrapper, whose memory of them is then wrong, so everything of stage 1 goes to the device itself too. */
class UAMarksShroudPass : public W3DShroudMaterialPassClass
{
public:
	UAMarksShroudPass() : m_marks(nullptr) {}
	virtual ~UAMarksShroudPass() override { REF_PTR_RELEASE(m_marks); }

	virtual void Install_Materials() const override
	{
		if (m_marks == nullptr)
			m_marks = WW3DAssetManager::Get_Instance()->Get_Texture("UA_DtMarks.tga");
		Renderer::Set_Texture(1, m_marks);
		W3DShroudMaterialPassClass::Install_Materials();
		if (m_marks == nullptr || m_marks->Peek_D3D_Texture() == nullptr)
			return;

		DX8Wrapper::Set_DX8_Render_State(D3DRS_TEXTUREFACTOR, 0xffffffff);
		stage(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
		stage(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
		stage(1, D3DTSS_TEXCOORDINDEX, 0);
		stage(1, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
		stage(1, D3DTSS_COLORARG1, D3DTA_CURRENT);
		stage(1, D3DTSS_COLORARG2, D3DTA_TFACTOR);
		stage(1, D3DTSS_COLOROP, D3DTOP_BLENDTEXTUREALPHA);
		stage(1, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
		stage(1, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
		stage(2, D3DTSS_COLOROP, D3DTOP_DISABLE);
		stage(2, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
		DX8Wrapper::Set_DX8_Texture(1, m_marks->Peek_D3D_Base_Texture());
		DX8Wrapper::_Get_D3D_Device8()->SetTexture(1, m_marks->Peek_D3D_Base_Texture());
	}

	virtual void UnInstall_Materials() const override
	{
		W3DShroudMaterialPassClass::UnInstall_Materials();
		Renderer::Set_Texture(1, nullptr);
		stage(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
		stage(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
		stage(1, D3DTSS_TEXCOORDINDEX, 1);
		ShaderClass::Invalidate();
	}

private:
	static void stage(unsigned number, D3DTEXTURESTAGESTATETYPE state, unsigned value)
	{
		DX8Wrapper::Set_DX8_Texture_Stage_State(number, state, value);
		DX8Wrapper::_Get_D3D_Device8()->SetTextureStageState(number, state, value);
	}

	mutable TextureClass *m_marks;
};





//-----------------------------------------------------------------------------
//         Private Functions
//-----------------------------------------------------------------------------

//=============================================================================
// W3DPropBuffer::cull
//=============================================================================
/** Culls the props, marking the visible flag.  If a prop becomes visible, it sets
it's sortKey */
//=============================================================================
void W3DPropBuffer::cull(CameraClass * camera)
{
	Int curProp;

	for (curProp=0; curProp<m_numProps; curProp++) {
		Bool visible = !camera->Cull_Sphere(m_props[curProp].bounds);
		m_props[curProp].visible=visible;
	}
}



//-----------------------------------------------------------------------------
//         Public Functions
//-----------------------------------------------------------------------------

//=============================================================================
// W3DPropBuffer::~W3DPropBuffer
//=============================================================================
/** Destructor. Releases w3d assets. */
//=============================================================================
W3DPropBuffer::~W3DPropBuffer()
{
	clearAllProps();
	REF_PTR_RELEASE(m_light);
	REF_PTR_RELEASE(m_propShroudMaterialPass);
	REF_PTR_RELEASE(m_marksShroudPass);
	REF_PTR_RELEASE(m_marksDepthPass);
}

//=============================================================================
// W3DPropBuffer::W3DPropBuffer
//=============================================================================
/** Constructor. Sets m_initialized to true if it finds the w3d models it needs
for the props. */
//=============================================================================
W3DPropBuffer::W3DPropBuffer()
{
	m_initialized = false;
	m_shroudChanged = false;
	m_numProps = 0;
	m_numPropTypes = 0;
	m_light = NEW_REF( LightClass, (LightClass::DIRECTIONAL) );
	m_propShroudMaterialPass = NEW_REF(W3DShroudMaterialPassClass,());
	m_marksShroudPass = NEW_REF(UAMarksShroudPass,());
	m_marksDepthPass = NEW_REF(UAMarksDepthPass,());
	m_initialized = true;
}





/// UA build: the baked details of a map sector: 't' solid things, 'p' plants, 'm' flat marks (models UA_Dt.., UA_Dp.., UA_Dm..), else 0
static char UA_detail(const AsciiString &modelName)
{
	const char *s = modelName.str();	// the game may have made the name lower case
	if (strnicmp(s, "UA_D", 4) != 0 || s[4] == 0 || s[5] != '_') {
		return 0;
	}
	const char c = s[4] | 0x20;
	return c == 't' || c == 'p' || c == 'm' ? c : 0;
}

/// UA build: the sculpted cliffs (models UA_Rk...) and the baked details: far bigger than one shroud cell and never in the way of a building
static Bool UA_isRock(const AsciiString &modelName)
{
	return strnicmp(modelName.str(), "UA_Rk", 5) == 0 || UA_detail(modelName) != 0;
}

//=============================================================================
// W3DPropBuffer::clearAllProps
//=============================================================================
/** Removes all props. */
//=============================================================================
void W3DPropBuffer::clearAllProps()
{
	Int i;
	for (i=0; i<m_numPropTypes; i++) {
		REF_PTR_RELEASE(m_propTypes[i].m_robj);
		m_propTypes[i].m_robjName.clear();
	}
	for (i=0; i<m_numProps; i++) {
		REF_PTR_RELEASE(m_props[i].m_robj);
	}
	m_numPropTypes = 0;
	m_numProps = 0;
}

//=============================================================================
// W3DPropBuffer::addPropTypes
//=============================================================================
/** Adds a type of prop (model & texture). */
//=============================================================================
Int W3DPropBuffer::addPropType(const AsciiString &modelName)
{
	if (m_numPropTypes>=MAX_TYPES) {
		DEBUG_CRASH(("Too many kinds of props in map.  Reduce kinds of props, or raise prop limit. jba."));
		return 0;
	}

	m_propTypes[m_numPropTypes].m_robj = WW3DAssetManager::Get_Instance()->Create_Render_Obj(modelName.str());
	if (m_propTypes[m_numPropTypes].m_robj==nullptr) {
		DEBUG_CRASH(("Unable to find model for prop %s", modelName.str()));
		return -1;
	}
	m_propTypes[m_numPropTypes].m_robjName = modelName;
	m_propTypes[m_numPropTypes].m_detail = UA_detail(modelName);
	m_propTypes[m_numPropTypes].m_isRock = UA_isRock(modelName);
	if (m_propTypes[m_numPropTypes].m_detail == 'm')
		UA_paintInOrder(m_propTypes[m_numPropTypes].m_robj);

	SphereClass bounds = m_propTypes[m_numPropTypes].m_robj->Get_Bounding_Sphere();
	m_propTypes[m_numPropTypes].m_bounds = bounds;
	m_numPropTypes++;
	return m_numPropTypes-1;
}

//=============================================================================
// W3DPropBuffer::addProp
//=============================================================================
/** Adds a prop.  Name is the W3D model name, supported models are
ALPINE, DECIDUOUS and SHRUB. */
//=============================================================================
void W3DPropBuffer::addProp(Int id, Coord3D location, Real angle,Real scale, const AsciiString &modelName)
{
	if (m_numProps >= MAX_PROPS) {
		return;
	}
	if (!m_initialized) {
		return;
	}
	Int propType = -1;
	Int i;
	for (i=0; i<m_numPropTypes; i++) {
		if (m_propTypes[i].m_robjName.compareNoCase(modelName)==0) {
			propType = i;
			break;
		}
	}
	if (propType<0) {
		propType = addPropType(modelName);
		if (propType<0) {
			return;
		}
	}

	Matrix3D mtx(true);
	mtx.Rotate_Z(angle);
	mtx.Scale(scale);
	mtx.Set_Translation(Vector3(location.x, location.y, location.z));

	m_props[m_numProps].location = location;
	m_props[m_numProps].id = id;
	m_props[m_numProps].ss = OBJECTSHROUD_INVALID;
	m_props[m_numProps].m_robj = m_propTypes[propType].m_robj->Clone();
	m_props[m_numProps].m_robj->Set_Transform(mtx);
	m_props[m_numProps].m_robj->Set_ObjectScale(scale);
	m_props[m_numProps].propType = propType;
	// Translate the bounding sphere of the model.
	m_props[m_numProps].bounds = m_propTypes[propType].m_bounds;
	// UA build: the centre turns with the model (it matters for the long pieces of rock)
	Matrix3D::Transform_Vector(mtx, m_propTypes[propType].m_bounds.Center, &m_props[m_numProps].bounds.Center);
	// Initially set it invisible.  cull will update it's visiblity flag.
	m_props[m_numProps].visible = false;

	m_numProps++;
}

//=============================================================================
// W3DPropBuffer::updatePropPosition
//=============================================================================
/** Updates a prop's position */
//=============================================================================
Bool W3DPropBuffer::updatePropPosition(Int id, const Coord3D &location, Real angle, Real scale)
{
	Int i;
	for (i=0; i<m_numProps; i++) {
		if (m_props[i].id == id) {
			Matrix3D mtx(true);
			mtx.Rotate_Z(angle);
			mtx.Scale(scale);
			mtx.Set_Translation(Vector3(location.x, location.y, location.z));
			m_props[i].location = location;
			m_props[i].m_robj->Set_Transform(mtx);
			m_props[i].m_robj->Set_ObjectScale(scale);
			// Translate the bounding sphere of the model.
			m_props[i].bounds = m_propTypes[m_props[i].propType].m_bounds;
			m_props[i].bounds.Center += Vector3(location.x, location.y, location.z);
			m_anythingChanged = true;
			return true;
		}
	}
	return false;
}

//=============================================================================
// W3DPropBuffer::removeProp
//=============================================================================
/** Removes a prop.  */
//=============================================================================
void W3DPropBuffer::removeProp(Int id)
{
	Int i;
	for (i=0; i<m_numProps; i++) {
		if (m_props[i].id == id) {
			m_props[i].location.set(0,0,0);
			m_props[i].propType = -1;
			REF_PTR_RELEASE(m_props[i].m_robj);
			// Translate the bounding sphere of the model.
			m_props[i].bounds.Center = Vector3(0,0,0);
			m_props[i].bounds.Radius = 1;
			m_anythingChanged = true;
		}
	}
}

//=============================================================================
// W3DPropBuffer::removePropsForConstruction
//=============================================================================
/** Removes any props that would be under a building.  */
//=============================================================================
void W3DPropBuffer::removePropsForConstruction(const Coord3D* pos, const GeometryInfo& geom, Real angle )
{
	// Just iterate all trees, as even non-collidable ones get removed. jba. [7/11/2003]
	Int i;
	for (i=0; i<m_numProps; i++) {
		if (m_props[i].m_robj == nullptr) {
			continue; // already deleted.
		}
		// UA build: the rock of the Rubizh map is ground, not a thing in the way of a building
		if (m_propTypes[m_props[i].propType].m_isRock) {
			continue;
		}
		Real radius = m_props[i].bounds.Radius;
		GeometryInfo info(GEOMETRY_CYLINDER, false, 5*radius, 2*radius, 2*radius);
		if (ThePartitionManager->geomCollidesWithGeom( pos, geom, angle, &m_props[i].location, info, 0.0f)) {
			// remove it [7/11/2003]
			m_props[i].location.set(0,0,0);
			m_props[i].propType = -1;
			REF_PTR_RELEASE(m_props[i].m_robj);
			// Translate the bounding sphere of the model.
			m_props[i].bounds.Center = Vector3(0,0,0);
			m_props[i].bounds.Radius = 1;
			m_anythingChanged = true;
		}
	}
}



//=============================================================================
// W3DPropBuffer::notifyShroudChanged
//=============================================================================
/** Sets the shroud to status, so it is recomputed.  */
//=============================================================================
void W3DPropBuffer::notifyShroudChanged()
{
	// UA build: this comes once for every cell of the map that changes, so only a note; the thousands of props are visited once a picture
	m_shroudChanged = true;
}

void W3DPropBuffer::forgetShroud()
{
	if (!m_shroudChanged) {
		return;
	}
	m_shroudChanged = false;
	Int i;
	for (i=0; i<m_numProps; i++) {
		m_props[i].ss = ThePartitionManager?OBJECTSHROUD_INVALID:OBJECTSHROUD_CLEAR;
	}
}


DECLARE_PERF_TIMER(Prop_Render)

//=============================================================================
// W3DPropBuffer::drawProps
//=============================================================================
/** Draws the props.  Uses camera to cull. */
//=============================================================================
void W3DPropBuffer::drawProps(RenderInfoClass &rinfo)
{
	USE_PERF_TIMER(Prop_Render)

	Int i;
	static UASpike::Tally s_part[3];
	UASpike part(nullptr);
	const Bool measured = !ShaderClass::Is_Backface_Culling_Inverted();	// not the water mirror
	if (measured) part.next("props: which are in view", 8.0, &s_part[0]);
	forgetShroud();
	// GeneralsX @bugfix fbraz3 13/11/2026 Do not let water mirror reflection pass consume m_doCull and cull props to the reflection frustum
	if (m_doCull && !ShaderClass::Is_Backface_Culling_Inverted()) {
		cull(&rinfo.Camera);
	}
	if (measured) part.next("props: fog of war", 8.0, &s_part[1]);
	const GlobalData::TerrainLighting *objectLighting = TheGlobalData->m_terrainObjectsLighting[TheGlobalData->m_timeOfDay];

	LightEnvironmentClass lightEnv;
	Vector3 center(0,0,0); // arbitrary center point. [6/6/2003]
	Vector3 ambient(objectLighting[0].ambient.red, objectLighting[0].ambient.green, objectLighting[0].ambient.blue);
	lightEnv.Reset(center, ambient);

	Matrix3D mtx;
	const Vector3 zeroVector(0.0f, 0.0f, 0.0f);
	const Vector3 xVector(1.0f, 0.0f, 0.0f);
	const Vector3 yVector(0.0f, 1.0f, 0.0f);

	for (i = 0; i < MAX_GLOBAL_LIGHTS; ++i)
	{
			m_light->Set_Ambient(zeroVector);
			m_light->Set_Diffuse(Vector3(objectLighting[i].diffuse.red,
																		 objectLighting[i].diffuse.green,
																		 objectLighting[i].diffuse.blue));
			m_light->Set_Specular(zeroVector);
			mtx.Set(xVector, yVector, Vector3(objectLighting[i].lightPos.x, objectLighting[i].lightPos.y, objectLighting[i].lightPos.z), zeroVector);
			m_light->Set_Transform(mtx);
			lightEnv.Add_Light(*m_light);
	}

	const Bool lowDetail = TheGameLODManager && TheGameLODManager->getStaticLODLevel() == STATIC_GAME_LOD_LOW;	// UA build: no small plants then

	const Bool inWater = ShaderClass::Is_Backface_Culling_Inverted();
	rinfo.light_environment = &lightEnv;
	Int count = 0;
	for	(i=0; i<m_numProps; i++) {
		if (!m_props[i].visible) {
			continue;
		}
		if (m_props[i].m_robj==nullptr) {
			continue;
		}
		// UA build: in the water only what is tall enough and close enough to show there
		if (inWater && (m_props[i].bounds.Radius < 10.0f || m_propTypes[m_props[i].propType].m_detail == 'm' || !uaShowsInWater(m_props[i].bounds))) {
			continue;
		}
		if (lowDetail && m_propTypes[m_props[i].propType].m_detail == 'p') {
			continue;
		}
		if (!ThePlayerList || !ThePartitionManager) {
			//  in Worldbuilder. No shroud either. jba. [6/9/2003]
			m_props[i].ss = OBJECTSHROUD_CLEAR;
		}
		if (m_props[i].ss == OBJECTSHROUD_INVALID) {
			const Int localPlayerIndex = rts::getObservedOrLocalPlayerIndex_Safe();
			m_props[i].ss = ThePartitionManager->getPropShroudStatusForPlayer(localPlayerIndex, &m_props[i].location);
		}
		// UA build: a piece of rock is far bigger than the one shroud cell looked at above, so the shroud is always drawn over it
		if (m_propTypes[m_props[i].propType].m_isRock) {
			m_props[i].ss = OBJECTSHROUD_PARTIAL_CLEAR;
		}
		if (m_props[i].ss >= OBJECTSHROUD_SHROUDED) {
			continue;
		}
		if (m_props[i].ss <= OBJECTSHROUD_INVALID) {
			continue;
		}
		m_toDraw[count++] = i;
	}
	if (measured) {
		s_part[1].things += m_numProps;
		s_part[2].things += count;
		part.next("props: given to the renderer", 8.0, &s_part[2]);
	}
	// UA build: the scene draws the ground with the fog of war as an additional pass, and the ground draws the props with the same rinfo. With
	// a pass of their own on top the props had the fog twice, and marks, rocks and lamps were nearly black on fogged land. Now it is theirs alone.
	W3DShroud *shroud = TheTerrainRenderObject->getShroud();
	MaterialPassClass *fogOfGround = nullptr;
	if (shroud && rinfo.Additional_Pass_Count() == 1 && dynamic_cast<W3DShroudMaterialPassClass *>(rinfo.Peek_Additional_Pass(0))) {
		fogOfGround = rinfo.Peek_Additional_Pass(0);
		fogOfGround->Add_Ref();
		rinfo.Pop_Material_Pass();
	}
	for (Int n = 0; n < count; n++) {
		i = m_toDraw[n];
		const AABoxClass &b = m_props[i].m_robj->Get_Bounding_Box();
		const Real x = b.Extent.X + 5.0f, y = b.Extent.Y + 5.0f;
		// UA build: the shroud multiplies, where it is white over all of the prop nothing changes. Each such pass draws the whole prop once more
		// (the cell in the middle says nothing about the rest of a baked sector, so only the box counts)
		if (shroud && !(UALook_on(UALOOK_CULL) && shroud->isAllBright(b.Center.X - x, b.Center.Y - y, b.Center.X + x, b.Center.Y + y))) {
			const Bool marks = m_propTypes[m_props[i].propType].m_detail == 'm';
			if (marks)
				rinfo.Push_Material_Pass(m_marksDepthPass);
			rinfo.Push_Material_Pass(marks ? m_marksShroudPass : m_propShroudMaterialPass);
			m_props[i].m_robj->Render(rinfo);
			rinfo.Pop_Material_Pass();
			if (marks)
				rinfo.Pop_Material_Pass();
		} else {
			m_props[i].m_robj->Render(rinfo);
		}
	}
	if (fogOfGround) {
		rinfo.Push_Material_Pass(fogOfGround);
		fogOfGround->Release_Ref();
	}
	rinfo.light_environment = nullptr;

}

//=============================================================================
/** UA build: the props whose shadow can be in the picture. Their own state of the last picture stays as it is.
Begins with the prop 'first' and stops when the triangles of the budget are used up. Returns where to go on, -1: all done. */
//=============================================================================
Int W3DPropBuffer::drawPropsFromSun(RenderInfoClass &rinfo, Int first, Int budget)
{
	const Real smallest = 5.0f;		// stones and bottles get their contact shade from the picture itself
	const Bool steps = budget < 1000000;
	const UnsignedInt begun = timeGetTime();
	forgetShroud();
	for (Int i=first; i<m_numProps; i++) {
		if (budget <= 0 || (steps && i > first && timeGetTime() - begun >= 2)) {
			return i;
		}
		if (m_props[i].m_robj==nullptr || m_props[i].bounds.Radius < smallest || rinfo.Camera.Cull_Sphere(m_props[i].bounds)) {
			continue;
		}
		const char detail = m_propTypes[m_props[i].propType].m_detail;
		if (detail == 'm') {
			continue;		// flat marks throw no shadow
		}
		// the same question to the fog of war as in drawProps, which comes later in this frame and keeps the answer
		if (m_props[i].ss == OBJECTSHROUD_INVALID && ThePlayerList && ThePartitionManager) {
			m_props[i].ss = ThePartitionManager->getPropShroudStatusForPlayer(rts::getObservedOrLocalPlayerIndex_Safe(), &m_props[i].location);
		}
		if (m_props[i].ss < OBJECTSHROUD_SHROUDED || m_propTypes[m_props[i].propType].m_isRock) {
			m_props[i].m_robj->Render(rinfo);
			budget -= m_props[i].m_robj->Get_Num_Polys() + 400;		// every drawing call costs something too
		}
	}
	return -1;
}


// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void W3DPropBuffer::crc( Xfer *xfer )
{
	// empty. jba [8/11/2003]
}

// ------------------------------------------------------------------------------------------------
/** Xfer
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void W3DPropBuffer::xfer( Xfer *xfer )
{

	// version
	// 2: UA build: which props are still there
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	if (version >= 2)
	{
		Int count = m_numProps;
		xfer->xferInt( &count );
		for (Int i = 0; i < count; ++i)
		{
			Bool there = i < m_numProps && m_props[i].m_robj != nullptr;
			const Bool here = there;
			xfer->xferBool( &there );
			if (xfer->getXferMode() == XFER_LOAD && here && !there && count == m_numProps)
			{
				REF_PTR_RELEASE(m_props[i].m_robj);
				m_props[i].location.set(0,0,0);
				m_props[i].propType = -1;
				m_props[i].bounds.Center = Vector3(0,0,0);
				m_props[i].bounds.Radius = 1;
				m_anythingChanged = true;
			}
		}
	}

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void W3DPropBuffer::loadPostProcess()
{
	// empty. jba [8/11/2003]
}

