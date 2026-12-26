// UA build: the small field of the screen "Armies", see GameClient/UADiorama.h.
//
// The sky and the far trees are the pictures of the main screen, tinted by the weather. The ground, the grass and the machine are a
// scene of their own with their own lights, so nothing of the world of a match is needed or touched.
// The shadow: the models are pressed flat along the light and drawn black on the ground, then the same ground is drawn once more
// over them, half clear. So the shadow is even, however many parts lie on each other.

#include "W3DDevice/GameClient/UADiorama.h"

#include "Common/AudioEventInfo.h"
#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/Image.h"
#include "GameClient/UADiorama.h"
#include "Common/FileSystem.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UASkin.h"
#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "W3DDevice/GameClient/UAHall.h"
#include "W3DDevice/GameClient/UAMetal.h"
#include "W3DDevice/GameClient/UAPaint.h"
#include "W3DDevice/GameClient/Module/W3DDependencyModelDraw.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DPostProcess.h"
#include "WW3D2/hlod.h"
#include "WW3D2/camera.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/dynamesh.h"
#include "WW3D2/hanim.h"
#include "WW3D2/light.h"
#include "WW3D2/matinfo.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/Renderer.h"
#include "WW3D2/rendobj.h"
#include "WW3D2/scene.h"
#include "WW3D2/shader.h"
#include "WW3D2/texture.h"
#include "WW3D2/vertmaterial.h"
#include "WW3D2/ww3d.h"
#include "GameLogic/Module/OverlordContain.h"

#include <algorithm>
#include <chrono>
#include <future>
#include <map>
#include <memory>
#include <unordered_map>
#include <ctype.h>
#include <math.h>
#include <string>
#include <string.h>
#include <vector>

namespace
{
	struct Rgb { Real r, g, b; };
	struct Mood
	{
		Rgb above, horizon;			// the sky, where the picture of the sky is not used
		Real picture;
		Rgb trees;					// the far trees are multiplied by it
		Real veil;					// air between the trees and us, in the colour of the horizon
		Rgb ambient, sun, back;		// lights of the models
		Real height, side;			// of the sun, degrees
		Rgb ground;					// the ground and the grass are multiplied by it
		Real shade;					// how much light a shadow leaves, 1 = no shadow
		Real reach;					// from here on the ground goes over into the air
	};
	const Mood MOODS[UADIO_COUNT] =
	{
		{ { 0.33f, 0.50f, 0.66f }, { 0.76f, 0.82f, 0.84f }, 0.0f, { 0.78f, 0.90f, 0.90f }, 0.24f, { 0.46f, 0.49f, 0.54f }, { 1.05f, 0.98f, 0.86f }, { 0.20f, 0.25f, 0.32f }, 47.0f, 35.0f, { 1.0f, 1.0f, 0.96f }, 0.46f, 330.0f },
		{ { 0.52f, 0.48f, 0.50f }, { 0.89f, 0.80f, 0.60f }, 1.0f, { 1.0f, 0.96f, 0.92f }, 0.10f, { 0.37f, 0.33f, 0.36f }, { 1.30f, 0.86f, 0.46f }, { 0.22f, 0.22f, 0.32f }, 16.0f, 62.0f, { 0.98f, 0.80f, 0.60f }, 0.46f, 300.0f },
		{ { 0.020f, 0.035f, 0.070f }, { 0.085f, 0.115f, 0.165f }, 0.0f, { 0.085f, 0.115f, 0.16f }, 0.28f, { 0.23f, 0.29f, 0.40f }, { 0.52f, 0.64f, 0.88f }, { 0.60f, 0.38f, 0.18f }, 42.0f, -40.0f, { 0.46f, 0.55f, 0.70f }, 0.50f, 260.0f },
		{ { 0.30f, 0.34f, 0.38f }, { 0.52f, 0.56f, 0.58f }, 0.0f, { 0.46f, 0.53f, 0.55f }, 0.42f, { 0.44f, 0.48f, 0.53f }, { 0.34f, 0.36f, 0.38f }, { 0.16f, 0.19f, 0.22f }, 60.0f, 20.0f, { 0.56f, 0.60f, 0.60f }, 0.74f, 230.0f },
		{ { 0.66f, 0.68f, 0.69f }, { 0.74f, 0.75f, 0.74f }, 0.0f, { 0.70f, 0.73f, 0.72f }, 0.80f, { 0.56f, 0.58f, 0.60f }, { 0.36f, 0.35f, 0.33f }, { 0.16f, 0.17f, 0.18f }, 55.0f, 35.0f, { 0.84f, 0.86f, 0.84f }, 0.78f, 120.0f },
	};

	struct Part { RenderObjClass *model; Matrix3D at; };
	std::vector<Part> s_parts, s_props;
	enum { TILES = 4 };
	struct Nozzle { Vector3 at; Real wide; };	// its end and half its width, on the machine
	enum LampKind { LAMP_FRONT, LAMP_REAR, LAMP_LEFT, LAMP_RIGHT, LAMP_TAIL };		// the last three: what every aircraft carries
	struct Lamp { Vector3 at, way; LampKind kind; };
	struct Shown { std::vector<Part> parts; std::vector<Nozzle> nozzles; std::vector<Lamp> lamps; const ThingTemplate *thing = nullptr; Int color = 0, look = 0, gear = 0; Real size = 0.0f, low = 0.0f, middle = 0.0f, tail = 0.0f, tip = 0.0f, flank = 0.0f, tall = 0.0f; DynamicMeshClass *contact = nullptr; };
	Shown s_tiles[TILES];						// the small ones, see drawTile
	std::vector<Part> s_gearNext;				// things of the soldier that are being read while he still wears the old ones
	Shown s_man, s_manNext;						// the soldier at the machine, and the one who is being read
	Real s_manSince = 0.0f, s_near = 0.0f;		// near: how far the camera has gone from the machine to him
	Real s_tail = 0.0f, s_tip = 0.0f, s_flank = 0.0f;	// the ends of the machine with its gun, and how far its right side is from the middle where somebody leans at it
	Real s_tall = 0.0f;							// of a man, by his bones
	/// half the height of what is seen of the hall at one unit away; on a very wide display less, the picture ends at the sides
	const Real HALL_WIDE = 0.2607f * 16.0f / 9.0f * 1.235f;
	Real hallTall() { return min(0.2868f, HALL_WIDE * TheDisplay->getHeight() / TheDisplay->getWidth()); }
	const Real ASIDE = 5.5f;			// the machine stands a little right of the middle of the hall, in the middle of what is free
	const Real FREE = 0.17f;			// everything written stands at the left: the machine is so much of half the screen right of the middle
	const Real TANK_WIDE = 3.6f, LEAN_AT = 2.65f;	// metres: a main tank with its skirts, and where somebody leans, from its rear end
	/// one metre on the machine: tanks of the match have several sizes, but every main tank is nearly as wide as the others
	Real metre() { return s_flank > 0.0f ? 2.0f * s_flank / TANK_WIDE : 4.6f; }
	Real s_old = 0.0f, s_oldFor = 1.0f;			// how much of the picture before still lies over this one, 1..0, and the seconds that takes
	Bool s_oldNew = FALSE;						// it was put aside in this very picture
	Bool s_forMan = FALSE;						// what is read now leans at the machine
	Shown s_next;								// is being read while the old one still stands there
	Bool s_nextFlies = FALSE, s_flies = FALSE;
	Bool s_nextHall = FALSE, s_hall = FALSE;		// it stands in the repair hall, see UAHall.h; without either on the field
	Int s_canvasSlow = 0, s_canvasLess = 0;		// see canvasGrow
	Real s_nextSince = 0.0f, s_veil = 1.0f, s_clock = 0.0f, s_canvasClock = 0.0f;		// veil: between the ground and the sky, 1 = nothing is seen
	std::vector<Nozzle> s_nozzles;
	std::vector<Lamp> s_lamps;
	Bool s_big = FALSE;							// large textures are in memory
	Bool s_sky = FALSE;							// pictures of the sky are in memory
	Bool s_built = FALSE;						// a machine was read during this picture: the next one has time
	Vector3 s_flown(0.0f, 0.0f, 0.0f);			// how far the land has moved on below the aircraft
	Real s_last = 0.0f;
	SimpleSceneClass *s_scene = nullptr;		// the models, lit
	SimpleSceneClass *s_dark = nullptr;		// the same without any light
	LightClass *s_sun = nullptr, *s_back = nullptr;
	CameraClass *s_camera = nullptr;
	DynamicMeshClass *s_dirt = nullptr, *s_grass = nullptr, *s_dirtAgain = nullptr, *s_grassAgain = nullptr, *s_blades = nullptr, *s_track = nullptr, *s_trackAgain = nullptr, *s_stones = nullptr;
	DynamicMeshClass *s_contact = nullptr;		// the dark right under the machine

	const ThingTemplate *s_shown = nullptr;
	Int s_look = 0;								// which of its looks, see looksOf
	Int s_color = 0, s_weather = -1, s_weatherBefore = -1;			// -1: the weather comes at once
	Real s_gone = 1.0f;							// how far one weather has gone over into the other
	Bool s_dyed = FALSE;						// the ground has the colours of the weather
	Real s_size = 0.0f, s_low = 0.0f, s_middle = 0.0f, s_reach = 1.0f, s_change = 0.0f, s_wanted = 0.0f;

	Real noise( Int x, Int y )
	{
		UnsignedInt n = (UnsignedInt)x * 374761393u + (UnsignedInt)y * 668265263u;
		n = (n ^ (n >> 13)) * 1274126177u;
		return ((n ^ (n >> 16)) & 0xffff) / 65535.0f;
	}
	Real soft( Real x, Real y )
	{
		const Real fx = floorf(x), fy = floorf(y), u = x - fx, v = y - fy, a = u * u * (3.0f - 2.0f * u), b = v * v * (3.0f - 2.0f * v);
		const Int i = (Int)fx, j = (Int)fy;
		return (noise(i, j) * (1.0f - a) + noise(i + 1, j) * a) * (1.0f - b) + (noise(i, j + 1) * (1.0f - a) + noise(i + 1, j + 1) * a) * b;
	}
	Real frac( Real x ) { return x - floorf(x); }
	Real step( Real lo, Real hi, Real x )
	{
		const Real t = min(1.0f, max(0.0f, (x - lo) / (hi - lo)));
		return t * t * (3.0f - 2.0f * t);
	}

	Real mix( Real a, Real b, Real t ) { return a + (b - a) * t; }
	Rgb mix( const Rgb& a, const Rgb& b, Real t ) { return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t }; }

	Matrix3D times( const Matrix3D& a, const Matrix3D& b )
	{
		Matrix3D made;
		Matrix3D::Multiply(a, b, &made);
		return made;
	}

	void freeMesh( DynamicMeshClass *&mesh ) { REF_PTR_RELEASE(mesh); }

	void freeParts( std::vector<Part>& parts )
	{
		for (Part& p : parts)
			REF_PTR_RELEASE(p.model);
		parts.clear();
	}

	void freeField()
	{
		freeMesh(s_dirt); freeMesh(s_grass); freeMesh(s_dirtAgain); freeMesh(s_grassAgain); freeMesh(s_blades); freeMesh(s_track); freeMesh(s_trackAgain); freeMesh(s_stones);
		freeParts(s_props);
		s_dyed = FALSE;
	}

	/// how much grass grows there: none where the machine stands, and two ruts lead to it
	const Real SCENE = 29.0f;		// half the size of what fills the picture. The camera and the field never change, a machine is made to fit instead
	const Real CLEAR = 37.0f;		// the place without grass

	Real rutAt( Real x ) { return -14.0f * sinf(x * 0.012f); }

	Real grassAt( Real x, Real y )
	{
		const Real far_ = sqrtf(x * x + y * y), n = soft(x * 0.045f + 9.0f, y * 0.045f + 3.0f) * 0.6f + soft(x * 0.13f, y * 0.13f) * 0.4f;
		const Real rut = fabsf(fabsf(y - rutAt(x)) - 7.5f), ruts = 1.0f - 0.85f * (1.0f - step(1.5f, 5.5f, rut)) * step(-30.0f, 10.0f, x);
		return step(0.42f, 0.62f, n + (far_ - CLEAR) / (CLEAR * 1.1f) * 0.5f) * ruts;
	}

	/// what does not depend on the weather is counted once: the ground is dyed anew in every picture while one weather goes over into the other
	enum { CELLS = 72 };
	struct Spot { Real x, y, far_, light, grass; };
	const Spot& spotAt( Int i, Int j )
	{
		static std::vector<Spot> spots;
		if (spots.empty())
		{
			// narrow cells in the middle, wide ones far away
			auto line = []( Int n ) { const Real t = 2.0f * n / CELLS - 1.0f; return 760.0f * (0.22f * t + 0.78f * t * t * t); };
			for (Int b = 0; b <= CELLS; ++b)
				for (Int a = 0; a <= CELLS; ++a)
				{
					const Real x = line(a), y = line(b);
					spots.push_back({ x, y, sqrtf(x * x + y * y), 0.88f + 0.34f * soft(x * 0.021f + 40.0f, y * 0.021f) + 0.10f * (noise(a * 7, b) - 0.5f), grassAt(x, y) });
				}
		}
		return spots[j * (CELLS + 1) + i];
	}

	DynamicMeshClass *makeGround( const Mood& mood, Bool grass, Real strength, Real z )
	{
		const Real last = min(722.0f, mood.reach * 1.9f);
		DynamicMeshClass *mesh = NEW_REF(DynamicMeshClass, (CELLS * CELLS * 2, CELLS * (CELLS + 1) * 2));
		TextureClass *texture = W3DDisplay::m_assetManager->Get_Texture(grass ? "UA_ArGrass.tga" : "UA_ArDirt.tga");
		VertexMaterialClass *material = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
		ShaderClass shader = ShaderClass::_PresetAlphaShader;
		shader.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
		mesh->Set_Vertex_Material(material, true);
		mesh->Set_Texture(texture, true);
		mesh->Set_Shader(shader);
		REF_PTR_RELEASE(material);
		REF_PTR_RELEASE(texture);
		const Real big = grass ? 1.0f / 50.0f : 1.0f / 40.0f;
		for (Int j = 0; j < CELLS; ++j)
		{
			mesh->Begin_Tri_Strip();
			for (Int i = 0; i <= CELLS; ++i)
				for (Int k = 0; k < 2; ++k)
				{
					const Spot& s = spotAt(i, j + k);
					const Real a = strength * (1.0f - step(last * 0.48f, last, s.far_)) * (grass ? s.grass : 1.0f);
					mesh->Color(min(1.0f, mood.ground.r * s.light), min(1.0f, mood.ground.g * s.light), min(1.0f, mood.ground.b * s.light), a);
					mesh->UV(s.x * big, s.y * big);
					mesh->Location(s.x, s.y, z);
					mesh->End_Vertex();
				}
			mesh->End_Tri_Strip();
		}
		return mesh;
	}

	/// tufts of grass that stand towards the camera, more of them where the ground is green
	DynamicMeshClass *makeBlades( const Mood& mood )
	{
		enum { MOST = 1500 };
		DynamicMeshClass *mesh = NEW_REF(DynamicMeshClass, (MOST * 2, MOST * 4));
		TextureClass *texture = W3DDisplay::m_assetManager->Get_Texture("UAGrass.tga");
		VertexMaterialClass *material = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
		ShaderClass shader = ShaderClass::_PresetATestBlend2DShader;
		shader.Set_Primary_Gradient(ShaderClass::GRADIENT_MODULATE);
		shader.Set_Depth_Compare(ShaderClass::PASS_LEQUAL);
		shader.Set_Depth_Mask(ShaderClass::DEPTH_WRITE_ENABLE);
		shader.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
		mesh->Set_Vertex_Material(material, true);
		mesh->Set_Texture(texture, true);
		mesh->Set_Shader(shader);
		REF_PTR_RELEASE(material);
		REF_PTR_RELEASE(texture);
		struct Blade { Real x, y, h, u, v, light, far_; };
		static std::vector<Blade> blades;
		// from far to near, so that soft edges lie right on each other. The camera stands at the negative end of y
		for (Int n = 0; n < 4200 && blades.size() < MOST && (n || blades.empty()); ++n)
		{
			const Real y = 260.0f - 380.0f * n / 4200.0f, x = (noise(n, 11) - 0.5f) * (240.0f + max(0.0f, y) * 1.5f), far_ = sqrtf(x * x + y * y);
			if (far_ < CLEAR * 0.86f || y < -CLEAR * 2.0f || noise(n, 5) > grassAt(x, y) * 0.95f)
				continue;
			const Int kind = (Int)(noise(n, 7) * 7.99f);
			blades.push_back({ x, y, (kind < 2 ? 5.0f : kind < 4 ? 7.0f : 4.5f) * (0.65f + 0.6f * noise(n, 3)) * mix(0.42f, 1.0f, step(CLEAR * 0.9f, CLEAR * 1.35f, far_)), (kind & 3) * 0.25f, (kind >> 2) * 0.5f, 0.66f + 0.40f * noise(n, 9), far_ });
		}
		for (const Blade& b : blades)
		{
			const Real a = 1.0f - step(mood.reach * 0.6f, mood.reach * 1.5f, b.far_);
			mesh->Begin_Tri_Strip();
			for (Int k = 0; k < 4; ++k)
			{
				const Real top = k & 1 ? 1.0f : 0.0f, side = k & 2 ? 1.0f : -1.0f, dim = b.light * (0.62f + 0.38f * top);
				mesh->Color(mood.ground.r * dim, mood.ground.g * dim, mood.ground.b * dim, a);
				mesh->UV(b.u + (side > 0.0f ? 0.246f : 0.004f), b.v + (top > 0.0f ? 0.004f : 0.494f));
				mesh->Location(b.x + side * b.h * 0.55f, b.y, top * b.h * 1.05f - 0.4f);
				mesh->End_Vertex();
			}
			mesh->End_Tri_Strip();
		}
		return mesh;
	}

	/// the prints of the tracks that came here before
	DynamicMeshClass *makeTrack( const Mood& mood, Real strength, Real z )
	{
		enum { STEPS = 90 };
		DynamicMeshClass *mesh = NEW_REF(DynamicMeshClass, (STEPS * 4, STEPS * 4 + 8));
		TextureClass *texture = W3DDisplay::m_assetManager->Get_Texture("UA_ArTrack.tga");
		VertexMaterialClass *material = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
		ShaderClass shader = ShaderClass::_PresetAlphaShader;
		shader.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
		mesh->Set_Vertex_Material(material, true);
		mesh->Set_Texture(texture, true);
		mesh->Set_Shader(shader);
		REF_PTR_RELEASE(material);
		REF_PTR_RELEASE(texture);
		for (Real rut : { -7.5f, 7.5f })
		{
			mesh->Begin_Tri_Strip();
			for (Int i = 0; i <= STEPS; ++i)
			{
				const Real x = -90.0f + 240.0f * i / STEPS, y = rutAt(x) + rut, a = strength * step(-90.0f, -50.0f, x) * (1.0f - step(90.0f, 150.0f, x));
				for (Real side : { -1.0f, 1.0f })
				{
					mesh->Color(mood.ground.r, mood.ground.g, mood.ground.b, a);
					mesh->UV(x / 12.0f, 0.5f + 0.5f * side);
					mesh->Location(x, y + side * 3.6f, z);
					mesh->End_Vertex();
				}
			}
			mesh->End_Tri_Strip();
		}
		return mesh;
	}

	/// stones that really stand out of the ground: seen from so low a painted ground alone looks smeared
	DynamicMeshClass *makeStones( const Mood& mood )
	{
		enum { STONES = 420, SIDES = 5 };
		DynamicMeshClass *mesh = NEW_REF(DynamicMeshClass, (STONES * SIDES * 3, STONES * SIDES * 7));
		VertexMaterialClass *material = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
		ShaderClass shader = ShaderClass::_PresetOpaqueSolidShader;
		shader.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
		mesh->Set_Vertex_Material(material, true);
		mesh->Set_Shader(shader);
		REF_PTR_RELEASE(material);
		const Real up = mood.height * (Real)WWMATH_PI / 180.0f, side = mood.side * (Real)WWMATH_PI / 180.0f;
		const Vector3 sun(sinf(side) * cosf(up), -cosf(side) * cosf(up), sinf(up));
		for (Int n = 0; n < STONES; ++n)
		{
			const Real turn = noise(n, 21) * 6.283f, far_ = 9.0f + 75.0f * sqrtf(noise(n, 22)), x = cosf(turn) * far_, y = sinf(turn) * far_, luck = noise(n, 23);
			const Real size = 0.12f + 0.75f * luck * luck * luck * luck * step(20.0f, 34.0f, far_) + 0.13f * luck, tone = 0.42f + 0.16f * noise(n, 24);
			Vector3 foot[SIDES], head[SIDES];
			for (Int k = 0; k < SIDES; ++k)
			{
				const Real a = (k + 0.7f * noise(n, 30 + k)) * 6.283f / SIDES, wide = size * (0.8f + 0.5f * noise(n, 40 + k));
				foot[k].Set(x + cosf(a) * wide, y + sinf(a) * wide, 0.0f);
				head[k].Set(x + cosf(a) * wide * 0.62f, y + sinf(a) * wide * 0.62f, size * (0.45f + 0.35f * noise(n, 50 + k)));
			}
			auto face = [&]( std::initializer_list<Vector3> points )
			{
				const Vector3 *p = points.begin();
				Vector3 normal;
				Vector3::Cross_Product(p[1] - p[0], p[2] - p[0], &normal);
				normal.Normalize();
				if (normal.Z < 0.0f)
					normal = -normal;
				const Real lit = tone * (0.42f + 0.85f * max(0.0f, Vector3::Dot_Product(normal, sun)));
				mesh->Begin_Tri_Strip();
				for (const Vector3& v : points)
				{
					const Real l = lit * (v.Z > 0.0f ? 1.0f : 0.45f);
					mesh->Color(min(1.0f, mood.ground.r * l), min(1.0f, mood.ground.g * l * 0.95f), min(1.0f, mood.ground.b * l * 0.84f), 1.0f);
					mesh->Location(v.X, v.Y, v.Z);
					mesh->End_Vertex();
				}
				mesh->End_Tri_Strip();
			};
			for (Int k = 0; k < SIDES; ++k)
			{
				const Int m = (k + 1) % SIDES;
				face({ foot[k], foot[m], head[k], head[m] });
				if (k > 0 && m > 0)
					face({ head[0], head[k], head[m] });
			}
		}
		return mesh;
	}

	/// how near the machine is to the ground, seen from below: under tracks and wheels it is nearly black, under the hull half dark
	DynamicMeshClass *makeContact( const std::vector<Part>& parts, const AABoxClass& box, Real low )
	{
		enum { WIDE = 72, AROUND = 6 };
		const Real cell = 2.0f * max(box.Extent.X, box.Extent.Y) / (WIDE - 2 * AROUND), left = box.Center.X - cell * WIDE * 0.5f, front = box.Center.Y - cell * WIDE * 0.5f;
		std::vector<Real> close[2] = { std::vector<Real>(WIDE * WIDE, 0.0f), std::vector<Real>(WIDE * WIDE, 0.0f) };
		const Real reach[2] = { max(0.35f, box.Extent.Z * 0.13f), max(1.0f, box.Extent.Z * 0.755f) };
		for (const Part& p : parts)
			for (Int i = 0; i < p.model->Get_Num_Sub_Objects(); ++i)
			{
				RenderObjClass *part = p.model->Get_Sub_Object(i);
				if (!part)
					continue;
				MeshModelClass *model = part->Class_ID() == RenderObjClass::CLASSID_MESH && part->Is_Not_Hidden_At_All() ? ((MeshClass *)part)->Peek_Model() : nullptr;
				if (model && !model->Get_Flag(MeshGeometryClass::SKIN))
				{
					const Matrix3D at = part->Get_Transform();
					const Vector3 *points = model->Get_Vertex_Array();
					const TriIndex *faces = model->Get_Polygon_Array();
					for (Int f = 0; f < model->Get_Polygon_Count(); ++f)
					{
						Vector3 v[3];
						for (Int k = 0; k < 3; ++k)
							Matrix3D::Transform_Vector(at, points[faces[f][k]], &v[k]);
						if (min(v[0].Z, min(v[1].Z, v[2].Z)) - low > reach[1])
							continue;
						const Int x0 = max(0, (Int)((min(v[0].X, min(v[1].X, v[2].X)) - left) / cell)), x1 = min(WIDE - 1, (Int)((max(v[0].X, max(v[1].X, v[2].X)) - left) / cell));
						const Int y0 = max(0, (Int)((min(v[0].Y, min(v[1].Y, v[2].Y)) - front) / cell)), y1 = min(WIDE - 1, (Int)((max(v[0].Y, max(v[1].Y, v[2].Y)) - front) / cell));
						const Real area = (v[1].X - v[0].X) * (v[2].Y - v[0].Y) - (v[2].X - v[0].X) * (v[1].Y - v[0].Y);
						for (Int y = y0; y <= y1; ++y)
							for (Int x = x0; x <= x1; ++x)
							{
								Real z = min(v[0].Z, min(v[1].Z, v[2].Z));
								if (x1 - x0 > 1 || y1 - y0 > 1)		// a large face: is this place really in it?
								{
									if (fabsf(area) < 1e-5f)
										continue;
									const Real px = left + (x + 0.5f) * cell - v[0].X, py = front + (y + 0.5f) * cell - v[0].Y;
									const Real b = (px * (v[2].Y - v[0].Y) - (v[2].X - v[0].X) * py) / area, c = ((v[1].X - v[0].X) * py - px * (v[1].Y - v[0].Y)) / area;
									if (b < 0.0f || c < 0.0f || b + c > 1.0f)
										continue;
									z = v[0].Z + b * (v[1].Z - v[0].Z) + c * (v[2].Z - v[0].Z);
								}
								for (Int k = 0; k < 2; ++k)
									close[k][y * WIDE + x] = max(close[k][y * WIDE + x], min(1.0f, 1.25f * (1.0f - (z - low) / reach[k])));
							}
					}
				}
				part->Release_Ref();
			}
		for (Int k = 0; k < 2; ++k)
			for (Int pass = 0; pass < (k ? 6 : 2); ++pass)
			{
				const std::vector<Real> was = close[k];
				for (Int y = 1; y < WIDE - 1; ++y)
					for (Int x = 1; x < WIDE - 1; ++x)
					{
						const Real *w = &was[y * WIDE + x];
						close[k][y * WIDE + x] = 0.25f * w[0] + 0.125f * (w[-1] + w[1] + w[-WIDE] + w[WIDE]) + 0.0625f * (w[-WIDE - 1] + w[-WIDE + 1] + w[WIDE - 1] + w[WIDE + 1]);
					}
			}
		DynamicMeshClass *mesh = NEW_REF(DynamicMeshClass, (WIDE * WIDE * 2, WIDE * WIDE * 2));
		VertexMaterialClass *material = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
		ShaderClass shader = ShaderClass::_PresetAlphaSolidShader;
		shader.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
		mesh->Set_Vertex_Material(material, true);
		mesh->Set_Shader(shader);
		REF_PTR_RELEASE(material);
		for (Int y = 0; y < WIDE - 1; ++y)
		{
			mesh->Begin_Tri_Strip();
			for (Int x = 0; x < WIDE; ++x)
				for (Int k = 0; k < 2; ++k)
				{
					const Int at = (y + k) * WIDE + x;
					mesh->Color(0.0f, 0.0f, 0.0f, 1.0f - (1.0f - 0.82f * max(0.0f, close[0][at])) * (1.0f - 0.60f * max(0.0f, close[1][at])));
					mesh->Location(left + (x + 0.5f) * cell, front + (y + k + 0.5f) * cell, 0.0f);
					mesh->End_Vertex();
				}
			mesh->End_Tri_Strip();
		}
		return mesh;
	}

	void addProp( const char *name, Real x, Real y, Real turn, Real size )
	{
		RenderObjClass *model = W3DDisplay::m_assetManager->Create_Render_Obj(name, size, 0);
		if (!model)
			return;
		Matrix3D at(1);
		at.Set_Translation(Vector3(x, y, 0.0f));
		at.Rotate_Z(turn);
		s_props.push_back({ model, at });
	}

	void makeField( const Mood& mood )
	{
		if (!s_dyed)
		{
			s_dyed = TRUE;
			for (DynamicMeshClass **mesh : { &s_dirt, &s_grass, &s_dirtAgain, &s_grassAgain, &s_blades, &s_track, &s_trackAgain, &s_stones })
				freeMesh(*mesh);
			s_dirt = makeGround(mood, FALSE, 1.0f, 0.0f);
			s_grass = makeGround(mood, TRUE, 1.0f, 0.02f);
			s_dirtAgain = makeGround(mood, FALSE, mood.shade, 0.30f);
			s_grassAgain = makeGround(mood, TRUE, mood.shade, 0.32f);
			s_blades = makeBlades(mood);
			s_track = makeTrack(mood, 1.0f, 0.03f);
			s_trackAgain = makeTrack(mood, mood.shade, 0.33f);
			s_stones = makeStones(mood);
		}
		if (!s_props.empty())
			return;
		addProp("UA_TrBirch", -106.0f, 101.0f, 0.4f, 1.0f);
		addProp("UA_TrBirchB", -141.0f, 66.0f, 2.1f, 1.0f);
		addProp("UA_TrHazel", -86.0f, 123.0f, 1.0f, 1.0f);
		addProp("UA_TrOak", 141.0f, 141.0f, 1.7f, 1.0f);
		addProp("UA_TrHazel", 101.0f, 106.0f, 2.9f, 1.0f);
		addProp("UA_TwFenceB", 66.0f, 92.0f, 0.12f, 1.0f);
		addProp("UA_TwFenceB", -37.0f, 97.0f, -0.06f, 1.0f);
	}

	void hidePart( RenderObjClass *model, const char *name, Bool hide )
	{
		if (RenderObjClass *sub = model->Get_Sub_Object_By_Name(name))
		{
			sub->Set_Hidden(hide);
			sub->Release_Ref();
		}
	}

	/// as W3DModelDraw does it for a thing that stands whole and idle
	Bool holds( const char *name, const AsciiString& part )
	{
		AsciiString a(name), b(part);
		a.toLower();
		b.toLower();
		return b.isNotEmpty() && strstr(a.str(), b.str()) != nullptr;
	}

	/// "UA_LeoHD" stands for "UA_Leo" here if there is one: the same bones, far more detail. A match never sees it
	std::string bigName( const char *model )
	{
		if (s_forMan && TheFileSystem->doesFileExist(("Art\\W3D\\" + std::string(model) + "HDL.w3d").c_str()))
			return std::string(model) + "HDL";		// he stands as one who leans
		std::string name = std::string(model) + "HD";
		if (name.size() > 15)						// W3D knows no longer names
			name = !_stricmp(model, "AM_SupplyDrone") ? "AM_SupplyDrnHD" : !_stricmp(model, "IN_ShahedTruck") ? "IN_ShahedTrkHD" : std::string(model);
		return TheFileSystem->doesFileExist(("Art\\W3D\\" + name + ".w3d").c_str()) ? name : std::string(model);
	}

	/// a detailed soldier who leans: <Model>HDL, his bones <Model>HDLK, his breathing <Model>HDLS. Names in W3D end at 15 letters
	Bool leans( const char *name )
	{
		const size_t n = name ? strlen(name) : 0;
		return n > 3 && !_stricmp(name + n - 3, "HDL");
	}

	void setLeaning( RenderObjClass *model, const std::string& name )
	{
		if (HAnimClass *anim = W3DDisplay::m_assetManager->Get_HAnim((name + "K." + name + "S").c_str()))
		{
			model->Set_Animation(anim, 0.0f, RenderObjClass::ANIM_MODE_LOOP);
			anim->Release_Ref();
		}
	}

	/// "ua_leohd.tga", painted ones are called "#-2#ua_leohd.tga". Returns the plain name, null = not one of the large ones
	const char *bigTexture( const char *name, Bool& painted )
	{
		painted = name && name[0] == '#' && name[1] == '-';
		if (painted)
		{
			name = strchr(name + 1, '#');
			if (!name || !uaPaintable(name + 1))
				return nullptr;
			++name;
		}
		const char *dot = name ? strrchr(name, '.') : nullptr;
		if (!dot)
			return nullptr;
		return (dot - name > 2 && !_strnicmp(dot - 2, "HD", 2)) || (dot - name > 4 && !_strnicmp(dot - 4, "HDTm", 4)) ? name : nullptr;
	}

	/// a machine with large textures takes tens of megabytes: they go as soon as another one is shown, or a look through all armies fills the memory
	Bool wears( const std::vector<Part>& parts, const TextureClass *texture )
	{
		for (const Part& p : parts)
			for (Int i = 0; i < p.model->Get_Num_Sub_Objects(); ++i)
				if (RenderObjClass *part = p.model->Get_Sub_Object(i))
				{
					MaterialInfoClass *material = part->Class_ID() == RenderObjClass::CLASSID_MESH ? part->Get_Material_Info() : nullptr;
					Bool found = FALSE;
					for (Int k = 0; material && k < material->Texture_Count(); ++k)
						found |= material->Peek_Texture(k) == texture;
					REF_PTR_RELEASE(material);
					part->Release_Ref();
					if (found)
						return TRUE;
				}
		return FALSE;
	}

	/// the same by the name without its end, in any paint
	Bool wearsName( const std::vector<Part>& parts, const char *plain )
	{
		HashTemplateIterator<StringClass, TextureClass *> it(W3DDisplay::m_assetManager->Texture_Hash());
		const size_t length = strlen(plain);
		for (it.First(); !it.Is_Done(); it.Next())
		{
			Bool painted;
			const char *name = it.Peek_Value() ? bigTexture(it.Peek_Value()->Get_Texture_Name(), painted) : nullptr;
			if (name && !_strnicmp(name, plain, length) && name[length] == '.' && wears(parts, it.Peek_Value()))
				return TRUE;
		}
		return FALSE;
	}

	void dropBigTextures()
	{
		if (!s_big || !W3DDisplay::m_assetManager)
			return;
		HashTemplateIterator<StringClass, TextureClass *> it(W3DDisplay::m_assetManager->Texture_Hash());
		for (it.First(); !it.Is_Done(); it.Next())
		{
			TextureClass *texture = it.Peek_Value();
			Bool painted;
			if (!texture || !bigTexture(texture->Get_Texture_Name(), painted) || wears(s_parts, texture) || wears(s_man.parts, texture) || wears(s_manNext.parts, texture) || wears(s_gearNext, texture))
				continue;
			if (painted)
				texture->Set_D3D_Base_Texture(nullptr);		// made again by fillBigTextures
			else
				texture->Invalidate();						// read again when it is needed
		}
		uaMetalDrop([]( const char *plain ) { return wearsName(s_parts, plain) || wearsName(s_man.parts, plain) || wearsName(s_manNext.parts, plain) || wearsName(s_gearNext, plain); });
	}

	/// "#-2!1!#ua_t64ahd" and "UA_T64AHD.CHASSIS" are both of "ua_t64ahd"; empty: not a detailed one
	std::string bigModel( const char *name )
	{
		if (const char *plain = strrchr(name, '#'))
			name = plain + 1;
		std::string one(name, strcspn(name, "."));
		for (char& c : one)
			c = (char)tolower((unsigned char)c);
		const size_t n = one.size();
		return n > 2 && !one.compare(n - 2, 2, "hd") || n > 3 && !one.compare(n - 3, 3, "hdl") ? one : std::string();
	}

	/// the shapes of a detailed machine take megabytes too: those that are shown and the last few before them stay
	void dropBigModels()
	{
		static std::vector<std::string> s_recent;
		const size_t keep = UASelfTest_on() ? 1 : 6;		// a tank may have three parts; tests go the hard way
		for (const std::vector<Part> *parts : { &s_next.parts, &s_manNext.parts, &s_gearNext, &s_man.parts, &s_parts })
			for (const Part& p : *parts)
			{
				const std::string name = bigModel(p.model->Get_Name());
				if (name.empty())
					continue;
				s_recent.erase(std::remove(s_recent.begin(), s_recent.end(), name), s_recent.end());
				s_recent.insert(s_recent.begin(), name);
			}
		size_t worn = 0;
		for (const std::vector<Part> *parts : { &s_next.parts, &s_manNext.parts, &s_gearNext, &s_man.parts, &s_parts })
			worn += parts->size();
		if (s_recent.size() > max(keep, worn))
			s_recent.resize(max(keep, worn));
		std::vector<std::string> gone;
		RenderObjIterator *it = W3DDisplay::m_assetManager->Create_Render_Obj_Iterator();
		if (!it)
			return;
		for (it->First(); !it->Is_Done(); it->Next())
		{
			const std::string name = bigModel(it->Current_Item_Name());
			if (!name.empty() && std::find(s_recent.begin(), s_recent.end(), name) == s_recent.end())
				gone.push_back(it->Current_Item_Name());
		}
		W3DDisplay::m_assetManager->Release_Render_Obj_Iterator(it);
		for (const std::string& name : gone)
			W3DDisplay::m_assetManager->Remove_Prototype(name.c_str());
		if (UASelfTest_on() && !gone.empty())
			fprintf(stderr, "[ARMIES] %d shapes left the memory\n", (Int)gone.size());
	}

	/// the models keep their painted textures, but those may be empty since the last visit
	void fillBigTextures( RenderObjClass *model )
	{
		for (Int i = 0; i < model->Get_Num_Sub_Objects(); ++i)
		{
			RenderObjClass *part = model->Get_Sub_Object(i);
			if (!part)
				continue;
			MaterialInfoClass *material = part->Class_ID() == RenderObjClass::CLASSID_MESH ? part->Get_Material_Info() : nullptr;
			for (Int k = 0; material && k < material->Texture_Count(); ++k)
			{
				TextureClass *texture = material->Peek_Texture(k);
				Bool painted = FALSE;
				const char *plain = texture ? bigTexture(texture->Get_Texture_Name(), painted) : nullptr;
				if (!plain || !painted || texture->Peek_D3D_Base_Texture())
					continue;
				if (TextureClass *source = W3DDisplay::m_assetManager->Get_Texture(plain))
				{
					if (TextureClass *made = uaPaintTexture(source, atoi((const char *)texture->Get_Texture_Name() + 2)))
					{
						texture->Set_D3D_Base_Texture(made->Peek_D3D_Base_Texture());
						REF_PTR_RELEASE(made);
					}
					REF_PTR_RELEASE(source);
				}
			}
			REF_PTR_RELEASE(material);
			part->Release_Ref();
		}
	}

	/// the plain look, or the bought one if only that has a detailed model
	const ModelConditionInfo *bestLook( const W3DModelDrawModuleData *data, const ModelConditionFlags& idle )
	{
		const ModelConditionInfo *plain = data->findBestInfo(idle);
		auto detailed = []( const ModelConditionInfo *state ) { return state && !state->m_modelName.isEmpty() && bigName(state->m_modelName.str()) != state->m_modelName.str(); };
		if (!plain || plain->m_modelName.isEmpty() || detailed(plain))
			return plain;
		for (Int k = 3; k > 0; --k)
		{
			ModelConditionFlags better = idle;
			if (k & 1)
				better.set(MODELCONDITION_USER_1);
			if (k & 2)
				better.set(MODELCONDITION_WEAPONSET_PLAYER_UPGRADE);
			const ModelConditionInfo *state = data->findBestInfo(better);
			if (detailed(state))
				return state;
		}
		return plain;
	}

	ModelConditionFlags atRest( const ThingTemplate *thing )
	{
		ModelConditionFlags idle;
		if (thing->isKindOf(KINDOF_AIRCRAFT))		// in flight: wheels in, wings spread
			idle.set(MODELCONDITION_JETEXHAUST);
		return idle;
	}

	const ThingTemplate *bodyOf( const ThingTemplate *thing )
	{
		const ThingTemplate *body = thing->getBuildVariations().empty() ? nullptr : TheThingFactory->findTemplate(thing->getBuildVariations()[0], FALSE);
		return body ? body : thing;					// some are only a name for several bodies
	}

	/// what a match sets when this machine is bought better, one after the other, as far as there is a detailed model for it. The first is the plain one
	struct Look { ModelConditionFlags flags; AsciiString model; };
	std::vector<Look> looksOf( const ThingTemplate *thing )
	{
		std::vector<Look> looks;
		const ModuleInfo& draws = thing->getDrawModuleInfo();
		const ModelConditionFlags idle = atRest(thing);
		for (Int i = 0; i < draws.getCount() && looks.size() < 2; ++i)		// the first part that changes speaks for the others
		{
			looks.clear();
			const W3DModelDrawModuleData *data = dynamic_cast<const W3DModelDrawModuleData *>(draws.getNthData(i));
			if (!data)
				continue;
			const ModelConditionInfo *plain = bestLook(data, idle);
			if (!plain || plain->m_modelName.isEmpty() || bigName(plain->m_modelName.str()) == plain->m_modelName.str())
				continue;
			looks.push_back({ idle, plain->m_modelName });
			const Int ORDER[] = { 2, 1, 3 };
			for (Int k : ORDER)
			{
				ModelConditionFlags better = idle;
				if (k & 1)
					better.set(MODELCONDITION_USER_1);
				if (k & 2)
					better.set(MODELCONDITION_WEAPONSET_PLAYER_UPGRADE);
				const ModelConditionInfo *state = data->findBestInfo(better);
				if (!state || state->m_modelName.isEmpty() || bigName(state->m_modelName.str()) == state->m_modelName.str())
					continue;
				Bool known = FALSE;
				for (const Look& l : looks)
					known = known || l.model.compareNoCase(state->m_modelName) == 0;
				if (!known && looks.size() < UADIO_LOOKS)
					looks.push_back({ better, state->m_modelName });
			}
		}
		return looks;
	}

	Int looks( const ThingTemplate *thing, AsciiString models[UADIO_LOOKS] )
	{
		const std::vector<Look> all = looksOf(bodyOf(thing));
		for (size_t i = 0; i < all.size(); ++i)
			models[i] = all[i].model;
		return (Int)all.size();
	}

	void addModels( const ThingTemplate *thing, Int color, Bool tile )
	{
		const ModuleInfo& draws = thing->getDrawModuleInfo();
		const ModelConditionFlags idle = atRest(thing);
		const std::vector<Look> all = s_look > 0 ? looksOf(thing) : std::vector<Look>();
		const Look *bought = s_look < (Int)all.size() ? &all[s_look] : nullptr;
		for (Int i = 0; i < draws.getCount(); ++i)
		{
			const W3DModelDrawModuleData *data = dynamic_cast<const W3DModelDrawModuleData *>(draws.getNthData(i));
			const ModelConditionInfo *state = !data ? nullptr : bought ? data->findBestInfo(bought->flags) : bestLook(data, idle);
			if (!state || state->m_modelName.isEmpty())
				continue;
			if (!s_parts.empty() && leans(s_parts.front().model->Get_Name()))
				break;		// the Chinese rifleman has a second body for the match, and one man is enough here
			const Real scale = thing->getAssetScale();
			const std::string name = tile ? std::string(state->m_modelName.str()) : bigName(state->m_modelName.str());
			const Bool big = name != state->m_modelName.str();
			RenderObjClass *model = W3DDisplay::m_assetManager->Create_Render_Obj(name.c_str(), scale, color);
			if (!model)
				continue;
			state->validateStuff(big ? nullptr : model, scale, data->m_extraPublicBones);		// what a match reads there comes from the model of the match
			if (big)
			{
				s_big = TRUE;
				fillBigTextures(model);
			}
			for (Int slot = 0; slot < WEAPONSLOT_COUNT; ++slot)
				for (const ModelConditionInfo::WeaponBarrelInfo& barrel : state->m_weaponBarrelInfoVec[slot])
					barrel.setMuzzleFlashHidden(model, TRUE);
			for (Int sub = 0; sub < model->Get_Num_Sub_Objects(); ++sub)
				if (RenderObjClass *part = model->Get_Sub_Object(sub))
				{
					const char *name = part->Get_Name();
					if (name && (strstr(name, "HEADLIGHT") || strstr(name, "MUZZLE") || strstr(name, "Muzzle")))
						part->Set_Hidden(TRUE);
					for (Int slot = 0; name && slot < WEAPONSLOT_COUNT; ++slot)
						if (holds(name, state->m_weaponMuzzleFlashName[slot]))
							part->Set_Hidden(TRUE);
					part->Release_Ref();
				}
			for (const ModelConditionInfo::HideShowSubObjInfo& h : state->m_hideShowVec)
				hidePart(model, h.subObjName.str(), h.hide);
			if (leans(name.c_str()))
				setLeaning(model, name);
			else if (!state->m_animations.empty())
				if (HAnimClass *anim = state->m_animations.front().getAnimHandle())
				{
					model->Set_Animation(anim, 0.0f, RenderObjClass::ANIM_MODE_LOOP);
					REF_PTR_RELEASE(anim);
				}
			Matrix3D at(1);
			if (data->m_attachToDrawableBone.isNotEmpty() && !s_parts.empty())
			{
				const Int bone = s_parts.front().model->Get_Bone_Index(data->m_attachToDrawableBone.str());
				s_parts.front().model->Set_Transform(Matrix3D(1));
				if (bone > 0)
					at = s_parts.front().model->Get_Bone_Transform(bone);
			}
			if (const W3DDependencyModelDrawModuleData *rides = s_parts.empty() ? nullptr : dynamic_cast<const W3DDependencyModelDrawModuleData *>(data))
				if (rides->m_attachToDrawableBoneInContainer.isNotEmpty())
				{
					s_parts.front().model->Set_Transform(Matrix3D(1));
					if (const Int bone = s_parts.front().model->Get_Bone_Index(rides->m_attachToDrawableBoneInContainer.str()))
						at = s_parts.front().model->Get_Bone_Transform(bone);
				}
			s_parts.push_back({ model, at });
		}
		// a turret that is a thing of its own and comes with the machine (the laser of the Stryker)
		const ModuleInfo& modules = thing->getBehaviorModuleInfo();
		for (Int i = 0; i < modules.getCount(); ++i)
			if (!strcmp(modules.getNthName(i).str(), "OverlordContain"))
				if (const OverlordContainModuleData *holds = dynamic_cast<const OverlordContainModuleData *>(modules.getNthData(i)))
					for (const AsciiString& rider : holds->m_payloadTemplateNameData)
						if (const ThingTemplate *turret = TheThingFactory->findTemplate(rider))
							if (turret->isKindOf(KINDOF_PORTABLE_STRUCTURE))
								addModels(turret, color, tile);
	}

	/// what the bones do not tell: jets without them, and nozzles much smaller than usual
	struct Special { const char *model; Real x, y, z, wide; };
	const Special SPECIAL[] =
	{
		{ "AM_Fury", -9.6f, 0.0f, 3.4f, 0.62f },
		{ "CN_GJ11", -8.7f, 0.0f, 4.2f, 0.40f },
		{ "CN_JiuTian", -14.4f, 0.0f, 5.2f, 0.45f },
		{ "KP_Target", -7.6f, 0.0f, 0.35f, 0.30f },
		{ "AM_B21", 0.0f, 0.0f, 0.0f, 0.42f },
		{ "AM_F35", 0.0f, 0.0f, 0.0f, 1.45f },
		{ "IL_F35", 0.0f, 0.0f, 0.0f, 1.45f },
	};

	/// where the fire comes out. Jets carry bones there, helicopters and propellers do not
	void findNozzles()
	{
		s_nozzles.clear();
		if (s_parts.empty())
			return;
		RenderObjClass *model = s_parts.front().model;
		const Real scale = s_shown->getAssetScale();
		const Special *special = nullptr;
		for (const Special& s : SPECIAL)
			if (model->Get_Name() && !_strnicmp(model->Get_Name(), s.model, strlen(s.model)))		// "HD" may follow
				special = &s;
		model->Set_Transform(Matrix3D(1));
		for (const char *side : { "01", "02" })
		{
			Bool found = FALSE;
			Vector3 end(0.0f, 0.0f, 0.0f);
			for (const char *name : { "EXHAUST", "BURNERFX" })		// the one farther back stands at the end of the pipe
			{
				const Int bone = model->Get_Bone_Index((std::string(name) + side).c_str());
				if (bone <= 0)
					continue;
				const Vector3 at = model->Get_Bone_Transform(bone).Get_Translation();
				if (!found || at.X < end.X)
					end = at;
				found = TRUE;
			}
			if (!found)
				continue;
			// one pipe often has both bones
			if (!s_nozzles.empty() && fabsf(s_nozzles[0].at.Y - end.Y) < 0.8f * scale)
				s_nozzles[0].at.Y = (s_nozzles[0].at.Y + end.Y) * 0.5f;
			else
				s_nozzles.push_back({ end, 0.0f });
		}
		if (s_nozzles.empty() && special && special->x != 0.0f)
			s_nozzles.push_back({ Vector3(special->x * scale, special->y * scale, special->z * scale), 0.0f });
		for (Nozzle& n : s_nozzles)
			n.wide = (special ? special->wide : s_nozzles.size() > 1 ? 0.85f : 1.05f) * scale;
	}

	/// where its lamps are: bones LAMPF01.. on the glass of those that shine ahead (axis X), LAMPR01.. on the red ones. A machine without them stays
	/// dark, a guessed place is seen as light out of nowhere. What flies gets its lamps at the tips of the wings and at the tail
	void findLamps( Bool flies )
	{
		for (const Part& p : s_parts)
		{
			const char *model = p.model->Get_Name() ? p.model->Get_Name() : "";
			const Bool blade = !_strnicmp(model, "NT_Kodiak", 9) || !_strnicmp(model, "RF_IMR3", 7);		// it covers the lower pair
			for (Int k = 1; k <= 8; ++k)
				for (const char *name : { "LAMPF0", "LAMPR0" })
				{
					const Int bone = p.model->Get_Bone_Index((name + std::to_string(k)).c_str());
					if (bone <= 0 || (blade && name[4] == 'F' && k <= 2))
						continue;
					const Matrix3D at = p.model->Get_Bone_Transform(bone);
					Vector3 way = at.Get_X_Vector();
					way.Normalize();
					s_lamps.push_back({ at.Get_Translation(), way, name[4] == 'F' ? LAMP_FRONT : LAMP_REAR });
				}
		}
		if (!flies)
			return;
		const Vector3 behind(-1.0f, 0.0f, 0.0f);
		// all of it but the guns
		std::vector<Vector3> all;
		for (const Part& p : s_parts)
			for (Int i = 0; i < p.model->Get_Num_Sub_Objects(); ++i)
				if (RenderObjClass *part = p.model->Get_Sub_Object(i))
				{
					std::string name = part->Get_Name() ? part->Get_Name() : "";
					for (char& c : name)
						c = (char)toupper((unsigned char)c);
					Bool hull = part->Class_ID() == RenderObjClass::CLASSID_MESH && part->Is_Not_Hidden_At_All();
					hull = hull && name.find("GUN") == std::string::npos;
					MeshModelClass *model = hull ? ((MeshClass *)part)->Peek_Model() : nullptr;
					if (model && !model->Get_Flag(MeshGeometryClass::SKIN))
					{
						const Matrix3D at = part->Get_Transform();
						const Vector3 *points = model->Get_Vertex_Array();
						for (Int n = 0; n < model->Get_Vertex_Count(); ++n)
						{
							Vector3 v;
							Matrix3D::Transform_Vector(at, points[n], &v);
							all.push_back(v);
						}
					}
					part->Release_Ref();
				}
		if (all.empty())
			return;
		Vector3 left = all[0], right = all[0], tail = all[0];
		for (const Vector3& v : all)
		{
			if (v.Y > left.Y) left = v;
			if (v.Y < right.Y) right = v;
			if (v.X < tail.X) tail = v;
		}
		s_lamps.push_back({ left, Vector3(0.0f, 1.0f, 0.0f), LAMP_LEFT });
		s_lamps.push_back({ right, Vector3(0.0f, -1.0f, 0.0f), LAMP_RIGHT });
		s_lamps.push_back({ tail, behind, LAMP_TAIL });
	}

	template <class Use> void eachMesh( const std::vector<Part>& parts, Use use )
	{
		for (const Part& p : parts)
			for (Int i = 0; i < p.model->Get_Num_Sub_Objects(); ++i)
				if (RenderObjClass *part = p.model->Get_Sub_Object(i))
				{
					MeshModelClass *model = part->Class_ID() == RenderObjClass::CLASSID_MESH && part->Is_Not_Hidden_At_All() ? ((MeshClass *)part)->Peek_Model() : nullptr;
					if (model && !model->Get_Flag(MeshGeometryClass::SKIN))
						use(model, part->Get_Transform());
					part->Release_Ref();
				}
	}

	/// How much of the light from everywhere reaches each corner of a detailed machine: little below the hull, behind wheels and skirts, under the turret and
	/// the cage. It is found with rays through a coarse grid of the machine and kept as the length of the normals, which the program "Machine" reads (UAMetal.cpp).
	/// Once for a model, before it is drawn for the first time; the match has other models. It takes a fifth of a second, so it is reckoned beside the game
	/// from a copy (Solid) and put into the model when it is ready
	struct Solid { MeshModelClass *model; std::vector<Vector3> points, normals; std::vector<TriIndex> faces; std::vector<Real> open_; };
	struct ShadeJob { std::vector<Solid> solids; std::future<void> done; };
	std::vector<std::unique_ptr<ShadeJob>> s_shadeJobs;

	void occlude( std::vector<Solid>& solids, const AABoxClass& box, Real low )
	{
		enum { WAYS = 22 };
		const Real cell = max(0.33f, max(box.Extent.X, max(box.Extent.Y, box.Extent.Z)) / 64.0f);
		const Vector3 from = box.Center - box.Extent - Vector3(cell, cell, cell) * 2.0f;
		const Int NX = (Int)(2.0f * box.Extent.X / cell) + 5, NY = (Int)(2.0f * box.Extent.Y / cell) + 5, NZ = (Int)(2.0f * box.Extent.Z / cell) + 5;
		if (NX > 200 || NY > 200 || NZ > 200)
			return;
		std::vector<Real> full(NX * NY * NZ, 0.0f), foot(NX * NY, 0.0f);
		auto place = [&]( const Vector3& p, Int& x, Int& y, Int& z )
		{
			x = (Int)floorf((p.X - from.X) / cell);
			y = (Int)floorf((p.Y - from.Y) / cell);
			z = (Int)floorf((p.Z - from.Z) / cell);
			return x >= 0 && y >= 0 && z >= 0 && x < NX && y < NY && z < NZ;
		};
		for (const Solid& solid : solids)
			for (const TriIndex& face : solid.faces)
			{
				const Vector3 v[3] = { solid.points[face[0]], solid.points[face[1]], solid.points[face[2]] };
				Vector3 over;
				const Vector3 a = v[1] - v[0], b = v[2] - v[0];
				Vector3::Cross_Product(a, b, &over);
				const Int steps = min(400, 1 + (Int)(max(a.Length(), max(b.Length(), (v[2] - v[1]).Length())) / (cell * 0.6f)));
				const Real much = over.Length() * 0.5f / (steps * steps) / (cell * cell);		// thin wires fill a cell a little, a plate all of it
				for (Int i = 0; i < steps; ++i)
					for (Int k = 0; k < 2 * i + 1; ++k)			// small triangles of the same size, point to point
					{
						const Real s = (i + (k & 1 ? 0.333f : 0.667f)) / steps, t = ((k >> 1) + (k & 1 ? 0.667f : 0.333f)) / steps;
						const Vector3 p = v[0] + a * (s - min(s, t)) + b * min(s, t);
						Int x, y, z;
						if (place(p, x, y, z))
							full[(z * NY + y) * NX + x] += much;
					}
			}
		for (Int i = 0; i < (Int)full.size(); ++i)
		{
			full[i] = min(1.0f, full[i] * 1.3f);
			foot[i % (NX * NY)] = max(foot[i % (NX * NY)], full[i]);
		}
		Vector3 ways[WAYS];
		for (Int i = 0; i < WAYS; ++i)
		{
			const Real z = 1.0f - (2.0f * i + 1.0f) / WAYS, wide = sqrtf(max(0.0f, 1.0f - z * z)), turn = i * 2.39996f;
			ways[i].Set(cosf(turn) * wide, sinf(turn) * wide, z);
		}
		std::unordered_map<Int, Real> known;		// by the cell and the side to which the surface looks
		for (Solid& solid : solids)
			for (size_t i = 0; i < solid.normals.size(); ++i)
			{
				Vector3 p = solid.points[i];
				const Vector3 n = solid.normals[i];
				Int x, y, z;
				p += n * (cell * 1.25f);
				if (!place(p, x, y, z))
					continue;
				const Int key = ((((z * NY + y) * NX + x) * 5 + (Int)(n.X * 2.4f + 2.5f)) * 5 + (Int)(n.Y * 2.4f + 2.5f)) * 5 + (Int)(n.Z * 2.4f + 2.5f);
				std::unordered_map<Int, Real>::iterator was = known.find(key);
				if (was == known.end())
				{
					Real open_ = 0.0f, all = 0.0f;
					for (const Vector3& way : ways)
					{
						const Real weight = Vector3::Dot_Product(way, n);
						if (weight <= 0.05f)
							continue;
						Real left = 1.0f;
						Vector3 q = p;
						while (left > 0.03f && place(q, x, y, z))
						{
							if (q.Z < low + cell * 0.5f)
							{
								left *= 1.0f - 0.92f * foot[y * NX + x];		// the floor: lit beside the machine, dark below it
								break;
							}
							left *= 1.0f - full[(z * NY + y) * NX + x];
							q += way * cell;
						}
						open_ += left * weight;
						all += weight;
					}
					was = known.insert(std::make_pair(key, all > 0.0f ? open_ / all : 1.0f)).first;
				}
				solid.open_[i] = 0.12f + 0.84f * min(1.0f, was->second * 1.12f);
			}
	}

	void beginShade( const AABoxClass& box, Real low )
	{
		std::unique_ptr<ShadeJob> job(new ShadeJob);
		Bool fresh = FALSE;
		eachMesh(s_parts, [&]( MeshModelClass *model, const Matrix3D& at )
		{
			const Vector3 *points = model->Get_Vertex_Array(), *normals = model->Get_Vertex_Normal_Array();
			const TriIndex *faces = model->Get_Polygon_Array();
			const Int count = model->Get_Vertex_Count();
			Solid solid;
			solid.model = model;
			solid.points.resize(count);
			solid.faces.assign(faces, faces + model->Get_Polygon_Count());
			for (Int i = 0; i < count; ++i)
				Matrix3D::Transform_Vector(at, points[i], &solid.points[i]);
			Bool plain = normals != nullptr;
			for (Int i = 0; plain && i < count; ++i)
				plain = normals[i].Length2() >= 0.94f;		// else it was done when it was shown before
			if (plain)
			{
				fresh = TRUE;
				solid.normals.resize(count);
				solid.open_.assign(count, 1.0f);
				for (Int i = 0; i < count; ++i)
				{
					Matrix3D::Rotate_Vector(at, normals[i], &solid.normals[i]);
					solid.normals[i].Normalize();
				}
			}
			job->solids.push_back(std::move(solid));
		});
		if (!fresh)
			return;
		for (Solid& solid : job->solids)
			solid.model->Add_Ref();
		std::vector<Solid> *solids = &job->solids;
		job->done = std::async(std::launch::async, [solids, box, low]() { occlude(*solids, box, low); });
		s_shadeJobs.push_back(std::move(job));
	}

	/// TRUE: every machine that was read has its shade. wait: until it has
	Bool shaded( Bool wait )
	{
		for (size_t j = 0; j < s_shadeJobs.size(); )
		{
			ShadeJob& job = *s_shadeJobs[j];
			if (!wait && job.done.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
			{
				++j;
				continue;
			}
			job.done.wait();
			for (Solid& solid : job.solids)
			{
				Vector3 *normals = const_cast<Vector3 *>(solid.model->Get_Vertex_Normal_Array());
				for (size_t i = 0; normals && i < solid.open_.size(); ++i)
					normals[i] *= solid.open_[i];
				solid.model->Release_Ref();
			}
			s_shadeJobs.erase(s_shadeJobs.begin() + j);
		}
		return s_shadeJobs.empty();
	}

	/// the right side of the machine at the height of a hip
	Real findFlank( Real wide )
	{
		const Real one = wide / TANK_WIDE, at0 = s_tail + LEAN_AT * one;
		Real most = 0.0f;
		for (const Part& p : s_parts)
			for (Int i = 0; i < p.model->Get_Num_Sub_Objects(); ++i)
			{
				RenderObjClass *part = p.model->Get_Sub_Object(i);
				if (!part)
					continue;
				MeshModelClass *model = part->Class_ID() == RenderObjClass::CLASSID_MESH && part->Is_Not_Hidden_At_All() ? ((MeshClass *)part)->Peek_Model() : nullptr;
				if (model && !model->Get_Flag(MeshGeometryClass::SKIN))
				{
					const Matrix3D at = part->Get_Transform();
					const Vector3 *points = model->Get_Vertex_Array();
					const TriIndex *faces = model->Get_Polygon_Array();
					for (Int f = 0; f < model->Get_Polygon_Count(); ++f)			// faces: the skirts are large plates with few points
					{
						Vector3 v[3];
						for (Int k = 0; k < 3; ++k)
							Matrix3D::Transform_Vector(at, points[faces[f][k]], &v[k]);
						const Real x0 = min(v[0].X, min(v[1].X, v[2].X)), x1 = max(v[0].X, max(v[1].X, v[2].X)), z0 = min(v[0].Z, min(v[1].Z, v[2].Z)), z1 = max(v[0].Z, max(v[1].Z, v[2].Z));
						if (x1 > at0 - 0.25f * one && x0 < at0 + 0.25f * one && z1 > s_low + 0.75f * one && z0 < s_low + 1.2f * one)
							most = max(most, -min(v[0].Y, min(v[1].Y, v[2].Y)));
					}
				}
				part->Release_Ref();
			}
		return most;
	}

	/// the dark under two boots
	DynamicMeshClass *makeFeet( Real wide );

	void show( const ThingTemplate *thing, Int color, Bool house, const char *model, const char *animation, Bool tile, Int look = 0 )
	{
		freeParts(s_parts);
		freeMesh(s_contact);
		s_nozzles.clear();
		s_lamps.clear();
		s_shown = thing;
		s_color = color;
		s_look = look;
		if (!thing)
			return;
		if (model)
		{
			const std::string name = tile ? std::string(model) : bigName(model);
			if (RenderObjClass *made = W3DDisplay::m_assetManager->Create_Render_Obj(name.c_str(), thing->getAssetScale(), color))
			{
				if (name != model)
				{
					s_big = TRUE;
					fillBigTextures(made);
				}
				if (leans(name.c_str()))
					setLeaning(made, name);
				HAnimClass *anim = animation && !leans(name.c_str()) ? W3DDisplay::m_assetManager->Get_HAnim(animation) : nullptr;
				if (anim)
					made->Set_Animation(anim, 0.0f, RenderObjClass::ANIM_MODE_LOOP);
				REF_PTR_RELEASE(anim);
				for (Int i = made->Get_Num_Sub_Objects() - 1; i >= 0; --i)
					if (RenderObjClass *part = made->Get_Sub_Object(i))
					{
						std::string name = part->Get_Name();
						for (char& c : name)
							c = (char)toupper(c);
						if (name.find("MUZZLE") != std::string::npos)
							part->Set_Hidden(true);
						part->Release_Ref();
					}
				s_parts.push_back({ made, Matrix3D(1) });
			}
		}
		else
			addModels(bodyOf(thing), color, tile);
		// how large it is: what is seen, not the boxes for the mouse
		MinMaxAABoxClass all;
		Bool any = FALSE;
		for (Part& p : s_parts)
		{
			p.model->Set_Transform(p.at);
			const Int subs = p.model->Get_Num_Sub_Objects();
			for (Int i = 0; i < max(1, subs); ++i)
			{
				RenderObjClass *part = subs ? p.model->Get_Sub_Object(i) : p.model;
				if (!part)
					continue;
				if (part->Class_ID() == RenderObjClass::CLASSID_MESH && part->Is_Not_Hidden_At_All())
				{
					const AABoxClass box = part->Get_Bounding_Box();
					if (box.Extent.Length() < 400.0f)
					{
						if (any)
							all.Add_Box(box);
						else
							all.Init(box);
						any = TRUE;
					}
				}
				if (subs)
					part->Release_Ref();
			}
		}
		if (!any)
			all.Init(AABoxClass(Vector3(0, 0, 5), Vector3(12, 12, 5)));
		const AABoxClass box(all);
		s_size = max(house ? 25.0f : 5.0f, box.Extent.Length());
		s_low = thing->isKindOf(KINDOF_INFANTRY) && !house ? 0.0f : box.Center.Z - box.Extent.Z;		// the box of a man is larger than he is, his feet are at 0
		s_middle = box.Extent.Z;
		s_tail = box.Center.X - box.Extent.X;
		s_tip = box.Center.X + box.Extent.X;
		s_tall = 2.0f * s_middle;
		if (thing->isKindOf(KINDOF_INFANTRY) && !house && !s_parts.empty())
		{
			for (Int i = 0; i < s_parts.front().model->Get_Num_Bones(); ++i)
			{
				const char *name = s_parts.front().model->Get_Bone_Name(i);
				if (name && (strstr(name, "HEAD") || strstr(name, "Head")))
				{
					s_tall = max(1.0f, s_parts.front().model->Get_Bone_Transform(i).Get_Translation().Z * 1.12f);
					break;
				}
			}
			if (leans(s_parts.front().model->Get_Name()))
				s_tall = 1.80f * 4.6f * thing->getAssetScale();		// made at the size of the machines
			if (!tile)
				s_contact = makeFeet(s_tall * 0.26f);
		}
		else if (!tile && !thing->isKindOf(KINDOF_AIRCRAFT))
		{
			s_contact = makeContact(s_parts, box, s_low);
			s_flank = house ? 0.0f : findFlank(2.0f * box.Extent.Y);
			const char *name = s_parts.empty() ? nullptr : s_parts.front().model->Get_Name();
			if (name && !house && strlen(name) > 2 && !_stricmp(name + strlen(name) - 2, "HD"))
			{
				const UnsignedInt began = timeGetTime();
				beginShade(box, s_low);
				if (UASelfTest_on())
					fprintf(stderr, "[SELFTEST] armory: shade of %s asked for in %u ms\n", name, (unsigned)(timeGetTime() - began));
			}
		}
		findNozzles();
		if (!tile && !house && !thing->isKindOf(KINDOF_INFANTRY))
			findLamps(thing->isKindOf(KINDOF_AIRCRAFT));
	}

	void start()
	{
		if (s_scene)
			return;
		s_scene = NEW_REF(SimpleSceneClass, ());
		s_dark = NEW_REF(SimpleSceneClass, ());
		s_dark->Set_Ambient_Light(Vector3(0, 0, 0));
		s_sun = NEW_REF(LightClass, (LightClass::DIRECTIONAL));
		s_back = NEW_REF(LightClass, (LightClass::DIRECTIONAL));
		s_scene->Add_Render_Object(s_sun);
		s_scene->Add_Render_Object(s_back);
		s_camera = NEW_REF(CameraClass, ());
	}

	void aim( LightClass *light, const Vector3& way, const Rgb& color )
	{
		Matrix3D m;
		m.Set(Vector3(1, 0, 0), Vector3(0, 1, 0), way, Vector3(0, 0, 0));
		light->Set_Ambient(Vector3(0, 0, 0));
		light->Set_Diffuse(Vector3(color.r, color.g, color.b));
		light->Set_Specular(Vector3(0, 0, 0));
		light->Set_Transform(m);
	}

	Color tint( const Rgb& c, Real alpha = 1.0f )
	{
		return GameMakeColor((Int)(255.0f * min(1.0f, c.r)), (Int)(255.0f * min(1.0f, c.g)), (Int)(255.0f * min(1.0f, c.b)), (Int)(255.0f * alpha));
	}

	/// everything behind the ground; horizon: its place on the display
	void drawSky( const Mood& mood, Int horizon, Real shift )
	{
		const Int W = TheDisplay->getWidth(), H = TheDisplay->getHeight();
		const Image *sky = TheMappedImageCollection->findImageByName("UA_S1Sky"), *trees = TheMappedImageCollection->findImageByName("UA_S1Far");
		const Real picture = sky ? mood.picture : 0.0f;
		if (picture < 1.0f)
		{
			const Int parts = 48;
			for (Int i = 0; i < parts; ++i)
			{
				const Int y0 = horizon * i / parts, y1 = horizon * (i + 1) / parts;
				const Real t = powf((i + 0.5f) / parts, 1.3f);
				TheDisplay->drawFillRect(0, y0, W, y1 - y0, tint(mix(mood.above, mood.horizon, t)));
			}
		}
		if (picture > 0.0f)
		{
			// the sun of the picture stands just over the horizon
			const Int h = max(H, (Int)(horizon / 0.55f) + 2), w = max(W + W / 8, h * 2), x = (W - w) / 2 + (Int)(shift * W * 0.02f);
			TheDisplay->drawImage(sky, x, horizon - (Int)(h * 0.55f), x + w, horizon - (Int)(h * 0.55f) + h, GameMakeColor(255, 255, 255, (Int)(255.0f * picture)));
		}
		TheDisplay->drawFillRect(0, horizon, W, H - horizon, tint(mood.horizon));
		if (trees)
		{
			const Int h = H * 44 / 100, w = max(W + W / 8, h * 3), x = (W - w) / 2 + (Int)(shift * W * 0.04f), y = horizon - (Int)(h * 0.80f);
			TheDisplay->drawImage(trees, x, y, x + w, y + h, tint(mood.trees));
			const Int steps = 24;
			for (Int i = 0; i < steps; ++i)			// the air is thicker near the ground
			{
				const Int y0 = y + h * i / steps, y1 = y + h * (i + 1) / steps;
				if (y1 > 0 && y0 < horizon + h / 5)
					TheDisplay->drawFillRect(0, max(0, y0), W, y1 - max(0, y0), tint(mood.horizon, min(1.0f, mood.veil * (0.35f + 1.1f * i / steps))));
			}
		}
	}

	void drawRain( Real seconds, Real strength )
	{
		const Int W = TheDisplay->getWidth(), H = TheDisplay->getHeight();
		for (Int i = 0; i < 260; ++i)
		{
			const Real near_ = noise(i, 1), speed = 1.5f + 1.5f * near_, len = H * (0.025f + 0.05f * near_);
			const Real t = seconds * speed + noise(i, 2) * 7.0f, fall = t - floorf(t);
			const Real x = noise(i, 3 + ((Int)floorf(t) & 1023)) * W * 1.1f - fall * H * 0.06f, y = fall * (H + 2.0f * len) - len;
			TheDisplay->drawLine((Int)x, (Int)y, (Int)(x - len * 0.06f), (Int)(y + len), near_ > 0.75f ? max(1.0f, H / 720.0f) : 1.0f, GameMakeColor(200, 214, 224, (Int)((26 + 62 * near_) * strength)));
		}
	}

	void drawFog( Real seconds, const Mood& mood, Real strength )
	{
		const Int W = TheDisplay->getWidth(), H = TheDisplay->getHeight();
		TheDisplay->drawFillRect(0, 0, W, H, tint(mood.horizon, 0.16f * strength));
		if (const Image *smoke = TheMappedImageCollection->findImageByName("UA_S1Smoke"))
			for (Int i = 0; i < 3; ++i)
			{
				const Int w = W * 13 / 10, h = H * (34 + 12 * i) / 100;
				const Real drift = seconds * (0.006f + 0.005f * i) + 0.37f * i, x = (drift - floorf(drift)) * 2.0f - 1.0f;
				for (Int k = -1; k <= 1; ++k)
				{
					const Int x0 = (Int)((x + k * 1.3f) * W);
					if (x0 < W && x0 + w > 0)
						TheDisplay->drawImage(smoke, x0, H * (18 + 14 * i) / 100, x0 + w, H * (18 + 14 * i) / 100 + h, tint(mood.horizon, 0.20f * strength));
				}
			}
	}

	void render( SceneClass *scene, std::initializer_list<RenderObjClass *> what, Bool clearDepth = FALSE )
	{
		for (RenderObjClass *o : what)
			if (o)
				scene->Add_Render_Object(o);
		WW3D::Render(scene, s_camera, false, clearDepth);
		for (RenderObjClass *o : what)
			if (o)
				scene->Remove_Render_Object(o);
	}

	/// the sky is measured in distances of the camera from the machine, so it looks the same behind a drone and behind a bomber
	struct High { Rgb lit; Real grow; Rgb land; };		// colour of the clouds, their size, light on the land
	const High HIGH[UADIO_COUNT] =
	{
		{ { 1.0f, 1.0f, 1.0f }, 1.0f, { 1.0f, 1.0f, 1.0f } },
		{ { 1.0f, 1.0f, 1.0f }, 1.0f, { 0.86f, 0.62f, 0.46f } },
		{ { 0.27f, 0.34f, 0.52f }, 1.0f, { 0.10f, 0.14f, 0.23f } },
		{ { 0.42f, 0.46f, 0.50f }, 1.4f, { 0.38f, 0.43f, 0.45f } },
		{ { 1.0f, 0.95f, 0.90f }, 1.1f, { 0.70f, 0.72f, 0.72f } },
	};

	/// all that makes a weather. One goes over into the other, nothing jumps
	/// what metal and glass of the large models mirror: the sky above, its edge, the land below; on the field and high in the air
	struct Mirror { Rgb above, horizon, below; };
	const Mirror MIRRORS[2][UADIO_COUNT] =
	{
		{
			{ { 0.33f, 0.50f, 0.66f }, { 0.76f, 0.82f, 0.84f }, { 0.30f, 0.30f, 0.22f } },
			{ { 0.52f, 0.48f, 0.50f }, { 0.99f, 0.80f, 0.50f }, { 0.24f, 0.18f, 0.12f } },
			{ { 0.05f, 0.08f, 0.15f }, { 0.24f, 0.30f, 0.42f }, { 0.05f, 0.06f, 0.07f } },
			{ { 0.40f, 0.44f, 0.48f }, { 0.60f, 0.64f, 0.66f }, { 0.16f, 0.17f, 0.15f } },
			{ { 0.62f, 0.64f, 0.65f }, { 0.76f, 0.77f, 0.76f }, { 0.34f, 0.35f, 0.32f } },
		},
		{
			{ { 0.24f, 0.42f, 0.66f }, { 0.82f, 0.88f, 0.92f }, { 0.34f, 0.38f, 0.32f } },
			{ { 0.42f, 0.40f, 0.52f }, { 1.00f, 0.74f, 0.42f }, { 0.38f, 0.26f, 0.16f } },
			{ { 0.05f, 0.09f, 0.20f }, { 0.28f, 0.36f, 0.54f }, { 0.04f, 0.06f, 0.10f } },
			{ { 0.34f, 0.38f, 0.42f }, { 0.58f, 0.62f, 0.65f }, { 0.24f, 0.28f, 0.29f } },
			{ { 0.46f, 0.54f, 0.66f }, { 1.00f, 0.88f, 0.72f }, { 0.72f, 0.69f, 0.66f } },
		},
	};

	struct Air { Mood mood; High high; Mirror mirrors[2]; Real evening, night, rain, fog; };
	Air s_air, s_before;

	Air airOf( Int weather ) { return { MOODS[weather], HIGH[weather], { MIRRORS[0][weather], MIRRORS[1][weather] }, weather == UADIO_EVENING ? 1.0f : 0.0f, weather == UADIO_NIGHT ? 1.0f : 0.0f, weather == UADIO_RAIN ? 1.0f : 0.0f, weather == UADIO_FOG ? 1.0f : 0.0f }; }

	Mirror mix( const Mirror& a, const Mirror& b, Real t ) { return { mix(a.above, b.above, t), mix(a.horizon, b.horizon, t), mix(a.below, b.below, t) }; }

	Air mix( const Air& a, const Air& b, Real t )
	{
		const Mood& m = a.mood; const Mood& n = b.mood;
		return { { mix(m.above, n.above, t), mix(m.horizon, n.horizon, t), mix(m.picture, n.picture, t), mix(m.trees, n.trees, t), mix(m.veil, n.veil, t), mix(m.ambient, n.ambient, t), mix(m.sun, n.sun, t), mix(m.back, n.back, t),
				mix(m.height, n.height, t), mix(m.side, n.side, t), mix(m.ground, n.ground, t), mix(m.shade, n.shade, t), mix(m.reach, n.reach, t) },
			{ mix(a.high.lit, b.high.lit, t), mix(a.high.grow, b.high.grow, t), mix(a.high.land, b.high.land, t) },
			{ mix(a.mirrors[0], b.mirrors[0], t), mix(a.mirrors[1], b.mirrors[1], t) },
			mix(a.evening, b.evening, t), mix(a.night, b.night, t), mix(a.rain, b.rain, t), mix(a.fog, b.fog, t) };
	}

	Bool skyReady( Int weather );

	/// a change of weather, machine or soldier: the picture as it was goes softly over into the new one, light and shadows with it. FALSE: that cannot be done here
	Bool goOver( Real seconds )
	{
		if (!s_oldNew)
		{
			if (!TheW3DPostProcess || !TheW3DPostProcess->keepCanvas())
				return FALSE;
			s_oldFor = max(seconds, s_old * s_oldFor);			// one that is under way lies in it too and is not hurried
			s_oldNew = TRUE;
		}
		s_oldFor = max(s_oldFor, seconds);
		s_old = 1.0f;
		return TRUE;
	}

	const Real WEATHER_TIME = 1.6f, CHANGE_TIME = 0.30f;

	void breathe( Int weather, Real seconds )
	{
		enum { NOTHING = -1 };
		if (s_weather == NOTHING)
		{
			s_weather = weather;
			s_air = airOf(weather);
			s_change = -1.0f;
			s_dyed = FALSE;
			return;
		}
		if (weather == s_weather)
			s_wanted = 0.0f;
		else if ((s_flies && !skyReady(weather) || s_hall && !uaHallReady(weather)) && (s_wanted == 0.0f || (seconds >= s_wanted && seconds < s_wanted + 3.0f)))
		{
			if (s_wanted == 0.0f)
				s_wanted = seconds;
			return;				// the new sky is still being read, the old one stays
		}
		else if (goOver(WEATHER_TIME))
		{
			s_weatherBefore = s_weather = weather;
			s_air = airOf(weather);
			s_gone = 1.0f;
			s_change = -1.0f;
			s_wanted = 0.0f;
			s_dyed = FALSE;
			return;
		}
		else
		{
			s_weatherBefore = s_weather;
			s_gone = 0.0f;
			s_weather = weather;
			s_before = s_air;
			s_change = seconds;
		}
		if (s_change < 0.0f)
			return;
		const Real t = (seconds - s_change) / 1.1f;
		s_air = t >= 1.0f || t < 0.0f ? airOf(weather) : mix(s_before, airOf(weather), step(0.0f, 1.0f, t));
		s_gone = t >= 1.0f || t < 0.0f ? 1.0f : step(0.0f, 1.0f, t);
		s_dyed = FALSE;
		if (t >= 1.0f || t < 0.0f)
			s_change = -1.0f;
	}

	DynamicMeshClass *flatMesh( Int polys, const char *texture, Int points = 0 )
	{
		DynamicMeshClass *mesh = NEW_REF(DynamicMeshClass, (polys, points ? points : polys * 2));
		VertexMaterialClass *material = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
		ShaderClass shader = texture ? ShaderClass::_PresetAlphaShader : ShaderClass::_PresetAlphaSolidShader;
		shader.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
		shader.Set_Depth_Compare(ShaderClass::PASS_ALWAYS);
		shader.Set_Depth_Mask(ShaderClass::DEPTH_WRITE_DISABLE);
		mesh->Set_Vertex_Material(material, true);
		if (texture)
		{
			TextureClass *t = W3DDisplay::m_assetManager->Get_Texture(texture);
			mesh->Set_Texture(t, true);
			REF_PTR_RELEASE(t);
		}
		mesh->Set_Shader(shader);
		REF_PTR_RELEASE(material);
		return mesh;
	}

	DynamicMeshClass *makeFeet( Real wide )
	{
		enum { AROUND = 24, RINGS = 6 };
		DynamicMeshClass *mesh = flatMesh(AROUND * RINGS * 2, nullptr);
		for (Int k = 0; k < RINGS; ++k)
		{
			mesh->Begin_Tri_Strip();
			for (Int i = 0; i <= AROUND; ++i)
				for (Int side = 0; side < 2; ++side)
				{
					const Real t = (Real)(k + side) / RINGS, turn = i * 6.2832f / AROUND;
					mesh->Color(0.0f, 0.0f, 0.0f, 0.62f * (1.0f - t) * (1.0f - t));
					mesh->Location(cosf(turn) * t * wide * 0.8f, sinf(turn) * t * wide, 0.0f);
					mesh->End_Vertex();
				}
			mesh->End_Tri_Strip();
		}
		return mesh;
	}

	/// The sky behind an aircraft, from far to near: what is behind everything (UA_ArSky), the land, clouds up to the horizon (UA_ArBank), single
	/// clouds that go by. The pictures are made by tools/armory/sky
	const char *const SKY_NAMES[UADIO_COUNT] = { "Day", "Evening", "Night", "Rain", "Fog" };

	TextureClass *picture( const char *start, const char *end )
	{
		char name[32];
		snprintf(name, sizeof(name), "UA_Ar%s%s.tga", start, end);
		return W3DDisplay::m_assetManager->Get_Texture(name);
	}

	/// every picture of the sky of this weather: TRUE for all that are used
	template <class Use> void eachOfSky( Int weather, Use use )
	{
		auto one = [&]( const char *start, const char *end ) { if (TextureClass *t = picture(start, end)) { use(t); t->Release_Ref(); } };
		one("Sky", SKY_NAMES[weather]);
		if (weather != UADIO_RAIN)
			one("Bank", SKY_NAMES[weather]);
		one(weather == UADIO_EVENING ? "PuffLow" : "Puff", "");
		if (weather == UADIO_FOG)
			one("Deck", "");
		for (const char *n : { "0", "1" })
		{
			one("Land", n);
			one("Wet", n);
			if (weather == UADIO_NIGHT || weather == UADIO_RAIN)
				one("Lamp", n);
		}
	}

	/// TRUE: the sky can be shown without a hole in it. It is read beside the game
	Bool skyReady( Int weather )
	{
		Bool all = TRUE;
		eachOfSky(weather, [&]( TextureClass *t )
		{
			if (!t->Is_Initialized())
			{
				t->Init();
				all = all && t->Is_Initialized();
			}
		});
		s_sky = TRUE;
		return all;
	}

	void dropSky()
	{
		if (s_sky && W3DDisplay::m_assetManager)
			for (Int i = 0; i < UADIO_COUNT; ++i)
				eachOfSky(i, []( TextureClass *t ) { t->Invalidate(); });
		s_sky = FALSE;
	}

	/// a part of the sphere around the eye with a picture of the sky: 60 degrees wide, from 35 above the horizon to 7 below it
	void drawDome( const char *start, Int weather, const Vector3& eye, Real far_, Real wide, Real cover )
	{
		enum { ACROSS = 20, DOWN = 16 };
		TextureClass *texture = picture(start, SKY_NAMES[weather]);
		if (!texture)
			return;
		texture->Get_Filter().Set_U_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_CLAMP);
		texture->Get_Filter().Set_V_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_CLAMP);
		REF_PTR_RELEASE(texture);
		char name[32];
		snprintf(name, sizeof(name), "UA_Ar%s%s.tga", start, SKY_NAMES[weather]);
		DynamicMeshClass *mesh = flatMesh(DOWN * ACROSS * 2, name, DOWN * (ACROSS + 1) * 2);
		const Real turn = (Real)WWMATH_PI / 180.0f;
		// the last row is drawn down to the feet, so that nothing is empty behind the land
		auto up = []( Int row ) { return row == DOWN ? -80.0f : 35.0f - 42.0f * row / (DOWN - 1); };
		for (Int row = 0; row < DOWN; ++row)
		{
			mesh->Begin_Tri_Strip();
			for (Int i = 0; i <= ACROSS; ++i)
				for (Int k = 0; k < 2; ++k)
				{
					const Real side = (60.0f * i / ACROSS - 30.0f) * wide * turn, high = up(row + k) * turn;
					mesh->Color(1.0f, 1.0f, 1.0f, cover);
					mesh->UV((Real)i / ACROSS, min(1.0f, (Real)(row + k) / (DOWN - 1)));
					mesh->Location(eye.X + sinf(side) * cosf(high) * far_, eye.Y + cosf(side) * cosf(high) * far_, eye.Z + sinf(high) * far_);
					mesh->End_Vertex();
				}
			mesh->End_Tri_Strip();
		}
		render(s_dark, { mesh });
		freeMesh(mesh);
	}

	enum LandKind { LAND_FIELDS, LAND_WATER, LAND_LAMPS, LAND_DECK };

	/// the land far below in squares of two kinds that fit each other. Far away it fades, there the sky behind it has the colour of the haze
	void drawLand( const Vector3& eye, Real unit, LandKind kind, Real wide )
	{
		enum { PARTS = 6, MOST = 2600 };
		const Bool deck = kind == LAND_DECK;
		const Real tile = deck ? 40.0f : 96.0f, cell = tile / PARTS, deep = deck ? 8.0f : 19.0f, reach = deck ? 150.0f : 620.0f;
		const Real turnX = 0.93f, turnY = 0.37f;			// the fields lie at an angle to the way of the camera
		const Air& air = s_air;
		const Real day = max(0.0f, 1.0f - air.evening - air.night - air.rain - air.fog);
		const Real goneX = s_flown.X * turnX + s_flown.Y * turnY, goneY = -s_flown.X * turnY + s_flown.Y * turnX;
		const Int homeX = (Int)floorf(goneX / cell), homeY = (Int)floorf(goneY / cell), rows = (Int)(reach / cell) + 1;
		static const char *const NAMES[4] = { "Land", "Wet", "Lamp", "Deck" };
		for (Int sort = 0; sort < (deck ? 1 : 2); ++sort)
		{
			char name[32];
			snprintf(name, sizeof(name), deck ? "UA_Ar%s.tga" : "UA_Ar%s%d.tga", NAMES[kind], sort);
			DynamicMeshClass *mesh = flatMesh(MOST * 2, name);
			if (kind == LAND_WATER || kind == LAND_LAMPS)
			{
				ShaderClass shader = ShaderClass::_PresetAdditiveShader;
				shader.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
				shader.Set_Primary_Gradient(ShaderClass::GRADIENT_MODULATE);
				shader.Set_Depth_Compare(ShaderClass::PASS_ALWAYS);
				shader.Set_Depth_Mask(ShaderClass::DEPTH_WRITE_DISABLE);
				mesh->Set_Shader(shader);
			}
			Int made = 0;
			for (Int j = -rows; j < rows; ++j)
				for (Int i = -rows; i < rows; ++i)
				{
					const Int a = i + homeX, b = j + homeY;
					const Int tileX = (Int)floorf((Real)a / PARTS), tileY = (Int)floorf((Real)b / PARTS);
					if (!deck && (noise(tileX, tileY + 40) > 0.5f ? 1 : 0) != sort)
						continue;
					const Real x0 = a * cell - goneX, y0 = b * cell - goneY, mx = x0 + cell * 0.5f, my = y0 + cell * 0.5f, cx = mx * turnX - my * turnY, cy = mx * turnY + my * turnX;
					if (cy < -cell || cy > reach || fabsf(cx) > max(cy, deep) * wide + cell || made >= MOST)		// not on the display
						continue;
					++made;
					mesh->Begin_Tri_Strip();
					for (Int k = 0; k < 4; ++k)
					{
						const Int p = k & 1, q = k >> 1;
						const Real lx = x0 + p * cell, ly = y0 + q * cell, x = lx * turnX - ly * turnY, y = lx * turnY + ly * turnX, far_ = sqrtf(x * x + y * y);
						const Real own = soft((a + p) * 0.31f + 100.0f, (b + q) * 0.31f), shade = step(0.36f, 0.62f, soft((a + p) * 0.45f - s_last * 0.02f, (b + q) * 0.45f + 70.0f));
						const Real fade = expf(-far_ / (deck ? 90.0f : 330.0f - 190.0f * air.rain)) * (1.0f - step(reach * 0.6f, reach * 0.97f, far_));
						Rgb c;
						if (kind == LAND_FIELDS)
						{
							const Real l = (0.88f + 0.24f * own) * mix(1.0f, mix(0.60f, 1.04f, shade), day + 0.6f * air.evening);		// shadows of the clouds
							c = { air.high.land.r * l, air.high.land.g * l, air.high.land.b * l };
						}
						else if (kind == LAND_WATER)
						{
							// it shines where it lies towards the light, else it shows the sky
							const Real toSun = expf(-powf((atan2f(x, y) - 0.218f) / 0.16f, 2.0f)), toMoon = expf(-powf((atan2f(x, y) + 0.183f) / 0.13f, 2.0f));
							c = { 0.10f * day + (0.30f + 0.70f * toSun) * air.evening + 0.36f * toMoon * air.night + 0.16f * air.rain, 0.16f * day + (0.17f + 0.55f * toSun) * air.evening + 0.44f * toMoon * air.night + 0.18f * air.rain,
								0.20f * day + (0.12f + 0.22f * toSun) * air.evening + 0.60f * toMoon * air.night + 0.20f * air.rain };
						}
						else if (kind == LAND_LAMPS)
						{
							const Real l = (air.night + 0.35f * air.rain) * min(1.0f, 1.7f * powf(fade, -0.45f));		// lamps shine farther than the land
							c = { l, l, l };
						}
						else
						{
							const Real toSun = expf(-powf((atan2f(x, y) - 0.209f) / 0.30f, 2.0f));
							c = mix(mix(Rgb{ 0.66f, 0.70f, 0.78f }, Rgb{ 0.90f, 0.87f, 0.85f }, own), Rgb{ 1.0f, 0.90f, 0.76f }, toSun * 0.75f);
						}
						Real cover = deck ? air.fog * step(0.028f, 0.115f, atanf(deep / max(1.0f, far_))) : fade;
						if (kind == LAND_WATER || kind == LAND_LAMPS)
						{
							c = { c.r * fade, c.g * fade, c.b * fade };
							cover = 1.0f;
						}
						mesh->Color(min(1.0f, c.r), min(1.0f, c.g), min(1.0f, c.b), cover);
						mesh->UV((Real)(a - tileX * PARTS + p) / PARTS, (Real)(b - tileY * PARTS + q) / PARTS);
						mesh->Location(eye.X + x * unit, eye.Y + y * unit, eye.Z - deep * unit);
						mesh->End_Vertex();
					}
					mesh->End_Tri_Strip();
				}
			if (made)
				render(s_dark, { mesh });
			freeMesh(mesh);
		}
	}

	/// single clouds with parallax. before: thin rags between us and the machine, it flies through them
	void drawClouds( const Vector3& eye, Real unit, Bool before )
	{
		enum { MOST = 84, RAGS = 5 };
		struct Cloud { Real x, y, z, wide, alpha; Int kind; };
		std::vector<Cloud> list;
		const Air& air = s_air;
		const Real wideBox = before ? 9.0f : 34.0f, longBox = 34.0f, open = 1.0f - air.fog;
		for (Int n = 0; n < (before ? RAGS : MOST); ++n)
		{
			Cloud c;
			const Real x = noise(n, 21) - s_flown.X * (before ? 1.6f : 1.0f) / wideBox, y = noise(n, 22) - s_flown.Y / longBox;
			c.x = (x - floorf(x) - 0.5f) * wideBox;
			if (before)
			{
				c.y = 0.55f + 0.35f * noise(n, 26);
				c.z = (noise(n, 24) - 0.5f) * 0.5f;
				c.wide = 1.1f + 0.9f * noise(n, 23);
				c.kind = 6 + (n & 1);
				c.alpha = (0.26f + 0.20f * noise(n, 27)) * (1.0f - step(wideBox * 0.40f, wideBox * 0.49f, fabsf(c.x)));
				list.push_back(c);
				continue;
			}
			c.y = (y - floorf(y)) * longBox;
			const Bool low = n % 7 < 4, rag = n % 7 == 6;
			c.wide = (2.8f + 5.0f * noise(n, 23) * noise(n, 28)) * (rag ? 0.8f : 1.0f) * air.high.grow;
			c.z = low ? -1.7f - 2.6f * noise(n, 24) - c.wide * 0.15f : rag ? (noise(n, 24) - 0.6f) * 2.2f : 1.3f + 6.0f * noise(n, 24);
			c.kind = rag ? 6 + (n & 1) : low ? (Int)(noise(n, 25) * 5.99f) : 2 + (Int)(noise(n, 25) * 3.99f);
			// they come and go softly at the ends of the box
			c.alpha = (1.0f - step(longBox - 9.0f, longBox - 1.0f, c.y)) * (1.0f - step(wideBox * 0.40f, wideBox * 0.49f, fabsf(c.x)));
			c.alpha *= rag ? step(1.05f, 1.6f, c.y) * 0.75f * mix(0.30f, 1.0f, open) : step(1.6f, 4.0f, c.y);			// nothing thick may stand between us and the machine
			// over the fog they are the tops that stand out of the white sea: from the lower ones half stay, the higher ones go
			const Bool top = low && n % 2;
			if (!rag)
				c.alpha *= mix(top ? 1.0f : 0.0f, 1.0f, open) * (low ? 1.0f : 1.0f - air.rain);
			if (top)
				c.z = mix(-8.0f + c.wide * 0.13f, c.z, open);
			if (c.alpha > 0.01f)
				list.push_back(c);
		}
		std::sort(list.begin(), list.end(), []( const Cloud& a, const Cloud& b ) { return a.y > b.y; });
		for (Int light = 0; light < 2; ++light)				// two pictures of the same clouds: under a high sun and under a low one
		{
			const Real share = light ? air.evening + 0.35f * air.fog : 1.0f - air.evening - 0.35f * air.fog;
			if (share <= 0.0f)
				continue;
			DynamicMeshClass *mesh = flatMesh(MOST * 2, light ? "UA_ArPuffLow.tga" : "UA_ArPuff.tga");
			for (const Cloud& c : list)
			{
				const Real haze = 0.75f * (1.0f - expf(-c.y / 26.0f)), u = (c.kind & 1) * 0.5f, v = (c.kind >> 1) * 0.25f;
				const Rgb t = air.high.lit;
				mesh->Begin_Tri_Strip();
				for (Int k = 0; k < 4; ++k)
				{
					const Bool up = k & 1, right = (k & 2) != 0;
					mesh->Color(t.r, t.g, t.b, c.alpha * (1.0f - haze) * share * (up || c.kind > 5 ? 1.0f : open));		// the foot of a top melts into the sea
					mesh->UV(u + (right ? 0.498f : 0.002f), v + (up ? 0.002f : 0.248f));
					mesh->Location(eye.X + (c.x + (right ? 0.5f : -0.5f) * c.wide * 1.35f) * unit, eye.Y + c.y * unit, eye.Z + (c.z + (up ? 0.25f : -0.25f) * c.wide * 1.35f) * unit);
					mesh->End_Vertex();
				}
				mesh->End_Tri_Strip();
			}
			render(s_dark, { mesh });
			freeMesh(mesh);
		}
	}

	/// behind an aircraft: the sky, land far below and clouds that go by
	void drawHigh( const UADiorama& what, const Vector3& eye, Real away, Real seconds )
	{
		const Real dt = min(0.1f, max(0.0f, seconds - s_last));
		s_last = seconds;
		if (!what.calm)
		{
			s_flown.X += cosf(what.yaw) * dt * 0.75f;		// it flies where its nose points
			s_flown.Y += sinf(what.yaw) * dt * 0.75f;
		}
		const Air& air = s_air;
		const Real shares[UADIO_COUNT] = { max(0.0f, 1.0f - air.evening - air.night - air.rain - air.fog), air.evening, air.night, air.rain, air.fog };
		const Real half = atanf(0.2607f * TheDisplay->getWidth() / TheDisplay->getHeight()), wide = max(1.0f, half * 180.0f / (Real)WWMATH_PI / 29.0f);		// on a very wide display the sky is stretched
		TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), tint(air.mood.horizon));
		TheDisplay->flush();
		s_camera->Set_Clip_Planes(max(1.0f, away * 0.05f), away * 800.0f);
		Real sum = 0.0f;
		for (Int i = 0; i < UADIO_COUNT; ++i)
			if (shares[i] > 0.0f)
			{
				sum += shares[i];
				drawDome("Sky", i, eye, away * 700.0f, wide, shares[i] / sum);		// together they always cover everything
			}
		const Real across = tanf(half) * 1.12f;
		drawLand(eye, away, LAND_FIELDS, across);
		drawLand(eye, away, LAND_WATER, across);
		if (air.night > 0.0f || air.rain > 0.0f)
			drawLand(eye, away, LAND_LAMPS, across);
		for (Int i = 0; i < UADIO_COUNT; ++i)
			if (shares[i] > 0.0f && i != UADIO_RAIN)
				drawDome("Bank", i, eye, away * 700.0f, wide, shares[i]);
		if (air.fog > 0.0f)
			drawLand(eye, away, LAND_DECK, across);
		drawClouds(eye, away, FALSE);
	}

	/// a ribbon along the stream that turns its flat side to the eye: full in the middle, nothing at the rims
	struct Slice { Vector3 at; Real wide; Rgb color; Real cover; };
	void ribbon( DynamicMeshClass *mesh, const std::vector<Slice>& list, const Vector3& along, const Vector3& eye )
	{
		for (Real rim : { -1.0f, 1.0f })
		{
			mesh->Begin_Tri_Strip();
			for (const Slice& s : list)
			{
				Vector3 across;
				Vector3::Cross_Product(along, eye - s.at, &across);
				across.Normalize();
				mesh->Color(s.color.r, s.color.g, s.color.b, s.cover);
				mesh->UV(0.0f, 0.0f);
				mesh->Location(s.at.X, s.at.Y, s.at.Z);
				mesh->End_Vertex();
				const Vector3 out = s.at + across * (rim * s.wide);
				mesh->Color(0.0f, 0.0f, 0.0f, 0.0f);
				mesh->UV(0.0f, 0.0f);
				mesh->Location(out.X, out.Y, out.Z);
				mesh->End_Vertex();
			}
			mesh->End_Tri_Strip();
		}
	}

	/// a round glow that faces the eye
	void glow( DynamicMeshClass *mesh, const Vector3& at, Real wide, const Rgb& color, Real cover )
	{
		enum { CORNERS = 20 };
		const Matrix3D look = s_camera->Get_Transform();
		const Vector3 right = look.Get_X_Vector(), up = look.Get_Y_Vector();
		mesh->Begin_Tri_Strip();
		for (Int k = 0; k <= CORNERS; ++k)
		{
			const Real turn = k * 2.0f * (Real)WWMATH_PI / CORNERS;
			const Vector3 out = at + right * (cosf(turn) * wide) + up * (sinf(turn) * wide);
			mesh->Color(0.0f, 0.0f, 0.0f, 0.0f);
			mesh->UV(0.0f, 0.0f);
			mesh->Location(out.X, out.Y, out.Z);
			mesh->End_Vertex();
			mesh->Color(color.r, color.g, color.b, cover);
			mesh->UV(0.0f, 0.0f);
			mesh->Location(at.X, at.Y, at.Z);
			mesh->End_Vertex();
		}
		mesh->End_Tri_Strip();
	}

	/// the fire of the engines and what it leaves behind. Colours are multiplied by the cover already: at night they add light only
	void drawFire( const Matrix3D& stand, const Vector3& eye, Real seconds )
	{
		if (s_nozzles.empty())
			return;
		enum { FLAME = 18, TRAIL = 36 };
		const Real dark = s_air.night, late = s_air.evening;
		const Real power = 0.88f + 0.12f * max(dark, late), cover = 0.80f - 0.55f * dark - 0.10f * late;
		DynamicMeshClass *mesh = flatMesh((Int)s_nozzles.size() * (4 * 2 * FLAME + 2 * 2 * TRAIL + 2 * 48), nullptr);
		ShaderClass shader = ShaderClass::_PresetAlphaSolidShader;
		shader.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
		shader.Set_Depth_Compare(ShaderClass::PASS_LEQUAL);
		shader.Set_Depth_Mask(ShaderClass::DEPTH_WRITE_DISABLE);
		shader.Set_Src_Blend_Func(ShaderClass::SRCBLEND_ONE);
		shader.Set_Dst_Blend_Func(ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA);
		mesh->Set_Shader(shader);
		const Vector3 back = -stand.Get_X_Vector();
		std::vector<Slice> list;
		for (size_t n = 0; n < s_nozzles.size(); ++n)
		{
			const Nozzle& nozzle = s_nozzles[n];
			Vector3 from;
			Matrix3D::Transform_Vector(stand, nozzle.at, &from);
			const Real wide = nozzle.wide, own = n * 2.1f;
			const Real shake = 1.0f + 0.05f * sinf(seconds * 41.0f + own) + 0.04f * sinf(seconds * 67.0f + own * 3.0f);

			// what stays in the air: warm at first, then only a pale haze that breaks up
			const Real far_ = max(34.0f * wide, s_size * 1.5f);
			list.clear();
			for (Int k = 0; k <= TRAIL; ++k)
			{
				const Real t = (Real)k / TRAIL, d = t * far_;
				const Real wave = 0.80f + 0.20f * sinf(d * 0.9f / wide - seconds * 23.0f + own) * sinf(d * 0.37f / wide - seconds * 11.0f);
				const Real full = (1.0f - t) * sqrtf(1.0f - t) * wave * step(0.0f, 0.08f, t) * mix(0.72f, 0.42f, dark);
				const Rgb warm = { 1.0f, 0.58f, 0.24f }, pale = mix(Rgb{ 0.95f, 0.90f, 0.86f }, Rgb{ 0.30f, 0.22f, 0.24f }, dark), c = mix(warm, pale, step(0.10f, 0.75f, t));
				list.push_back({ from + back * d, wide + (wide + s_size * 0.045f) * t, { c.r * full, c.g * full, c.b * full }, full * cover });
			}
			ribbon(mesh, list, back, eye);

			// the flame: an orange coat and a white core with the knots of a fast stream
			for (Int coat = 0; coat < 2; ++coat)
			{
				const Real length = wide * (coat ? 12.0f : 19.0f) * shake;
				list.clear();
				for (Int k = 0; k <= FLAME; ++k)
				{
					const Real t = (Real)k / FLAME, d = t * length;
					const Real knots = coat ? 0.80f + 0.20f * cosf(d * 3.4f / wide) : 1.0f;
					const Real full = (1.0f - t) * sqrtf(1.0f - t) * knots * power;
					const Rgb c = coat ? mix(Rgb{ 1.0f, 0.95f, 0.82f }, Rgb{ 1.0f, 0.70f, 0.30f }, t) : mix(Rgb{ 1.0f, 0.56f, 0.16f }, Rgb{ 0.95f, 0.26f, 0.06f }, t);
					const Real w = wide * (coat ? 0.62f - 0.42f * t : 1.10f + 0.35f * t * (1.0f - t) * 4.0f - 0.65f * t);
					list.push_back({ from + back * (d - 0.25f * wide), w, { c.r * full, c.g * full, c.b * full }, full * cover });
				}
				ribbon(mesh, list, back, eye);
			}
			const Real halo = (0.12f + 0.38f * dark + 0.24f * late) * shake;
			glow(mesh, from + back * (0.5f * wide), wide * (3.0f + 1.2f * dark), { halo, halo * 0.50f, halo * 0.16f }, 0.0f);
			glow(mesh, from + back * (0.1f * wide), wide * 1.05f, { power, power * 0.80f, power * 0.48f }, power * cover);
		}
		render(s_dark, { mesh });
		freeMesh(mesh);
	}

	void swapShown( Shown& other );

	/// soft things over the whole display: they come after the scene has been made smaller, large they would only cost
	void drawMist( const UADiorama& what )
	{
		const Real drift = what.calm ? 5.0f : (timeGetTime() & 0xffffff) / 1000.0f;
		if (!s_flies && !s_hall && s_air.fog > 0.0f)
			drawFog(drift, s_air.mood, s_air.fog);
		if (s_veil > 0.0f)
			TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), tint(s_air.mood.horizon, step(0.0f, 1.0f, s_veil)));
	}

	/// the renderer keeps the light right on a model of another size only if it knows about it
	void resize( RenderObjClass *model, Real size )
	{
		model->Set_ObjectScale(size);
		for (Int i = 0; i < model->Get_Num_Sub_Objects(); ++i)
			if (RenderObjClass *part = model->Get_Sub_Object(i))
			{
				part->Set_ObjectScale(size);
				part->Release_Ref();
			}
	}

	/// TRUE: all its textures are there, so it can stand in the picture without white or blurred parts
	Bool dressed( const std::vector<Part>& parts )
	{
		Bool all = TRUE;
		for (const Part& p : parts)
			for (Int i = 0; i < p.model->Get_Num_Sub_Objects(); ++i)
				if (RenderObjClass *part = p.model->Get_Sub_Object(i))
				{
					MaterialInfoClass *material = part->Class_ID() == RenderObjClass::CLASSID_MESH && part->Is_Not_Hidden_At_All() ? part->Get_Material_Info() : nullptr;
					for (Int k = 0; material && k < material->Texture_Count(); ++k)
						if (TextureClass *texture = material->Peek_Texture(k))
						{
							all = uaMetalReady(texture->Get_Texture_Name()) && all;
							if (!texture->Is_Initialized())
							{
								texture->Init();		// asks for it, it is read beside the game
								all = all && texture->Is_Initialized();
							}
						}
					REF_PTR_RELEASE(material);
					part->Release_Ref();
				}
		return all;
	}

	// ---- what a soldier wears besides
	Int s_gearAsked = -1;

	Bool thereIs( const std::string& model ) { return model.size() <= 15 && TheFileSystem->doesFileExist(("Art\\W3D\\" + model + ".w3d").c_str()); }

	/// stem: the model of the match. Goggles and night sight sit on the helmet, so each helmet has its own
	Int gearThere( const std::string& stem, Int worn )
	{
		const Bool other = (worn & UAWEAR_HELMET) != 0 && thereIs(stem + "HDH1");
		return (thereIs(stem + "HDG1") ? UAWEAR_GLASSES : 0) | (thereIs(stem + (other ? "HDJ2" : "HDG2")) ? UAWEAR_GOGGLES : 0) | (thereIs(stem + (other ? "HDJ3" : "HDG3")) ? UAWEAR_NIGHT : 0) | (thereIs(stem + "HDH1") ? UAWEAR_HELMET : 0);
	}

	Int gear( const ThingTemplate *man, const char *model, Int worn )
	{
		std::string stem = model ? model : "";
		if (!model)
		{
			const ThingTemplate *body = bodyOf(man);
			const ModuleInfo& draws = body->getDrawModuleInfo();
			for (Int i = 0; i < draws.getCount() && stem.empty(); ++i)
				if (const W3DModelDrawModuleData *data = dynamic_cast<const W3DModelDrawModuleData *>(draws.getNthData(i)))
					if (const ModelConditionInfo *state = data->findBestInfo(atRest(body)))
						stem = state->m_modelName.str();
		}
		return !stem.empty() && thereIs(stem + "HDL") ? gearThere(stem, worn) : 0;
	}

	std::string stemOf( const std::vector<Part>& man )
	{
		const std::string name = man.empty() ? "" : man.front().model->Get_Name();
		return leans(name.c_str()) ? name.substr(0, name.size() - 3) : std::string();
	}

	std::vector<Part> readGear( const Shown& man, Int worn )
	{
		std::vector<Part> made;
		const std::string stem = stemOf(man.parts);
		if (stem.empty())
			return made;
		worn &= gearThere(stem, worn);
		const std::string own = worn & UAWEAR_HELMET ? "HDJ" : "HDG";
		const std::string names[] = { worn & UAWEAR_HELMET ? stem + "HDH1" : "", worn & UAWEAR_GOGGLES ? stem + own + "2" : worn & UAWEAR_GLASSES ? stem + "HDG1" : "", worn & UAWEAR_NIGHT ? stem + own + "3" : "" };
		for (const std::string& name : names)
			if (RenderObjClass *model = name.empty() ? nullptr : W3DDisplay::m_assetManager->Create_Render_Obj(name.c_str(), man.thing->getAssetScale(), man.color))
			{
				fillBigTextures(model);
				made.push_back({ model, Matrix3D(1) });
			}
		return made;
	}

	/// he takes off what he wore and gets these
	void putOn( Shown& man, std::vector<Part>& things, Int worn )
	{
		std::vector<Part> old(man.parts.begin() + 1, man.parts.end());
		man.parts.resize(1);
		freeParts(old);
		const Bool other = !things.empty() && strstr(things.front().model->Get_Name(), "HDH1") != nullptr;
		for (const char *part : { "HELMET", "HEADSET", "HOUSECOLOR03" })
			hidePart(man.parts.front().model, part, other);
		man.parts.insert(man.parts.end(), things.begin(), things.end());
		things.clear();
		man.gear = worn;
	}

	void dressMan( Int worn )
	{
		if (stemOf(s_man.parts).empty() || worn == s_man.gear)
		{
			freeParts(s_gearNext);
			s_gearAsked = -1;
			return;
		}
		if (s_gearAsked != worn)
		{
			freeParts(s_gearNext);
			s_gearNext = readGear(s_man, worn);
			s_gearAsked = worn;
		}
		if (dressed(s_gearNext))
		{
			goOver(CHANGE_TIME);
			putOn(s_man, s_gearNext, worn);
			s_gearAsked = -1;
		}
	}

	/// his things move with his head: the same moment of the same movement
	void moveGear()
	{
		if (s_man.parts.size() < 2)
			return;
		HLodClass *body = s_man.parts.front().model->Class_ID() == RenderObjClass::CLASSID_HLOD ? (HLodClass *)s_man.parts.front().model : nullptr;
		Real frame = 0.0f, much = 1.0f;
		Int frames = 0, mode = 0;
		if (HAnimClass *anim = body ? body->Peek_Animation_And_Info(frame, frames, mode, much) : nullptr)
			for (size_t i = 1; i < s_man.parts.size(); ++i)
				s_man.parts[i].model->Set_Animation(anim, frame, RenderObjClass::ANIM_MODE_MANUAL);
	}

	/// the old machine stays until the new one is ready; between the ground and the sky a veil falls and rises
	void follow( const UADiorama& what, Real seconds )
	{
		const Real dt = min(0.1f, max(0.0f, seconds - s_clock));
		s_clock = seconds;
		s_built = FALSE;
		if (what.thing == s_shown && what.color == s_color && what.look == s_look)
		{
			freeParts(s_next.parts);
			s_next.thing = nullptr;
		}
		else if (what.thing != s_next.thing || what.color != s_next.color || what.look != s_next.look)
		{
			swapShown(s_next);
			show(what.thing, what.color, what.house, what.model, what.animation, FALSE, what.look);
			swapShown(s_next);
			s_nextFlies = what.flies;
			s_nextHall = !what.flies && !what.house && uaHallThere();
			s_nextSince = seconds;
			s_built = TRUE;
		}
		Bool fall = FALSE;
		const Bool sky = !s_next.thing || (!s_nextFlies || skyReady(what.weather)) && (!s_nextHall || uaHallReady(what.weather));
		const Bool shade = shaded(FALSE);
		if (s_next.thing && ((dressed(s_next.parts) && sky && shade) || seconds - s_nextSince > 2.0f || seconds < s_nextSince))
		{
			fall = s_shown && (s_nextFlies != s_flies || s_nextHall != s_hall);
			if (!fall || s_veil >= 1.0f)
			{
				shaded(TRUE);
				if (s_shown && s_veil <= 0.0f)
					goOver(CHANGE_TIME);
				swapShown(s_next);
				s_flies = s_nextFlies;
				s_hall = s_nextHall;
				freeParts(s_next.parts);
				s_next.thing = nullptr;
				dropBigTextures();
				dropBigModels();
				fall = FALSE;
			}
		}
		// the soldier: read beside the machine, he comes when he is dressed. One who is not detailed is only shown from near
		if (what.man == s_man.thing && what.color == s_man.color)
		{
			freeParts(s_manNext.parts);
			s_manNext.thing = nullptr;
		}
		else if (what.man && (what.man != s_manNext.thing || what.color != s_manNext.color) && !s_built)
		{
			swapShown(s_manNext);
			s_forMan = TRUE;
			show(what.man, what.color, FALSE, what.manModel, what.manAnimation, FALSE);
			s_forMan = FALSE;
			swapShown(s_manNext);
			if (!stemOf(s_manNext.parts).empty())
			{
				std::vector<Part> things = readGear(s_manNext, what.gear);
				putOn(s_manNext, things, what.gear);
			}
			s_manSince = seconds;
			s_built = TRUE;
		}
		Bool fresh = FALSE;
		if (s_manNext.thing && (dressed(s_manNext.parts) || seconds - s_manSince > 2.0f || seconds < s_manSince))
		{
			if (s_shown && s_veil <= 0.0f)
				goOver(CHANGE_TIME);			// he stands there at once, with his shadow
			std::swap(s_man, s_manNext);
			freeParts(s_manNext.parts);
			freeMesh(s_manNext.contact);
			s_manNext.thing = nullptr;
			dropBigTextures();
			fresh = TRUE;
		}
		if (fresh)
		{
			freeParts(s_gearNext);
			s_gearAsked = -1;
		}
		dressMan(what.gear);
		moveGear();
		const Bool nearer = what.manNear && s_hall && s_man.thing;
		s_near = min(1.0f, max(0.0f, s_near + (nearer ? dt : -dt)));
		if (!what.man && s_near <= 0.0f && s_man.thing)
		{
			freeParts(s_man.parts);
			freeMesh(s_man.contact);
			s_man.thing = nullptr;
		}
		s_veil = min(1.0f, max(0.0f, s_veil + (fall ? dt / 0.20f : s_shown ? -dt / 0.40f : 0.0f)));
	}

	/// the large models get the light that the scene has just now
	/// the machine as the sun sees it: its net, its gun and its turret throw their shadows on it
	Vector3 s_sunAt(0.0f, 0.0f, 0.0f);			// the feet of the soldier in the world, his size, and how near the camera is to him
	Real s_sunTall = 0.0f, s_sunNear = 0.0f;

	/// near the soldier the beams slide a little, so that the sun falls on him and he throws his shadow on the armour
	Vector2 slideBars( const std::vector<UAHallBar>& bars, const Vector3& right, const Vector3& up, const Vector3& middle )
	{
		static Vector2 s_slide(0.0f, 0.0f);
		static UnsignedInt s_then = 0;
		const UnsignedInt now = timeGetTime();
		const Real dt = min(0.1f, (now - s_then) / 1000.0f);
		s_then = now;
		Vector2 best(0.0f, 0.0f);
		if (s_sunNear > 0.0f)
		{
			Real least = 1e9f;
			for (Int i = -16; i <= 16; ++i)
				for (Int j = -10; j <= 10; ++j)
				{
					const Vector2 by(i * s_sunTall * 0.12f, j * s_sunTall * 0.12f);
					Real cost = by.Length() / s_sunTall * 0.35f;
					for (Int k = 0; k < 15; ++k)
					{
						const Vector3 p = s_sunAt - middle + right * ((k % 3 - 1) * 0.28f * s_sunTall) + Vector3(0.0f, 0.0f, (k / 3) * 0.25f * s_sunTall);
						const Real x = Vector3::Dot_Product(p, right) - by.X, y = Vector3::Dot_Product(p, up) - by.Y;
						for (const UAHallBar& b : bars)
							if (x > b.left && x < b.right && y > b.low && y < b.high)
							{
								cost += k / 3 >= 2 ? 1.6f : 0.4f;
								break;
							}
					}
					if (cost < least)
					{
						least = cost;
						best = by;
					}
				}
		}
		s_slide += (best * s_sunNear - s_slide) * min(1.0f, dt * 3.0f);
		return s_slide;
	}

	/// what roof and walls of the hall keep from the machine, drawn into the map of the sun right before its eye
	DynamicMeshClass *makeBars( const Vector3& sun, const Vector3& right, const Vector3& up, const Vector3& from, Real reach )
	{
		const std::vector<UAHallBar>& bars = uaHallBars(s_weather);
		DynamicMeshClass *mesh = flatMesh(max(1, (Int)bars.size()) * 2, nullptr, max(1, (Int)bars.size()) * 4);
		ShaderClass shader = ShaderClass::_PresetOpaqueSolidShader;
		shader.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
		mesh->Set_Shader(shader);
		const Vector3 middle(0.0f, 0.0f, 8.0f);
		const Vector3 lies = middle + sun * (Vector3::Dot_Product(from - middle, sun) - reach * 0.01f);
		const Vector2 by = slideBars(bars, right, up, middle) + Vector2(right.X * ASIDE, up.X * ASIDE);		// they go with the machine, the light on it stays as it was chosen
		for (const UAHallBar& b : bars)
		{
			mesh->Begin_Tri_Strip();
			for (Int k = 0; k < 4; ++k)
			{
				const Vector3 at = lies + right * ((k & 1 ? b.right : b.left) + by.X) + up * ((k & 2 ? b.high : b.low) + by.Y);
				mesh->Color(0.0f, 0.0f, 0.0f, 1.0f);
				mesh->Location(at.X, at.Y, at.Z);
				mesh->End_Vertex();
			}
			mesh->End_Tri_Strip();
		}
		return mesh;
	}

	/// again: the same machine stands as it stood a moment ago in this picture
	void shadeItself( const Matrix3D& stand, UAMetalLight& light, Bool again )
	{
		static UAMetalLight s_last;
		static Bool s_made = FALSE;
		// the pictures of the hall and the effects before them leave the depth test off. A machine without relief makes no map below, it was drawn without that test: half of its faces lay over the other half
		Renderer::Invalidate_Cached_Render_States();
		ShaderClass::Invalidate();
		DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, TRUE);
		const Bool dark = light.sun.X + light.sun.Y + light.sun.Z < 0.01f;		// no sun, no shadow: any map will do
		if (s_made && (again || dark) && TheW3DPostProcess && TheW3DPostProcess->machineMap())
		{
			light.shadeRight = s_last.shadeRight;
			light.shadeUp = s_last.shadeUp;
			light.shadeAway = s_last.shadeAway;
			light.shadeFrom = s_last.shadeFrom;
			light.shadeWide = s_last.shadeWide;
			light.shadeDeep = s_last.shadeDeep;
			light.shade = TheW3DPostProcess->machineMap();
			return;
		}
		s_made = FALSE;
		const Real reach = s_reach * 1.05f;
		if (!TheW3DPostProcess || !uaMetalWorn() || !TheW3DPostProcess->beginMachineMap())
			return;
		static CameraClass *s_eye = nullptr;
		if (!s_eye)
			s_eye = NEW_REF(CameraClass, ());
		const Vector3 sun = light.toSun;
		Vector3 middle;
		Matrix3D::Transform_Vector(stand, Vector3(0.0f, 0.0f, s_low + s_middle), &middle);
		Vector3 right(-sun.Y, sun.X, 0.0f), up;
		right.Normalize();
		Vector3::Cross_Product(sun, right, &up);
		light.shadeRight = right;
		light.shadeUp = up;
		light.shadeAway = -sun;
		light.shadeFrom = middle + sun * reach;
		light.shadeWide = light.shadeDeep = 2.0f * reach;
		// W3D leaves things out only with a perspective camera: one from very far away sees the same as one without
		const Real far_ = 60000.0f, half = reach / (far_ + reach);
		s_eye->Set_Transform(Matrix3D(right, up, sun, light.shadeFrom + sun * far_));
		s_eye->Set_View_Plane(Vector2(-half, -half), Vector2(half, half));
		s_eye->Set_Clip_Planes(far_, far_ + 2.0f * reach);
		DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, TRUE);
		DynamicMeshClass *bars = s_hall && uaHallHasSun(s_weather) ? makeBars(sun, right, up, light.shadeFrom, reach) : nullptr;
		if (bars)
			s_dark->Add_Render_Object(bars);
		WW3D::Render(s_dark, s_eye);
		if (bars)
			s_dark->Remove_Render_Object(bars);
		freeMesh(bars);
		TheW3DPostProcess->endMachineMap();
		Renderer::Invalidate_Cached_Render_States();
		ShaderClass::Invalidate();
		light.shade = TheW3DPostProcess->machineMap();
		s_last = light;
		s_made = TRUE;
	}

	Bool s_posed = FALSE;		// the soldier leans as his relief was baked, he doesn't walk

	void beginMetal( const Matrix3D& stand, Real fit, Bool sky, Real dim = 1.0f, Bool again = FALSE, Real lift = 0.0f )
	{
		auto color = []( const Rgb& c ) { return Vector3(c.r, c.g, c.b); };
		const Mirror& mirror = s_air.mirrors[sky ? 1 : 0];
		UAMetalLight light;
		light.toSun = -s_sun->Get_Transform().Get_Z_Vector();
		light.toBack = -s_back->Get_Transform().Get_Z_Vector();
		s_sun->Get_Diffuse(&light.sun);
		s_back->Get_Diffuse(&light.back);
		light.ambient = s_scene->Get_Ambient_Light() * (sky ? 1.35f : 1.0f);	// high up light comes from the clouds below too
		light.above = color(mirror.above);
		light.horizon = color(mirror.horizon);
		light.below = color(mirror.below);
		s_reach = s_size * fit;
		if (s_hall)
		{
			light.round_ = uaHallRound(s_gone < 0.5f ? s_weatherBefore : s_weather);
			light.open_ = 1.0f + 0.24f * ((s_weatherBefore == UADIO_EVENING && s_gone < 1.0f ? 1.0f - s_gone : 0.0f) + (s_weather == UADIO_EVENING ? s_gone : 0.0f));	// the low sun leaves the front to the shade: not black
		}
		else
		{
			light.sun *= 1.30f;			// the lights of the other models are added as colours, these as light
			light.back *= 1.30f;
			light.ambient *= 1.12f;
		}
		if (dim < 1.0f)								// its image in the water
		{
			light.sun *= dim;
			light.back *= dim;
			light.ambient *= dim;
			light.sky = dim;
		}
		light.posed = lift > 0.0f && s_posed;
		light.ambient *= 1.0f + 0.20f * lift;		// a man stands out from the machine behind him
		light.back *= 1.0f + 0.80f * lift;
		if (!again)
			for (Part& p : s_parts)
			{
				s_scene->Remove_Render_Object(p.model);
				s_dark->Add_Render_Object(p.model);
			}
		shadeItself(stand, light, again);
		if (!again)
			for (Part& p : s_parts)
			{
				s_dark->Remove_Render_Object(p.model);
				s_scene->Add_Render_Object(p.model);
			}
		uaMetalBegin(light, s_camera->Get_Transform());
	}

	/// the lights that the machine gets in the hall. What it mirrors and the light from everywhere come as a picture of the hall itself
	struct Lamps { Rgb sun, back, ambient; };
	const Lamps LAMPS[UADIO_COUNT] =
	{
		{ { 1.95f, 1.66f, 1.24f }, { 0.55f, 0.68f, 0.86f }, { 1.00f, 1.11f, 1.28f } },
		{ { 1.90f, 1.12f, 0.56f }, { 2.0f, 1.25f, 0.55f }, { 1.79f, 2.05f, 2.46f } },
		{ { 0.0f, 0.0f, 0.0f }, { 0.17f, 0.23f, 0.38f }, { 1.66f, 1.69f, 1.83f } },
		{ { 0.0f, 0.0f, 0.0f }, { 0.30f, 0.38f, 0.48f }, { 1.34f, 1.41f, 1.52f } },
		{ { 0.0f, 0.0f, 0.0f }, { 0.42f, 0.46f, 0.50f }, { 1.34f, 1.39f, 1.45f } },
	};

	/// how far the lamps of a machine are on. Not by day and in the evening
	const Real LAMPS_ON[UADIO_COUNT] = { 0.0f, 0.0f, 1.0f, 0.40f, 0.50f };

	/// a loose contact: every 40 to 90 seconds one of the headlights dips for a moment, once or twice. The others burn on
	Real loose( Int lamp, Int lamps, Real seconds )
	{
		const Int turn = (Int)(seconds / 65.0f);
		const Real since = seconds - turn * 65.0f - 25.0f * noise(turn, 17);
		if (since < 0.0f || since > 0.40f || lamp != (Int)(noise(turn, 5) * 0.999f * lamps))
			return 1.0f;
		const Bool twice = noise(turn, 31) > 0.5f;
		return since < 0.09f ? 0.22f : twice && since > 0.21f && since < 0.29f ? 0.40f : 1.0f;
	}

	/// the glass that shines, and the way of the light through the dust. under: the image in the water
	void drawLamps( const Matrix3D& stand, Real size, Real on, Bool under )
	{
		if (s_lamps.empty() || on <= 0.01f)
			return;
		enum { STEPS = 14 };
		DynamicMeshClass *mesh = flatMesh((Int)s_lamps.size() * (2 * 2 * STEPS + 3 * 48), nullptr);
		ShaderClass shader = ShaderClass::_PresetAlphaSolidShader;
		shader.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
		shader.Set_Depth_Compare(ShaderClass::PASS_LEQUAL);
		shader.Set_Depth_Mask(ShaderClass::DEPTH_WRITE_DISABLE);
		shader.Set_Src_Blend_Func(ShaderClass::SRCBLEND_ONE);
		shader.Set_Dst_Blend_Func(ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA);
		mesh->Set_Shader(shader);
		const Vector3 eye = s_camera->Get_Transform().Get_Translation();
		std::vector<Slice> list;
		Bool any = FALSE;
		const Int fronts = (Int)std::count_if(s_lamps.begin(), s_lamps.end(), []( const Lamp& l ) { return l.kind == LAMP_FRONT; });
		const Real all = on, seconds = (timeGetTime() & 0xffffff) / 1000.0f;
		Int front = 0;
		for (const Lamp& l : s_lamps)
		{
			on = l.kind == LAMP_FRONT ? all * loose(front++, fronts, seconds) : all;
			Vector3 at, way;
			Matrix3D::Transform_Vector(stand, l.at, &at);
			Matrix3D::Rotate_Vector(stand, l.way, &way);
			way.Normalize();
			if (under)
			{
				at.Z = -at.Z;
				way.Z = -way.Z;
			}
			Vector3 to = eye - at;
			to.Normalize();
			const Real facing = Vector3::Dot_Product(to, way);
			const Rgb color = l.kind == LAMP_FRONT ? Rgb{ 1.0f, 0.80f, 0.52f } : l.kind == LAMP_RIGHT ? Rgb{ 0.10f, 1.0f, 0.35f } : l.kind == LAMP_TAIL ? Rgb{ 0.90f, 0.95f, 1.0f } : Rgb{ 1.0f, 0.07f, 0.03f };
			if (l.kind == LAMP_FRONT && !under)
			{
				const Real far_ = 78.0f;
				list.clear();
				for (Int k = 0; k <= STEPS; ++k)
				{
					const Real t = (Real)k / STEPS, d = t * far_, full = 0.62f * on * (1.0f - t) * (1.0f - t) * step(0.0f, 0.05f, t) * (1.0f - 0.55f * fabsf(facing));
					list.push_back({ at + way * d, 0.55f * size + d * 0.17f, { color.r * full, color.g * full, color.b * full }, 0.0f });
				}
				ribbon(mesh, list, way, eye);
				any = TRUE;
			}
			const Real seen = l.kind >= LAMP_LEFT ? 1.0f : step(-0.10f, 0.55f, facing), part = l.kind == LAMP_FRONT ? 1.0f : 0.42f;
			if (seen <= 0.0f)
				continue;
			any = TRUE;
			const Vector3 before = at + to * (1.1f * size);			// out of the housing, or half of it would sink into the hull
			const Real wide = part * size, halo = (l.kind == LAMP_FRONT ? 0.26f : 0.34f) * on * seen, core = min(1.0f, 1.1f * on) * seen;
			glow(mesh, before, wide * (3.0f + 2.6f * facing * facing), { color.r * halo, color.g * halo, color.b * halo }, 0.0f);
			glow(mesh, before, wide * 1.25f, { color.r * core, color.g * core, color.b * core }, core * 0.6f);
			if (l.kind == LAMP_FRONT)
				glow(mesh, before, wide * 0.62f, { core, core * 0.95f, core * 0.84f }, core);
		}
		if (any)
			render(s_dark, { mesh });
		freeMesh(mesh);
	}

	/// dust that floats through the hall and shines only where the sun comes in by the hole in the roof (hole() in tools/armory/hall/hall.py)
	void drawMotes( const Vector3& toSun, const Vector3& light, Real seconds )
	{
		enum { MOTES = 260 };
		DynamicMeshClass *mesh = flatMesh(MOTES * 2, nullptr);
		ShaderClass shader = ShaderClass::_PresetAdditiveSolidShader;
		shader.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
		shader.Set_Depth_Compare(ShaderClass::PASS_LEQUAL);
		shader.Set_Depth_Mask(ShaderClass::DEPTH_WRITE_DISABLE);
		mesh->Set_Shader(shader);
		const Matrix3D& look = s_camera->Get_Transform();
		const Vector3 right = look.Get_X_Vector(), up = look.Get_Y_Vector();
		const Vector3 low(-50.0f, -24.0f, 0.5f), wide(74.0f, 44.0f, 42.0f);
		for (Int i = 0; i < MOTES; ++i)
		{
			const Real a = frac(sinf(i * 12.9898f) * 43758.5f), b = frac(sinf(i * 78.233f) * 24634.6f), c = frac(sinf(i * 39.425f) * 13758.1f);
			const Real t = seconds * (0.4f + 0.6f * c), turn = i * 2.4f;
			const Vector3 at(low.X + wide.X * frac(a + t * 0.006f + 0.010f * sinf(t * 0.31f + turn)), low.Y + wide.Y * frac(b + 0.012f * sinf(t * 0.23f + turn * 1.7f)),
				low.Z + wide.Z * frac(c * 7.0f - t * 0.004f + 0.008f * sinf(t * 0.4f + turn)));
			const Real way = (55.0f - at.Z) / max(0.1f, toSun.Z), x = (at.X + toSun.X * way + 46.0f) / 27.0f, y = (at.Y + toSun.Y * way - 4.0f) / 30.0f;
			const Real lit = 1.0f - step(0.70f, 1.0f, x * x + y * y), glint = 0.55f + 0.45f * sinf(t * 1.7f + turn);
			if (lit <= 0.0f)
				continue;
			const Real half = 0.035f + 0.06f * a * a, much = 0.55f * lit * glint;
			mesh->Begin_Tri_Strip();
			for (Int k = 0; k < 4; ++k)
			{
				const Vector3 p = at + right * (k & 1 ? half : -half) + up * (k & 2 ? half : -half);
				mesh->Color(min(1.0f, light.X * much), min(1.0f, light.Y * much), min(1.0f, light.Z * much), 1.0f);
				mesh->Location(p.X, p.Y, p.Z);
				mesh->End_Vertex();
			}
			mesh->End_Tri_Strip();
		}
		render(s_dark, { mesh });
		freeMesh(mesh);
	}

	const Real POOL_X = 15.0f, POOL_Y = -21.0f, POOL_WIDE = 26.0f, POOL_DEEP = 7.0f;		// the puddle before the machine, see tools/armory/hall/hall.py

	/// water comes through the broken roof: now and then a drop falls into the puddle and leaves two rings. In the rain there are many
	void drawDrops( Real seconds, Real rain, Real light, const Vector3& eye )
	{
		enum { AROUND = 40, MANY = 9 };
		const Int count = rain > 0.05f ? MANY : 1;
		const Real every = rain > 0.05f ? 1.9f : 7.0f, FALL = 0.30f, LAST = 1.25f;
		DynamicMeshClass *mesh = flatMesh(count * (AROUND * 8 + 2), nullptr);
		Bool any = FALSE;
		for (Int i = 0; i < count; ++i)
		{
			const Real now = seconds / every + i * 0.381f;
			const Int turn = (Int)floorf(now), key = turn * 13 + i;
			const Real t = (now - turn) * every - noise(key, 41) * (every - FALL - LAST) * (rain > 0.05f ? 1.0f : 0.9f);
			if (t < 0.0f || t > FALL + LAST)
				continue;
			const Vector3 at(POOL_X + (noise(key, 43) - 0.5f) * POOL_WIDE, POOL_Y + (noise(key, 47) - 0.5f) * POOL_DEEP, 0.15f);
			any = TRUE;
			static Int s_dropped = -1;
			if (count == 1 && t >= FALL && s_dropped != turn && TheAudio && TheAudio->findAudioEventInfo("UA_HallDrip"))
			{
				s_dropped = turn;
				AudioEventRTS drip("UA_HallDrip");
				TheAudio->addAudioEvent(&drip);
			}
			if (t < FALL)
			{
				const Real z = 42.0f * (1.0f - t * t / (FALL * FALL)), wide = 0.05f;
				Vector3 side(-(eye.Y - at.Y), eye.X - at.X, 0.0f);
				side.Normalize();
				mesh->Begin_Tri_Strip();
				for (Int k = 0; k < 4; ++k)
				{
					const Vector3 p = at + side * (k & 1 ? wide : -wide) + Vector3(0.0f, 0.0f, z + (k & 2 ? 2.2f : 0.0f));
					mesh->Color(light, light, light * 1.05f, k & 2 ? 0.0f : 0.40f);
					mesh->Location(p.X, p.Y, p.Z);
					mesh->End_Vertex();
				}
				mesh->End_Tri_Strip();
				continue;
			}
			const Real u = (t - FALL) / LAST;
			for (Int ring = 0; ring < 2; ++ring)
			{
				const Real r = (ring ? 2.3f : 4.0f) * sqrtf(u) + 0.1f, wide = 0.16f + 0.22f * u, much = 0.42f * (1.0f - u) * (1.0f - u) * (ring ? 0.7f : 1.0f);
				for (Int half = 0; half < 2; ++half)		// a bright line that fades to both sides
				{
					mesh->Begin_Tri_Strip();
					for (Int k = 0; k <= AROUND; ++k)
						for (Int edge = 0; edge < 2; ++edge)
						{
							const Real a = k * 6.28319f / AROUND, d = r + (edge ? (half ? wide : -wide) : 0.0f);
							mesh->Color(light, light, light * 1.05f, edge ? 0.0f : much * (0.55f + 0.45f * sinf(a)));		// the far side of a wave catches the light of the gate
							mesh->Location(at.X + cosf(a) * d, at.Y + sinf(a) * d, at.Z);
							mesh->End_Vertex();
						}
					mesh->End_Tri_Strip();
				}
			}
		}
		if (any)
			render(s_dark, { mesh });
		freeMesh(mesh);
	}

	/// a soldier with things that lie on the floor: a mesh FLOOR in his model
	Bool hasFloor( RenderObjClass *model )
	{
		Bool found = FALSE;
		for (Int sub = 0; sub < model->Get_Num_Sub_Objects() && !found; ++sub)
			if (RenderObjClass *part = model->Get_Sub_Object(sub))
			{
				found = part->Get_Name() && strstr(part->Get_Name(), "FLOOR") != nullptr;
				part->Release_Ref();
			}
		return found;
	}

	/// propellers and rotors of what flies, right after the model got its place: each mesh round the bone it hangs on, one on the root round its own
	/// middle, always across its thin side. What shares a bone turns together, the largest one says which way is thin
	void turnBlades( RenderObjClass *model, Real seconds )
	{
		struct Blade { RenderObjClass *part; Int bone; AABoxClass box; };
		std::vector<Blade> blades;
		for (Int i = 0; i < model->Get_Num_Sub_Objects(); ++i)
			if (RenderObjClass *part = model->Get_Sub_Object(i))
			{
				const Int bone = model->Get_Sub_Object_Bone_Index(part);
				std::string name = std::string(part->Get_Name() ? part->Get_Name() : "") + " " + (bone > 0 && model->Get_Bone_Name(bone) ? model->Get_Bone_Name(bone) : "");
				for (char& c : name)
					c = (char)toupper((unsigned char)c);
				Bool turns = FALSE;
				for (const char *word : { "PROP", "ROTOR", "BLADE", "FAN", "BLUR" })
					turns = turns || name.find(word) != std::string::npos;
				if (turns && part->Class_ID() == RenderObjClass::CLASSID_MESH)
				{
					blades.push_back({ part, bone, AABoxClass() });
					part->Get_Obj_Space_Bounding_Box(blades.back().box);
				}
				part->Release_Ref();		// the model keeps it
			}
		if (blades.empty())
			return;
		model->Update_Sub_Object_Transforms();		// or the drawing would put them back
		Int count = 0;
		for (Blade& b : blades)
		{
			const Blade *wide = &b;
			for (const Blade& other : blades)
				if (b.bone > 0 && other.bone == b.bone && other.box.Extent.Length2() > wide->box.Extent.Length2())
					wide = &other;
			const Vector3 thin = wide->box.Extent, middle = b.bone > 0 ? Vector3(0.0f, 0.0f, 0.0f) : b.box.Center;
			const Int axis = thin.X <= thin.Y && thin.X <= thin.Z ? 0 : thin.Y <= thin.Z ? 1 : 2;
			// neighbours turn against each other. Large ones are slower; no blade gets half way to the next one within a picture, that looks like turning back
			const Real rounds = thin.Length() > 12.0f ? 4.3f : 7.1f, way = (b.bone > 0 ? b.bone : count) % 2 ? 1.0f : -1.0f, angle = way * 6.2831853f * fmodf(seconds * rounds, 1.0f);
			Matrix3D turn(1);
			turn.Set_Translation(middle);
			if (axis == 0)
				turn.Rotate_X(angle);
			else if (axis == 1)
				turn.Rotate_Y(angle);
			else
				turn.Rotate_Z(angle);
			turn.Translate(-middle);
			b.part->Set_Transform(times(b.part->Get_Transform(), turn));
			++count;
		}
	}

	Bool drawInHall( const UADiorama& what, Matrix3D stand, Real fit )
	{
		stand[2][3] = -s_low * fit;
		const Int before = s_gone < 1.0f ? s_weatherBefore : s_weather, now = s_weather;
		uaHallReady(now);
		uaHallKeep(now, before, what.weather);
		// from where the pictures are right. The hall never moves: only the machine turns, and nearer is only as through a lens
		Vector3 eye, target;
		uaHallCamera(eye, target);
		const Vector3 way0 = eye - target;
		const Real away = way0.Length();
		const Real n = s_near * s_near * s_near * (s_near * (s_near * 6.0f - 15.0f) + 10.0f);		// soft at both ends
		const Real zoom = what.manNear ? 1.0f : min(2.2f, max(1.0f, what.zoom)), low = 1.0f - 1.0f / zoom, ratio = (Real)TheDisplay->getWidth() / TheDisplay->getHeight();
		Real tall = hallTall() / zoom;
		{
			// it turns round the middle of all its length, gun included, and that middle stays where it is when the machine comes; with the soldier round the place where he leans
			auto held = [&]( const Vector3& pivot, Real first )
			{
				const Real c = cosf(first) - cosf(what.yaw), d = sinf(first) - sinf(what.yaw);
				return Vector3(pivot.X * c - pivot.Y * d, pivot.X * d + pivot.Y * c, 0.0f) * fit;
			};
			const Vector3 whole = held(Vector3((s_tip + s_tail) * 0.5f, 0.0f, 0.0f), -0.90f), man = held(Vector3(s_tail + LEAN_AT * metre(), -s_flank, 0.0f), -0.64f), by = whole + (man - whole) * n;
			stand[0][3] += by.X + ASIDE;
			static const Bool s_empty = getenv("UA_EMPTY") != nullptr;		// tools/armory/tiles.py wants the hall without a machine
			if (s_empty || UASelfTest_empty)
				stand[2][3] -= 5000.0f;
			stand[1][3] += by.Y;
		}
		target += Vector3(-min(FREE * hallTall() * ratio, HALL_WIDE - hallTall() * ratio) * away * (1.0f - step(0.0f, 0.35f, low)), 0.0f, -1.8f * low);		// near, the texts have gone and it comes to the middle
		// the soldier leans at its right side. He is one more part of the machine, so both get the same sun, throw their shadows on each other and stand in one focus
		const Bool manned = s_man.thing && !s_man.parts.empty() && (what.manNear || strstr(s_man.parts.front().model->Get_Name(), "HD"));
		const Bool leaning = manned && leans(s_man.parts.front().model->Get_Name());
		const Real one = metre(), manTall = 1.80f * one * fit, leanAt = s_tail + LEAN_AT * one;
		const Bool alone = manned && !leaning;		// one without a detailed model would look like a toy beside the tank: he has the hall for himself, seen from farther away
		std::vector<Part> machineParts;
		if (alone)
			machineParts.swap(s_parts);
		const size_t own = s_parts.size();
		Matrix3D manFeet(1);
		if (manned)
		{
			const Real size = 1.80f * one / (leaning ? s_man.tall : 0.84f * s_man.tall);		// the older ones are measured by the bone of the head
			Matrix3D place(1);
			place.Set_Translation(Vector3(leanAt, -s_flank - (leaning ? 0.0f : 0.24f) * one, s_low));
			if (!leaning)
				place.Rotate_Z(-1.5708f + 0.55f);		// the leaning one looks along his -y, away from the machine
			place = times(place, Matrix3D(size, 0.0f, 0.0f, 0.0f, 0.0f, size, 0.0f, 0.0f, 0.0f, 0.0f, size, 0.0f));
			for (Part& p : s_man.parts)
			{
				resize(p.model, size * fit);
				s_parts.push_back({ p.model, times(place, p.at) });
			}
			// the dark on the floor lies under his boots
			RenderObjClass *body = s_man.parts.front().model;
			manFeet = times(stand, place);
			if (const Int left = leaning ? body->Get_Bone_Index("foot.L") : 0)
				if (const Int right = body->Get_Bone_Index("foot.R"))
				{
					body->Set_Transform(times(stand, s_parts[own].at));
					manFeet.Set_Translation((body->Get_Bone_Transform(left).Get_Translation() + body->Get_Bone_Transform(right).Get_Translation()) * 0.5f);
				}
			if (n > 0.0f)
			{
				// all of him and most of the machine; the wheel comes to his face
				const Real closer = min(1.0f, max(0.0f, (what.zoom - 1.0f) / 1.4f));
				Vector3 middle;
				Matrix3D::Transform_Vector(stand, Vector3(leanAt, -s_flank, 0.0f), &middle);
				const Real room = leaning && hasFloor(body) ? mix(0.80f, 1.0f, closer) : 1.0f;		// a mortar or boxes lie before him: a step back, and a little lower, over the row of pictures
				middle.Z = manTall * mix(room < 1.0f ? 0.42f : 0.50f, 0.90f, closer);
				const Real tallNear = manTall / (eye - middle).Length() / (alone ? mix(0.72f, 1.6f, closer) : mix(1.0f, 3.8f, closer)) / room;
				tall = expf(mix(logf(tall), logf(tallNear), n));
				middle.X -= 0.15f * manTall / (alone ? mix(0.72f, 1.6f, closer) : mix(1.0f, 3.8f, closer)) * ratio;		// free of the texts
				target += (middle - target) * n;
			}
		}
		s_sunNear = manned ? n : 0.0f;
		s_sunAt = Vector3(manFeet[0][3], manFeet[1][3], 0.0f);
		s_sunTall = manTall;
		struct Leaves
		{
			std::vector<Part>& parts; std::vector<Part>& machine; size_t own; Bool alone;
			~Leaves() { parts.resize(own); if (alone) parts.swap(machine); }
		} leaves = { s_parts, machineParts, own, alone };
		const Real wide = tall * ratio;
		Matrix3D look;
		look.Look_At(eye, target, 0.0f);
		s_camera->Set_Transform(look);
		s_camera->Set_View_Plane(2.0f * atanf(wide), 2.0f * atanf(tall));
		UAHallView view = { s_camera->Get_Transform(), wide, tall, 20.0f, 2200.0f, s_size * fit * 1.08f };
		s_camera->Set_Clip_Planes(view.close_, view.far_);

		auto hall = [&]( UAHallPass pass )
		{
			const Real much = pass == UAHALL_AIR_BEFORE ? 0.35f : 1.0f;
			uaHallDraw(pass, before, pass >= UAHALL_AIR && before != now ? much * (1.0f - s_gone) : much, view);
			if (before != now)
				uaHallDraw(pass, now, much * s_gone, view);
		};
		const Lamps& a = LAMPS[before]; const Lamps& b = LAMPS[now];
		const Bool sunny = uaHallHasSun(s_gone < 0.5f ? before : now);
		const Vector3 toSun = uaHallSun(s_gone < 0.5f ? before : now);
		aim(s_sun, -toSun, mix(a.sun, b.sun, s_gone));
		const Real dusk = (before == UADIO_EVENING ? 1.0f - s_gone : 0.0f) + (now == UADIO_EVENING ? s_gone : 0.0f);
		aim(s_back, Vector3(-0.52f, mix(-0.80f, -0.72f, dusk), mix(-0.30f, -0.52f, dusk)), mix(a.back, b.back, s_gone));		// the open gate, it draws the edges
		Rgb ambient = mix(a.ambient, b.ambient, s_gone);
		if (!sunny)
			for (Real *c : { &ambient.r, &ambient.g, &ambient.b })
				*c *= 1.0f + 0.22f * n;				// near, a face is looked for and not only an outline
		s_scene->Set_Ambient_Light(Vector3(ambient.r, ambient.g, ambient.b));
		LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
		auto machine = [&]( const Matrix3D& at, SceneClass *scene )
		{
			for (Part& p : s_parts)
			{
				p.model->Set_Transform(times(at, p.at));
				scene->Add_Render_Object(p.model);
			}
		};
		auto leave = [&]( SceneClass *scene ) { for (Part& p : s_parts) scene->Remove_Render_Object(p.model); };

		// 1. the hall, then its floor once more over the image of the machine: where it is wet that shows through
		dev->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, 1.0f, 0);
		hall(UAHALL_WHOLE);
		dev->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, 1.0f, 0);
		const Matrix3D under(1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f, 0.0f);
		machine(times(under, stand), s_scene);
		beginMetal(stand, fit, FALSE, 0.60f);
		ShaderClass::Invert_Backface_Culling(true);
		WW3D::Render(s_scene, s_camera);
		ShaderClass::Invert_Backface_Culling(false);
		uaMetalEnd();
		leave(s_scene);
		const Real on = alone ? 0.0f : mix(LAMPS_ON[before], LAMPS_ON[now], s_gone);
		drawLamps(stand, fit, on, TRUE);
		hall(UAHALL_OVER);
		if (!what.calm || s_air.rain > 0.05f)
			drawDrops((timeGetTime() & 0xffffff) / 1000.0f, s_air.rain, now == UADIO_NIGHT ? 0.45f : 0.95f, eye);

		// 2. its shadow: marked in the depth right above the floor, there the floor is drawn as it is without the sun
		if (sunny)
		{
			const Real steep = max(0.12f, toSun.Z);
			const Matrix3D flat(1.0f, 0.0f, -toSun.X / steep, 0.0f, 0.0f, 1.0f, -toSun.Y / steep, 0.0f, 0.0f, 0.0f, 0.0f, 0.12f);
			machine(times(flat, stand), s_dark);
			dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
			WW3D::Render(s_dark, s_camera);
			dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xf);
			leave(s_dark);
			hall(UAHALL_SHADE);
		}
		if (s_contact && !alone)
		{
			Matrix3D ground = stand;
			ground[2][3] = 0.2f;
			s_contact->Set_Transform(ground);
			render(s_dark, { s_contact });
			render(s_dark, { s_contact });		// hardly any light of a hall reaches under a hull
		}
		if (manned && s_man.contact)
		{
			Matrix3D ground = manFeet;
			ground[2][3] = 0.2f;
			s_man.contact->Set_Transform(ground);
			render(s_dark, { s_man.contact });
			render(s_dark, { s_man.contact });
		}

		// 3. the light in the dust, the machine, and what of that light is before it
		dev->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, 1.0f, 0);
		hall(UAHALL_AIR);
		if (on > 0.01f)
		{
			std::vector<UAHallLamp> list;
			const Int fronts = (Int)std::count_if(s_lamps.begin(), s_lamps.end(), []( const Lamp& l ) { return l.kind == LAMP_FRONT; });
			Int front = 0;
			for (const Lamp& l : s_lamps)
				if (l.kind == LAMP_FRONT || l.kind == LAMP_REAR)
				{
					UAHallLamp lamp = { l.at, l.way, 1.0f, 0.06f, 0.03f, 0.12f * on };
					if (l.kind == LAMP_FRONT)
						lamp = { l.at, l.way, 1.0f, 0.71f, 0.40f, 3.4f * on * loose(front++, fronts, (timeGetTime() & 0xffffff) / 1000.0f) };
					Matrix3D::Transform_Vector(stand, l.at, &lamp.at);
					Matrix3D::Rotate_Vector(stand, l.way, &lamp.way);
					lamp.way.Normalize();
					list.push_back(lamp);
				}
			uaHallLamps(list, now, view);
		}
		if (n > 0.0f && TheW3DPostProcess)
		{
			// near, only what lies behind the machine is a little out of focus, its floor is not
			auto row = [&]( Real back, Real up )
			{
				const Vector3 d = Vector3(target.X, stand[1][3] + back * one * fit, up * one * fit) - s_camera->Get_Transform().Get_Translation();
				const Real deep = -Vector3::Dot_Product(d, look.Get_Z_Vector());
				return deep > 1.0f ? 0.5f - 0.5f * Vector3::Dot_Product(d, look.Get_Y_Vector()) / (deep * tall) : 0.0f;
			};
			TheDisplay->flush();
			TheW3DPostProcess->softenCanvas(0.45f * n, row(5.0f, 1.2f), row(3.5f, 0.0f));
			DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, TRUE);
		}
		dev->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, 1.0f, 0);
		for (Int who = 0; who < (manned ? 2 : 1); ++who)		// the machine, then the soldier with a little more light
		{
			const size_t first = who ? own : 0, end = who ? s_parts.size() : own;
			for (size_t i = first; i < s_parts.size(); ++i)
			{
				s_parts[i].model->Set_Transform(times(stand, s_parts[i].at));
				s_scene->Add_Render_Object(s_parts[i].model);
			}
			s_posed = who && leaning;
			beginMetal(stand, fit, FALSE, 1.0f, who != 0, who ? 1.0f : 0.0f);		// both throw their shadows into one map; that of the image in the water stands on its head and is of no use here
			for (size_t i = end; i < s_parts.size(); ++i)
				s_scene->Remove_Render_Object(s_parts[i].model);
			WW3D::Render(s_scene, s_camera);
			uaMetalEnd();
			for (size_t i = first; i < end; ++i)
				s_scene->Remove_Render_Object(s_parts[i].model);
		}
		if (leaning)
		{
			// where his back touches the armour hardly any light comes in: one dark right behind him, a softer one round it
			static DynamicMeshClass *s_touch = nullptr;
			if (!s_touch)
			{
				s_touch = makeFeet(1.0f);
				ShaderClass shader = ShaderClass::_PresetAlphaSolidShader;
				shader.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
				shader.Set_Depth_Compare(ShaderClass::PASS_LEQUAL);
				shader.Set_Depth_Mask(ShaderClass::DEPTH_WRITE_DISABLE);
				s_touch->Set_Shader(shader);
			}
			const Real sizes[5][4] = { { 0.50f, 0.60f, 1.15f, 0.0f }, { 0.58f, 0.90f, 1.05f, 0.08f }, { 0.70f, 1.05f, 0.98f, 0.22f }, { 0.70f, 1.05f, 0.92f, 0.34f }, { 1.05f, 1.35f, 0.95f, 0.20f } };		// to the side that is seen
			for (const Real *size : sizes)
			{
				const Real x = size[0] * one / 0.8f, z = size[1] * one;
				s_touch->Set_Transform(times(stand, Matrix3D(x, 0.0f, 0.0f, leanAt + size[3] * one, 0.0f, 0.0f, 1.0f, -s_flank - 0.025f * one, 0.0f, z, 0.0f, s_low + size[2] * one)));
				render(s_dark, { s_touch });
			}
		}
		hall(UAHALL_AIR_BEFORE);
		drawLamps(stand, fit, on, FALSE);
		if (sunny && toSun.Z > 0.5f && !what.calm)
			drawMotes(toSun, Vector3(1.0f, 0.84f, 0.62f), (timeGetTime() & 0xffffff) / 1000.0f);

		return !s_parts.empty();
	}

	Bool drawScene( const UADiorama& what )
	{
		if (!what.thing)
		{
			uaDioramaOver();
			return FALSE;
		}
		if (!W3DDisplay::m_assetManager || !TheDisplay || !TheMappedImageCollection)
			return FALSE;
		start();
		const Real seconds = (timeGetTime() & 0xffffff) / 1000.0f;
		follow(what, seconds);
		breathe(what.weather, seconds);
		const Mood& mood = s_air.mood;
		const Bool flies = s_flies;
		if (!flies && !s_hall)
			makeField(mood);

		const Int W = TheDisplay->getWidth(), H = TheDisplay->getHeight();
		// the machine
		const Real sway = what.calm || !flies ? 0.0f : 1.0f, lift = sway * sinf(seconds * 1.1f) * s_size * 0.03f;
		// on the ground everything is made to fit the same picture: small things stay a little smaller, buildings a little larger, nothing touches the top
		Real fit = 1.0f;
		if (!flies && s_size > 0.0f)
			fit = min(SCENE / s_size * min(1.12f, max(0.72f, powf(s_size / SCENE, 0.25f))), 24.0f / max(1.0f, s_middle * 2.0f));
		if (s_hall)
		{
			Vector3 eye, target;			// the camera stands still, so a long gun makes the machine smaller: it fits at every turn
			uaHallCamera(eye, target);
			fit = min(fit, 0.60f * (eye - target).Length() * hallTall() * W / H / max(1.0f, (s_tip - s_tail) * 0.5f));
		}
		for (Part& p : s_parts)
			resize(p.model, fit);
		Matrix3D stand(1);
		stand.Set_Translation(Vector3(0.0f, 0.0f, lift - min(0.0f, s_low) * fit));
		if (flies)
			stand.Rotate_X(what.pitch - 0.125f);			// it leans, the sky stands still
		stand.Rotate_Z(what.yaw);
		if (sway > 0.0f)
			stand.Rotate_X(sinf(seconds * 0.7f) * 0.03f);
		if (fit != 1.0f)
			stand = times(stand, Matrix3D(fit, 0.0f, 0.0f, 0.0f, 0.0f, fit, 0.0f, 0.0f, 0.0f, 0.0f, fit, 0.0f));

		if (s_hall)
			return drawInHall(what, stand, fit);

		// the camera: the machine fills the middle between the columns
		const Real half = 0.255f, pitch = flies ? 0.0f : 0.13f, room = flies ? s_size : SCENE, away = room / (sinf(half) * (flies ? 0.80f : 0.86f)) / max(0.4f, what.zoom);
		const Real aside = -FREE * tanf(half) * away * W / H;		// free of the texts at the left
		const Vector3 target(aside, 0.0f, flies ? s_middle * 0.92f - s_size * 0.10f : SCENE * 0.12f);
		const Vector3 eye(aside, -cosf(pitch) * away, flies ? target.Z + sinf(pitch) * away : max(1.6f, target.Z + sinf(pitch) * away));
		Matrix3D look;
		look.Look_At(eye, target, 0.0f);
		s_camera->Set_Transform(look);
		const Real tall = tanf(half);
		s_camera->Set_View_Plane(2.0f * atanf(tall * W / H), 2.0f * half);
		s_camera->Set_Clip_Planes(max(1.0f, away * 0.05f), away + 1600.0f);
		const Real down = asinf((eye.Z - target.Z) / away);
		const Int horizon = (Int)(H * (0.5f - 0.5f * tanf(down) / tall));

		const Real up = mood.height * (Real)WWMATH_PI / 180.0f, side = mood.side * (Real)WWMATH_PI / 180.0f;
		const Vector3 way(-sinf(side) * cosf(up), cosf(side) * cosf(up), -sinf(up));		// the light travels from behind the camera
		s_scene->Set_Ambient_Light(Vector3(mood.ambient.r, mood.ambient.g, mood.ambient.b) * (flies ? 1.0f : 1.0f + 0.22f * s_air.evening));
		aim(s_sun, way, mood.sun);
		// in the evening the red sky behind the machine draws its edges
		const Real dusk = flies ? 0.0f : s_air.evening;
		aim(s_back, Vector3(mix(0.75f, 0.42f, dusk), mix(-0.55f, -0.86f, dusk), mix(-0.36f, -0.28f, dusk)), mix(mood.back, Rgb{ 1.25f, 0.72f, 0.34f }, dusk));
		DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, TRUE);		// the flat pictures and the effects before them leave it off
		if (flies)
		{
			drawHigh(what, eye, away, seconds);
			const Real late = s_air.evening + 0.7f * s_air.fog;		// in the evening and over the fog the sun stands before us, low on the right: it draws the rims
			aim(s_back, Vector3(mix(0.75f, -0.30f, late), mix(-0.55f, -0.93f, late), mix(-0.36f, -0.20f, late)), mix(mood.back, Rgb{ 1.15f, 0.66f, 0.32f }, late));
			s_scene->Set_Ambient_Light(Vector3(mood.ambient.r * (1.3f + 0.35f * late), mood.ambient.g * (1.3f + 0.35f * late), mood.ambient.b * (1.3f + 0.35f * late)));		// the sky lights it from below too
			for (Part& p : s_parts)
			{
				p.model->Set_Transform(times(stand, p.at));
				turnBlades(p.model, seconds);
				s_scene->Add_Render_Object(p.model);
			}
			DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, TRUE);
			beginMetal(stand, fit, TRUE);
			WW3D::Render(s_scene, s_camera, false, true);
			uaMetalEnd();
			for (Part& p : s_parts)
				s_scene->Remove_Render_Object(p.model);
			drawFire(stand, eye, what.calm ? 5.0f : seconds);
			drawLamps(stand, max(0.22f, s_size * 0.022f), mix(LAMPS_ON[s_gone < 1.0f ? s_weatherBefore : s_weather], LAMPS_ON[s_weather], s_gone), FALSE);
			drawClouds(eye, away, TRUE);
			if (s_air.rain > 0.0f)
				drawRain(seconds, s_air.rain);
			return !s_parts.empty();
		}

		// 1. sky and far trees, flat
		// the far trees stand where the ground ends, not on the true horizon: nothing empty between them
		const Real edge = 375.0f, under = atanf(eye.Z / (away + edge));
		const Int foot = max(horizon, (Int)(H * (0.5f + 0.5f * tanf(under - down) / tall)));
		drawSky(mood, max(-H / 4, foot), 0.0f);
		TheDisplay->flush();

		// 2. the ground and the shadows on it
		DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, TRUE);
		render(s_dark, { s_dirt }, TRUE);
		render(s_dark, { s_grass });
		render(s_dark, { s_track });
		const Real steep = max(0.22f, -way.Z);
		Matrix3D flat(1.0f, 0.0f, way.X / steep, 0.0f, 0.0f, 1.0f, way.Y / steep, 0.0f, 0.0f, 0.0f, 0.0f, 0.15f);
		for (std::vector<Part> *parts : { &s_props, &s_parts })
		{
			for (Part& p : *parts)
			{
				const Matrix3D at = parts == &s_parts ? times(stand, p.at) : p.at;
				p.model->Set_Transform(times(flat, at));
				s_dark->Add_Render_Object(p.model);
			}
		}
		WW3D::Render(s_dark, s_camera);
		for (std::vector<Part> *parts : { &s_props, &s_parts })
			for (Part& p : *parts)
				s_dark->Remove_Render_Object(p.model);
		render(s_dark, { s_dirtAgain });
		render(s_dark, { s_grassAgain });
		render(s_dark, { s_trackAgain });
		if (s_contact)
		{
			Matrix3D ground = stand;
			ground[2][3] = 0.36f;
			s_contact->Set_Transform(ground);
			render(s_dark, { s_contact });
		}
		render(s_dark, { s_stones });

		// 3. what stands on it
		for (Part& p : s_props)
		{
			p.model->Set_Transform(p.at);
			s_scene->Add_Render_Object(p.model);
		}
		for (Part& p : s_parts)
		{
			p.model->Set_Transform(times(stand, p.at));
			s_scene->Add_Render_Object(p.model);
		}
		beginMetal(stand, fit, FALSE);
		WW3D::Render(s_scene, s_camera);
		uaMetalEnd();
		for (std::vector<Part> *parts : { &s_props, &s_parts })
			for (Part& p : *parts)
				s_scene->Remove_Render_Object(p.model);
		render(s_dark, { s_blades });

		// 4. what lies in the air before it
		if (s_air.rain > 0.0f)
			drawRain(seconds, s_air.rain);
		return !s_parts.empty();
	}

	/// how much larger than the screen the scene is drawn before it is scaled down: smooth edges for machines, shadows, grass and nets alike
	Real canvasGrow( Real seconds )
	{
		const Real points = (Real)TheDisplay->getWidth() * TheDisplay->getHeight();
		Real grow = min(2.0f, max(1.0f, sqrtf(8.3e6f / points)));
		// a weak computer gets less of it: when 40 pictures in a row were slower than 52 a second. Not less than that: a display of 60 shows no faster ones
		const Real dt = seconds - s_canvasClock;
		s_canvasClock = seconds;
		if (UASelfTest_on())
		{
			static Real s_sum = 0.0f;
			static Int s_count = 0;
			if (dt < 1.0f)			// not the time before the screen was opened
				s_sum += dt;
			else
				--s_count;
			if (s_sum > 5.0f)
			{
				fprintf(stderr, "[ARMIES] %.1f ms a picture, weather %d, %s\n", s_sum * 1000.0f / max(1, s_count), s_weather, s_flies ? "sky" : "ground");
				s_sum = 0.0f;
				s_count = 0;
			}
			++s_count;
		}
		if (dt > 0.019f && dt < 0.4f && !s_built && !UASelfTest_on())
			++s_canvasSlow;
		else
			s_canvasSlow = 0;
		if (s_canvasSlow > 40 && s_canvasLess < 2 && s_old <= 0.0f)
		{
			++s_canvasLess;
			s_canvasSlow = 0;
		}
		return s_canvasLess == 2 ? 1.0f : s_canvasLess == 1 ? min(grow, 1.5f) : grow;
	}

	Bool draw( const UADiorama& wanted )
	{
		UADiorama what = wanted;
		if (what.manNear && !uaHallThere())			// no hall, no machine to lean at: he stands on the field as before
		{
			what.thing = what.man;
			what.model = what.manModel;
			what.animation = what.manAnimation;
			what.man = nullptr;
			what.manNear = FALSE;
		}
		if (!what.thing || !W3DDisplay::m_assetManager || !TheDisplay || !TheMappedImageCollection)
			return drawScene(what);
		TheDisplay->flush();
		const Real now = (timeGetTime() & 0xffffff) / 1000.0f, dt = min(UASelfTest_on() ? 0.4f : 0.05f, max(0.0f, now - s_canvasClock));		// one slow picture does not make it jump
		const Bool canvas = TheW3DPostProcess && TheW3DPostProcess->beginCanvas(canvasGrow(now));
		s_oldNew = FALSE;
		const Bool drawn = drawScene(what);
		if (!canvas)
			s_old = 0.0f;
		else
		{
			TheDisplay->flush();
			if (!s_oldNew)
				s_old = max(0.0f, s_old - dt / s_oldFor);
			TheW3DPostProcess->fadeCanvas(step(0.0f, 1.0f, s_old));
			const float middle[4] = { 0.20f, 0.10f, 0.80f, 0.84f };		// the machine; round it lie the columns and the shade
			TheW3DPostProcess->endCanvas(nullptr, middle);
		}
		if (drawn)
			drawMist(what);
		return drawn;
	}

	/// everything that belongs to the machine on the field changes places with that of a tile
	void swapShown( Shown& other )
	{
		std::swap(s_parts, other.parts);
		std::swap(s_nozzles, other.nozzles);
		std::swap(s_lamps, other.lamps);
		std::swap(s_shown, other.thing);
		std::swap(s_color, other.color);
		std::swap(s_look, other.look);
		std::swap(s_size, other.size);
		std::swap(s_low, other.low);
		std::swap(s_middle, other.middle);
		std::swap(s_contact, other.contact);
		std::swap(s_tail, other.tail);
		std::swap(s_tip, other.tip);
		std::swap(s_flank, other.flank);
		std::swap(s_tall, other.tall);
	}

	void drawTile( const UADiorama& what, Int tile, Int x, Int y, Int w, Int h )
	{
		if (!what.thing || !s_scene || tile < 0 || tile >= TILES || w < 1 || h < 1)
			return;
		swapShown(s_tiles[tile]);
		if ((what.thing != s_shown || what.color != s_color || what.look != s_look) && !s_built)
		{
			show(what.thing, what.color, what.house, what.model, what.animation, TRUE, what.look);
			s_built = TRUE;					// one a picture, the others wait
		}
		if (s_shown && !s_parts.empty())
		{
			TheDisplay->flush();
			const Bool canvas = TheW3DPostProcess && TheW3DPostProcess->beginCanvas(s_canvasLess == 2 ? 1.0f : min(s_canvasLess ? 1.5f : 2.0f, max(1.0f, sqrtf(8.3e6f / ((Real)TheDisplay->getWidth() * TheDisplay->getHeight())))));
			if (canvas)
			{
				TheDisplay->drawFillRect(x - 1, y - 1, w + 2, h + 2, what.ground);		// the panel under it, as the screen has it already
				TheDisplay->drawFillRect(x - 1, y - 1, w + 2, h * 55 / 100, what.groundHigh);
				TheDisplay->flush();
			}
			const Mood& mood = MOODS[UADIO_DAY];
			const Real half = 0.13f, tall = tanf(half), pitch = 0.17f;
			const Real away = max(s_size * 0.70f / (tall * w / h), (s_middle * 1.12f + s_size * 0.10f) / tall) + s_size * 0.2f;
			const Vector3 target(0.0f, 0.0f, s_middle), eye(0.0f, -cosf(pitch) * away, target.Z + sinf(pitch) * away);
			Matrix3D look, stand(1);
			look.Look_At(eye, target, 0.0f);
			stand.Set_Translation(Vector3(0.0f, 0.0f, -s_low));
			stand.Rotate_Z(-0.50f);
			s_camera->Set_Transform(look);
			s_camera->Set_View_Plane(2.0f * atanf(tall * w / h), 2.0f * half);
			s_camera->Set_Clip_Planes(max(1.0f, away * 0.1f), away * 3.0f);
			const Real W = TheDisplay->getWidth(), H = TheDisplay->getHeight();
			s_camera->Set_Viewport(Vector2(x / W, y / H), Vector2((x + w) / W, (y + h) / H));
			s_scene->Set_Ambient_Light(Vector3(mood.ambient.r, mood.ambient.g, mood.ambient.b));
			aim(s_sun, Vector3(-0.39f, 0.56f, -0.73f), mood.sun);
			aim(s_back, Vector3(0.75f, -0.55f, -0.36f), mood.back);
			for (Part& p : s_parts)
			{
				p.model->Set_Transform(times(stand, p.at));
				s_scene->Add_Render_Object(p.model);
			}
			DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, TRUE);
			WW3D::Render(s_scene, s_camera, false, true);
			for (Part& p : s_parts)
				s_scene->Remove_Render_Object(p.model);
			s_camera->Set_Viewport(Vector2(0.0f, 0.0f), Vector2(1.0f, 1.0f));
			if (canvas)
			{
				const int part[4] = { x, y, w, h };
				TheW3DPostProcess->endCanvas(part);
			}
		}
		swapShown(s_tiles[tile]);
	}
}

void uaDioramaInit()
{
	g_uaDioramaDraw = draw;
	g_uaDioramaTile = drawTile;
	g_uaDioramaLooks = looks;
	g_uaDioramaGear = gear;
}

void uaDioramaOver()
{
	freeParts(s_gearNext);
	freeParts(s_parts);
	dropBigTextures();
	uaMetalRelease();
	uaHallRelease();
	dropSky();
	for (Shown& tile : s_tiles)
	{
		freeParts(tile.parts);
		tile.thing = nullptr;
		freeMesh(tile.contact);
	}
	freeMesh(s_next.contact);
	freeMesh(s_contact);
	freeParts(s_next.parts);
	s_next.thing = nullptr;
	for (Shown *man : { &s_man, &s_manNext })
	{
		freeParts(man->parts);
		freeMesh(man->contact);
		man->thing = nullptr;
	}
	s_near = 0.0f;
	s_veil = 1.0f;
	freeField();
	s_shown = nullptr;
	s_weather = -1;
	if (s_scene)
	{
		s_scene->Remove_Render_Object(s_sun);
		s_scene->Remove_Render_Object(s_back);
	}
	REF_PTR_RELEASE(s_sun);
	REF_PTR_RELEASE(s_back);
	REF_PTR_RELEASE(s_camera);
	REF_PTR_RELEASE(s_dark);
	REF_PTR_RELEASE(s_scene);
}
