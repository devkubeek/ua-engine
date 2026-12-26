// UA build: living pictures behind the menus and the drawing kit of our screens, see UAScenes.h

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/OptionPreferences.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/Image.h"
#include "GameClient/Mouse.h"
#include "GameClient/UAMen.h"
#include "GameClient/UAScenes.h"
#include "GameClient/UAFront.h"

#include <map>
#include <string>

namespace
{
	enum Motion { STILL, GRASS, FIELD, MAN };

	struct Layer
	{
		const char *picture;
		Real depth;			///< 0 far away .. 1 right in front: how much it follows the camera
		Motion motion;
		Real x0, y0, x1, y1;	///< the part of the scene that the picture covers
	};

	const Layer DAWN[] = {
		{ "UA_S1Sky", 0.0f, STILL, 0.0f, 0.0f, 1.0f, 1.0f },
		{ "UA_S1Smoke", 0.08f, STILL, 0.0f, 0.0f, 1.0f, 1.0f },
		{ "UA_S1Far", 0.18f, STILL, 0.0f, 0.22f, 1.0f, 0.80f },
		{ "UA_S1Mid", 0.55f, FIELD, 0.0f, 0.38f, 1.0f, 0.95f },
		{ "UA_S1Hero", 0.80f, MAN, 0.53f, 0.42f, 0.67f, 0.92f },
		{ "UA_S1Near", 1.0f, GRASS, 0.0f, 0.60f, 1.0f, 1.0f },
		{ nullptr, 0.0f, STILL, 0.0f, 0.0f, 0.0f, 0.0f } };
	const Layer DAWN_GRASS = { "UA_S1Grass", 0.55f, FIELD, 0.0f, 0.38f, 1.0f, 0.95f };
	const Layer BUNKER[] = {
		{ "UA_S2Back", 0.6f, STILL, 0.0f, 0.0f, 1.0f, 1.0f },
		{ nullptr, 0.0f, STILL, 0.0f, 0.0f, 0.0f, 0.0f } };
	const Layer FRONT[] = {
		{ "UA_S3Back", 0.1f, STILL, 0.0f, 0.0f, 1.0f, 1.0f },
		{ "UA_S3Front", 1.0f, STILL, 0.0f, 0.38f, 1.0f, 1.0f },
		{ nullptr, 0.0f, STILL, 0.0f, 0.0f, 0.0f, 0.0f } };
	const Layer *const SCENES[UASCENE_COUNT] = { DAWN, BUNKER, FRONT };

	/// the pictures reach this much over the edge of the screen, room for the camera
	const Real OVERSCAN = 1.111f;

	Int s_calm = -1;

	Real seconds() { return (timeGetTime() & 0xffffff) / 1000.0f; }		// starts again after 4.6 hours

	Real noise( Int n )
	{
		UnsignedInt h = (UnsignedInt)n * 2654435761u;
		h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
		return (h & 0xffff) / 65535.0f;
	}

	Real ramp( Real from, Real to, Real v ) { v = clamp(0.0f, (v - from) / (to - from), 1.0f); return v * v * (3.0f - 2.0f * v); }

	/// how a point of a picture moves by itself, in parts of the picture
	void sway( Motion motion, Real u, Real v, Real t, Real &dx, Real &dy )
	{
		dx = dy = 0.0f;
		switch (motion)
		{
			case GRASS: case FIELD:
			{
				// gusts run over the field, each at its own pace
				const Real gust = 0.55f + 0.45f * sinf(u * 5.0f - t * 0.95f);
				const Real wave = sinf(u * 17.0f - t * 2.4f + v * 6.0f) + 0.45f * sinf(u * 41.0f - t * 4.3f + v * 15.0f);
				dx = gust * wave * (motion == GRASS ? 0.0030f * ramp(0.55f, 0.95f, v) : 0.0010f * ramp(0.62f, 0.78f, v));
				dy = -0.25f * fabsf(dx);
				break;
			}
			case MAN:
			{
				// breath lifts the chest, the weight goes from leg to leg; the feet stay
				const Real above = clamp(0.0f, (0.80f - v) / 0.36f, 1.0f);
				dx = above * (0.0016f * sinf(t * 0.42f) + 0.0005f * sinf(t * 1.1f));
				dy = -0.0011f * (0.5f + 0.5f * sinf(t * 1.55f)) * ramp(0.72f, 0.60f, v);
				break;
			}
			default:
				break;
		}
	}

	struct Plate
	{
		Real middleX, middleY, w, h;
		Real zoom;			///< 1: as it was painted
		void part( Real depth, Real &size ) const
		{
			const Real k = 0.35f + 0.65f * depth;
			size = OVERSCAN * (1.0f + (zoom - 1.0f) * k);
		}
		void at( Real depth, Real u, Real v, Real &x, Real &y ) const
		{
			Real size;
			part(depth, size);
			x = middleX + (u - 0.5f) * size * w;
			y = middleY + (v - 0.5f) * size * h;
		}
	};

	void layer( const Image *image, const Plate &plate, const Layer &what, Real t, Color color )
	{
		enum { COLS = 40, ROWS = 24 };
		static Coord2D s_points[(COLS + 1) * (ROWS + 1)];
		const Int cols = what.motion == STILL ? 1 : COLS, rows = what.motion == STILL ? 1 : ROWS;
		Coord2D *p = s_points;
		for (Int r = 0; r <= rows; ++r)
			for (Int c = 0; c <= cols; ++c, ++p)
			{
				const Real u = what.x0 + (what.x1 - what.x0) * c / cols, v = what.y0 + (what.y1 - what.y0) * r / rows;
				Real dx, dy;
				sway(what.motion, u, v, t, dx, dy);
				plate.at(what.depth, u + dx, v + dy, p->x, p->y);
			}
		TheDisplay->drawImageMesh(image, cols, rows, s_points, color);
	}

	Color shade( Real r, Real g, Real b, Real a = 1.0f )
	{
		return GameMakeColor((UnsignedByte)(clamp(0.0f, r, 1.0f) * 255.0f), (UnsignedByte)(clamp(0.0f, g, 1.0f) * 255.0f),
			(UnsignedByte)(clamp(0.0f, b, 1.0f) * 255.0f), (UnsignedByte)(clamp(0.0f, a, 1.0f) * 255.0f));
	}

	/// a soft round spot of light in the picture; its size in parts of the height
	void glow( const Plate &plate, Real depth, Real u, Real v, Real w, Real h, Real r, Real g, Real b )
	{
		static const Image *s_dot = nullptr;
		if (!s_dot)
			s_dot = TheMappedImageCollection->findImageByName("UA_SDot");
		if (!s_dot || r + g + b < 0.004f)
			return;
		Real x, y;
		plate.at(depth, u, v, x, y);
		w *= plate.h * 0.5f; h *= plate.h * 0.5f;
		Coord2D p[4];
		p[0].x = p[2].x = x - w; p[1].x = p[3].x = x + w;
		p[0].y = p[1].y = y - h; p[2].y = p[3].y = y + h;
		TheDisplay->drawImageMesh(s_dot, 1, 1, p, shade(r, g, b), Display::DRAW_IMAGE_ADDITIVE);
	}

	/// guns far behind the horizon: two or three short flashes, then quiet
	void farGuns( const Plate &plate, Real t )
	{
		const Real every = 5.5f;
		const Int turn = (Int)(t / every);
		const Real u = 0.28f + 0.42f * noise(turn * 3 + 1);
		Real light = 0.0f;
		for (Int i = 0; i < 3; ++i)
		{
			const Real since = t - turn * every - 2.0f * noise(turn * 3 + 2) - i * (0.16f + 0.3f * noise(turn * 7 + i));
			if (since > 0.0f && since < 0.5f)
				light += (since < 0.04f ? since / 0.04f : expf(-(since - 0.04f) * 9.0f)) * (0.35f + 0.5f * noise(turn * 5 + i));
		}
		glow(plate, 0.12f, u, 0.535f, 0.55f, 0.20f, light * 0.50f, light * 0.30f, light * 0.14f);
	}

	/// dust in the light of the sun and sparks from the fires
	void dust( const Plate &plate, Real t, Int count, Real r, Real g, Real b, Bool rising )
	{
		for (Int i = 0; i < count; ++i)
		{
			const Real life = 7.0f + 8.0f * noise(i * 11 + 3), age = t / life + noise(i * 11 + 4);
			const Int round = (Int)age;
			const Real part = age - round, seed = i * 131 + round * 17;
			const Real near_ = 0.4f + 0.6f * noise((Int)seed + 5);
			const Real u = noise((Int)seed) + part * 0.09f * (noise((Int)seed + 1) - (rising ? 0.2f : 0.5f)) + 0.006f * sinf(t * 0.9f + i);
			const Real v = 0.38f + 0.62f * noise((Int)seed + 2) - part * (rising ? 0.24f : 0.05f);
			const Real light = sinf(part * 3.1416f) * (0.55f + 0.45f * sinf(t * (1.5f + near_ * 2.0f) + i * 2.0f)) * near_;
			const Real size = (rising ? 0.0050f : 0.0075f) * (0.5f + near_);
			glow(plate, near_, u, v, size, size * (rising ? 1.5f : 1.0f), r * light, g * light, b * light);
		}
	}

	std::map<std::string, DisplayString *> s_strings;
	struct Soft { Real value; UnsignedInt seen; };
	std::map<std::string, Soft> s_soft;
}

Bool UAScene_smoke( Real x, Real y, Real height, Real lean, Real phase, Real t, Color color )
{
	enum { STEPS = 128, COLS = 2, ROWS = 14 };
	const Real PER_SECOND = 20.0f, WIDE = 0.80f, FOOT = 0.36f;		// width by height (the wind tunnel had 0.625), and where the fire stands in the picture
	static const Image *s_steps[STEPS] = { nullptr };
	if (!s_steps[0])
		for (Int i = 0; i < STEPS; ++i)
		{
			AsciiString name;
			name.format("UA_SCol_%03d", i);
			s_steps[i] = TheMappedImageCollection->findImageByName(name);
		}
	const Real v = t / (STEPS / PER_SECOND) + phase;
	const Real step = (v - floorf(v)) * STEPS, over = step - floorf(step);
	const Image *image = s_steps[min((Int)STEPS - 1, (Int)step)];
	if (!image)
		return FALSE;
	const Real side = lean < 0.0f ? -1.0f : 1.0f;
	Coord2D points[(COLS + 1) * (ROWS + 1)], *p = points;
	for (Int r = 0; r <= ROWS; ++r)
		for (Int c = 0; c <= COLS; ++c, ++p)
		{
			// until the next picture this one goes on with the mean speed of the smoke, so that the eye sees no steps
			const Real high = 1.0f - (Real)r / ROWS, gone = over * min(1.0f, high / 0.12f);
			p->x = x + height * (side * (WIDE * ((Real)c / COLS - FOOT) + 0.0030f * gone * high) + lean * powf(high, 1.4f));
			p->y = y - height * (high + 0.0053f * gone);
		}
	TheDisplay->drawImageMesh(image, COLS, ROWS, points, color);
	return TRUE;
}

Bool UAScene_has( UASceneKind scene )
{
	return TheMappedImageCollection && TheMappedImageCollection->findImageByName(SCENES[scene][0].picture) != nullptr;
}

Bool UAScene_calm()
{
	if (s_calm < 0)
	{
		OptionPreferences pref;
		const OptionPreferences::const_iterator it = pref.find("UACalmMenu");
		s_calm = it != pref.end() && it->second.compareNoCase("yes") == 0;
	}
	return s_calm != 0;
}

void UAScene_setCalm( Bool calm )
{
	s_calm = calm != FALSE;
}

namespace
{
	/// far fires behind the forest of the main screen: the wind blows to the left, the sun stands at the right
	struct FarFire { Real u, height, lean, phase; UnsignedByte r, g, b, a; };
	const FarFire FAR_FIRES[] = {
		{ 0.405f, 0.36f, -0.40f, 0.37f, 178, 152, 144, 190 },
		{ 0.695f, 0.33f, -0.30f, 0.71f, 190, 152, 128, 205 },
		{ 0.592f, 0.62f, -0.34f, 0.0f, 168, 136, 122, 250 } };
}

Bool UAScene_draw( UASceneKind scene, Real light )
{
	if (!TheDisplay || !UAScene_has(scene))
		return FALSE;
	const Real W = (Real)TheDisplay->getWidth(), H = (Real)TheDisplay->getHeight();
	const Bool calm = UAScene_calm();
	const Real t = calm ? 40.0f : seconds();
	Plate plate;
	plate.middleX = W * 0.5f; plate.middleY = H * 0.5f;
	plate.h = max(H, W * 9.0f / 16.0f); plate.w = plate.h * 16.0f / 9.0f;
	plate.zoom = scene == UASCENE_FRONT ? 0.97f + 0.09f * light : 1.0f;		// while the match loads the front comes closer

	Real bright = 1.0f;
	if (scene == UASCENE_FRONT)
		bright = 0.30f + 0.70f * ramp(0.0f, 0.95f, light);
	else if (scene == UASCENE_BUNKER && !calm)
		bright = 0.975f + 0.025f * sinf(t * 7.0f) * sinf(t * 2.3f);		// an old generator
	const Color color = shade(bright, bright, bright);

	for (const Layer *l = SCENES[scene]; l->picture; ++l)
	{
		if (scene == UASCENE_DAWN && l == DAWN + 1)
		{
			Bool risen = FALSE;
			for (const FarFire &c : FAR_FIRES)
			{
				Real x, y;
				plate.at(l->depth, c.u, 0.562f, x, y);
				risen = UAScene_smoke(x, y, plate.h * c.height, c.lean, c.phase, t, GameMakeColor(c.r, c.g, c.b, c.a));
			}
			if (risen)
				continue;		// the painted smoke is for a mod without the living one
		}
		if (scene == UASCENE_DAWN && l->motion == MAN)
		{
			// the two who talk, the grass before them, then the one who stands in front
			Real x0, y0, x1, y1;
			plate.at(l->depth, 0.0f, 0.0f, x0, y0);
			plate.at(l->depth, 1.0f, 1.0f, x1, y1);
			if (UAMen_draw(UAMEN_DAWN, t, -1.0f, 1.0f, x0, y0, x1 - x0, y1 - y0, color, 0, 1))
			{
				if (const Image *grass = TheMappedImageCollection->findImageByName(DAWN_GRASS.picture))
					layer(grass, plate, DAWN_GRASS, t, color);
				UAMen_draw(UAMEN_DAWN, t, -1.0f, 1.0f, x0, y0, x1 - x0, y1 - y0, color, 2);
				continue;		// the painted man is for a mod without the living ones
			}
		}
		const Image *image = TheMappedImageCollection->findImageByName(l->picture);
		if (image)
		{
			Layer what = *l;
			if (calm)
				what.motion = STILL;
			layer(image, plate, what, t, color);
		}
		if (scene == UASCENE_DAWN && l == DAWN + 1 && !calm)
			farGuns(plate, t);
		if (scene == UASCENE_DAWN && l == DAWN + 2)
		{
			const Real sun = 0.30f + (calm ? 0.0f : 0.03f * sinf(t * 0.4f));	// it shines over the edges of the trees
			glow(plate, 0.1f, 0.770f, 0.500f, 0.95f, 0.75f, sun, sun * 0.52f, sun * 0.22f);
			// what burns behind the trees flickers between them
			for (const FarFire &c : FAR_FIRES)
			{
				const Real flicker = calm ? 0.24f : 0.22f + 0.05f * sinf(t * 9.1f + c.phase * 40.0f) + 0.04f * sinf(t * 17.3f + c.phase * 9.0f) + 0.03f * sinf(t * 31.0f);
				glow(plate, 0.1f, c.u, 0.530f, 0.40f * c.height, 0.34f * c.height, flicker, flicker * 0.40f, flicker * 0.10f);
			}
		}
		if (scene == UASCENE_FRONT && l == FRONT)
		{
			// far guns light the haze behind the trees
			const Real k = bright * (calm ? 0.5f : 0.42f + 0.14f * sinf(t * 2.1f) * sinf(t * 0.9f) + (noise((Int)(t * 7.0f)) > 0.93f ? 0.35f : 0.0f));
			glow(plate, 0.1f, 0.5f, 0.56f, 0.80f, 0.60f, k * 0.46f, k * 0.40f, k * 0.40f);
		}
	}
	if (!calm)
	{
		if (scene == UASCENE_DAWN)
		{
			dust(plate, t, 34, 0.55f, 0.36f, 0.17f, FALSE);
			dust(plate, t + 100.0f, 12, 0.95f, 0.45f, 0.13f, TRUE);
		}
		else if (scene == UASCENE_BUNKER)
		{
			const Real swing = 0.030f * sinf(t * 0.8f);		// the lamp on its wire
			glow(plate, 0.5f, 0.50f + swing, 0.60f, 1.3f, 0.8f, 0.085f, 0.055f, 0.026f);
			dust(plate, t, 30, 0.34f, 0.24f, 0.13f, FALSE);
		}
		else
			dust(plate, t, 26, 0.95f * bright, 0.45f * bright, 0.15f * bright, TRUE);
	}
	if (scene == UASCENE_BUNKER)		// pages full of words lie on this one
		TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), GameMakeColor(6, 8, 5, 84));
	return TRUE;
}

void UAScene_veil( Real strength, Real width, Bool fromRight )
{
	// UA_SVeil: black at the left, clear at the right, with a soft curve
	static const Image *s_veil = nullptr;
	if (!s_veil)
		s_veil = TheMappedImageCollection->findImageByName("UA_SVeil");
	if (!s_veil)
		return;
	const Real w = (Real)TheDisplay->getWidth(), h = (Real)TheDisplay->getHeight(), dark = fromRight ? w : 0.0f, clear = fromRight ? w * (1.0f - width) : w * width;
	const Coord2D points[4] = { { dark, 0.0f }, { clear, 0.0f }, { dark, h }, { clear, h } };
	TheDisplay->drawImageMesh(s_veil, 1, 1, points, GameMakeColor(6, 9, 6, (UnsignedByte)(clamp(0.0f, strength, 1.0f) * 255.0f)));
}

// ------------------------------------------------------------------------------------------------
namespace uakit
{
	Real scale() { return min(TheDisplay->getWidth() / 1280.0f, TheDisplay->getHeight() / 720.0f); }
	Int left() { return REAL_TO_INT((TheDisplay->getWidth() - 1280.0f * scale()) * 0.5f); }
	Int top() { return REAL_TO_INT((TheDisplay->getHeight() - 720.0f * scale()) * 0.5f); }
	Int px( Real v ) { return REAL_TO_INT(v * scale() + 0.5f); }
	Color rgb( Int hex, Int alpha ) { return GameMakeColor((hex >> 16) & 255, (hex >> 8) & 255, hex & 255, alpha); }

	Real text( const char *key, const UnicodeString& string, FontKind kind, Real size, Real x, Real y, Real w, Real h, Int align, Color color, Bool shadow )
	{
		static const char *const NAMES[] = { "UAInter", "UAInterBold", "UAOswald" };
		if (!TheDisplayStringManager || !TheFontLibrary)
			return 0.0f;
		DisplayString *&d = s_strings[key];
		if (!d)
			d = TheDisplayStringManager->newDisplayString();
		const Int points = max(6, REAL_TO_INT(size * scale() * 0.75f + 0.5f));
		GameFont *font = TheFontLibrary->getFont(AsciiString(NAMES[kind]), points, FALSE);
		if (!font)
			font = TheFontLibrary->getFont(AsciiString("Arial"), points, kind != BODY);
		if (font && d->getFont() != font)
			d->setFont(font);
		if (d->getText().compare(string) != 0)
			d->setText(string);
		Int tw = 0, th = 0;
		d->getSize(&tw, &th);
		const Int x0 = left() + px(x), y0 = top() + px(y) + (h > 0.0f ? (px(h) - th) / 2 : 0);
		const Int at = align < 0 ? x0 : align > 0 ? x0 + px(w) - tw : x0 + (px(w) - tw) / 2;
		if (shadow)
		{
			const Int off = max(1, px(1.6f));
			d->draw(at + off, y0 + off, GameMakeColor(0, 0, 0, 150), GameMakeColor(0, 0, 0, 0));
		}
		d->draw(at, y0, color, GameMakeColor(0, 0, 0, 0));
		return tw / scale();
	}

	void fill( Real x, Real y, Real w, Real h, Color color )
	{
		const Int x0 = left() + px(x), y0 = top() + px(y);
		TheDisplay->drawFillRect(x0, y0, left() + px(x + w) - x0, top() + px(y + h) - y0, color);
	}

	void frame( Real x, Real y, Real w, Real h, Color color )
	{
		const Int x0 = left() + px(x), y0 = top() + px(y);
		TheDisplay->drawOpenRect(x0, y0, left() + px(x + w) - x0, top() + px(y + h) - y0, max(1.0f, scale()), color);
	}

	void title( const UnicodeString& string )
	{
		const Real x = 40.0f + UAFront_pageLogo();
		fill(x, 34.0f, 4.0f, 36.0f, rgb(AMBER));
		text("title", string, TITLE, 32.0f, x + 18.0f, 28.0f, 800.0f, 48.0f, -1, rgb(TEXT), TRUE);
	}

	Bool isOver( Real x, Real y, Real w, Real h )
	{
		if (!TheMouse)
			return FALSE;
		const ICoord2D &m = TheMouse->getMouseStatus()->pos;
		return m.x >= left() + px(x) && m.y >= top() + px(y) && m.x < left() + px(x + w) && m.y < top() + px(y + h);
	}

	void click( Bool locked )
	{
		if (!TheAudio)
			return;
		AudioEventRTS sound(locked ? "GUIClickDisabled" : "GUIClick");
		TheAudio->addAudioEvent(&sound);
	}

	Real glow( const char *key, Bool on )
	{
		const UnsignedInt now = timeGetTime();
		std::map<std::string, Soft>::iterator it = s_soft.find(key);
		if (it == s_soft.end())
			it = s_soft.insert(std::make_pair(std::string(key), Soft{ 0.0f, now })).first;
		Soft &s = it->second;
		const Real step = min(1.0f, (now - s.seen) / 1000.0f * 17.0f);
		s.seen = now;
		s.value += ((on ? 1.0f : 0.0f) - s.value) * step;
		return s.value;
	}

	void release()
	{
		if (TheDisplayStringManager)
			for (std::map<std::string, DisplayString *>::iterator it = s_strings.begin(); it != s_strings.end(); ++it)
				TheDisplayStringManager->freeDisplayString(it->second);
		s_strings.clear();
	}
}
