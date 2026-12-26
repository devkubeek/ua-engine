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

// FILE: W3DDisplay.cpp ///////////////////////////////////////////////////////
//
// W3D Implementation for the Game Display which is responsible for creating
// and maintaining the entire visual display
//
// Author: Colin Day, April 2001
//
///////////////////////////////////////////////////////////////////////////////

static void drawFramerateBar();

// SYSTEM INCLUDES ////////////////////////////////////////////////////////////
#include <numeric>
#include <algorithm>
#include <functional>
#include <stdlib.h>
#include <windows.h>
#ifdef SAGE_USE_SDL3
#include "SDL3Device/SDL3SplashScreen.h"
#endif
// GeneralsX @bugfix BenderAI 13/02/2026 - io.h is Windows-specific, use unistd.h on Linux
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h> // access() for file existence checks
#endif
#ifdef SAGE_USE_SDL3
#include <SDL3/SDL.h>
#endif
#include <time.h>
#include <vector>
#include <unordered_map>

// USER INCLUDES //////////////////////////////////////////////////////////////
#include "Common/FramePacer.h"
#include "Common/ThingFactory.h"
#include "Common/GlobalData.h"
#include "Common/PerfTimer.h"
#include "Common/FileSystem.h"
#include "Common/LocalFileSystem.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "Common/GameLOD.h"
#include "Common/DrawModule.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Module/PhysicsUpdate.h"

#include "GameClient/Drawable.h"
#include "GameClient/GameText.h"
#include "GameClient/GraphDraw.h"
#include "GameClient/Line2D.h"
#include "GameClient/Mouse.h"
#include "GameClient/GlobalLanguage.h"
#include "GameClient/Water.h"
#include "GameClient/UAStyle.h"

#include "GameNetwork/NetworkInterface.h"
#include "Common/ModelState.h"
#include "Lib/BaseType.h"
#include "W3DDevice/Common/W3DConvert.h"
#include "W3DDevice/GameClient/W3DShadow.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DGameClient.h"
#include "W3DDevice/GameClient/W3DFileSystem.h"
#include "W3DDevice/GameClient/W3DDynamicLight.h"
#include "W3DDevice/GameClient/W3DProfilerFrameCapture.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "W3DDevice/GameClient/W3DCustomScene.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/GameClient/W3DTerrainTracks.h"
#include "W3DDevice/GameClient/W3DWater.h"
#include "W3DDevice/GameClient/W3DVideoBuffer.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/W3DPostProcess.h"
#include "Common/UASpike.h"
#include "GameClient/UASettings.h"
#include "W3DDevice/GameClient/UARain.h"
#include "W3DDevice/GameClient/UASmoke.h"
#include "W3DDevice/GameClient/UAWater.h"
#include "W3DDevice/GameClient/UAOrderMarks.h"
#include "W3DDevice/GameClient/UARings.h"
#include "W3DDevice/GameClient/UARuts.h"
#include "W3DDevice/GameClient/UAWarm.h"
#include "GameLogic/UAMud.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameClient/Drawable.h"
#include <map>
#include "W3DDevice/GameClient/UAEmbers.h"
#include "W3DDevice/GameClient/UAFall.h"
#include "W3DDevice/GameClient/UADiorama.h"
#include "W3DDevice/GameClient/UAPaint.h"
#include "GameClient/GameClient.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UALights.h"
#include "GameClient/UAMoment.h"
#include "GameClient/UAFront.h"
#include "GameClient/Shell.h"
#include "GameClient/UAHistory.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UAWeather.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/W3DDebugDisplay.h"
#include "W3DDevice/GameClient/W3DProjectedShadow.h"
#include "W3DDevice/GameClient/W3DScreenshot.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "WWMath/wwmath.h"
#include "WWLib/registry.h"
#include "WW3D2/ww3d.h"
#include "WW3D2/Renderer.h"
#include "WW3D2/predlod.h"
#include "WW3D2/part_emt.h"
#include "WW3D2/part_ldr.h"
#include "WW3D2/dx8caps.h"
#include "WW3D2/ww3dformat.h"
#include "WW3D2/agg_def.h"
#include "WW3D2/render2dsentence.h"
#include "WW3D2/sortingrenderer.h"
#include "WW3D2/textureloader.h"
#include "WW3D2/mesh.h"
#include "WW3D2/coltest.h"
#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "WW3D2/hlod.h"
#include "Common/OptionPreferences.h"
#include "GraphicsDriver/GraphicsDriver.h"
#include "WW3D2/meshmatdesc.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/rddesc.h"
#include "WWLib/TARGA.h"

#include "GameLogic/ScriptEngine.h"		// For TheScriptEngine - jkmcd
#include "GameLogic/GameLogic.h"
#ifdef DUMP_PERF_STATS
#include "GameLogic/PartitionManager.h"
#endif

#include "WinMain.h"


// DEFINE AND ENUMS ///////////////////////////////////////////////////////////

#define no_SAMPLE_DYNAMIC_LIGHT	1
#ifdef SAMPLE_DYNAMIC_LIGHT
static W3DDynamicLight * theDynamicLight = nullptr;
static Real theLightXOffset = 0.1f;
static Real theLightYOffset = 0.07f;
static Int theFlashCount = 0;
#endif

//*****************************************************************************************
//*****************************************************************************************
//**** Start Statistical Dump *************************************************************
//*****************************************************************************************

#ifdef DUMP_PERF_STATS

#include <cstdarg>

class StatDumpClass
{
public:
	StatDumpClass( const char *fname );
	~StatDumpClass();
	void dumpStats( Bool brief = FALSE, Bool flagSpikes = FALSE );

protected:
	FILE *m_fp;
};

//=============================================================================
//Open the file once at the beginning of the game -- everything appends to it.
//=============================================================================
StatDumpClass::StatDumpClass( const char *fname )
{
	char buffer[ _MAX_PATH ];
	GetModuleFileName( nullptr, buffer, sizeof( buffer ) );
	if (char *pEnd = getLastPathSeparator(buffer))
	{
		*pEnd = 0;
	}
	// TheSuperHackers @fix Caball009 03/06/2025 Don't use AsciiString here anymore because its memory allocator may not have been initialized yet.
	const std::string fullPath = std::string(buffer) + "\\" + fname;
	m_fp = fopen(fullPath.c_str(), "wt");
}

//=============================================================================
//Close the file at the end of the application
//=============================================================================
StatDumpClass::~StatDumpClass()
{
	if( m_fp )
	{
		fclose( m_fp );
	}
}

static const char *getCurrentTimeString()
{
	time_t aclock;
	time(&aclock);
	struct tm *newtime = localtime(&aclock);
	return asctime(newtime);
}

//=============================================================================
//Dump the stats
//=============================================================================


static Bool s_notFirstDump = FALSE;

void StatDumpClass::dumpStats( Bool brief, Bool flagSpikes )
{
	if( !m_fp )
	{
		return;
	}


  Bool beBrief = brief & s_notFirstDump;
  s_notFirstDump = TRUE;

	fprintf( m_fp, "----------------------------------------------------------------\n" );
	fprintf( m_fp, "Performance Statistical Dump -- Frame %d\n", TheGameLogic->getFrame() );
  if ( ! beBrief )
  {
	  //static char buf[1024];
	  fprintf( m_fp, "Time:\t%s", getCurrentTimeString() );
	  fprintf( m_fp, "Map:\t%s\n", TheGlobalData->m_mapName.str());
	  fprintf( m_fp, "Side:\t%s\n", ThePlayerList->getLocalPlayer()->getSide().str());
	  fprintf( m_fp, "----------------------------------------------------------------\n" );
  }

	//FPS
	Real fps = TheDisplay->getAverageFPS();
	fprintf( m_fp, "Average FPS: %.1f (%.5f msec)\n", fps, 1000.0f / fps );
  if ( flagSpikes && fps<20.0f )
  	fprintf( m_fp, "                                                                      FPS OUT OF TOLERANCE\n" );


	//Rendering stats
	fprintf( m_fp, "Draws: %d \nSkins: %d \nSortedPolys: %d \nSkinPolys: %d\n",(Int)Debug_Statistics::Get_Draw_Calls(),
		(Int)Debug_Statistics::Get_DX8_Skin_Renders(),
		(Int)Debug_Statistics::Get_Sorting_Polygons(), (Int)Debug_Statistics::Get_DX8_Skin_Polygons());

	Int onScreenParticleCount = TheParticleSystemManager->getOnScreenParticleCount();

  if ( flagSpikes )
  {
    if ( Debug_Statistics::Get_Draw_Calls()>2000 )
  	  fprintf( m_fp, "                                                                      DRAWS OUT OF TOLERANCE(2000)\n" );
    if ( Debug_Statistics::Get_Sorting_Polygons() > (onScreenParticleCount*2) + 300 )
  	  fprintf( m_fp, "                                                                      NON-PARTICLE-SORTS OUT OF TOLERANCE(300)\n" );
    if ( Debug_Statistics::Get_DX8_Skin_Renders()>100 )
  	  fprintf( m_fp, "                                                                      SKINS OUT OF TOLERANCE(100)\n" );
  }


	//Object stats
	UnsignedInt objCount = TheGameLogic->getObjectCount();
	UnsignedInt objScreenCount = TheGameClient->getRenderedObjectCount();
	fprintf( m_fp, "Objects: %d in world (%d onscreen)\n", objCount, objScreenCount );
  if ( flagSpikes && objCount > 800 )
  	fprintf( m_fp, "                                                                      OBJS OUT OF TOLERANCE(800)\n" );

	//AI stats
	UnsignedInt numAI, numMoving, numAttacking, numWaitingForPath, overallFailedPathfinds;
	TheGameLogic->getAIMetricsStatistics( &numAI, &numMoving, &numAttacking, &numWaitingForPath, &overallFailedPathfinds );
	fprintf( m_fp, "\n" );
	fprintf( m_fp, "AI Statistics:\n" );
	fprintf( m_fp, "  Total AI Objects: %d\n", numAI );
	fprintf( m_fp, "    -moving: %d\n", numMoving );
	fprintf( m_fp, "    -attacking: %d\n", numAttacking );
	fprintf( m_fp, "    -waiting for path: %d\n", numWaitingForPath );
	fprintf( m_fp, "  Total failed pathfinds: %d\n", overallFailedPathfinds );
  if ( flagSpikes && overallFailedPathfinds > 0 )
  	fprintf( m_fp, "                                                                      FAILEDPATHFINDS OUT OF TOLERANCE(0)\n" );
	fprintf( m_fp, "\n" );

	// Script stats
	Real timeLastFrame, slowScript1, slowScript2;
	AsciiString slowScripts = TheScriptEngine->getStats(&timeLastFrame, &slowScript1, &slowScript2);
	fprintf( m_fp, "\n" );
	fprintf( m_fp, "Script Engine Statistics:\n" );
	fprintf( m_fp, "  Total time last frame: %.5f msec\n", timeLastFrame*1000 );
	fprintf( m_fp, "    -Slowest 2 scripts      %s\n", slowScripts.str() );
	fprintf( m_fp, "    -Slowest 2 script times %.5f msec, %.5f msec \n", slowScript1*1000, slowScript2*1000 );
  if ( flagSpikes && slowScript1*1000 > 0.2f || slowScript2*1000 > 0.2f )
  	fprintf( m_fp, "                                                                      SLOW SCRIPT OUT OF TOLERANCE(0.2)\n" );
	fprintf( m_fp, "\n" );



	//PartitionMgr stats
	double gcoTimeThisFrameTotal, gcoTimeThisFrameAvg;
	ThePartitionManager->getPMStats(gcoTimeThisFrameTotal, gcoTimeThisFrameAvg);
	fprintf(m_fp, "Partition Manager Statistics:\n");
	fprintf(m_fp, "  Total time for object scans this frame is %.5f msec\n", gcoTimeThisFrameTotal);
	fprintf(m_fp, "  Avg time per object scan this frame is %.5f msec\n", gcoTimeThisFrameAvg);
	fprintf( m_fp, "\n" );

	// setup texture stats
	Debug_Statistics::Record_Texture_Mode(Debug_Statistics::RECORD_TEXTURE_SIMPLE/*RECORD_TEXTURE_NONE*/);

	fprintf( m_fp, "Video Statistics:\n" );
	//Particle system stats
	fprintf( m_fp, "  Particle Systems: %d\n", TheParticleSystemManager->getParticleSystemCount() );
	Int totalParticles = TheParticleSystemManager->getParticleCount();
	fprintf( m_fp, "  Particles: %d in world (%d onscreen)\n", totalParticles, onScreenParticleCount );

  if ( flagSpikes && totalParticles > TheGlobalData->m_maxParticleCount - 10 )
  	fprintf( m_fp, "                                                                      PARTICLES OUT OF TOLERANCE(CAP-10)\n" );
  if ( flagSpikes && onScreenParticleCount > TheGlobalData->m_maxParticleCount - 10 )
  	fprintf( m_fp, "                                                                      ON_SCREEN_PARTICLES OUT OF TOLERANCE(CAP-10)\n" );


	// polygons this frame
	Int polyPerFrame = Debug_Statistics::Get_DX8_Polygons();
	Int polyPerSecond = (Int)(polyPerFrame * fps);
	fprintf( m_fp, "  Polygons: %d per frame (%d per second)\n", polyPerFrame, polyPerSecond );

	// vertices this frame
	fprintf( m_fp, "  Vertices: %d\n", Debug_Statistics::Get_DX8_Vertices() );

	//
	// I'm adjusting the texture memory usage counter by subtracting
	// out the terrain alpha texture (since it's really == terrain texture).
	//
	fprintf( m_fp, "  Video RAM: %d\n", Debug_Statistics::Get_Record_Texture_Size() - 1376256 );

	// terrain stats
	fprintf( m_fp, "  3-Way Blends: %d/%d, \n Shoreline Blends: %d/%d\n", TheTerrainRenderObject->getNumExtraBlendTiles(TRUE),TheTerrainRenderObject->getNumExtraBlendTiles(FALSE), TheTerrainRenderObject->getNumShoreLineTiles(TRUE),TheTerrainRenderObject->getNumShoreLineTiles(FALSE));
  if ( flagSpikes && TheTerrainRenderObject->getNumExtraBlendTiles(TRUE) > 2000 )
  	fprintf( m_fp, "                                                                      3-WAYS OUT OF TOLERANCE(2000)\n" );
  if ( flagSpikes && TheTerrainRenderObject->getNumShoreLineTiles(TRUE) > 2000 )
  	fprintf( m_fp, "                                                                      SHORELINES OUT OF TOLERANCE(2000)\n" );

	fprintf( m_fp, "\n" );

#if defined(RTS_DEBUG)
  if ( ! beBrief )
  {
    TheAudio->audioDebugDisplay( nullptr, nullptr, m_fp );
	  fprintf( m_fp, "\n" );
  }
#endif

#ifdef MEMORYPOOL_DEBUG
	//Report memory usage.
	TheMemoryPoolFactory->debugMemoryReport( REPORT_FACTORYINFO | REPORT_POOLINFO, 0, 0, m_fp );
#else
	fprintf( m_fp, "Memory Report -- unavailable \n(build doesn't have MEMORYPOOL_DEBUG defined)\n" );
#endif
	fprintf( m_fp, "\n" );

	fprintf( m_fp, "%s", TheSubsystemList->dumpTimesForAll().str());

  if ( ! beBrief )
  {
	  fprintf( m_fp, "----------------------------------------------------------------\n" );
	  fprintf( m_fp, "END -- Frame %d\n", TheGameLogic->getFrame() );
	  fprintf( m_fp, "----------------------------------------------------------------\n" );
  }
	fprintf( m_fp, "\n\n" );
	fflush(m_fp);
}

StatDumpClass TheStatDump("StatisticsDump.txt");

#endif //DUMP_PERF_STATS

//*****************************************************************************************
//**** End Statistical Dump ***************************************************************
//*****************************************************************************************
//*****************************************************************************************



///////////////////////////////////////////////////////////////////////////////
// DEFINITIONS ////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

//=============================================================================
RTS3DScene *W3DDisplay::m_3DScene = nullptr;
RTS2DScene *W3DDisplay::m_2DScene = nullptr;
RTS3DInterfaceScene *W3DDisplay::m_3DInterfaceScene = nullptr;
W3DAssetManager *W3DDisplay::m_assetManager = nullptr;

//=============================================================================
	// note, can't use the ones from PerfTimer.h 'cuz they are currently
	// only valid when "-vtune" is used... (srj)
// GeneralsX @build BenderAI 13/02/2026 Add platform-specific performance counter wrappers
inline Int64 getPerformanceCounter()
{
	Int64 tmp;
#ifdef _WIN32
	QueryPerformanceCounter((LARGE_INTEGER*)&tmp);
#else
	// Linux: Use time_compat.h wrapper which calls clock_gettime(CLOCK_MONOTONIC)
	QueryPerformanceCounter(&tmp);
#endif
	return tmp;
}

inline Int64 getPerformanceCounterFrequency()
{
	Int64 tmp;
#ifdef _WIN32
	QueryPerformanceFrequency((LARGE_INTEGER*)&tmp);
#else
	// Linux: Use time_compat.h wrapper which returns 10 million (100-nanosecond intervals)
	QueryPerformanceFrequency(&tmp);
#endif
	return tmp;
}

// W3DDisplay::W3DDisplay =====================================================
/** */
//=============================================================================
W3DDisplay::W3DDisplay()
{
	Int i;

	m_initialized = false;
	m_assetManager = nullptr;
	m_3DScene = nullptr;
	m_2DScene = nullptr;
	m_3DInterfaceScene = nullptr;
	m_averageFPS = TheGlobalData->m_framesPerSecondLimit;
	m_low1PercentFPS = TheGlobalData->m_framesPerSecondLimit;
#if defined(RTS_DEBUG)
	m_timerAtCumuFPSStart = 0;
#endif
	for (i=0; i<LightEnvironmentClass::MAX_LIGHTS; i++)
		m_myLight[i] = nullptr;
	m_2DRender = nullptr;
	m_isClippedEnabled = FALSE;
	m_clipRegion.lo.x = 0;
	m_clipRegion.lo.y = 0;
	m_clipRegion.hi.x = 0;
	m_clipRegion.hi.y = 0;

	for (i = 0; i < DisplayStringCount; i++)
		m_displayStrings[i] = nullptr;
	m_benchmarkDisplayString = nullptr;
	m_cinematicDisplayString = nullptr;

	m_batchTexture = nullptr;
	m_batchMode = DRAW_IMAGE_ALPHA;
	m_batchGrayscale = FALSE;
	m_batchNeedsInit = FALSE;

	m_historyOffset = 0;
	m_historyCount = 1;
	m_lastUpdateTime64 = 0;
	m_lastLow1PercentUpdateMs = 0;
	m_currentFPS = 30.0f;
	std::fill(m_durationHistory, m_durationHistory + FPS_HISTORY_SIZE, QuantizedUnsignedShort((UnsignedShort)(QuantizedTicksPerSecond / 30)));

#ifdef PROFILER_ENABLED
	m_profilerFrameCapture = NEW W3DProfilerFrameCapture();
#endif
}

static void uaFadeRelease();		// UA build: the pictures kept for the fade between pages, further down

// W3DDisplay::~W3DDisplay ====================================================
/** */
//=============================================================================
W3DDisplay::~W3DDisplay()
{
	uaFadeRelease();
#ifdef PROFILER_ENABLED
	delete m_profilerFrameCapture;
	m_profilerFrameCapture = nullptr;
#endif

	// get rid of the debug display
	delete m_debugDisplay;
	m_debugDisplay = nullptr;
	m_nativeDebugDisplay = nullptr;

	// delete the display strings
	for (int i = 0; i < DisplayStringCount; i++)
		TheDisplayStringManager->freeDisplayString(m_displayStrings[i]);

	// TheSuperHackers @fix Mauller/Tomsons26 28/04/2025 Free benchmark display string
	if( m_benchmarkDisplayString ) {
		TheDisplayStringManager->freeDisplayString(m_benchmarkDisplayString);
	}

	TheDisplayStringManager->freeDisplayString(m_cinematicDisplayString);

	// delete 2D renderer
	if( m_2DRender )
	{

		m_2DRender->Reset();
		delete m_2DRender;
		m_2DRender = nullptr;

	}

	//
	// delete all our views now since they are W3D views and we need to
	// free them BEFORE we shutdown W3D
	//
	Display::deleteViews();

	REF_PTR_RELEASE( m_3DScene );
	REF_PTR_RELEASE( m_2DScene );
	uaDioramaOver();
	REF_PTR_RELEASE( m_3DInterfaceScene );
	for (Int j=0; j<LightEnvironmentClass::MAX_LIGHTS; j++)
		REF_PTR_RELEASE( m_myLight[j] );

	PredictiveLODOptimizerClass::Free();

	// shutdown
	Debug_Statistics::Shutdown_Statistics();
	if (!TheGlobalData->m_headless)
	{
		if (TheW3DPostProcess)
		{
			delete TheW3DPostProcess;
			TheW3DPostProcess = nullptr;
		}
		W3DShaderManager::shutdown();
	}
	m_assetManager->Free_Assets();
	delete m_assetManager;
	if (!TheGlobalData->m_headless)
		WW3D::Shutdown();
	WWMath::Shutdown();
	delete TheW3DFileSystem;
	TheW3DFileSystem = nullptr;

}

// TheSuperHackers @tweak valeronm 20/03/2025 No longer filters resolutions by a 4:3 aspect ratio.
inline Bool isResolutionSupported(const ResolutionDescClass &res)
{
	static const Int minBitDepth = 24;

	return res.Width >= DEFAULT_DISPLAY_WIDTH && res.BitDepth >= minBitDepth;
}

// SDL3 display size providers for DX8Wrapper pillarbox (registered at init)
#ifdef SAGE_USE_SDL3
static bool SDL3_GetNativeDisplaySize(int& outW, int& outH, float& outDensity)
{
	extern SDL_Window* TheSDL3Window;
	if (!TheSDL3Window) return false;
	SDL_DisplayID displayId = SDL_GetDisplayForWindow(TheSDL3Window);
	const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(displayId);
	if (!mode || mode->w <= 0 || mode->h <= 0) return false;
	outDensity = mode->pixel_density > 0 ? mode->pixel_density : 1.0f;
	outW = (int)(mode->w * outDensity);
	outH = (int)(mode->h * outDensity);
	return true;
}

static bool SDL3_GetWindowSizeInPixels(int& outW, int& outH, float& outDensity)
{
	extern SDL_Window* TheSDL3Window;
	if (!TheSDL3Window) return false;
	int logW = 0, logH = 0, physW = 0, physH = 0;
	SDL_GetWindowSize(TheSDL3Window, &logW, &logH);
	SDL_GetWindowSizeInPixels(TheSDL3Window, &physW, &physH);
	if (physW <= 0 || physH <= 0) return false;
	outW = physW;
	outH = physH;
	outDensity = (logW > 0) ? (float)physW / (float)logW : 1.0f;
	return true;
}

// GeneralsX @bugfix GitHub Copilot 28/04/2026 Ensure SDL3 fullscreen transition actually lands in native fullscreen and foreground.
static void SDL3_EnsureNativeFullscreen(SDL_Window* window)
{
	if (!window) return;

	for (int attempt = 0; attempt < 3; ++attempt) {
		SDL_PumpEvents();
		if ((SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0) {
			break;
		}
		if (!SDL_SetWindowFullscreen(window, true)) {
			fprintf(stderr, "WARNING: SDL_SetWindowFullscreen(retry) failed: %s\n", SDL_GetError());
			break;
		}
	}

	SDL_RaiseWindow(window);
}

// GeneralsX @bugfix Claude 11/08/2026 Re-center the window after a resolution change. SDL keeps the
// window's top-left anchor across SDL_SetWindowSize(), so growing from the 1024x768 bootstrap size to
// the configured resolution expanded the window down and to the right, pushing it partly off-screen.
// Center on the window's current display, clamped to the usable bounds so it stays clear of the macOS
// menu bar / Linux panels.
//
// width/height MUST be logical points, not physical pixels — SDL_GetDisplayUsableBounds() reports
// logical coordinates, so mixing units here places the window by a factor of the display density.
static void SDL3_CenterWindowOnCurrentDisplay(SDL_Window* window, Int width, Int height)
{
	if (!window) return;

	const SDL_DisplayID displayId = SDL_GetDisplayForWindow(window);
	SDL_Rect usable{};
	if (displayId == 0 || !SDL_GetDisplayUsableBounds(displayId, &usable)) {
		fprintf(stderr, "WARNING: cannot resolve usable bounds for window display: %s\n", SDL_GetError());
		return;
	}

	Int x = usable.x + (usable.w - width) / 2;
	Int y = usable.y + (usable.h - height) / 2;

	// A window larger than the usable area must still anchor to that area's top-left corner, otherwise
	// the title bar ends up off-screen and the user cannot drag the window back into view.
	if (x < usable.x) x = usable.x;
	if (y < usable.y) y = usable.y;

	if (!SDL_SetWindowPosition(window, x, y)) {
		fprintf(stderr, "WARNING: SDL_SetWindowPosition(%d,%d) failed: %s\n", x, y, SDL_GetError());
	}
}

// GeneralsX @bugfix GitHub Copilot 27/04/2026 Apply SDL3 window sizing/fullscreen only after the final render resolution is known.
static void SDL3_ApplyWindowModeForRenderConfig(Bool windowed, Int renderWidth, Int renderHeight)
{
	extern SDL_Window* TheSDL3Window;
	if (!TheSDL3Window) return;

#if defined(__EMSCRIPTEN__)
	if (!SDL_SetWindowSize(TheSDL3Window, renderWidth, renderHeight)) {
		fprintf(stderr, "WARNING: SDL_SetWindowSize(%d,%d) failed: %s\n", renderWidth, renderHeight, SDL_GetError());
	}
	return;
#endif

	if (!windowed) {
		if (!SDL_SetWindowFullscreen(TheSDL3Window, false)) {
			fprintf(stderr, "WARNING: SDL_SetWindowFullscreen(false) failed: %s\n", SDL_GetError());
		}

		SDL_DisplayID displayId = SDL_GetDisplayForWindow(TheSDL3Window);
		const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(displayId);
		if (mode) {
			// GeneralsX @bugfix MrMeeseeks 02/07/2026 Pass nullptr to request Desktop Fullscreen (Spaces) instead of Exclusive mode.
			if (!SDL_SetWindowFullscreenMode(TheSDL3Window, nullptr)) {
				fprintf(stderr, "WARNING: SDL_SetWindowFullscreenMode(nullptr) failed: %s\n", SDL_GetError());
			}
		}
		else {
			fprintf(stderr, "WARNING: SDL_GetCurrentDisplayMode failed for fullscreen transition\n");
		}
	}
	else {
		// GeneralsX @bugfix Claude 11/08/2026 Convert the render resolution to logical points before
		// sizing the window. renderWidth/Height are PHYSICAL pixels — buildFilteredResolutions() clamps
		// against SDL3_GetNativeDisplaySize(), which returns mode->w * pixel_density — but
		// SDL_SetWindowSize() takes LOGICAL points. On a 2x Retina display that made the window twice as
		// wide as intended (a 3840px render size produced a 7680px-wide window), which spilled across
		// onto the adjacent monitor and dragged the whole window there, since SDL resolves a window's
		// display by its center point.
		//
		// Derive the ratio from the window itself rather than the display's pixel_density: the drawable
		// is only scaled when the window carries SDL_WINDOW_HIGH_PIXEL_DENSITY (set on macOS only), so
		// this correctly collapses to 1.0 elsewhere and leaves non-HiDPI platforms untouched.
		Int logicalWidth = renderWidth;
		Int logicalHeight = renderHeight;
		{
			int logW = 0, logH = 0, pixW = 0, pixH = 0;
			SDL_GetWindowSize(TheSDL3Window, &logW, &logH);
			SDL_GetWindowSizeInPixels(TheSDL3Window, &pixW, &pixH);
			if (logW > 0 && logH > 0 && pixW > 0 && pixH > 0) {
				const Real scaleX = (Real)pixW / (Real)logW;
				const Real scaleY = (Real)pixH / (Real)logH;
				if (scaleX > 0.0f) logicalWidth = (Int)(renderWidth / scaleX);
				if (scaleY > 0.0f) logicalHeight = (Int)(renderHeight / scaleY);
			}
		}

		if (!SDL_SetWindowSize(TheSDL3Window, logicalWidth, logicalHeight)) {
			fprintf(stderr, "WARNING: SDL_SetWindowSize(%d,%d) failed: %s\n", logicalWidth, logicalHeight, SDL_GetError());
		}
		SDL3_CenterWindowOnCurrentDisplay(TheSDL3Window, logicalWidth, logicalHeight);
	}

	if (!windowed) {
		if (!SDL_SetWindowFullscreen(TheSDL3Window, true)) {
			fprintf(stderr, "WARNING: SDL_SetWindowFullscreen(true) failed: %s\n", SDL_GetError());
		}
		SDL3_EnsureNativeFullscreen(TheSDL3Window);
	}
}
#endif

// Filtered resolution cache — built once, clamps widths to 4:3..16:9 and deduplicates.
struct FilteredRes { Int w, h, bits; };
static std::vector<FilteredRes> s_filteredResolutions;
static bool s_filteredDirty = true;

static void buildFilteredResolutions()
{
	s_filteredResolutions.clear();
	const RenderDeviceDescClass &devDesc = WW3D::Get_Render_Device_Desc(0);
	const DynamicVectorClass<ResolutionDescClass> &resolutions = devDesc.Enumerate_Resolutions();

	int nativeW = 0, nativeH = 0;
	float density = 1.0f;
	DX8Wrapper::GetNativeDisplaySize(nativeW, nativeH, density);

	for (int i = 0; i < resolutions.Count(); i++) {
		if (!isResolutionSupported(resolutions[i])) continue;
		Int w = resolutions[i].Width;
		Int h = resolutions[i].Height;
		Int bits = resolutions[i].BitDepth;
		if (nativeH > 0 && h > nativeH) continue;
		Int minW = h * 4 / 3;
		Int maxW = h * 16 / 9;
		if (w < minW) w = minW;
		if (w > maxW) w = maxW;
		bool duplicate = false;
		for (const auto& e : s_filteredResolutions) {
			if (e.w == w && e.h == h && e.bits == bits) { duplicate = true; break; }
		}
		if (!duplicate) s_filteredResolutions.push_back({w, h, bits});
	}
	s_filteredDirty = false;
}

Int W3DDisplay::getDisplayModeCount()
{
	if (s_filteredDirty) buildFilteredResolutions();
	return (Int)s_filteredResolutions.size();
}

void W3DDisplay::getDisplayModeDescription(Int modeIndex, Int *xres, Int *yres, Int *bitDepth)
{
	if (s_filteredDirty) buildFilteredResolutions();
	if (modeIndex >= 0 && modeIndex < (Int)s_filteredResolutions.size()) {
		*xres = s_filteredResolutions[modeIndex].w;
		*yres = s_filteredResolutions[modeIndex].h;
		*bitDepth = s_filteredResolutions[modeIndex].bits;
	}
}

void W3DDisplay::setGamma(Real gamma, Real bright, Real contrast, Bool calibrate)
{
	if (m_windowed)
		return;	//we don't allow gamma to change in window because it would affect desktop.

	Renderer::Set_Gamma(gamma,bright,contrast,calibrate, false);
}

/** Set resolution of display */
//=============================================================================
Bool W3DDisplay::setDisplayMode( UnsignedInt xres, UnsignedInt yres, UnsignedInt bitdepth, Bool windowed )
{
	const UnsignedInt oldWidth = getWidth();
	const UnsignedInt oldHeight = getHeight();
	const UnsignedInt oldBitDepth = getBitDepth();
	const Bool oldWindowed = getWindowed();

	if (WW3D_ERROR_OK == WW3D::Set_Device_Resolution(xres,yres,bitdepth,windowed,true))
	{
		#ifdef SAGE_USE_SDL3
		SDL3_ApplyWindowModeForRenderConfig(windowed, xres, yres);
		#endif
		Render2DClass::Set_Screen_Resolution(RectClass(0, 0, xres, yres));
		Display::setDisplayMode(xres, yres, bitdepth, windowed);

		// TheSuperHackers @tweak Font point sizes are scaled from the resolution, so every glyph
		// cached for the old resolution is now dead weight. Discard the current glyphs and start
		// with a clean slate.
		WW3DAssetManager::Get_Instance()->Free_All_FontChars_Glyph_Caches();

		return TRUE;
	}

	//set back to the original mode.
	WW3D::Set_Device_Resolution(oldWidth, oldHeight, oldBitDepth, oldWindowed, true);
	Render2DClass::Set_Screen_Resolution(RectClass(0, 0, oldWidth, oldHeight));
	Display::setDisplayMode(oldWidth, oldHeight, oldBitDepth, oldWindowed);
	return FALSE;	//did not change to a new mode.
}

Bool W3DDisplay::getViewportRect( Int& x, Int& y, Int& width, Int& height ) const
{
	return DX8Wrapper::Pillarbox_Get_Rect(x, y, width, height) ? TRUE : FALSE;
}

/** Set width of display */
//=============================================================================
void W3DDisplay::setWidth( UnsignedInt width )
{

	// extending functionality
	Display::setWidth( width );

	// our 2D renderer will use mapping coords to make (0,0) the upper left
	// of the screen with (width,height) at the lower right
	m_2DRender->Set_Coordinate_Range( RectClass( 0, 0, getWidth(), getHeight() ) );

}

// W3DDisplay::setHeight ======================================================
/** Set height of display */
//=============================================================================
void W3DDisplay::setHeight( UnsignedInt height )
{

	// extending functionality
	Display::setHeight( height );

	// our 2D renderer will use mapping coords to make (0,0) the upper left
	// of the screen with (width,height) at the lower right
	m_2DRender->Set_Coordinate_Range( RectClass( 0, 0, getWidth(), getHeight() ) );

}

void W3DDisplay::onBeginBatch()
{
	m_batchTexture = nullptr;
	m_batchMode = DRAW_IMAGE_ALPHA;
	m_batchGrayscale = FALSE;
	m_batchNeedsInit = TRUE;

	if (m_2DRender)
	{
		m_2DRender->Reset();
	}
}

void W3DDisplay::onEndBatch()
{
	REF_PTR_RELEASE(m_batchTexture);
}

void W3DDisplay::onFlush()
{
	if (m_2DRender && !m_batchNeedsInit)
	{
		m_2DRender->Render();
		m_2DRender->Reset();
		m_batchNeedsInit = TRUE;
	}
}

void W3DDisplay::setup2DRenderState(TextureClass *tex, DrawImageMode mode, Bool grayscale)
{
	if (m_isBatching)
	{
		if (!m_batchNeedsInit && m_batchTexture == tex && m_batchMode == mode && m_batchGrayscale == grayscale)
		{
			return;
		}

		onFlush();

		if (tex != m_batchTexture)
		{
			if (tex)
			{
				tex->Add_Ref();
			}
			if (m_batchTexture)
			{
				m_batchTexture->Release_Ref();
			}

			m_batchTexture = tex;
		}

		m_batchMode = mode;
		m_batchGrayscale = grayscale;
		m_batchNeedsInit = FALSE;
	}
	else if (m_2DRender)
	{
		m_2DRender->Reset();
	}

	if (m_2DRender)
	{
		if (tex)
		{
			m_2DRender->Enable_Texturing(TRUE);
			m_2DRender->Set_Texture(tex);
		}
		else
		{
			m_2DRender->Enable_Texturing(FALSE);
		}

		switch (mode)
		{
			default:
			case DRAW_IMAGE_ALPHA:
				m_2DRender->Enable_Additive(FALSE);
				m_2DRender->Enable_Alpha(TRUE);
				m_2DRender->Enable_Grayscale(grayscale);
				break;
			case DRAW_IMAGE_GRAYSCALE:
				m_2DRender->Enable_Additive(FALSE);
				m_2DRender->Enable_Alpha(TRUE);
				m_2DRender->Enable_Grayscale(TRUE);
				break;
			case DRAW_IMAGE_ADDITIVE:
				// UA build: alpha first, it sets both blend functions and would undo the additive ones
				m_2DRender->Enable_Alpha(FALSE);
				m_2DRender->Enable_Additive(TRUE);
				m_2DRender->Enable_Grayscale(grayscale);
				break;
			case DRAW_IMAGE_SOLID:
				m_2DRender->Enable_Additive(FALSE);
				m_2DRender->Enable_Alpha(FALSE);
				m_2DRender->Enable_Grayscale(grayscale);
				break;
		}
	}
}

// W3DDisplay::initAssets =====================================================
/** */
//=============================================================================
void W3DDisplay::initAssets()
{

}

// W3DDisplay::init3DScene ====================================================
/** */
//=============================================================================
void W3DDisplay::init3DScene()
{

}

// W3DDisplay::init2DScene ====================================================
/** This is the 2D scene, you can use it to draw on a 2D plane over the
	* 3D background */
//=============================================================================
void W3DDisplay::init2DScene()
{

}

// W3DDisplay::init ===========================================================
/** Initialize or re-initialize the W3D display system.  Here we need to
  * create our window, and get our 3D hardware setup and online */
//=============================================================================
void W3DDisplay::init()
{

	//
	// call our base class init, this method should be able to handle re-entry
	// with its own logic
	//
	Display::init();

	// handle re-entry for ourselves
	if( m_initialized )
	{

		/// @todo W3DDisplay needs RE-init logic!
		return;

	}
	// Override the W3D File system
	TheW3DFileSystem = NEW W3DFileSystem;

	// init the Westwood math library
	WWMath::Init();

	if (!TheGlobalData->m_headless)
	{
		uaDioramaInit();
		uaPaintInit();

		// create our 3D interface scene
		m_3DInterfaceScene = NEW_REF( RTS3DInterfaceScene, () );
		m_3DInterfaceScene->Set_Ambient_Light( Vector3( 1, 1, 1 ) );

		// create our 2D scene
		m_2DScene = NEW_REF( RTS2DScene, () );
		m_2DScene->Set_Ambient_Light( Vector3( 1, 1, 1 ) );

		// create our 3D scene
		m_3DScene =NEW_REF( RTS3DScene, () );
	#if defined(RTS_DEBUG)
		if( TheGlobalData->m_wireframe )
			m_3DScene->Set_Polygon_Mode( SceneClass::LINE );
	#endif
	//============================================================================
		// m_myLight = NEW_REF
	//============================================================================
		Int lindex;
		for (lindex=0; lindex<TheGlobalData->m_numGlobalLights; lindex++)
		{	m_myLight[lindex] = NEW_REF( LightClass, (LightClass::DIRECTIONAL) );
		}

		setTimeOfDay( TheGlobalData->m_timeOfDay );	//set each light to correct values for given time

		for (lindex=0; lindex<TheGlobalData->m_numGlobalLights; lindex++)
		{	m_3DScene->setGlobalLight( m_myLight[lindex], lindex );
		}

	#ifdef SAMPLE_DYNAMIC_LIGHT
		theDynamicLight = NEW_REF(W3DDynamicLight, ());
		Real red = 1;
		Real green = 1;
		Real blue = 0;
		if(red==0 && blue==0 && green==0) {
			red = green = blue = 1;
		}
		theDynamicLight->Set_Ambient( Vector3( red, green, blue ) );
		theDynamicLight->Set_Diffuse( Vector3( red, green, blue) );
		theDynamicLight->Set_Position(Vector3(0, 0, 4));
		theDynamicLight->Set_Far_Attenuation_Range(1, 8);
		// Note: Don't Add_Render_Object dynamic lights.
		m_3DScene->addDynamicLight( theDynamicLight );
	#endif

	}

	// create a new asset manager
	m_assetManager = NEW W3DAssetManager;
	m_assetManager->Register_Prototype_Loader(&_ParticleEmitterLoader );
	m_assetManager->Register_Prototype_Loader(&_AggregateLoader);
	m_assetManager->Set_WW3D_Load_On_Demand( true );

	if (!TheGlobalData->m_headless)
	{

		if (TheGlobalData->m_incrementalAGPBuf)
		{
			SortingRendererClass::SetMinVertexBufferSize(1);
		}

		// Register SDL3 display size providers for pillarbox before device init
#ifdef SAGE_USE_SDL3
		DX8Wrapper::Set_Display_Size_Provider(SDL3_GetNativeDisplaySize, SDL3_GetWindowSizeInPixels);
#endif

		// Sync configured graphics driver from Options.ini once GlobalData user-data path is ready.
		if (!TheGlobalData->getPath_UserData().isEmpty()) {
			OptionPreferences prefs;
			GeneralsX::Graphics::setConfiguredGraphicsDriver(prefs.getGraphicsDriver().str());
		}

		// GeneralsX @bugfix felipebraz 16/02/2026 Add detailed WW3D init logging
		fprintf(stderr, "DEBUG: About to call WW3D::Init() with ApplicationHWnd=%p\n", ApplicationHWnd);
		WW3DErrorType ww3d_result = WW3D::Init( ApplicationHWnd );

		// Decode error type
		const char* error_names[] = {
			"WW3D_ERROR_OK",
			"WW3D_ERROR_GENERIC",
			"WW3D_ERROR_LOAD_FAILED",
			"WW3D_ERROR_SAVE_FAILED",
			"WW3D_ERROR_WINDOW_NOT_OPEN",
			"WW3D_ERROR_INITIALIZATION_FAILED"
		};
		const char* error_name = (ww3d_result >= 0 && ww3d_result <= 5) ? error_names[ww3d_result] : "UNKNOWN";
		fprintf(stderr, "DEBUG: WW3D::Init() returned: %d (%s)\n", ww3d_result, error_name);

		if (ww3d_result != WW3D_ERROR_OK) {
			fprintf(stderr, "ERROR: WW3D::Init() failed with %s - graphics driver (%s) initialization error\n",
				error_name, GeneralsX::Graphics::getActiveGraphicsDriverName());
			throw ERROR_INVALID_D3D;	//failed to initialize.  User probably doesn't have DX 8.1
		}

		// GeneralsX @bugfix felipebraz 16/02/2026 Show window after DirectX8/DXVK initialized
		#ifdef SAGE_USE_SDL3
		extern SDL_Window* TheSDL3Window;
		if (TheSDL3Window) {
			fprintf(stderr, "DEBUG: Showing SDL3 window after WW3D init...\n");
			if (!UASelfTest_on() || getenv("UA_SELFTEST_SHOW"))
				SDL_ShowWindow(TheSDL3Window);
		}
		gx::SDL3SplashScreen::dismiss();
		#endif

		WW3D::Set_Prelit_Mode( WW3D::PRELIT_MODE_LIGHTMAP_MULTI_PASS );
		WW3D::Set_Collision_Box_Display_Mask(0x00);	///<set to 0xff to make collision boxes visible
		WW3D::Enable_Static_Sort_Lists(true);
		WW3D::Set_Thumbnail_Enabled(false);
		WW3D::Set_Screen_UV_Bias( TRUE );  ///< this makes text look good :)

		fprintf(stderr, "[DEBUG-WIN] W3DDisplay::init() - TheGlobalData->m_windowed=%d\n", (int)TheGlobalData->m_windowed);
		setWindowed( TheGlobalData->m_windowed );

		// create a 2D renderer helper
		m_2DRender = NEW Render2DClass;
		DEBUG_ASSERTCRASH( m_2DRender, ("Cannot create Render2DClass") );

		WW3DErrorType renderDeviceError;
		Int attempt = 0;
		do
		{
			switch (attempt)
			{
			case 0:
			{
				// set our default width and height and bit depth
				setWidth( TheGlobalData->m_xResolution );
				setHeight( TheGlobalData->m_yResolution );
				setBitDepth( DEFAULT_DISPLAY_BIT_DEPTH );
				break;
			}
			case 1:
			{
				// Getting the device at the default bit depth (32) didn't work, so try
				// getting a 16 bit display.  (Voodoo 1-3 only supported 16 bit.) jba.
				setBitDepth( MIN_DISPLAY_BIT_DEPTH );
				break;
			}
			case 2:
			{
				// TheSuperHackers @bugfix xezon 11/06/2025 Now tries a safe default resolution
				// if the custom resolution did not succeed. This is unlikely to happen but is possible
				// if the user writes an unsupported resolution in the Option Preferences or if the
				// graphics adapter does not support the minimum display resolution to begin with.
				Int xres = DEFAULT_DISPLAY_WIDTH;
				Int yres = DEFAULT_DISPLAY_HEIGHT;
				Int bitDepth = DEFAULT_DISPLAY_BIT_DEPTH;
				Int displayModeCount = getDisplayModeCount();
				Int displayModeIndex = 0;
				for (; displayModeIndex < displayModeCount; ++displayModeIndex)
				{
					getDisplayModeDescription(displayModeIndex, &xres, &yres, &bitDepth);
					if (xres * yres >= DEFAULT_DISPLAY_WIDTH * DEFAULT_DISPLAY_HEIGHT)
						break; // Is good enough. Use it.
				}
				TheWritableGlobalData->m_xResolution = xres;
				TheWritableGlobalData->m_yResolution = yres;
				setWidth( xres );
				setHeight( yres );
				setBitDepth( bitDepth );
				break;
			}
			}

			// TheSuperHackers @feature Mauller 13/03/2026 Add native MSAA support, must be set before creating render device
			WW3D::Set_MSAA_Mode((WW3D::MultiSampleModeEnum)TheWritableGlobalData->m_antiAliasLevel);

			renderDeviceError = WW3D::Set_Render_Device(
				0,
				getWidth(),
				getHeight(),
				getBitDepth(),
				getWindowed(),
				true );

			// TheSuperHackers @info Update the MSAA mode that was set as some GPU's may not support certain levels
			// Texture filtering must also be updated after render device initialization
			if (renderDeviceError == WW3D_ERROR_OK) {
				TheWritableGlobalData->m_antiAliasLevel = (UnsignedInt)WW3D::Get_MSAA_Mode();
				WW3D::Set_Texture_Filter(TheWritableGlobalData->m_textureFilteringMode);
				TheWritableGlobalData->m_textureFilteringMode = WW3D::Get_Texture_Filter();
				WW3D::Set_Anisotropy_Level(TheWritableGlobalData->m_textureAnisotropyLevel);
				TheWritableGlobalData->m_textureAnisotropyLevel = WW3D::Get_Anisotropy_Level();
			}

			++attempt;
		}
		while (attempt < 3 && renderDeviceError != WW3D_ERROR_OK);

		if (renderDeviceError != WW3D_ERROR_OK)
		{
			WW3D::Shutdown();
			WWMath::Shutdown();
			throw ERROR_INVALID_D3D;	//failed to initialize.  User probably doesn't have DX 8.1
			DEBUG_CRASH( ("Unable to set render device") );
			return;
		}
		// GeneralsX @bugfix Jaredl-Dev 28/08/2026 Import display-based texture depth and normalize it for WW3D.
		// Upstream PR: https://github.com/TheSuperHackers/GeneralsGameCode/pull/3181
		WW3D::Set_Texture_Bitdepth(getBitDepth() == 16 ? 16 : 32);

		#ifdef SAGE_USE_SDL3
		SDL3_ApplyWindowModeForRenderConfig(getWindowed(), getWidth(), getHeight());
		#endif

		//Check if level was never set and default to setting most suitable for system.
		if (TheGameLODManager->getStaticLODLevel() == STATIC_GAME_LOD_UNKNOWN)
		{
			TheGameLODManager->setStaticLODLevel(TheGameLODManager->getRecommendedStaticLODLevel());
		}
		else
		{
			//Static LOD level was applied during GameLOD manager init except for texture reduction
			//which needs to be applied here.
			TheGameClient->setTextureLOD(TheWritableGlobalData->m_textureReductionFactor);
		}

		if (TheGlobalData->m_displayGamma != 1.0f)
			setGamma(TheGlobalData->m_displayGamma,0.0f,1.0f,FALSE);
	}

	initAssets();

	if (!TheGlobalData->m_headless)
	{
		init2DScene();
		init3DScene();
		W3DShaderManager::init();

		TheW3DPostProcess = NEW W3DPostProcess;
		TheW3DPostProcess->init();

		// Create and initialize the debug display
		m_nativeDebugDisplay = NEW W3DDebugDisplay();
		m_debugDisplay = m_nativeDebugDisplay;
		if ( m_nativeDebugDisplay )
		{
			m_nativeDebugDisplay->init();
			GameFont *font;

			if (TheGlobalLanguageData && TheGlobalLanguageData->m_nativeDebugDisplay.name.isNotEmpty())
			{
				font=TheFontLibrary->getFont(
					TheGlobalLanguageData->m_nativeDebugDisplay.name,
					TheGlobalLanguageData->m_nativeDebugDisplay.size,
					TheGlobalLanguageData->m_nativeDebugDisplay.bold);
			}
			else
				font=TheFontLibrary->getFont( "FixedSys", 8, FALSE );

			m_nativeDebugDisplay->setFont( font );
			m_nativeDebugDisplay->setFontHeight( 13 );
			m_nativeDebugDisplay->setFontWidth( 9 );
		}
	}

	// we're now online
	m_initialized = true;
	m_lastUpdateTime64 = getPerformanceCounter();
	if( TheGlobalData->m_displayDebug )
	{
		m_debugDisplayCallback = StatDebugDisplay;
	}
}

// W3DDisplay::reset ===========================================================
/** Reset the W3D display system.  Here we need to
  * remove the objects from the previous map. */
//=============================================================================
void W3DDisplay::reset()
{

	Display::reset();

	if (TheW3DPostProcess)
	{
		TheW3DPostProcess->reset();
	}

	// TheSuperHackers @tweak Discard the current glyphs and start with a clean slate.
	// This can reduce the memory overhead from glyphs that are no longer needed from here on.
	WW3DAssetManager::Get_Instance()->Free_All_FontChars_Glyph_Caches();

	// Remove all render objects.

	if (m_3DScene != nullptr)
	{
		SceneIterator *sceneIter = m_3DScene->Create_Iterator();
		sceneIter->First();
		while(!sceneIter->Is_Done()) {
			RenderObjClass * robj = sceneIter->Current_Item();
			robj->Add_Ref();
			m_3DScene->Remove_Render_Object(robj);
			robj->Release_Ref();
			sceneIter->Next();
		}
		m_3DScene->Destroy_Iterator(sceneIter);
	}

	m_isClippedEnabled = FALSE;

	// release any unused assets from W3D
	/// @todo really need that "scene abstraction", having this stuff in the display is icky
	m_assetManager->Release_Unused_Assets();

	if (TheWritableGlobalData)
		TheWritableGlobalData->m_drawSkyBox =0;
}

const UnsignedInt START_CUMU_FRAME = LOGICFRAMES_PER_SECOND / 2;	// skip first half-sec

void W3DDisplay::addFpsSample(Real elapsedSeconds)
{
	QuantizedUnsignedShort duration = QuantizedUnsignedShort::fromSeconds(elapsedSeconds);

	m_currentFPS = 1.0f / elapsedSeconds;
	m_durationHistory[m_historyOffset] = duration;

	m_historyOffset = (m_historyOffset + 1) & (FPS_HISTORY_SIZE - 1);
	if (m_historyCount < FPS_HISTORY_SIZE)
	{
		m_historyCount++;
	}
}

Real W3DDisplay::calculateAverageFPS(Real timeWindowSeconds)
{
	UnsignedInt unitsSum = 0;
	Int samples = 0;
	const UnsignedInt windowUnits = (UnsignedInt)(timeWindowSeconds * QuantizedTicksPerSecond);

	for (Int i = 0; i < m_historyCount; ++i)
	{
		Int idx = (m_historyOffset - 1 - i) & (FPS_HISTORY_SIZE - 1);
		unitsSum += m_durationHistory[idx].getValue();
		samples++;

		if (unitsSum >= windowUnits)
		{
			break;
		}
	}

	return (Real)samples * QuantizedTicksPerSecond / (Real)unitsSum;
}

Real W3DDisplay::calculateLow1PercentFPS(Real timeWindowSeconds)
{
	UnsignedInt unitsSum = 0;
	Int sampleCount = 0;
	const UnsignedInt windowUnits = (UnsignedInt)(timeWindowSeconds * QuantizedTicksPerSecond);
	UnsignedShort sortBuffer[FPS_HISTORY_SIZE];

	Int i;
	for (i = 0; i < m_historyCount; ++i)
	{
		Int idx = (m_historyOffset - 1 - i) & (FPS_HISTORY_SIZE - 1);
		const UnsignedShort units = m_durationHistory[idx].getValue();
		unitsSum += units;
		sortBuffer[sampleCount++] = units;

		if (unitsSum >= windowUnits)
		{
			break;
		}
	}

	const Int low1PercentSampleCount = std::max((sampleCount + 50) / 100, 1);

	std::nth_element(sortBuffer, sortBuffer + low1PercentSampleCount, sortBuffer + sampleCount, std::greater<UnsignedShort>());

	UnsignedInt durationUnitsSum = 0;
	for (i = 0; i < low1PercentSampleCount; ++i)
	{
		durationUnitsSum += sortBuffer[i];
	}

	return (Real)low1PercentSampleCount * QuantizedTicksPerSecond / (Real)durationUnitsSum;
}

void W3DDisplay::updatePerformanceMetrics()
{
	const Int64 freq64 = getPerformanceCounterFrequency();
	const Int64 time64 = getPerformanceCounter();

#if defined(RTS_DEBUG)
	if (TheGameLogic->getFrame() == START_CUMU_FRAME)
	{
		m_timerAtCumuFPSStart = time64;
	}
#endif

	const Int64 timeDiff = time64 - m_lastUpdateTime64;
	Real elapsedSeconds = (Real)timeDiff / (Real)freq64;

	addFpsSample(elapsedSeconds);
	m_averageFPS = calculateAverageFPS(1.0f); // 1.0s window for smooth Dynamic LOD tracking and UI matching

	m_lastUpdateTime64 = time64;
}

#if defined(RTS_DEBUG)	//debug hack to view object under mouse stats
ICoord2D TheMousePos;
#endif

// W3DDisplay::gatherDebugStats ===================================================
/** Compute and display debug stats on screen */
//=============================================================================
void W3DDisplay::gatherDebugStats()
{
	static UnsignedInt s_framesRenderedSinceLastUpdate = 0;
	static Int64 s_lastUpdateTime64 = 0;
	static double s_timeSinceLastUpdateInSecs = 0.0;
	static Int s_drawCallsSinceLastUpdate = 0;
	static Int s_sortedPolysSinceLastUpdate = 0;

	// allocate the display strings if needed
	if( m_displayStrings[0] == nullptr )
	{
		GameFont *font;
		if (TheGlobalLanguageData && TheGlobalLanguageData->m_nativeDebugDisplay.name.isNotEmpty())
		{
			font=TheFontLibrary->getFont(
				TheGlobalLanguageData->m_nativeDebugDisplay.name,
				TheGlobalLanguageData->m_nativeDebugDisplay.size,
				TheGlobalLanguageData->m_nativeDebugDisplay.bold);
		}
		else
			font = TheFontLibrary->getFont( "FixedSys", 8, FALSE );

		for (int i = 0; i < DisplayStringCount; i++)
		{
			if (m_displayStrings[i] == nullptr)
			{
				m_displayStrings[i] = TheDisplayStringManager->newDisplayString();
				DEBUG_ASSERTCRASH( m_displayStrings[i], ("Failed to create DisplayString") );
				m_displayStrings[i]->setFont( font );
			}
		}

	}

	if (m_benchmarkDisplayString == nullptr)
	{
		GameFont *thisFont = TheFontLibrary->getFont( "FixedSys", 8, FALSE );
		m_benchmarkDisplayString = TheDisplayStringManager->newDisplayString();
		DEBUG_ASSERTCRASH( m_benchmarkDisplayString, ("Failed to create DisplayString") );
		m_benchmarkDisplayString->setFont( thisFont );
	}

	++s_framesRenderedSinceLastUpdate;
  s_drawCallsSinceLastUpdate += Debug_Statistics::Get_Draw_Calls();
	s_sortedPolysSinceLastUpdate += Debug_Statistics::Get_Sorting_Polygons();

	Int64 freq64 = getPerformanceCounterFrequency();
	Int64 time64 = getPerformanceCounter();

	s_timeSinceLastUpdateInSecs = ((double)(time64 - s_lastUpdateTime64) / (double)(freq64));

#ifdef EXTENDED_STATS
		static FILE *pListFile = nullptr;
		static Int64 lastFrameTime=0;
		static samples = 0;
		if (pListFile == nullptr) {
			pListFile = fopen("FrameRateLog.txt", "w");
		}
		samples++;
		if (pListFile && lastFrameTime && samples<100) {
			float timeSinceLastFrame = (float)((double)(time64-lastFrameTime) / (double)(freq64));
			fprintf(pListFile, "%d ", (int)(1/timeSinceLastFrame));
		}
		lastFrameTime = time64;
#endif

	// we update stats on a delay
	const Real UPDATE_RATE_SECS = 2.0;
	if( s_timeSinceLastUpdateInSecs >= UPDATE_RATE_SECS || TheGlobalData->m_constantDebugUpdate )
	{
		UnicodeString unibuffer, unibuffer2;
		UnicodeString fpsString;

		// setup texture stats
		Debug_Statistics::Record_Texture_Mode(Debug_Statistics::RECORD_TEXTURE_SIMPLE/*RECORD_TEXTURE_NONE*/);

		// frames per second
		double fps = (Real)s_framesRenderedSinceLastUpdate / s_timeSinceLastUpdateInSecs;
		double drawsPerFrame = Debug_Statistics::Get_Draw_Calls(); //(Real)s_drawCallsSinceLastUpdate / (Real)s_framesRenderedSinceLastUpdate;
		double sortPolysPerFrame = Debug_Statistics::Get_Sorting_Polygons();  //(Real)s_sortedPolysSinceLastUpdate / (Real)s_framesRenderedSinceLastUpdate;
		double skinDrawsPerFrame = Debug_Statistics::Get_DX8_Skin_Renders();

		if (fps<0.1) fps = 0.1;

		double ms = 1000.0f/fps;


#if defined(RTS_DEBUG)
		double cumuTime = ((double)(time64 - m_timerAtCumuFPSStart) / (double)(freq64));
		if (cumuTime < 0.0) cumuTime = 0.0;
		Int numFrames = (Int)TheGameLogic->getFrame() - (Int)START_CUMU_FRAME;
		double cumuFPS = (numFrames > 0 && cumuTime > 0.0) ? (numFrames / cumuTime) : 0.0;
		double skinPolysPerFrame = Debug_Statistics::Get_DX8_Skin_Polygons();

		Int LOD = TheGlobalData->m_terrainLOD;
		//unibuffer.format( L"FPS: %.2f, %.2fms mapLOD=%d [cumu FPS=%.2f] draws: %.2f sort: %.2f", fps, ms, LOD, cumuFPS, drawsPerFrame,sortPolysPerFrame);
		if (TheGlobalData->m_useFpsLimit)
				unibuffer.format( L"%.2f/%d FPS, ", fps, TheFramePacer->getFramesPerSecondLimit());
		else
				unibuffer.format( L"%.2f FPS, ", fps);

		unibuffer2.format( L"%.2fms [cumuFPS=%.2f] draws: %d skins: %d sortP: %d skinP: %d LOD %d", ms, cumuFPS, (Int)drawsPerFrame,(Int)skinDrawsPerFrame,(Int)sortPolysPerFrame, (Int)skinPolysPerFrame, LOD);
		unibuffer.concat(unibuffer2);
#else
		//Int LOD = TheGlobalData->m_terrainLOD;
		//unibuffer.format( L"FPS: %.2f, %.2fms mapLOD=%d draws: %.2f sort %.2f", fps, ms, LOD, drawsPerFrame,sortPolysPerFrame);
		unibuffer.format( L"FPS: %.2f, %.2fms draws: %.2f skins: %.2f sort %.2f", fps, ms, drawsPerFrame,skinDrawsPerFrame,sortPolysPerFrame);
		if (TheGlobalData->m_useFpsLimit)
		{
			unibuffer2.format(L", FPSLock %d",TheGlobalData->m_framesPerSecondLimit);
			unibuffer.concat(unibuffer2);
		}
#endif

		if (TheNetwork != nullptr) {
			fpsString.format( L"FPS: %.2f (Buf: %d)", fps, TheNetwork->getBufferedFramesAvailable() );
		} else {
			fpsString.format( L"FPS: %.2f", fps);
		}
		m_benchmarkDisplayString->setText( fpsString );

		Int polyPerFrame = Debug_Statistics::Get_DX8_Polygons();

#ifdef EXTENDED_STATS
		static float gameOverheadMS = 0.0f;
		static float consoleMS = 0.0f;
		static float threeDOverheadMS = 0.0f;
		static float terrainMS = 0.0f;
		static float objectMS = 0.0f;
		static float overlapMS = 0.0f;
		static int  extendedStats = 0;
		const int SHOW_STATS_TIME=12; // show extended stats for 5 cycles == 10 seconds.
		static enum {disabled, sync, gameOverhead, console, threeDOverhead, terrain, objects, overlap, normal} statMode = disabled;

		if (statMode == sync) {
			extendedStats = SHOW_STATS_TIME;
			statMode = gameOverhead;
		} else if (statMode == gameOverhead) {
			gameOverheadMS = ms;
			statMode = console;
			DX8Wrapper::stats.m_disableTerrain = true;
			DX8Wrapper::stats.m_disableOverhead = true;
			DX8Wrapper::stats.m_disableWater = true;
			DX8Wrapper::stats.m_disableObjects = true;
			DX8Wrapper::stats.m_disableConsole = false;
			DX8Wrapper::stats.m_debugLinesToShow = 1;
		} else if (statMode == console) {
			consoleMS = ms;
			statMode = threeDOverhead;
			DX8Wrapper::stats.m_disableTerrain = true;
			DX8Wrapper::stats.m_disableOverhead = true;
			DX8Wrapper::stats.m_disableWater = true;
			DX8Wrapper::stats.m_disableObjects = true;
			DX8Wrapper::stats.m_disableConsole = true;
			DX8Wrapper::stats.m_debugLinesToShow = 1;
		} else if (statMode == threeDOverhead) {
			threeDOverheadMS = ms;
			statMode = terrain;
			DX8Wrapper::stats.m_disableTerrain = false;
			DX8Wrapper::stats.m_disableOverhead = true;
			DX8Wrapper::stats.m_disableWater = true;
			DX8Wrapper::stats.m_disableObjects = true;
			DX8Wrapper::stats.m_disableConsole = true;
			DX8Wrapper::stats.m_debugLinesToShow = 1;
		} else if (statMode == terrain) {
			terrainMS = ms;
			statMode = objects;
			DX8Wrapper::stats.m_disableOverhead = true;
			DX8Wrapper::stats.m_disableTerrain = true;
			DX8Wrapper::stats.m_disableWater = true;
			DX8Wrapper::stats.m_disableObjects = false;
			DX8Wrapper::stats.m_disableConsole = true;
			DX8Wrapper::stats.m_debugLinesToShow = 1;
		} else if (statMode == objects) {
			objectMS = ms;
			statMode = overlap;
			DX8Wrapper::stats.m_disableOverhead = false;
			DX8Wrapper::stats.m_disableTerrain = false;
			DX8Wrapper::stats.m_disableWater = false;
			DX8Wrapper::stats.m_disableObjects = false;
			DX8Wrapper::stats.m_disableConsole = true;
			DX8Wrapper::stats.m_sleepTime = (int)(terrainMS);
			DX8Wrapper::stats.m_debugLinesToShow = 1;
		} else if (statMode == overlap) {
			overlapMS = ms;
			statMode = normal;
			DX8Wrapper::stats.m_disableOverhead = false;
			DX8Wrapper::stats.m_disableTerrain = false;
			DX8Wrapper::stats.m_disableWater = false;
			DX8Wrapper::stats.m_disableObjects = false;
			DX8Wrapper::stats.m_disableConsole = true;
			DX8Wrapper::stats.m_sleepTime = 0;
			DX8Wrapper::stats.m_debugLinesToShow = 1;
		} else if (statMode == normal) {
			overlapMS = (ms + ((int)terrainMS) - overlapMS );
			statMode = disabled;
			extendedStats = SHOW_STATS_TIME;

			// Done collecting stats. Re-enable stuff
			DX8Wrapper::stats.m_disableConsole = false;
			DX8Wrapper::stats.m_debugLinesToShow = -1;
		} else if (!DX8Wrapper::stats.m_showingStats) {
			// start collecting extended info.
			DX8Wrapper::stats.m_showingStats = true;
			DX8Wrapper::stats.m_disableOverhead = false;
			DX8Wrapper::stats.m_disableTerrain = true;
			DX8Wrapper::stats.m_disableWater = true;
			DX8Wrapper::stats.m_disableObjects = true;
			DX8Wrapper::stats.m_disableConsole = true;
			DX8Wrapper::stats.m_debugLinesToShow = 1;
			statMode = sync;
			gameOverheadMS = 0.0f;
			threeDOverheadMS = 0.0f;
			terrainMS = 0.0f;
			objectMS = 0.0f;
		}
		if (statMode != disabled) {
			unibuffer.format(L"FPS: %.2f, %.2fms - Collecting extended stats.", fps, ms);
		} else if (extendedStats>0) {
			extendedStats--;
			unibuffer.format( L"FPS: %.2f, %.2fms - OH %.2fms, Console %.2fms, 3D OH %.2fms, Terrain %.2fms, Obs %.2fms, CPU %.2fms",
				fps, ms, gameOverheadMS, consoleMS, threeDOverheadMS, terrainMS, objectMS, overlapMS);
			if (extendedStats==SHOW_STATS_TIME-2) {
				char bufferA[ 256 ];
				sprintf( bufferA, "FPS: %.2f, %.2fms - OH %.2fms, Console %.2fms, 3D OH %.2fms, Terrain %.2fms, Obs %.2fms, CPU %.2fms\n",
					fps, ms, gameOverheadMS, consoleMS, threeDOverheadMS, terrainMS, objectMS, overlapMS);
				::OutputDebugString(bufferA);
				if (pListFile) {
					fprintf(pListFile, "\n%s", bufferA);
				}
				sprintf( bufferA, "Polygons: per frame %d, per second %d\n", polyPerFrame,
						(Int)(polyPerFrame*fps));
				::OutputDebugString(bufferA);
				if (pListFile) {
					fprintf(pListFile, "%s", bufferA);
					fflush(pListFile);
				}
			}
		}
 		if (pListFile) {
			fprintf(pListFile, "\nFPS: %.2f, %.2fms\n", fps, ms);
			fflush(pListFile);
		}
		if (pListFile) {
			samples = 0;
			if (statMode != disabled) {
				fprintf(pListFile, "Stat%d-", statMode);
			}
		}

#endif
		// check for debug D3D
		Bool debugD3D=false;
		RegistryClass registry ("Software\\Microsoft\\Direct3d");
		if (registry.Is_Valid ()) {
			if (registry.Get_Int ("LoadDebugRuntime", 0) == 1) {
				debugD3D = true;
			}
		}
		if (debugD3D) {
			unibuffer.concat(L", DEBUG D3D");
		}
#ifdef RTS_DEBUG
		unibuffer.concat(L", DEBUG app");
#endif

		m_displayStrings[FPS]->setText( unibuffer );

		// Actual GameLogic frame number
		unibuffer.format(L"Frame: %d", TheGameLogic->getFrame());
		m_displayStrings[Frame]->setText( unibuffer );

		// polygons this frame
		unibuffer.format( L"Polygons: per frame %d, per second %d", polyPerFrame,
				(Int)(polyPerFrame*fps));
		m_displayStrings[Polygons]->setText( unibuffer );

		// vertices this frame
		unibuffer.format( L"Vertices: %d", Debug_Statistics::Get_DX8_Vertices() );
		m_displayStrings[Vertices]->setText( unibuffer );

		//
		// I'm adjusting the texture memory usage counter by subtracting
		// out the terrain alpha texture (since it's really == terrain texture).
		//
		unibuffer.format( L"Video RAM: %d", Debug_Statistics::Get_Record_Texture_Size() - 1376256 );
		m_displayStrings[VideoRam]->setText( unibuffer );

		s_lastUpdateTime64 = time64;
		s_timeSinceLastUpdateInSecs = 0.0f;
		s_framesRenderedSinceLastUpdate = 0;
		s_drawCallsSinceLastUpdate = 0;
		s_sortedPolysSinceLastUpdate = 0;

		// terrain stats
		unibuffer.format( L"3-Way Blends: %d/%d, Shoreline Blends: %d/%d", TheTerrainRenderObject->getNumExtraBlendTiles(TRUE),
			TheTerrainRenderObject->getNumExtraBlendTiles(FALSE),
			TheTerrainRenderObject->getNumShoreLineTiles(TRUE),
			TheTerrainRenderObject->getNumShoreLineTiles(FALSE));
		m_displayStrings[TerrainStats]->setText( unibuffer );

		// misc debug info
		Coord3D camPos = TheTacticalView->getPosition();
		Real zoom = TheTacticalView->getZoom();
		Real pitch = TheTacticalView->getPitch();
		Real FXPitch = TheTacticalView->getFXPitch();
		Real angle = TheTacticalView->getAngle();
		Real FOV = TheTacticalView->getFieldOfView();
		Real terrainHeight = TheTacticalView->getTerrainHeightAtPivot();
		Real actualHeightAboveGround = TheTacticalView->getCurrentHeightAboveGround();

		unibuffer.format(
			L"Camera zoom: %.3f, pitch: %.2f, FXpitch: %.2f, yaw: %.2f, pos: (%.2f, %.2f, %.2f), FOV: %.2f\n"
			L"Height above ground: %.2f, Terrain height at camera pivot: %.2f",
			zoom,
			RAD_TO_DEGF(pitch),
			RAD_TO_DEGF(FXPitch),
			RAD_TO_DEGF(angle),
			camPos.x, camPos.y, camPos.z,
			RAD_TO_DEGF(FOV),
			actualHeightAboveGround, terrainHeight );

		m_displayStrings[DebugInfo]->setText( unibuffer );

		// display the keyboard modifier and mouse states.
		unibuffer.format( L"States: " );
		if( TheKeyboard->isShift() )
		{
			unibuffer.concat( L"Shift(" );
			if( TheKeyboard->getModifierFlags() & KEY_STATE_LSHIFT )
			{
				unibuffer.concat( L"L" );
			}
			if( TheKeyboard->getModifierFlags() & KEY_STATE_RSHIFT )
			{
				unibuffer.concat( L"R" );
			}
			unibuffer.concat( L") " );
		}
		if( TheKeyboard->isCtrl() )
		{
			unibuffer.concat( L"Ctrl(" );
			if( TheKeyboard->getModifierFlags() & KEY_STATE_LCONTROL )
			{
				unibuffer.concat( L"L" );
			}
			if( TheKeyboard->getModifierFlags() & KEY_STATE_RCONTROL )
			{
				unibuffer.concat( L"R" );
			}
			unibuffer.concat( L") " );
		}
		if( TheKeyboard->isAlt() )
		{
			unibuffer.concat( L"Alt(" );
			if( TheKeyboard->getModifierFlags() & KEY_STATE_LALT )
			{
				unibuffer.concat( L"L" );
			}
			if( TheKeyboard->getModifierFlags() & KEY_STATE_RALT )
			{
				unibuffer.concat( L"R" );
			}
			unibuffer.concat( L") " );
		}

		const MouseIO *mouseStatus = TheMouse->getMouseStatus();

		if( mouseStatus->leftState )
		{
			unibuffer.concat( L"LMB " );
		}
		if( mouseStatus->middleState )
		{
			unibuffer.concat( L"MMB " );
		}
		if( mouseStatus->rightState )
		{
			unibuffer.concat( L"RMB " );
		}

		Object *object = nullptr;
#if defined(RTS_DEBUG)	//debug hack to view object under mouse stats
		Drawable *draw = 	TheTacticalView->pickDrawable(&TheMousePos, FALSE, (PickType)0xffffffff );
#else
		Drawable *draw = TheGameClient->findDrawableByID( TheInGameUI->getMousedOverDrawableID() );
#endif
		if( draw  )
			object = draw->getObject();
		if( object )
		{
			unibuffer2.format( L"Moused over object: %S (%d) ", object->getTemplate()->getName().str(), object->getID() );
			unibuffer.concat( unibuffer2 );
		}
		else
		{
			unibuffer.concat( L"Moused over object: TERRAIN " );
		}

		m_displayStrings[ KEY_MOUSE_STATES ]->setText( unibuffer );

		//display the x and y mouse coordinates
		const MouseIO *mouseIO = TheMouse->getMouseStatus();
		Coord3D worldPos;
		if( TheTacticalView->screenToTerrain(&mouseIO->pos, &worldPos) )
		{
			unibuffer.format( L"Mouse position: screen: (%d, %d), world: (%g, %g, %g)",
				mouseIO->pos.x, mouseIO->pos.y, worldPos.x, worldPos.y, worldPos.z);
		}
		else
		{
			unibuffer.format( L"Mouse position: screen: (%d, %d), world: none",
				mouseIO->pos.x, mouseIO->pos.y);
		}
		m_displayStrings[MousePosition]->setText( unibuffer );

		//display the number of particles in the world and being displayed on screen
		Int totalParticles = TheParticleSystemManager->getParticleCount();
		Int onScreenParticleCount = TheParticleSystemManager->getOnScreenParticleCount();
		unibuffer.format( L"Particles: %d in world, %d being displayed", totalParticles, onScreenParticleCount );
		m_displayStrings[Particles]->setText( unibuffer );

		//display the terrain-conforming particle load
		unibuffer.format( L"Terrain Particles: %d tris, %d draws",
			Debug_Statistics::Get_Terrain_Particle_Triangles(),
			Debug_Statistics::Get_Terrain_Particle_Batches() );
		m_displayStrings[TerrainParticles]->setText( unibuffer );

		//display the number of objects in the world
		UnsignedInt objCount = TheGameLogic->getObjectCount();
		UnsignedInt objScreenCount = TheGameClient->getRenderedObjectCount();

		unibuffer.format(L"Objects: %d in world, %d being displayed", objCount, objScreenCount );
		m_displayStrings[Objects]->setText( unibuffer );

		// Network incoming bandwidth stats
		if (TheNetwork != nullptr) {
			unibuffer.format(L"IN: %.2f bytes/sec, %.2f packets/sec",
				TheNetwork->getIncomingBytesPerSecond(), TheNetwork->getIncomingPacketsPerSecond());
			m_displayStrings[NetIncoming]->setText( unibuffer );

			// Network outgoing bandwidth stats
			unibuffer.format(L"OUT: %.2f bytes/sec, %.2f packets/sec",
				TheNetwork->getOutgoingBytesPerSecond(), TheNetwork->getOutgoingPacketsPerSecond());
			m_displayStrings[NetOutgoing]->setText( unibuffer );

			// Network performance stats
			unibuffer.format(L"Run Ahead: %d, Net FPS: %d, Packet arrival cushion: %d",
				TheNetwork->getRunAhead(), TheNetwork->getFrameRate(), TheNetwork->getPacketArrivalCushion());
			m_displayStrings[NetStats]->setText( unibuffer );

			// Client frame rate averages for all players in the game.  This only works right for the packet router.
			unibuffer.clear();
			Int numPlayers = TheNetwork->getNumPlayers();
			for (Int i = 0; i < numPlayers; ++i) {
				UnicodeString tempstr;
				tempstr.format(L"%s: %d ", TheNetwork->getPlayerName(i).str(), TheNetwork->getSlotAverageFPS(i));
				unibuffer.concat(tempstr);
			}
			m_displayStrings[NetFPSAverages]->setText( unibuffer );
		} else {
//			unibuffer.format(L"IN: 0.0 bytes/sec, 0.0 packets/sec");
//			m_displayStrings[NetIncoming]->setText( unibuffer );

			// Network outgoing bandwidth stats
//			unibuffer.format(L"OUT: 0.0 bytes/sec, 0.0 packets/sec");
//			m_displayStrings[NetOutgoing]->setText( unibuffer );
			unibuffer.clear();
//			unibuffer.format(L"Network not present");
			m_displayStrings[NetOutgoing]->setText(unibuffer);
			m_displayStrings[NetIncoming]->setText(unibuffer);
			m_displayStrings[NetStats]->setText(unibuffer);
			m_displayStrings[NetFPSAverages]->setText( unibuffer );
		}

		// selected object info stats
		unibuffer.format( L"Select Info: '%d' drawables selected", TheInGameUI->getSelectCount() );



		//Sorry, guys. I need a special kluge here to get constantdebug results for angry mob.
		//Do no be cross with me.
		//if there is not exactly one drawable selected it will report on the moused-over drawable
		if (TheInGameUI->getSelectCount() == 1)
			draw = TheInGameUI->getFirstSelectedDrawable();


		if( draw )
		{
			Object *obj = draw->getObject();
			AsciiString objectName;

			objectName.set( "No-Name" );
			if( obj && obj->getName().isEmpty() == FALSE )
				objectName = obj->getName();

			unibuffer.format( L"Select Info: '%S'(%S) at (%.3f,%.3f,%.3f)",
												draw->getTemplate()->getName().str(),
												objectName.str(),
												draw->getPosition()->x,
												draw->getPosition()->y,
												draw->getPosition()->z
											);

			const PhysicsBehavior *physics = obj->getPhysics();
			PhysicsTurningType turnType = physics ? physics->getTurning() : TURN_NONE;

			const DrawableLocoInfo *locoInfo = draw->getLocoInfo();
			if( locoInfo )
			{
				unibuffer2.format( L"\nPhysics Info -- Turn: %d, Pitch(accel): %.3f(%.3f), Roll(accel): %.3f(%.3f)",
													 turnType,
													 locoInfo->m_accelerationPitch, locoInfo->m_accelerationPitchRate,
													 locoInfo->m_accelerationRoll, locoInfo->m_accelerationRollRate );
				unibuffer.concat( unibuffer2 );
			}






			// (gth) compute some stats about the rendering cost of this drawable
#if defined(RTS_DEBUG)
			RenderCost rcost;
			for (DrawModule** dm = draw->getDrawModules(); *dm; ++dm)
			{
				(*dm)->getRenderCost(rcost);
			}
			if (rcost.getDrawCallCount() > 0)
			{
				unibuffer2.format( L"\ndraw calls: %d(+%d) sort meshes: %d skins: %d  bones: %d",rcost.getDrawCallCount(),rcost.getShadowDrawCount(),rcost.getSortedMeshCount(),rcost.getSkinMeshCount(),rcost.getBoneCount());
				unibuffer.concat( unibuffer2 );
			}
#endif

			unibuffer.concat( L"\nModelStates: " );
			ModelConditionFlags mcFlags = draw->getModelConditionFlags();
			const int numEntriesPerLine = 4;
			int lineCount = 0;

			for( int i = 0; i < MODELCONDITION_COUNT; i++ )
			{
				if( mcFlags.test( i ) )
				{
					unibuffer2.format( L"%S ", ModelConditionFlags::getBitNames()[ i ] );
					unibuffer.concat( unibuffer2 );
					lineCount++;
					if( lineCount == numEntriesPerLine )
					{
						lineCount = 0;
						unibuffer.concat( L"\n" );
					}
				}
			}

			//Render ALL modelcondition statii

		}
		m_displayStrings[ SelectedInfo ]->setText( unibuffer );

	}

}

// W3DDisplay::drawDebugStats =================================================
/** Draw debug statistics */
//=============================================================================
void W3DDisplay::drawDebugStats()
{
	Int	x = 3;
	Int	y = 30;
	Color textColor = GameMakeColor( 255, 255, 255, 255 );
	Color dropColor = GameMakeColor( 0, 0, 0, 255 );

	int linesOfStrings = DisplayStringCount;
#ifdef EXTENDED_STATS
	if (DX8Wrapper::stats.m_debugLinesToShow > -1)
	{
		linesOfStrings = DX8Wrapper::stats.m_debugLinesToShow;
	}

#endif


	Int w, h;
	for (int i = 0; i < linesOfStrings; i++)
	{
		m_displayStrings[i]->draw( x, y, textColor, dropColor );
		m_displayStrings[i]->getSize(&w, &h);
		y += h;
	}

}

// W3DDisplay::drawFPSStats =================================================
/** Draw the FPS on the screen */
//=============================================================================
void W3DDisplay::drawFPSStats()
{
	Int	x = 3;
	Int	y = 20;
	Color textColor = GameMakeColor( 255, 255, 255, 255 );
	Color dropColor = GameMakeColor( 0, 0, 0, 255 );

	int linesOfStrings = 1;

	for (int i = 0; i < linesOfStrings; i++)
	{
		m_benchmarkDisplayString->draw( x, y, textColor, dropColor );
	}
}


//=============================================================================
void StatDebugDisplay( DebugDisplayInterface *, void *, FILE *fp )
{
	DEBUG_CRASH(("This should never be called directly, but is just a placeholder for drawDebugStats()"));
}

// W3DDisplay::drawCurrentDebugDisplay =================================================
/** Draw current debug display */
//=============================================================================
void W3DDisplay::drawCurrentDebugDisplay()
{
	if (m_debugDisplayCallback == StatDebugDisplay)
	{
		drawDebugStats();
	}
	else
	{
		if ( m_debugDisplay && m_debugDisplayCallback )
		{
			m_debugDisplay->reset();
			m_debugDisplayCallback( m_debugDisplay, m_debugDisplayUserData, nullptr );
		}
	}
}

// W3DDisplay::calculateTerrainLOD =================================================
/** Calculates an adequately speedy terrain Level Of Detail. */
//=============================================================================
void W3DDisplay::calculateTerrainLOD()
{
	const Int NUM_SAMPLES=20;
	const Int NUM_TO_DISCARD=5;

	Int64 freq64 = getPerformanceCounterFrequency();

	char buf[_MAX_PATH];
	float frameTime = 0;
	float maxTimeLimit = TheGlobalData->m_terrainLODTargetTimeMS/1000.0f;
	TerrainLOD goodLOD = TERRAIN_LOD_MIN;
	TerrainLOD curLOD = TERRAIN_LOD_AUTOMATIC;
	Int count = 0;
#ifdef RTS_DEBUG
	// just go to TERRAIN_LOD_NO_WATER, mirror off.
	TheWritableGlobalData->m_terrainLOD = TERRAIN_LOD_NO_WATER;
	m_3DScene->drawTerrainOnly(false);
	TheTerrainRenderObject->adjustTerrainLOD(0);
	return;
#endif
	do {
		Int i;
		float timeForFrame=0;
		frameTime = 0;
		switch(curLOD) {
			default: curLOD = TERRAIN_LOD_DISABLE; break;
			case TERRAIN_LOD_AUTOMATIC: curLOD = TERRAIN_LOD_MAX; break;
			case TERRAIN_LOD_MAX: curLOD = TERRAIN_LOD_NO_WATER; break;
			case TERRAIN_LOD_NO_WATER: curLOD = TERRAIN_LOD_DISABLE; break;
		}
		if (curLOD == TERRAIN_LOD_DISABLE) {
			break;
		}
		TheWritableGlobalData->m_terrainLOD = curLOD;
		m_3DScene->drawTerrainOnly(true);
		TheTerrainRenderObject->adjustTerrainLOD(0);
		for (i=0; i<NUM_SAMPLES; i++) {
			Int64 startTime64 = getPerformanceCounter();
			// start render block
			updateViews();
			if (WW3D::Begin_Render( true, true, Vector3( 0.0f, 0.0f, 0.0f ) ) == WW3D_ERROR_OK)
			{
				// draw all views of the world
				drawViews();
				// render is all done!
				WW3D::End_Render();
			}
			Int64 time64 = getPerformanceCounter();
			timeForFrame = (float)((double)(time64-startTime64) / (double)(freq64));
			sprintf(buf, "%.2fms ", timeForFrame*1000.0f);
			::OutputDebugString(buf);
			if (i>=NUM_TO_DISCARD) {
				frameTime += timeForFrame;
				if (i>NUM_TO_DISCARD+1 &&
					(timeForFrame / ((i+1)-NUM_TO_DISCARD)) > 2*maxTimeLimit) {
					i++;
					break;
				}
			}
		}
		frameTime /= ((i)-NUM_TO_DISCARD);
		count++;
		sprintf(buf, "\n LOD %d, time %.2fms\n", curLOD, frameTime*1000.0f);
		::OutputDebugString(buf);
		if (frameTime<maxTimeLimit && goodLOD<curLOD) {
			goodLOD = curLOD;
		}
		if (frameTime < maxTimeLimit) break;
	} while (count<10);

	TheWritableGlobalData->m_terrainLOD = goodLOD;
	m_3DScene->drawTerrainOnly(false);
	TheTerrainRenderObject->adjustTerrainLOD(0);
#ifdef RTS_DEBUG
	DEBUG_ASSERTCRASH(count<10, ("calculateTerrainLOD") );
#endif

}


Real W3DDisplay::getAverageFPS()
{
	return m_averageFPS;
}

Real W3DDisplay::getLow1PercentFPS()
{
	const UnsignedInt now = timeGetTime();
	const UnsignedInt elapsedMs = now - m_lastLow1PercentUpdateMs;
	if (elapsedMs >= 1000)
	{
		m_low1PercentFPS = calculateLow1PercentFPS(3.0f);
		m_lastLow1PercentUpdateMs = now - (elapsedMs % 1000);
	}
	return m_low1PercentFPS;
}

Real W3DDisplay::getCurrentFPS()
{
	return m_currentFPS;
}

Int W3DDisplay::getLastFrameDrawCalls()
{
	return Debug_Statistics::Get_Draw_Calls();
}

// W3DDisplay::update =========================================================
/** Update the client state of the W3D Display */
//=============================================================================
void W3DDisplay::update()
{
	Display::update();

	if (TheGlobalData->m_headless)
		return;

	// TheSuperHackers @bugfix The client updates have moved here from W3DDisplay::draw, so that
	// they also advance when the draw is skipped, for example when the window is minimized.

	const Bool freezeTime = TheFramePacer->isTimeFrozen();

	if ((!freezeTime || TheFramePacer->isGameHalted()) && TheScriptEngine->isTimeFast())
	{
		/// @todo: I'm assuming the first view is our main 3D view.
		W3DView *primaryW3DView=(W3DView *)getFirstView();
		primaryW3DView->updateCameraMovements();  // Update camera motion effects.
		return;
	}

	//update state of all the terrain tracks (fade, remove, etc.)
	if (TheGlobalData->m_loadScreenRender != TRUE)
	{
		if (TheTerrainTracksRenderObjClassSystem)
			TheTerrainTracksRenderObjClassSystem->update();
	}

	WW3D::Update_Logic_Frame_Time(TheFramePacer->getLogicTimeStepMilliseconds());

	// TheSuperHackers @info This binds the WW3D update to the logic update.
	WW3D::Sync(TheGameLogic->hasUpdated());

	// update all views of the world - recomputes data which will affect drawing
	if (DX8Wrapper::_Get_D3D_Device8() && (DX8Wrapper::_Get_D3D_Device8()->TestCooperativeLevel()) == D3D_OK)
	{
		// Checking if we have the device before updating views because the heightmap crashes otherwise while
		// trying to refresh the visible terrain geometry.
		// TheSuperHackers @todo Remove the renderer dependency from the update.
		updateViews();
	}
}

//=============================================================================
void W3DDisplay::step()
{
	stepViews();
}

//DECLARE_PERF_TIMER(BigAssRenderLoop)

/// UA build: where a drop of rain ends, FALSE where this player sees only black
static bool uaRainPlace( float x, float y, float *z )
{
	Coord3D p;
	p.set(x, y, 0.0f);
	if (ThePartitionManager->getShroudStatusForPlayer(ThePlayerList->getLocalPlayer()->getPlayerIndex(), &p) == CELLSHROUD_SHROUDED)
		return false;
	Real ground = TheTerrainLogic->getGroundHeight(x, y), water = 0.0f;
	if (TheTerrainLogic->isUnderwater(x, y, &water) && water > ground)
		ground = water;
	*z = ground;
	return true;
}

/// UA build: the rain is a part of the world, so it is drawn before the picture goes through the shaders
static void uaDrawRain()
{
	Real night = 0.0f, rain = 0.0f;
	UAWeather_look(&night, &rain);
	W3DView *view = (W3DView *)TheTacticalView;
	if (rain <= 0.01f || !view || !view->get3DCamera() || !ThePartitionManager || !TheTerrainLogic || !ThePlayerList)
		return;
	UARainLook look;
	Matrix4x4 proj;
	view->get3DCamera()->Get_D3D_Projection_Matrix(&proj);
	Matrix3D eye;
	view->get3DCamera()->Get_View_Matrix(&eye);
	// W3D keeps its matrices as columns, Direct3D as rows
	for (Int i = 0; i < 4; ++i)
		for (Int j = 0; j < 4; ++j)
		{
			look.projection[i * 4 + j] = proj[j][i];
			look.view[i * 4 + j] = j < 3 ? eye[j][i] : (i == 3 ? 1.0f : 0.0f);
		}
	const Coord3D from = TheTacticalView->get3DCameraPosition();
	look.eye[0] = from.x; look.eye[1] = from.y; look.eye[2] = from.z;
	look.light[0] = 0.95f - 0.55f * night;
	look.light[1] = 0.95f - 0.48f * night;
	look.light[2] = 0.95f - 0.30f * night;
	look.power = rain;
	look.seconds = (timeGetTime() % 3600000u) / 1000.0;
	UARain_draw(look, uaRainPlace);
	DX8Wrapper::Invalidate_Cached_Render_States();
	ShaderClass::Invalidate();
}

/// UA build: how far the trenches shoot, while Alt is held, the circles of the goods of the shop, and the answer to an order to go
static void uaDrawRanges()
{
	W3DView *w = (W3DView *)TheTacticalView;
	UARingsLook look;
	look.power = UARange_update();
	const std::vector<UARangeRing>& circles = UARange_circles();
	const std::vector<UABorderLine>& borders = UABorders_lines();
	const UAOrder *orders;
	const Int marks = UAOrders_list(&orders);
	if ((circles.empty() && borders.empty() && !marks && (look.power <= 0.0f || UARange_rings().empty())) || !w || !w->get3DCamera())
		return;
	UAMood mood;
	UAWeather_mood(&mood);
	Matrix4x4 proj;
	w->get3DCamera()->Get_D3D_Projection_Matrix(&proj);
	Matrix3D eye;
	w->get3DCamera()->Get_View_Matrix(&eye);
	// W3D keeps its matrices as columns, Direct3D as rows
	for (Int i = 0; i < 4; ++i)
		for (Int j = 0; j < 4; ++j)
		{
			look.projection[i * 4 + j] = proj[j][i];
			look.view[i * 4 + j] = j < 3 ? eye[j][i] : (i == 3 ? 1.0f : 0.0f);
		}
	const Coord3D from = TheTacticalView->get3DCameraPosition();
	look.eye[0] = from.x; look.eye[1] = from.y; look.eye[2] = from.z;
	look.bright = 1.0f - 0.35f * mood.night;
	look.height = TheDisplay->getHeight();
	UARings_draw(look, UARange_rings());		// draws nothing without power
	look.power = 1.0f;
	UARings_draw(look, circles);
	UARings_draw(look, borders);
	if (marks)
	{
		static std::vector<UARingsVertex> s_marks;
		UAOrderMarks::build(look, orders, marks, timeGetTime(), s_marks);
		UARings_triangles(look, s_marks);
	}
	DX8Wrapper::Invalidate_Cached_Render_States();
	ShaderClass::Invalidate();
}

/// UA build: where the sun stands for the shaders. The map has it almost overhead, which leaves hardly any shadows:
/// it keeps its side of the sky and comes down to the height of an afternoon. FALSE: the map has no sun.
static Bool uaSun( Vector3 *sun )
{
	// an afternoon; in the evening it sinks further and the shadows grow long. All of it moves without steps: a step would be seen as a jerk of every shadow
	UAMood mood;
	UAWeather_mood(&mood);
	const Real evening = max(0.7f * mood.gold, mood.dusk);
	const Real low = evening, highest = 0.56f - 0.23f * low;
	Coord3D now;
	if (UAWeather_sun(&now))
		sun->Set(now.x, now.y, now.z);
	else
	{
		const Coord3D &light = TheGlobalData->m_terrainLightPos[0];
		sun->Set(-light.x, -light.y, -light.z);
	}
	if (sun->Length() < 0.01f)
		return FALSE;
	sun->Normalize();
	const Real flat = sqrtf(sun->X * sun->X + sun->Y * sun->Y);
	if (sun->Z > highest && flat > 0.02f)
	{
		const Real wider = sqrtf(1.0f - highest * highest) / flat;
		sun->Set(sun->X * wider, sun->Y * wider, highest);
	}
	// the sun of the map stands behind the camera, where things hide their own shadows: to the side, and in the evening still more
	const Real turn = 0.52f + 0.22f * low, c = cosf(turn), s = sinf(turn);
	sun->Set(sun->X * c - sun->Y * s, sun->X * s + sun->Y * c, sun->Z);
	return TRUE;
}

/// UA build: what burns where this player can see it. Found again some times in a second.
struct UABurning { UAFire fire; Int seed; };
static std::vector<UABurning> s_burning;
// what burnt goes on smoking after its flames are out
struct UASmoulder { Real x, y, size; UnsignedInt last; };
static std::vector<UASmoulder> s_smoulder;

static Bool uaSeen( const Coord3D &at )
{
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	return me && ThePartitionManager && ThePartitionManager->getShroudStatusForPlayer(me->getPlayerIndex(), &at) == CELLSHROUD_CLEAR;
}

static void uaFindFires()
{
	static std::unordered_map<const ParticleSystemTemplate *, Real> s_size;		// 0: not a fire, below 0: a launcher that has just fired
	s_burning.clear();
	if (!TheParticleSystemManager)
		return;
	ParticleSystemManager::ParticleSystemList &all = TheParticleSystemManager->getAllParticleSystems();
	for (ParticleSystem *system : all)
	{
		if (!system || system->isDestroyed() || !system->getTemplate())
			continue;
		const ParticleSystemTemplate *kind = system->getTemplate();
		auto known = s_size.find(kind);
		if (known == s_size.end())
		{
			AsciiString name = kind->getName();
			name.toLower();
			const char *n = name.str();
			const Bool burns = (strstr(n, "fire") || strstr(n, "flame") || strstr(n, "burning") || strstr(n, "inferno")) && !strstr(n, "smoke") && !strstr(n, "firing")
				&& !strstr(n, "muzzle") && !strstr(n, "exhaust") && !strstr(n, "firefly") && !strstr(n, "jet") && !strstr(n, "missile") && !strstr(n, "rocket") && !strstr(n, "trail");
			known = s_size.emplace(kind, strncmp(n, "ua_launchersmoke", 16) == 0 ? -1.0f : !burns ? 0.0f : strstr(n, "small") ? 0.6f : strstr(n, "large") || strstr(n, "big") ? 1.4f : 1.0f).first;
		}
		if (known->second == 0.0f || s_burning.size() >= 48)
			continue;
		Coord3D at;
		system->getPosition(&at);
		const Object *on = system->getAttachedObject() != INVALID_ID ? TheGameLogic->findObjectByID(system->getAttachedObject()) : nullptr;
		const Drawable *with = system->getAttachedDrawable() != INVALID_DRAWABLE_ID ? TheGameClient->findDrawableByID(system->getAttachedDrawable()) : nullptr;
		const Coord3D *from = on ? on->getPosition() : with ? with->getPosition() : nullptr;
		if (from)
		{
			at.x += from->x; at.y += from->y; at.z += from->z;
		}
		if (!uaSeen(at))
			continue;
		if (known->second < 0.0f)
		{
			UASmoke_add(UASMOKE_GREY, at.x, at.y, 0.11f, 42.0f);
			continue;
		}
		// many small flames are one fire
		Bool part = FALSE;
		for (UABurning &b : s_burning)
			if (fabsf(b.fire.x - at.x) < 28.0f && fabsf(b.fire.y - at.y) < 28.0f)
			{
				b.fire.size = min(1.8f, b.fire.size + 0.10f);
				part = TRUE;
				break;
			}
		if (!part)
			s_burning.push_back({ { at.x, at.y, at.z, known->second }, (Int)(at.x * 7.0f + at.y * 13.0f) });
	}
}

/// UA build: flames that lie on what burns (drawn by W3DPostProcess::drawFlames). They take the place of the old balls of fire, whose particles are then not shown.
struct UAFlamePlace
{
	ObjectID on;							///< what burns; the place is in its own space. INVALID_ID: in the world
	Vector3 at;
	Real wide, high, power;		///< power: how strong it should be
	Real now;									///< how strong it is: they grow and die down
	Real jet, jets;						///< how far they shoot up when the ammunition burns: wanted, and at the moment
	Int thing;
};
static std::map<UnsignedInt, UAFlamePlace> s_flames;		// places of one thing stand together
struct UABlaze { UnsignedInt since; Bool known, smokes, jetted; Int count; UAFlamePlace places[7]; };
static std::unordered_map<UnsignedInt, UABlaze> s_blazes;	// by ObjectID: the burning vehicles, and where the flames stand on them

// the tall smoke over them. It goes on where the wreck was, also when the wreck is gone or out of sight
struct UAPlume { Vector3 at; Real size, lasts, shown, light; UnsignedInt born; Real wanted; Bool seen; };
static std::map<UnsignedInt, UAPlume> s_plumes;			// by ObjectID
static Real s_plumeClock = 0.0f;		// seconds of the match, without the steps of the logic

static Bool uaPlumesOn()
{
	return TheW3DPostProcess && TheW3DPostProcess->canDrawPlumes() && UAWeather_active() && UALook_on(UALOOK_SMOKE);
}

/// A new column over what was just destroyed; nothing if there is one from the same explosion.
static void uaNewPlume( const Object *o, Real size, Real lasts, UnsignedInt born )
{
	const Coord3D *at = o->getPosition();
	if (s_plumes.size() >= 128)
		return;
	for (const auto &p : s_plumes)
		if (sqr(p.second.at.X - at->x) + sqr(p.second.at.Y - at->y) < sqr(16.0f) && born - p.second.born < 5 * LOGICFRAMES_PER_SECOND)
			return;
	UAPlume &p = s_plumes[(UnsignedInt)o->getID()];
	p.at.Set(at->x, at->y, at->z);
	p.size = size;
	p.lasts = lasts;
	p.shown = 0.0f;
	p.light = 1.0f;
	p.born = born;
	p.wanted = 1.0f;
	p.seen = TRUE;
}

/// The same over a place where nothing of the match is left.
void uaPlumeAt( const Coord3D& at, Real size, Real lasts )
{
	UAPlume &p = s_plumes[0xfffffff0u];
	p.at.Set(at.x, at.y, at.z);
	p.size = size;
	p.lasts = lasts;
	p.shown = 0.0f;
	p.light = 1.0f;
	p.born = TheGameLogic->getFrame();
	p.wanted = 1.0f;
	p.seen = TRUE;
}

/// Which of them are shown: a battle has only so many, the nearest and the newest.
static void uaChoosePlumes( UnsignedInt frame )
{
	const Coord3D eye = TheTacticalView->get3DCameraPosition();
	static std::vector<std::pair<Real, UAPlume *>> s_order;
	s_order.clear();
	for (auto it = s_plumes.begin(); it != s_plumes.end(); )
	{
		UAPlume &p = it->second;
		const Real age = (Real)(frame - p.born) / LOGICFRAMES_PER_SECOND;
		if (age > p.lasts + 10.0f)
		{
			it = s_plumes.erase(it);
			continue;
		}
		if (const Object *o = TheGameLogic->findObjectByID((ObjectID)it->first))
			if (o->isKindOf(KINDOF_HULK) && age < 4.0f)
				p.at.Set(o->getPosition()->x, o->getPosition()->y, o->getPosition()->z);		// thrown up by the explosion, or falling from the sky
		Coord3D at;
		at.set(p.at.X, p.at.Y, p.at.Z);
		p.seen = uaSeen(at);
		p.wanted = 0.0f;
		s_order.push_back({ sqrtf(sqr(at.x - eye.x) + sqr(at.y - eye.y)) + 9.0f * age, &p });
		++it;
	}
	std::sort(s_order.begin(), s_order.end(), [](const std::pair<Real, UAPlume *> &a, const std::pair<Real, UAPlume *> &b) { return a.first < b.first; });
	for (size_t i = 0; i < s_order.size() && i < 20; ++i)
		s_order[i].second->wanted = i < 7 ? 1.0f : 0.62f;		// thinner when there are many: the troops under them must stay in sight
}

static Bool uaFlamesOn()
{
	return TheW3DPostProcess && TheW3DPostProcess->canDrawFlames() && UAWeather_active() && UALook_on(UALOOK_FIRE);
}

/// 0: not one of the old fires that the new flames replace, 1: of a vehicle, 2..4: of a building, small, medium, large
static Int uaOldFire( const ParticleSystemTemplate *kind )
{
	static std::unordered_map<const ParticleSystemTemplate *, Int> s_known;
	const auto found = s_known.find(kind);
	if (found != s_known.end())
		return found->second;
	static const struct { const char *name; Int what; } OLD[] = {
		{ "TankFire", 1 }, { "BuggyFire", 1 }, { "DragonTransitionFire", 1 }, { "FireTankSmall", 1 },
		{ "FireFactionSmall", 2 }, { "FireFactionMedium", 3 }, { "FireFactionLarge", 4 },
		{ "SmolderingFire", 2 }, { "SmolderingFireTower", 2 }, { "SmolderingFlameCore", 2 }, { "SmolderingFlameCoreLarge", 3 }, { "SmolderingFlameCoreHuge", 4 },
		{ "FireBuildingSmall", 2 }, { "AutoFireSmall01", 2 }, { "AutoFireMedium01", 3 }, { "AutoFireLarge01", 4 },
		{ "FireLarge01", 4 }, { "FireSmall", 2 }, { "FireSmallContinuous", 2 }, { "GLAPowerPlantFlame", 2 } };
	Int what = 0;
	for (const auto &o : OLD)
		if (kind->getName().compareNoCase(o.name) == 0)
			what = o.what;
	s_known.emplace(kind, what);
	return what;
}

Bool UAFlames_replace( const ParticleSystemTemplate *kind )
{
	return kind && uaOldFire(kind) != 0 && uaFlamesOn();
}

/// Where flames stand on a vehicle, by its size and its shape: over the engine, at the stern, round the turret, out of the hatch and down the side.
static void uaPlaceFlames( Object *o, UABlaze *blaze )
{
	blaze->count = 0;
	Drawable *d = o->getDrawable();
	if (!d)
		return;
	std::vector<RenderObjClass *> parts;
	if (DrawModule **dm = d->getDrawModules())
		for (; *dm; ++dm)
			if (ObjectDrawInterface *di = (*dm)->getObjectDrawInterface())
				if (RenderObjClass *r = static_cast<W3DModelDraw *>(di)->getRenderObject())
					parts.push_back(r);
	if (parts.empty())
		return;
	blaze->known = TRUE;
	const GeometryInfo &shape = o->getGeometryInfo();
	const Real length = max(4.0f, shape.getMajorRadius()), width = min(length, max(3.0f, shape.getMinorRadius()));
	const Real size = 1.25f * min(1.6f, max(0.45f, powf(length / 14.0f, 0.8f)));
	// along and across (parts of half the length and width), half width and height of the flames on a tank, power
	static const Real PLACES[7][5] = {
		{ -0.62f,  0.36f, 3.3f, 14.0f, 1.00f }, { -0.55f, -0.36f, 2.7f, 15.0f, 1.00f }, { -0.92f,  0.05f, 1.9f, 9.0f, 0.85f },
		{ -0.06f,  0.34f, 1.6f, 9.0f, 0.85f }, { 0.14f, -0.18f, 1.2f, 9.0f, 0.90f }, { -0.25f, -0.92f, 2.0f, 6.5f, 0.75f }, { 0.36f, 0.70f, 1.5f, 5.0f, 0.60f } };
	const Matrix3D &m = *d->getTransformMatrix();
	const Real top = shape.getMaxHeightAbovePosition() + 30.0f;
	for (const auto &p : PLACES)
	{
		const Vector3 above(p[0] * length, p[1] * width, top), below(above.X, above.Y, -2.0f);
		Vector3 a, b;
		Matrix3D::Transform_Vector(m, above, &a);
		Matrix3D::Transform_Vector(m, below, &b);
		Real nearest = 1.0f;
		for (RenderObjClass *r : parts)
		{
			CastResultStruct result;
			RayCollisionTestClass ray(LineSegClass(a, b), &result);
			ray.CollisionType = COLL_TYPE_ALL;
			ray.CheckTranslucent = true;
			if (r->Cast_Ray(ray))
				nearest = min(nearest, result.Fraction);
		}
		UAFlamePlace &f = blaze->places[blaze->count];
		f.on = o->getID();
		f.at = above + (below - above) * nearest;
		if (nearest >= 1.0f || f.at.Z < 0.5f)
		{
			// nothing there: past the edge of a narrow hull. The first two burn in any case
			if (blaze->count > 1 || &p - PLACES > 1)
				continue;
			f.at.Z = 0.5f * shape.getMaxHeightAbovePosition();
		}
		f.at.Z -= 0.6f;
		f.wide = p[2] * size;
		f.high = p[3] * size;
		f.power = p[4];
		++blaze->count;
	}
}

static void uaFindFlames( UnsignedInt frame )
{
	static UnsignedInt s_last = 0;
	UAWeather_fireSounds();
	if (frame < s_last)
	{
		s_blazes.clear();
		s_flames.clear();
		s_plumes.clear();
	}
	s_last = frame;
	for (auto &f : s_flames)
		f.second.power = 0.0f;
	if (!(uaFlamesOn() || uaPlumesOn()) || !TheGameLogic || !TheParticleSystemManager)
		return;
	const auto burn = [](UnsignedInt key, const UAFlamePlace &p, Real power, Int thing) {
		const auto old = s_flames.find(key);
		const Real now = old == s_flames.end() ? 0.0f : old->second.now, jets = old == s_flames.end() ? 0.0f : old->second.jets;
		if (old == s_flames.end() && s_flames.size() >= 256)
			return;
		UAFlamePlace &f = s_flames[key];
		f = p;
		f.power = p.power * power;
		f.now = now;
		f.jet = 0.0f;
		f.jets = jets;
		f.thing = thing;
	};

	// vehicles that have just been destroyed, and what is left of them
	std::vector<UnsignedInt> gone;
	for (auto &b : s_blazes)
		if (!TheGameLogic->findObjectByID((ObjectID)b.first))
			gone.push_back(b.first);
	for (UnsignedInt id : gone)
		s_blazes.erase(id);
	UAMood mood;
	UAWeather_mood(&mood);
	const Bool flames = uaFlamesOn(), smoke = uaPlumesOn();
	Int things = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		const Bool wreck = o->isKindOf(KINDOF_HULK);
		if (smoke && o->isKindOf(KINDOF_STRUCTURE) && !o->isKindOf(KINDOF_BRIDGE) && o->isEffectivelyDead() && o->getGeometryInfo().getMajorRadius() >= 22.0f
			&& !s_plumes.count((UnsignedInt)o->getID()) && uaSeen(*o->getPosition()))
			uaNewPlume(o, 1.7f, 48.0f * (1.0f - 0.3f * mood.rain), frame);
		if (!wreck && !(o->isKindOf(KINDOF_VEHICLE) && !o->isKindOf(KINDOF_AIRCRAFT) && o->isEffectivelyDead()))
			continue;
		const UnsignedInt id = (UnsignedInt)o->getID();
		auto found = s_blazes.find(id);
		if (found == s_blazes.end())
		{
			found = s_blazes.emplace(id, UABlaze()).first;
			found->second.since = frame < 60 ? frame - 30000 : frame;		// what lies on the map from the beginning is cold
			found->second.known = FALSE;
			found->second.smokes = FALSE;
			found->second.jetted = FALSE;
			found->second.count = 0;
		}
		UABlaze &b = found->second;
		// they burn ten seconds and die down in five, in rain sooner; the smoke goes on, then only the burnt wreck is left
		const Real age = (Real)(frame - b.since) / LOGICFRAMES_PER_SECOND, length = o->getGeometryInfo().getMajorRadius();
		const Real left = min(1.0f, (15.0f - 6.0f * mood.rain - age) / 5.0f);
		if (!uaSeen(*o->getPosition()))
			continue;
		const Real size = min(1.6f, max(0.5f, powf(length / 14.0f, 0.8f)));
		if (smoke && wreck && !b.smokes && length >= 7.0f && age < 20.0f)
		{
			// what crashed from the sky is larger and smokes longer
			b.smokes = TRUE;
			uaNewPlume(o, size, 32.0f * max(0.8f, size) * (1.0f - 0.3f * mood.rain), b.since);
		}
		if (length >= 7.0f && age < 30.0f - 6.0f * mood.rain)
			UAWeather_fire(id, id, *o->getPosition(), age < 12.0f - 5.0f * mood.rain);
		if (left <= 0.0f)
			continue;
		// one tank in three: the ammunition burns, a jet of fire out of the hatch for a second and a half
		const UnsignedInt luck = id * 2654435761u;
		const Real when = 2.5f + 5.0f * ((luck >> 8) & 255) / 255.0f;
		const Bool jet = wreck && length >= 11.0f && (luck >> 28) < 5 && age > when && age < when + 1.6f;
		if (jet && !b.jetted)
		{
			b.jetted = TRUE;
			UAWeather_fireJet(id);
		}
		// the light on the ground, sparks and the burnt patch last as long as the flames
		{
			const Coord3D *at = o->getPosition();
			Bool lit = FALSE;
			for (UABurning &f : s_burning)
				if (fabsf(f.fire.x - at->x) < 28.0f && fabsf(f.fire.y - at->y) < 28.0f)
				{
					f.fire.size = max(f.fire.size, jet ? 1.9f : 0.0f);
					lit = TRUE;
					break;
				}
			if (!lit && s_burning.size() < 48)
				s_burning.push_back({ { at->x, at->y, at->z, jet ? 1.9f : size * left }, (Int)(id * 7) });
			if (!o->isAboveTerrain())
				UASmoke_add(UASMOKE_BURNT, at->x, at->y, 0.06f, 1.7f * length);
		}
		if (!flames)
			continue;
		if (!b.known)
			uaPlaceFlames(o, &b);
		// in a big battle each of them gets fewer, the largest ones
		const Int count = min(b.count, things < 16 ? 7 : things < 30 ? 4 : 2);
		for (Int i = 0; i < count; ++i)
		{
			burn(id * 8 + i, b.places[i], left, (Int)id);
			const auto f = s_flames.find(id * 8 + i);
			if (jet && i == (count > 4 ? 4 : 0) && f != s_flames.end())
				f->second.jet = 1.0f;
		}
		if (count > 0)
			++things;
	}

	if (smoke)
		uaChoosePlumes(frame);
	if (!flames)
		return;

	// buildings of the armies burn where their old fires stood
	for (ParticleSystem *system : TheParticleSystemManager->getAllParticleSystems())
	{
		if (!system || system->isDestroyed() || !system->getTemplate())
			continue;
		const Int what = uaOldFire(system->getTemplate());
		if (what == 0)
			continue;
		Coord3D at;
		system->getPosition(&at);
		Object *on = system->getAttachedObject() != INVALID_ID ? TheGameLogic->findObjectByID(system->getAttachedObject()) : nullptr;
		if (!on && system->getAttachedDrawable() != INVALID_DRAWABLE_ID)
			if (Drawable *with = TheGameClient->findDrawableByID(system->getAttachedDrawable()))
			{
				on = with->getObject();
				if (!on)
				{
					Vector3 v;
					Matrix3D::Transform_Vector(*with->getTransformMatrix(), Vector3(at.x, at.y, at.z), &v);
					at.x = v.X; at.y = v.Y; at.z = v.Z;
				}
			}
		if (on && s_blazes.count((UnsignedInt)on->getID()))
			continue;
		if (!uaSeen(on ? *on->getPosition() : at))
			continue;
		if (!on && what == 1)
		{
			// left by the explosion of a vehicle that has flames of its own already
			Bool beside = FALSE;
			for (const auto &b : s_blazes)
				if (const Object *o = TheGameLogic->findObjectByID((ObjectID)b.first))
					beside = beside || sqr(o->getPosition()->x - at.x) + sqr(o->getPosition()->y - at.y) < sqr(60.0f);
			if (beside)
				continue;
		}
		if (what >= 2)
			UAWeather_fire(on ? (UnsignedInt)on->getID() : 0x80000000u | (UnsignedInt)system->getSystemID(), on ? (UnsignedInt)on->getID() : 0, on ? *on->getPosition() : at, what == 4);
		static const Real SIZES[5][2] = { { 0.0f, 0.0f }, { 2.2f, 10.0f }, { 1.9f, 9.0f }, { 2.9f, 13.0f }, { 4.0f, 18.0f } };
		UAFlamePlace f;
		f.on = on ? on->getID() : INVALID_ID;
		f.at.Set(at.x, at.y, at.z);
		f.wide = SIZES[what][0];
		f.high = SIZES[what][1];
		f.power = 1.0f;
		burn(0x80000000u | (UnsignedInt)system->getSystemID(), f, 1.0f, on ? (Int)on->getID() : -(Int)(((Int)at.x >> 6) * 512 + ((Int)at.y >> 6)));
	}
}

/// for the picture that is being made: where each of them stands now
static void uaSetFlames()
{
	static W3DPostProcess::Flame flames[256];
	static UnsignedInt s_before = 0;
	const UnsignedInt clock = timeGetTime();
	const Real passed = min(0.2f, (clock - s_before) / 1000.0f);
	s_before = clock;
	Int n = 0;
	if (!uaFlamesOn())
		s_flames.clear();
	for (auto it = s_flames.begin(); it != s_flames.end(); )
	{
		UAFlamePlace &f = it->second;
		f.jets += (f.jet - f.jets) * min(1.0f, passed * 7.0f);
		f.now += (f.power - f.now) * min(1.0f, passed * (f.power > f.now ? 5.0f : 2.0f));
		Object *o = f.on != INVALID_ID ? TheGameLogic->findObjectByID(f.on) : nullptr;
		const Drawable *d = o ? o->getDrawable() : nullptr;
		if ((f.power <= 0.0f && f.now < 0.02f) || (f.on != INVALID_ID && !d))
		{
			it = s_flames.erase(it);
			continue;
		}
		if (n < (Int)ARRAY_SIZE(flames))
		{
			W3DPostProcess::Flame &out = flames[n++];
			Vector3 at = f.at;
			out.move[0] = out.move[1] = out.move[2] = 0.0f;
			if (d)
			{
				Matrix3D::Transform_Vector(*d->getTransformMatrix(), f.at, &at);
				if (const PhysicsBehavior *body = o->getPhysics())
				{
					const Coord3D *v = body->getVelocity();
					out.move[0] = v->x * LOGICFRAMES_PER_SECOND; out.move[1] = v->y * LOGICFRAMES_PER_SECOND; out.move[2] = max(-20.0f, v->z * LOGICFRAMES_PER_SECOND);
				}
			}
			out.at[0] = at.X; out.at[1] = at.Y; out.at[2] = at.Z;
			// they die down as they lose power, not only grow pale
			out.wide = f.wide * (0.6f + 0.4f * f.now); out.high = f.high * (0.35f + 0.65f * f.now) * (1.0f + 2.6f * f.jets); out.power = min(1.0f, f.now + 0.4f * f.jets);
			out.seed = it->first * 2654435761u;
			out.thing = f.thing;
		}
		++it;
	}
	TheW3DPostProcess->setFlames(flames, n);

	// the columns of smoke. Their clock follows the match, evenly between its steps
	static W3DPostProcess::Plume plumes[24];
	const Real wanted = (Real)TheGameLogic->getFrame() / LOGICFRAMES_PER_SECOND, behind = wanted - s_plumeClock;
	if (fabsf(behind) > 0.6f)
		s_plumeClock = wanted;
	else if (!TheGameLogic->isGamePaused())
		s_plumeClock = max(s_plumeClock, s_plumeClock + passed + (behind - passed) * min(1.0f, passed * 3.0f));
	n = 0;
	if (!uaPlumesOn())
		s_plumes.clear();
	for (auto &it : s_plumes)
	{
		UAPlume &p = it.second;
		p.shown += (p.wanted - p.shown) * min(1.0f, passed * 1.5f);
		p.light += ((p.seen ? 1.0f : 0.5f) - p.light) * min(1.0f, passed * 1.5f);
		if (p.shown < 0.02f || n >= (Int)ARRAY_SIZE(plumes))
			continue;
		W3DPostProcess::Plume &out = plumes[n++];
		out.at[0] = p.at.X; out.at[1] = p.at.Y; out.at[2] = p.at.Z;
		out.size = p.size; out.age = max(0.0f, s_plumeClock - (Real)p.born / LOGICFRAMES_PER_SECOND); out.lasts = p.lasts;
		out.shown = p.shown; out.light = p.light; out.seed = it.first * 977u;
	}
	TheW3DPostProcess->setPlumes(plumes, n);
}

/// UA build: fires smoke, vehicles raise dust, troops push fog aside. Only what this player can see, or a hole in the fog would betray somebody.
static void uaStirAir( UnsignedInt frame )
{
	static UnsignedInt s_done = 0;
	if (frame - s_done < 8 && frame >= s_done)
		return;
	const Bool jumped = frame < s_done || frame - s_done > 60;
	s_done = frame;
	uaFindFires();
	uaFindFlames(frame);
	if (!UALook_on(UALOOK_AIR) || jumped)
		return;
	UAMood mood;
	UAWeather_mood(&mood);
	for (const UABurning &b : s_burning)
	{
		UASmoke_add(UASMOKE_BURNT, b.fire.x, b.fire.y, 0.05f, 24.0f);
		Bool known = FALSE;
		for (UASmoulder &s : s_smoulder)
			if (fabsf(s.x - b.fire.x) < 30.0f && fabsf(s.y - b.fire.y) < 30.0f)
			{
				s.last = frame;
				s.size = max(s.size, b.fire.size);
				known = TRUE;
				break;
			}
		if (!known && s_smoulder.size() < 64)
			s_smoulder.push_back({ b.fire.x, b.fire.y, b.fire.size, frame });
	}
	for (size_t i = 0; i < s_smoulder.size(); )
	{
		const UASmoulder &s = s_smoulder[i];
		const Real left = frame < s.last ? 0.0f : 1.0f - (Real)(frame - s.last) / (9.0f * LOGICFRAMES_PER_SECOND);
		if (left <= 0.0f)
		{
			s_smoulder[i] = s_smoulder.back();
			s_smoulder.pop_back();
			continue;
		}
		// wrecks near an earlier one add to its bank and get none of their own
		Bool bank = TRUE;
		for (size_t j = 0; j < i && bank; ++j)
			bank = fabs(s_smoulder[j].x - s.x) + fabs(s_smoulder[j].y - s.y) > 420.0f;
		UASmoke_column(s.x, s.y, s.size, uaPlumesOn() ? 0.5f * left : left, frame / (Real)LOGICFRAMES_PER_SECOND, bank);
		++i;
	}
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		const Bool vehicle = o->isKindOf(KINDOF_VEHICLE);
		if (!(vehicle || o->isKindOf(KINDOF_INFANTRY)) || o->isKindOf(KINDOF_AIRCRAFT) || o->isEffectivelyDead() || o->isAboveTerrain())
			continue;
		const Coord3D *at = o->getPosition();
		if (o->getControllingPlayer() != me && (!uaSeen(*at) || (o->testStatus(OBJECT_STATUS_STEALTHED) && !o->testStatus(OBJECT_STATUS_DETECTED))))
			continue;
		UASmoke_add(UASMOKE_CLEAR, at->x, at->y, vehicle ? 0.5f : 0.35f, vehicle ? 58.0f : 42.0f);
		const PhysicsBehavior *body = o->getPhysics();
		if (vehicle && body && mood.rain < 0.1f && body->getVelocityMagnitude() > 0.35f)
			UASmoke_add(UASMOKE_DUST, at->x, at->y, min(0.10f, 0.05f * body->getVelocityMagnitude()), 24.0f);
	}
}

/// UA build: sparks and ash, a part of the world like the rain
static void uaDrawEmbers()
{
	W3DView *view = (W3DView *)TheTacticalView;
	if (s_burning.empty() || !UAWeather_active() || !UALook_on(UALOOK_AIR) || !view || !view->get3DCamera())
		return;
	UAMood mood;
	UAWeather_mood(&mood);
	UAEmbersLook look;
	Matrix4x4 proj;
	view->get3DCamera()->Get_D3D_Projection_Matrix(&proj);
	Matrix3D eye;
	view->get3DCamera()->Get_View_Matrix(&eye);
	// W3D keeps its matrices as columns, Direct3D as rows
	for (Int i = 0; i < 4; ++i)
		for (Int j = 0; j < 4; ++j)
		{
			look.projection[i * 4 + j] = proj[j][i];
			look.view[i * 4 + j] = j < 3 ? eye[j][i] : (i == 3 ? 1.0f : 0.0f);
		}
	const Coord3D from = TheTacticalView->get3DCameraPosition();
	look.eye[0] = from.x; look.eye[1] = from.y; look.eye[2] = from.z;
	look.seconds = (timeGetTime() % 3600000u) / 1000.0f;
	look.bright = 1.0f - 0.55f * mood.night;
	look.rain = mood.rain;
	static std::vector<UAFire> fires;
	fires.clear();
	for (const UABurning &b : s_burning)
		fires.push_back(b.fire);
	UAEmbers_draw(look, fires.data(), (Int)fires.size());
	DX8Wrapper::Invalidate_Cached_Render_States();
	ShaderClass::Invalidate();
}

bool uaSunDirection( Vector3 *sun )
{
	return uaSun(sun) != FALSE;
}

/// Mud under the vehicles this player sees: ruts, thrown clods and dirt on the hulls. Only the look, see UARuts.h
static void uaGatherMud( CameraClass *camera )
{
	struct Seen { Real x, y, dirt, thrown, mud; UnsignedInt at; Bool begun; };
	static std::map<UnsignedInt, Seen> s_seen;
	static W3DPostProcess::Dirty dirty[64];
	static UnsignedInt s_lastFrame = 0, s_last = 0;
	static Real s_wet = 0.0f;
	static UnsignedInt s_seed = 1;
	static Bool s_warm = FALSE;

	TheW3DPostProcess->setDirty(dirty, 0);
	const UnsignedInt frame = TheGameLogic ? TheGameLogic->getFrame() : 0, now = timeGetTime() % 3600000u;
	if (frame < s_lastFrame)
	{
		UARuts_clear();		// a new match
		s_warm = FALSE;
		s_seen.clear();
		s_wet = 0.0f;
	}
	const Bool runs = TheGameLogic && !TheGameLogic->isGamePaused();
	s_lastFrame = frame;
	const Real passed = now > s_last && now - s_last < 1000 ? (now - s_last) / 1000.0f : 0.0f;
	s_last = now;
	if (!UAWeather_active() || !UALook_on(UALOOK_WET) || !TheGameClient || !TheTerrainLogic)
		return;

	Real night = 0.0f, rain = 0.0f;
	UAWeather_look(&night, &rain);
	s_wet = rain > s_wet ? min(rain, s_wet + passed / 8.0f) : max(rain, s_wet - passed / 90.0f);
	const Bool churns = s_wet > 0.25f;
	if (!s_warm && (frame > 0 || UAWarm_sceneBelow()))
	{
		// The first pictures of the match: programs and pictures are made now, a rain later on does not halt the game.
		// While loading only below the load screen: the map of the soft ground belongs to the logic and needs the finished terrain.
		s_warm = TRUE;
		UARuts_warm();
		UAMud_soft(0.0f, 0.0f);
		const Matrix3D &m = camera->Get_Transform();
		const Real way = m[2][3] / max(0.15f, m[2][2]);
		const W3DPostProcess::Dirty below = { { m[0][3] - m[0][2] * way, m[1][3] - m[1][2] * way, 0.0f }, { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, { 5.0f, 5.0f, 5.0f }, 0.0f, 0 };	// amount 0: nobody sees it
		dirty[0] = below;
		TheW3DPostProcess->setDirty(dirty, 1);
	}
	if (!churns && s_seen.empty())
	{
		UARuts_update(now / 1000.0f, s_wet);
		return;
	}

	const Matrix3D &m = camera->Get_Transform();
	const Real way = (m[2][3] - 30.0f) / max(0.15f, m[2][2]);
	const Real middleX = m[0][3] - m[0][2] * way, middleY = m[1][3] - m[1][2] * way;
	Int count = 0;
	for (Drawable *d = TheGameClient->firstDrawable(); d; d = d->getNextDrawable())
	{
		if (!d->isKindOf(KINDOF_VEHICLE) || d->isKindOf(KINDOF_AIRCRAFT) || d->isDrawableEffectivelyHidden() || d->getFullyObscuredByShroud())
			continue;
		const Object *obj = d->getObject();
		if (!obj || obj->isEffectivelyDead() || obj->testStatus(OBJECT_STATUS_STEALTHED) || obj->isAboveTerrain() || obj->getLayer() != LAYER_GROUND)
			continue;
		const AIUpdateInterface *ai = obj->getAI();
		const Locomotor *loco = ai ? ai->getCurLocomotor() : nullptr;
		if (!loco)
			continue;
		const Int kind = loco->getAppearance();
		const Bool tracks = kind == LOCO_TREADS;
		if (!tracks && kind != LOCO_WHEELS_FOUR && kind != LOCO_MOTORCYCLE)
			continue;

		const Coord3D *at = d->getPosition();
		const UnsignedInt who = (UnsignedInt)obj->getID();
		std::map<UnsignedInt, Seen>::iterator found = s_seen.find(who);
		if (found == s_seen.end())
		{
			if (!churns)
				continue;
			const Seen first = { at->x, at->y, 0.0f, 0.0f, 0.0f, now, FALSE };
			found = s_seen.insert(std::make_pair(who, first)).first;
		}
		Seen &s = found->second;
		const Bool lost = now < s.at || now - s.at > 1000;	// it was out of sight
		s.at = now;

		const GeometryInfo &shape = d->getDrawableGeometryInfo();
		const Real major = shape.getMajorRadius(), minor = shape.getGeomType() == GEOMETRY_BOX ? min(shape.getMinorRadius(), major) : major * 0.6f;
		const Matrix3D &pose = *d->getTransformMatrix();
		Real dirX = pose[0][0], dirY = pose[1][0];
		const Real length = sqrtf(dirX * dirX + dirY * dirY);
		if (length < 0.1f)
			continue;
		dirX /= length;
		dirY /= length;
		const Real gap = minor * (tracks ? 1.42f : 1.55f), wide = minor * (tracks ? 0.48f : 0.36f), deep = tracks ? 0.8f : 0.55f;
		const Bool nearby = fabsf(at->x - middleX) < 1200.0f && fabsf(at->y - middleY) < 1200.0f;

		const Real dx = at->x - s.x, dy = at->y - s.y, moved = sqrtf(dx * dx + dy * dy);
		const Bool spins = churns && UAMud_spins(obj) && obj->getPhysics() && obj->getPhysics()->isMotive();
		const Bool soft = churns && UAMud_soft(at->x, at->y) && !TheTerrainLogic->isUnderwater(at->x, at->y);
		if (moved > 4.0f || lost)
		{
			// the ruts begin gently, and on firm ground the mud falls off wheels and tracks bit by bit
			if (lost)
				s.mud = 0.0f;
			s.mud = soft ? min(1.0f, s.mud + moved / 22.0f) : max(0.0f, s.mud - moved / 60.0f);
			if ((soft || s.mud > 0.0f || s.begun) && !lost && churns)
			{
				UARutStep step;
				step.who = who;
				step.x = at->x; step.y = at->y;
				step.dirX = dirX; step.dirY = dirY;
				for (Int side = 0; side < 2; ++side)
				{
					const Real out = side ? -gap * 0.5f : gap * 0.5f;
					step.z[side] = TheTerrainLogic->getGroundHeight(at->x - dirY * out, at->y + dirX * out);
				}
				step.gap = gap;
				step.wide = wide;
				step.deep = soft ? min(1.0f, deep * s.mud * (spins ? 1.8f : 1.0f)) : 0.0f;
				step.carried = deep * s.mud;
				step.begins = !s.begun;
				step.tracks = tracks != FALSE;
				step.turf = UAMud_turf(at->x, at->y) != FALSE;
				UARuts_step(step);
				if (soft)
					s.dirt = min(1.0f, s.dirt + min(moved, 20.0f) / 160.0f * (spins ? 2.0f : 1.0f));
			}
			s.begun = !lost && churns && (soft || s.mud > 0.0f);
			s.x = at->x;
			s.y = at->y;
		}

		// clods from behind: a few while it drives, a fan of them while it spins
		const Real speed = obj->getPhysics() ? obj->getPhysics()->getVelocityMagnitude() : 0.0f;
		if (soft && nearby && runs && speed > 0.15f)
		{
			s.thrown += passed * (spins ? 60.0f : 9.0f);
			for (Int most = 6; s.thrown >= 1.0f && most > 0; s.thrown -= 1.0f, --most)
			{
				Real r[6];
				for (Int i = 0; i < 6; ++i)
				{
					s_seed = s_seed * 1103515245u + 12345u;	// the look only, not the dice of the game
					r[i] = (s_seed >> 16 & 1023) / 1023.0f;
				}
				const Real out = (r[0] < 0.5f ? -0.5f : 0.5f) * gap + (r[1] - 0.5f) * wide, power = spins ? 1.25f : 0.8f, back = (12.0f + 26.0f * r[2]) * power;
				const float from[3] = { at->x - dirX * major * 0.8f - dirY * out, at->y - dirY * major * 0.8f + dirX * out, at->z + 1.5f };
				const float flies[3] = { -dirX * back + (r[3] - 0.5f) * 14.0f, -dirY * back + (r[4] - 0.5f) * 14.0f, 12.0f + 26.0f * r[5] * (spins ? 1.2f : 0.7f) };
				UARuts_throw(from, flies, 0.4f + 0.8f * r[1] * r[3], s_seed);
			}
			s.thrown = min(s.thrown, 1.0f);
		}

		if (!churns)
			s.dirt = max(0.0f, s.dirt - passed / 180.0f);
		if (s.dirt > 0.04f && nearby && count < ARRAY_SIZE(dirty))
		{
			W3DPostProcess::Dirty &o = dirty[count++];
			for (Int i = 0; i < 3; ++i)
			{
				o.at[i] = pose[i][3];
				o.along[i] = pose[i][0];
				o.side[i] = pose[i][1];
				o.up[i] = pose[i][2];
			}
			o.size[0] = max(4.0f, major * 1.08f);
			o.size[1] = max(3.0f, minor * 1.08f);
			o.size[2] = max(5.0f, shape.getMaxHeightAbovePosition());
			o.amount = s.dirt;
			o.who = who;
		}
		else if (!churns && s.dirt <= 0.0f)
			s_seen.erase(found);
	}
	if (s_seen.size() > 512 || !churns)
		for (std::map<UnsignedInt, Seen>::iterator i = s_seen.begin(); i != s_seen.end();)
		{
			if (now < i->second.at || now - i->second.at > 180000u)
				i = s_seen.erase(i);
			else
				++i;
		}
	UARuts_update(now / 1000.0f, s_wet);
	TheW3DPostProcess->setDirty(dirty, count);
}

/// The clods in the air
static void uaDrawMud()
{
	W3DView *w = (W3DView *)TheTacticalView;
	if (!UAWeather_active() || !UALook_on(UALOOK_WET) || !w || !w->get3DCamera())
		return;
	Real night = 0.0f, rain = 0.0f;
	UAWeather_look(&night, &rain);
	Matrix4x4 proj;
	w->get3DCamera()->Get_D3D_Projection_Matrix(&proj);
	Matrix3D eye;
	w->get3DCamera()->Get_View_Matrix(&eye);
	float view[16], projection[16];
	// W3D keeps its matrices as columns, Direct3D as rows
	for (Int i = 0; i < 4; ++i)
		for (Int j = 0; j < 4; ++j)
		{
			projection[i * 4 + j] = proj[j][i];
			view[i * 4 + j] = j < 3 ? eye[j][i] : (i == 3 ? 1.0f : 0.0f);
		}
	const float light[3] = { 0.95f - 0.62f * night, 0.95f - 0.58f * night, 0.95f - 0.48f * night };
	UARuts_drawThrown(view, projection, light, (timeGetTime() % 3600000u) / 1000.0f);
	DX8Wrapper::Invalidate_Cached_Render_States();
	ShaderClass::Invalidate();
}

/// UA build: sun, clouds, mist and puddles of the Rubizh map: the shaders have to know where the camera and the sun are
// the texture of the sight may be finer than its cells
template <class SHROUD> static auto uaSightTexel( SHROUD *shroud, Int ) -> decltype(shroud->getTexelWidth()) { return shroud->getTexelWidth(); }
template <class SHROUD> static Real uaSightTexel( SHROUD *shroud, long ) { return shroud->getCellWidth(); }

static void uaFindRiver( const std::vector<const PolygonTrigger *> &pieces, Bool seen );
float uaRiverMiddle( float y, float z );
static void uaSetSky( CameraClass *camera )
{
	if (!UAWeather_active() || !TheTacticalView)
		return;
	static UnsignedInt s_lastFrame = 0;
	const UnsignedInt frame = TheGameLogic ? TheGameLogic->getFrame() : 0;
	if (frame < s_lastFrame)
		UASmoke_clear();	// a new match
	s_lastFrame = frame;
	uaStirAir(frame);
	W3DPostProcess::Sky sky;
	UAWeather_mood(&sky.mood);
	UASky_twilight(UAWeather_twilight());
	UASky_glitterFrom(sky.mood, UAWeather_way(), sky.glitter);
	const Matrix3D &m = camera->Get_Transform();	// its columns: right, up, back, place
	for (Int i = 0; i < 3; ++i)
	{
		sky.right[i] = m[i][0];
		sky.up[i] = m[i][1];
		sky.away[i] = -m[i][2];
		sky.eye[i] = m[i][3];
	}
	Vector3 sun;
	if (!uaSun(&sun))
		sun.Set(0.51f, -0.62f, 0.60f);
	sky.sun[0] = sun.X; sky.sun[1] = sun.Y; sky.sun[2] = sun.Z;
	sky.seconds = (timeGetTime() % 3600000u) / 1000.0f;
	Coord3D at = TheTacticalView->getPosition();
	at.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(at.x, at.y) : 0.0f;
	const Real dx = at.x - sky.eye[0], dy = at.y - sky.eye[1], dz = at.z - sky.eye[2];
	sky.middle = sqrtf(dx * dx + dy * dy + dz * dz);

	// the river lies on the map in many pieces, ponds are higher: the level with the most water is that of the river, the mist reaches up to the highest
	struct Level { Int z; Real area; };
	Level levels[16];
	Int numLevels = 0;
	static std::vector<const PolygonTrigger *> s_river;
	s_river.clear();
	sky.water = sky.mist = -1000.0f;
	for (PolygonTrigger *water = PolygonTrigger::getFirstPolygonTrigger(); water; water = water->getNext())
	{
		if (!water->isWaterArea() || water->getNumPoints() < 3)
			continue;
		Real twice = 0.0f;
		const Int points = water->getNumPoints();
		for (Int i = 0, k = points - 1; i < points; k = i++)
		{
			const ICoord3D *a = water->getPoint(k), *b = water->getPoint(i);
			twice += (Real)a->x * (Real)b->y - (Real)b->x * (Real)a->y;
		}
		const Int z = water->getPoint(0)->z;
		Int n = 0;
		while (n < numLevels && levels[n].z != z)
			++n;
		if (n == numLevels)
		{
			if (numLevels == ARRAY_SIZE(levels))
				continue;
			levels[numLevels].z = z;
			levels[numLevels++].area = 0.0f;
		}
		levels[n].area += fabsf(twice) * 0.5f;
	}
	Int best = -1;
	for (Int n = 0; n < numLevels; ++n)
	{
		if (best < 0 || levels[n].area > levels[best].area)
			best = n;
		sky.mist = max(sky.mist, (Real)levels[n].z);
	}
	if (best >= 0)
	{
		sky.water = (Real)levels[best].z;
		for (PolygonTrigger *water = PolygonTrigger::getFirstPolygonTrigger(); water; water = water->getNext())
			if (water->isWaterArea() && water->getNumPoints() >= 3 && water->getPoint(0)->z == levels[best].z)
				s_river.push_back(water);
	}

	// which part of the screen shows it: its banks in short pieces
	sky.river[0] = 1.0f; sky.river[1] = 0.0f;
	for (const PolygonTrigger *river : s_river)
	{
		for (Int i = 0; i < river->getNumPoints(); ++i)
		{
			const ICoord3D *a = river->getPoint(i), *b = river->getPoint((i + 1) % river->getNumPoints());
			const Int pieces = 1 + (Int)(sqrtf((Real)((b->x - a->x) * (b->x - a->x) + (b->y - a->y) * (b->y - a->y))) / 60.0f);
			for (Int n = 0; n < pieces; ++n)
			{
				const Real f = (Real)n / pieces;
				Vector3 at(a->x + (b->x - a->x) * f, a->y + (b->y - a->y) * f, (Real)a->z), seen;
				if (camera->Project(seen, at) == CameraClass::OUTSIDE_NEAR_CLIP || fabsf(seen.Y) > 1.15f)
					continue;
				const Real u = seen.X * 0.5f + 0.5f;
				sky.river[0] = min(sky.river[0], u - 0.02f);
				sky.river[1] = max(sky.river[1], u + 0.02f);
			}
		}
	}
	sky.river[0] = max(0.0f, sky.river[0]);
	sky.river[1] = min(1.0f, sky.river[1]);
	uaFindRiver(s_river, sky.river[1] > sky.river[0]);
	if (best >= 0)
	{
		// it runs south along its bends; seen over a good length, so that the direction turns slowly as the camera goes along
		const Real north = uaRiverMiddle(at.y + 160.0f, sky.water), south = uaRiverMiddle(at.y - 160.0f, sky.water);
		if (north != UAWATER_POND && south != UAWATER_POND)
		{
			const Real lean = (north - south) / 320.0f, length = sqrtf(1.0f + lean * lean);
			sky.upRiver[0] = lean / length;
			sky.upRiver[1] = 1.0f / length;
		}
	}
	W3DShroud *shroud = TheTerrainRenderObject ? TheTerrainRenderObject->getShroud() : nullptr;
	if (shroud && shroud->getShroudTexture() && shroud->getTextureWidth() > 0 && shroud->getTextureHeight() > 0)
	{
		const Real texel = uaSightTexel(shroud, 0);
		sky.sight = shroud->getShroudTexture()->Peek_D3D_Texture();
		sky.sightScale[0] = 1.0f / (texel * shroud->getTextureWidth());
		sky.sightScale[1] = 1.0f / (texel * shroud->getTextureHeight());
	}
	Real between[3];
	UAWeather_between(between);
	TheW3DPostProcess->setBetween(between);
	TheW3DPostProcess->setSky(sky);
}

/// UA build: one map of the props, houses and all else that stands, as the sun sees them. It covers more than the picture and stays good while the camera moves inside.
struct UASunSheet
{
	Vector3 axis[3];		// right, up, to the sun
	Real lo[2], hi[2];		// the land it covers along the first two
	Real margin;
	Vector3 from;
	W3DPostProcess::SunView view;
	Int prop;				// the next step of drawing it, -1: finished
	UnsignedInt born, frame;
};

static Bool uaSheetHolds( const UASunSheet &sheet, const Vector3 seen[8], Real spare )
{
	for (Int i = 0; i < 8; ++i)
		for (Int a = 0; a < 2; ++a)
		{
			const Real at = Vector3::Dot_Product(seen[i], sheet.axis[a]);
			if (at < sheet.lo[a] + spare || at > sheet.hi[a] - spare)
				return FALSE;
		}
	return TRUE;
}

/// lays a new map around what the camera sees
static void uaPlanSheet( UASunSheet &sheet, const Vector3 seen[8], const Vector3 &look, const Vector3 &sun )
{
	// the axes of the map turn with the camera: then the picture fills it best
	Vector3 right;
	Vector3::Cross_Product(look, sun, &right);
	if (right.Length() < 0.05f)
		right.Set(-sun.Y, sun.X, 0.0f);
	if (right.Length() < 0.05f)
		right.Set(1.0f, 0.0f, 0.0f);
	right.Normalize();
	Vector3 up;
	Vector3::Cross_Product(sun, right, &up);
	up.Normalize();
	sheet.axis[0] = right;
	sheet.axis[1] = up;
	sheet.axis[2] = sun;

	Real lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
	for (Int i = 0; i < 8; ++i)
		for (Int a = 0; a < 3; ++a)
		{
			const Real at = Vector3::Dot_Product(seen[i], sheet.axis[a]);
			lo[a] = min(lo[a], at);
			hi[a] = max(hi[a], at);
		}
	sheet.margin = min(220.0f, max(60.0f, 0.16f * max(hi[0] - lo[0], hi[1] - lo[1])));
	// sizes in steps and a middle on whole points of the map, or the edges would crawl from one map to the next
	Real size[2], middle[2];
	for (Int a = 0; a < 2; ++a)
	{
		size[a] = ceilf((hi[a] - lo[a] + 2.0f * sheet.margin + 24.0f) / 64.0f) * 64.0f;
		const Real point = size[a] / W3DPostProcess::SUN_MAP;
		middle[a] = floorf((lo[a] + hi[a]) * 0.5f / point) * point;
		sheet.lo[a] = middle[a] - size[a] * 0.5f + 12.0f;	// the soft edge reads a little further
		sheet.hi[a] = middle[a] + size[a] * 0.5f - 12.0f;
	}
	const Real above = 700.0f;	// tall things and aircraft between the sun and the picture
	const Real nearest = hi[2] + above + 2.0f * sheet.margin, depth = nearest - lo[2] + 20.0f + 2.0f * sheet.margin;
	sheet.from = right * middle[0] + up * middle[1] + sun * nearest;
	for (Int i = 0; i < 3; ++i)
	{
		sheet.view.right[i] = right[i];
		sheet.view.up[i] = up[i];
		sheet.view.away[i] = -sun[i];
		sheet.view.eye[i] = sheet.from[i];
	}
	sheet.view.width = size[0];
	sheet.view.height = size[1];
	sheet.view.depth = depth;
	sheet.prop = 0;
	sheet.born = timeGetTime();
	sheet.frame = TheGameLogic ? TheGameLogic->getFrame() : 0;
}

/// draws into one of the maps: with prop what stands, from that step on; without it all that can move, and the trees
static Bool uaDrawSheet( RTS3DScene *scene, const UASunSheet &sheet, Int map, Int *prop, Int budget, UnsignedInt *standing = nullptr )
{
	static UASpike::Tally s_still, s_moving;
	UASpike::Tally &tally = prop ? s_still : s_moving;
	UASpike spike(prop ? "shadows of what stands" : "shadows of what moves", 6.0, &tally);
	const Bool clear = !prop || *prop == 0;
	if (!TheW3DPostProcess->beginSunMap(map, clear))
		return FALSE;
	static CameraClass *s_flat = nullptr, *s_seen = nullptr;
	if (!s_flat)
	{
		s_flat = NEW_REF( CameraClass, () );
		s_seen = NEW_REF( CameraClass, () );
	}
	const Vector3 &right = sheet.axis[0], &up = sheet.axis[1], &sun = sheet.axis[2];
	const Real width = sheet.view.width, height = sheet.view.height, depth = sheet.view.depth;
	s_flat->Set_Projection_Type(CameraClass::ORTHO);
	s_flat->Set_Transform(Matrix3D(right, up, sun, sheet.from));
	s_flat->Set_View_Plane(Vector2(-width * 0.5f, -height * 0.5f), Vector2(width * 0.5f, height * 0.5f));
	s_flat->Set_Clip_Planes(0.0f, depth);
	// W3D leaves things out only with a perspective camera: one from very far away sees the same
	const Real far_ = 60000.0f, half = 0.5f / far_;
	s_seen->Set_Transform(Matrix3D(right, up, sun, sheet.from + sun * far_));
	s_seen->Set_View_Plane(Vector2(-width * half, -height * half), Vector2(width * half, height * half));
	s_seen->Set_Clip_Planes(far_, far_ + depth);

	s_flat->Apply();
	D3DVIEWPORT8 whole = { 0, 0, W3DPostProcess::SUN_MAP, W3DPostProcess::SUN_MAP, 0.0f, 1.0f };
	DX8Wrapper::Set_Viewport(&whole);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, TRUE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZWRITEENABLE, TRUE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE, 0);
	tally.things += scene->uaDrawFromSun(*s_seen, prop, budget, standing);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE, 0xF);
	TheW3DPostProcess->endSunMap();
	Renderer::Invalidate_Cached_Render_States();
	ShaderClass::Invalidate();
	return TRUE;
}

/// UA build: the shadow map: everything that throws a shadow into the picture, drawn as the sun sees it.
/// Props and houses stand still: their map is made in small steps while the last one is still in use. What moves has a map of its own.
static void uaDrawSunMap( CameraClass *camera, RTS3DScene *scene )
{
	static UASunSheet s_sheet[2];
	static Int s_use = -1, s_served = 0;	// the map in use; how many pictures the map of what moves has served, 0: draw it again
	static Bool s_making = FALSE;			// the other one is being made
	static Real s_between = 16.0f;		// milliseconds from one picture to the next, on average
	static UnsignedInt s_lastFrame = 0;
	static UnsignedInt s_standing = 0, s_standingThen = 0;	// what stands on the land of the map in use: now, and when it was taken
	static const WorldHeightMap *s_land = nullptr;

	const Int last = s_use;
	s_use = -1;
	TheW3DPostProcess->dropSunMap();
	if (!UAWeather_active() || !UALook_on(UALOOK_SHADOWS) || !scene || !TheTerrainRenderObject || !TheTerrainRenderObject->getMap()
		|| !(TheGlobalData->m_useShadowVolumes || TheGlobalData->m_useShadowDecals) || scene->getCustomPassMode() != SCENE_PASS_DEFAULT)
		return;
	Vector3 sun;
	if (!uaSun(&sun) || sun.Z < 0.2f)
		return;

	// all the land and what stands on it that the picture can show: between the lowest ground and the roofs
	const Matrix3D &m = camera->Get_Transform();
	const Vector3 look(-m[0][2], -m[1][2], -m[2][2]), eye(m[0][3], m[1][3], m[2][3]);
	const Real low = TheTerrainRenderObject->getMinHeight(), high = TheTerrainRenderObject->getMaxHeight() + 40.0f;
	const FrustumClass &frustum = camera->Get_Frustum();
	Vector3 seen[8];
	for (Int i = 0; i < 4; ++i)
	{
		Vector3 ray = frustum.Corners[i + 4] - eye;
		ray.Normalize();
		for (Int k = 0; k < 2; ++k)
		{
			const Real z = k ? high : low;
			Real way = ray.Z < -0.05f ? (z - eye.Z) / ray.Z : 3000.0f;
			way = min(max(way, 0.0f), 3000.0f);
			seen[i * 2 + k] = eye + ray * way;
		}
	}

	const UnsignedInt now = timeGetTime(), frame = TheGameLogic ? TheGameLogic->getFrame() : 0;
	const Bool sameLand = s_land == TheTerrainRenderObject->getMap() && frame >= s_lastFrame;
	s_land = TheTerrainRenderObject->getMap();
	s_lastFrame = frame;

	Int use = last;
	if (use < 0 || !sameLand || Vector3::Dot_Product(s_sheet[use].axis[2], sun) < 0.99f || !uaSheetHolds(s_sheet[use], seen, 0.0f))
	{
		// the camera has jumped: everything at once
		use = use == 0 ? 1 : 0;
		s_making = FALSE;
		s_standingThen = 0;		// not known before the map of what moves is drawn
		uaPlanSheet(s_sheet[use], seen, look, sun);
		if (!uaDrawSheet(scene, s_sheet[use], use, &s_sheet[use].prop, 0x7fffffff))
			return;
		s_served = 0;
	}
	else
	{
		UASunSheet &old = s_sheet[use], &next = s_sheet[1 - use];
		if (!s_making)
		{
			// again when the camera nears the edge or has come much closer, and now and then for the fog of war
			UASunSheet best;
			uaPlanSheet(best, seen, look, sun);
			const Bool changed = s_standingThen != 0 && s_standing != s_standingThen && now - old.born > 700;	// a house fell or came out of the fog
			// the sun goes on all the time: a new map about twice a second, made while the old one is in use, so that no shadow moves by more than a point of the picture
			const Bool turned = now - old.born > (s_between > 14.0f ? 900 : 450) && (old.axis[2] - sun).Length() > 0.0012f;
			if (changed || turned || now - old.born > 3000 || !uaSheetHolds(old, seen, old.margin * 0.45f) || old.view.width * old.view.height > 1.8f * best.view.width * best.view.height)
			{
				next = best;
				s_making = TRUE;
			}
		}
		if (s_making)
		{
			// larger steps when the camera has almost reached the edge: running out of land means drawing all of it in one picture
			if (!uaDrawSheet(scene, next, 1 - use, &next.prop, uaSheetHolds(old, seen, old.margin * 0.2f) ? 40000 : 160000))
				return;
			if (next.prop < 0)
			{
				s_making = FALSE;
				if (uaSheetHolds(next, seen, 0.0f))
				{
					use = 1 - use;
					s_served = 0;
					s_standingThen = 0;		// another piece of land, other things on it
				}
			}
		}
	}

	// Troops glide between the steps of the game (Drawable::uaGlide), so their shadows have to come along in every picture.
	// Only when many of them make the map dear and pictures follow each other fast, it serves two: always two, for an uneven beat is seen as a jerk
	static Real s_cost = 0.0f;			// milliseconds of this map, on average
	static UnsignedInt s_before = 0;
	s_between += (min((Real)(now - s_before), 100.0f) - s_between) * 0.05f;
	s_before = now;
	static Bool s_two = FALSE;
	s_two = s_between < 22.0f && s_cost > (s_two ? 0.9f : 1.3f);
	if (s_served == 0 || s_served >= (s_two ? 2 : 1))
	{
		const auto began = std::chrono::steady_clock::now();
		RTS3DScene::s_uaStillFrame = s_sheet[use].frame;
		if (!uaDrawSheet(scene, s_sheet[use], W3DPostProcess::SUN_MOVING, nullptr, 0, &s_standing))
			return;
		s_cost += (std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - began).count() - s_cost) * 0.1f;
		if (s_standingThen == 0)
			s_standingThen = s_standing;
		s_served = 0;
	}
	++s_served;
	if (TheW3DPostProcess->useSunMap(use, s_sheet[use].view))
		s_use = use;
}

/// UA build: where the river is, as distances to it in squares of the land
static struct UARiver
{
	enum { CELL = 40, EDGE = 400 };
	const PolygonTrigger *water = nullptr;
	const WorldHeightMap *land = nullptr;
	Real level = 0.0f;
	Bool seen = FALSE;			///< on the screen in the last picture
	Bool ready = FALSE;			///< drawn once on this land, also when it is not on the screen: the first time takes long
	Int x = 0, y = 0, w = 0, h = 0;
	std::vector<Real> away;
	std::vector<Real> middle;	///< of the river from side to side, for every CELL along y: it flows along this line
	Real back[2] = {};			///< from a thing to where the water shows it, for one unit of its height
	CameraClass *below = nullptr;	///< the camera below the water
} s_uaRiver;

float uaRiverMiddle( float y, float z )
{
	const UARiver &r = s_uaRiver;
	if (!r.water || r.middle.size() < 2 || fabs(z - r.level) > 1.0f)
		return UAWATER_POND;
	const Real at = min(max((y - r.y) / UARiver::CELL, 0.0f), (Real)(r.middle.size() - 1) - 0.001f);
	const Int i = (Int)at;
	return r.middle[i] + (r.middle[i + 1] - r.middle[i]) * (at - i);
}

static void uaFindRiver( const std::vector<const PolygonTrigger *> &pieces, Bool seen )
{
	UARiver &r = s_uaRiver;
	const WorldHeightMap *land = TheTerrainRenderObject ? TheTerrainRenderObject->getMap() : nullptr;
	const PolygonTrigger *water = pieces.empty() ? nullptr : pieces[0];
	r.seen = seen && water && land;
	if (!water || !land)
	{
		r.water = nullptr;
		r.land = nullptr;
		return;
	}
	if (r.water == water && r.land == land)
		return;
	r.ready = FALSE;
	r.water = water;
	r.land = land;
	r.level = (Real)water->getPoint(0)->z;
	Int lo[2] = { water->getPoint(0)->x, water->getPoint(0)->y }, hi[2] = { lo[0], lo[1] };
	for (const PolygonTrigger *piece : pieces)
		for (Int i = 0; i < piece->getNumPoints(); ++i)
		{
			const ICoord3D *p = piece->getPoint(i);
			lo[0] = min(lo[0], (Int)p->x); hi[0] = max(hi[0], (Int)p->x);
			lo[1] = min(lo[1], (Int)p->y); hi[1] = max(hi[1], (Int)p->y);
		}
	r.x = lo[0] - UARiver::EDGE; r.y = lo[1] - UARiver::EDGE;
	r.w = (hi[0] - lo[0] + 2 * UARiver::EDGE) / UARiver::CELL + 1;
	r.h = (hi[1] - lo[1] + 2 * UARiver::EDGE) / UARiver::CELL + 1;
	r.middle.assign(r.h, 0.0f);
	{
		std::vector<Real> raw(r.h, -1.0f);
		for (Int cy = 0; cy < r.h; ++cy)
		{
			Real left = 1e9f, right = -1e9f;
			const Int py = r.y + cy * UARiver::CELL;
			for (const PolygonTrigger *piece : pieces)
			{
				Int a = 0x7fffffff, b = -0x7fffffff, west = 0x7fffffff, east = -0x7fffffff;
				for (Int i = 0; i < piece->getNumPoints(); ++i)
				{
					const ICoord3D *p = piece->getPoint(i);
					a = min(a, (Int)p->y); b = max(b, (Int)p->y);
					west = min(west, (Int)p->x); east = max(east, (Int)p->x);
				}
				if (py >= a && py <= b)
				{
					left = min(left, (Real)west);
					right = max(right, (Real)east);
				}
			}
			if (left <= right)
				raw[cy] = (left + right) * 0.5f;
		}
		// smooth, or a wide place in the river would bend its ripples
		for (Int cy = 0; cy < r.h; ++cy)
		{
			Real sum = 0.0f;
			Int n = 0;
			for (Int reach = 5; n == 0 && reach < 2 * r.h; reach *= 2)
				for (Int k = max(0, cy - reach); k <= min(r.h - 1, cy + reach); ++k)
					if (raw[k] >= 0.0f)
					{
						sum += raw[k];
						++n;
					}
			r.middle[cy] = n ? sum / n : 0.0f;
		}
	}
	r.away.assign(r.w * r.h, 0.0f);
	for (Int cy = 0; cy < r.h; ++cy)
		for (Int cx = 0; cx < r.w; ++cx)
		{
			const Real px = r.x + (cx + 0.5f) * UARiver::CELL, py = r.y + (cy + 0.5f) * UARiver::CELL;
			Real best = 1e12f;
			Bool wet = FALSE;
			for (const PolygonTrigger *piece : pieces)
			{
				Bool inside = FALSE;
				const Int points = piece->getNumPoints();
				for (Int i = 0, k = points - 1; i < points; k = i++)
				{
					const Real ax = (Real)piece->getPoint(k)->x, ay = (Real)piece->getPoint(k)->y, bx = (Real)piece->getPoint(i)->x, by = (Real)piece->getPoint(i)->y;
					const Real dx = bx - ax, dy = by - ay, length = dx * dx + dy * dy;
					const Real t = length > 0.0f ? min(1.0f, max(0.0f, ((px - ax) * dx + (py - ay) * dy) / length)) : 0.0f;
					best = min(best, sqr(ax + dx * t - px) + sqr(ay + dy * t - py));
					if ((ay > py) != (by > py) && px < ax + dx * (py - ay) / dy)
						inside = !inside;
				}
				wet = wet || inside;
			}
			r.away[cy * r.w + cx] = wet ? 0.0f : sqrtf(best);
		}
}

// ripples draw a reflection out towards the eye; that of an aircraft lies so far from it that it would mostly be off the screen, so it is drawn nearer
static const Real UA_IN_WATER = 1.25f, UA_IN_WATER_FLYING = 0.40f;

bool uaFliesOverWater( const SphereClass &what )
{
	return what.Center.Z - what.Radius * 0.5f - s_uaRiver.level > 45.0f;
}

/// heights above the water times this while the water is drawn
void uaWaterView( bool flying )
{
	const UARiver &r = s_uaRiver;
	if (!r.below)
		return;
	const Real longer = flying ? UA_IN_WATER_FLYING : UA_IN_WATER;
	Matrix3D view;
	r.below->Get_View_Matrix(&view);
	for (Int i = 0; i < 3; ++i)
	{
		view[i][3] += view[i][2] * r.level * (1.0f - longer);
		view[i][2] *= longer;
	}
	Renderer::Set_Transform(RenderTransform_View, view);
}

bool uaShowsInWater( const SphereClass &what )
{
	const UARiver &r = s_uaRiver;
	if (!r.ready)
		return !r.away.empty();
	const Real top = what.Center.Z + what.Radius - r.level;
	if (r.away.empty() || top < 1.0f)
		return false;
	// the water shows a thing nearer to the camera than it stands, the farther the higher it is
	const Real longer = uaFliesOverWater(what) ? UA_IN_WATER_FLYING : UA_IN_WATER, back[2] = { r.back[0] * longer, r.back[1] * longer };
	const Real low = max(0.0f, what.Center.Z - what.Radius - r.level), reach = (top - low) * sqrtf(sqr(back[0]) + sqr(back[1]));
	const Int steps = 1 + (Int)(reach / 60.0f);
	for (Int i = 0; i <= steps; ++i)
	{
		const Real h = low + (top - low) * i / steps;
		const Int cx = (Int)floorf((what.Center.X + back[0] * h - r.x) / UARiver::CELL), cy = (Int)floorf((what.Center.Y + back[1] * h - r.y) / UARiver::CELL);
		if (cx >= 0 && cy >= 0 && cx < r.w && cy < r.h && r.away[cy * r.w + cx] < what.Radius + UARiver::CELL * 0.75f)
			return true;
	}
	return false;
}

/// UA build: the river reflects what stands on its banks and flies over it: the same camera below the water, looking up through its face
static void uaDrawWaterMirror( CameraClass *camera, RTS3DScene *scene )
{
	UARiver &r = s_uaRiver;
	static UnsignedInt s_drawn = 0;
	static Matrix3D s_from(true);
	if ((!r.seen && r.ready) || !r.water || !UAWeather_active() || !UALook_on(UALOOK_WATER) || !UALook_on(UALOOK_AIR) || !scene || scene->getCustomPassMode() != SCENE_PASS_DEFAULT
		|| !TheTerrainRenderObject || TheTerrainRenderObject->getMap() != r.land)
	{
		TheW3DPostProcess->dropWater();
		return;
	}
	// one reflection serves two pictures while the camera moves, and more while it stands: the ripples hide the difference
	static Int s_served = 0;
	const UnsignedInt now = timeGetTime();
	const Bool still = memcmp(&s_from, &camera->Get_Transform(), sizeof(Matrix3D)) == 0;
	if (r.ready && s_served > 0 && s_served < (still ? 6 : 2) && now - s_drawn < 70)
	{
		++s_served;
		return;
	}
	s_served = 1;
	s_drawn = now;
	s_from = camera->Get_Transform();
	static UASpike::Tally s_tally;
	UASpike spike("water mirror", 4.0, &s_tally);
	const Matrix3D &m = camera->Get_Transform();
	const Vector3 look(-m[0][2], -m[1][2], -m[2][2]);
	const Real down = max(0.25f, -look.Z);
	r.back[0] = -look.X / down;
	r.back[1] = -look.Y / down;
	if (!TheW3DPostProcess->beginWater())
		return;
	if (!r.below)
		r.below = NEW_REF( CameraClass, () );
	CameraClass *const below = r.below;
	*below = *camera;
	below->Set_User_Data(scene);
	below->Set_Transform(Matrix3D(Vector3(m[0][0], m[1][0], -m[2][0]), Vector3(m[0][1], m[1][1], -m[2][1]), Vector3(m[0][2], m[1][2], -m[2][2]),
		Vector3(m[0][3], m[1][3], 2.0f * r.level - m[2][3])));
	PlaneClass face(Vector3(0.0f, 0.0f, 1.0f), r.level + 0.3f);
	below->Set_Oblique_Near_Plane(&face);
	ShaderClass::Invert_Backface_Culling(true);
	below->Apply();
	uaWaterView(false);
	// the same part of the target as the world has of the screen
	D3DVIEWPORT8 whole;
	Vector2 lo, hi;
	camera->Get_Viewport(lo, hi);
	const Real width = (Real)(TheDisplay->getWidth() / 3), height = (Real)(TheDisplay->getHeight() / 3);	// as RT_WATER
	whole.X = (DWORD)(lo.X * width); whole.Y = (DWORD)(lo.Y * height);
	whole.Width = (DWORD)((hi.X - lo.X) * width); whole.Height = (DWORD)((hi.Y - lo.Y) * height);
	whole.MinZ = 0.0f; whole.MaxZ = 1.0f;
	DX8Wrapper::Set_Viewport(&whole);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, TRUE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZWRITEENABLE, TRUE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE, 0x7);
	s_tally.things += scene->uaDrawInWater(*below);
	ShaderClass::Invert_Backface_Culling(false);
	TheW3DPostProcess->endWater();
	r.ready = TRUE;
	Renderer::Invalidate_Cached_Render_States();
	ShaderClass::Invalidate();
}

/// UA build: what shines at night is lit up by the shaders
static void uaSetLamps( CameraClass *camera )
{
	Real night = 0.0f, rain = 0.0f;
	UAWeather_look(&night, &rain);
	static UALight lights[160];
	static W3DPostProcess::Lamp lamps[160];
	const Int all = night > 0.0f ? UALights_collect(night, lights, ARRAY_SIZE(lights)) : 0;
	Int n = 0;
	Matrix3D eye;
	camera->Get_View_Matrix(&eye);
	for (Int i = 0; i < all; ++i)
	{
		const UALight& l = lights[i];
		if (l.radius <= 0.0f)
			continue;		// a signal bulb: only a shine
		Vector3 v;
		Matrix3D::Transform_Vector(eye, Vector3(l.pos.x, l.pos.y, l.pos.z), &v);
		W3DPostProcess::Lamp& o = lamps[n++];
		o.x = v.X; o.y = v.Y; o.z = -v.Z;
		o.radius = l.radius; o.r = l.r; o.g = l.g; o.b = l.b;
		const Real height = l.halo > 0.0f ? l.pos.z - TheTerrainLogic->getGroundHeight(l.pos.x, l.pos.y) : 0.0f;
		o.height = height > 14.0f && height < 60.0f ? height : 0.0f;	// lamps on posts
	}
	// fires light the ground and all that stands around them, by day too
	const Real clock = (timeGetTime() % 3600000u) / 1000.0f, power = 0.45f + 0.55f * night;
	for (const UABurning &b : s_burning)
	{
		if (n >= (Int)ARRAY_SIZE(lamps) || !UAWeather_active() || !UALook_on(UALOOK_AIR))
			break;
		Vector3 v;
		Matrix3D::Transform_Vector(eye, Vector3(b.fire.x, b.fire.y, b.fire.z + 14.0f), &v);
		// fires close together share their light, or a volley of rockets would burn the ground out to white
		Real crowd = 0.0f;
		for (const UABurning &other : s_burning)
			if (&other != &b)
				crowd += max(0.0f, 1.0f - sqrtf(sqr(other.fire.x - b.fire.x) + sqr(other.fire.y - b.fire.y)) / 160.0f);
		const Real share = 1.0f / (1.0f + 0.85f * crowd);
		const Real flicker = 0.74f + 0.15f * Sin(clock * 11.0f + b.seed) + 0.11f * Sin(clock * 23.7f + b.seed * 2);
		// strong close to the flames, faint farther out; golden, and not brighter than the flames themselves
		for (Int part = 0; part < 2 && n < (Int)ARRAY_SIZE(lamps); ++part)
		{
			const Real k = min(1.0f, b.fire.size / 0.6f) * share * (part == 0 ? flicker : 0.38f * (0.5f + 0.5f * flicker));
			W3DPostProcess::Lamp& o = lamps[n++];
			o.x = v.X + (part == 0 ? 3.0f * Sin(clock * 7.0f + b.seed) : 0.0f); o.y = v.Y; o.z = -v.Z;
			o.radius = (part == 0 ? 48.0f + 18.0f * b.fire.size : 105.0f + 40.0f * b.fire.size);
			o.r = 0.50f * k; o.g = 0.37f * k; o.b = 0.21f * k;
		}
	}
	TheW3DPostProcess->setLamps(lamps, n, power);
}

// UA build: from one page of the menu to the next the last picture fades out over the new page. Every picture of the menu is kept
// on the graphics card for that, a copy there costs next to nothing. The new page takes clicks from its first picture on.
static TextureClass *s_uaShown[2] = { nullptr, nullptr };		// the last picture that was shown, and the one that fades out
static Bool s_uaShownIs = FALSE;

static void uaFadeRelease()
{
	for (Int i = 0; i < 2; ++i)
		REF_PTR_RELEASE(s_uaShown[i]);
	s_uaShownIs = FALSE;
}

static Bool uaKeepPicture()
{
	SurfaceClass *screen = DX8Wrapper::_Get_DX8_Back_Buffer();
	if (!screen)
		return FALSE;
	SurfaceClass::SurfaceDescription is, was;
	screen->Get_Description(is);
	TextureClass *&kept = s_uaShown[0];
	if (kept)
	{
		kept->Get_Level_Description(was);
		if (was.Width != is.Width || was.Height != is.Height || was.Format != is.Format)
			REF_PTR_RELEASE(kept);
	}
	if (!kept)
		kept = NEW_REF(TextureClass, (is.Width, is.Height, is.Format, MIP_LEVELS_1, TextureClass::POOL_DEFAULT, true));
	Bool good = FALSE;
	LPDIRECT3DDEVICE8 device = DX8Wrapper::_Get_D3D_Device8();
	if (IDirect3DSurface8 *to = kept ? kept->Get_D3D_Surface_Level(0) : nullptr)
	{
		good = device && SUCCEEDED(device->CopyRects(screen->Peek_D3D_Surface(), nullptr, 0, to, nullptr));
		to->Release();
	}
	screen->Release_Ref();
	return good;
}

static void uaFadePages( W3DDisplay *display )
{
	static const Real FADE_MS = 200.0f, STEP_MS = 34.0f;		// a page that loads its pictures takes long for its first ones: the fade waits for it
	static UnsignedInt s_page = 0, s_last = 0, s_heldSince = 0;
	static Real s_left = 0.0f;
	static Int s_held = 0;
	const UnsignedInt page = UAFront_page(), now = timeGetTime();
	if (page == 0)
	{
		if (s_uaShown[0] || s_uaShown[1])
			uaFadeRelease();
		s_page = 0;
		s_left = 0.0f;
		return;
	}
	const Real step = min(STEP_MS, (Real)(now - s_last));
	s_last = now;

	const Bool changing = TheShell->uaIsChanging() || UAFront_isLeaving();
	const Bool hold = changing && s_uaShownIs && s_page != 0 && (s_heldSince == 0 || now - s_heldSince < 700 || s_held < 12);
	s_held = hold ? s_held + 1 : 0;
	if (!changing)
		s_heldSince = 0;
	else if (s_heldSince == 0)
		s_heldSince = max(1u, now);
	if (!hold && page != s_page)
	{
		if (s_page != 0 && s_uaShownIs)
		{
			std::swap(s_uaShown[0], s_uaShown[1]);
			s_uaShownIs = FALSE;
			s_left = FADE_MS + step;
		}
		s_page = page;
	}
	s_left = max(0.0f, s_left - step);
	TextureClass *over = hold ? s_uaShown[0] : s_left > 0.0f ? s_uaShown[1] : nullptr;
	if (over)
	{
		const Real t = s_left / FADE_MS;
		Image *image = newInstance(Image);
		image->setStatus(IMAGE_STATUS_RAW_TEXTURE);
		image->setRawTextureData(over);
		Region2D uv;
		uv.lo.x = uv.lo.y = 0.0f;
		uv.hi.x = uv.hi.y = 1.0f;
		image->setUV(&uv);
// the alpha of a kept picture is what the windows left there, so it must not count: the new page gets darker by the share of the
		// old one, then that share of the old one is added
		const Int share = hold ? 255 : (Int)(255.0f * t * t * (3.0f - 2.0f * t));
		display->drawFillRect(0, 0, display->getWidth(), display->getHeight(), GameMakeColor(0, 0, 0, share));
		display->drawImage(image, 0, 0, display->getWidth(), display->getHeight(), GameMakeColor(share, share, share, 255), Display::DRAW_IMAGE_ADDITIVE);
		deleteInstance(image);
	}
	if (!hold)
		s_uaShownIs = uaKeepPicture();
}

static void uaTestShot( W3DDisplay *display )
{
	// UA build, self-test: a hidden window has a picture only until it is sent to the screen
	static Int s_seriesDrawn = 0;
	static Int s_seriesNumber = 80;
	if (UASelfTest_series > 0 && UASelfTest_shot == 0 && ++s_seriesDrawn % max(1, UASelfTest_every) == 0)
	{
		--UASelfTest_series;
		UASelfTest_shot = -(s_seriesNumber++);
	}
	if (UASelfTest_shot < 0)
	{
		UASelfTest_shot = -UASelfTest_shot;
		display->takeScreenShot(SCREENSHOT_PNG, 90);
		UASelfTest_shot = 0;
	}
}

// W3DDisplay::draw ===========================================================
/** Draw the entire W3D Display */
//=============================================================================
//DECLARE_PERF_TIMER(W3DDisplay_draw)
void W3DDisplay::draw()
{
	uaPaintFrame();
	//USE_PERF_TIMER(W3DDisplay_draw)

	// GeneralsX @feature xxorza 15/04/2026 Process deferred window resize for pillarbox
	DX8Wrapper::Pillarbox_Process_Resize();

	extern HWND ApplicationHWnd;
	if (ApplicationHWnd && ::IsIconic(ApplicationHWnd)) {
		return;
	}

	if (TheGlobalData->m_headless)
		return;

	static UASpike::Clock::time_point s_done = UASpike::Clock::now();
	if (UASpike::on())
	{
		const double between = std::chrono::duration<double, std::milli>(UASpike::Clock::now() - s_done).count();
		if (between > 15.0)
			fprintf(stderr, "[SPIKE] between two pictures %.1f ms\n", between);
	}
	struct Done { ~Done() { s_done = UASpike::Clock::now(); } } done;
	UASettings_speedLogPicture(getWidth(), getHeight());
	static UASpike::Tally s_whole;
	UASpike whole("whole picture", 20.0, &s_whole);

	// TheSuperHackers @feature bobtista 10/07/2026 Show messages for screenshots finished by the screenshot thread.
	W3D_UpdateScreenshotMessages();

	updatePerformanceMetrics();
	if (TheGlobalData->m_enableDynamicLOD && TheGameLogic->getShowDynamicLOD())
	{
		DynamicGameLODLevel lod=TheGameLODManager->findDynamicLODLevel(m_averageFPS);
		TheGameLODManager->setDynamicLODLevel(lod);
	}
	else
	{
		//if dynamic LOD is turned off, force highest LOD
		TheGameLODManager->setDynamicLODLevel(DYNAMIC_GAME_LOD_VERY_HIGH);
	}

	if (TheGlobalData->m_terrainLOD == TERRAIN_LOD_AUTOMATIC && TheTerrainRenderObject)
	{
		calculateTerrainLOD();
	}
#ifdef EXTENDED_STATS
AGAIN:
#endif

#ifdef DUMP_PERF_STATS
	if( TheGlobalData->m_dumpPerformanceStatistics )
	{
		TheStatDump.dumpStats( FALSE, TRUE );
		TheWritableGlobalData->m_dumpPerformanceStatistics = FALSE;
	}
  //The <= GAME_REPLAY essentially means, GAME_SINGLE_PLAYER || GAME_LAN || GAME_SKIRMISH || GAME_REPLAY
  else if ( TheGlobalData->m_dumpStatsAtInterval && TheGameLogic->getGameMode() <= GAME_REPLAY )
  {
    Int interval = TheGlobalData->m_statsInterval;
    if ( TheGameLogic->getFrame() > 0 && (TheGameLogic->getFrame() % interval) == 0 )
    {
  	  TheStatDump.dumpStats( TRUE, TRUE );
    	TheInGameUI->message( L"-stats is running, at interval: %d.", TheGlobalData->m_statsInterval );
    }
  }
#endif

	// compute debug statistics for display later
	if ( m_debugDisplayCallback == StatDebugDisplay
#if defined(RTS_DEBUG)
				|| TheGlobalData->m_benchmarkTimer > 0
#endif
			)
	{
		gatherDebugStats();
	}
#ifdef EXTENDED_STATS
	else
	{
		DX8Wrapper::stats.m_showingStats = false;
	}
#endif

#ifdef SAMPLE_DYNAMIC_LIGHT
	Vector3 loc;
	loc = theDynamicLight->Get_Position();
	loc.X += theLightXOffset;
	if(loc.X>128) theLightXOffset = -theLightXOffset;
	if(loc.X<0) theLightXOffset = -theLightXOffset;
	loc.Y += theLightYOffset;
	if(loc.Y>128) theLightYOffset = -theLightYOffset;
	if(loc.Y<0) theLightYOffset = -theLightYOffset;
	theDynamicLight->Set_Position(loc);
#endif


	/// @todo Make more explicit drawing layers(ground, ground UI, objects, object UI, overlay UI)

	///@todo: Ask Vegas why the LOD optimizer hangs particle system.
 	//
  	// Predictive LOD optimizer optimizes the mesh LOD levels to match
  	// the given polygon budget
  	//
	//PredictiveLODOptimizerClass::Optimize_LODs( 5000 );

	/// @todo: I'm assuming the first view is our main 3D view.
	W3DView *primaryW3DView=(W3DView *)getFirstView();

	const Bool freezeTime = TheFramePacer->isTimeFrozen();

	if ((!freezeTime || TheFramePacer->isGameHalted()) && TheScriptEngine->isTimeFast())
	{
		return;
	}

	Debug_Statistics::Begin_Statistics();	//reset all counters (polygons, vertices, etc) before drawing

	// UA build: below the load screen the whole world is drawn now and then, so that the first picture of the match has everything ready
	const Bool sceneBelow = TheGlobalData->m_loadScreenRender == TRUE && UAWarm_sceneBelow();
	if(TheGlobalData->m_loadScreenRender != TRUE || sceneBelow)
	{
		//Shroud data is needed to render all other views, so handle this first.
		if (TheTerrainRenderObject)
		{
			//update the shroud surface here since it may be needed by reflections
			if (TheTerrainRenderObject->getMap())	//make sure a valid map is loaded into terrain.
			{
				if (TheTerrainRenderObject->getShroud())
				{
					TheTerrainRenderObject->getShroud()->render(primaryW3DView->get3DCamera());
				}
			}
		}
	}

	static Int now;
	now=timeGetTime();

	if (TheTacticalView->getTimeMultiplier()>1)
	{
		static Int timeMultiplierCounter = 1;
		timeMultiplierCounter--;
		if (timeMultiplierCounter>1)
			return;
		timeMultiplierCounter = TheTacticalView->getTimeMultiplier();
		// limit the framerate, because while fast time is on, the game logic is running as fast as it can.
	}

	Bool viewsUpdated = TRUE;

	do {

		if (DX8Wrapper::_Get_D3D_Device8() && (DX8Wrapper::_Get_D3D_Device8()->TestCooperativeLevel()) == D3D_OK)
		{
			// TheSuperHackers @info The views are updated in W3DDisplay::update, except in the repeated passes
			// of this loop, which keep moving the camera while the time is frozen for a camera movement.
			if (!viewsUpdated)
			{
				if (getSimulationRate() == 60)
				{
					// GeneralsX @bugfix Codex 26/11/2026 Sample and pace each frozen cinematic render just like an outer frame.
					if (TheFramePacer->getActualLogicTimeScaleFps(FramePacer::IgnoreFrozenTime) <= 0)
						break;
					TheFramePacer->update();
				}
				updateViews();
			}

			static UASpike::Tally s_before;
			UASpike before("picture: before the scene", 8.0, &s_before);
			TheParticleSystemManager->DRAW();

			// GeneralsX @feature fbraz3 08/10/2026 Update water render target for all water types (Reforged pattern)
			if (TheWaterRenderObj)
				TheWaterRenderObj->updateRenderTargetTextures(primaryW3DView->get3DCamera());	//do a render into each texture

			//Can't render into textures while rendering to screen so these textures need to be updated
			//before we enter main rendering loop.
			if (TheW3DProjectedShadowManager)
				TheW3DProjectedShadowManager->updateRenderTargetTextures();
		}
		else if (getSimulationRate() == 60 && !viewsUpdated)
			break; // The outer loop services the window until the device can advance the camera again.

		viewsUpdated = FALSE;
		// Switch to offscreen RT AFTER pre-render (shadows/water) completes, BEFORE main render.
		DX8Wrapper::Pillarbox_Begin();

		Debug_Statistics::End_Statistics();	//record number of polygons rendered in RenderTargetTextures.

		//Store number of polygons rendered in renderTargetTextures.
		Int numRenderTargetPolygons=Debug_Statistics::Get_DX8_Polygons();
		Int numRenderTargetVertices=Debug_Statistics::Get_DX8_Vertices();

		// start render block
		#if defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
    if ( (TheGameLogic->getFrame() % 30 == 1) || ( ! ( !TheGameLogic->isGamePaused() && TheGlobalData->m_TiVOFastMode) ) )
		#else
	    if ( (TheGameLogic->getFrame() % 30 == 1) || ( ! (!TheGameLogic->isGamePaused() && TheGlobalData->m_TiVOFastMode && TheGameLogic->isInReplayGame())) )
    #endif
		{
			//USE_PERF_TIMER(BigAssRenderLoop)
			static Bool couldRender = true;
			static UASpike::Tally s_part[5];
			UASpike part("picture: begin", 8.0, &s_part[0]);
			if ((TheGlobalData->m_breakTheMovie == FALSE) && (TheGlobalData->m_disableRender == false) && WW3D::Begin_Render( true, true, Vector3( 0.0f, 0.0f, 0.0f ), TheWaterTransparency->m_minWaterOpacity ) == WW3D_ERROR_OK)
			{

				if(TheGlobalData->m_loadScreenRender == TRUE && !sceneBelow)
				{
					TheInGameUI->draw();
					UAMoment_draw(TRUE);
					if( TheMouse )
						TheMouse->draw();	//keep applying the current cursor style so it remains hidden if needed.
					uaTestShot(this);
					WW3D::End_Render();
					continue;
				}
				if (UAMoment_alone())	// UA build: nothing else is there, or nothing else is seen
				{
					UAMoment_draw(FALSE);
					if (UAMoment_wantsMouse() && TheMouse)
						TheMouse->DRAW();
					uaTestShot(this);
					WW3D::End_Render();
					continue;
				}
				couldRender = true;
				part.next("picture: all shadow maps", 12.0, &s_part[1]);
				// add the number of verts/polygons drawn before the main scene
				if (numRenderTargetPolygons || numRenderTargetVertices)
					Debug_Statistics::Record_DX8_Polys_And_Vertices(numRenderTargetPolygons,numRenderTargetVertices,ShaderClass::_PresetOpaqueShader);

				// GeneralsX @feature fbraz3 08/10/2026 Redirect 3D world rendering to post-processing pipeline
				if (TheW3DPostProcess)
				{
					if (TheTacticalView && ((W3DView *)TheTacticalView)->get3DCamera())
					{
						uaDrawSunMap(((W3DView *)TheTacticalView)->get3DCamera(), m_3DScene);
						uaDrawWaterMirror(((W3DView *)TheTacticalView)->get3DCamera(), m_3DScene);
						UASpike mud("mud", 3.0);
						uaGatherMud(((W3DView *)TheTacticalView)->get3DCamera());
						DX8Wrapper::Invalidate_Cached_Render_States();
					}
					TheW3DPostProcess->beginScene();
				}

				// draw all views of the world
				part.next("picture: world", 12.0, &s_part[2]);
				uaMoveFall();
				drawViews();
				uaDrawEmbers();
				uaDrawMud();
				uaDrawRain();
				uaDrawRanges();
				part.next("picture: light and colours", 8.0, &s_part[3]);

				// GeneralsX @feature fbraz3 08/10/2026 Apply bloom, HDR tone curve, and FXAA before UI drawing
				if (TheW3DPostProcess)
				{
					W3DView *view = (W3DView *)TheTacticalView;
					if (view && view->get3DCamera())
					{
						Matrix4x4 proj;
						view->get3DCamera()->Get_D3D_Projection_Matrix(&proj);
						Vector2 vmin, vmax;
						view->get3DCamera()->Get_Viewport(vmin, vmax);
						// W3D keeps its matrices as columns, Direct3D as rows
						float p[16];
						for (Int i = 0; i < 4; ++i)
							for (Int j = 0; j < 4; ++j)
								p[i * 4 + j] = proj[j][i];
						TheW3DPostProcess->setCamera(p, vmin.X, vmin.Y, vmax.X, vmax.Y);
						uaSetLamps(view->get3DCamera());
						uaSetSky(view->get3DCamera());
						uaSetFlames();
					}
					TheW3DPostProcess->endSceneAndApply();
				}

				// GeneralsX @feature ClaudeCode 22/11/2026 Menus are laid out in the centred UI layout rect on displays wider
				// than 16:9. Cover the shell map on both sides of that rect so the menu sits between black bars.
				if (TheGameLogic && TheGameLogic->isInShellGame())
				{
					const Int uiOriginX = getUILayoutOriginX();
					if (uiOriginX > 0)
					{
						const UnsignedInt barColor = 0xFF000000;
						drawFillRect( 0, 0, uiOriginX, m_height, barColor );
						drawFillRect( uiOriginX + getUILayoutWidth(), 0, m_width - uiOriginX - getUILayoutWidth(), m_height, barColor );
					}
				}

				// UA build: the headquarters falls, the bars of a film have come over the interface
				Real fallen = 0.0f;
				Int loser = 0;
				const Bool uaFilming = UAMoment_falls(&fallen, &loser) && fallen > 0.45f;

				// draw the user interface
				part.next("picture: interface", 8.0, &s_part[4]);
				if (sceneBelow)
				{
					drawFillRect( 0, 0, m_width, m_height, 0xFF000000 );	// the load screen need not cover the whole window
					TheInGameUI->draw();
				}
				else if (!uaFilming)
					TheInGameUI->DRAW();

				// end of video example code

				uaFadePages( this );

				// draw the mouse
				if( TheMouse && !uaFilming )
					TheMouse->DRAW();

				// the picture of this battle for the main screen: the camera is there, the building burns, and its great blast (1.15 s) has not come yet.
				// Reading the picture back takes up to 0.1 s, the blast hides that. One full of light or dust is refused, then it is tried
				// again twice at most; without any the menu shows the map
				static const Real PHOTO_FROM = 1.08f, PHOTO_TO = 4.3f, PHOTO_AGAIN = 1.5f;
				static Real s_photoAt = PHOTO_FROM;
				if (!uaFilming)
					s_photoAt = PHOTO_FROM;
				else if (fallen >= s_photoAt && fallen <= PHOTO_TO)
				{
					const AsciiString path = UAHistory_photoToCome();
					const Bool made = path.isEmpty() || W3D_SavePhoto(path.str(), 960, 540);
					if (!made)
						remove(path.str());		// one left by a match that was broken off
					s_photoAt = made ? PHOTO_TO + 1000.0f : fallen + PHOTO_AGAIN;
					if (UASelfTest_on())
						fprintf(stderr, "[SELFTEST] PHOTO at %.2f s, good %d\n", fallen, (int)made);
				}

				UAMoment_draw(FALSE);

				if ( m_videoStream && m_videoBuffer )
				{
					// TheSuperHackers @bugfix Mauller 20/07/2025 scale videos based on screen size so they are shown in their original aspect
					drawScaledVideoBuffer( m_videoBuffer, m_videoStream );
				}

				// render letter box before debug display so debug info isn't hidden
				renderLetterBox(now);

				// display cinematicText over the black
				if( m_cinematicText != AsciiString::TheEmptyString && m_cinematicTextFrames != 0)
				{
					if( m_cinematicDisplayString == nullptr )
						m_cinematicDisplayString = TheDisplayStringManager->newDisplayString();

					// set word wrap if necessary

					Int wordWrapWidth = TheDisplay->getWidth() - 20;
					m_cinematicDisplayString->setWordWrap( wordWrapWidth );
					m_cinematicDisplayString->setWordWrapCentered( TRUE );

					UnicodeString text;
					text.translate( m_cinematicText );
					m_cinematicDisplayString->setText( text );
					Color color = GameMakeColor( 255, 255, 255, 255 );  // white
					Color backColor = GameMakeColor( 0, 0, 0, 0 );      // black
					m_cinematicDisplayString->setFont( m_cinematicFont );
					Int height = TheDisplay->getHeight() * .9;

					Int width;
					if( m_cinematicDisplayString->getWidth() > TheDisplay->getWidth() )
						width = 20;
					else
						width = ( TheDisplay->getWidth() - m_cinematicDisplayString->getWidth() ) / 2;
					m_cinematicDisplayString->draw( width, height, color, backColor );

					m_cinematicTextFrames--;
				}

				if ( m_debugDisplayCallback )
				{
					// draw the current debug display
					drawCurrentDebugDisplay();
				}

#if defined(RTS_DEBUG)
				if (TheGlobalData->m_benchmarkTimer > 0)
				{
					drawFPSStats();
				}
#endif


#if defined(RTS_DEBUG)
				if (TheGlobalData->m_debugShowGraphicalFramerate)
				{
					drawFramerateBar();
				}
#endif

#ifdef PERF_TIMERS
				TheGraphDraw->render();
				TheGraphDraw->clear();
#endif

#ifdef PROFILER_ENABLED
				if (m_profilerFrameCapture && !TheGlobalData->m_headless)
				{
					m_profilerFrameCapture->Capture(getWidth(), getHeight());
				}
#endif
				uaTestShot(this);
				// render is all done!
				static UASpike::Tally s_send;
				part.next("picture: to the screen", 8.0, &s_send);
				WW3D::End_Render();
			}
			else
			{
				if (couldRender)
				{
					couldRender = false;
					DEBUG_LOG(("Could not do WW3D::Begin_Render()!  Are we ALT-Tabbed out?"));
				}
			}
		}

		if (TheScriptEngine->isTimeFrozenDebug() || TheScriptEngine->isTimeFrozenScript() || TheGameLogic->isGamePaused())
		{
			break; // We're frozen for debug or for pause, and need to break out of the loop.
		}

	} while (freezeTime && !TheTacticalView->isCameraMovementFinished());

#ifdef EXTENDED_STATS
	if (DX8Wrapper::stats.m_disableOverhead) {
		goto AGAIN;
	}
#endif
}

#define LETTER_BOX_FADE_TIME	1000.0f		///1000 ms.

/** Render letter-box border at top/bottom of display
*/
void W3DDisplay::renderLetterBox(UnsignedInt currentTime)
{
		if (m_letterBoxEnabled)
		{	if (m_letterBoxFadeLevel != 1.0f)
			{
				m_letterBoxFadeLevel = (currentTime - m_letterBoxFadeStartTime)/LETTER_BOX_FADE_TIME;
				if (m_letterBoxFadeLevel > 1.0f)
					m_letterBoxFadeLevel = 1.0f;
			}

			UnsignedInt lbcolor = (Int)(m_letterBoxFadeLevel * 255.0f) << 24;

#ifdef SLIDE_LETTERBOX
			Int height = (Int)(getHeight() * 0.12f * m_letterBoxFadeLevel);
			TheTacticalView->setOrigin(0, height);
#else
			drawFillRect( 0, 0, m_width, (m_height-(9.0f/16.0f * m_width))*0.5f, lbcolor );
			drawFillRect( 0, m_height-(m_height-(9.0f/16.0f * m_width))*0.5f, m_width, m_height, lbcolor );
#endif
		}
		else
		{
			//letter box is disabled, but may still be fading out
			if (m_letterBoxFadeLevel != 0.0f)
			{
				m_letterBoxFadeLevel = 1.0f - (currentTime - m_letterBoxFadeStartTime)/LETTER_BOX_FADE_TIME;
				if (m_letterBoxFadeLevel < 0.0f)
					m_letterBoxFadeLevel = 0.0f;

				UnsignedInt lbcolor = (Int)(m_letterBoxFadeLevel * 255.0f) << 24;

#ifdef SLIDE_LETTERBOX
				Int height = (Int)(getHeight() * 0.12f * m_letterBoxFadeLevel);
				TheTacticalView->setOrigin(0, height);
#else
				drawFillRect( 0, 0, m_width, (m_height-(9.0f/16.0f * m_width))*0.5f, lbcolor );
				//drawFillRect( 0, m_height-(m_height-(9.0f/16.0f * m_width))*0.5f, m_width, m_height, lbcolor );
#endif
			}
			else
			{
				//box has finished fading out
#ifdef SLIDE_LETTERBOX
				TheTacticalView->setOrigin(0, 0);
#else
				m_letterBoxEnabled = FALSE;
#endif
			}
		}
}

Bool W3DDisplay::isLetterBoxFading()
{
	if (m_letterBoxEnabled && m_letterBoxFadeLevel != 1.0f)
		return TRUE;
	if (!m_letterBoxEnabled && m_letterBoxFadeLevel != 0.0f)
		return TRUE;
	return FALSE;
}

//WST 10/2/2002 added query function.  JSC Integrated 5/20/03
Bool W3DDisplay::isLetterBoxed()
{
	return (m_letterBoxEnabled);
}

// W3DDisplay::createLightPulse ===============================================
/** Create a "light pulse" which is a dynamic light that grows, decays
	* and vanishes over several frames */
//=============================================================================
void W3DDisplay::createLightPulse( const Coord3D *pos, const RGBColor *color,
																	 Real innerRadius, Real attenuationWidth,
																	 UnsignedInt increaseFrameTime,
																	 UnsignedInt decayFrameTime//, Bool donut
																	 )
{
	if (m_3DScene == nullptr)
		return;
	if (innerRadius+attenuationWidth<2.0*PATHFIND_CELL_SIZE_F + 1.0f) {
		return; // it basically won't make any visual difference.  jba.
	}
	// UA build: a blast that this player sees leaves smoke over the ground. Flashes of guns are too small for it.
	const Real reach = innerRadius + attenuationWidth;
	if (reach > 45.0f && UAWeather_active() && UALook_on(UALOOK_AIR) && ThePartitionManager && ThePlayerList && ThePlayerList->getLocalPlayer()
		&& ThePartitionManager->getShroudStatusForPlayer(ThePlayerList->getLocalPlayer()->getPlayerIndex(), pos) == CELLSHROUD_CLEAR)
	{
		UASmoke_add(UASMOKE_GREY, pos->x, pos->y, min(0.27f, reach * 0.0014f), min(130.0f, 34.0f + reach * 0.4f));
		if (TheTerrainLogic && pos->z < TheTerrainLogic->getGroundHeight(pos->x, pos->y) + 20.0f)
		{
			UASmoke_add(UASMOKE_DUST, pos->x, pos->y, min(0.45f, reach * 0.0026f), min(150.0f, 35.0f + reach * 0.4f));
			UASmoke_add(UASMOKE_BURNT, pos->x, pos->y, min(0.75f, reach * 0.0040f), min(70.0f, 14.0f + reach * 0.22f));
		}
	}

	W3DDynamicLight * theDynamicLight = m_3DScene->getADynamicLight();
	// turn it on.
	theDynamicLight->setEnabled(true);

	theDynamicLight->Set_Ambient( Vector3( color->red, color->green, color->blue ) );
	theDynamicLight->Set_Diffuse( Vector3( color->red, color->green, color->blue) );
	theDynamicLight->Set_Position(Vector3(pos->x, pos->y, pos->z));
	theDynamicLight->Set_Far_Attenuation_Range(innerRadius, innerRadius + attenuationWidth);
	theDynamicLight->setFrameFade(increaseFrameTime, decayFrameTime);
	theDynamicLight->setDecayRange();
	theDynamicLight->setDecayColor();
	//theDynamicLight->setDonut(donut);
	// (gth) CNC3 enable far attenuation.  C&C3 defaults to disabled.  Must enable to match Generals. MW 8-06-03
	theDynamicLight->Set_Flag(LightClass::FAR_ATTENUATION,true);
}

void W3DDisplay::toggleLetterBox()
{
	m_letterBoxEnabled = !m_letterBoxEnabled;
	m_letterBoxFadeStartTime = timeGetTime();

	//WST  9/18/2002 This is not a script api to prevent cheat. JSC Integrated 5/20/03
	if( TheTacticalView )
	{
		TheTacticalView->setZoomLimited( !m_letterBoxEnabled );
	}
}

void W3DDisplay::enableLetterBox(Bool enable)
{
	if (enable)
	{
		if (!m_letterBoxEnabled)
		{
			//letterbox mode not previously enabled
			m_letterBoxEnabled = TRUE;
			m_letterBoxFadeStartTime = timeGetTime();

			//WST  9/18/2002 - This is not a script api to prevent cheat.  JSC Integrated 5/20/03
			if( TheTacticalView )
			{
				TheTacticalView->setZoomLimited( 0 );
			}
		}
	}
	else
	{
		if (m_letterBoxEnabled)
		{
			//letterbox mode no previously disabled
			m_letterBoxEnabled = FALSE;
			m_letterBoxFadeStartTime = timeGetTime();

			//WST  9/18/2002. JSC Integrated 5/20/03
			if( TheTacticalView )
			{
				TheTacticalView->setZoomLimited( 1 );
			}
		}
	}
}

// W3DDisplay::setTimeOfDay ===================================================
/** */
//=============================================================================
Bool W3DDisplay::uaPrepareLight( const GlobalData::TerrainLighting *ground )
{
	return TheTerrainRenderObject ? TheTerrainRenderObject->uaPrepareLight(ground) : TRUE;
}

void W3DDisplay::setTimeOfDay( TimeOfDay tod )
{
	const GlobalData::TerrainLighting *ol=&TheGlobalData->m_terrainObjectsLighting[tod][0];

	if( m_3DScene )
	{
		m_3DScene->Set_Ambient_Light( Vector3(ol->ambient.red, ol->ambient.green, ol->ambient.blue) );
	}

	for (Int i=0; i<LightEnvironmentClass::MAX_LIGHTS; i++)
	{
		if( m_myLight[i] )
		{
			ol=&TheGlobalData->m_terrainObjectsLighting[tod][i];

			m_myLight[i]->Set_Ambient( Vector3( 0.0f, 0.0f, 0.0f ) );
			m_myLight[i]->Set_Diffuse( Vector3(ol->diffuse.red, ol->diffuse.green, ol->diffuse.blue ) );
			m_myLight[i]->Set_Specular( Vector3(0,0,0) );
			Matrix3D mtx;
			mtx.Set(Vector3(1,0,0), Vector3(0,1,0), Vector3(ol->lightPos.x, ol->lightPos.y, ol->lightPos.z), Vector3(0,0,0));
			m_myLight[i]->Set_Transform(mtx);
		}
	}
	if(TheTerrainRenderObject) {
		TheTerrainRenderObject->setTimeOfDay(tod);
		TheTacticalView->forceRedraw();
	}
	// UA build: the shadows follow the sun
	UnsignedInt shadow = 0;
	if (TheW3DShadowManager && UAWeather_shadowColor(&shadow))
	{
		TheW3DShadowManager->setTimeOfDay(tod);
		TheW3DShadowManager->setShadowColor(shadow);
	}
}

// UA build: one filled triangle, whichever way round its corners come
void W3DDisplay::uaDrawTriangle( const ICoord2D& a, const ICoord2D& b, const ICoord2D& c, UnsignedInt color )
{
	setup2DRenderState(nullptr, DRAW_IMAGE_ALPHA, FALSE);
	const Bool turn = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x) > 0;		// the clock above goes the other way
	const ICoord2D& second = turn ? c : b;
	const ICoord2D& third = turn ? b : c;
	m_2DRender->Add_Tri(Vector2(a.x, a.y), Vector2(second.x, second.y), Vector2(third.x, third.y), Vector2(0, 0), Vector2(0, 0), Vector2(0, 0), color);
	if (!m_isBatching)
	{
		m_2DRender->Render();
	}
}

// W3DDisplay::drawLine =======================================================
/** draw a line on the display in pixel coordinates with the specified color */
//=============================================================================
void W3DDisplay::drawLine( Int startX, Int startY,
													 Int endX, Int endY,
													 Real lineWidth,
													 UnsignedInt lineColor )
{
	setup2DRenderState(nullptr, DRAW_IMAGE_ALPHA, FALSE);

	m_2DRender->Add_Line( Vector2( startX, startY ), Vector2( endX, endY ),
												lineWidth, lineColor );

	if (!m_isBatching)
	{
		m_2DRender->Render();
	}
}

// W3DDisplay::drawLine =======================================================
/** draw a line on the display in pixel coordinates with the specified color */
//=============================================================================
void W3DDisplay::drawLine( Int startX, Int startY,
													 Int endX, Int endY,
													 Real lineWidth,
													 UnsignedInt lineColor1,UnsignedInt lineColor2 )
{
	setup2DRenderState(nullptr, DRAW_IMAGE_ALPHA, FALSE);

	m_2DRender->Add_Line( Vector2( startX, startY ), Vector2( endX, endY ),
												lineWidth, lineColor1, lineColor2 );

	if (!m_isBatching)
	{
		m_2DRender->Render();
	}

}


// W3DDisplay::drawOpenRect ===================================================
//=============================================================================
void W3DDisplay::drawOpenRect( Int startX, Int startY, Int width, Int height,
															 Real lineWidth, UnsignedInt lineColor )
{

	if (m_isClippedEnabled)
	{
		ICoord2D start, end, returnStart, returnEnd;
		start.x = startX;
		start.y = startY;

		end.x = start.x;
		end.y = start.y + height;
		if(ClipLine2D(&start, &end, &returnStart, &returnEnd, &m_clipRegion ))
			drawLine( returnStart.x, returnStart.y, returnEnd.x, returnEnd.y, lineWidth, lineColor);

		end.x = start.x + width;
		end.y = start.y;
		if(ClipLine2D(&start, &end, &returnStart, &returnEnd, &m_clipRegion ))
			drawLine( returnStart.x, returnStart.y, returnEnd.x, returnEnd.y, lineWidth, lineColor);

		start.x = startX + width;
		start.y = startY;
		end.x = start.x;
		end.y = start.y + height;
		if(ClipLine2D(&start, &end, &returnStart, &returnEnd, &m_clipRegion ))
			drawLine( returnStart.x, returnStart.y, returnEnd.x, returnEnd.y, lineWidth, lineColor);

		start.x = startX;
		start.y = startY + height;
		end.x = start.x + width;
		end.y = start.y;
		if(ClipLine2D(&start, &end, &returnStart, &returnEnd, &m_clipRegion ))
			drawLine( returnStart.x, returnStart.y, returnEnd.x, returnEnd.y, lineWidth, lineColor);
	}
	else
	{
		setup2DRenderState(nullptr, DRAW_IMAGE_ALPHA, FALSE);

		m_2DRender->Add_Outline( RectClass( startX, startY,
																				startX + width, startY + height ),
														 lineWidth, lineColor );

		if (!m_isBatching)
		{
			m_2DRender->Render();
		}
	}

}

// W3DDisplay::drawFillRect ===================================================
//=============================================================================
void W3DDisplay::drawFillRect( Int startX, Int startY, Int width, Int height,
															 UnsignedInt color )
{
	setup2DRenderState(nullptr, DRAW_IMAGE_ALPHA, FALSE);

	m_2DRender->Add_Rect( RectClass( startX, startY,
																	 startX + width, startY + height ),
												0, 0, color );

	if (!m_isBatching)
	{
		m_2DRender->Render();
	}
}

void W3DDisplay::drawRectClock(Int startX, Int startY, Int width, Int height, Int percent, UnsignedInt color)
{
	// sanity
	if(percent < 1 || percent > 100)
		return;

	setup2DRenderState(nullptr, DRAW_IMAGE_ALPHA, FALSE);

// The rectangles are numberd as follows
//(x,y)	|---------|
//			| 4  | 1  |
//			|----+----|
//			| 3  | 2  |
//			|---------| (x + width, y + width)
//
	// we're done, lets just draw one rectangle for it all.
	if(percent == 100)
	{
		m_2DRender->Add_Rect(RectClass( startX, startY,
																		startX + width, startY + height), 0,0, color);
	}
	else if( percent> 75)
	{
		//rectangle #1 & 2
		m_2DRender->Add_Rect(RectClass( startX + width/2, startY,
																		startX + width, startY + height), 0,0, color);
		// rectangle #3
		m_2DRender->Add_Rect(RectClass( startX, startY + height/2,
																		startX + width/2, startY + height), 0,0, color);
		// draw the part of rectangle 4
		Real remain = percent - 75;
		if(remain > 12)
		{
			//draw the full triangle
			m_2DRender->Add_Tri(Vector2(startX, startY),
													Vector2(startX, startY + height/2),
													Vector2(startX + width/2, startY + height/2),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);

			// draw the part of triangle
			Real percentDraw = (Real)(remain - 12)/ 13;
			m_2DRender->Add_Tri(Vector2(startX, startY),
													Vector2(startX + width/2, startY + height/2),
													Vector2(startX + (width/2 * percentDraw), startY),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}
		else
		{
			// draw the part of triangle
			Real percentDraw = (Real)(remain)/ 12;
			m_2DRender->Add_Tri(Vector2(startX, startY + height/2 - (height/2 * percentDraw)),
													Vector2(startX, startY + height/2),
													Vector2(startX + width/2, startY + height/2),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}

	}
	else if( percent > 50)
	{
		//rectangle #1 & 2
		m_2DRender->Add_Rect(RectClass( startX + width/2, startY,
																		startX + width, startY + height), 0,0, color);
		// draw the part of rectangle 3
		Real remain = percent - 50;
		if(remain > 12)
		{
			//draw the full triangle
			m_2DRender->Add_Tri(Vector2(startX + width/2, startY + height/2),
													Vector2(startX, startY + height),
													Vector2(startX + width/2, startY + height),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);

			// draw the part of triangle
			Real percentDraw = (Real)(remain - 12)/ 13;
			m_2DRender->Add_Tri(Vector2(startX, startY + height - (height/2 * percentDraw)),
													Vector2(startX, startY + height),
													Vector2(startX + width/2, startY + height/2),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}
		else
		{
			// draw the part of triangle
			Real percentDraw = (Real)(remain)/ 12;
			m_2DRender->Add_Tri(Vector2(startX + width/2, startY + height),
													Vector2(startX + width/2, startY + height/2),
													Vector2(startX + width/2 - ( width/2 * percentDraw), startY + height),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}
	}
	else if(percent > 25)
	{
		// rectangle #1
		m_2DRender->Add_Rect(RectClass( startX + width/2, startY,
																		startX + width, startY + height/2), 0,0, color);
		// draw the part of rectangle 2
		Real remain = percent - 25;
		if(remain > 12)
		{
			//draw the full triangle
			m_2DRender->Add_Tri(Vector2(startX + width/2, startY + height/2),
													Vector2(startX + width, startY + height),
													Vector2(startX + width, startY + height/2),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);

			// draw the part of triangle
			Real percentDraw = (Real)(remain - 12)/ 13;
			m_2DRender->Add_Tri(Vector2(startX + width/2, startY + height/2),
													Vector2(startX + width - (width/2 * percentDraw), startY + height),
													Vector2(startX + width, startY + height),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}
		else
		{
			// draw the part of triangle
			Real percentDraw = (Real)(remain)/ 12;
			m_2DRender->Add_Tri(Vector2(startX + width, startY + height/2),
													Vector2(startX + width/2, startY + height/2),
													Vector2(startX + width, startY + height/2 + ( height/2 * percentDraw)),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}
	}
	else
	{
				// draw the part of rectangle 1

		if(percent > 12)
		{
			//draw the full triangle
			m_2DRender->Add_Tri(Vector2(startX + width/2, startY),
													Vector2(startX + width/2, startY + height/2),
													Vector2(startX + width, startY),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);

			// draw the part of triangle
			Real percentDraw = (Real)(percent - 12)/ 13;
			m_2DRender->Add_Tri(Vector2(startX + width, startY),
													Vector2(startX + width/2, startY + height/2),
													Vector2(startX + width, startY + (height/2 * percentDraw)),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}
		else
		{
			// draw the part of triangle
			Real percentDraw = (Real)(percent)/ 12;
			m_2DRender->Add_Tri(Vector2(startX + width/2, startY),
													Vector2(startX + width/2, startY + height/2),
													Vector2(startX + width/2 + (width/2 * percentDraw), startY ),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}
	}

	if (!m_isBatching)
	{
		m_2DRender->Render();
	}
}


//--------------------------------------------------------------------------------------------------------------------
// W3DDisplay::drawRemainingRectClock
// Variation added by Kris -- October 2002
// This version will overlay a clock progress from the specified percentage to 100%. Essentially, this function will
// "reveal" an icon as it progresses towards completion.
//--------------------------------------------------------------------------------------------------------------------
void W3DDisplay::drawRemainingRectClock(Int startX, Int startY, Int width, Int height, Int percent, UnsignedInt color)
{
	// sanity
	if( percent < 0 || percent > 99 )
		return;

	setup2DRenderState(nullptr, DRAW_IMAGE_ALPHA, FALSE);

// The rectangles are numbered as follows
//(x,y)	|---------|
//			| 4  | 1  |
//			|----+----|
//			| 3  | 2  |
//			|---------| (x + width, y + width)
//

	Int midX = startX + width/2;
	Int midY = startY + height/2;
	Int endX = startX + width;
	Int endY = startY + height;
	Int halfWidth = width/2;
	Int halfHeight = height/2;

	if( percent == 0 )
	{
		// We just started, so draw the entire remaining rectangle.
		// #1, #2, #3, and #4
		m_2DRender->Add_Rect( RectClass( startX, startY, endX, endY ), 0, 0, color );
	}
	else if( percent < 25 )
	{
		//1-25%
		//-----

		//Rectangle #3 & 4
		m_2DRender->Add_Rect( RectClass( startX, startY, midX, endY ), 0, 0, color );

		//Rectangle #2
		m_2DRender->Add_Rect( RectClass( midX, midY, endX, endY ), 0, 0, color );

		//Handle rectangle #1 than needs partial rendering.
		if( percent < 13 )
		{
			//1-12%
  		//-----

			//Draw the 2nd half of rectangle #1
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( endX, midY ), Vector2( endX, startY ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );

			//Draw the last part of the 1st portion of rectangle #1
			Real percentDraw = (Real)( 13 - percent ) / 13;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( endX, startY ), Vector2( endX - halfWidth * percentDraw, startY ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
		else
		{
			//13-24%
			//------

			//Draw the last part of the 2nd half of rectangle #1
			Real percentDraw = (Real)( percent - 13 ) / 12;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( endX, midY ), Vector2( endX, startY + halfHeight * percentDraw ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
	}
	else if( percent < 50 )
	{
		//25-49%
		//------

		//rectangle #3 & 4
		m_2DRender->Add_Rect( RectClass( startX, startY, midX, endY ), 0, 0, color );

		//Handle rectangle #2 that needs partial rendering.
		if( percent < 38 )
		{
			//25-37%
  		//-----

			//Draw the 2nd half of rectangle #2
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( midX, endY ), Vector2( endX, endY ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );

			//Draw the last part of the 1st portion of rectangle #2
			Real percentDraw = (Real)( percent - 25 ) / 13;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( endX, endY ), Vector2( endX, midY + halfHeight * percentDraw ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
		else
		{
			//38-49%
			//------

			//Draw the last part of the 2nd half of rectangle #1
			Real percentDraw = (Real)( percent - 38 ) / 12;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( midX, endY ), Vector2( endX - halfWidth * percentDraw, endY ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
	}
	else if( percent < 75 )
	{
		//50-74%
		//------

		//Rectangle #4
		m_2DRender->Add_Rect( RectClass( startX, startY, midX, midY ), 0, 0, color );

		//Handle rectangle #3 that needs partial rendering.
		if( percent < 63 )
		{
			//50-62%
  		//-----

			//Draw the 2nd half of rectangle #3
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( startX, midY ), Vector2( startX, endY ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );

			//Draw the last part of the 1st portion of rectangle #3
			Real percentDraw = (Real)( percent - 50 ) / 13;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( startX, endY ), Vector2( midX - halfWidth * percentDraw, endY ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
		else
		{
			//62-74%
			//------

			//Draw the last part of the 2nd half of rectangle #3
			Real percentDraw = (Real)( percent - 62 ) / 12;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( startX, midY ), Vector2( startX, endY - halfHeight * percentDraw ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
	}
	else
	{
		//75-99%
		//------

		//Handle rectangle #4 that needs partial rendering.
		if( percent < 87 )
		{
			//75-87%
  		//-----

			//Draw the 2nd half of rectangle #4
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( midX, startY ), Vector2( startX, startY ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );

			//Draw the last part of the 1st portion of rectangle #4
			Real percentDraw = (Real)( percent - 75 ) / 13;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( startX, startY ), Vector2( startX, midY - halfHeight * percentDraw ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
		else
		{
			//88-99%
			//------

			//Draw the last part of the 2nd half of rectangle #4
			Real percentDraw = (Real)( percent - 88 ) / 12;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( midX, startY ), Vector2( startX + halfWidth * percentDraw, startY ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
	}

	if (!m_isBatching)
	{
		m_2DRender->Render();
	}
}


// UA build: see Display::drawImageMesh. Not for rotated images and not clipped
void W3DDisplay::drawImageMesh( const Image *image, Int cols, Int rows, const Coord2D *points, Color color, DrawImageMode mode )
{
	if (!image || !points || cols < 1 || rows < 1 || cols * rows > 10000)	// 6 indices of 16 bits for each cell
		return;
	TextureClass *tex = BitIsSet(image->getStatus(), IMAGE_STATUS_RAW_TEXTURE) ? (TextureClass *)(image->getRawTextureData())
		: WW3DAssetManager::Get_Instance()->Get_Texture(image->getFilename().str(), MIP_LEVELS_1);
	setup2DRenderState(tex, mode, mode == DRAW_IMAGE_GRAYSCALE);

	const Region2D *uv = image->getUV();
	const Real du = (uv->hi.x - uv->lo.x) / cols, dv = (uv->hi.y - uv->lo.y) / rows;
	const Coord2D &corner = points[0], &right = points[cols], &under = points[rows * (cols + 1)];
	const Bool mirrored = (right.x - corner.x) * (under.y - corner.y) - (right.y - corner.y) * (under.x - corner.x) < 0.0f;
	for (Int r = 0; r < rows; ++r)
		for (Int c = 0; c < cols; ++c)
		{
			const Coord2D *top = points + r * (cols + 1) + c, *low = top + cols + 1;
			const Vector2 a(top[0].x, top[0].y), b(top[1].x, top[1].y), d(low[0].x, low[0].y), e(low[1].x, low[1].y);
			const Real u0 = uv->lo.x + du * c, v0 = uv->lo.y + dv * r;
			const Vector2 ta(u0, v0), tb(u0 + du, v0), td(u0, v0 + dv), te(u0 + du, v0 + dv);
			if (mirrored)		// seen from behind it would not be drawn
			{
				m_2DRender->Add_Tri(a, b, d, ta, tb, td, color);
				m_2DRender->Add_Tri(e, d, b, te, td, tb, color);
				continue;
			}
			m_2DRender->Add_Tri(a, d, b, ta, td, tb, color);
			m_2DRender->Add_Tri(e, b, d, te, tb, td, color);
		}
	if (!m_isBatching)
	{
		m_2DRender->Render();
		m_2DRender->Enable_Grayscale(false);
		if (mode == DRAW_IMAGE_ADDITIVE || mode == DRAW_IMAGE_SOLID)
			m_2DRender->Enable_Alpha(true);
	}
	if (tex && !BitIsSet(image->getStatus(), IMAGE_STATUS_RAW_TEXTURE))
		tex->Release_Ref();
}


// W3DDisplay::drawImage ======================================================
/** Draws an images at the screen coordinates and keeps it within the end
	* screen coords specified */
//=============================================================================
void W3DDisplay::drawImage( const Image *image, Int startX, Int startY,
														Int endX, Int endY, Color color, DrawImageMode mode)
{

	// sanity
	if( image == nullptr )
		return;

	if (m_isClippedEnabled)
	{
		if (endX <= m_clipRegion.lo.x ||
			endY <= m_clipRegion.lo.y ||
			startX >= m_clipRegion.hi.x ||
			startY >= m_clipRegion.hi.y)
		{
			return;	//nothing to render
		}
	}

	// !!
	// UA build: menu parts in our own look
	if (UAStyle_image( image, startX, startY, endX, endY, color ))
		return;

	// Remember to update the GUIEditDisplay::drawImage when you make
	// changes to this, it technically uses W3D code to render itself,
	// but it not derived on the W3DDisplay
	// !!

	const Region2D *uv = image->getUV();

	TextureClass *tex = nullptr;
	if (BitIsSet(image->getStatus(), IMAGE_STATUS_RAW_TEXTURE))
		tex = (TextureClass *)(image->getRawTextureData());
	else
		tex = WW3DAssetManager::Get_Instance()->Get_Texture(image->getFilename().str(), MIP_LEVELS_1);

	Bool grayscale = (mode == DRAW_IMAGE_GRAYSCALE);
	setup2DRenderState(tex, mode, grayscale);

	RectClass screen_rect(startX,startY,endX,endY);
	RectClass uv_rect(uv->lo.x,uv->lo.y,uv->hi.x,uv->hi.y);

	if (m_isClippedEnabled)
	{
		//need to clip this quad to clip rectangle
		if (screen_rect.Left < m_clipRegion.lo.x || screen_rect.Right > m_clipRegion.hi.x || screen_rect.Top < m_clipRegion.lo.y || screen_rect.Bottom > m_clipRegion.hi.y)
		{
			RectClass clipped_rect;
			RectClass clipped_uv_rect;

			if( BitIsSet( image->getStatus(), IMAGE_STATUS_ROTATED_90_CLOCKWISE ) )
			{


				//
				//	Clip the polygons to the specified area
				//

				// GeneralsX @bugfix BenderAI 13/02/2026 Use MAX/MIN macros (cross-platform, defined in BaseTypeCore.h)
				clipped_rect.Left		= MAX (screen_rect.Left, m_clipRegion.lo.x);
				clipped_rect.Right	= MIN (screen_rect.Right, m_clipRegion.hi.x);
				clipped_rect.Top		= MAX (screen_rect.Top, m_clipRegion.lo.y);
				clipped_rect.Bottom	= MIN (screen_rect.Bottom, m_clipRegion.hi.y);

				//
				//	Clip the texture to the specified area
				//

				float percent				= ((clipped_rect.Left - screen_rect.Left) / screen_rect.Width ());
				clipped_uv_rect.Top		= uv_rect.Top + (uv_rect.Height () * percent);

				percent						= ((clipped_rect.Right - screen_rect.Left) / screen_rect.Width ());
				clipped_uv_rect.Bottom	= uv_rect.Top + (uv_rect.Height () * percent);

				percent						= ((clipped_rect.Top - screen_rect.Top) / screen_rect.Height ());
				clipped_uv_rect.Right	= uv_rect.Right - (uv_rect.Width () * percent);

				percent						= ((clipped_rect.Bottom - screen_rect.Top) / screen_rect.Height ());
				clipped_uv_rect.Left		= uv_rect.Right - (uv_rect.Width () * percent);
			}
			else

			{

				//
				//	Clip the polygons to the specified area
				//

				// GeneralsX @bugfix BenderAI 13/02/2026 Use MAX/MIN macros (cross-platform, defined in BaseTypeCore.h)
				clipped_rect.Left		= MAX (screen_rect.Left, m_clipRegion.lo.x);
				clipped_rect.Right	= MIN (screen_rect.Right, m_clipRegion.hi.x);
				clipped_rect.Top		= MAX (screen_rect.Top, m_clipRegion.lo.y);
				clipped_rect.Bottom	= MIN (screen_rect.Bottom, m_clipRegion.hi.y);

				//
				//	Clip the texture to the specified area
				//

				float percent				= ((clipped_rect.Left - screen_rect.Left) / screen_rect.Width ());
				clipped_uv_rect.Left		= uv_rect.Left + (uv_rect.Width () * percent);

				percent						= ((clipped_rect.Right - screen_rect.Left) / screen_rect.Width ());
				clipped_uv_rect.Right	= uv_rect.Left + (uv_rect.Width () * percent);

				percent						= ((clipped_rect.Top - screen_rect.Top) / screen_rect.Height ());
				clipped_uv_rect.Top		= uv_rect.Top + (uv_rect.Height () * percent);

				percent						= ((clipped_rect.Bottom - screen_rect.Top) / screen_rect.Height ());
				clipped_uv_rect.Bottom	= uv_rect.Top + (uv_rect.Height () * percent);
			}

			//
			//	Use the clipped rectangles to render
			//
			screen_rect = clipped_rect;
			uv_rect		= clipped_uv_rect;
		}
	}

	// if rotated 90 degrees clockwise we have to adjust the uv coords
	if( BitIsSet( image->getStatus(), IMAGE_STATUS_ROTATED_90_CLOCKWISE ) )
	{

		m_2DRender->Add_Tri( Vector2( screen_rect.Left, screen_rect.Top ),
												 Vector2( screen_rect.Left, screen_rect.Bottom ),
												 Vector2( screen_rect.Right, screen_rect.Top ),
												 Vector2( uv_rect.Right, uv_rect.Top),
												 Vector2( uv_rect.Left, uv_rect.Top),
												 Vector2( uv_rect.Right, uv_rect.Bottom ),
												 color );

		m_2DRender->Add_Tri( Vector2( screen_rect.Right, screen_rect.Bottom ),
												 Vector2( screen_rect.Right, screen_rect.Top ),
												 Vector2( screen_rect.Left, screen_rect.Bottom ),
												 Vector2( uv_rect.Left, uv_rect.Bottom ),
												 Vector2( uv_rect.Right, uv_rect.Bottom ),
												 Vector2( uv_rect.Left, uv_rect.Top ),
												 color );

	}
	else
	{

		// just draw as normal
		m_2DRender->Add_Quad( screen_rect, uv_rect, color );

	}

	if (!m_isBatching)
	{
		m_2DRender->Render();
		m_2DRender->Enable_Grayscale(false);
		if (mode == DRAW_IMAGE_ADDITIVE || mode == DRAW_IMAGE_SOLID)
		{
			m_2DRender->Enable_Alpha(true);
		}
	}

	if (tex != nullptr && !BitIsSet(image->getStatus(), IMAGE_STATUS_RAW_TEXTURE))
	{
		tex->Release_Ref();
	}

}

//============================================================================
// W3DDisplay::createVideoBuffer
//============================================================================

VideoBuffer*	W3DDisplay::createVideoBuffer()
{
	VideoBuffer::Type format = VideoBuffer::TYPE_UNKNOWN;

	/// @todo query video player for supported formats - we assume bink formats here

	// first try to use the native format

	WW3DFormat displayFormat = Renderer::Get_Back_Buffer_Format();

	if ( Renderer::Supports_Texture_Format( displayFormat ))
	{
		format = W3DVideoBuffer::W3DFormatToType( displayFormat );
	}

	if ( format == VideoBuffer::TYPE_UNKNOWN )
	{
		if ( Renderer::Supports_Texture_Format( WW3D_FORMAT_X8R8G8B8 ))
		{
			format = VideoBuffer::TYPE_X8R8G8B8;
		}
		else if ( Renderer::Supports_Texture_Format( WW3D_FORMAT_R8G8B8 ))
		{
			format = VideoBuffer::TYPE_R8G8B8;
		}
		else if ( Renderer::Supports_Texture_Format( WW3D_FORMAT_R5G6B5 ))
		{
			format = VideoBuffer::TYPE_R5G6B5;
		}
		else if ( Renderer::Supports_Texture_Format( WW3D_FORMAT_X1R5G5B5 ))
		{
			format = VideoBuffer::TYPE_X1R5G5B5;
		}
		else
		{
			// card does not support any of the formats we need
			return nullptr;
		}
	}
	// on low mem machines, render every video in 16bit
	if (TheGameLODManager && (!TheGameLODManager->didMemPass() || W3DShaderManager::getChipset() == DC_GEFORCE2))
		format = VideoBuffer::TYPE_R5G6B5;

	W3DVideoBuffer *buffer = NEW W3DVideoBuffer( format );

	return buffer;
}

//============================================================================
// W3DDisplay::drawScaledVideoBuffer
//============================================================================

void W3DDisplay::drawScaledVideoBuffer( VideoBuffer *buffer, VideoStreamInterface *stream )
{
	// TheSuperHackers @bugfix Mauller 20/07/2025 scale videos based on screen size so they are shown in their original aspect
	Real videoAspect = (Real)stream->width() / (Real)stream->height();
	Real displayAspect = (Real)getWidth() / (Real)getHeight();
	Bool wideAspect = displayAspect >= videoAspect;

	Int startX = 0;
	Int endX = 0;
	Int startY = 0;
	Int endY = 0;

	if (wideAspect)
	{
		// TheSuperHackers @info if we are in a wide aspect, we scale the videos width and fill the height
		Real heightScale = (Real)getHeight() / (Real)stream->height();
		startX = (getWidth() / 2.0f) - (stream->width() * heightScale / 2.0f);
		endX = (getWidth() / 2.0f) + (stream->width() * heightScale / 2.0f);

		endY = getHeight();
	}
	else
	{
		// TheSuperHackers @info if we are in a narrow aspect, we scale the videos height and fill the width
		Real widthScale = (Real)getWidth() / (Real)stream->width();
		startY = (getHeight() / 2.0f) - (stream->height() * widthScale / 2.0f);
		endY = (getHeight() / 2.0f) + (stream->height() * widthScale / 2.0f);

		endX = getWidth();
	}

	drawVideoBuffer( buffer, startX, startY, endX, endY );
}

//============================================================================
// W3DDisplay::drawVideoBuffer
//============================================================================

void W3DDisplay::drawVideoBuffer( VideoBuffer *buffer, Int startX, Int startY, Int endX, Int endY )
{
	W3DVideoBuffer *vbuffer = (W3DVideoBuffer*) buffer;

	setup2DRenderState(vbuffer->texture(), DRAW_IMAGE_ALPHA, FALSE);

	m_2DRender->Add_Quad( RectClass( startX, startY, endX, endY ),
												vbuffer->Rect( 0, 0, 1, 1) );
	
	if (!m_isBatching)
	{
		m_2DRender->Render();
	}

}

// W3DDisplay::setClipRegion ============================================
/** Set the clipping region for images.
  @todo: Make this work for all primitives, not just drawImage. */
//=============================================================================
void W3DDisplay::setClipRegion( IRegion2D *region )
{
		// assign new region
		m_clipRegion = *region;
		m_isClippedEnabled = TRUE;

}

//=============================================================================
/* we don't really need to override this call, since we will soon be called to
	update every shroud cell explicitly...
*/
void W3DDisplay::clearShroud()
{
	// nothing
}

//=============================================================================
void W3DDisplay::setBorderShroudLevel(UnsignedByte level)
{
	if (TheTerrainRenderObject && TheTerrainRenderObject->getShroud())
	{
		TheTerrainRenderObject->getShroud()->setBorderShroudLevel((W3DShroudLevel)level);
	}
}

//=============================================================================
void W3DDisplay::setShroudLevel( Int x, Int y, CellShroudStatus setting )
{
	if (TheTerrainRenderObject && TheTerrainRenderObject->getShroud())
	{
		#ifdef INTENSE_DEBUG
		TheTerrainRenderObject->getShroud()->setShroudFilter(false);
		#endif
		if( setting == CELLSHROUD_SHROUDED )
			TheTerrainRenderObject->getShroud()->setShroudLevel(x, y, (W3DShroudLevel)TheGlobalData->m_shroudAlpha );
		else if( setting == CELLSHROUD_FOGGED )
			TheTerrainRenderObject->getShroud()->setShroudLevel(x, y, (W3DShroudLevel)TheGlobalData->m_fogAlpha );///< @todo placeholder to get feedback on logic work while graphic side being decided
		else
			TheTerrainRenderObject->getShroud()->setShroudLevel(x, y, (W3DShroudLevel)TheGlobalData->m_clearAlpha );
		//Logic is saying shroud.  We can add alpha levels here in client if needed.
		// W3DShroud is a 0-255 alpha byte.  Logic shroud is a double reference count.

		TheTerrainRenderObject->notifyShroudChanged();

	}
}


/** Start/Stop capturing an AVI movie*/
void W3DDisplay::toggleMovieCapture()
{
	WW3D::Toggle_Movie_Capture("Movie",30);
}

void W3DDisplay::takeScreenShot(ScreenshotFormat format, Int jpegQuality)
{
	W3D_TakeCompressedScreenshot(format, jpegQuality);
}


#if defined(RTS_DEBUG)

static FILE *AssetDumpFile=nullptr;

void dumpMeshAssets(MeshClass *mesh)
{
	if (mesh)
	{
		TextureClass *texture;
		//MaterialInfoClass	*material = mesh->Get_Material_Info();
		MeshModelClass *model=mesh->Get_Model();
		for (int stage=0;stage<MeshMatDescClass::MAX_TEX_STAGES;++stage)
		{
			for (int pass=0;pass<model->Get_Pass_Count();++pass)
			{
				if (model->Has_Texture_Array(pass,stage))
				{
					for (int i=0;i<model->Get_Polygon_Count();++i)
					{
						if ((texture=model->Peek_Texture(i,pass,stage)) != nullptr)
						{
							fprintf(AssetDumpFile,"\t%s\n",texture->Get_Texture_Name().str());
						}
					}
				}
				else
				{
					if ((texture=model->Peek_Single_Texture(pass,stage)) != nullptr)
					{
						fprintf(AssetDumpFile,"\t%s\n",texture->Get_Texture_Name().str());
					}
				}
			}
		}
	}
}

void dumpHLODAssets(HLodClass *hlod)
{
	if (hlod)
	{
		//model composed of multiple meshes.
		for (Int i=0; i<hlod->Get_Num_Sub_Objects(); i++)
		{
			RenderObjClass *subObj=hlod->Get_Sub_Object(i);
			if (subObj->Class_ID() == RenderObjClass::CLASSID_HLOD)
				dumpHLODAssets((HLodClass *)subObj);
			else
			if (subObj->Class_ID() == RenderObjClass::CLASSID_MESH)
				dumpMeshAssets((MeshClass *)subObj);
		}
	}
}

//-------------------------------------------------------------------------------------------------
/**  dump all used models/textures to a file.*/
//-------------------------------------------------------------------------------------------------
void W3DDisplay::dumpModelAssets(const char *path)
{
	if (m_3DScene)
	{
		AssetDumpFile=fopen(path,"w");
		if (AssetDumpFile)
		{
			fprintf(AssetDumpFile,"Models and Textures used on %s:\n\n",TheGlobalData->m_mapName.str());
			SceneIterator *sceneIter = m_3DScene->Create_Iterator();
			sceneIter->First();
			while(!sceneIter->Is_Done())
			{
				RenderObjClass * robj = sceneIter->Current_Item();
				if (robj->Class_ID() == RenderObjClass::CLASSID_HLOD)
				{	fprintf(AssetDumpFile,"%s.W3D:\n",robj->Get_Name());
					dumpHLODAssets((HLodClass *)robj);
				}
				else
				if (robj->Class_ID() == RenderObjClass::CLASSID_MESH)
				{	fprintf(AssetDumpFile,"%s.W3D:\n",robj->Get_Name());
					dumpMeshAssets((MeshClass *)robj);
				}
				sceneIter->Next();
			}
			m_3DScene->Destroy_Iterator(sceneIter);
			fclose(AssetDumpFile);
		}
	}
}
#endif	//only include above code in debug and internal
void W3DDisplay::warmUp( Bool scene, WarmUpProgress progress )
{
	if (!TheGlobalData->m_headless)
		UAWarm_run(scene, progress);
}

//-------------------------------------------------------------------------------------------------
/** Preload using the W3D asset manager the model referenced by the string parameter */
//-------------------------------------------------------------------------------------------------
void W3DDisplay::preloadModelAssets( AsciiString model )
{

	if( m_assetManager )
	{
		AsciiString nameWithExtension;

		nameWithExtension.format( "%s.w3d", model.str() );
		m_assetManager->Load_3D_Assets( nameWithExtension.str() );

	}

}

//-------------------------------------------------------------------------------------------------
/** Preload using the W3D asset manager the texture referenced by the string parameter */
//-------------------------------------------------------------------------------------------------
void W3DDisplay::preloadTextureAssets( AsciiString texture )
{

	if( m_assetManager )
	{
		TextureClass *theTexture = m_assetManager->Get_Texture( texture.str() );
		theTexture->Release_Ref();//release reference
	}

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DDisplay::doSmartAssetPurgeAndPreload(const char* usageFileName)
{
	if (!m_assetManager || !usageFileName || !*usageFileName)
		return;

	DynamicVectorClass<StringClass> names(8000);

	// use TheFileSystem here so we can bigify these files
	File* f = TheFileSystem->openFile(usageFileName, File::READ | File::TEXT);
	if (f)
	{
		for (;;)
		{
			AsciiString tmp;
			if (f->scanString(tmp) == FALSE)
				break;

			// allow for comments in the file. Note that this doesn't allow for comments
			// with spaces! doh. oh well. better than nothing.
			if (tmp.str()[0] == ';')
				continue;

			names.Add(StringClass(tmp.str()));
		}
		f->close();
	}

	// just free everything if there's no exclusion list file (send in an empty list)
	m_assetManager->Free_Assets_With_Exclusion_List(names);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
#if defined(RTS_DEBUG)
void W3DDisplay::dumpAssetUsage(const char* mapname)
{
	if (!m_assetManager || !mapname || !*mapname)
		return;

	DynamicVectorClass<StringClass> names(8000);
	m_assetManager->Create_Asset_List(names);

	const char* leafname = getFileName(mapname);

	char buf[256];
	int idx = 1;
	while (true)
	{
		sprintf(buf, "AssetUsage_%s_%04d.txt",leafname,idx);
		if (_access(buf, 0) != 0)
			break;	// it exists, we're good
		++idx;
	}

	FILE *fp = fopen(buf, "w");
	if (fp)
	{
		for (int i=0; i<names.Count(); i++)
		{
			const char* n = names[i];
			fprintf(fp, "%s\n", n);
		}
		fclose(fp);
	}
}
#endif

//-------------------------------------------------------------------------------------------------
static void drawFramerateBar()
{
	static DWORD prevTime = timeGetTime();
	DWORD now = timeGetTime();
	Real percTime = (1000.0f / (now - prevTime) ) / (1000.0f / TheGlobalData->m_framesPerSecondLimit);

	if (percTime > 1.0f)
		percTime = 1.0f;
	else if (percTime < 0.0f)
		percTime = 0.0f;
	Int width = REAL_TO_INT(percTime * TheDisplay->getWidth());
	UnsignedInt colorToUse = GameMakeColor( REAL_TO_UNSIGNEDBYTE((1.0f - percTime) * 255),
																					REAL_TO_UNSIGNEDBYTE(percTime * 255),
																					0,
																					0x7F);

	TheDisplay->drawFillRect(1, 1, width, 15, colorToUse);
	prevTime = now;
}
