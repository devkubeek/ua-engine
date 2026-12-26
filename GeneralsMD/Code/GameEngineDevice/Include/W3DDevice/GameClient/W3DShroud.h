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

#pragma once

#include "W3DDevice/GameClient/UAFog.h"
#include "WW3D2/matpass.h"
#include "WW3D2/dx8wrapper.h"

class AABoxClass;
class WorldHeightMap;

typedef UnsignedByte W3DShroudLevel;
// In Global Data now
//const W3DShroudLevel	FULL_SHROUD_LEVEL=0;
//const W3DShroudLevel	FOG_SHROUD_LEVEL=127;
//const W3DShroudLevel	NO_SHROUD_LEVEL=255;

/** Custom W3D material pass which has been modified to apply
	a shroud texture projection.
*/
class W3DShroudMaterialPassClass : public MaterialPassClass
{
public:
	W3DShroudMaterialPassClass() : m_isTransparentObjectPass(FALSE) {}
	virtual void	Install_Materials() const override;
	virtual void	UnInstall_Materials() const override;
	virtual bool	Covers_Back_Faces() const override { return true; }	///< UA build: else leaves seen from behind stay bright in the fog
	void enableTransparentObjectPass(Bool enable) {m_isTransparentObjectPass = enable;}
protected:
	//customized version to deal with transparent (alpha-tested) polys.
	Bool m_isTransparentObjectPass;
};

/** Custom W3D material pass which has been modified to apply
	a texture projection.  Similar to the above code except
	that it's more generic so could be used for non-shroud
	projection of various masks.
*/
class W3DMaskMaterialPassClass : public MaterialPassClass
{
public:
	W3DMaskMaterialPassClass() : m_texture(nullptr), m_allowUninstall(TRUE) {}
	virtual void	Install_Materials() const override;
	virtual void	UnInstall_Materials() const override;
	void	setTexture(TextureClass *texture)	{m_texture=texture;}
	void	setAllowUninstall(Bool state)	{ m_allowUninstall = state;}

protected:
	TextureClass *m_texture;	///<texture to be projected.
	Bool m_allowUninstall;		///<flag which allows uninstalling this material.
};

/** Terrain shroud rendering class */
class W3DShroud
{

public:
	W3DShroud();
	~W3DShroud();

	void render(CameraClass *cam);	///< render the current shroud state as seen from camera
	void init(WorldHeightMap *pMap, Real worldCellSizeX, Real worldCellSizeY);
	void reset();
	TextureClass *getShroudTexture() { return m_pDstTexture;}	//<return shroud projection texture.
	void ReleaseResources();	///<release resources that can't survive D3D device reset.
	Bool ReAcquireResources();	///<allocate resources that can't survive D3D device reset.
	void fillShroudData(W3DShroudLevel level);	///<sets the state of the current shroud to some constant value
	Int	getNumShroudCellsY()	{return m_numCellsY;}
	Int getNumShroudCellsX()	{return m_numCellsX;}
	Real getCellWidth()			{return m_cellWidth;}	///<world-space width (x) of each shroud cell.
	Real getCellHeight()		{return m_cellHeight;}	///<world-space height (y)of each shroud cell.
	// UA build: the texture is finer than the cells and its edges glide, see UAFog.h
	Real getTexelWidth()		{return m_cellWidth/UAFog::FINE;}	///<world-space width (x) of each texel of the shroud texture.
	Real getTexelHeight()		{return m_cellHeight/UAFog::FINE;}
	Real getDrawnLevel(Real worldX, Real worldY);	///<0..255 as it is on the screen now
	Bool isAllBright(Real x0, Real y0, Real x1, Real y1);	///<is the shroud white on this piece of the world now, so that its pass would change nothing? When not sure, no.
	UnsignedInt getDrawnVersion()	{return m_fogVersion;}	///<changes with the picture
	static Bool s_uaPlainFog;			///<self-test: the stock look
	static Real s_uaFogStep;			///<self-test: seconds between two frames of a film, 0 = by the clock
	Int	 getTextureWidth()		{return m_dstTextureWidth;}	///<internal use by the shader system.
	Int	 getTextureHeight()		{return m_dstTextureHeight;}
	W3DShroudLevel getShroudLevel(Int x, Int y);
	void setShroudLevel(Int x, Int y, W3DShroudLevel);
	void setShroudFilter(Bool enable);	///<turns on bilinear filtering of shroud cells.
	void setBorderShroudLevel(W3DShroudLevel level);	///<color that will appear in unused border terrain.
	Real	getDrawOriginX()	{return m_drawOriginX;}	///<returns ws origin of first pixel in shroud texture.
	Real	getDrawOriginY()	{return m_drawOriginY;}	///<returns ws origin of first pixel in shroud texture.

protected:
	Int m_numCellsX;						///<number of cells covering entire map
	Int m_numCellsY;						///<number of cells covering entire map
	Int m_numMaxVisibleCellsX;				///<maximum number of shroud cells that can be visible
	Int m_numMaxVisibleCellsY;				///<maximum number of shroud cells that can be visible
	Real m_cellWidth;						///<spacing between adjacent cells
	Real m_cellHeight;						///<spacing between adjacent cells
	UnsignedShort *m_shroudData;			///<sysmem copy of visible shroud.
	TextureClass *m_pDstTexture;			///<stores vidmem copy of visible shroud.
	Int m_dstTextureWidth;					///<dimensions of m_pDstTexture
	Int m_dstTextureHeight;					///<dimensions of m_pDstTexture
	TextureFilterClass::FilterType m_shroudFilter;
	Real m_drawOriginX;
	Real m_drawOriginY;
	Bool m_drawFogOfWar;					///<switch to draw alternate fog style instead of solid black
	Bool m_clearDstTexture;				///<flag indicating we must clear video memory destination texture
	W3DShroudLevel m_boderShroudLevel;			///<color used to clear the shroud border
	UAFog m_fog;								///<UA build: what is drawn
	enum { UA_MARGIN = 24 };		///< texels of dim land around the playable part, tools/gfx/shaders.py ("air") knows this number
	Int m_margin;								///< UA_MARGIN on the Rubizh map, whose mountains go on outside; 0 on the others: black from the edge on
	static Real getMarginLight(Real texels);	///< how bright the land is that far outside, 0..1
	UnsignedInt m_fogVersion;
	UnsignedInt getPixel(Int level);		///<colour of a texel of the texture
};
