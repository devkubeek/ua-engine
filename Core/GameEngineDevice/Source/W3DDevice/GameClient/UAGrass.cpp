// UA build: grass tufts and flowers around the camera, see UAGrass.h.
// Every tuft comes from a hash of its terrain cell, so it stays in place without being stored anywhere.
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "W3DDevice/GameClient/UAGrass.h"
#include "W3DDevice/GameClient/UARuts.h"
#include "Common/UASpike.h"
#include <vector>
#include "Common/MapObject.h"
#include "GameClient/UASettings.h"
#include "GameClient/TerrainRoads.h"
#include "Common/FileSystem.h"
#include "Common/GlobalData.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "Common/GameUtility.h"
#include "GameClient/UAWeather.h"
#include "GameClient/UAMood.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "WW3D2/assetmgr.h"
#include "WW3D2/camera.h"
#include "WW3D2/dx8indexbuffer.h"
#include "WW3D2/dx8vertexbuffer.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/Renderer.h"
#include "WW3D2/shader.h"
#include "WW3D2/texture.h"
#include "WW3D2/vertmaterial.h"
#include "WW3D2/ww3d.h"
#include "W3DDevice/GameClient/W3DShroud.h"

namespace
{
const int MAX_TUFTS = 10000;						// 4 vertices and 6 indices each: the index buffer takes at most 65535 indices
const int PER_CELL = 6;
// pictures in UAGrass.tga: 4 across, 2 down
const float MAX_RADIUS = 520.0f;				// world units (a cell is 10)
const float FADE_HEIGHT = 900.0f;				// the camera this high above the ground: tufts would be single pixels

#define SC_GRASS ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_DISABLE, ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_SRC_ALPHA, \
	ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_ENABLE, \
	ShaderClass::ALPHATEST_ENABLE, ShaderClass::CULL_MODE_DISABLE, ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )
ShaderClass grassShader(SC_GRASS);
// The light of the picture is worked out from its depth, and blades thinner than a pixel got light of their own there: orange and black dots
// that jumped as the camera moved. So grass writes no depth and has the light and the shadows of the ground it grows on. What it had of
// volume from its own depth is in the colours now: darker than the ground, and the feet melt into it instead of ending in a line.
const float TOPS = 0.95f, FEET = 0.22f;				// light tips over dark feet, so that single blades show
const float OLIVE[3] = {0.74f, 0.86f, 0.80f};		// cooler and greener than the ground they stand on
const float SHARPER = -0.5f;						// mip levels
const unsigned FAINT = 0x18;						// alpha below this is not drawn: soft tips

DX8VertexBufferClass *vertices = nullptr;
DX8IndexBufferClass *indices = nullptr;
TextureClass *texture = nullptr;
VertexMaterialClass *material = nullptr;
int state = 0;										// 0 not tried, 1 ready, -1 off

/// how thick, 0 to 1, for slower computers: the setting of the player, or UA_GRASS=0..100 for a test
float grassAmount()
{
	static const char *const s_test = getenv("UA_GRASS");
	const int percent = s_test ? atoi(s_test) : UASettings_grassAmount();
	return percent <= 0 ? 0.0f : percent >= 100 ? 1.0f : percent / 100.0f;
}

// Four waves move a tuft. Each is sin(time + place): the sine and cosine of the place are worked out once per tuft,
// those of the time once per picture, so that a tuft takes a few multiplications and no sine of its own.
enum { WAVE_MEADOW, WAVE_SELF, WAVE_GUST, WAVE_TREMBLE, WAVES };
struct Wave { float s, c; };
inline Wave waveAt(double angle) { const Wave w = {(float)sin(angle), (float)cos(angle)}; return w; }
inline float swing(const Wave &time, const Wave &place) { return time.s * place.c + time.c * place.s; }

// where units stand the grass lies down: a coarse map around the camera, filled again every frame
const int TRAMPLE = 128;
const float TRAMPLE_CELL = 8.0f;
unsigned char trample[TRAMPLE][TRAMPLE];			// 1 trodden down, 2 under a building
float trampleX = 0.0f, trampleY = 0.0f;

// The same as it is drawn: the grass lies down and gets up in a moment, never from one picture to the next.
// By cells of the world, wrapped round, so that a moving camera changes nothing.
struct Bent { int x, y; float flat, gone; };
Bent bent[TRAMPLE][TRAMPLE];

struct Tuft { float x, y, z, size, rank; Wave place[WAVES]; float r, g, b; unsigned char kind, reed; };
Tuft sheets[2][MAX_TUFTS];
Tuft *tufts = sheets[0];					// what is drawn
int count = 0;
float thick = 0.0f;						// tufts for a cell in this list

// A new list is made a few rows in every picture while the last one is still drawn: all at once it is a visible jerk.
struct Making { Tuft *tufts; int count, row, cells, mx, my; float density, thick; bool busy; };
Making making = {sheets[1], 0, 0, 0, 0, 0, 0.0f, 0.0f, false};
float shown = 0.0f;						// how thick it is drawn: follows the thickness of the list slowly
float covered = 0.55f;						// how much of the ground the clumps cover; grows where they fill the buffer
std::vector<unsigned int> tints;			// per map cell: the softened colour of the ground, 0 not asked yet
int builtX = 0x7fffffff, builtY = 0, builtRadius = 0;
unsigned int builtTime = 0;
const WorldHeightMap *builtMap = nullptr;

unsigned int hash(unsigned int a, unsigned int b, unsigned int c)
{
	unsigned int h = a * 374761393u + b * 668265263u + c * 2147483647u;
	h = (h ^ (h >> 13)) * 1274126177u;
	return h ^ (h >> 16);
}

/// soft noise 0..1 over the world, lumps of about the given size
float lumps(float x, float y, float size, unsigned int salt)
{
	x /= size; y /= size;
	const float fx = floorf(x), fy = floorf(y);
	const int ix = (int)fx, iy = (int)fy;
	float u = x - fx, v = y - fy;
	u = u * u * (3.0f - 2.0f * u); v = v * v * (3.0f - 2.0f * v);
	const float a = (hash(ix, iy, salt) & 1023) / 1023.0f, b = (hash(ix + 1, iy, salt) & 1023) / 1023.0f;
	const float c = (hash(ix, iy + 1, salt) & 1023) / 1023.0f, d = (hash(ix + 1, iy + 1, salt) & 1023) / 1023.0f;
	return (a + (b - a) * u) * (1.0f - v) + (c + (d - c) * u) * v;
}

/// Where the grass stands high: clumps inside larger meadows, with short turf between them.
float meadow(float x, float y)
{
	return lumps(x, y, 75.0f, 3) * 0.5f + lumps(x, y, 24.0f, 5) * 0.5f;
}

bool init()
{
	if (!TheFileSystem->doesFileExist("Art/Textures/UAGrass.tga"))
		return false;
	texture = WW3DAssetManager::Get_Instance()->Get_Texture("UAGrass.tga", MIP_LEVELS_3);
	vertices = NEW_REF(DX8VertexBufferClass, (DX8_FVF_XYZDUV1, MAX_TUFTS * 4, DX8VertexBufferClass::USAGE_DYNAMIC));
	indices = NEW_REF(DX8IndexBufferClass, (MAX_TUFTS * 6));
	material = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
	DX8IndexBufferClass::WriteLockClass lock(indices);
	unsigned short *ib = lock.Get_Index_Array();
	for (int i = 0; i < MAX_TUFTS; i++)
	{
		const unsigned short v = (unsigned short)(i * 4);
		*ib++ = v; *ib++ = v + 1; *ib++ = v + 2;
		*ib++ = v; *ib++ = v + 2; *ib++ = v + 3;
	}
	return texture != nullptr;
}

enum { BARE = 1, THICK, EDGE, SHORE, VERGE };	// BARE is dry dirt; EDGE is dirt beside grass; 1 to the grass kind below
enum { GRASS = 7 };

std::vector<signed char> known;		// per map cell: the ground does not change during a match
WorldHeightMap *surveyed = nullptr;
std::vector<unsigned char> paved;	// per map cell: 1 a road runs here, 2 beside a road

/// Roads lie over the ground as their own strips, so the ground below still says "grass".
void findRoads(WorldHeightMap *map)
{
	const int w = map->getXExtent(), h = map->getYExtent(), border = map->getBorderSizeInline();
	paved.assign(w * h, 0);
	for (MapObject *a = MapObject::getFirstMapObject(); a; a = a->getNext())
	{
		MapObject *b = a->getNext();
		if (!a->getFlag(FLAG_ROAD_POINT1) || !b || !b->getFlag(FLAG_ROAD_POINT2))
			continue;
		TerrainRoadType *road = TheTerrainRoads ? TheTerrainRoads->findRoad(a->getName()) : nullptr;
		const float half = road ? road->getRoadWidth() * road->getRoadWidthInTexture() * 0.5f : 15.0f;
		const float ax = a->getLocation()->x, ay = a->getLocation()->y;
		const float ex = b->getLocation()->x - ax, ey = b->getLocation()->y - ay;
		const float length = ex * ex + ey * ey;
		const float reach = half + 14.0f;
		const float left = ax + (ex < 0.0f ? ex : 0.0f) - reach, right = ax + (ex > 0.0f ? ex : 0.0f) + reach;
		const float low = ay + (ey < 0.0f ? ey : 0.0f) - reach, high = ay + (ey > 0.0f ? ey : 0.0f) + reach;
		for (int iy = (int)floorf(low / MAP_XY_FACTOR); iy <= (int)floorf(high / MAP_XY_FACTOR); iy++)
		{
			for (int ix = (int)floorf(left / MAP_XY_FACTOR); ix <= (int)floorf(right / MAP_XY_FACTOR); ix++)
			{
				if (ix + border < 0 || iy + border < 0 || ix + border >= w || iy + border >= h)
					continue;
				const float px = (ix + 0.5f) * MAP_XY_FACTOR - ax, py = (iy + 0.5f) * MAP_XY_FACTOR - ay;
				float t = length > 0.0f ? (px * ex + py * ey) / length : 0.0f;
				t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
				const float away = sqrtf((px - ex * t) * (px - ex * t) + (py - ey * t) * (py - ey * t));
				unsigned char &cell = paved[(iy + border) * w + ix + border];
				if (away < half + 3.0f)
					cell = 1;
				else if (away < reach && cell == 0)
					cell = 2;
			}
		}
	}
}

/// 0 nothing grows here; reads the map, so ask through growth() which remembers the answer
int survey(WorldHeightMap *map, int ix, int iy)
{
	const int border = map->getBorderSizeInline();
	if (ix < border + 1 || iy < border + 1 || ix >= map->getXExtent() - border - 2 || iy >= map->getYExtent() - border - 2)
		return 0;
	const unsigned char road = paved[iy * map->getXExtent() + ix];
	if (road == 1)
		return 0;
	const float x = (ix - border + 0.5f) * MAP_XY_FACTOR, y = (iy - border + 0.5f) * MAP_XY_FACTOR;
	const AsciiString name = map->getTerrainNameAt(x, y);
	if (strncmp(name.str(), "UAR", 3) != 0 || strstr(name.str(), "Asphalt") || strstr(name.str(), "Concrete"))
		return 0;
	if (map->getCliffState(ix, iy) || TheTerrainLogic->isUnderwater(x, y))
		return 0;
	// reeds: dry ground with water a cell or two away and not far below
	static const int around[8][2] = {{2, 0}, {-2, 0}, {0, 2}, {0, -2}, {1, 1}, {-1, 1}, {1, -1}, {-1, -1}};
	const float ground = TheTerrainRenderObject->getHeightMapHeight(x, y, nullptr);
	for (int i = 0; i < 8; i++)
	{
		Real level = 0.0f;
		if (TheTerrainLogic->isUnderwater(x + around[i][0] * MAP_XY_FACTOR, y + around[i][1] * MAP_XY_FACTOR, &level) && ground < level + 5.0f)
			return SHORE;
	}
	const bool dirt = strstr(name.str(), "Dirt") != nullptr;
	if (!dirt && strstr(name.str(), "Grass") == nullptr)
		return 0;
	// not up to the edge of a road or a pavement: the neighbours have to be grass or earth too
	static const int side[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
	bool beside = false;
	for (int i = 0; i < 4; i++)
	{
		const AsciiString next = map->getTerrainNameAt(x + side[i][0] * MAP_XY_FACTOR, y + side[i][1] * MAP_XY_FACTOR);
		const bool grass = strstr(next.str(), "Grass") != nullptr;
		if (!grass && strstr(next.str(), "Dirt") == nullptr)
			return 0;
		beside = beside || grass;
	}
	if (road == 2)
		return VERGE;
	// tufts that spill onto the earth hide the square steps between grass and dirt
	if (dirt)
		return beside ? EDGE : BARE;
	return strstr(name.str(), "26") || strstr(name.str(), "13") ? THICK : GRASS;
}

int growth(WorldHeightMap *map, int ix, int iy)
{
	const int w = map->getXExtent(), h = map->getYExtent();
	if (ix < 0 || iy < 0 || ix >= w || iy >= h)
		return 0;
	if (map != surveyed || (int)known.size() != w * h)
	{
		surveyed = map;
		known.assign(w * h, -1);
		tints.assign(w * h, 0);
		findRoads(map);
	}
	signed char &k = known[iy * w + ix];
	if (k < 0)
		k = (signed char)survey(map, ix, iy);
	return k;
}

// Only what the player already sees may bend the grass: a stealthed or hidden unit must not leave a trace.
void tread(float cx, float cy)
{
	// every drawable of the match is asked, so not more often than the game moves them, unless the view jumps
	static UnsignedInt s_frame = 0xffffffffu;
	const float left = floorf(cx / TRAMPLE_CELL - TRAMPLE * 0.5f) * TRAMPLE_CELL, low = floorf(cy / TRAMPLE_CELL - TRAMPLE * 0.5f) * TRAMPLE_CELL;
	if (s_frame == TheGameLogic->getFrame() && fabsf(left - trampleX) < 64.0f && fabsf(low - trampleY) < 64.0f)
		return;
	s_frame = TheGameLogic->getFrame();
	memset(trample, 0, sizeof(trample));
	trampleX = left;
	trampleY = low;
	for (Drawable *d = TheGameClient->firstDrawable(); d; d = d->getNextDrawable())
	{
		const Coord3D *at = d->getPosition();
		const float fx = (at->x - trampleX) / TRAMPLE_CELL, fy = (at->y - trampleY) / TRAMPLE_CELL;
		if (fx < 1.0f || fy < 1.0f || fx >= TRAMPLE - 2 || fy >= TRAMPLE - 2)
			continue;
		// a house that hangs at the mouse and looks for its place is no thing of the match: the grass stays
		if (!d->getObject())
			continue;
		if (d->isKindOf(KINDOF_STRUCTURE) && !d->isDrawableEffectivelyHidden() && !d->getFullyObscuredByShroud())
		{
			// no grass through floors and slabs
			const GeometryInfo &shape = d->getDrawableGeometryInfo();
			const bool box = shape.getGeomType() == GEOMETRY_BOX;
			const float major = shape.getMajorRadius(), minor = box ? shape.getMinorRadius() : major;
			const float c = cosf(d->getOrientation()), n = sinf(d->getOrientation());
			const int span = (int)((major > minor ? major : minor) * 1.42f / TRAMPLE_CELL) + 1;
			for (int y = -span; y <= span; y++)
			{
				for (int x = -span; x <= span; x++)
				{
					const int tx = (int)fx + x, ty = (int)fy + y;
					if (tx < 0 || ty < 0 || tx >= TRAMPLE || ty >= TRAMPLE)
						continue;
					const float wx = trampleX + (tx + 0.5f) * TRAMPLE_CELL - at->x, wy = trampleY + (ty + 0.5f) * TRAMPLE_CELL - at->y;
					const float u = wx * c + wy * n, v = wy * c - wx * n;
					if (box ? fabsf(u) < major && fabsf(v) < minor : u * u + v * v < major * major)
						trample[ty][tx] = 2;
				}
			}
			continue;
		}
		const Bool vehicle = d->isKindOf(KINDOF_VEHICLE);
		if ((!vehicle && !d->isKindOf(KINDOF_INFANTRY)) || d->isDrawableEffectivelyHidden() || d->getFullyObscuredByShroud())
			continue;
		const Object *obj = d->getObject();
		if (!obj || obj->testStatus(OBJECT_STATUS_STEALTHED) || obj->isAboveTerrain())
			continue;
		const float r = (vehicle ? 11.0f : 4.5f) / TRAMPLE_CELL;
		for (int y = (int)(fy - r); y <= (int)(fy + r); y++)
			for (int x = (int)(fx - r); x <= (int)(fx + r); x++)
				if ((x + 0.5f - fx) * (x + 0.5f - fx) + (y + 0.5f - fy) * (y + 0.5f - fy) <= r * r + 0.4f)
					trample[y][x] |= 1;
	}
}

/// what is drawn follows what is so
void bend(unsigned int now)
{
	static unsigned int s_then = 0;
	const float past = now - s_then < 200u ? (float)(now - s_then) : 200.0f;
	s_then = now;
	const float down = 1.0f - expf(-past / 70.0f), up = 1.0f - expf(-past / 350.0f);
	const int left = (int)floorf(trampleX / TRAMPLE_CELL + 0.5f), low = (int)floorf(trampleY / TRAMPLE_CELL + 0.5f);
	for (int y = 0; y < TRAMPLE; y++)
	{
		for (int x = 0; x < TRAMPLE; x++)
		{
			const int wx = left + x, wy = low + y;
			const float flat = trample[y][x] & 1 ? 1.0f : 0.0f, gone = trample[y][x] & 2 ? 1.0f : 0.0f;
			Bent &b = bent[wy & (TRAMPLE - 1)][wx & (TRAMPLE - 1)];
			if (b.x != wx || b.y != wy)
			{
				b.x = wx; b.y = wy; b.flat = flat; b.gone = gone;
				continue;
			}
			b.flat += (flat - b.flat) * (flat > b.flat ? down : up);
			b.gone += (gone - b.gone) * (gone > b.gone ? down : up);
		}
	}
}

void beginRebuild(float cx, float cy, int radius)
{
	making.cells = (int)(radius / MAP_XY_FACTOR);
	making.mx = (int)floorf(cx / MAP_XY_FACTOR);
	making.my = (int)floorf(cy / MAP_XY_FACTOR);
	const float area = 3.14159f * making.cells * making.cells;
	const float want = MAX_TUFTS / (area * covered);
	making.density = (want < PER_CELL ? want : (float)PER_CELL) * grassAmount();
	making.thick = making.density;
	// what is still drawn stays in the list until it has shrunk away
	if (making.density < shown)
		making.density = shown;
	making.count = 0;
	making.row = -making.cells;
	making.busy = true;
}

/// Looks at about so many cells, then the next picture goes on. The finished list takes the place of the old one.
void goOnRebuild(WorldHeightMap *map, int budget)
{
	const int border = map->getBorderSizeInline();
	const int player = rts::getObservedOrLocalPlayerIndex_Safe();
	const int cells = making.cells, mx = making.mx, my = making.my;
	const float density = making.density;
	Tuft *const tufts = making.tufts;
	int &count = making.count;
	for (int &dy = making.row; dy <= cells && count < MAX_TUFTS; dy++)
	{
		if (budget <= 0)
			return;
		budget -= (int)(2.0f * sqrtf((float)(cells * cells - dy * dy))) + 1;
		for (int dx = -cells; dx <= cells && count < MAX_TUFTS; dx++)
		{
			if (dx * dx + dy * dy > cells * cells)
				continue;
			const int gx = mx + dx, gy = my + dy;
			const int kind = growth(map, gx + border, gy + border);
			if (!kind)
				continue;
			Coord3D mid;
			mid.x = (gx + 0.5f) * MAP_XY_FACTOR;
			mid.y = (gy + 0.5f) * MAP_XY_FACTOR;
			mid.z = 0.0f;
			// nothing on black ground, but what lies next to the light is ready before the light comes
			static const float round[5][2] = {{0, 0}, {80, 0}, {-80, 0}, {0, 80}, {0, -80}};
			bool dark = true;
			for (int n = 0; n < 5 && dark; n++)
			{
				Coord3D near_ = mid;
				near_.x += round[n][0];
				near_.y += round[n][1];
				dark = ThePartitionManager->getShroudStatusForPlayer(player, &near_) == CELLSHROUD_SHROUDED;
			}
			if (dark)
				continue;
			// how high the clumps must reach to grow here, and how full they are
			const float cut = kind == THICK ? 0.27f : kind == SHORE ? 0.28f : kind == VERGE ? 0.32f : kind == GRASS ? 0.37f : kind == EDGE ? 0.45f : 0.62f;
			// the tufts take the colour of the ground they stand on, softened over the neighbours
			float tint[3] = {0.0f, 0.0f, 0.0f};
			unsigned int &known = tints[(gy + border) * map->getXExtent() + gx + border];
			static const int spot[5][2] = {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}};
			for (int n = 0; n < 5 && !known; n++)
			{
				RGBColor ground;
				map->getTerrainColorAt(mid.x + spot[n][0] * MAP_XY_FACTOR, mid.y + spot[n][1] * MAP_XY_FACTOR, &ground);
				const float part = n ? 0.15f : 0.4f;
				tint[0] += ground.red * part; tint[1] += ground.green * part; tint[2] += ground.blue * part;
			}
			if (!known)
			{
				known = 0xc0000000u;
				for (int n = 0; n < 3; n++)
					known |= (unsigned int)((tint[n] < 0.0f ? 0.0f : tint[n] > 1.0f ? 1.0f : tint[n]) * 1023.0f + 0.5f) << (n * 10);
			}
			for (int n = 0; n < 3; n++)
				tint[n] = ((known >> (n * 10)) & 1023) / 1023.0f;
			if (kind == BARE || kind == EDGE)
			{
				// on earth the grass keeps a dry green of its own
				tint[0] = tint[0] * 0.35f + 0.262f; tint[1] = tint[1] * 0.35f + 0.254f; tint[2] = tint[2] * 0.35f + 0.158f;
			}
			for (int i = 0; i < PER_CELL && i < density && count < MAX_TUFTS; i++)
			{
				const unsigned int h = hash(gx, gy, 11 + i), k = hash(gx, gy, 51 + i);
				const float rank = i + (k & 255) / 255.0f;
				if (rank > density)
					continue;
				const float x = (gx + (h & 255) / 255.0f) * MAP_XY_FACTOR, y = (gy + ((h >> 8) & 255) / 255.0f) * MAP_XY_FACTOR;
				const float over = (meadow(x, y) - cut) * 3.0f;
				if (over * (kind == BARE ? 0.5f : 1.0f) < ((k >> 8) & 255) / 255.0f * 0.8f)
					continue;
				const float rise = over > 1.0f ? 1.0f : over;
				Tuft &t = tufts[count++];
				t.rank = rank;
				t.x = x;
				t.y = y;
				t.z = TheTerrainRenderObject->getHeightMapHeight(t.x, t.y, nullptr) - 0.3f;
				t.size = 3.9f + 4.7f * rise + 2.1f * ((h >> 16) & 15) / 15.0f;
				const float phase = ((h >> 20) & 255) / 40.0f;
				t.place[WAVE_MEADOW] = waveAt(x * 0.031f + y * 0.017f);
				t.place[WAVE_SELF] = waveAt(phase);
				t.place[WAVE_GUST] = waveAt(-(x * 0.013f + y * 0.006f));
				t.place[WAVE_TREMBLE] = waveAt(phase * 1.7f);
				// pictures: 0 1 short blades, 2 3 tall grass with seed heads, 4 broad weeds, 5 dry stalks, 6 yellow, 7 white flowers
				const unsigned int pick = (k >> 16) % 100;
				int picture = rise > 0.62f ? 2 + (pick & 1) : pick & 1;
				if (kind == BARE || kind == EDGE)
					picture = pick < 45 ? 5 : pick & 1;
				else if (pick < 9)
					picture = 4;
				else if (pick < 14)
					picture = 5;
				else if (pick < (kind == THICK ? 26u : 19u) && lumps(x, y, 40.0f, 9) > 0.6f)
					picture = lumps(x, y, 90.0f, 13) > 0.5f ? 6 : 7;
				t.kind = (unsigned char)picture;
				t.reed = kind == SHORE && pick < 70;
				if (kind == BARE || kind == EDGE)
					t.size *= 0.72f;
				if (t.reed)
					t.size *= 1.35f;
				// UAGrass.tga is about 0.60 0.62 0.42 on average, whatever the picture
				const float tone = 0.94f + 0.20f * ((h >> 4) & 63) / 63.0f, straw = lumps(x, y, 60.0f, 21);
				t.r = tint[0] / 0.60f * tone * (1.02f + 0.14f * straw);
				t.g = tint[1] / 0.62f * tone * 1.06f;
				t.b = tint[2] / 0.42f * tone * (1.0f - 0.16f * straw);
				if (picture >= 6)
				{
					t.r = t.r * 0.5f + 0.42f; t.g = t.g * 0.5f + 0.42f; t.b = t.b * 0.5f + 0.42f;
				}
			}
		}
	}
	making.busy = false;
	if (count == MAX_TUFTS)
	{
		// too many: the last rows are missing. Thinner next time, and until then the old list stays
		const bool again = covered < 1.0f;
		if (again)
			covered *= 1.12f;
		if (making.density > making.thick)
			shown = making.thick;
		if (::count && (again || making.density > making.thick))
		{
			builtTime = 0;
			return;
		}
	}
	thick = making.thick;
	making.tufts = ::tufts;
	::tufts = tufts;
	::count = count;
}
}

static WorldHeightMap *s_wanted = nullptr;

void UAGrass_want(WorldHeightMap *map)
{
	s_wanted = map;
}

void UAGrass_draw(CameraClass &camera)
{
	WorldHeightMap *const map = s_wanted;
	s_wanted = nullptr;
	if (grassAmount() == 0.0f)
		return;
	if (state == 0)
		state = init() ? 1 : -1;
	if (state < 0 || !map || !TheTerrainRenderObject || !ThePartitionManager || !TheTerrainLogic)
		return;

	const Matrix3D &view = camera.Get_Transform();
	const Vector3 eye = camera.Get_Position();
	const Vector3 right = view.Get_X_Vector();
	const Vector3 forward = -view.Get_Z_Vector();
	const float ground = TheTerrainRenderObject->getHeightMapHeight(eye.X, eye.Y, nullptr);
	const float high = eye.Z - ground;
	if (forward.Z > -0.15f || high > FADE_HEIGHT || high < 1.0f)
		return;
	const float reach = high / -forward.Z;							// to the point in the middle of the screen
	const float cx = eye.X + forward.X * reach, cy = eye.Y + forward.Y * reach;
	float radius = reach * 0.85f;
	radius = radius < 160.0f ? 160.0f : radius > MAX_RADIUS ? MAX_RADIUS : radius;

	// the list is made again when the view moved, and now and then for the fog of war
	const unsigned int now = WW3D::Get_Sync_Time();
	const int kx = (int)floorf(cx / 40.0f), ky = (int)floorf(cy / 40.0f), kr = (int)(radius / 40.0f);
	const float far_ = sqrtf(((float)kx - builtX) * ((float)kx - builtX) + ((float)ky - builtY) * ((float)ky - builtY)) * 40.0f;
	const bool jumped = map != builtMap || far_ > radius * 0.6f;
	if (jumped || (!making.busy && (kx != builtX || ky != builtY || kr != builtRadius || now - builtTime > 500)))
	{
		builtX = kx; builtY = ky; builtRadius = kr; builtMap = map; builtTime = now;
		beginRebuild((kx + 0.5f) * 40.0f, (ky + 0.5f) * 40.0f, (kr + 1) * 40);
	}
	if (making.busy)
	{
		UASpike spike("grass");
		goOnRebuild(map, jumped ? 0x7fffffff : 1800);
	}
	if (!count)
		return;

	// the light of the day, as the ground gets it
	const GlobalData::TerrainLighting &sun = TheGlobalData->m_terrainLighting[TheGlobalData->m_timeOfDay][0];
	float light[3] = {sun.ambient.red + sun.diffuse.red * 0.75f, sun.ambient.green + sun.diffuse.green * 0.75f, sun.ambient.blue + sun.diffuse.blue * 0.75f};
	for (int i = 0; i < 3; i++)
		light[i] = light[i] < 0.0f ? 0.0f : light[i] > 1.0f ? 1.0f : light[i];

	static const bool s_still = getenv("UA_STILL") != nullptr;		// for a test: no wind, so that what still flickers is seen
	const double seconds = s_still ? 0.0 : now * 0.001;
	const Wave time[WAVES] = {waveAt(seconds * 1.7), waveAt(seconds * 4.3), waveAt(seconds * 2.6), waveAt(seconds * 9.0)};
	// the wind rises when clouds come, before the rain, and drops as it falls
	UAMood mood;
	UAWeather_mood(&mood);
	const float gusty = mood.cloudy * (1.0f - 0.5f * mood.rain) * (1.0f - mood.fog);
	tread(cx, cy);
	bend(now);
	static unsigned int s_shownThen = 0;
	if (jumped || shown <= 0.0f)
		shown = thick;
	else
		shown += (thick - shown) * (1.0f - expf(-(float)(now - s_shownThen < 200u ? now - s_shownThen : 200u) / 400.0f));
	s_shownThen = now;
	if (fabsf(thick - shown) < 0.02f)
		shown = thick;
	const float rx = right.X, ry = right.Y;
	W3DShroud *const fog = TheTerrainRenderObject->getShroud();
	const FrustumClass &seen = camera.Get_Frustum();
	const bool cull = UALook_on(UALOOK_CULL);
	int drawn = 0;
	{
		DX8VertexBufferClass::WriteLockClass lock(vertices, D3DLOCK_DISCARD);
		VertexFormatXYZDUV1 *v = (VertexFormatXYZDUV1 *)lock.Get_Vertex_Array();
		// the list goes by rows to the north: the nearer tufts last, over those behind them
		const bool north = forward.Y > 0.0f;
		for (int n = 0; n < count; n++)
		{
			const Tuft &t = tufts[north ? count - 1 - n : n];
			// a tuft with its lean stays within three times its size; the sides of the view only, not near and far
			const Vector3 at(t.x, t.y, t.z);
			bool out = false;
			for (int side = 1; side < 5 && cull && !out; side++)
				out = Vector3::Dot_Product(at, seen.Planes[side].N) - seen.Planes[side].D > t.size * 3.0f + 3.0f;
			if (out)
				continue;
			drawn++;
			// gusts run over the meadow, every tuft also trembles a little on its own
			const float push = 0.5f + 0.5f * swing(time[WAVE_GUST], t.place[WAVE_GUST]);		// short, then a pause
			const float wind = swing(time[WAVE_MEADOW], t.place[WAVE_MEADOW]) * 0.55f + swing(time[WAVE_SELF], t.place[WAVE_SELF]) * 0.15f
				+ gusty * (0.45f + 1.35f * push * push * push + swing(time[WAVE_TREMBLE], t.place[WAVE_TREMBLE]) * 0.22f);
			const int sx = (int)((t.x - trampleX) / TRAMPLE_CELL), sy = (int)((t.y - trampleY) / TRAMPLE_CELL);
			const Bent *const under = sx >= 0 && sy >= 0 && sx < TRAMPLE && sy < TRAMPLE
				? &bent[(int)floorf(t.y / TRAMPLE_CELL) & (TRAMPLE - 1)][(int)floorf(t.x / TRAMPLE_CELL) & (TRAMPLE - 1)] : nullptr;
			const float tall = t.reed ? 1.5f : 1.0f, high_ = under ? tall + (0.28f - tall) * under->flat : tall;
			// the last tufts before the edge of the round are smaller, so nothing pops up while the view moves
			float grown = (radius - sqrtf((t.x - cx) * (t.x - cx) + (t.y - cy) * (t.y - cy))) / 60.0f;
			grown = UARuts_at(t.x, t.y) || grown < 0.0f ? 0.0f : grown > 1.0f ? 1.0f : grown;
			if (under)
				grown *= 1.0f - under->gone;
			const float room = (shown - t.rank) * 5.0f + 1.0f;
			grown *= room < 0.0f ? 0.0f : room > 1.0f ? 1.0f : room;
			const float w = t.size * grown * (t.reed ? 0.45f : 0.70f), h = t.size * grown * high_;
			const float lx = wind * 0.9f - forward.X * h * 0.25f, ly = wind * 0.45f - forward.Y * h * 0.25f;
			// the same fog as on the ground, in the half-light a little darker
			const float lit = fog ? fog->getDrawnLevel(t.x, t.y) / 255.0f : 1.0f, dim = lit * (0.8f + 0.2f * lit) * TOPS;
			const float r = light[0] * dim * OLIVE[0] * t.r * (t.reed ? 1.12f : 1.0f), g = light[1] * dim * OLIVE[1] * t.g, b = light[2] * dim * OLIVE[2] * t.b * (t.reed ? 0.8f : 1.0f);
			const unsigned top = 0xff000000u | ((unsigned)(r > 1.0f ? 255 : r * 255) << 16) | ((unsigned)(g > 1.0f ? 255 : g * 255) << 8) | (unsigned)(b > 1.0f ? 255 : b * 255);
			const float low = FEET / TOPS;
			// the foot fades into the ground: no alpha there, all of it from the half of the height (MODULATE2X below)
			const unsigned foot = (unsigned)((top >> 16 & 255) * low) << 16 | (unsigned)((top >> 8 & 255) * low) << 8 | (unsigned)((top & 255) * low);
			const float u0 = (t.kind & 3) * 0.25f + 0.004f, u1 = u0 + 0.242f;
			const float v0 = (t.kind >> 2) * 0.5f + 0.004f, v1 = v0 + 0.492f;
			v[0].x = t.x - rx * w;      v[0].y = t.y - ry * w;      v[0].z = t.z;     v[0].diffuse = foot; v[0].u1 = u0; v[0].v1 = v1;
			v[1].x = t.x + rx * w;      v[1].y = t.y + ry * w;      v[1].z = t.z;     v[1].diffuse = foot; v[1].u1 = u1; v[1].v1 = v1;
			v[2].x = t.x + rx * w + lx; v[2].y = t.y + ry * w + ly; v[2].z = t.z + h; v[2].diffuse = top;  v[2].u1 = u1; v[2].v1 = v0;
			v[3].x = t.x - rx * w + lx; v[3].y = t.y - ry * w + ly; v[3].z = t.z + h; v[3].diffuse = top;  v[3].u1 = u0; v[3].v1 = v0;
			v += 4;
		}
	}

	if (!drawn)
		return;
	ShaderClass::Invalidate();
	Renderer::Set_Transform(RenderTransform_World, Matrix3D(true));
	Renderer::Set_Material(material);
	Renderer::Set_Shader(grassShader);
	Renderer::Set_Texture(0, texture);
	Renderer::Set_Texture(1, nullptr);
	Renderer::Set_Index_Buffer(indices, 0);
	Renderer::Set_Vertex_Buffer(vertices);
	Renderer::Apply_Render_State_Changes();			// (sets the limit of the alpha to its own)
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHAREF, FAINT);
	DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE2X);
	DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_MIPMAPLODBIAS, *(const DWORD *)&SHARPER);
	Renderer::Draw_Triangles(0, drawn * 2, 0, drawn * 4);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHAREF, 0x60);
	DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
	DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_MIPMAPLODBIAS, 0);
	Renderer::Set_Texture(0, nullptr);
	ShaderClass::Invalidate();
}

void UAGrass_release()
{
	REF_PTR_RELEASE(vertices);
	REF_PTR_RELEASE(indices);
	REF_PTR_RELEASE(texture);
	REF_PTR_RELEASE(material);
	state = 0;
	builtMap = nullptr;
	surveyed = nullptr;
	making.busy = false;
	count = 0;
}
