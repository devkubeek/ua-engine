// UA build: see UAHall.h. Drawn past the renderer: a fixed grid of points, the pictures projected on it by the texture stage.

#include "W3DDevice/GameClient/UAHall.h"

#include "Common/FileSystem.h"
#include "Common/file.h"
#include "GameClient/Color.h"
#include "GameClient/UADiorama.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/Renderer.h"
#include "WW3D2/shader.h"

#include <atomic>
#include <stdio.h>
#include <string.h>
#include <thread>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "../../../../GameEngine/Source/GameClient/stb_image.h"

namespace
{
	const char *const NAMES[UADIO_COUNT] = { "Day", "Evening", "Night", "Rain", "Fog" };
	enum { WHOLE, SHADE, AIR, ROUND, PICTURES };
	const char *const KINDS[PICTURES] = { "", "Shade", "Air", "Round" };
	enum { SUN_DAY, SUN_EVENING, SUNS, GRID = 224 };

	struct Picture
	{
		std::vector<char> file;
		stbi_uc *points = nullptr;
		std::vector<DWORD> colors;					// as the texture wants them
		int w = 0, h = 0;
		IDirect3DTexture8 *texture = nullptr;
	};
	struct Weather
	{
		Picture pictures[PICTURES];
		std::thread reader;
		std::atomic<bool> read;
		Bool asked = FALSE, ready = FALSE;
		Weather() : read(false) {}
	};
	Weather s_weathers[UADIO_COUNT];
	Picture s_wet;									// where the floor mirrors
	Picture s_paint;								// the colours of the hall without any light
	struct Lit { Vector3 at; DWORD color; };
	std::vector<Vector3> s_normals;
	IDirect3DVertexBuffer8 *s_litBuffer = nullptr;

	Int s_there = -1;
	Vector3 s_eye, s_target;
	Real s_tanX = 1.0f, s_tanY = 1.0f;
	Vector3 s_sun[SUNS];
	std::vector<UAHallBar> s_bars[SUNS];
	std::vector<Vector3> s_points;
	std::vector<WORD> s_corners;					// in columns BAND wide, each from above to below: a pass that only concerns the machine draws a part
	Int s_across = 0, s_down = 0;
	enum { BAND = 12 };
	IDirect3DVertexBuffer8 *s_pointBuffer = nullptr;
	IDirect3DIndexBuffer8 *s_cornerBuffer = nullptr;

	std::vector<char> readFile( const char *name )
	{
		std::vector<char> all;
		File *file = TheFileSystem ? TheFileSystem->openFile(name, File::READ | File::BINARY) : nullptr;
		if (!file)
			return all;
		all.resize(max(0, file->size()));
		if (!all.empty())
			all.resize(max(0, file->read(all.data(), (Int)all.size())));
		file->close();
		return all;
	}

	void axes( const Vector3& eye, const Vector3& target, Vector3& right, Vector3& up, Vector3& back )
	{
		back = eye - target;
		back.Normalize();
		right = Vector3(-back.Y, back.X, 0.0f);
		right.Normalize();
		Vector3::Cross_Product(back, right, &up);
	}

	/// the shape: how far everything is from the camera of the pictures, and the bars of the sun
	Bool readShape()
	{
		const std::vector<char> all = readFile("Art\\Hall\\UA_Hall.bin");
		struct Head { char mark[4]; Int across, down; Real eye[3], target[3], tanX, tanY; } head;
		if (all.size() < sizeof(head))
			return FALSE;
		memcpy(&head, all.data(), sizeof(head));
		const Int points = (head.across + 1) * (head.down + 1);
		if (memcmp(head.mark, "HALL", 4) != 0 || head.across % BAND != 0 || head.across < 1 || head.down < 1 || points > 65535 || all.size() < sizeof(head) + points * 4 + SUNS * (16 + GRID * GRID))
			return FALSE;
		s_eye.Set(head.eye[0], head.eye[1], head.eye[2]);
		s_target.Set(head.target[0], head.target[1], head.target[2]);
		s_tanX = head.tanX;
		s_tanY = head.tanY;
		Vector3 right, up, back;
		axes(s_eye, s_target, right, up, back);
		std::vector<Real> away(points);
		memcpy(away.data(), all.data() + sizeof(head), points * 4);
		s_points.resize(points);
		for (Int k = 0; k <= head.down; ++k)
			for (Int i = 0; i <= head.across; ++i)
			{
				const Int n = k * (head.across + 1) + i;
				s_points[n] = s_eye + (right * ((2.0f * i / head.across - 1.0f) * s_tanX) + up * ((1.0f - 2.0f * k / head.down) * s_tanY) - back) * away[n];
			}
		// which way the hall looks at every point: by the nearer of its neighbours, a step in depth is no wall
		s_normals.resize(points);
		for (Int k = 0; k <= head.down; ++k)
			for (Int i = 0; i <= head.across; ++i)
			{
				const Int wide = head.across + 1, n = k * wide + i, a = i > 0 ? n - 1 : n + 1, b = i < head.across ? n + 1 : n - 1, c = k > 0 ? n - wide : n + wide, d = k < head.down ? n + wide : n - wide;
				Vector3 x = fabsf(away[a] - away[n]) < fabsf(away[b] - away[n]) ? s_points[n] - s_points[a] : s_points[b] - s_points[n];
				Vector3 y = fabsf(away[c] - away[n]) < fabsf(away[d] - away[n]) ? s_points[n] - s_points[c] : s_points[d] - s_points[n];
				Vector3 normal;
				Vector3::Cross_Product(x, y, &normal);
				normal.Normalize();
				s_normals[n] = Vector3::Dot_Product(normal, s_eye - s_points[n]) < 0.0f ? -normal : normal;
			}
		s_corners.clear();
		s_across = head.across / BAND * BAND;
		s_down = head.down;
		for (Int n = 0; n < s_across * s_down; ++n)
			{
				const Int k = n / BAND % s_down, i = n / (BAND * s_down) * BAND + n % BAND;
				const WORD a = (WORD)(k * (head.across + 1) + i), b = (WORD)(a + 1), c = (WORD)(a + head.across + 1), d = (WORD)(c + 1);
				for (WORD v : { a, b, c, c, b, d })
					s_corners.push_back(v);
			}
		const char *at = all.data() + sizeof(head) + points * 4;
		for (Int s = 0; s < SUNS; ++s)
		{
			Real sun[4];
			memcpy(sun, at, 16);
			at += 16;
			s_sun[s].Set(sun[0], sun[1], sun[2]);
			const Real cell = 2.0f * sun[3] / GRID;
			std::vector<UAHallBar>& bars = s_bars[s];
			bars.clear();
			for (Int k = 0; k < GRID; ++k, at += GRID)
				for (Int i = 0; i < GRID;)
				{
					if (at[i])
					{
						++i;
						continue;
					}
					const Int from = i;
					while (i < GRID && !at[i])
						++i;
					const UAHallBar bar = { from * cell - sun[3], k * cell - sun[3], i * cell - sun[3], (k + 1) * cell - sun[3] };
					Bool grown = FALSE;			// the same bar in the row below it
					for (size_t n = bars.size(); n-- > 0 && bars[n].high > bar.low - 0.5f * cell && !grown;)
						if (bars[n].left == bar.left && bars[n].right == bar.right && bars[n].high < bar.high - 0.5f * cell)
						{
							bars[n].high = bar.high;
							grown = TRUE;
						}
					if (!grown)
						bars.push_back(bar);
				}
		}
		return TRUE;
	}

	void drop( Picture& p )
	{
		if (p.points)
			stbi_image_free(p.points);
		p.points = nullptr;
		if (p.texture)
			p.texture->Release();
		p.texture = nullptr;
		p.file.clear();
		std::vector<DWORD>().swap(p.colors);
	}

	void drop( Weather& w )
	{
		if (w.reader.joinable())
			w.reader.join();
		for (Picture& p : w.pictures)
			drop(p);
		w.read = false;
		w.asked = w.ready = FALSE;
	}

	void decode( Picture& p, int parts )
	{
		int has = 0;
		if (!p.file.empty())
			p.points = stbi_load_from_memory((const stbi_uc *)p.file.data(), (int)p.file.size(), &p.w, &p.h, &has, parts);
		std::vector<char>().swap(p.file);
	}

	/// wet: how much of the floor lets the mirrored machine through, goes into alpha. This runs beside the game
	void color( Picture& p, Bool wet )
	{
		if (!p.points)
			return;
		const Bool mask = wet && s_wet.points;
		p.colors.resize((size_t)p.w * p.h);
		const stbi_uc *in = p.points;
		for (Int y = 0; y < p.h; ++y)
		{
			const stbi_uc *water = mask ? s_wet.points + (y * s_wet.h / p.h) * s_wet.w : nullptr;
			DWORD *to = p.colors.data() + (size_t)y * p.w;
			for (Int x = 0; x < p.w; ++x, in += 3)
				to[x] = ((DWORD)(water ? 255 - water[x * s_wet.w / p.w] * 7 / 10 : 255) << 24) | (in[0] << 16) | (in[1] << 8) | in[2];
		}
		stbi_image_free(p.points);
		p.points = nullptr;
	}

	void make( Picture& p )
	{
		if (p.colors.empty())
			return;
		D3DLOCKED_RECT lock;
		if (SUCCEEDED(DX8Wrapper::_Get_D3D_Device8()->CreateTexture(p.w, p.h, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &p.texture)) && p.texture && SUCCEEDED(p.texture->LockRect(0, &lock, nullptr, 0)))
		{
			for (Int y = 0; y < p.h; ++y)
				memcpy((BYTE *)lock.pBits + y * lock.Pitch, p.colors.data() + (size_t)y * p.w, p.w * sizeof(DWORD));
			p.texture->UnlockRect(0);
		}
		std::vector<DWORD>().swap(p.colors);
	}

	Bool makeBuffers( LPDIRECT3DDEVICE8 dev )
	{
		if (s_pointBuffer && s_cornerBuffer)
			return TRUE;
		BYTE *to = nullptr;
		const UINT points = (UINT)(s_points.size() * sizeof(Vector3)), corners = (UINT)(s_corners.size() * sizeof(WORD));
		if (FAILED(dev->CreateVertexBuffer(points, D3DUSAGE_WRITEONLY, D3DFVF_XYZ, D3DPOOL_MANAGED, &s_pointBuffer)) || FAILED(s_pointBuffer->Lock(0, 0, &to, 0)))
			return FALSE;
		memcpy(to, s_points.data(), points);
		s_pointBuffer->Unlock();
		if (FAILED(dev->CreateIndexBuffer(corners, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_MANAGED, &s_cornerBuffer)) || FAILED(s_cornerBuffer->Lock(0, 0, &to, 0)))
			return FALSE;
		memcpy(to, s_corners.data(), corners);
		s_cornerBuffer->Unlock();
		return TRUE;
	}

	/// a camera as one matrix from the world: x and y over the depth, the depth itself
	D3DMATRIX through( const Vector3& eye, const Vector3& right, const Vector3& up, const Vector3& back, Real tanX, Real tanY )
	{
		D3DMATRIX m = {};
		for (Int r = 0; r < 4; ++r)
		{
			auto along = [&]( const Vector3& v ) { return r < 3 ? v[r] : -Vector3::Dot_Product(v, eye); };
			m.m[r][0] = along(right) / tanX;
			m.m[r][1] = along(up) / tanY;
			m.m[r][3] = -along(back);
		}
		return m;
	}
}

Bool uaHallThere()
{
	if (s_there < 0)
		s_there = TheFileSystem && TheFileSystem->doesFileExist("Art\\Hall\\UA_HallDay.jpg") && readShape();
	return s_there == 1;
}

void uaHallCamera( Vector3& eye, Vector3& target )
{
	eye = s_eye;
	target = s_target;
}

Bool uaHallReady( Int weather )
{
	if (!uaHallThere() || weather < 0 || weather >= UADIO_COUNT)
		return TRUE;
	Weather& w = s_weathers[weather];
	if (w.ready)
		return TRUE;
	if (!w.asked)
	{
		w.asked = TRUE;
		if (!s_wet.points)
		{
			s_wet.file = readFile("Art\\Hall\\UA_HallWet.jpg");
			decode(s_wet, 1);
		}
		for (Int i = 0; i < PICTURES; ++i)
		{
			char name[64];
			snprintf(name, sizeof(name), "Art\\Hall\\UA_Hall%s%s.jpg", NAMES[weather], KINDS[i]);
			if (TheFileSystem->doesFileExist(name))
				w.pictures[i].file = readFile(name);
		}
		w.reader = std::thread([&w]() { for (Int i = 0; i < PICTURES; ++i) { decode(w.pictures[i], 3); color(w.pictures[i], i == WHOLE); } w.read = true; });
	}
	if (!w.read)
		return FALSE;
	if (w.reader.joinable())
		w.reader.join();
	for (Picture& p : w.pictures)
		if (!p.colors.empty())
		{
			make(p);				// one a frame: all of them at once are felt as a jerk
			return FALSE;
		}
	w.ready = TRUE;
	return TRUE;
}

Bool uaHallHasSun( Int weather ) { return weather == UADIO_DAY || weather == UADIO_EVENING; }
Vector3 uaHallSun( Int weather ) { return s_sun[weather == UADIO_EVENING ? SUN_EVENING : SUN_DAY]; }
const std::vector<UAHallBar>& uaHallBars( Int weather ) { return s_bars[weather == UADIO_EVENING ? SUN_EVENING : SUN_DAY]; }
IDirect3DBaseTexture8 *uaHallRound( Int weather ) { return s_weathers[weather].pictures[ROUND].texture; }

void uaHallDraw( UAHallPass pass, Int weather, Real cover, const UAHallView& view )
{
	LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
	const Weather& w = s_weathers[weather];
	IDirect3DTexture8 *texture = pass == UAHALL_LAMPS ? s_paint.texture : pass >= UAHALL_AIR ? w.pictures[AIR].texture : pass == UAHALL_SHADE && w.pictures[SHADE].texture ? w.pictures[SHADE].texture : w.pictures[WHOLE].texture;
	if (!dev || !texture || cover <= 0.0f || !makeBuffers(dev))
		return;
	Renderer::Apply_Render_State_Changes();
	const Bool add = pass >= UAHALL_AIR, solid = pass == UAHALL_WHOLE && cover >= 1.0f;
	struct State { D3DRENDERSTATETYPE state; DWORD value, kept; } states[] =
	{
		{ D3DRS_LIGHTING, FALSE }, { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_FOGENABLE, FALSE }, { D3DRS_ALPHATESTENABLE, FALSE }, { D3DRS_ZENABLE, TRUE },
		{ D3DRS_ZWRITEENABLE, pass == UAHALL_WHOLE || pass == UAHALL_OVER }, { D3DRS_ZFUNC, pass == UAHALL_SHADE || pass == UAHALL_AIR_BEFORE ? D3DCMP_GREATER : D3DCMP_LESSEQUAL },
		{ D3DRS_ALPHABLENDENABLE, !solid }, { D3DRS_SRCBLEND, add ? D3DBLEND_ONE : D3DBLEND_SRCALPHA }, { D3DRS_DESTBLEND, add ? D3DBLEND_INVSRCCOLOR : D3DBLEND_INVSRCALPHA },
		{ D3DRS_TEXTUREFACTOR, (DWORD)(min(1.0f, cover) * 255.0f + 0.5f) * 0x01010101u },
	};
	const Bool wet = pass == UAHALL_OVER, lamps = pass == UAHALL_LAMPS;
	struct Stage { DWORD stage; D3DTEXTURESTAGESTATETYPE state; DWORD value, kept; } stages[] =
	{
		{ 0, D3DTSS_COLOROP, lamps ? D3DTOP_MODULATE4X : add ? D3DTOP_MODULATE : D3DTOP_SELECTARG1 }, { 0, D3DTSS_COLORARG1, D3DTA_TEXTURE }, { 0, D3DTSS_COLORARG2, (DWORD)(lamps ? D3DTA_DIFFUSE : D3DTA_TFACTOR) },
		{ 0, D3DTSS_ALPHAOP, wet ? D3DTOP_MODULATE : D3DTOP_SELECTARG2 }, { 0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE }, { 0, D3DTSS_ALPHAARG2, D3DTA_TFACTOR },
		{ 0, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_CAMERASPACEPOSITION }, { 0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT3 | D3DTTFF_PROJECTED },
		{ 0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP }, { 0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP }, { 0, D3DTSS_MINFILTER, D3DTEXF_LINEAR }, { 0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR }, { 0, D3DTSS_MIPFILTER, D3DTEXF_NONE },
		{ 1, D3DTSS_COLOROP, D3DTOP_DISABLE }, { 1, D3DTSS_ALPHAOP, D3DTOP_DISABLE },
	};
	for (State& s : states)
	{
		dev->GetRenderState(s.state, &s.kept);
		dev->SetRenderState(s.state, s.value);
	}
	for (Stage& s : stages)
	{
		dev->GetTextureStageState(s.stage, s.state, &s.kept);
		dev->SetTextureStageState(s.stage, s.state, s.value);
	}
	// world and view stay plain, so "the space of the camera" is the world, for the camera of the pictures too
	const D3DMATRIX plain = { { { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 } } };
	D3DMATRIX now = through(view.camera.Get_Translation(), view.camera.Get_X_Vector(), view.camera.Get_Y_Vector(), view.camera.Get_Z_Vector(), view.tanX, view.tanY);
	Vector3 right, up, back;
	axes(s_eye, s_target, right, up, back);
	const D3DMATRIX then = through(s_eye, right, up, back, s_tanX, s_tanY);
	D3DMATRIX onto = {};
	const Real deep = view.far_ / (view.far_ - view.close_);
	for (Int r = 0; r < 4; ++r)
	{
		now.m[r][2] = now.m[r][3] * deep - (r == 3 ? deep * view.close_ : 0.0f);
		onto.m[r][0] = 0.5f * then.m[r][0] + 0.5f * then.m[r][3];
		onto.m[r][1] = -0.5f * then.m[r][1] + 0.5f * then.m[r][3];
		onto.m[r][2] = then.m[r][3];
	}
	struct Turn { D3DTRANSFORMSTATETYPE state; const D3DMATRIX *value; D3DMATRIX kept; } turns[] = { { D3DTS_WORLD, &plain }, { D3DTS_VIEW, &plain }, { D3DTS_PROJECTION, &now }, { D3DTS_TEXTURE0, &onto } };
	for (Turn& t : turns)
	{
		dev->GetTransform(t.state, &t.kept);
		dev->SetTransform(t.state, t.value);
	}
	dev->SetPixelShader(0);
	dev->SetVertexShader(lamps ? D3DFVF_XYZ | D3DFVF_DIFFUSE : D3DFVF_XYZ);
	dev->SetTexture(0, texture);
	dev->SetTexture(1, nullptr);
	if (lamps)
		dev->SetStreamSource(0, s_litBuffer, sizeof(Lit));
	else
		dev->SetStreamSource(0, s_pointBuffer, sizeof(Vector3));
	dev->SetIndices(s_cornerBuffer, 0);
	// the whole, or only what lies before and behind the machine, its image or its shadow, seen from the camera of now
	Int first = 0, last = s_across / BAND, high = 0, low = s_down;
	if (pass != UAHALL_WHOLE && pass != UAHALL_AIR && !lamps)
	{
		const Real reach = view.reach * (pass == UAHALL_SHADE ? 2.0f : 1.0f);
		const Vector3 from = view.camera.Get_Translation();
		Real x0 = 1.0f, x1 = -1.0f, y0 = 1.0f, y1 = -1.0f;
		for (Int n = 0; n < 8; ++n)
		{
			// a corner of the box round it, carried on along the look onto the hall: near things there lie before the wall behind them
			const Vector3 at((n & 1) ? reach : -reach, (n & 2) ? reach : -reach, (n & 4) ? (pass == UAHALL_AIR_BEFORE ? 30.0f : 0.0f) : (pass == UAHALL_OVER ? -30.0f : 0.0f));
			const Vector3 way = at - from;
			for (Int far_ = 0; far_ < 2; ++far_)
			{
				const Vector3 seen = from + way * (far_ ? 4.0f : 1.0f) - s_eye;
				const Real deep_ = max(1.0f, -Vector3::Dot_Product(seen, back)), x = Vector3::Dot_Product(seen, right) / deep_ / s_tanX, y = Vector3::Dot_Product(seen, up) / deep_ / s_tanY;
				x0 = min(x0, x); x1 = max(x1, x); y0 = min(y0, y); y1 = max(y1, y);
			}
		}
		first = max(0, (Int)floorf((x0 * 0.5f + 0.5f) * s_across / BAND));
		last = min(s_across / BAND, (Int)ceilf((x1 * 0.5f + 0.5f) * s_across / BAND));
		high = max(0, (Int)floorf((0.5f - y1 * 0.5f) * s_down) - 1);
		low = min(s_down, (Int)ceilf((0.5f - y0 * 0.5f) * s_down) + 1);
	}
	if (high == 0 && low == s_down && last > first)
		dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, (UINT)s_points.size(), first * BAND * s_down * 6, (last - first) * BAND * s_down * 2);
	else if (low > high)
		for (Int band = first; band < last; ++band)
			dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, (UINT)s_points.size(), (band * s_down + high) * BAND * 6, (low - high) * BAND * 2);
	for (const Turn& t : turns)
		dev->SetTransform(t.state, &t.kept);
	for (const Stage& s : stages)
		dev->SetTextureStageState(s.stage, s.state, s.kept);
	for (const State& s : states)
		dev->SetRenderState(s.state, s.kept);
	dev->SetTexture(0, nullptr);
	dev->SetStreamSource(0, nullptr, 0);
	dev->SetIndices(nullptr, 0);
	Renderer::Invalidate_Cached_Render_States();
	ShaderClass::Invalidate();
}

void uaHallLamps( const std::vector<UAHallLamp>& lamps, Int weather, const UAHallView& view )
{
	LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
	if (!dev || lamps.empty() || s_points.empty())
		return;
	if (!s_paint.texture)
	{
		if (!TheFileSystem->doesFileExist("Art\\Hall\\UA_HallPaint.jpg"))
			return;
		s_paint.file = readFile("Art\\Hall\\UA_HallPaint.jpg");
		decode(s_paint, 3);
		color(s_paint, FALSE);
		make(s_paint);
		if (!s_paint.texture)
			return;
	}
	const UINT size = (UINT)(s_points.size() * sizeof(Lit));
	BYTE *to = nullptr;
	if (!s_litBuffer && FAILED(dev->CreateVertexBuffer(size, D3DUSAGE_WRITEONLY, D3DFVF_XYZ | D3DFVF_DIFFUSE, D3DPOOL_MANAGED, &s_litBuffer)))
	{
		s_litBuffer = nullptr;
		return;
	}
	if (FAILED(s_litBuffer->Lock(0, 0, &to, 0)))
		return;
	Lit *lit = (Lit *)to;
	for (size_t n = 0; n < s_points.size(); ++n)
	{
		Vector3 sum(0.0f, 0.0f, 0.0f);
		for (const UAHallLamp& l : lamps)
		{
			Vector3 way = s_points[n] - l.at;
			const Real far2 = way.Length2();
			way *= 1.0f / sqrtf(max(1.0f, far2));
			const Real along = Vector3::Dot_Product(way, l.way);
			if (along < 0.2f)
				continue;
			const Real off = 2.0f * (1.0f - along);			// the angle squared
			const Real cone = 0.80f * expf(-off / 0.022f) + 0.20f * expf(-off / 0.20f), facing = -Vector3::Dot_Product(way, s_normals[n]);
			const Real much = l.power * cone * max(0.0f, facing) * 4000.0f / max(60.0f, far2);
			sum += Vector3(l.r, l.g, l.b) * much;
		}
		DWORD color = 0xff;
		for (Int c = 0; c < 3; ++c)
			color = (color << 8) | (DWORD)(min(1.0f, 0.25f * powf(min(2.6f, sum[c]), 0.4545f)) * 255.0f + 0.5f);
		lit[n].at = s_points[n];
		lit[n].color = color;
	}
	s_litBuffer->Unlock();
	uaHallDraw(UAHALL_LAMPS, weather, 1.0f, view);
}

void uaHallKeep( Int weather, Int other, Int wanted )
{
	for (Int i = 0; i < UADIO_COUNT; ++i)
		if (i != weather && i != other && i != wanted && s_weathers[i].asked && (s_weathers[i].ready || s_weathers[i].read))
			drop(s_weathers[i]);
}

void uaHallRelease()
{
	for (Weather& w : s_weathers)
		drop(w);
	drop(s_wet);
	drop(s_paint);
	if (s_litBuffer)
		s_litBuffer->Release();
	s_litBuffer = nullptr;
	if (s_pointBuffer)
		s_pointBuffer->Release();
	if (s_cornerBuffer)
		s_cornerBuffer->Release();
	s_pointBuffer = nullptr;
	s_cornerBuffer = nullptr;
}
