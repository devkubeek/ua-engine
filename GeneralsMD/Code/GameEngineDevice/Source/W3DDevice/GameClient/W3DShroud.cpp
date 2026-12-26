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

// FILE: W3DShroud.cpp /////////////////////////////////////////////////////////////////////////////
// Created:   Mark Wilczynski, Jan 2002
// Desc:      Code to support rendering of shrouded units/terrain.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "Lib/BaseType.h"
#include "WW3D2/camera.h"
#include "WWLib/simplevec.h"
#include "WW3D2/dx8wrapper.h"
#include "WWMath/vector2i.h"
#include "Common/MapObject.h"
#include "Common/PerfTimer.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/W3DPoly.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "WW3D2/assetmgr.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "WW3D2/textureloader.h"
#include "Common/GlobalData.h"
#include "Common/OptionPreferences.h"
#include "GameLogic/PartitionManager.h"
#include <chrono>


//-----------------------------------------------------------------------------

// In Global Data now

//#define SHROUD_COLOR	0x00ffffff //temporary test of gray shroud instead of pure black.
//#define MIN_SHROUD_LEVEL	0		//for gray fog

//Int SHROUD_COLOR=0x00808080; //temporary test of gray shroud instead of pure black.
//Int MIN_SHROUD_LEVEL=50;		//for gray fog

//#define SHROUD_COLOR	0x00eeeebff //temporary test of gray shroud instead of pure black.
//#define MIN_SHROUD_LEVEL	254		//for gray fog

//#define SHROUD_COLOR	0x00bbbbbb //temporary test of gray shroud instead of pure black.
//#define SHROUD_COLOR	0x00004080 //temporary test of blue shroud instead of pure black.

//#define MIN_SHROUD_LEVEL	100		//for black fog

//#define MAX_MAP_SHROUDSIZE	1024	//maximum number of shroud cells across entire map.
//#define MAX_VISIBLE_SHROUDSIZE	(MAX_MAP_SHROUDSIZE+1)	//maximum number of shroud vertices visible at any given time
#define DEFAULT_SHROUD_CELL_SIZE	MAP_XY_FACTOR	//assume shroud at same resolution as terrain cells.
#define DEFAULT_TERRAIN_SIZE 1024 //assumed size of largest terrain possible (in vertices)
#define DEFAULT_VISIBLE_TERRAIN 96	//assumed size of visible terrain cells.

//-----------------------------------------------------------------------------
W3DShroud::W3DShroud()
{
	m_fogVersion=0;
	m_margin=0;
	m_pDstTexture=nullptr;
	m_shroudData=nullptr;
	m_dstTextureWidth=m_numMaxVisibleCellsX=0;
	m_dstTextureHeight=m_numMaxVisibleCellsY=0;
	m_boderShroudLevel = (W3DShroudLevel)TheGlobalData->m_shroudAlpha;	//assume border is black
	m_clearDstTexture = TRUE;	//force clearing of destination texture;

	m_cellWidth=DEFAULT_SHROUD_CELL_SIZE;
	m_cellHeight=DEFAULT_SHROUD_CELL_SIZE;
	m_numCellsX=0;
	m_numCellsY=0;
	m_shroudFilter=TextureFilterClass::FILTER_TYPE_DEFAULT;
}

//-----------------------------------------------------------------------------
W3DShroud::~W3DShroud()
{
	ReleaseResources();

	delete [] m_shroudData;

	m_drawFogOfWar=FALSE;
}

//-----------------------------------------------------------------------------
/**Called to initialize a new shroud for a new map.  Should be done after the map is loaded
   into the terrain object.  worldCellSize is the world-space dimensions of each shroud cell.
   The system will generate enough cells to cover the full map.
*/
void W3DShroud::init(WorldHeightMap *pMap, Real worldCellSizeX, Real worldCellSizeY)
{
	DEBUG_ASSERTCRASH( m_shroudData == nullptr, ("ReAcquire of existing shroud textures"));
	DEBUG_ASSERTCRASH( pMap != nullptr, ("Shroud init with null WorldHeightMap"));

	Int dstTextureWidth=0;
	Int dstTextureHeight=0;
	m_cellWidth=worldCellSizeX;
	m_cellHeight=worldCellSizeY;

	//Precompute a bounding box for entire shroud layer
	if (pMap)
	{
		m_numCellsX = REAL_TO_INT_CEIL((Real)(pMap->getXExtent() - 1 - pMap->getBorderSizeInline()*2)*MAP_XY_FACTOR/m_cellWidth);
		m_numCellsY = REAL_TO_INT_CEIL((Real)(pMap->getYExtent() - 1 - pMap->getBorderSizeInline()*2)*MAP_XY_FACTOR/m_cellHeight);

		//Maximum visible cells will depend on maximum drawable terrain size plus 1 for partial cells (since
		//shroud cells are larger than terrain cells).
		dstTextureWidth=m_numMaxVisibleCellsX=REAL_TO_INT_FLOOR((Real)(pMap->getDrawWidth()-1)*MAP_XY_FACTOR/m_cellWidth)+1;
		dstTextureHeight=m_numMaxVisibleCellsY=REAL_TO_INT_FLOOR((Real)(pMap->getDrawHeight()-1)*MAP_XY_FACTOR/m_cellHeight)+1;

		dstTextureWidth = m_numCellsX*UAFog::FINE;
		dstTextureHeight = m_numCellsY*UAFog::FINE;

		AsciiString map = TheGlobalData->m_mapName;
		map.toLower();
		m_margin = strstr(map.str(), "ua rubizh 2") ? UA_MARGIN : 0;
		dstTextureWidth += 2 * m_margin;
		dstTextureHeight += 2 * m_margin;

		dstTextureWidth += 2;	//enlarge by 2 pixels so we can have a border color all the way around.
		unsigned int depth = 1;
		dstTextureHeight += 2;	//enlarge by 2 pixels so we can have border color all the way around.
		TextureLoader::Validate_Texture_Size((unsigned int &)dstTextureWidth,(unsigned int &)dstTextureHeight, depth);
	}


	UnsignedInt srcWidth,srcHeight;

	srcWidth=m_numCellsX;
	srcHeight=m_numCellsY;

	if (srcWidth != 0 && srcHeight != 0)
		m_fog.init(srcWidth, srcHeight, TheGlobalData->m_fogAlpha);
	OptionPreferences prefs;
	s_uaPlainFog = !prefs.getBool("UAFog", TRUE);	// UA build: "UAFog = no" in Options.ini brings the stock look back, from the next match on

	// both shroud formats use 16 bit pixels
	if (srcWidth != 0 && srcHeight != 0)
	{
		m_shroudData = new UnsignedShort[srcWidth*srcHeight];

		//clear entire texture to black
		memset(m_shroudData,0,srcWidth*srcHeight*sizeof(UnsignedShort));
	}

#if defined(RTS_DEBUG)
	if (TheGlobalData && TheGlobalData->m_fogOfWarOn)
		fillShroudData(TheGlobalData->m_shroudAlpha);	//initialize shroud to a known value
#endif

	if (dstTextureWidth != m_dstTextureWidth || dstTextureHeight != m_dstTextureHeight )	///@todo: Check if size has changed - probably never
		ReleaseResources();	//need a new sized shroud

	if (!m_pDstTexture )
	{	m_dstTextureWidth = dstTextureWidth;
		m_dstTextureHeight = dstTextureHeight;
		ReAcquireResources();	//allocate video memory surface
	}

	//Force a refresh of shroud data since we just created a new source texture.
	if (ThePartitionManager)
		ThePartitionManager->refreshShroudForLocalPlayer();
}

//-----------------------------------------------------------------------------
///Called on map reset.
void W3DShroud::reset()
{
	//Free old shroud data since it may no longer fit new map.
	delete [] m_shroudData;
	m_shroudData=nullptr;

	m_fog.clear();

	m_clearDstTexture = TRUE;	//always refill the destination texture after a reset
}

//-----------------------------------------------------------------------------
///Release any resources that can't survive a D3D device reset.
void W3DShroud::ReleaseResources()
{
	REF_PTR_RELEASE (m_pDstTexture);
}

//-----------------------------------------------------------------------------
///Restore resources that are lost on D3D device reset.
Bool W3DShroud::ReAcquireResources()
{
		if (!m_dstTextureWidth)
			return TRUE;	//nothing to reacquire since shroud was never initialized with valid data

		DEBUG_ASSERTCRASH( m_pDstTexture == nullptr, ("ReAcquire of existing shroud texture"));

		// Create destination texture.
		// TheSuperHackers @bugfix arcticdolphin 08/10/2026 Use the managed pool so the texture can be locked and written directly.
		// Filling a default pool texture with CopyRects every frame makes the NVIDIA driver exhaust the address space on device reset.
		// UA build: 8 bits for each colour, with 5 or 6 a slow change goes in steps that one sees
		m_pDstTexture = MSGNEW("TextureClass") TextureClass(m_dstTextureWidth,m_dstTextureHeight,WW3D_FORMAT_A8R8G8B8,MIP_LEVELS_1, TextureClass::POOL_MANAGED);

		DEBUG_ASSERTCRASH( m_pDstTexture != nullptr, ("Failed ReAcquire of shroud texture"));

		if (!m_pDstTexture)
		{
			//could not create a valid texture
			m_dstTextureWidth = 0;
			m_dstTextureHeight = 0;
			return FALSE;
		}
		m_pDstTexture->Get_Filter().Set_U_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_CLAMP);
		m_pDstTexture->Get_Filter().Set_V_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_CLAMP);
		m_pDstTexture->Get_Filter().Set_Mip_Mapping(TextureFilterClass::FILTER_TYPE_NONE);
		m_clearDstTexture = TRUE;	//force clearing of destination texture first time it's used.

		return TRUE;
}

//-----------------------------------------------------------------------------
W3DShroudLevel W3DShroud::getShroudLevel(Int x, Int y)
{
	DEBUG_ASSERTCRASH( m_shroudData != nullptr, ("Reading empty shroud"));
	// GeneralsX @bugfix Copilot 23/04/2026 Prevent invalid shroud sampling during campaign water rendering.
	if (!m_shroudData || x < 0 || y < 0)
		return 0;

	if (x >= 0 && y >= 0 && x < m_numCellsX && y < m_numCellsY)
	{
		UnsignedShort pixel=m_shroudData[x + y*m_numCellsX];

#if defined(RTS_DEBUG)
		if (TheGlobalData && TheGlobalData->m_fogOfWarOn)
			//in this mode, alpha channel holds intensity
			return (W3DShroudLevel)((1.0f-((Real)(pixel >> 12)/15.0f))*255.0f);
		else
#endif
			//in this mode, green has the best precision at 6 bits.
			return (W3DShroudLevel)((Real)((pixel >> 5)&0x3f)/63.0f*255.0f);
	}
	return 0;
}

//-----------------------------------------------------------------------------
void W3DShroud::setShroudLevel(Int x, Int y, W3DShroudLevel level)
{
	DEBUG_ASSERTCRASH( m_shroudData != nullptr, ("Writing empty shroud.  Usually means that map failed to load."));

	if (!m_shroudData)
		return;

	if (x < m_numCellsX && y < m_numCellsY)
	{
		if (level < TheGlobalData->m_shroudAlpha)
			level = TheGlobalData->m_shroudAlpha;
		m_fog.want(x, y, level);

#if defined(RTS_DEBUG)
		if (TheGlobalData && TheGlobalData->m_fogOfWarOn)
		{
			///@todo: optimize this case if we end up using fog shroud.
			Int redVal = TheGlobalData->m_shroudColor.red;
			Int greenVal = TheGlobalData->m_shroudColor.green;
			Int blueVal = TheGlobalData->m_shroudColor.blue;
//			Int redVal = (SHROUD_COLOR >> 16) & 0xff;
//			Int greenVal = (SHROUD_COLOR >> 8) & 0xff;
//			Int blueVal = SHROUD_COLOR & 0xff;
			Int alphaVal = 255 - level;

			UnsignedShort pixel=((blueVal>>4)&0xf) | (((greenVal>>4)&0xf)<<4) | (((redVal>>4)&0xf)<<8) | (((alphaVal>>4)&0xf)<<12);
			m_shroudData[x + y*m_numCellsX]=pixel;
		}
		else
#endif
		{
			UnsignedInt bluepixel = (UnsignedInt)((Real)level*((Real)(TheGlobalData->m_shroudColor.getAsInt()&0xff)/255.0f));
			UnsignedInt greenpixel = (UnsignedInt)((Real)level*((Real)((TheGlobalData->m_shroudColor.getAsInt()&0xff00)>>8)/255.0f));
			UnsignedInt redpixel = (UnsignedInt)((Real)level*((Real)((TheGlobalData->m_shroudColor.getAsInt()&0xff0000)>>16)/255.0f));
//			UnsignedInt bluepixel = (UnsignedInt)((Real)level*((Real)(SHROUD_COLOR&0xff)/255.0f));
//			UnsignedInt greenpixel = (UnsignedInt)((Real)level*((Real)((SHROUD_COLOR&0xff00)>>8)/255.0f));
//			UnsignedInt redpixel = (UnsignedInt)((Real)level*((Real)((SHROUD_COLOR&0xff0000)>>16)/255.0f));
			if (level == 255)
			{
				//unshrouded pixels should be fully lit
				redpixel = 255;
				greenpixel = 255;
				bluepixel = 255;
			}

			UnsignedShort *texel = &m_shroudData[x + y*m_numCellsX];

//      For those interested, MLorenzen has this bock commented out until he gets back on Mon, Sept. 30 2002
			// If this code is still here by mid october, nuke it!
//			UnsignedInt texelRed =  ((*texel >> 8 ) & 0xf8);
//			UnsignedInt texelGreen =((*texel >> 3 ) & 0xfc);
//			UnsignedInt texelBlue = ((*texel << 3 ) & 0xf8);
//			if (texelRed < texelGreen && texelGreen > texelBlue)
//			{
//				bluepixel += redpixel;
//				bluepixel -= redpixel;
//			}

			*texel = ( ((bluepixel&0xf8) >> 3) | ((greenpixel&0xfc)<<3) | ((redpixel&0xf8)<<8));
		}
		return;
	}
}

//-----------------------------------------------------------------------------
///Quickly sets the shroud level of entire map to a single value
void W3DShroud::fillShroudData(W3DShroudLevel level)
{

	Int x,y;
	UnsignedShort pixel;

	if (level < TheGlobalData->m_shroudAlpha)
		level = TheGlobalData->m_shroudAlpha;

#if defined(RTS_DEBUG)
	//convert value to pixel format
	if (TheGlobalData && TheGlobalData->m_fogOfWarOn)
	{
		Int redVal = TheGlobalData->m_shroudColor.red;
		Int greenVal = TheGlobalData->m_shroudColor.green;
		Int blueVal = TheGlobalData->m_shroudColor.blue;
//		Int redVal = (SHROUD_COLOR >> 16) & 0xff;
//		Int greenVal = (SHROUD_COLOR >> 8) & 0xff;
//		Int blueVal = SHROUD_COLOR & 0xff;
		Int alphaVal = 255 - level;

		pixel=((blueVal>>4)&0xf) | (((greenVal>>4)&0xf)<<4) | (((redVal>>4)&0xf)<<8) | (((alphaVal>>4)&0xf)<<12);
	}
	else
#endif
	{
		UnsignedInt bluepixel = (UnsignedInt)((Real)level*((Real)(TheGlobalData->m_shroudColor.getAsInt()&0xff)/255.0f));
		UnsignedInt greenpixel = (UnsignedInt)((Real)level*((Real)((TheGlobalData->m_shroudColor.getAsInt()&0xff00)>>8)/255.0f));
		UnsignedInt redpixel = (UnsignedInt)((Real)level*((Real)((TheGlobalData->m_shroudColor.getAsInt()&0xff0000)>>16)/255.0f));
//		UnsignedInt bluepixel = (UnsignedInt)((Real)level*((Real)(SHROUD_COLOR&0xff)/255.0f));
//		UnsignedInt greenpixel = (UnsignedInt)((Real)level*((Real)((SHROUD_COLOR&0xff00)>>8)/255.0f));
//		UnsignedInt redpixel = (UnsignedInt)((Real)level*((Real)((SHROUD_COLOR&0xff0000)>>16)/255.0f));

		if (level == 255)
		{
			//unshrouded pixels should be fully lit
			redpixel = 255;
			greenpixel = 255;
			bluepixel = 255;
		}
		pixel=( ((bluepixel&0xf8) >> 3) | ((greenpixel&0xfc)<<3) | ((redpixel&0xf8)<<8));
	}

	UnsignedShort *ptr=m_shroudData;
	for (y=0; y<m_numCellsY; y++)
	{
		for (x=0; x<m_numCellsX; x++)
			*ptr++=pixel;
	}

	for (y=0; y<m_numCellsY; y++)
	{
		for (x=0; x<m_numCellsX; x++)
			m_fog.want(x, y, level);
	}
}

Bool W3DShroud::s_uaPlainFog = FALSE;
Real W3DShroud::s_uaFogStep = 0.0f;

UnsignedInt W3DShroud::getPixel(Int level)
{
	level = max(level, (Int)TheGlobalData->m_shroudAlpha);
	const UnsignedInt color = TheGlobalData->m_shroudColor.getAsInt();
#if defined(RTS_DEBUG)
	if (TheGlobalData->m_fogOfWarOn)
		return (color & 0xffffff) | ((255 - level) << 24);	//in this mode, alpha channel holds intensity
#endif
	//unshrouded pixels should be fully lit
	if (level >= 255)
		return 0xffffffff;
	return 0xff000000 | (((color >> 16) & 0xff) * level / 255 << 16) | (((color >> 8) & 0xff) * level / 255 << 8) | ((color & 0xff) * level / 255);
}

Bool W3DShroud::isAllBright(Real x0, Real y0, Real x1, Real y1)
{
#if defined(RTS_DEBUG)
	if (TheGlobalData->m_fogOfWarOn)
		return FALSE;
#endif
	// the last column and row of the texture may not hold all of the map
	if (!m_pDstTexture || m_clearDstTexture || m_fog.width() + m_margin > m_dstTextureWidth - 1 || m_fog.height() + m_margin > m_dstTextureHeight - 1)
		return FALSE;
	// one texel more on every side, because the filter reads the neighbours
	const Real wide = getTexelWidth(), high = getTexelHeight();
	return m_fog.allBright(REAL_TO_INT_FLOOR(x0 / wide) - 1, REAL_TO_INT_FLOOR(y0 / high) - 1,
		REAL_TO_INT_FLOOR(x1 / wide) + 1, REAL_TO_INT_FLOOR(y1 / high) + 1);
}

/** The land outside is dimmer from the edge on, so that one sees where the map ends, and stays so: the mountains there close the view. */
Real W3DShroud::getMarginLight(Real texels)
{
	const Real left = clamp(0.0f, 1.0f - texels / 11.0f, 1.0f);	// no step at the edge, it drew a dark band over a meadow
	return 0.66f + 0.34f * left * left * (3.0f - 2.0f * left);
}

Real W3DShroud::getDrawnLevel(Real worldX, Real worldY)
{
	const Real level = m_fog.at(worldX / m_cellWidth, worldY / m_cellHeight);
	const Real x = worldX / getTexelWidth(), y = worldY / getTexelHeight();
	const Real outX = max(-x, x - m_fog.width()), outY = max(-y, y - m_fog.height());
	if (m_margin == 0 || (outX <= 0.0f && outY <= 0.0f))
		return level;
	return level * getMarginLight(sqrtf(sqr(max(outX, 0.0f)) + sqr(max(outY, 0.0f))));
}

/**Set the shroud color within the border area of the map*/
void W3DShroud::setBorderShroudLevel(W3DShroudLevel level)
{
	m_boderShroudLevel = level;
	m_clearDstTexture = TRUE;
}

//-----------------------------------------------------------------------------
///@todo: remove this
TextureClass *DummyTexture=nullptr;

//#define LOAD_DUMMY_SHROUD

//-----------------------------------------------------------------------------
//DECLARE_PERF_TIMER(shroudCopy)

//-----------------------------------------------------------------------------
/** Updates video memory surface with currently visible shroud data */
void W3DShroud::render(CameraClass *cam)
{
	if (!m_shroudData)
		return; //nothing to update from.  Must be in reset state.

	if (DX8Wrapper::_Get_D3D_Device8() && (DX8Wrapper::_Get_D3D_Device8()->TestCooperativeLevel()) != D3D_OK)
		return;	//device not ready to render anything

#if defined(RTS_DEBUG)
	if (TheGlobalData && TheGlobalData->m_fogOfWarOn != m_drawFogOfWar)
	{
		//fog state has changed since last time shroud system was initialized
		reset();
		ReleaseResources();
		init(TheTerrainRenderObject->getMap(),m_cellWidth,m_cellHeight);
		ThePartitionManager->refreshShroudForLocalPlayer();
		m_drawFogOfWar=TheGlobalData->m_fogOfWarOn;
		m_clearDstTexture=TRUE;
	}
#endif

	DEBUG_ASSERTCRASH( m_shroudData != nullptr, ("Updating unallocated shroud texture"));

#ifdef LOAD_DUMMY_SHROUD

	static doInit=1;
	if (doInit)
	{
		//some temporary code here to debug the shroud.

		///@todo: remove this debug buffer fill.
		fillShroudData(1.0f);	//force to all shrouded

		Short *src=(Short *)m_shroudData;
		//fill with some dummy values
		src[0]=(char)0xff;
		src[1]=(char)0xff;
		src[m_numCellsX]=(char)0xff;
		src[m_numCellsX+1]=(char)0xff;
		src[m_numCellsX*2]=(char)0xff;

		src[m_numCellsX*9+8]=(char)0xff;
		src[m_numCellsX*8+8]=(char)0xff;
		src[m_numCellsX*7+8]=(char)0xff;
		src[m_numCellsX*8+9]=(char)0xff;
		src[m_numCellsX*8+7]=(char)0xff;

		DummyTexture=WW3DAssetManager::Get_Instance()->Get_Texture("shroud1024.tga");

		Short *dataDest=(Short *)((char *)m_shroudData);	//offset to correct row of full sysmem shroud
		Int pitchDest = m_numCellsX;

		//Copy the dummy shroud into our game shroud.
		SurfaceClass *pSurface=DummyTexture->Get_Surface_Level(0);
		Int pitch;
		Int *dataSrc=(Int *)((char *)pSurface->Lock(&pitch));	//offset to correct row of full sysmem shroud
		pitch >>= 2;	//4 bytes per pixel so divide byte count by 4.
		SurfaceClass::SurfaceDescription desc;
		pSurface->Get_Description(desc);

		//Check if source data is larger than our current shroud
		desc.Width = __min(desc.Width,m_numCellsX);
		desc.Height = __min(desc.Height,m_numCellsY);

		for (Int y=0; y<desc.Height; y++)
		{
			for (Int x=0; x<desc.Width; x++)
			{
#if defined(RTS_DEBUG)
				if (TheGlobalData && TheGlobalData->m_fogOfWarOn)
				{
					dataDest[x]=((TheGlobalData->m_shroudColor.getAsInt()>>4)&0xf) | (((TheGlobalData->m_shroudColor.getAsInt()>>12)&0xf)<<4) | (((TheGlobalData->m_shroudColor.getAsInt()>>20)&0xf)<<8) | ((((255-(dataSrc[x] & 0xff))>>4)&0xf)<<12);
//					dataDest[x]=((SHROUD_COLOR>>4)&0xf) | (((SHROUD_COLOR>>12)&0xf)<<4) | (((SHROUD_COLOR>>20)&0xf)<<8) | ((((255-(dataSrc[x] & 0xff))>>4)&0xf)<<12);
				}
				else
#endif
				{
					dataDest[x]=((dataSrc[x]>>3)&0x1f) | (((dataSrc[x]>>10)&0x3f)<<5) | (((dataSrc[x]>>19)&0x1f)<<11);
				}
			}

			dataDest += pitchDest;	//skip to next row.
			dataSrc += pitch;	//skip to next row of shroud
		}

		pSurface->Unlock();

		REF_PTR_RELEASE (pSurface);
		REF_PTR_RELEASE (DummyTexture);

		doInit=0;
	}

#endif //LOAD_DUMMY_SHROUD


	WorldHeightMap *hm=TheTerrainRenderObject->getMap();
	Int visStartX=REAL_TO_INT_FLOOR((Real)(hm->getDrawOrgX()-hm->getBorderSizeInline())*MAP_XY_FACTOR/m_cellWidth);	//start of rendered heightmap rectangle
	if (visStartX < 0)
		visStartX = 0;	//no shroud is applied in border area so it always starts at > 0
	Int visStartY=REAL_TO_INT_FLOOR((Real)(hm->getDrawOrgY()-hm->getBorderSizeInline())*MAP_XY_FACTOR/m_cellHeight);
	if (visStartY < 0)
		visStartY = 0;	//no shroud is applied in border area so it always starts at > 0

	// Do it all [3/11/2003]
	visStartX = 0;
	visStartY = 0;

	Int visEndX=visStartX+REAL_TO_INT_FLOOR((Real)(hm->getDrawWidth()-1)*MAP_XY_FACTOR/m_cellWidth)+1;	//size of rendered heightmap rectangle
	Int visEndY=visStartY+REAL_TO_INT_FLOOR((Real)(hm->getDrawHeight()-1)*MAP_XY_FACTOR/m_cellHeight)+1;

	// Do it all [3/11/2003]
	visEndX = m_numCellsX;
	visEndY = m_numCellsY;

	if (visEndX > m_numCellsX)
	{
		visStartX -= visEndX - m_numCellsX;	//shift visible rectangle to fall within terrain bounds
		if (visStartX < 0)
			visStartX = 0;
		visEndX = m_numCellsX;
	}

	if (visEndY > m_numCellsY)
	{
		visStartY -= visEndY - m_numCellsY;	//shift visible rectangle to fall within terrain bounds
		if (visStartY < 0)
			visStartY = 0;
		visEndY = m_numCellsY;
	}

	m_drawOriginX = (Real)visStartX * m_cellWidth - m_margin * getTexelWidth();
	m_drawOriginY	= (Real)visStartY * m_cellHeight - m_margin * getTexelHeight();

	if (m_pDstTexture->Get_Filter().Get_Mag_Filter() != m_shroudFilter)
	{
		m_pDstTexture->Get_Filter().Set_Mag_Filter(m_shroudFilter);
		m_pDstTexture->Get_Filter().Set_Min_Filter(m_shroudFilter);
	}

	//Update video memory texture with sysmem copy
	SurfaceClass* pDestSurface;
	{
		pDestSurface=m_pDstTexture->Get_Surface_Level(0);
	}

	// UA build: the edges glide by the clock of the player, not by the frames of the logic
	static std::chrono::steady_clock::time_point s_last;
	const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
	const Real seconds = s_uaFogStep > 0.0f ? s_uaFogStep : std::chrono::duration<Real>(now - s_last).count();
	s_last = now;
	m_fog.plain(s_uaPlainFog);
	if (m_clearDstTexture)
		m_fog.repaint();
	const Bool changed = m_fog.step(seconds);

	UnsignedInt colors[256];
	if (changed || m_clearDstTexture)
	{
		for (Int level = 0; level < 256; ++level)
			colors[level] = getPixel(level);
	}

	if (m_clearDstTexture && pDestSurface)
	{
		//we need to clear unused parts of the destination texture to a known
		//color in order to keep map border in the state we want.
		m_clearDstTexture=FALSE;
		Int dstPitch = 0;
		char *dst = (char *)pDestSurface->Lock(&dstPitch);
		if (dst != nullptr)
		{
			for (Int y = 0; y < m_dstTextureHeight; ++y, dst += dstPitch)
				std::fill_n((UnsignedInt *)dst, m_dstTextureWidth, colors[m_boderShroudLevel]);
			pDestSurface->Unlock();
		}
	}

	if (changed && pDestSurface)
	{
		//first row/column is reserved for border. Only the rows between the first and the last changed one are sent
		Int first = 0, last = m_numCellsY - 1;
		while (first < last && !m_fog.dirty(first))
			++first;
		while (last > first && !m_fog.dirty(last))
			--last;
		const Int wide = m_fog.width(), high = m_fog.height();
		// texel of the texture where the fog begins. With a margin all the texels round it are filled, because the outermost ones are
		// repeated for everything farther out; without one the outermost stay the colour of the border
		const Int org = m_margin + 1, frame = m_margin > 0 ? 0 : 1;
		const Int copyWidth = m_margin > 0 ? m_dstTextureWidth : min(wide, m_dstTextureWidth - 1);
		// the land outside repeats the nearest row, so it goes with the first and the last one
		const Int fromY = first == 0 ? frame : first * UAFog::FINE + org;
		const Int toY = last < m_numCellsY - 1 ? min((last + 1) * UAFog::FINE + org, m_dstTextureHeight) : m_margin > 0 ? m_dstTextureHeight : min(high + 1, m_dstTextureHeight);
		Int dstPitch = 0;
		char *dst = (char *)pDestSurface->Lock(&dstPitch, Vector2i(frame, fromY), Vector2i(frame + copyWidth, toY));
		if (dst != nullptr)
		{
			for (Int y = fromY; y < toY; ++y, dst += dstPitch)
			{
				const uint8_t *src = m_fog.row(clamp(0, y - org, high - 1));
				const Int outY = max(org - y, y - org - high + 1);
				for (Int x = 0; x < copyWidth; ++x)
				{
					const Int outX = max(org - frame - x, x + frame - org - wide + 1);
					Int level = src[clamp(0, x + frame - org, wide - 1)];
					if (outX > 0 || outY > 0)
						level = (Int)(level * getMarginLight(sqrtf((Real)(sqr(max(outX, 0)) + sqr(max(outY, 0))))));
					((UnsignedInt *)dst)[x] = colors[level];
				}
			}
			pDestSurface->Unlock();
			m_fog.copied();
			++m_fogVersion;
		}
	}

	REF_PTR_RELEASE (pDestSurface);
}

//-----------------------------------------------------------------------------
void W3DShroud::setShroudFilter(Bool enable)
{
	if (enable)
		m_shroudFilter=TextureFilterClass::FILTER_TYPE_DEFAULT;
	else
		m_shroudFilter=TextureFilterClass::FILTER_TYPE_NONE;
}

//-----------------------------------------------------------------------------
///Set render states required to draw shroud pass.
void W3DShroudMaterialPassClass::Install_Materials() const
{
	if (TheTerrainRenderObject->getShroud())
	{
 		W3DShaderManager::setTexture(0,TheTerrainRenderObject->getShroud()->getShroudTexture());
		W3DShaderManager::setShader(W3DShaderManager::ST_SHROUD_TEXTURE, 0);
	}
}

//-----------------------------------------------------------------------------
///Restore render states that W3D doesn't know about.
void W3DShroudMaterialPassClass::UnInstall_Materials() const
{
	W3DShaderManager::resetShader(W3DShaderManager::ST_SHROUD_TEXTURE);
}

//-----------------------------------------------------------------------------
///Set render states required to draw shroud pass.
void W3DMaskMaterialPassClass::Install_Materials() const
{
	W3DShaderManager::setShader(W3DShaderManager::ST_MASK_TEXTURE, 0);
}

//-----------------------------------------------------------------------------
///Restore render states that W3D doesn't know about.
void W3DMaskMaterialPassClass::UnInstall_Materials() const
{
	if (m_allowUninstall)
		W3DShaderManager::resetShader(W3DShaderManager::ST_MASK_TEXTURE);
}
