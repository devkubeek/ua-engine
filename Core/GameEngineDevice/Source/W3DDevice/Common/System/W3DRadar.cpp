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

// FILE: W3DRadar.cpp /////////////////////////////////////////////////////////////////////////////
// Author: Colin Day, January 2002
// Desc:   W3D radar implementation, this has the necessary device dependent drawing
//				 necessary for the radar
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/AudioEventRTS.h"
#include "Common/Debug.h"
#include "Common/GlobalData.h"
#include "Common/GameUtility.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"

#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"

#include "GameClient/Color.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "Common/NameKeyGenerator.h"
#include "GameClient/Image.h"
#include "GameClient/Line2D.h"
#include "GameClient/TerrainVisual.h"
#include "GameClient/Water.h"
#include "W3DDevice/Common/W3DRadar.h"
#include "GameNetwork/UAPause.h"
#include "GameClient/UAHud.h"
#if RTS_ZEROHOUR
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/ScriptEngine.h"
#endif
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "WW3D2/texture.h"
#include "WW3D2/Renderer.h"
#include "WWMath/vector2i.h"



// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
enum { OVERLAY_REFRESH_RATE = 6 };  ///< over updates once this many frames

//-------------------------------------------------------------------------------------------------
/** Is the point legal, that is, inside the resolution of the radar cells */
//-------------------------------------------------------------------------------------------------
inline Bool legalRadarPoint( Int px, Int py )
{

	if( px < 0 || py < 0 || px >= RADAR_CELL_WIDTH || py >= RADAR_CELL_HEIGHT )
		return FALSE;

	return TRUE;

}

//-------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
static WW3DFormat findFormat(const WW3DFormat formats[], WW3DFormat fallback = WW3D_FORMAT_X8R8G8B8)
{
	for( Int i = 0; formats[ i ] != WW3D_FORMAT_UNKNOWN; i++ )
	{

		if( Renderer::Supports_Texture_Format( formats[ i ] ) )
		{

			return formats[ i ];

		}

	}
	// GeneralsX @bugfix W3DRadar: When DXVK/MoltenVK caps query returns no supported
	// format (e.g. CheckDeviceFormat fails on macOS for R8G8B8/R5G6B5), fall back to 
	// the provided fallback which is guaranteed to be supported on any modern Vulkan-capable GPU. 
	// Without this, texture creation silently produces a null D3D texture and crashes later in buildTerrainTexture.
#if !defined(_WIN32)
	fprintf(stderr, "W3DRadar: findFormat: no supported format found in caps query - falling back to %d\n", fallback);
	fflush(stderr);
#endif
	DEBUG_CRASH(("WW3DRadar: No appropriate texture format") );
	return fallback;
}

//-------------------------------------------------------------------------------------------------
/** Find the texture format we're going to use for the radar.  The texture format must
	* be supported by the hardware.  The "more preferred" formats appear at the top of
	* the format tables in order from most preferred to least preferred */
//-------------------------------------------------------------------------------------------------
void W3DRadar::initializeTextureFormats()
{
	const WW3DFormat terrainFormats[] =
	{
		WW3D_FORMAT_R8G8B8,
		WW3D_FORMAT_X8R8G8B8,
		WW3D_FORMAT_R5G6B5,
		WW3D_FORMAT_X1R5G5B5,
		WW3D_FORMAT_UNKNOWN				// keep this one last
	};
	const WW3DFormat overlayFormats[] =
	{
		WW3D_FORMAT_A8R8G8B8,
		WW3D_FORMAT_A4R4G4B4,
		WW3D_FORMAT_UNKNOWN				// keep this one last
	};
	const WW3DFormat shroudFormats[] =
	{
		WW3D_FORMAT_A8R8G8B8,
		WW3D_FORMAT_A4R4G4B4,
		WW3D_FORMAT_UNKNOWN				// keep this one last
	};

	// find a format for the terrain texture
	m_terrainTextureFormat = findFormat(terrainFormats, WW3D_FORMAT_X8R8G8B8);

	// find a format for the overlay texture
	m_overlayTextureFormat = findFormat(overlayFormats, WW3D_FORMAT_A8R8G8B8);

	// find a format for the shroud texture
	m_shroudTextureFormat = findFormat(shroudFormats, WW3D_FORMAT_A8R8G8B8);

}

//-------------------------------------------------------------------------------------------------
/** Delete resources used specifically in this W3D radar implementation */
//-------------------------------------------------------------------------------------------------
void W3DRadar::deleteResources()
{

	//
	// delete terrain resources used
	//
	if( m_terrainTexture )
		m_terrainTexture->Release_Ref();
	m_terrainTexture = nullptr;

	deleteInstance(m_terrainImage);
	m_terrainImage = nullptr;

	//
	// delete overlay resources used
	//
	if( m_overlayTexture )
		m_overlayTexture->Release_Ref();
	m_overlayTexture = nullptr;

	deleteInstance(m_overlayImage);
	m_overlayImage = nullptr;

	//
	// delete shroud resources used
	//
	if( m_shroudTexture )
		m_shroudTexture->Release_Ref();
	m_shroudTexture = nullptr;

	deleteInstance(m_shroudImage);
	m_shroudImage = nullptr;

	DEBUG_ASSERTCRASH(m_shroudSurface == nullptr, ("W3DRadar::deleteResources: m_shroudSurface is expected null"));
	DEBUG_ASSERTCRASH(m_shroudSurfaceBits == nullptr, ("W3DRadar::deleteResources: m_shroudSurfaceBits is expected null"));

}

//-------------------------------------------------------------------------------------------------
/** Reconstruct the view box given the current camera settings */
//-------------------------------------------------------------------------------------------------
void W3DRadar::reconstructViewBox()
{
	m_reconstructViewBox = FALSE;

	Coord3D world[ 4 ];
	ICoord2D radar[ 4 ];
	Int i;

	// Get the 4 points of the view corners in the 3D world at the average Z height in the map
	//
	//  1-------2
	//   \     /
	//    4---3
	if( TheTacticalView->getScreenCornerWorldPointsAtZ(&world[0], &world[1], &world[2], &world[3], getTerrainAverageZ()) == PlaneClass::NO_INTERSECTION )
		return;

	// convert each of the 4 points in the world to radar cell positions
	for( i = 0; i < 4; i++ )
	{

		// first convert to radar cells
 		radar[ i ].x = world[ i ].x / (m_mapExtent.width() / static_cast<float>(RADAR_CELL_WIDTH));
 		radar[ i ].y = world[ i ].y / (m_mapExtent.height() / static_cast<float>(RADAR_CELL_HEIGHT));

		//
		// store these points in the view box array which contains a first position
		// of (0,0) and then offsets for each additional entry point
		//
		if( i == 0 )
		{

			m_viewBox[ i ].x = 0;
			m_viewBox[ i ].y = 0;

		}
		else
		{

			m_viewBox[ i ].x = radar[ i ].x - radar[ i - 1 ].x;
			m_viewBox[ i ].y = radar[ i ].y - radar[ i - 1 ].y;

		}

	}

}

//-------------------------------------------------------------------------------------------------
/** Convert radar position to actual pixel coord */
//-------------------------------------------------------------------------------------------------
void W3DRadar::radarToPixel( const ICoord2D *radar, ICoord2D *pixel,
														 Int radarUpperLeftX, Int radarUpperLeftY,
														 Int radarWidth, Int radarHeight )
{

	// sanity
	if( radar == nullptr || pixel == nullptr )
		return;

	pixel->x = (radar->x * radarWidth / static_cast<float>(RADAR_CELL_WIDTH)) + radarUpperLeftX;
	// note the "inverted" y here to orient the way our world looks with +x=right and -y=down
	pixel->y = ((static_cast<float>(RADAR_CELL_HEIGHT) - 1 - radar->y) * radarHeight / static_cast<float>(RADAR_CELL_HEIGHT)) + radarUpperLeftY;

}


//-------------------------------------------------------------------------------------------------
/** Draw a hero icon at a position, given radar box upper left location and dimensions.  */
//-------------------------------------------------------------------------------------------------
void W3DRadar::drawHeroIcon( Int pixelX, Int pixelY, Int width, Int height, const Coord3D *pos )
{
	// get the hero icon image
	static const Image *image = (Image *)TheMappedImageCollection->findImageByName("HeroReticle");
	if (image != nullptr)
	{
		// convert world to radar coords
		ICoord2D ulRadar;
		ulRadar.x = pos->x / (m_mapExtent.width() / static_cast<float>(RADAR_CELL_WIDTH));
		ulRadar.y = pos->y / (m_mapExtent.height() / static_cast<float>(RADAR_CELL_HEIGHT));

		// convert radar to screen coords
		ICoord2D offsetScreen;
		radarToPixel( &ulRadar, &offsetScreen, pixelX, pixelY, width, height );

		// shift from an upper left to a center focus for the icon
		int iconWidth = image->getImageWidth();
		int iconHeight = image->getImageHeight();
		offsetScreen.x -= (iconWidth / 2) - 1;
		offsetScreen.y -= iconHeight / 2;

		// draw the icon
		TheDisplay->drawImage( image, offsetScreen.x , offsetScreen.y, offsetScreen.x + iconWidth, offsetScreen.y + iconHeight );
	}
}

//-------------------------------------------------------------------------------------------------
/** Draw a "box" into the texture passed in that represents the viewable area for
	* the tactical display into the game world */
//-------------------------------------------------------------------------------------------------
void W3DRadar::drawViewBox( Int pixelX, Int pixelY, Int width, Int height )
{
	// UA build: what the camera sees: bright corners, a thin line between them and a breath of light inside. A dark edge
	// keeps it apart from the yellow and coloured marks on any ground
	ICoord2D screen;
	Coord3D world;
	TheTacticalView->getOrigin( &screen.x, &screen.y );
	if( TheTacticalView->screenToWorldAtZ( &screen, &world, getTerrainAverageZ() ) == PlaneClass::NO_INTERSECTION )
		return;

	// the lines may run over the whole window of the radar, not only over the picture of the map
	IRegion2D clip;
	ICoord2D size;
	m_radarWindow->winGetSize( &size.x, &size.y );
	m_radarWindow->winGetScreenPosition( &clip.lo.x, &clip.lo.y );
	clip.hi.x = clip.lo.x + size.x;
	clip.hi.y = clip.lo.y + size.y;

	// upper left, upper right, lower right, lower left
	ICoord2D radar, p[ 4 ];
	radar.x = world.x / (m_mapExtent.width() / static_cast<float>(RADAR_CELL_WIDTH));
	radar.y = world.y / (m_mapExtent.height() / static_cast<float>(RADAR_CELL_HEIGHT));
	for( Int i = 0; i < 4; ++i )
	{
		radar.x += m_viewBox[ i ].x;
		radar.y += m_viewBox[ i ].y;
		radarToPixel( &radar, &p[ i ], pixelX, pixelY, width, height );
	}

	const Real unit = max( 1.0f, size.x / 282.0f );
	const auto line = [ & ]( Real x0, Real y0, Real x1, Real y1, Real wide, Color c )
	{
		ICoord2D from = { (Int)(x0 + 0.5f), (Int)(y0 + 0.5f) }, to = { (Int)(x1 + 0.5f), (Int)(y1 + 0.5f) }, a, b;
		if( ClipLine2D( &from, &to, &a, &b, &clip ) )
			TheDisplay->drawLine( a.x, a.y, b.x, b.y, wide, c );
	};

	// the light inside, in rows: the shape is a trapezium, seldom more than fifty pixels high
	Int top = p[ 0 ].y, bottom = p[ 0 ].y;
	for( Int i = 1; i < 4; ++i )
	{
		top = min( top, p[ i ].y );
		bottom = max( bottom, p[ i ].y );
	}
	const Int row = max( 2, (bottom - top) / 24 );
	for( Int y = max( top, clip.lo.y ); y < min( bottom, clip.hi.y ); y += row )
	{
		const Real at = y + row * 0.5f;
		Real left = 1e9f, right = -1e9f;
		for( Int i = 0; i < 4; ++i )
		{
			const ICoord2D &a = p[ i ], &b = p[ (i + 1) & 3 ];
			if( (a.y <= at) == (b.y <= at) )
				continue;
			const Real x = a.x + (at - a.y) * (b.x - a.x) / (b.y - a.y);
			left = min( left, x );
			right = max( right, x );
		}
		const Int x0 = max( clip.lo.x, (Int)left ), x1 = min( clip.hi.x, (Int)right );
		if( x1 > x0 )
			TheDisplay->drawFillRect( x0, y, x1 - x0, min( row, min( bottom, clip.hi.y ) - y ), GameMakeColor( 255, 250, 232, 30 ) );
	}

	const Color dark = GameMakeColor( 8, 10, 10, 210 ), thin = GameMakeColor( 255, 250, 232, 120 ), bright = GameMakeColor( 255, 251, 238, 255 );
	for( Int i = 0; i < 4; ++i )
	{
		const ICoord2D &a = p[ i ], &b = p[ (i + 1) & 3 ];
		line( a.x, a.y, b.x, b.y, 3.0f * unit, GameMakeColor( 8, 10, 10, 90 ) );
		line( a.x, a.y, b.x, b.y, unit, thin );
	}
	for( Int pass = 0; pass < 2; ++pass )
		for( Int i = 0; i < 4; ++i )
			for( Int n = 1; n <= 3; n += 2 )
			{
				const ICoord2D &a = p[ i ], &b = p[ (i + n) & 3 ];
				const Real dx = b.x - a.x, dy = b.y - a.y, length = sqrtf( dx * dx + dy * dy );
				if( length < 1.0f )
					continue;
				const Real part = min( 0.36f, 13.0f * unit / length ), out = pass ? 0.0f : unit / length;
				line( a.x - dx * out, a.y - dy * out, a.x + dx * (part + out), a.y + dy * (part + out), (pass ? 2.0f : 4.0f) * unit, pass ? bright : dark );
			}
}

// ------------------------------------------------------------------------------------------------
/// UA build: a sign that closes in on its place: a ring for an attack and the like, a diamond for the beacon of a friend
static void uaDrawPulse( const ICoord2D& at, Int size, Color bright, Color deep, Bool diamond, Int pixelX, Int pixelY, Int width, Int height, const IRegion2D& clip )
{
	const Real unit = max( 1.0f, width / 282.0f ), x = pixelX + (at.x + 0.5f) * width / RADAR_CELL_WIDTH, y = pixelY + (RADAR_CELL_HEIGHT - 0.5f - at.y) * height / RADAR_CELL_HEIGHT;
	const Int sides = diamond ? 4 : 20;
	const Real reach = size * (Real)width / RADAR_CELL_WIDTH;
	UnsignedByte r, g, b, a;
	GameGetColorComponents( bright, &r, &g, &b, &a );
	for( Int pass = 0; pass < 2; ++pass )
		for( Int i = 0; i < sides; ++i )
		{
			const Real t0 = 2.0f * PI * i / sides, t1 = 2.0f * PI * (i + 1) / sides;
			ICoord2D from = { (Int)(x + reach * sinf( t0 )), (Int)(y - reach * cosf( t0 )) }, to = { (Int)(x + reach * sinf( t1 )), (Int)(y - reach * cosf( t1 )) }, p, q;
			if( ClipLine2D( &from, &to, &p, &q, const_cast<IRegion2D *>( &clip ) ) )
				TheDisplay->drawLine( p.x, p.y, q.x, q.y, (pass ? 2.0f : 4.0f) * unit, pass ? (i & 1 ? deep : bright) : GameMakeColor( 8, 10, 10, a / 2 ) );
		}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DRadar::drawSingleBeaconEvent( Int pixelX, Int pixelY, Int width, Int height, Int index )
{
	RadarEvent *event = &(m_event[index]);
	Color startColor, endColor;
	UnsignedInt currentFrame = TheGameLogic->getFrame();
	UnsignedInt frameDiff;							// frames the event has been alive for
	Real maxEventSize = width / 10.0f;   // max size of the event marker
	Int minEventSize = 6;     // min size of the event marker
	Int eventSize;									 // current size of a marker to draw
	const Real TIME_FROM_FULL_SIZE_TO_SMALL_SIZE = static_cast<float>(LOGICFRAMES_PER_SECOND) * 1.5;
	UnsignedByte r, g, b, a;

	// setup screen clipping region
	IRegion2D clipRegion;
	clipRegion.lo.x = pixelX;
	clipRegion.lo.y = pixelY;
	clipRegion.hi.x = pixelX + width;
	clipRegion.hi.y = pixelY + height;

	// get the difference in frame from the current frame to the frame we were created on
	frameDiff = currentFrame - event->createFrame;

	// compute the size of the event marker, it is largest when it starts and smallest at the end
	eventSize = REAL_TO_INT( maxEventSize * ( 1.0f - frameDiff / TIME_FROM_FULL_SIZE_TO_SMALL_SIZE) );

	// we never let the event size get too small
	if( eventSize < minEventSize )
		eventSize = minEventSize;

	//
	// make the colors we're going to use, when we're at our smallest size we will start to
	// fade the alpha away to transparent so that at our lifetime frame we are completely gone
	//

	// color 1 ------------------
	r = event->color1.red;
	g = event->color1.green;
	b = event->color1.blue;
	a = event->color1.alpha;
	if( currentFrame > event->fadeFrame )
	{

		a = REAL_TO_UNSIGNEDBYTE( (Real)a * (1.0f - (Real)(currentFrame - event->fadeFrame) /
																								(Real)(event->dieFrame - event->fadeFrame) ) );

	}
	startColor = GameMakeColor( r, g, b, a );

	// color 2 ------------------
	r = event->color2.red;
	g = event->color2.green;
	b = event->color2.blue;
	a = event->color2.alpha;
	if( currentFrame > event->fadeFrame )
	{

		a = REAL_TO_UNSIGNEDBYTE( (Real)a * (1.0f - (Real)(currentFrame - event->fadeFrame) /
																								(Real)(event->dieFrame - event->fadeFrame) ) );

	}
	endColor = GameMakeColor( r, g, b, a );

	uaDrawPulse( event->radarLoc, eventSize, startColor, endColor, TRUE, pixelX, pixelY, width, height, clipRegion );
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DRadar::drawSingleGenericEvent( Int pixelX, Int pixelY, Int width, Int height, Int index )
{
	RadarEvent *event = &(m_event[index]);
	Color startColor, endColor;
	UnsignedInt currentFrame = TheGameLogic->getFrame();
	UnsignedInt frameDiff;							// frames the event has been alive for
	Real maxEventSize = width / 2.0f;   // max size of the event marker
	Int minEventSize = 6;     // min size of the event marker
	Int eventSize;									 // current size of a marker to draw
	const Real TIME_FROM_FULL_SIZE_TO_SMALL_SIZE = static_cast<float>(LOGICFRAMES_PER_SECOND) * 1.5;
	UnsignedByte r, g, b, a;

	// setup screen clipping region
	IRegion2D clipRegion;
	clipRegion.lo.x = pixelX;
	clipRegion.lo.y = pixelY;
	clipRegion.hi.x = pixelX + width;
	clipRegion.hi.y = pixelY + height;

	// get the difference in frame from the current frame to the frame we were created on
	frameDiff = currentFrame - event->createFrame;

	// compute the size of the event marker, it is largest when it starts and smallest at the end
	eventSize = REAL_TO_INT( maxEventSize * ( 1.0f - frameDiff / TIME_FROM_FULL_SIZE_TO_SMALL_SIZE) );

	// we never let the event size get too small
	if( eventSize < minEventSize )
		eventSize = minEventSize;

	//
	// make the colors we're going to use, when we're at our smallest size we will start to
	// fade the alpha away to transparent so that at our lifetime frame we are completely gone
	//

	// color 1 ------------------
	r = event->color1.red;
	g = event->color1.green;
	b = event->color1.blue;
	a = event->color1.alpha;
	if( currentFrame > event->fadeFrame )
	{

		a = REAL_TO_UNSIGNEDBYTE( (Real)a * (1.0f - (Real)(currentFrame - event->fadeFrame) /
																								(Real)(event->dieFrame - event->fadeFrame) ) );

	}
	startColor = GameMakeColor( r, g, b, a );

	// color 2 ------------------
	r = event->color2.red;
	g = event->color2.green;
	b = event->color2.blue;
	a = event->color2.alpha;
	if( currentFrame > event->fadeFrame )
	{

		a = REAL_TO_UNSIGNEDBYTE( (Real)a * (1.0f - (Real)(currentFrame - event->fadeFrame) /
																								(Real)(event->dieFrame - event->fadeFrame) ) );

	}
	endColor = GameMakeColor( r, g, b, a );

	uaDrawPulse( event->radarLoc, eventSize, startColor, endColor, FALSE, pixelX, pixelY, width, height, clipRegion );
}

//-------------------------------------------------------------------------------------------------
/** Draw all the radar events */
//-------------------------------------------------------------------------------------------------
void W3DRadar::drawEvents( Int pixelX, Int pixelY, Int width, Int height )
{
	Int i;

	for( i = 0;  i < MAX_RADAR_EVENTS; i++ )
	{

		// only 'active' events actually have something to draw
		if( m_event[ i ].active == TRUE && m_event[ i ].type != RADAR_EVENT_FAKE )
		{

			// if we haven't played the sound for this event, do it now that we can see it
			if( m_event[ i ].soundPlayed == FALSE && m_event[i].type != RADAR_EVENT_BEACON_PULSE )
			{
				static AudioEventRTS eventSound("RadarEvent");
				TheAudio->addAudioEvent( &eventSound );

			}

			m_event[ i ].soundPlayed = TRUE;

			if ( m_event[ i ].type == RADAR_EVENT_BEACON_PULSE )
				drawSingleBeaconEvent( pixelX, pixelY, width, height, i );
			else
				drawSingleGenericEvent( pixelX, pixelY, width, height, i );

		}

	}

}


//-------------------------------------------------------------------------------------------------
/** Draw all the radar icons */
//-------------------------------------------------------------------------------------------------
#if RTS_ZEROHOUR
// UA build: the shop drones of the Rubizh mode (UA_RzDrone*) show on the radar as a drone mark in the colour of
// their side, blue for the West and red for the East, like wards on the Dota minimap
static Bool uaDroneSideIsEast(const Player *owner, Bool *known)
{
	*known = FALSE;
	if (owner == nullptr || ThePlayerList == nullptr || TheScriptEngine == nullptr)
		return FALSE;
	for (Int n = 0; n < 8; ++n)
	{
		AsciiString nm; nm.format("player%d", n);
		if (ThePlayerList->findPlayerWithNameKey(NAMEKEY(nm)) != owner)
			continue;
		AsciiString fw; fw.format("RzP%dW", n);
		AsciiString fe; fe.format("RzP%dE", n);
		if (TheScriptEngine->uaGetFlag(fw)) { *known = TRUE; return FALSE; }
		if (TheScriptEngine->uaGetFlag(fe)) { *known = TRUE; return TRUE; }
	}
	return FALSE;
}

// UA build: 1 = trench of a lane, 2 = tower of a gate, 0 = anything else. They get a mark of their own, see drawIcons()
static Int uaTrenchKind( const Object *obj )
{
	// the map names them Rz, side W or E, L for a trench of a lane or G for a gate gun, lane, place in the lane
	const char *name = obj->getName().str();
	if (!obj->isKindOf(KINDOF_STRUCTURE) || name[0] != 'R' || name[1] != 'z' || (name[2] != 'W' && name[2] != 'E'))
		return 0;
	return name[3] == 'L' ? 1 : name[3] == 'G' ? 2 : 0;
}

// UA build: houses of nobody on the Rubizh map were white dots, stronger than troops and trenches. What can be taken or gives money stays
static Bool uaIsScenery( const Object *obj )
{
	// the houses belong to a player of the map, not to the neutral one
	return obj->isKindOf(KINDOF_STRUCTURE) && UAHud_sideOfObject(obj) == 0 && !obj->isKindOf(KINDOF_TECH_BUILDING) && !obj->isKindOf(KINDOF_SUPPLY_SOURCE);
}

// UA build: a house of the map that troops may enter. While somebody is inside it belongs to him, else to nobody
static Bool uaIsHouse( const Object *obj )
{
	const ContainModuleInterface *contain = obj->getContain();
	return contain && contain->isGarrisonable() && obj->isKindOf(KINDOF_STRUCTURE) && uaTrenchKind(obj) == 0 && !obj->isKindOf(KINDOF_TECH_BUILDING)
		&& strcmp(obj->getTemplate()->getDefaultOwningSide().str(), "Civilian") == 0;
}

// UA build: side of the troops in a house as far as this player knows it, 0 = looks empty. An ambush of hidden soldiers does not give itself away
static Int uaHouseSide( const Object *house, const Player *viewer )
{
	const ContainModuleInterface *contain = house->getContain();
	if (contain->getContainCount() == 0)
		return 0;
	// who watches without an army sees everything
	if (viewer && viewer->isPlayerActive() && contain->getApparentControllingPlayer(viewer) != house->getControllingPlayer())
		return 0;
	return UAHud_sideOfObject(house);
}

#endif

void W3DRadar::drawIcons( Int pixelX, Int pixelY, Int width, Int height )
{
	Player *player = rts::getObservedOrLocalPlayer();
	// UA build: team drawing strokes
	{
		const UADrawStroke *strokes = nullptr;
		Int ns = UADraw_strokes(&strokes);
		for (Int si = 0; si < ns; ++si)
		{
			const UADrawStroke &st = strokes[si];
			Real al = UADraw_alpha(st);
			UnsignedByte r, g, b, a;
			GameGetColorComponents((Color)st.color, &r, &g, &b, &a);
			Color col = GameMakeColor(r, g, b, (UnsignedByte)(255 * al));
			ICoord2D prev = {0, 0};
			if (UADraw_isPing(st))
			{
				ICoord2D rr, c;
				rr.x = st.x[0] / (m_mapExtent.width() / static_cast<float>(RADAR_CELL_WIDTH));
				rr.y = st.y[0] / (m_mapExtent.height() / static_cast<float>(RADAR_CELL_HEIGHT));
				radarToPixel(&rr, &c, pixelX, pixelY, width, height);
				const Real full = height * 0.09f;
				enum { SEG = 20 };
				for (Int ring = 0; ring < 2; ++ring)
				{
					Real rad, ra;
					UAPing_ring(st, ring, &rad, &ra);
					const Color rc = GameMakeColor(r, g, b, (UnsignedByte)(255 * ra));
					for (Int k = 0; k <= SEG; ++k)
					{
						const Real an = 2.0f * PI * k / SEG;
						ICoord2D pp;
						pp.x = c.x + (Int)(full * rad * cosf(an));
						pp.y = c.y + (Int)(full * rad * sinf(an));
						// keep the ring inside the minimap
						pp.x = pp.x < pixelX ? pixelX : (pp.x > pixelX + width ? pixelX + width : pp.x);
						pp.y = pp.y < pixelY ? pixelY : (pp.y > pixelY + height ? pixelY + height : pp.y);
						if (k > 0)
							TheDisplay->drawLine(prev.x, prev.y, pp.x, pp.y, 2.0f, rc);
						prev = pp;
					}
				}
				const Int d = height > 300 ? 3 : 2;
				TheDisplay->drawFillRect(c.x - d, c.y - d, 2 * d, 2 * d, col);
				continue;
			}
			for (Int i = 0; i < st.n; ++i)
			{
				ICoord2D rr, pp;
				rr.x = st.x[i] / (m_mapExtent.width() / static_cast<float>(RADAR_CELL_WIDTH));
				rr.y = st.y[i] / (m_mapExtent.height() / static_cast<float>(RADAR_CELL_HEIGHT));
				radarToPixel(&rr, &pp, pixelX, pixelY, width, height);
				if (i > 0)
					TheDisplay->drawLine(prev.x, prev.y, pp.x, pp.y, 2.0f, col);
				prev = pp;
			}
		}
	}
#if RTS_ZEROHOUR
	// the trenches of the lanes and the towers of the gates: squares in the colour of their side. The bar on top says
	// which ones stand, so nothing is given away. They are not on the list of the radar, the map knows them by name
	if (UAHud_fixedCamera() && TheScriptEngine)
		for (Int i = 0; i < 2 * 3 * 5; ++i)
		{
			const Bool gate = i % 5 >= 3;
			AsciiString unit;
			unit.format("Rz%c%c%d%d", i >= 15 ? 'E' : 'W', gate ? 'G' : 'L', i / 5 % 3, gate ? i % 5 - 3 : i % 5);
			const Object *obj = TheScriptEngine->getUnitNamed(unit);
			if (!obj || obj->isEffectivelyDead())
				continue;
			ICoord2D tr, tc;
			tr.x = obj->getPosition()->x / (m_mapExtent.width() / static_cast<float>(RADAR_CELL_WIDTH));
			tr.y = obj->getPosition()->y / (m_mapExtent.height() / static_cast<float>(RADAR_CELL_HEIGHT));
			radarToPixel(&tr, &tc, pixelX, pixelY, width, height);
			const Int half = max(2, REAL_TO_INT(height * (gate ? 0.012f : 0.019f) + 0.5f)), line = max(1, height / 200);
			const Int side = UAHud_sideOfObject(obj);
			TheDisplay->drawFillRect(tc.x - half - line, tc.y - half - line, 2 * (half + line), 2 * (half + line), GameMakeColor(10, 12, 10, 235));
			TheDisplay->drawFillRect(tc.x - half, tc.y - half, 2 * half, 2 * half,
				side == 1 ? GameMakeColor(92, 152, 255, 255) : side == 2 ? GameMakeColor(236, 78, 58, 255) : GameMakeColor(150, 154, 138, 255));
		}

	const RadarObject *lists[2] = { m_objectList, m_localObjectList };
	for (Int li = 0; li < 2; ++li)
	{
		for (const RadarObject *rObj = lists[li]; rObj; rObj = rObj->friend_getNext())
		{
			const Object *obj = rObj->friend_getObject();
			// a prize crate: a gold box, blinking softly, until somebody takes it
			if (obj && (obj->getTemplate()->getName().startsWith("UA_Drop") || obj->getTemplate()->getName().startsWith("UA_AfCrate")))
			{
				const Coord3D *cp = obj->getPosition();
				ICoord2D cr, cc;
				cr.x = cp->x / (m_mapExtent.width() / static_cast<float>(RADAR_CELL_WIDTH));
				cr.y = cp->y / (m_mapExtent.height() / static_cast<float>(RADAR_CELL_HEIGHT));
				radarToPixel(&cr, &cc, pixelX, pixelY, width, height);
				const Bool bright = (TheGameClient->getFrame() / 20) % 2 == 0;
				TheDisplay->drawFillRect(cc.x - 5, cc.y - 5, 10, 10, GameMakeColor(10, 12, 10, 255));
				TheDisplay->drawFillRect(cc.x - 4, cc.y - 4, 8, 8, bright ? GameMakeColor(255, 214, 70, 255) : GameMakeColor(190, 140, 30, 255));
				continue;
			}
			if (obj == nullptr || !obj->getTemplate()->getName().startsWith("UA_RzDrone"))
				continue;
			if (!canRenderObject(rObj, player))
				continue;
			const Coord3D *pos = obj->getPosition();
			ICoord2D r, c;
			r.x = pos->x / (m_mapExtent.width() / static_cast<float>(RADAR_CELL_WIDTH));
			r.y = pos->y / (m_mapExtent.height() / static_cast<float>(RADAR_CELL_HEIGHT));
			radarToPixel(&r, &c, pixelX, pixelY, width, height);
			Bool known = FALSE;
			Bool east = uaDroneSideIsEast(obj->getControllingPlayer(), &known);
			Color col = !known ? rObj->getColor() : (east ? GameMakeColor(220, 60, 50, 255) : GameMakeColor(70, 140, 240, 255));
			Color dark = GameMakeColor(10, 12, 10, 230);
			const Int a = 4;
			// a quadcopter mark: an X of arms with a body in the middle, outlined for contrast
			TheDisplay->drawLine(c.x - a, c.y - a, c.x + a, c.y + a, 3.0f, dark);
			TheDisplay->drawLine(c.x - a, c.y + a, c.x + a, c.y - a, 3.0f, dark);
			TheDisplay->drawLine(c.x - a, c.y - a, c.x + a, c.y + a, 1.5f, col);
			TheDisplay->drawLine(c.x - a, c.y + a, c.x + a, c.y - a, 1.5f, col);
			TheDisplay->drawFillRect(c.x - 2, c.y - 2, 5, 5, dark);
			TheDisplay->drawFillRect(c.x - 1, c.y - 1, 3, 3, col);
		}
	}
#endif
	for (RadarObject *heroObj = m_localObjectList; heroObj; heroObj = heroObj->friend_getNext())
	{
		const Object *obj = heroObj->friend_getObject();

		if (!obj->isHero())
			continue;

		if (!canRenderObject(heroObj, player))
			continue;

		drawHeroIcon(pixelX, pixelY, width, height, obj->getPosition());
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DRadar::updateObjectTexture(TextureClass *texture)
{
	// reset the overlay texture
	SurfaceClass *surface = texture->Get_Surface_Level();
	surface->Clear();
	REF_PTR_RELEASE(surface);

	// rebuild the object overlay
	renderObjectList( m_objectList, texture );
	renderObjectList( m_localObjectList, texture );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Bool W3DRadar::canRenderObject( const RadarObject *rObj, const Player *localPlayer )
{
	if (rObj->isTemporarilyHidden())
	{
		return false;
	}

	const Int playerIndex = localPlayer->getPlayerIndex();
	const Object *obj = rObj->friend_getObject();

	//
	// check for shrouded status
	// if object is fogged or shrouded, don't render it
	//
	if (obj->getShroudedStatus(playerIndex) > OBJECTSHROUD_PARTIAL_CLEAR)
	{
		return false;
	}

	//
	// objects with a local only unit priority will only appear on the radar if they
	// are controlled by the local player, or if the local player is an observer (cause
	// they are godlike and can see everything)
	//
	if (obj->getRadarPriority() == RADAR_PRIORITY_LOCAL_UNIT_ONLY &&
		obj->getControllingPlayer() != localPlayer &&
		localPlayer->isPlayerActive() )
	{
		return false;
	}

	//
	// ML-- What the heck is this? local-only and neutral-observer-viewed units are stealthy?? Since when?
	// Now it twinkles for any stealthed object, whether locally controlled or neutral-observer-viewed
	//
	if (TheControlBar->getCurrentlyViewedPlayerRelationship(obj->getTeam()) == ENEMIES &&
		obj->testStatus( OBJECT_STATUS_STEALTHED ) &&
		!obj->testStatus( OBJECT_STATUS_DETECTED ) &&
		!obj->testStatus( OBJECT_STATUS_DISGUISED ) )
	{
		return false;
	}

	return true;
}

//-------------------------------------------------------------------------------------------------
/** Render an object list into the texture passed in */
//-------------------------------------------------------------------------------------------------
void W3DRadar::renderObjectList( const RadarObject *listHead, TextureClass *texture )
{

	// sanity
	if( listHead == nullptr || texture == nullptr )
		return;

	// get surface for texture to render into
	SurfaceClass *surface = texture->Get_Surface_Level();

	// loop through all objects and draw
	ICoord2D radarPoint;

	Player *player = rts::getObservedOrLocalPlayer();

	SurfaceClass::SurfaceDescription surfaceDesc;
	surface->Get_Description(surfaceDesc);
	int pitch;
	void *pBits = surface->Lock(&pitch);
	const unsigned int bytesPerPixel = Get_Bytes_Per_Pixel(surfaceDesc.Format);
#if RTS_ZEROHOUR
	const Bool onRubizh = UAHud_fixedCamera();
#endif

	for( const RadarObject *rObj = listHead; rObj; rObj = rObj->friend_getNext() )
	{
		if (!canRenderObject(rObj, player))
			continue;

		// get object position
		const Object *obj = rObj->friend_getObject();
#if RTS_ZEROHOUR
		// UA build: only houses with troops inside, and trenches have a mark of their own
		const Bool house = onRubizh && uaIsHouse(obj);
		const Int houseSide = house ? uaHouseSide(obj, player) : 0;
		if (house ? houseSide == 0 : onRubizh && (uaIsScenery(obj) || uaTrenchKind(obj) != 0))
			continue;
#endif
		const Coord3D *pos = obj->getPosition();

		// compute object position as a radar blip
		radarPoint.x = pos->x / (m_mapExtent.width() / static_cast<float>(RADAR_CELL_WIDTH));
		radarPoint.y = pos->y / (m_mapExtent.height() / static_cast<float>(RADAR_CELL_HEIGHT));

		// get the color we're going to draw in
		Color argbColor = rObj->getColor();
#if RTS_ZEROHOUR
		// UA build: supplies and what can be taken belong to nobody: the colour of money, white stood out more than troops
		if (house)
			argbColor = houseSide == 1 ? GameMakeColor(78, 138, 240, 255) : GameMakeColor(222, 74, 56, 255);
		else if (onRubizh && UAHud_sideOfObject(obj) == 0)
			argbColor = GameMakeColor(206, 170, 88, 255);
#endif

		// adjust the alpha for stealth units so they "fade/blink" on the radar for the controller
		// if( obj->getRadarPriority() == RADAR_PRIORITY_LOCAL_UNIT_ONLY )
		// ML-- What the heck is this? local-only and neutral-observer-viewed units are stealthy?? Since when?
		// Now it twinkles for any stealthed object, whether locally controlled or neutral-observer-viewed
		if( obj->testStatus( OBJECT_STATUS_STEALTHED ) )
		{
			UnsignedByte r, g, b, a;
			GameGetColorComponents( argbColor, &r, &g, &b, &a );

			const UnsignedInt framesForTransition = LOGICFRAMES_PER_SECOND;
			const UnsignedByte minAlpha = 32;

			Real alphaScale = INT_TO_REAL(TheGameLogic->getFrame() % framesForTransition) / (framesForTransition / 2.0f);
			if( alphaScale > 0.0f )
				a = REAL_TO_UNSIGNEDBYTE( ((alphaScale - 1.0f) * (255.0f - minAlpha)) + minAlpha );
			else
				a = REAL_TO_UNSIGNEDBYTE( (alphaScale * (255.0f - minAlpha)) + minAlpha );
			argbColor = GameMakeColor( r, g, b, a );

		}

		const unsigned int pixelColor = ARGB_Color_To_WW3D_Color(surfaceDesc.Format, argbColor);

		// draw the blip, but make sure the points are legal
		if( legalRadarPoint( radarPoint.x, radarPoint.y ) )
			surface->Draw_Pixel( radarPoint.x, radarPoint.y, pixelColor, bytesPerPixel, pBits, pitch );

		radarPoint.y++;
		if( legalRadarPoint( radarPoint.x, radarPoint.y ) )
			surface->Draw_Pixel( radarPoint.x, radarPoint.y, pixelColor, bytesPerPixel, pBits, pitch );

		radarPoint.x++;
		if( legalRadarPoint( radarPoint.x, radarPoint.y ) )
			surface->Draw_Pixel( radarPoint.x, radarPoint.y, pixelColor, bytesPerPixel, pBits, pitch );

		radarPoint.y--;
		if( legalRadarPoint( radarPoint.x, radarPoint.y ) )
			surface->Draw_Pixel( radarPoint.x, radarPoint.y, pixelColor, bytesPerPixel, pBits, pitch );

	}

	surface->Unlock();
	REF_PTR_RELEASE(surface);

}

//-------------------------------------------------------------------------------------------------
/** Shade the color passed in using the height parameter to lighten and darken it.  Colors
	* will be interpolated using the value "height" across the range from loZ to hiZ.  The
	* midZ is the "middle" point, height values above it will be lightened, while
	* lower ones are darkened. */
//-------------------------------------------------------------------------------------------------
void W3DRadar::interpolateColorForHeight( RGBColor *color,
																					Real height,
																					Real hiZ,
																					Real midZ,
																					Real loZ )
{
	const Real howBright = 0.95f;  // bigger is brighter (0.0 to 1.0)
	const Real howDark   = 0.60f;  // bigger is darker (0.0 to 1.0)

	// sanity on map height (flat maps bomb)
	if (hiZ == midZ)
		hiZ = midZ+0.1f;
	if (midZ == loZ)
		loZ = midZ-0.1f;
	if (hiZ == loZ)
		hiZ = loZ+0.2f;

	Real t;
	RGBColor colorTarget;

	// if "over" the middle height, interpolate lighter
	if( height >= midZ )
	{

		// how far are we from the middleZ towards the hi Z
		t = (height - midZ) / (hiZ - midZ);

		// compute what our "lightest" color possible we want to use is
		colorTarget.red = color->red + (1.0f - color->red) * howBright;
		colorTarget.green = color->green + (1.0f - color->green) * howBright;
		colorTarget.blue = color->blue + (1.0f - color->blue) * howBright;

	}
	else  // interpolate darker
	{

		// how far are we from the middleZ towards the low Z
		t = (midZ - height) / (midZ - loZ);

		// compute what the "darkest" color possible we want to use is
		colorTarget.red = color->red + (0.0f - color->red) * howDark;
		colorTarget.green = color->green + (0.0f - color->green) * howDark;
		colorTarget.blue = color->blue + (0.0f - color->blue) * howDark;

	}

	// interpolate toward the target color
	color->red = color->red + (colorTarget.red - color->red) * t;
	color->green = color->green + (colorTarget.green - color->green) * t;
	color->blue = color->blue + (colorTarget.blue - color->blue) * t;

	// keep the color real
	if( color->red < 0.0f )
		color->red = 0.0f;
	if( color->red > 1.0f )
		color->red = 1.0f;
	if( color->green < 0.0f )
		color->green = 0.0f;
	if( color->green > 1.0f )
		color->green = 1.0f;
	if( color->blue < 0.0f )
		color->blue = 0.0f;
	if( color->blue > 1.0f )
		color->blue = 1.0f;

}

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC METHODS /////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
W3DRadar::W3DRadar()
{

	m_terrainTextureFormat = WW3D_FORMAT_UNKNOWN;
	m_terrainImage = nullptr;
	m_terrainTexture = nullptr;

	m_overlayTextureFormat = WW3D_FORMAT_UNKNOWN;
	m_overlayImage = nullptr;
	m_overlayTexture = nullptr;

	m_shroudTextureFormat = WW3D_FORMAT_UNKNOWN;
	m_shroudImage = nullptr;
	m_shroudTexture = nullptr;
	m_shroudSurface = nullptr;
	m_shroudSurfaceBits = nullptr;
	m_shroudSurfacePitch = 0;
	m_shroudSurfaceFormat = WW3D_FORMAT_UNKNOWN;
	m_shroudSurfacePixelSize = 0;
	m_shroudVersion = 0;

	m_textureWidth = RADAR_CELL_WIDTH;
	m_textureHeight = RADAR_CELL_HEIGHT;

	m_reconstructViewBox = TRUE;

	for( Int i = 0; i < 4; i++ )
	{
		m_viewBox[ i ].zero();
	}

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
W3DRadar::~W3DRadar()
{

	// delete resources used for the W3D radar
	deleteResources();

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DRadar::xfer( Xfer *xfer )
{
	Radar::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
/** Radar initialization */
//-------------------------------------------------------------------------------------------------
void W3DRadar::init()
{
	ICoord2D size;
	Region2D uv;

	// extending functionality
	Radar::init();

	// gather specific texture format information
	initializeTextureFormats();

	// allocate our terrain texture
	// poolify
	m_terrainTexture = MSGNEW("TextureClass") TextureClass( m_textureWidth, m_textureHeight,
																			 m_terrainTextureFormat, MIP_LEVELS_1 );
	DEBUG_ASSERTCRASH( m_terrainTexture, ("W3DRadar: Unable to allocate terrain texture") );

	// allocate our overlay texture
	m_overlayTexture = MSGNEW("TextureClass") TextureClass( m_textureWidth, m_textureHeight,
																			 m_overlayTextureFormat, MIP_LEVELS_1 );
	DEBUG_ASSERTCRASH( m_overlayTexture, ("W3DRadar: Unable to allocate overlay texture") );

	// set filter type for the overlay texture, try it and see if you like it, I don't ;)
//	m_overlayTexture->Set_Min_Filter( TextureFilterClass::FILTER_TYPE_NONE );
//	m_overlayTexture->Set_Mag_Filter( TextureFilterClass::FILTER_TYPE_NONE );

	// allocate our shroud texture
	m_shroudTexture = MSGNEW("TextureClass") TextureClass( m_textureWidth, m_textureHeight,
																			 m_shroudTextureFormat, MIP_LEVELS_1 );
	DEBUG_ASSERTCRASH( m_shroudTexture, ("W3DRadar: Unable to allocate shroud texture") );
	m_shroudTexture->Get_Filter().Set_Min_Filter( TextureFilterClass::FILTER_TYPE_DEFAULT );
	m_shroudTexture->Get_Filter().Set_Mag_Filter( TextureFilterClass::FILTER_TYPE_DEFAULT );

	//
	// create images used for rendering and set them up with the textures
	//

	//
	// the terrain image, note the UV coords change it from (0,0) in the upper left
	// to (0,0) in the lower left cause that's how we are initially oriented in the
	// world (positive X to the right and positive Y up)
	//
	m_terrainImage = newInstance(Image);
	uv.lo.x = 0.0f;
	uv.lo.y = 1.0f;
	uv.hi.x = 1.0f;
	uv.hi.y = 0.0f;
	m_terrainImage->setStatus( IMAGE_STATUS_RAW_TEXTURE );
	m_terrainImage->setRawTextureData( m_terrainTexture );
	m_terrainImage->setUV( &uv );
	m_terrainImage->setTextureWidth( m_textureWidth );
	m_terrainImage->setTextureHeight( m_textureHeight );
	size.x = m_textureWidth;
	size.y = m_textureHeight;
	m_terrainImage->setImageSize( &size );

	// the overlay image
	m_overlayImage = newInstance(Image);
	uv.lo.x = 0.0f;
	uv.lo.y = 1.0f;
	uv.hi.x = 1.0f;
	uv.hi.y = 0.0f;
	m_overlayImage->setStatus( IMAGE_STATUS_RAW_TEXTURE );
	m_overlayImage->setRawTextureData( m_overlayTexture );
	m_overlayImage->setUV( &uv );
	m_overlayImage->setTextureWidth( m_textureWidth );
	m_overlayImage->setTextureHeight( m_textureHeight );
	size.x = m_textureWidth;
	size.y = m_textureHeight;
	m_overlayImage->setImageSize( &size );

	// the shroud image
	m_shroudImage = newInstance(Image);
	uv.lo.x = 0.0f;
	uv.lo.y = 1.0f;
	uv.hi.x = 1.0f;
	uv.hi.y = 0.0f;
	m_shroudImage->setStatus( IMAGE_STATUS_RAW_TEXTURE );
	m_shroudImage->setRawTextureData( m_shroudTexture );
	m_shroudImage->setUV( &uv );
	m_shroudImage->setTextureWidth( m_textureWidth );
	m_shroudImage->setTextureHeight( m_textureHeight );
	size.x = m_textureWidth;
	size.y = m_textureHeight;
	m_shroudImage->setImageSize( &size );

}

//-------------------------------------------------------------------------------------------------
/** Reset the radar to the initial empty state ready for new data */
//-------------------------------------------------------------------------------------------------
void W3DRadar::reset()
{

	// extending functionality, call base class
	Radar::reset();

	// clear our texture data, but do not delete the resources
	SurfaceClass *surface;

	surface = m_terrainTexture->Get_Surface_Level();
	if( surface )
	{
		surface->Clear();
		REF_PTR_RELEASE(surface);
	}

	surface = m_overlayTexture->Get_Surface_Level();
	if( surface )
	{
		surface->Clear();
		REF_PTR_RELEASE(surface);
	}

	// don't call Clear(); that wips to transparent. do this instead.
	//gs Dude, it's called CLEARshroud.  It needs to clear the shroud.
	clearShroud();

}

//-------------------------------------------------------------------------------------------------
/** Update */
//-------------------------------------------------------------------------------------------------
void W3DRadar::update()
{

	// extend base class
	Radar::update();

}

//-------------------------------------------------------------------------------------------------
/** Reset the radar for the new map data being given to it */
//-------------------------------------------------------------------------------------------------
void W3DRadar::newMap( TerrainLogic *terrain )
{

	//
	// extending functionality, call the base class ... this will cause a reset of the
	// system which will clear out our textures but not free them
	//
	Radar::newMap( terrain );

	// sanity
	if( terrain == nullptr )
		return;

	// build terrain texture
	buildTerrainTexture( terrain );

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DRadar::buildTerrainTexture( TerrainLogic *terrain )
{
	SurfaceClass *surface;
	RGBColor waterColor;

	// we will want to reconstruct our new view box now
	m_reconstructViewBox = TRUE;

	// setup our water color
	waterColor.red = TheWaterTransparency->m_radarColor.red;
	waterColor.green = TheWaterTransparency->m_radarColor.green;
	waterColor.blue = TheWaterTransparency->m_radarColor.blue;

	// get the terrain surface to draw in
	surface = m_terrainTexture->Get_Surface_Level();
	DEBUG_ASSERTCRASH( surface, ("W3DRadar: Can't get surface for terrain texture") );
	// GeneralsX @bugfix BenderAI 24/02/2026 W3DRadar: Guard against null surface level — can occur
	// when terrain texture creation silently fails (e.g. DXVK format fallback still not supported).
	// Without this guard the code dereferences a null pointer and crashes at surfaceDesc offset 0x18.
	if( !surface )
	{
#if !defined(_WIN32)
		fprintf(stderr, "W3DRadar: buildTerrainTexture: null surface level — terrain texture unavailable, skipping terrain build\n");
		fflush(stderr);
#endif
		return;
	}

	// build the terrain
	RGBColor sampleColor;
	RGBColor color;
	Int i, j, samples;
	Int x, y;
	ICoord2D radarPoint;
	Coord3D worldPoint;
	Bridge *bridge;

	SurfaceClass::SurfaceDescription surfaceDesc;
	surface->Get_Description(surfaceDesc);
	int pitch;
	void *pBits = surface->Lock(&pitch);
	const unsigned int bytesPerPixel = Get_Bytes_Per_Pixel(surfaceDesc.Format);

	for( y = 0; y < m_textureHeight; y++ )
	{

		for( x = 0; x < m_textureWidth; x++ )
		{

			// what point are we inspecting
			radarPoint.x = x;
			radarPoint.y = y;
			radarToWorld2D( &radarPoint, &worldPoint );

			// check to see if this point is part of a working bridge
			Bool workingBridge = FALSE;
			bridge = TheTerrainLogic->findBridgeAt( &worldPoint );
			if( bridge != nullptr )
			{
				Object *obj = TheGameLogic->findObjectByID( bridge->peekBridgeInfo()->bridgeObjectID );

				if( obj )
				{
					BodyModuleInterface *body = obj->getBodyModule();

					if( body->getDamageState() != BODY_RUBBLE )
						workingBridge = TRUE;

				}

			}

			// create a color based on the Z height of the map
			Real waterZ;
			if( workingBridge == FALSE && terrain->isUnderwater( worldPoint.x, worldPoint.y, &waterZ ) )
			{
				const Int waterSamplesAway = 1;		// how many "tiles" from the center tile we will sample away
																					// to average a color for the tile color

				sampleColor.red = sampleColor.green = sampleColor.blue = 0.0f;
				samples = 0;

				for( j = y - waterSamplesAway; j <= y + waterSamplesAway; j++ )
				{

					if( j >= 0 && j < m_textureHeight )
					{

						for( i = x - waterSamplesAway; i <= x + waterSamplesAway; i++ )
						{

							if( i >= 0 && i < m_textureWidth )
							{

								// the the world point we are concerned with
								radarPoint.x = i;
								radarPoint.y = j;
								radarToWorld2D( &radarPoint, &worldPoint );

								// get color for this Z and add to our sample color
								Real underwaterZ;
								if( terrain->isUnderwater( worldPoint.x, worldPoint.y, nullptr, &underwaterZ ) )
								{
									// this is our "color" for water
									color = waterColor;

									// interpolate the water color for height in the water table
									interpolateColorForHeight( &color, underwaterZ, waterZ,
																						 waterZ,
																						 m_mapExtent.lo.z );

									// add color to our samples
									sampleColor.red += color.red;
									sampleColor.green += color.green;
									sampleColor.blue += color.blue;
									samples++;

								}

							}

						}

					}

				}

				// prevent divide by zeros
				if( samples == 0 )
					samples = 1;

				// set the color to an average of the colors read
				color.red = sampleColor.red / (Real)samples;
				color.green = sampleColor.green / (Real)samples;
				color.blue = sampleColor.blue / (Real)samples;

			}
			else  // regular terrain ...
			{
				const Int samplesAway = 1;  // how many "tiles" from the center tile we will sample away
																		// to average a color for the tile color

				sampleColor.red = sampleColor.green = sampleColor.blue = 0.0f;
				samples = 0;

				for( j = y - samplesAway; j <= y + samplesAway; j++ )
				{

					if( j >= 0 && j < m_textureHeight )
					{

						for( i = x - samplesAway; i <= x + samplesAway; i++ )
						{

							if( i >= 0 && i < m_textureWidth )
							{

								// the the world point we are concerned with
								radarPoint.x = i;
								radarPoint.y = j;
								radarToWorld( &radarPoint, &worldPoint );

								// get the color we're going to use here
								if( workingBridge )
								{
									AsciiString bridgeTName = bridge->getBridgeTemplateName();
									TerrainRoadType *bridgeTemplate = TheTerrainRoads->findBridge( bridgeTName );

									// sanity
									DEBUG_ASSERTCRASH( bridgeTemplate, ("W3DRadar::buildTerrainTexture - Can't find bridge template for '%s'", bridgeTName.str()) );

									// use bridge color
									if ( bridgeTemplate )
										color = bridgeTemplate->getRadarColor();
									else
										color.setFromInt(0xffffffff);
									//
									// we won't use the height of the terrain at this sample point, we will
									// instead use the height for the entire bridge
									//
									Real bridgeHeight = (bridge->peekBridgeInfo()->fromLeft.z +
																			 bridge->peekBridgeInfo()->fromRight.z +
																			 bridge->peekBridgeInfo()->toLeft.z +
																			 bridge->peekBridgeInfo()->toRight.z) / 4.0f;

									// interpolate the color, but use the bridge height, not the terrain height
									interpolateColorForHeight( &color, bridgeHeight,
																						 getTerrainAverageZ(),
																						 m_mapExtent.hi.z, m_mapExtent.lo.z );

								}
								else
								{

									// get the color at this point
									TheTerrainVisual->getTerrainColorAt( worldPoint.x, worldPoint.y, &color );

									// interpolate the color for height
									interpolateColorForHeight( &color, worldPoint.z, getTerrainAverageZ(),
																						 m_mapExtent.hi.z, m_mapExtent.lo.z );

								}

								// add color to our samples
								sampleColor.red += color.red;
								sampleColor.green += color.green;
								sampleColor.blue += color.blue;
								samples++;

							}

						}

					}

				}

				// prevent divide by zeros
				if( samples == 0 )
					samples = 1;

				// set the color to an average of the colors read
				color.red = sampleColor.red / (Real)samples;
				color.green = sampleColor.green / (Real)samples;
				color.blue = sampleColor.blue / (Real)samples;

			}

			// draw the pixel for the terrain at this point, note that because of the orientation
			// of our world we draw it with positive y in the "up" direction
			const Color argbColor = GameMakeColor( color.red * 255, color.green * 255, color.blue * 255, 255 );
			const unsigned int pixelColor = ARGB_Color_To_WW3D_Color(surfaceDesc.Format, argbColor);
			surface->Draw_Pixel( x, y, pixelColor, bytesPerPixel, pBits, pitch );

		}

	}

	// all done with the surface
	surface->Unlock();
	REF_PTR_RELEASE(surface);

}

// ------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DRadar::clearShroud()
{
#if ENABLE_CONFIGURABLE_SHROUD
	if (!TheGlobalData->m_shroudOn)
		return;
#endif

	// GeneralsX @bugfix felipebraz 10/06/2025 Defensive null check: on macOS/DXVK the underlying
	// D3D texture creation may fail silently (DX8_ErrorCode is a no-op in non-debug builds), leaving
	// Get_Surface_Level() returning nullptr. reset() already does this for the other textures.
	if (!m_shroudTexture)
		return;

	SurfaceClass *surface = m_shroudTexture->Get_Surface_Level();
	if (!surface)
		return;

	m_shroudVersion = 0;		// UA build: drawSmoothShroud() has to paint it again

	// fill to clear, shroud will make black.  Don't want to make something black that logic can't clear

	int pitch;
	void *pBits = surface->Lock(&pitch);
	const unsigned int bytesPerPixel = surface->Get_Bytes_Per_Pixel();
	const Color color = GameMakeColor( 0, 0, 0, 0 );

	for( Int y = 0; y < m_textureHeight; y++ )
	{
		surface->Draw_H_Line(y, 0, m_textureWidth-1, color, bytesPerPixel, pBits, pitch);
	}

	surface->Unlock();
	REF_PTR_RELEASE(surface);
}

// ------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DRadar::setShroudLevel(Int shroudX, Int shroudY, CellShroudStatus setting)
{
#if ENABLE_CONFIGURABLE_SHROUD
	if (!TheGlobalData->m_shroudOn)
		return;
#endif

	W3DShroud* shroud = TheTerrainRenderObject ? TheTerrainRenderObject->getShroud() : nullptr;
	if (!shroud)
		return;
	// UA build: drawSmoothShroud() paints the texture
	if (m_shroudSurfaceFormat == WW3D_FORMAT_A8R8G8B8 || m_shroudTextureFormat == WW3D_FORMAT_A8R8G8B8)
		return;

	Int mapMinX = shroudX * shroud->getCellWidth();
	Int mapMinY = shroudY * shroud->getCellHeight();
	Int mapMaxX = (shroudX+1) * shroud->getCellWidth();
	Int mapMaxY = (shroudY+1) * shroud->getCellHeight();

	ICoord2D radarPoint;
	Coord3D worldPoint;

	worldPoint.x = mapMinX;
	worldPoint.y = mapMinY;
	worldToRadar( &worldPoint, &radarPoint );
	const Int radarMinX = radarPoint.x;
	const Int radarMinY = radarPoint.y;

	worldPoint.x = mapMaxX;
	worldPoint.y = mapMaxY;
	worldToRadar( &worldPoint, &radarPoint );
	const Int radarMaxX = radarPoint.x;
	const Int radarMaxY = radarPoint.y;

	// Int radarMinX = REAL_TO_INT_FLOOR(mapMinX / getXSample());
	// Int radarMinY = REAL_TO_INT_FLOOR(mapMinY / getYSample());
	// Int radarMaxX = REAL_TO_INT_CEIL(mapMaxX / getXSample());
	// Int radarMaxY = REAL_TO_INT_CEIL(mapMaxY / getYSample());

	/// @todo srj -- this really needs to smooth the display!

	//Logic is saying shroud.  We can add alpha levels here in client if needed.
	// W3DShroud is a 0-255 alpha byte.  Logic shroud is a double reference count.
	Int alpha;
	if( setting == CELLSHROUD_SHROUDED )
		alpha = 255;
	else if( setting == CELLSHROUD_FOGGED )
		alpha = 127;///< @todo placeholder to get feedback on logic work while graphic side being decided
	else
		alpha = 0;

	if (m_shroudSurface == nullptr)
	{
		// This is expensive.
		SurfaceClass* surface = m_shroudTexture->Get_Surface_Level();
		DEBUG_ASSERTCRASH( surface, ("W3DRadar: Can't get surface for Shroud texture") );
		SurfaceClass::SurfaceDescription surfaceDesc;
		surface->Get_Description(surfaceDesc);
		int pitch;
		void *pBits = surface->Lock(&pitch);
		const unsigned int bytesPerPixel = Get_Bytes_Per_Pixel(surfaceDesc.Format);
		const Color argbColor = GameMakeColor( 0, 0, 0, alpha );
		const unsigned int pixelColor = ARGB_Color_To_WW3D_Color(surfaceDesc.Format, argbColor);

		for( Int y = radarMinY; y <= radarMaxY; ++y )
		{
			for( Int x = radarMinX; x <= radarMaxX; ++x )
			{
				surface->Draw_Pixel( x, y, pixelColor, bytesPerPixel, pBits, pitch );
			}
		}

		surface->Unlock();
		REF_PTR_RELEASE(surface);
	}
	else
	{
		// This is cheap.
		DEBUG_ASSERTCRASH(m_shroudSurfaceBits != nullptr, ("W3DRadar::setShroudLevel: m_shroudSurfaceBits is not expected null"));
		DEBUG_ASSERTCRASH(m_shroudSurfaceFormat != WW3D_FORMAT_UNKNOWN, ("W3DRadar::setShroudLevel: m_shroudSurfaceFormat is not expected UNKNOWN"));
		DEBUG_ASSERTCRASH(m_shroudSurfacePixelSize != 0, ("W3DRadar::setShroudLevel: m_shroudSurfacePixelSize is not expected 0"));
		const Color argbColor = GameMakeColor( 0, 0, 0, alpha );
		const unsigned int pixelColor = ARGB_Color_To_WW3D_Color(m_shroudSurfaceFormat, argbColor);

		for( Int y = radarMinY; y <= radarMaxY; ++y )
		{
			for( Int x = radarMinX; x <= radarMaxX; ++x )
			{
				m_shroudSurface->Draw_Pixel( x, y, pixelColor, m_shroudSurfacePixelSize, m_shroudSurfaceBits, m_shroudSurfacePitch );
			}
		}
	}
}

// UA build: the fog of the minimap is the fog of the ground, so both glide together
void W3DRadar::drawSmoothShroud()
{
	W3DShroud *shroud = TheTerrainRenderObject ? TheTerrainRenderObject->getShroud() : nullptr;
	if (!shroud || !m_shroudTexture || m_shroudTextureFormat != WW3D_FORMAT_A8R8G8B8 || m_shroudVersion == shroud->getDrawnVersion())
		return;
	// half of the frames is enough for something that small
	if (m_shroudVersion != 0 && (TheGameClient->getFrame() & 1))
		return;
	SurfaceClass *surface = m_shroudTexture->Get_Surface_Level();
	if (!surface)
		return;
	int pitch;
	if (char *bits = (char *)surface->Lock(&pitch))
	{
		for (Int y = 0; y < m_textureHeight; ++y, bits += pitch)
			for (Int x = 0; x < m_textureWidth; ++x)
			{
				const Real level = shroud->getDrawnLevel((x + 0.5f) * m_xSample, (y + 0.5f) * m_ySample);
				((UnsignedInt *)bits)[x] = (UnsignedInt)(255 - REAL_TO_INT(level)) << 24;
			}
		surface->Unlock();
		m_shroudVersion = shroud->getDrawnVersion();
	}
	REF_PTR_RELEASE(surface);
}

void W3DRadar::beginSetShroudLevel()
{
	DEBUG_ASSERTCRASH( m_shroudSurface == nullptr, ("W3DRadar::beginSetShroudLevel: m_shroudSurface is expected null") );
	m_shroudSurface = m_shroudTexture->Get_Surface_Level();
	DEBUG_ASSERTCRASH( m_shroudSurface != nullptr, ("W3DRadar::beginSetShroudLevel: Can't get surface for Shroud texture") );

	SurfaceClass::SurfaceDescription surfaceDesc;
	m_shroudSurface->Get_Description(surfaceDesc);
	m_shroudSurfaceBits = m_shroudSurface->Lock(&m_shroudSurfacePitch);
	m_shroudSurfaceFormat = surfaceDesc.Format;
	m_shroudSurfacePixelSize = Get_Bytes_Per_Pixel(surfaceDesc.Format);
}

void W3DRadar::endSetShroudLevel()
{
	DEBUG_ASSERTCRASH( m_shroudSurface != nullptr, ("W3DRadar::endSetShroudLevel: m_shroudSurface is not expected null") );
	if (m_shroudSurfaceBits != nullptr)
	{
		m_shroudSurface->Unlock();
		m_shroudSurfaceBits = nullptr;
		m_shroudSurfacePitch = 0;
		m_shroudSurfaceFormat = WW3D_FORMAT_UNKNOWN;
		m_shroudSurfacePixelSize = 0;
	}
	REF_PTR_RELEASE(m_shroudSurface);
}

//-------------------------------------------------------------------------------------------------
/** Actually draw the radar at the screen coordinates provided
	* NOTE about how drawing works: The radar images are computed at samples across the
	* map and are built into a "square" texture area.  At the time of drawing and computing
	* radar<->world coords we consider the "ratio" of width to height of the map dimensions
	* so that when we draw we preserve the aspect ratio of the map and don't squish it in
	* any direction that would cause the map to be distorted.  Extra blank space is drawn
	* around the radar images to keep the whole radar area covered when the map displayed
	* is "long" or "tall" */
//-------------------------------------------------------------------------------------------------
void W3DRadar::draw( Int pixelX, Int pixelY, Int width, Int height )
{
	// UA build: fit the radar window to the map's shape (a square map gets a square radar, no black side bars);
	// the window keeps its centre and goes back to its own size on maps that fill it
	{
		static GameWindow *hud = nullptr;
		static Int ox = 0, oy = 0, ow = 0, oh = 0;
		GameWindow *w = TheWindowManager ? TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "ControlBar.wnd:LeftHUD" ) ) : nullptr;
		static Real scale = 0.0f;		// the player can change the size of the bar during a match
		if (w && (w != hud || scale != UAHud_barScale()))
		{
			hud = w;
			scale = UAHud_barScale();
			w->winGetPosition(&ox, &oy);
			w->winGetSize(&ow, &oh);
		}
		if (w && ow > 0 && oh > 0 && m_mapExtent.height() > 0.0f)
		{
			Int want = (Int)(oh * m_mapExtent.width() / m_mapExtent.height() + 0.5f);
			if (want > ow) want = ow;
			Int cw, ch;
			w->winGetSize(&cw, &ch);
			if (cw != want)
			{
				w->winSetSize(want, oh);
				w->winSetPosition(ox + (ow - want) / 2, oy);
			}
		}
	}

	// if the local player does not have a radar then we can't draw anything
	if( !rts::localPlayerHasRadar() )
		return;

	//
	// given a upper left corner at pixelX|Y and a width and height to draw into, figure out
	// where we should start and end the image so that the final drawn image has the
	// same ratio as the map and isn't stretched or distorted
	//
	ICoord2D ul, lr;
	findDrawPositions( pixelX, pixelY, width, height, &ul, &lr );

	Int scaledWidth = lr.x - ul.x;
	Int scaledHeight = lr.y - ul.y;

	// draw black border areas where we need map
	Color fillColor = GameMakeColor( 0, 0, 0, 255 );
	Color lineColor = GameMakeColor( 50, 50, 50, 255 );
	if( m_mapExtent.width()/width >= m_mapExtent.height()/height )
	{

		// draw horizontal bars at top and bottom
		TheDisplay->drawFillRect( pixelX, pixelY, width, ul.y - pixelY - 1, fillColor );
		TheDisplay->drawFillRect( pixelX, lr.y + 1, width, pixelY + height - lr.y - 1, fillColor);
		TheDisplay->drawLine(pixelX, ul.y, pixelX + width, ul.y, 1, lineColor);
		TheDisplay->drawLine(pixelX, lr.y + 1, pixelX + width, lr.y + 1, 1, lineColor);

	}
	else
	{

		// draw vertical bars to the left and right
		TheDisplay->drawFillRect( pixelX, pixelY, ul.x - pixelX - 1, height, fillColor );
		TheDisplay->drawFillRect( lr.x + 1, pixelY, width - (lr.x - pixelX) - 1, height, fillColor );
		TheDisplay->drawLine(ul.x, pixelY, ul.x, pixelY + height, 1, lineColor);
		TheDisplay->drawLine(lr.x + 1, pixelY, lr.x + 1, pixelY + height, 1, lineColor);

	}

	// draw the terrain texture
	TheDisplay->drawImage( m_terrainImage, ul.x, ul.y, lr.x, lr.y );

	// refresh the overlay texture once every so many frames
	if( TheGameClient->getFrame() % OVERLAY_REFRESH_RATE == 0 )
	{
		updateObjectTexture(m_overlayTexture);
	}

	// draw the overlay image
 	TheDisplay->drawImage( m_overlayImage, ul.x, ul.y, lr.x, lr.y );

	drawSmoothShroud();		// UA build

	// draw the shroud image
#if ENABLE_CONFIGURABLE_SHROUD
	if( TheGlobalData->m_shroudOn )
#else
	if (true)
#endif
	{
		TheDisplay->drawImage( m_shroudImage, ul.x, ul.y, lr.x, lr.y );
	}

	// draw any icons
	drawIcons( ul.x, ul.y, scaledWidth, scaledHeight );

	// draw any radar events
	drawEvents( ul.x, ul.y, scaledWidth, scaledHeight );

	if( m_reconstructViewBox )
	{
		reconstructViewBox();
	}

	// draw the view region on top of the radar reconstructing if necessary
	drawViewBox( ul.x, ul.y, scaledWidth, scaledHeight );

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DRadar::refreshTerrain( TerrainLogic *terrain )
{

	// extend base class
	Radar::refreshTerrain( terrain );

	// rebuild the entire terrain texture
	buildTerrainTexture( terrain );

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DRadar::refreshObjects()
{
	if constexpr (OVERLAY_REFRESH_RATE > 1)
	{
		if (m_overlayTexture != nullptr)
		{
			updateObjectTexture(m_overlayTexture);
		}
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DRadar::notifyViewChanged()
{
	m_reconstructViewBox = TRUE;
}


///The following is an "archive" of an attempt to foil the mapshroud hack... saved for later, since it is too close to release to try it


/*
 *
	void W3DRadar::renderObjectList( const RadarObject *listHead, TextureClass *texture )
{

	// sanity
	if( listHead == nullptr || texture == nullptr )
		return;

	// get surface for texture to render into
	SurfaceClass *surface = texture->Get_Surface_Level();

	// loop through all objects and draw
	ICoord2D radarPoint;

	Player *player = rts::getObservedOrLocalPlayer();
	const Int playerIndex = player->getPlayerIndex();

	UnsignedByte minAlpha = 8;

	int pitch;
	void *pBits = surface->Lock(&pitch);
	const unsigned int bytesPerPixel = surface->Get_Bytes_Per_Pixel();

	for( const RadarObject *rObj = listHead; rObj; rObj = rObj->friend_getNext() )
	{
    UnsignedByte h = (UnsignedByte)(rObj->isTemporarilyHidden());
    if ( h )
			continue;

    UnsignedByte a = 0;

		// get object
		const Object *obj = rObj->friend_getObject();
		UnsignedByte r = 1;   // all decoys

		// get the color we're going to draw in
		UnsignedInt c = 0xfe000000;// this is a decoy
    c |= (UnsignedInt)( obj->testStatus( OBJECT_STATUS_STEALTHED ) );//so is this

		// check for shrouded status
		UnsignedByte k =  (UnsignedByte)(obj->getShroudedStatus(playerIndex) > OBJECTSHROUD_PARTIAL_CLEAR);
    if ( k || a)
			continue;	//object is fogged or shrouded, don't render it.

 		//
 		// objects with a local only unit priority will only appear on the radar if they
 		// are controlled by the local player, or if the local player is an observer (cause
		// they are godlike and can see everything)
 		//
 		if( obj->getRadarPriority() == RADAR_PRIORITY_LOCAL_UNIT_ONLY &&
				obj->getControllingPlayer() != player &&
				player->isPlayerActive() )
 			continue;

    UnsignedByte g = c|a;
    UnsignedByte b = h|a;
		// get object position
		const Coord3D *pos = obj->getPosition();

		// compute object position as a radar blip
		radarPoint.x = pos->x / (m_mapExtent.width() / RADAR_CELL_WIDTH);
		radarPoint.y = pos->y / (m_mapExtent.height() / RADAR_CELL_HEIGHT);


		const UnsignedInt framesForTransition = LOGICFRAMES_PER_SECOND;



		// adjust the alpha for stealth units so they "fade/blink" on the radar for the controller
		// if( obj->getRadarPriority() == RADAR_PRIORITY_LOCAL_UNIT_ONLY )
		// ML-- What the heck is this? local-only and neutral-observier-viewed units are stealthy?? Since when?
		// Now it twinkles for any stealthed object, whether locally controlled or neutral-observier-viewed
    c = rObj->getColor();

		if( g & r )
		{
		  Real alphaScale = INT_TO_REAL(TheGameLogic->getFrame() % framesForTransition) / (framesForTransition * 0.5f);
      minAlpha <<= 2; // decoy

 			if ( ( obj->isLocallyControlled() == (Bool)a ) && // another decoy, comparing the return of this non-inline with a local
        !obj->testStatus( OBJECT_STATUS_DISGUISED ) &&
        !obj->testStatus( OBJECT_STATUS_DETECTED ) &&
        ++a != 0 && // The trick is that this increment does not occur unless all three above conditions are true
        minAlpha == 32 &&  // tricksy hobbit decoy
        c != 0 )        // ditto
      {
        g = (UnsignedByte)(rObj->getColor());
        continue;
      }

      a |= k | b;
			GameGetColorComponentsWithCheatSpy( c, &r, &g, &b, &a );//this function does not touch the low order bit in 'a'


			if( alphaScale > 0.0f )
				a = REAL_TO_UNSIGNEDBYTE( ((alphaScale - 1.0f) * (255.0f - minAlpha)) + minAlpha );
			else
				a = REAL_TO_UNSIGNEDBYTE( (alphaScale * (255.0f - minAlpha)) + minAlpha );
			c = GameMakeColor( r, g, b, a );

		}




		// draw the blip, but make sure the points are legal
		if( legalRadarPoint( radarPoint.x, radarPoint.y ) )
			surface->Draw_Pixel( radarPoint.x, radarPoint.y, c, bytesPerPixel, pBits, pitch );

		radarPoint.x++;
		if( legalRadarPoint( radarPoint.x, radarPoint.y ) )
			surface->Draw_Pixel( radarPoint.x, radarPoint.y, c, bytesPerPixel, pBits, pitch );

		radarPoint.y++;
		if( legalRadarPoint( radarPoint.x, radarPoint.y ) )
			surface->Draw_Pixel( radarPoint.x, radarPoint.y, c, bytesPerPixel, pBits, pitch );

		radarPoint.x--;
		if( legalRadarPoint( radarPoint.x, radarPoint.y ) )
			surface->Draw_Pixel( radarPoint.x, radarPoint.y, c, bytesPerPixel, pBits, pitch );




	}

	surface->Unlock();
	REF_PTR_RELEASE(surface);

}


 *
 */
