// UAMoment.cpp - the start of the game, victory and defeat (see UAMoment.h). Pictures: tools/moments.

#include "PreRTS.h"

#include "GameClient/UAMoment.h"

#include "Common/AudioAffect.h"
#include "Common/AudioEventRTS.h"
#include "Common/FileSystem.h"
#include "Common/file.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/Color.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Mouse.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UAMen.h"
#include "GameClient/UAScenes.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/VideoPlayer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/ScriptEngine.h"
#include "GameNetwork/NetworkInterface.h"

#include <time.h>
#include <vector>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "stb_image.h"

namespace
{
	enum Kind { NOTHING, INTRO, WAITS, LEAVES, FINALE };	// WAITS: the name stays while the menu loads
	Kind s_kind = NOTHING;
	UnsignedInt s_begin = 0;		///< clock at the start of the present kind
	Real s_leaveAt = -1.0f;			///< of the finale: when the player went on, -1 = not yet
	Bool s_left = FALSE;			///< of the finale: the match has been told to end
	Bool s_won = FALSE;
	Int s_side = 0;					///< of the player: 1 West, 2 East
	Int s_testKind = -1;
	Real s_testSecond = 0.0f;
	Int s_percent = -1;
	Bool s_first = FALSE;			///< the first picture loads the others, the clock starts after it
	Bool s_short = FALSE;			///< of the start: the name alone
	Bool s_result = FALSE;			///< there was a finale: its picture stands behind the table
	UnsignedInt s_sound = 0;

	// seconds of the start: three shots, black and silence, then one blow and the name
	const Real FILM_END = 3.9f, NAME = 4.3f, INTRO_END = 5.8f, LEAVE = 0.45f;
	// seconds of the end: the headquarters falls, dust closes the picture, the other picture comes out of it
	const Real DUST = 3.5f, CLOSED = 4.9f, WORD = 5.7f, MAY_GO = 6.8f, GO = 0.5f;

	DisplayString *s_words[2] = { nullptr, nullptr };

	Real clamp01( Real v ) { return min(1.0f, max(0.0f, v)); }
	Real part( Real t, Real from, Real to ) { return clamp01((t - from) / (to - from)); }
	Real smooth( Real v ) { return v * v * (3.0f - 2.0f * v); }
	Real easeOut( Real v ) { const Real u = 1.0f - v; return 1.0f - u * u * u; }
	Real mix( Real a, Real b, Real v ) { return a + (b - a) * v; }
	/// the same "random" number for the same thing in every picture; never the random numbers of the game
	Real dice( Int n, Int what ) { const Real v = sinf((Real)n * 12.9898f + (Real)what * 78.233f) * 43758.547f; return v - floorf(v); }

	Color white( Real alpha ) { return GameMakeColor(255, 255, 255, (Int)(255.0f * clamp01(alpha))); }
	/// for added light the brightness is in the colour itself
	Color light( Int r, Int g, Int b, Real v )
	{
		v = clamp01(v);
		return GameMakeColor((Int)(r * v), (Int)(g * v), (Int)(b * v), 255);
	}

	const Image *picture( const char *name )
	{
		return TheMappedImageCollection ? TheMappedImageCollection->findImageByName(AsciiString(name)) : nullptr;
	}

	/// a picture by its middle and half size
	void put( const Image *image, Real x, Real y, Real halfW, Real halfH, Color c, Bool add )
	{
		if (image && halfW >= 0.5f && halfH >= 0.5f)
			TheDisplay->drawImage(image, (Int)floorf(x - halfW + 0.5f), (Int)floorf(y - halfH + 0.5f), (Int)floorf(x + halfW + 0.5f), (Int)floorf(y + halfH + 0.5f), c,
				add ? Display::DRAW_IMAGE_ADDITIVE : Display::DRAW_IMAGE_ALPHA);
	}

	void clipTo( Real x0, Real y0, Real x1, Real y1 )
	{
		IRegion2D clip;
		clip.lo.x = (Int)x0; clip.lo.y = (Int)y0; clip.hi.x = (Int)x1; clip.hi.y = (Int)y1;
		TheDisplay->setClipRegion(&clip);
	}
	void clipOff() { TheDisplay->enableClipping(FALSE); }

	/// a place of 1920 x 1080 on the screen: the picture is as high as the screen, the middle stays the middle
	struct Stage
	{
		Real w, h, k;
		Stage() : w((Real)TheDisplay->getWidth()), h((Real)TheDisplay->getHeight()) { k = min(h / 1080.0f, w / 1440.0f); }
		Real x( Real v ) const { return w * 0.5f + (v - 960.0f) * k; }
		Real y( Real v ) const { return h * 0.5f + (v - 540.0f) * k; }
	};

	void write( Int slot, const WideChar *text, const char *fontName, Real size, Real x, Real y, Color c, const Stage& at )
	{
		UnsignedByte r, g, b, a;
		GameGetColorComponents(c, &r, &g, &b, &a);
		if (a == 0 || !TheDisplayStringManager || !TheFontLibrary)
			return;
		DisplayString *&string = s_words[slot];
		if (!string)
			string = TheDisplayStringManager->newDisplayString();
		const Int points = max(8, (Int)(size * at.k * 0.75f + 0.5f));
		GameFont *font = TheFontLibrary->getFont(AsciiString(fontName), points, FALSE);
		if (!font)
			font = TheFontLibrary->getFont(AsciiString("Arial"), points, TRUE);
		if (font && string->getFont() != font)
			string->setFont(font);
		const UnicodeString words(text);
		if (string->getText().compare(words) != 0)
			string->setText(words);
		Int w = 0, h = 0;
		string->getSize(&w, &h);
		string->draw((Int)(at.x(x) - w * 0.5f), (Int)(at.y(y) - h * 0.5f), c, GameMakeColor(0, 0, 0, a));
	}

	/// a gleam that runs over a picture
	void gleam( const Image *image, Real x, Real y, Real halfW, Real halfH, Real run, Real wide, Real strength )
	{
		if (run <= 0.0f || run >= 1.0f)
			return;
		for (Int i = 0; i < 7; ++i)
		{
			const Real at = x + mix(-halfW, halfW, run), half = wide * (1.6f - 0.22f * i);
			clipTo(at - half, y - halfH, at + half, y + halfH);
			put(image, x, y, halfW, halfH, light(52, 47, 34, strength), TRUE);
		}
		clipOff();
	}

	/// sparks that fly from a place and fall
	void sparks( Int seed, Int count, Real x, Real y, Real age, Real speed, Real k )
	{
		const Image *spark = picture("UA_AnnE15");
		if (age <= 0.0f || age >= 1.2f)
			return;
		for (Int i = 0; i < count; ++i)
		{
			const Real a = (Real)i * 2.399963f + (Real)seed, life = 0.45f + 0.7f * dice(i, seed), old = age / life;
			if (old >= 1.0f)
				continue;
			const Real way = speed * (0.25f + dice(i, seed + 1)) * age * (1.0f - 0.35f * old), size = (3.5f + 4.0f * dice(i, seed + 2)) * k * (1.0f - 0.6f * old);
			put(spark, x + cosf(a) * way * k, y + (sinf(a) * way * 0.8f + 260.0f * age * age) * k, size * 1.6f, size, light(255, 186, 84, 1.0f - old), TRUE);
		}
	}

	//--------------------------------------------------------------------------------------------- the start
	/// a picture of three bytes a point into the memory of a video buffer
	void toBuffer( const UnsignedByte *rgb, Int w, Int h, UnsignedByte *out, VideoBuffer *buffer )
	{
		const Int pitch = buffer->pitch();
		for (Int y = 0; y < h; ++y)
		{
			const stbi_uc *in = rgb + y * w * 3;
			UnsignedByte *line = out + y * pitch;
			switch (buffer->format())
			{
				case VideoBuffer::TYPE_X8R8G8B8:
					for (Int x = 0; x < w; ++x, in += 3)
						((UnsignedInt *)line)[x] = 0xff000000u | in[0] << 16 | in[1] << 8 | in[2];
					break;
				case VideoBuffer::TYPE_R8G8B8:
					for (Int x = 0; x < w; ++x, in += 3, line += 3)
					{
						line[0] = in[2];
						line[1] = in[1];
						line[2] = in[0];
					}
					break;
				case VideoBuffer::TYPE_R5G6B5:
					for (Int x = 0; x < w; ++x, in += 3)
						((UnsignedShort *)line)[x] = (UnsignedShort)((in[0] >> 3) << 11 | (in[1] >> 2) << 5 | in[2] >> 3);
					break;
				case VideoBuffer::TYPE_X1R5G5B5:
					for (Int x = 0; x < w; ++x, in += 3)
						((UnsignedShort *)line)[x] = (UnsignedShort)(0x8000 | (in[0] >> 3) << 10 | (in[1] >> 3) << 5 | in[2] >> 3);
					break;
				default:
					break;
			}
		}
	}

	/// A short film: pictures (JPEG) one after the other in one file, made by tools/moments/film.py. There is no player for
	/// movies on every system, and these four seconds need none.
	class Film
	{
	public:
		~Film() { close(); }
		Bool open( const char *name )
		{
			close();
			File *file = TheFileSystem ? TheFileSystem->openFile(name, File::READ | File::BINARY) : nullptr;
			if (!file)
				return FALSE;
			const Int size = file->size();
			char *all = file->readEntireAndClose();
			if (!all)
				return FALSE;
			m_data.assign((const UnsignedByte *)all, (const UnsignedByte *)all + size);
			delete [] all;
			if (size < 20 || memcmp(m_data.data(), "UAF1", 4) != 0 || number(4) <= 0 || number(4) > 4096 || number(8) <= 0 || number(8) > 4096 || number(12) <= 0
				|| number(12) > 10000 || number(16) <= 0 || (size_t)size < 20 + ((size_t)number(12) + 1) * 4)
			{
				close();
				return FALSE;
			}
			m_shown = -1;
			return TRUE;
		}
		void close()
		{
			m_data.clear();
			m_data.shrink_to_fit();
			delete m_buffer;
			m_buffer = nullptr;
		}
		Bool isOpen() const { return !m_data.empty(); }
		/// the picture of a second in the middle of the screen, as wide as the screen
		void draw( Real second )
		{
			if (!isOpen())
				return;
			const Int w = number(4), h = number(8), count = number(12), n = max(0, min(count - 1, (Int)(second * number(16))));
			if (n != m_shown && !decode(n, w, h))
				return;
			const Real screenW = (Real)TheDisplay->getWidth(), screenH = (Real)TheDisplay->getHeight(), k = min(screenW / w, screenH / h);
			const Int halfW = (Int)(w * k * 0.5f + 0.5f), halfH = (Int)(h * k * 0.5f + 0.5f), cx = (Int)(screenW * 0.5f), cy = (Int)(screenH * 0.5f);
			TheDisplay->drawVideoBuffer(m_buffer, cx - halfW, cy - halfH, cx + halfW, cy + halfH);
		}

	private:
		Int number( size_t at ) const { Int v; memcpy(&v, &m_data[at], 4); return v; }		// little endian, as every system of ours
		Bool decode( Int n, Int w, Int h )
		{
			const Int from = number(20 + n * 4), to = number(24 + n * 4);
			if (from < 0 || to <= from || (size_t)to > m_data.size())
				return FALSE;
			if (!m_buffer)
			{
				m_buffer = TheDisplay->createVideoBuffer();
				if (!m_buffer || !m_buffer->allocate(w, h))
				{
					close();
					return FALSE;
				}
			}
			Int gotW = 0, gotH = 0, parts = 0;
			stbi_uc *rgb = stbi_load_from_memory(&m_data[from], to - from, &gotW, &gotH, &parts, 3);
			UnsignedByte *out = rgb && gotW == w && gotH == h ? (UnsignedByte *)m_buffer->lock() : nullptr;
			if (out)
			{
				toBuffer(rgb, w, h, out, m_buffer);
				m_buffer->unlock();
				m_shown = n;
			}
			stbi_image_free(rgb);
			return out != nullptr;
		}

		std::vector<UnsignedByte> m_data;		///< "UAF1", width, height, count, pictures in a second, count + 1 places, pictures
		VideoBuffer *m_buffer = nullptr;
		Int m_shown = -1;
	};
	Film s_film;
	const char *const FILM = "Data\\Movies\\UA_Start.uaf";

	const Real LOGO_W = 1000.0f, LOGO_H = LOGO_W * 439.0f / 1933.0f;

	/// The approved name, nothing added to it: quiet dark ground and light that goes slowly over the metal once. since: seconds from the blow
	void drawName( Real since, Real alpha, const Stage& at )
	{
		TheDisplay->drawFillRect(0, 0, (Int)at.w, (Int)at.h, GameMakeColor(6, 6, 6, (Int)(255 * alpha)));
		const Image *logo = picture("UA_Name");
		const Real x = at.x(960.0f), y = at.y(540.0f), halfW = LOGO_W * 0.5f * at.k, halfH = LOGO_H * 0.5f * at.k;
		put(logo, x, y, halfW, halfH, white(part(since, 0.0f, 0.10f) * alpha), FALSE);
		const Real run = part(since, 0.15f, 2.6f);
		if (alpha >= 1.0f && run > 0.0f && run < 1.0f)
		{
			const Real mid = x + mix(-1.3f, 1.3f, run) * halfW, strength = sinf(run * PI);
			for (Int i = 0; i < 8; ++i)
			{
				const Real half = halfW * (0.40f - 0.045f * i);
				clipTo(max(0.0f, mid - half), y - halfH, min(at.w, max(0.0f, mid + half)), y + halfH);
				put(logo, x, y, halfW, halfH, light(16, 14, 9, strength), TRUE);
			}
			clipOff();
		}
	}

	void drawIntro( Real t, const Stage& at )
	{
		if (t >= NAME)
		{
			drawName(t - NAME, 1.0f, at);
			return;
		}
		TheDisplay->drawFillRect(0, 0, (Int)at.w, (Int)at.h, GameMakeColor(0, 0, 0, 255));
		if (t < FILM_END)
			s_film.draw(t);
	}

	/// The whole start is for the first time of a day, later the name is enough. The day stands in a small file of the player
	Bool firstToday()
	{
		char today[16] = "", known[16] = "";
		const time_t now = time(nullptr);
		if (const tm *day = localtime(&now))
			strftime(today, sizeof(today), "%Y-%m-%d", day);
		AsciiString path = TheGlobalData->getPath_UserData();
		path.concat("UA_LastStart.txt");
		if (FILE *file = fopen(path.str(), "r"))
		{
			if (!fgets(known, sizeof(known), file))
				known[0] = 0;
			fclose(file);
		}
		if (strncmp(today, known, 10) == 0)
			return FALSE;
		if (FILE *file = fopen(path.str(), "w"))
		{
			fputs(today, file);
			fclose(file);
		}
		return TRUE;
	}

	/// what the menu still has to load, as a thin line under the name
	void drawProgress( Int percent, Real alpha, const Stage& at )
	{
		if (percent < 0)
			return;
		const Real y = 540.0f + LOGO_H * 0.5f + 96.0f, w = 420.0f;
		const Int h = max(2, (Int)(3.0f * at.k));
		TheDisplay->drawFillRect((Int)at.x(960.0f - w * 0.5f), (Int)at.y(y), (Int)(w * at.k), h, GameMakeColor(255, 255, 255, (Int)(30 * alpha)));
		TheDisplay->drawFillRect((Int)at.x(960.0f - w * 0.5f), (Int)at.y(y), (Int)(w * at.k * clamp01(percent / 100.0f)), h, GameMakeColor(242, 181, 58, (Int)(255 * alpha)));
	}

	//--------------------------------------------------------------------------------------------- the end of a match
	/// Clouds of dust that rise from below until nothing else is to be seen, and later go apart. t: second of the end
	void drawDust( Real t, Bool won, const Stage& at )
	{
		if (t <= DUST || t >= CLOSED + 3.4f)
			return;
		const Image *cloud = picture("UA_EndDust");
		const Int r = won ? 134 : 104, g = won ? 118 : 98, b = won ? 98 : 92;
		const Real shut = smooth(part(t, DUST + 0.9f, CLOSED)), open = smooth(part(t, CLOSED + 0.05f, CLOSED + 0.7f));
		const Real fog = shut * (1.0f - open);
		TheDisplay->drawFillRect(0, 0, (Int)at.w, (Int)at.h, GameMakeColor((Int)(r * 0.62f), (Int)(g * 0.62f), (Int)(b * 0.62f), (Int)(255 * fog)));
		for (Int i = 0; i < 44; ++i)
		{
			const Real born = DUST + 1.1f * powf(i / 44.0f, 0.6f), age = t - born;
			if (age <= 0.0f)
				continue;
			const Real side = dice(i, 1) * 2.0f - 1.0f, rise = 1.0f - expf(-age * 1.5f), away = max(0.0f, t - CLOSED);
			const Real x = at.w * (0.5f + side * (0.20f + 0.36f * rise + 0.16f * away)), y = at.h * (1.12f - rise * (0.30f + 0.95f * dice(i, 2)) - 0.03f * away);
			const Real size = at.h * (0.20f + 0.26f * dice(i, 3) + 0.24f * rise + 0.07f * age), alpha = part(age, 0.0f, 0.5f) * (1.0f - smooth(part(t, CLOSED + 0.3f * dice(i, 4), CLOSED + 0.5f + 1.3f * dice(i, 4))));
			const Real shade = 0.72f + 0.42f * dice(i, 5);
			put(cloud, x, y, size * 1.5f, size, GameMakeColor(min(255, (Int)(r * shade)), min(255, (Int)(g * shade)), min(255, (Int)(b * shade)), (Int)(200 * alpha)), FALSE);
		}
	}

	/// Grass right before the camera. It is one picture, cut into thin stripes that lean the more the higher they are
	void drawGrass( Real t, Real shiftX, Color c, const Stage& at )
	{
		const Image *grass = picture("UA_EndGrass");
		const Real h = at.h * 0.24f, w = h * 4.0f, bottom = at.h * 1.035f;
		const Int STRIPES = 20, COPIES = (Int)(at.w / w) + 3;
		for (Int i = 0; i < STRIPES; ++i)
		{
			const Real y0 = floorf(bottom - h * (i + 1) / STRIPES), y1 = floorf(bottom - h * i / STRIPES), high = (i + 0.5f) / STRIPES;
			if (y0 >= at.h)
				continue;
			clipTo(0.0f, max(0.0f, y0), at.w, min(at.h, y1));
			const Real lean = high * high * h * (0.10f * sinf(t * 1.3f) + 0.05f * sinf(t * 3.1f + 1.0f) + 0.06f);
			for (Int n = 0; n < COPIES; ++n)
				put(grass, at.w * 0.5f + shiftX + lean + w * (n - COPIES / 2), bottom - h * 0.5f, w * 0.5f, h * 0.5f, c, FALSE);
		}
		clipOff();
	}

	/// a grid over a picture whose grass gives way to the wind; what stands in it does not move. (x, y) middle, half size
	void drawField( const Image *image, Real t, Bool won, Real x, Real y, Real halfW, Real halfH, Color c )
	{
		enum { COLS = 48, ROWS = 24 };
		static Coord2D s_points[(COLS + 1) * (ROWS + 1)];
		Coord2D *p = s_points;
		for (Int r = 0; r <= ROWS; ++r)
			for (Int n = 0; n <= COLS; ++n, ++p)
			{
				const Real u = (Real)n / COLS, v = (Real)r / ROWS;
				const Real grass = won ? smooth(part(v, 0.715f, 0.86f)) : smooth(part(v, 0.66f, 0.90f)) * max(1.0f - smooth(part(u, 0.36f, 0.46f)), smooth(part(u, 0.72f, 0.82f)) * smooth(part(v, 0.84f, 0.94f)));
				// gusts run over the field, each at its own pace
				const Real gust = 0.35f + 0.65f * powf(0.5f + 0.5f * sinf(u * 5.5f - t * 1.15f + v * 2.0f), 2.0f);
				const Real lean = grass * gust * (0.0032f + 0.0030f * sinf(u * 19.0f - t * 3.0f + v * 7.0f) + 0.0013f * sinf(u * 47.0f - t * 5.2f));
				p->x = x + (u * 2.0f - 1.0f + lean * 2.0f) * halfW;
				p->y = y + (v * 2.0f - 1.0f + lean * 0.7f) * halfH;
			}
		TheDisplay->drawImageMesh(image, COLS, ROWS, s_points, c);
	}

	/// a flame of sixteen steps, one goes over into the next. (x, y): its middle, half: half of its height
	/// haze: far away, only the red of it comes through; the full colours turn green in blue air
	void drawFire( Real t, Real x, Real y, Real half, Real strength, Bool haze = FALSE )
	{
		const Real v = t * 13.0f, over = v - floorf(v);
		for (Int i = 0; i < 2; ++i)
		{
			AsciiString name;
			name.format("UA_FFire_%02d", ((Int)floorf(v) + i) & 15);
			put(picture(name.str()), x, y, half * 0.86f, half, light(255, haze ? 132 : 255, haze ? 60 : 255, min(1.0f, strength * (i ? over : 1.0f - over))), TRUE);
		}
	}

	/// The pair of aircraft after a victory. They fly a real path in metres (tools/front/art/path.py holds the same numbers): small
	/// out of the haze behind the smoke, in a turn over the front and away. Every step of it is a picture of the real model
	struct FlightPoint { Coord3D at, ahead, right; Real turn; };
	enum { FLIGHT_STEPS = 330 };
	const Real FLIGHT_STEP = 1.0f / 30.0f, FLIGHT_FOCAL = 35.0f / 36.0f, FLIGHT_PX = 2560.0f;

	const FlightPoint *flight( Int second )
	{
		static FlightPoint s_path[2][FLIGHT_STEPS];
		static Bool s_done = FALSE;
		if (!s_done)
		{
			s_done = TRUE;
			const Real SPEED = 185.0f, RAD = PI / 180.0f;
			Real x = -850.0f, y = 1760.0f, z = 178.0f, head = 152.0f * RAD;
			for (Int i = 0; i < FLIGHT_STEPS; ++i)
			{
				const Real t = i * FLIGHT_STEP, turn = -23.0f * RAD * (smooth(part(t, 5.0f, 7.0f)) - smooth(part(t, 9.4f, 11.6f))), climb = mix(-0.012f, 0.145f, smooth(part(t, 5.6f, 9.6f)));
				const Coord3D d = { sinf(head) * cosf(climb), cosf(head) * cosf(climb), sinf(climb) };
				// it leans so far that the turn presses the pilot into the seat
				const Real pull = turn * SPEED / 9.81f, flat = sqrtf(d.x * d.x + d.y * d.y);
				Coord3D up = { d.y / flat * pull, -d.x / flat * pull, 1.0f };
				const Real along = up.x * d.x + up.y * d.y + up.z * d.z;
				up.x -= d.x * along; up.y -= d.y * along; up.z -= d.z * along;
				up.normalize();
				const Coord3D right = { d.y * up.z - d.z * up.y, d.z * up.x - d.x * up.z, d.x * up.y - d.y * up.x };
				FlightPoint& a = s_path[0][i], &b = s_path[1][i];
				a.at.x = x; a.at.y = y; a.at.z = z;
				a.ahead = d; a.right = right; a.turn = fabsf(turn) / (23.0f * RAD);
				b = a;
				b.at.x += -26.0f * d.x - 18.0f * right.x - 5.0f * up.x;
				b.at.y += -26.0f * d.y - 18.0f * right.y - 5.0f * up.y;
				b.at.z += -26.0f * d.z - 18.0f * right.z - 5.0f * up.z;
				x += d.x * SPEED * FLIGHT_STEP; y += d.y * SPEED * FLIGHT_STEP; z += d.z * SPEED * FLIGHT_STEP;
				head += turn * FLIGHT_STEP;
			}
		}
		return s_path[second];
	}

	/// a place of the air on the screen: x, y, and in z how large a metre is there
	Coord3D flightOnScreen( const FlightPoint *path, Real step, Real ahead, Real right, Real cx, Real cy, Real width )
	{
		step = max(0.0f, min((Real)FLIGHT_STEPS - 1.001f, step));
		const Int n = (Int)step;
		const Real v = step - n, LEAN = 10.45f * PI / 180.0f;
		const FlightPoint& a = path[n], &b = path[n + 1];
		const Real x = mix(a.at.x, b.at.x, v) + a.ahead.x * ahead + a.right.x * right, y = mix(a.at.y, b.at.y, v) + a.ahead.y * ahead + a.right.y * right, z = mix(a.at.z, b.at.z, v) + a.ahead.z * ahead + a.right.z * right;
		const Real depth = max(20.0f, y * cosf(LEAN) + z * sinf(LEAN)), high = z * cosf(LEAN) - y * sinf(LEAN), metre = FLIGHT_FOCAL / depth * width;
		return { cx + x * metre, cy - high * metre, metre };
	}

	/// a thin white line in the air behind a wing or an engine, wider and weaker with its age
	void drawTrail( const FlightPoint *path, Real step, Real ahead, Real right, Real seconds, Real wide, Color c, Real cx, Real cy, Real width )
	{
		enum { PIECES = 28 };
		Coord2D points[(PIECES + 1) * 2];
		const Real length = min(seconds / FLIGHT_STEP, step);
		if (length < 2.0f)
			return;
		Coord3D before = flightOnScreen(path, step + 1.0f, ahead, right, cx, cy, width);
		for (Int i = 0; i <= PIECES; ++i)
		{
			const Real age = (Real)i / PIECES;
			const Coord3D p = flightOnScreen(path, step - length * age, ahead, right, cx, cy, width);
			Real dx = p.x - before.x, dy = p.y - before.y;
			const Real long_ = max(0.01f, sqrtf(dx * dx + dy * dy)), half = max(1.1f * width / 1920.0f, wide * (0.5f + 1.6f * age) * p.z);
			points[i].x = p.x - dy / long_ * half; points[i].y = p.y + dx / long_ * half;
			points[PIECES + 1 + i].x = p.x + dy / long_ * half; points[PIECES + 1 + i].y = p.y - dx / long_ * half;
			before = p;
		}
		TheDisplay->drawImageMesh(picture("UA_EndDust"), PIECES, 1, points, c);
	}

	/// (cx, cy): middle of the picture, width: the picture is so wide
	void drawFlight( Real seconds, Bool east, Real cx, Real cy, Real width )
	{
		const Real step = seconds / FLIGHT_STEP;
		if (step < 0.0f || step >= FLIGHT_STEPS - 1)
			return;
		const Image *halo = picture("UA_AnnE12");
		const Real seen = part(seconds, 2.1f, 4.2f);
		for (Int second = 1; second >= 0; --second)
		{
			const FlightPoint *path = flight(second);
			const FlightPoint& at = path[(Int)step];
			const Coord3D p = flightOnScreen(path, step, 0.0f, 0.0f, cx, cy, width);
			// the wings tear white lines out of the wet air as long as the turn is hard; behind the engines hangs a little smoke
			const Real tip = east ? 6.6f : 5.3f, engine = east ? -8.3f : -7.45f;
			if (at.turn > 0.05f)
				for (Int side = -1; side <= 1; side += 2)
					drawTrail(path, step, east ? -3.0f : -2.2f, tip * side, 0.42f, 0.22f, white(0.34f * at.turn * seen), cx, cy, width);
			drawTrail(path, step, engine, 0.0f, 1.1f, 0.62f, east ? GameMakeColor(60, 48, 50, (Int)(80 * seen)) : GameMakeColor(120, 98, 84, (Int)(64 * seen)), cx, cy, width);

			AsciiString name;
			name.format("UA_FJet%s%d_%03d", east ? "E" : "W", second, (Int)step);
			if (const Image *image = picture(name.str()))
			{
				// between the points of the screen too: far away it moves less than one in a picture
				const Real w = image->getImageWidth() * 0.5f / FLIGHT_PX * width, h = image->getImageHeight() * 0.5f / FLIGHT_PX * width;
				const Coord2D corners[4] = { { p.x - w, p.y - h }, { p.x + w, p.y - h }, { p.x - w, p.y + h }, { p.x + w, p.y + h } };
				TheDisplay->drawImageMesh(image, 1, 1, corners, white(seen));
			}

			// the fire in the engines, for who looks into them
			const Real far_ = sqrtf(at.at.x * at.at.x + at.at.y * at.at.y + at.at.z * at.at.z), into = (at.ahead.x * at.at.x + at.ahead.y * at.at.y + at.ahead.z * at.at.z) / far_, heat = smooth(part(into, 0.02f, 0.55f)) * seen;
			if (heat > 0.01f)
				for (Int n = 0; n < (east ? 2 : 1); ++n)
				{
					const Coord3D e = flightOnScreen(path, step, engine, east ? n * 2.0f - 1.0f : 0.0f, cx, cy, width);
					const Real size = max(5.0f * width / 1920.0f, 3.4f * e.z), flicker = 0.92f + 0.08f * sinf(seconds * 61.0f + second * 2.0f + n);
					put(halo, e.x, e.y, size, size, light(255, 138, 58, 0.85f * heat * flicker), TRUE);
					put(halo, e.x, e.y, size * 0.34f, size * 0.34f, light(255, 226, 184, 0.9f * heat * flicker), TRUE);
				}
		}
	}

	/// one pass a minute: rare enough to look up. The first comes soon after the screen has opened
	const Real FLIGHT_EVERY = 58.0f;
	Real flightSecond( Real t ) { const Real v = (t + 0.5f) / FLIGHT_EVERY; return (v - floorf(v)) * FLIGHT_EVERY; }

	/// where a drone is: it comes, stands in the air and looks round, goes on. Parts of the picture
	Coord2D dronePlace( Real age, Int turn, Bool right )
	{
		const Real stop = 0.30f + 0.34f * dice(turn, 5), came = 1.0f - powf(1.0f - part(age, 0.0f, 4.2f), 2.2f), gone = powf(part(age, 9.4f, 14.0f), 2.0f), x = mix(mix(-0.07f, stop, came), 1.09f, gone);
		// gusts push it and it comes back
		return { (right ? x : 1.0f - x) + 0.0030f * sinf(age * 1.7f + turn) + 0.0012f * sinf(age * 4.3f + turn * 2.0f), 0.19f + 0.16f * dice(turn, 2) + 0.05f * (1.0f - came) - 0.07f * gone + 0.0050f * sinf(age * 1.3f + turn * 3.0f) + 0.0016f * sinf(age * 5.1f) };
	}

	void drawDrone( Real age, Int turn, Bool right, Real cx, Real cy, Real width )
	{
		const Real D = 0.12f, height = width * 9.0f / 16.0f;
		const Coord2D a = dronePlace(age - D, turn, right), p = dronePlace(age, turn, right), b = dronePlace(age + D, turn, right);
		const Real speed = (b.x - a.x) / (2.0f * D), push = (b.x - 2.0f * p.x + a.x) / (D * D);
		// it leans to where it wants to go: into the way against the air, back to brake
		const Real lean = max(-0.42f, min(0.42f, speed * 1.1f + push * 1.3f));
		const Real toWay = 1.0f - smooth(part(age, 3.2f, 4.8f)) + smooth(part(age, 8.4f, 9.8f));
		const Real look = (right ? 0.0f : PI) + (1.0f - toWay) * (0.9f * sinf((age - 4.0f) * 0.75f) + 0.5f * sinf((age - 4.0f) * 0.31f + turn));
		const Int way = ((Int)floorf(look / (2.0f * PI) * 64.0f + 0.5f) % 64 + 64) % 64;
		AsciiString name;
		name.format("UA_FDrone_%02d%d", way, (Int)(dice((Int)(age * 60.0f), turn) * 3.0f) % 3);
		const Image *image = picture(name.str());
		if (!image)
			return;
		const Real size = (13.0f + 10.0f * dice(turn, 1)) * (1.0f + 0.10f * sinf(age * 0.5f)) * width / 1920.0f, x = cx + (p.x - 0.5f) * width, y = cy + (p.y - 0.5f) * height, co = cosf(lean), si = sinf(lean);
		Coord2D corners[4];
		for (Int n = 0; n < 4; ++n)
		{
			const Real px = n & 1 ? size : -size, py = (n & 2 ? size : -size) * 0.5f;
			corners[n].x = x + px * co - py * si;
			corners[n].y = y + px * si + py * co;
		}
		TheDisplay->drawImageMesh(image, 1, 1, corners, white(0.95f));
		const Real blink = expf(-(age * 0.8f - floorf(age * 0.8f)) * 7.0f);
		put(picture("UA_AnnE12"), x, y, size * 0.42f, size * 0.42f, light(255, 52, 34, 0.75f * blink), TRUE);
	}

	/// The picture of the end, without words. It has no end: every layer goes round in a time of its own, so it never looks the same.
	/// menu: as the ground of the main screen, with its own pictures (tools/front) in which the soldiers are not part of the picture: UAMen draws them
	void drawPicture( Real t, Bool won, Int side, const Stage& at, Bool menu = FALSE )
	{
		const Bool east = side == 2;
		const Image *halo = picture("UA_AnnE12"), *spark = picture("UA_AnnE15"), *cloud = picture("UA_EndDust");
		AsciiString name;
		TheDisplay->drawFillRect(0, 0, (Int)at.w, (Int)at.h, GameMakeColor(0, 0, 0, 255));

		// a hand holds this camera; behind the menu it stands still
		const Real cover = max(at.w / 1920.0f, at.h / 1080.0f), hand = menu ? 0.0f : 1.0f, moveX = hand * (5.0f * sinf(t * 0.43f) + 3.0f * sinf(t * 0.71f + 1.0f)), moveY = hand * 3.0f * sinf(t * 0.37f + 2.0f);
		const Real breathe = hand * 0.006f * sinf(t * 0.29f);
		const Real farK = cover * (1.035f + breathe), nearK = cover * (1.050f + breathe * 2.0f);
		const Real farX = at.w * 0.5f + moveX * 0.5f * cover, farY = at.h * 0.5f + moveY * 0.5f * cover, nearX = at.w * 0.5f + moveX * 1.5f * cover, nearY = at.h * 0.5f + moveY * 1.5f * cover - 10.0f * cover;
		const Real horizon = won ? 0.70f : 0.555f;
		// clouds go over the sun: the light is never quite the same
		const Real sun = menu ? 0.5f + 0.34f * sinf(t * 0.23f) + 0.16f * sinf(t * 0.57f + 1.3f) : 1.0f, ground_ = menu ? mix(won ? 0.88f : 0.90f, 1.0f, sun) : 1.0f;
		const Int shade = (Int)(255.0f * ground_), sky = (Int)(255.0f * mix(0.94f, 1.0f, menu ? sun : 1.0f));

		name.format(menu ? "UA_F%s%sB" : "UA_%s%sB", won ? "Win" : "Lose", east ? "E" : "W");
		put(picture(name.str()), farX, farY, 960.0f * farK, 540.0f * farK, GameMakeColor(sky, sky, sky, 255), FALSE);
		#define FAR_X(v) (farX + ((v) - 0.5f) * 1920.0f * farK)
		#define FAR_Y(v) (farY + ((v) - 0.5f) * 1080.0f * farK)

		// far guns: a short light behind the horizon, sometimes two
		for (Int i = 0; i < 3; ++i)
		{
			const Real every = 5.3f + 2.9f * i, v = t / every + 0.31f * i, age = (v - floorf(v)) * every;
			const Int turn = i * 97 + (Int)floorf(v);
			const Real flash = expf(-age * 9.0f) + (dice(turn, 2) > 0.5f && age > 0.22f ? 0.7f * expf(-(age - 0.22f) * 8.0f) : 0.0f);
			if (flash > 0.02f)
				put(halo, FAR_X(0.06f + 0.88f * dice(turn, 1)), FAR_Y(horizon - 0.01f), 330.0f * farK, 130.0f * farK, light(255, 172, 104, flash * (won ? 0.34f : 0.5f)), TRUE);
		}
		// fires on the horizon
		for (Int f = 0; f < (won ? 2 : 4); ++f)
		{
			static const Real atWin[] = { 0.13f, 0.86f }, atLoss[] = { 0.12f, 0.30f, 0.60f, 0.86f };
			const Real flicker = 0.17f + 0.05f * sinf(t * 7.3f + f * 2.1f) + 0.04f * sinf(t * 13.1f + f);
			put(halo, FAR_X(won ? atWin[f] : atLoss[f]), FAR_Y(horizon), 150.0f * farK, 90.0f * farK, light(255, 110, 40, flicker), TRUE);
		}
		if (menu)
		{
			if (won)
				put(halo, FAR_X(east ? 0.70f : 0.44f), FAR_Y(east ? 0.60f : 0.47f), 620.0f * farK, 420.0f * farK, east ? light(255, 96, 48, 0.10f + 0.16f * sun) : light(255, 176, 92, 0.06f + 0.22f * sun), TRUE);
			// far aircraft fly behind the smoke. A pair passes once in a while, for the side that has won; between two passes a small drone may
			// come: the own ones follow the column, those of the enemy come after the men
			if (won)
				drawFlight(flightSecond(t), east, farX, farY, 1920.0f * farK);
			const Real every = won ? FLIGHT_EVERY : 71.0f, turn = floorf(t / every), age = t - turn * every - (won ? 26.0f : 11.0f) - 9.0f * dice((Int)turn, 11);
			if (age > 0.0f && age < 14.0f)
				drawDrone(age, 7 * (Int)turn + 1, won == east, farX, farY, 1920.0f * farK);
			// the smoke over the fires: foot, height, lean, colour of the hour
			struct Column { Real u, height, lean, phase; };
			static const Column WIN[] = { { 0.13f, 0.56f, -0.30f, 0.0f }, { 0.86f, 0.62f, 0.26f, 0.43f } },
				LOSS[] = { { 0.30f, 0.27f, 0.36f, 0.61f }, { 0.86f, 0.36f, 0.34f, 0.83f }, { 0.12f, 0.64f, 0.40f, 0.0f }, { 0.60f, 0.40f, 0.38f, 0.29f } };
			for (Int f = 0; f < (won ? 2 : 4); ++f)
			{
				const Column& c = (won ? WIN : LOSS)[f];
				UAScene_smoke(FAR_X(c.u), FAR_Y(horizon + (won ? 0.012f : -0.028f)), c.height * 1080.0f * farK, c.lean, c.phase, t,
					!won ? (east ? GameMakeColor(132, 112, 102, 236) : GameMakeColor(132, 116, 114, 236)) : east ? GameMakeColor(146, 100, 96, 232) : GameMakeColor(196, 162, 136, 224));
			}
		}
		else if (won)
			drawFlight(flightSecond(t), east, farX, farY, 1920.0f * farK);
		// smoke that rolls over the field behind the people
		for (Int i = 0; i < 12; ++i)
		{
			const Real life = 8.0f + 4.5f * dice(i, 1), v = t / life + dice(i, 2), age = v - floorf(v);
			const Int turn = i + 61 * (Int)floorf(v);
			const Real x = dice(turn, 3) * 1.2f - 0.25f + 0.22f * age, y = horizon + 0.015f - 0.05f * age - 0.02f * dice(turn, 4), size = (90.0f + 90.0f * dice(turn, 5)) * (0.8f + 0.7f * age);
			// each cloud rolls over as it goes
			const Real roll = (dice(turn, 6) - 0.2f) * 2.6f * age + dice(turn, 7) * 6.28f, w = size * 1.5f * farK, cx = FAR_X(x), cy = FAR_Y(y), co = cosf(roll), si = sinf(roll);
			Coord2D p[4];
			for (Int n = 0; n < 4; ++n)
			{
				const Real px = n & 1 ? w : -w, py = n & 2 ? w : -w;
				p[n].x = cx + (px * co - py * si) * 1.4f;
				p[n].y = cy + (px * si + py * co) * 0.62f;
			}
			TheDisplay->drawImageMesh(cloud, 1, 1, p, !won ? GameMakeColor(80, 74, 72, (Int)(120 * sinf(age * PI))) : east ? GameMakeColor(86, 74, 78, (Int)(105 * sinf(age * PI)))
				: GameMakeColor(214, 168, 118, (Int)(84 * sinf(age * PI))));
		}

		// the flames of the far wrecks stand before their smoke: smoke over yellow light looks green
		for (Int f = 0; menu && !won && f < 4; ++f)
		{
			static const Real at[] = { 0.12f, 0.30f, 0.60f, 0.86f };
			drawFire(t * (0.8f + 0.06f * f) + 1.7f * f, FAR_X(at[f] + 0.004f), FAR_Y(horizon - 0.030f), (36.0f + 8.0f * (f & 1)) * farK, 0.62f, TRUE);
		}

		name.format(menu ? "UA_F%s%sF" : "UA_%s%sF", won ? "Win" : "Lose", east ? "E" : "W");
		if (menu)
		{
			drawField(picture(name.str()), t, won, nearX, nearY, 960.0f * nearK, 540.0f * nearK, GameMakeColor(shade, shade, shade, 255));
			UAMen_draw(won ? (east ? UAMEN_VICTORY_EAST : UAMEN_VICTORY_WEST) : (east ? UAMEN_DEFEAT_EAST : UAMEN_DEFEAT_WEST), t, won ? flightSecond(t) : -1.0f, FLIGHT_EVERY,
				nearX - 960.0f * nearK, nearY - 540.0f * nearK, 1920.0f * nearK, 1080.0f * nearK, GameMakeColor(shade, shade, shade, 255));
			name.format("UA_F%s%sG", won ? "Win" : "Lose", east ? "E" : "W");
			drawField(picture(name.str()), t, won, nearX, nearY, 960.0f * nearK, 540.0f * nearK, GameMakeColor(shade, shade, shade, 255));
		}
		else
			put(picture(name.str()), nearX, nearY, 960.0f * nearK, 540.0f * nearK, white(1.0f), FALSE);

		if (won)
			for (Int i = 0; i < 70; ++i)	// embers in the wind
			{
				const Real life = 5.0f + 6.0f * dice(i, 1), v = t / life + dice(i, 2), age = v - floorf(v);
				const Real x = (dice(i + (Int)floorf(v) * 71, 3) * 1.2f - 0.2f + 0.18f * age + 0.02f * sinf(t * 1.1f + i)) * at.w, y = at.h * (1.02f - 0.80f * age), size = (1.6f + 2.6f * dice(i, 4)) * at.k;
				put(spark, x, y, size * 1.4f, size, light(255, east ? 140 : 180, east ? 70 : 96, (0.55f + 0.35f * sinf(t * 5.0f + i * 1.7f)) * sinf(age * PI)), TRUE);
			}
		else
		{
			// the wreck burns
			const Real fx = nearX + (0.878f - 0.5f) * 1920.0f * nearK, fy = nearY + (0.54f - 0.5f) * 1080.0f * nearK;
			const Real flicker = (menu ? 0.10f : 0.30f) + 0.09f * sinf(t * 9.1f) + 0.07f * sinf(t * 17.3f) + 0.04f * sinf(t * 31.0f);
			put(halo, fx, fy, 420.0f * nearK, 260.0f * nearK, light(255, menu ? 84 : 112, menu ? 24 : 36, flicker), TRUE);
			put(halo, fx - 260.0f * nearK, fy + 330.0f * nearK, 620.0f * nearK, 120.0f * nearK, light(255, 112, 36, flicker * 0.35f), TRUE);
			if (menu)
			{
				UAScene_smoke(fx - 14.0f * nearK, fy - 60.0f * nearK, 960.0f * nearK, 0.16f, 0.17f, t, east ? GameMakeColor(128, 108, 98, 252) : GameMakeColor(116, 110, 112, 252));
				drawFire(t, fx + 34.0f * nearK, fy - 66.0f * nearK, 122.0f * nearK, 0.62f + flicker * 0.5f);
			}
			else for (Int i = 0; i < 9; ++i)		// its smoke, from the tips of the flames up
			{
				const Real life = 6.5f, v = t / life + i / 9.0f, age = v - floorf(v), size = (64.0f + 190.0f * age) * nearK, cool = part(age, 0.05f, 0.40f);
				put(cloud, fx + (72.0f + 230.0f * age + 40.0f * (dice(i, 1) - 0.5f)) * nearK, fy - (215.0f + 430.0f * age) * nearK, size * 1.15f, size, GameMakeColor((Int)mix(104.0f, 38.0f, cool), (Int)mix(42.0f, 36.0f, cool), (Int)mix(24.0f, 37.0f, cool), (Int)(150 * part(age, 0.0f, 0.14f) * sinf(min(1.0f, age * 1.15f) * PI))), FALSE);
			}
			for (Int i = 0; i < 56; ++i)
			{
				const Real life = 1.8f + 2.0f * dice(i, 1), v = t / life + dice(i, 2), age = v - floorf(v);
				const Int turn = i + (Int)floorf(v) * 57;
				const Real x = fx + ((dice(turn, 3) - 0.5f) * 130.0f + (60.0f + 170.0f * dice(turn, 5)) * age) * nearK, y = fy - (40.0f + 430.0f * dice(turn, 4)) * age * nearK, size = (2.0f + 3.0f * dice(i, 6)) * at.k;
				put(spark, x, y, size * 1.5f, size, light(255, 150, 60, 1.0f - age), TRUE);
			}
			for (Int i = 0; i < 60; ++i)	// ash comes down
			{
				const Real life = 8.0f + 6.0f * dice(i, 1), v = t / life + dice(i, 2), age = v - floorf(v), size = (1.6f + 2.6f * dice(i, 4)) * at.k;
				const Real x = (dice(i + (Int)floorf(v) * 61, 3) * 1.25f - 0.15f - 0.10f * age + 0.012f * sinf(t * 1.6f + i)) * at.w;
				put(cloud, x, at.h * (1.1f * age - 0.05f), size * 2.0f, size * 1.4f, GameMakeColor(150, 146, 142, 150), FALSE);
			}
			for (Int i = 0; i < 170; ++i)	// rain
			{
				const Real depth = 0.45f + 0.55f * dice(i, 1), v = t * (1.5f + 1.1f * depth) + dice(i, 2), age = v - floorf(v);
				const Real x = (dice(i + (Int)floorf(v) * 171, 3) * 1.15f - 0.02f) * at.w - age * at.h * 0.14f, y = age * at.h * 1.1f - at.h * 0.06f, length_ = 62.0f * depth * at.k;
				TheDisplay->drawLine((Int)x, (Int)y, (Int)(x - length_ * 0.14f), (Int)(y + length_), max(1.0f, 1.3f * at.k * depth), GameMakeColor(176, 194, 214, (Int)(80 * depth)));
			}
		}
		// a ground for the words
		const Int steps = 72, top = (Int)(at.h * 0.58f);
		for (Int i = 0; i < steps; ++i)
		{
			const Int y0 = top + (Int)((at.h - top) * i / steps), y1 = top + (Int)((at.h - top) * (i + 1) / steps);
			TheDisplay->drawFillRect(0, y0, (Int)at.w, y1 - y0, GameMakeColor(4, 5, 6, (Int)((menu ? 205 : 178) * (Real)(i + 1) / steps)));
		}
		drawGrass(t, moveX * 4.0f * cover, !won ? GameMakeColor(74, 82, 92, 255) : east ? GameMakeColor(112, 84, 84, 255) : GameMakeColor(190, 152, 104, 255), at);
		#undef FAR_X
		#undef FAR_Y
	}

	/// t: seconds since the headquarters was lost; went: when the player went on
	void drawFinale( Real t, Real went, Bool won, Int side, const Stage& at )
	{
		const Real go = smooth(part(t, went, went + GO));
		if (t < CLOSED)
		{
			// the camera of a film: the bars of the interface are behind these when they go
			const Int bar = (Int)(at.h * 0.128f * easeOut(part(t, 0.0f, 0.45f)));
			TheDisplay->drawFillRect(0, 0, (Int)at.w, bar, GameMakeColor(0, 0, 0, 255));
			TheDisplay->drawFillRect(0, (Int)at.h - bar, (Int)at.w, bar + 1, GameMakeColor(0, 0, 0, 255));
			drawDust(t, won, at);
			return;
		}
		drawPicture(t, won, side, at);
		drawDust(t, won, at);

		// the word comes down heavily, once; then only light breathes in the metal
		const Image *halo = picture("UA_AnnE12"), *word = picture(won ? "UA_Victory" : "UA_Defeat");
		const Real after = t - WORD, fall = part(t, WORD - 0.16f, WORD), shake = after > 0.0f && after < 0.4f ? (won ? 6.0f : 10.0f) * (1.0f - after / 0.4f) * sinf(after * 70.0f) : 0.0f;
		const Real burst = after > 0.0f ? expf(-after * (won ? 3.6f : 6.0f)) : 0.0f, stay = 1.0f - go;
		const Real halfW = (won ? 455.0f : 400.0f) * (1.0f + 1.0f * (1.0f - fall * fall)), halfH = halfW * 0.25f, y = (won ? 826.0f : 842.0f) + shake;
		put(halo, at.x(960.0f), at.y(y), 760.0f * at.k, 230.0f * at.k, won ? light(255, 178, 80, 0.45f * burst * stay) : light(200, 62, 30, 0.45f * burst * stay), TRUE);
		put(word, at.x(960.0f), at.y(y), halfW * at.k, halfH * at.k, white(fall * stay), FALSE);
		if (after > 0.0f)
		{
			const Real breath = won ? 0.07f + 0.07f * sinf(t * 1.05f) : 0.05f + 0.035f * sinf(t * 7.9f) + 0.03f * sinf(t * 12.7f);
			put(word, at.x(960.0f), at.y(y), halfW * at.k, halfH * at.k, won ? light(255, 224, 164, max(burst, breath) * stay) : light(255, 120, 70, max(burst * 0.8f, breath) * stay), TRUE);
			const Real EVERY = 11.0f, v = (after - 1.2f) / EVERY;
			if (v >= 0.0f && go <= 0.0f)
				gleam(word, at.x(960.0f), at.y(y), halfW * at.k, halfH * at.k, (v - floorf(v)) * EVERY / 2.2f, 70.0f * at.k, won ? 0.55f : 0.22f);
		}
		sparks(won ? 5 : 7, won ? 40 : 26, at.x(960.0f), at.y(y), after, won ? 700.0f : 480.0f, at.k);

		// what happened
		write(0, won ? UA_T(L"\u0420\u0443\u0431\u0456\u0436 \u043f\u0440\u043e\u0440\u0432\u0430\u043d\u043e. \u0428\u0442\u0430\u0431 \u0432\u043e\u0440\u043e\u0433\u0430 \u0432\u043f\u0430\u0432.", L"The line is broken. The enemy headquarters has fallen.")
			: UA_T(L"\u0420\u0443\u0431\u0456\u0436 \u043d\u0435 \u0432\u0442\u0440\u0438\u043c\u0430\u043b\u0438. \u0428\u0442\u0430\u0431 \u0443\u0442\u0440\u0430\u0447\u0435\u043d\u043e.", L"The line did not hold. The headquarters is lost."),
			"UAOswald", 38.0f, 960.0f, (won ? 826.0f : 842.0f) + 0.25f * (won ? 455.0f : 400.0f) + 20.0f, GameMakeColor(244, 238, 222, (Int)(255 * part(t, WORD + 0.5f, WORD + 0.9f) * stay)), at);
		write(1, UA_T(L"\u041a\u043b\u0456\u043a \u0430\u0431\u043e \u0431\u0443\u0434\u044c-\u044f\u043a\u0430 \u043a\u043b\u0430\u0432\u0456\u0448\u0430: \u043f\u0456\u0434\u0441\u0443\u043c\u043a\u0438 \u0431\u043e\u044e", L"Click or press any key: the results"), "UAInter", 24.0f, 960.0f, 1046.0f,
			GameMakeColor(214, 210, 196, (Int)((170 + 40 * sinf(t * 2.0f)) * part(t, MAY_GO, MAY_GO + 0.6f) * stay)), at);
		if (go > 0.0f)
			TheDisplay->drawFillRect(0, 0, (Int)at.w, (Int)at.h, GameMakeColor(8, 10, 7, (Int)(150 * go)));
	}

	/// milliseconds. A self-test on a slow machine may take the frames of the match for it, to see every part of the finale
	UnsignedInt uaClock()
	{
		static const Bool s_byFrames = UASelfTest_on() && getenv("UA_SELFTEST_STEADY") != nullptr;
		return s_byFrames && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() ? TheGameLogic->getFrame() * 1000 / LOGICFRAMES_PER_SECOND : timeGetTime();
	}

	Real seconds() { return (Real)(uaClock() - s_begin) / 1000.0f; }

	void begin( Kind kind )
	{
		s_kind = kind;
		s_begin = uaClock();
		s_first = kind == INTRO;
	}

	/// silent while the sounds have no such event
	UnsignedInt sound( const char *name )
	{
		AudioEventRTS event{AsciiString(name)};
		return TheAudio && TheAudio->findAudioEventInfo(event.getEventName()) ? TheAudio->addAudioEvent(&event) : 0;
	}

	/// the pictures of the end are read from the disk while the dust hides the screen, one in every picture
	void warm( Int n )
	{
		static const char *const NAMES[] = { "UA_EndDust", "UA_AnnE12", "UA_AnnE15", "UA_EndGrass", "UA_FJet", "UA_B", "UA_F", "UA_Word" };
		if (n >= (Int)ARRAY_SIZE(NAMES))
			return;
		AsciiString name(NAMES[n]);
		if (n == 4)
			name = s_side == 2 ? "UA_FJetE0_200" : "UA_FJetW0_200";
		else if (n == 5 || n == 6)
			name.format("UA_%s%s%s", s_won ? "Win" : "Lose", s_side == 2 ? "E" : "W", n == 6 ? "F" : "B");
		else if (n == 7)
			name = s_won ? "UA_Victory" : "UA_Defeat";
		put(picture(name.str()), 1.0f, 1.0f, 1.0f, 1.0f, GameMakeColor(255, 255, 255, 1), FALSE);
	}
	Int s_warmed = 0;

	void battleSounds( Real volume )
	{
		static Real s_volume = 1.0f;
		if (TheAudio && fabsf(volume - s_volume) > 0.02f)
		{
			s_volume = volume;
			TheAudio->setVolume(volume, AudioAffect_Sound3D);
		}
	}
	void battleSoundsBack() { battleSounds(1.0f); }

	/// The player goes on: out of the match and to the table
	void leaveMatch()
	{
		s_left = TRUE;
		// friends in a network match may still look at their picture; for them it is as if this player had left by the menu
		if (TheNetwork)
			TheMessageStream->appendMessage(GameMessage::MSG_SELF_DESTRUCT)->appendBooleanArgument(TRUE);
		TheGameLogic->exitGame();
	}
}

Bool UAMoment_hasIntro()
{
	return picture("UA_Name") != nullptr;
}

void UAMoment_startIntro()
{
	begin(INTRO);
}

Bool UAMoment_introRuns()
{
	return s_kind == INTRO && (s_first || seconds() < INTRO_END);
}

Bool UAMoment_alone()
{
	return s_kind == INTRO || (s_kind == FINALE && seconds() > CLOSED + 0.1f);
}

Bool UAMoment_wantsMouse() { return s_kind == FINALE; }

void UAMoment_introOver()
{
	if (s_kind != INTRO)
		return;
	s_film.close();
	begin(WAITS);
}

void UAMoment_fall( Int loser )
{
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (s_kind == FINALE || !me || me->isPlayerObserver() || !TheScriptEngine || !picture("UA_EndDust") || !picture("UA_WinWB") || !picture("UA_Victory"))
		return;
	const Int side = UAHud_side(me);
	if (side != 1 && side != 2)
		return;
	s_won = side != loser;
	s_side = side;
	s_leaveAt = -1.0f;
	s_left = FALSE;
	s_result = TRUE;
	s_warmed = 0;
	begin(FINALE);
	if (UASelfTest_on())
		fprintf(stderr, "[SELFTEST] MOMENT frame %u the headquarters of side %d falls, won %d\n", TheGameLogic->getFrame(), loser, (int)s_won);
}

Bool UAMoment_falls( Real *second, Int *loser )
{
	if (s_kind != FINALE || seconds() > CLOSED + 0.1f)
		return FALSE;
	*second = seconds();
	*loser = s_won ? 3 - s_side : s_side;
	return TRUE;
}

Bool UAMoment_end()
{
	return s_kind == FINALE;
}

Bool UAMoment_holds()
{
	return s_kind == FINALE && !s_left;
}

void UAMoment_over()
{
	if (s_kind == FINALE)
		s_kind = NOTHING;
	battleSoundsBack();
}

void UAMoment_newMatch()
{
	UAMoment_over();
	s_result = FALSE;
}

Int UAMoment_result() { return !s_result ? 0 : s_won ? 1 : -1; }

Bool UAMoment_backdrop()
{
	if (!s_result || !TheDisplay)
		return FALSE;
	const Stage at;
	drawPicture(seconds(), s_won, s_side, at);
	TheDisplay->drawFillRect(0, 0, (Int)at.w, (Int)at.h, GameMakeColor(8, 10, 7, 150));
	return TRUE;
}

Bool UAMoment_menuHas( Bool won, Int side )
{
	AsciiString name;
	name.format("UA_F%s%sF", won ? "Win" : "Lose", side == 2 ? "E" : "W");
	return picture(name.str()) && picture("UA_EndDust") && picture("UA_EndGrass");
}

void UAMoment_menu( Bool won, Int side, Bool calm )
{
	// the clock of the scene begins with the screen, 4 s before a pass, so that he does not wait a minute for the first one
	static UnsignedInt s_from = 0, s_last = 0;
	const UnsignedInt now = timeGetTime();
	if (s_last == 0 || now - s_last > 20000)
		s_from = now - (UnsignedInt)((FLIGHT_EVERY - 4.5f) * 1000.0f);
	s_last = now;
	drawPicture(calm ? 14.0f : ((now - s_from) & 0xffffff) / 1000.0f, won, side, Stage(), TRUE);
}

static AsciiString s_photoPath;
static VideoBuffer *s_photo = nullptr;

void UAMoment_photoOver()
{
	delete s_photo;
	s_photo = nullptr;
	s_photoPath.clear();
}

Bool UAMoment_photo( const char *path, Int x0, Int y0, Int x1, Int y1 )
{
	if (s_photoPath.compare(path) != 0)
	{
		UAMoment_photoOver();
		s_photoPath = path;
		std::vector<UnsignedByte> data;
		if (FILE *file = fopen(path, "rb"))
		{
			UnsignedByte part_[16384];
			for (size_t n; (n = fread(part_, 1, sizeof(part_), file)) > 0 && data.size() < 4u << 20; )
				data.insert(data.end(), part_, part_ + n);
			fclose(file);
		}
		Int w = 0, h = 0, parts = 0;
		stbi_uc *rgb = data.empty() ? nullptr : stbi_load_from_memory(data.data(), (Int)data.size(), &w, &h, &parts, 3);
		UAPhotoLight light;
		for (Int y = 0; rgb && y < h; y += 9)
			for (Int x = 0; x < w; x += 9)
				light.add(rgb[(y * w + x) * 3], rgb[(y * w + x) * 3 + 1], rgb[(y * w + x) * 3 + 2]);
		if (rgb && w <= 2048 && h <= 2048 && light.good())
		{
			s_photo = TheDisplay->createVideoBuffer();
			UnsignedByte *out = s_photo && s_photo->allocate(w, h) ? (UnsignedByte *)s_photo->lock() : nullptr;
			if (out)
			{
				toBuffer(rgb, w, h, out, s_photo);
				s_photo->unlock();
			}
			else
			{
				delete s_photo;
				s_photo = nullptr;
			}
		}
		stbi_image_free(rgb);
	}
	if (!s_photo)
		return FALSE;
	TheDisplay->drawVideoBuffer(s_photo, x0, y0, x1, y1);
	return TRUE;
}

void UAMoment_loading( Int percent )
{
	s_percent = percent;
}

Bool UAMoment_covers()
{
	return s_kind == INTRO || s_kind == WAITS;
}

Bool UAMoment_press()
{
	if (s_kind == INTRO)
	{
		// at once to the name, not to a black screen
		if (seconds() < INTRO_END)
			s_begin = uaClock() - (UnsignedInt)(INTRO_END * 1000.0f);
		if (s_sound != 0 && TheAudio)
			TheAudio->removeAudioEvent(s_sound);
		s_sound = 0;
		return TRUE;
	}
	if (s_kind == FINALE && s_leaveAt < 0.0f && seconds() > MAY_GO)		// a click of the battle does not take the picture away
		s_leaveAt = seconds();
	return s_kind == FINALE;
}

void UAMoment_draw( Bool loadScreen )
{
	if (!TheDisplay)
		return;
	if (s_testKind >= 0)
	{
		const Stage at;
		if (s_testKind == 0)
		{
			if (!s_film.isOpen())
				s_film.open(FILM);
			drawIntro(s_testSecond, at);
		}
		else
			drawFinale(s_testSecond, 1.0e6f, s_testKind < 3, s_testKind % 2 ? 1 : 2, at);
		return;
	}
	if (s_kind == NOTHING)
		return;
	const Stage at;
	switch (s_kind)
	{
		case INTRO:
			if (s_first)
			{
				put(picture("UA_Name"), 1.0f, 1.0f, 1.0f, 1.0f, GameMakeColor(255, 255, 255, 1), FALSE);
				s_short = !firstToday() || !s_film.open(FILM);
				s_first = FALSE;
				s_begin = timeGetTime() - (s_short ? (UnsignedInt)(NAME * 1000.0f) : 0);
				s_sound = sound(s_short ? "UA_MomentLogo" : "UA_MomentIntro");
			}
			drawIntro(seconds(), at);
			break;
		case WAITS:
			if (loadScreen)
			{
				drawName(100.0f, 1.0f, at);
				drawProgress(s_percent, 1.0f, at);
			}
			else
				begin(LEAVES);
			break;
		case LEAVES:
		{
			const Real alpha = 1.0f - smooth(part(seconds(), 0.05f, LEAVE));
			if (alpha <= 0.0f)
			{
				s_kind = NOTHING;
				break;
			}
			drawName(100.0f, alpha, at);
			drawProgress(s_percent < 0 ? -1 : 100, alpha, at);
			break;
		}
		case FINALE:
		{
			const Real t = seconds();
			const Bool inMatch = TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
			if (!inMatch && !s_left)
			{
				UAMoment_newMatch();		// the match ended in another way
				break;
			}
			if (t > 0.6f)
				warm(s_warmed++);
			battleSounds(t < CLOSED ? 1.0f - 0.55f * part(t, 0.0f, 1.0f) : 0.45f * (1.0f - part(t, CLOSED, CLOSED + 1.5f)));
			drawFinale(t, s_leaveAt < 0.0f ? 1.0e6f : s_leaveAt, s_won, s_side, at);
			if (s_leaveAt >= 0.0f && !s_left && t > s_leaveAt + GO)
				leaveMatch();
			break;
		}
		default:
			break;
	}
}

void UAMoment_test( Int kind, Real second )
{
	s_testKind = kind;
	s_testSecond = second;
}
