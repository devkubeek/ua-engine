// UA build: day, night and rain on the Rubizh map.
//
// Day and night change every 5 minutes. Rain comes at random, but the times follow from the seed of the match, so
// every computer has the same weather and nothing has to be sent. The first half of this file is game logic: it must
// not read anything that belongs to one player. The second half is only the look.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Color.h"
#include "GameClient/Display.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAWeather.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptEngine.h"

namespace
{
	enum { PHASE_SECONDS = 300, RAIN_SLOT_SECONDS = 180, RAIN_CHANCE = 55, MUD_DELAY = 8, RELOOK_FRAMES = 30 };
	const Real NIGHT_VISION = 0.7f;

	Bool s_on = FALSE, s_night = FALSE, s_mud = FALSE;

	UnsignedInt hash( UnsignedInt a, UnsignedInt b )
	{
		UnsignedInt h = a * 374761393u + b * 668265263u + 0x9e3779b9u;
		h = (h ^ (h >> 13)) * 1274126177u;
		return h ^ (h >> 16);
	}

	Bool nightAt( UnsignedInt frame ) { return ((frame / (PHASE_SECONDS * LOGICFRAMES_PER_SECOND)) & 1) != 0; }

	/// the rain of a slot in seconds of the match; FALSE = this slot is dry
	Bool rainOf( UnsignedInt slot, Int *from, Int *to )
	{
		const UnsignedInt h = hash(GetGameLogicRandomSeed(), slot);
		if ((Int)(h % 100) >= RAIN_CHANCE)
			return FALSE;
		*from = (Int)slot * RAIN_SLOT_SECONDS + 20 + (Int)((h >> 8) % 60);
		*to = *from + 50 + (Int)((h >> 16) % 46);
		return TRUE;
	}

	/// is it raining between these moments shifted by the given seconds
	Bool rainAt( UnsignedInt frame, Int late )
	{
		const Int second = (Int)(frame / LOGICFRAMES_PER_SECOND) - late;
		Int from, to;
		return second >= 0 && rainOf(second / RAIN_SLOT_SECONDS, &from, &to) && second >= from && second < to;
	}
}

//-------------------------------------------------------------------------------------------------
void UAWeather_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	s_on = TheScriptEngine && TheScriptEngine->getCounter("RzA6Clock") != nullptr;
	s_night = s_on && nightAt(frame);
	s_mud = s_on && rainAt(frame, MUD_DELAY);	// the ground gets wet a little later and dries a little later
	if (!s_on)
		return;

	// the sight of everybody has changed: look again, a part of the objects per frame
	const UnsignedInt phase = PHASE_SECONDS * LOGICFRAMES_PER_SECOND, passed = frame % phase;
	if (frame >= phase && passed < RELOOK_FRAMES)
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if ((UnsignedInt)obj->getID() % RELOOK_FRAMES == passed)
				obj->handlePartitionCellMaintenance();
}

Real UAWeather_vision( const Object *obj )
{
	if (!s_night)
		return 1.0f;
	// the thermal camera does not care about the dark
	if (obj && obj->getTemplate() && obj->getTemplate()->getName() == "UA_RzDroneSentry")
		return 1.0f;
	return NIGHT_VISION;
}

Real UAWeather_speed( Int appearance )
{
	if (!s_mud)
		return 1.0f;
	switch (appearance)
	{
		case LOCO_TREADS: return 0.7f;
		case LOCO_WHEELS_FOUR: case LOCO_MOTORCYCLE: return 0.8f;
		case LOCO_LEGS_TWO: case LOCO_CLIMBER: return 0.9f;
		default: return 1.0f;
	}
}

//-------------------------------------------------------------------------------------------------
// The look
//-------------------------------------------------------------------------------------------------
namespace
{
	const Real DUSK_SECONDS = 12.0f, RAIN_FADE_SECONDS = 6.0f;

	Bool s_captured = FALSE, s_wasNight = FALSE, s_wasRain = FALSE;
	Int s_applied = -1;
	UnsignedInt s_lastFrame = 0;
	GlobalData::TerrainLighting s_dayGround[MAX_GLOBAL_LIGHTS], s_dayThings[MAX_GLOBAL_LIGHTS];
	AudioHandle s_rainSound = 0;
	std::vector<UALamp> s_lamps;
	UnsignedInt s_lampFrame = 0;

	Real seconds() { return (Real)TheGameLogic->getFrame() / LOGICFRAMES_PER_SECOND; }
	Real clamp01( Real x ) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }

	/// 0 = full day, 1 = full night; the change is spread around the moment it counts for the game
	Real darkness()
	{
		const Real t = seconds(), phase = (Real)PHASE_SECONDS;
		const Int n = (Int)(t / phase);
		const Real in = t - n * phase, now = (n & 1) ? 1.0f : 0.0f;
		Real d = now;
		if (n > 0 && in < DUSK_SECONDS * 0.5f)
			d = (1.0f - now) + (now * 2.0f - 1.0f) * (0.5f + in / DUSK_SECONDS);
		else if (phase - in < DUSK_SECONDS * 0.5f)
			d = now + (1.0f - now * 2.0f) * (0.5f - (phase - in) / DUSK_SECONDS);
		return d * d * (3.0f - 2.0f * d);
	}

	Real rainPower()
	{
		const Real t = seconds();
		Int from, to;
		if (!rainOf((UnsignedInt)(t / RAIN_SLOT_SECONDS), &from, &to))
			return 0.0f;
		return clamp01((t - from) / RAIN_FADE_SECONDS) * clamp01((to - t) / RAIN_FADE_SECONDS);
	}

	void tint( RGBColor *c, Real r, Real g, Real b, Real d, Real wet )
	{
		c->red *= (1.0f + (r - 1.0f) * d) * (1.0f - 0.30f * wet);
		c->green *= (1.0f + (g - 1.0f) * d) * (1.0f - 0.24f * wet);
		c->blue *= (1.0f + (b - 1.0f) * d) * (1.0f - 0.15f * wet);
	}

	void applyLight( Real d, Real wet )
	{
		const TimeOfDay tod = TheGlobalData->m_timeOfDay;
		for (Int i = 0; i < MAX_GLOBAL_LIGHTS; ++i)
		{
			GlobalData::TerrainLighting ground = s_dayGround[i], things = s_dayThings[i];
			tint(&ground.ambient, 0.46f, 0.54f, 0.86f, d, wet);
			tint(&ground.diffuse, 0.26f, 0.34f, 0.60f, d, wet);
			tint(&things.ambient, 0.50f, 0.58f, 0.90f, d, wet);
			tint(&things.diffuse, 0.30f, 0.38f, 0.64f, d, wet);
			TheWritableGlobalData->m_terrainLighting[tod][i] = ground;
			TheWritableGlobalData->m_terrainObjectsLighting[tod][i] = things;
		}
		TheWritableGlobalData->setTimeOfDay(tod);
		TheDisplay->setTimeOfDay(tod);
	}

	void sound( Bool rain )
	{
		if (!TheAudio)
			return;
		if (rain && !s_rainSound)
		{
			AudioEventRTS loop("UA_RainLoop");
			if (TheAudio->findAudioEventInfo("UA_RainLoop"))
				s_rainSound = TheAudio->addAudioEvent(&loop);
		}
		else if (!rain && s_rainSound)
		{
			TheAudio->removeAudioEvent(s_rainSound);
			s_rainSound = 0;
		}
	}

	void drops( Real power )
	{
		const Int w = TheDisplay->getWidth(), h = TheDisplay->getHeight();
		const Real k = h / 1080.0f, t = timeGetTime() / 1000.0f;
		const Int count = (Int)(430 * power);
		for (Int i = 0; i < count; ++i)
		{
			const UnsignedInt a = hash(i, 71), b = hash(i, 913);
			const Real nearness = 0.45f + (Real)(a & 255) / 255.0f * 0.55f;
			const Real len = (26.0f + 34.0f * nearness) * k, speed = (1150.0f + 900.0f * nearness) * k, span = h + 2.0f * len;
			const Real fall = (Real)((b >> 4) & 4095) / 4095.0f * span + t * speed;
			const Int pass = (Int)(fall / span);
			const Real y = fall - pass * span - len;
			const Real x = (Real)(hash(i, 5000 + pass) & 4095) / 4095.0f * (w + 0.25f * h) - 0.22f * y;
			TheDisplay->drawLine((Int)x, (Int)y, (Int)(x - 0.22f * len), (Int)(y + len), max(1.0f, 1.3f * nearness * k),
				GameMakeColor(196, 212, 228, (Int)(28 + 62 * nearness * nearness)));
			// a drop that has reached the ground
			if ((i & 3) == 0)
			{
				const UnsignedInt c = hash(i, 9000 + (UnsignedInt)(t * 9.0f + i * 0.37f));
				const Int sx = (Int)((c & 4095) / 4095.0f * w), sy = (Int)(((c >> 12) & 4095) / 4095.0f * h), r = max(1, (Int)(2.4f * k));
				TheDisplay->drawFillRect(sx - r, sy, 2 * r, max(1, r / 2), GameMakeColor(205, 218, 230, 74));
			}
		}
	}

	void findLamps()
	{
		s_lamps.clear();
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			const char *name = obj->getTemplate() ? obj->getTemplate()->getName().str() : "";
			Real height = 0.0f;
			if (strcmp(name, "UA_RzLamp") == 0) height = 25.0f;
			else if (strcmp(name, "UA_BdLight") == 0) height = 31.0f;
			else if (strcmp(name, "SoccerStadiumLight") == 0) height = 44.0f;
			if (height <= 0.0f)
				continue;
			UALamp lamp;
			lamp.pos = *obj->getPosition();
			lamp.pos.z += height;
			lamp.power = height;
			s_lamps.push_back(lamp);
		}
	}

	const Image *picture( const char *name ) { return TheMappedImageCollection ? TheMappedImageCollection->findImageByName(name) : nullptr; }
}

Int UAWeather_lamps( UALamp *out, Int most )
{
	if (!s_captured || !s_on)
		return 0;
	const Real d = clamp01((darkness() - 0.35f) * 2.2f);
	if (d <= 0.0f || !TheTacticalView || !ThePlayerList || !ThePartitionManager)
		return 0;
	const Int me = ThePlayerList->getLocalPlayer()->getPlayerIndex(), w = TheDisplay->getWidth(), h = TheDisplay->getHeight();
	Int n = 0;
	for (size_t i = 0; i < s_lamps.size() && n < most; ++i)
	{
		Coord3D ground = s_lamps[i].pos;
		ground.z -= s_lamps[i].power;
		ICoord2D s;
		if (TheTacticalView->worldToScreenTriReturn(&s_lamps[i].pos, &s) == View::WTS_INVALID)
			continue;
		if (s.x < -w / 8 || s.x > w + w / 8 || s.y < -h / 6 || s.y > h + h / 4)
			continue;
		if (ThePartitionManager->getShroudStatusForPlayer(me, &ground) == CELLSHROUD_SHROUDED)
			continue;
		out[n].pos = s_lamps[i].pos;
		out[n].power = d;
		++n;
	}
	return n;
}

void UAWeather_look( Real *night, Real *rain )
{
	const Bool on = s_on && s_captured && TheGameLogic && TheGameLogic->isInGame();
	*night = on ? darkness() : 0.0f;
	*rain = on ? rainPower() : 0.0f;
}

void UAWeather_drawWorld()
{
	const UnsignedInt frame = TheGameLogic ? TheGameLogic->getFrame() : 0;
	if (!s_on || !TheGameLogic->isInGame() || !TheDisplay || !UAHud_on())
	{
		s_captured = FALSE;
		sound(FALSE);
		return;
	}
	if (!s_captured || frame < s_lastFrame)
	{
		// the light of the map itself is the day; it was read from the map a moment ago
		for (Int i = 0; i < MAX_GLOBAL_LIGHTS; ++i)
		{
			s_dayGround[i] = TheGlobalData->m_terrainLighting[TheGlobalData->m_timeOfDay][i];
			s_dayThings[i] = TheGlobalData->m_terrainObjectsLighting[TheGlobalData->m_timeOfDay][i];
		}
		s_captured = TRUE;
		s_applied = 0;
		s_wasNight = s_night;
		s_wasRain = rainPower() > 0.0f;
		s_lampFrame = 0;
	}
	s_lastFrame = frame;

	const Real d = darkness(), rain = rainPower();
	const Int step = (Int)(d * 14.0f + 0.5f) * 100 + (Int)(rain * 5.0f + 0.5f);	// the ground is lit again only on a visible change
	if (step != s_applied)
	{
		s_applied = step;
		applyLight((step / 100) / 14.0f, (step % 100) / 5.0f);
	}
	if (s_lampFrame == 0 || frame >= s_lampFrame + 2 * LOGICFRAMES_PER_SECOND)
	{
		s_lampFrame = frame + 1;
		findLamps();
	}

	if (s_night != s_wasNight)
	{
		s_wasNight = s_night;
		TheInGameUI->messageNoFormat(UnicodeString(s_night ? L"\u041d\u0430\u0441\u0442\u0430\u043b\u0430 \u043d\u0456\u0447: \u0443\u0441\u0456 \u0431\u0430\u0447\u0430\u0442\u044c \u043d\u0430 30% \u0431\u043b\u0438\u0436\u0447\u0435" : L"\u0421\u0432\u0456\u0442\u0430\u0454: \u0432\u0438\u0434\u043d\u043e \u044f\u043a \u0443\u0434\u0435\u043d\u044c"));
	}
	if ((rain > 0.0f) != s_wasRain)
	{
		s_wasRain = rain > 0.0f;
		TheInGameUI->messageNoFormat(UnicodeString(s_wasRain ? L"\u041f\u043e\u0447\u0430\u0432\u0441\u044f \u0434\u043e\u0449: \u0442\u0435\u0445\u043d\u0456\u043a\u0430 \u0432'\u044f\u0437\u043d\u0435 \u0432 \u0431\u043e\u043b\u043e\u0442\u0456" : L"\u0414\u043e\u0449 \u0437\u0430\u043a\u0456\u043d\u0447\u0438\u0432\u0441\u044f"));
	}
	sound(rain > 0.25f);

	const Int w = TheDisplay->getWidth(), h = TheDisplay->getHeight();
	if (d > 0.01f)
		TheDisplay->drawFillRect(0, 0, w, h, GameMakeColor(6, 12, 40, (Int)(46 * d)));
	if (rain > 0.01f)
		TheDisplay->drawFillRect(0, 0, w, h, GameMakeColor(70, 80, 92, (Int)(34 * rain)));

	// halos of the lamps
	if (const Image *glow = picture("UA_LampGlow"))
	{
		UALamp lamps[48];
		const Int n = UAWeather_lamps(lamps, ARRAY_SIZE(lamps));
		for (Int i = 0; i < n; ++i)
		{
			Coord3D low = lamps[i].pos;
			low.z -= 25.0f;
			ICoord2D a, b;
			if (TheTacticalView->worldToScreenTriReturn(&lamps[i].pos, &a) == View::WTS_INVALID || TheTacticalView->worldToScreenTriReturn(&low, &b) == View::WTS_INVALID)
				continue;
			const Int r = max(8, (Int)(abs(b.y - a.y) * 0.95f)), c = (Int)(215 * lamps[i].power), R = (Int)(r * 2.6f);
			TheDisplay->drawImage(glow, a.x - r, a.y - r, a.x + r, a.y + r, GameMakeColor(c, c * 84 / 100, c * 56 / 100, 255), Display::DRAW_IMAGE_ADDITIVE);
			TheDisplay->drawImage(glow, b.x - R, b.y - R * 6 / 10, b.x + R, b.y + R * 6 / 10, GameMakeColor(c * 42 / 100, c * 32 / 100, c * 17 / 100, 255), Display::DRAW_IMAGE_ADDITIVE);
		}
	}
	if (rain > 0.01f)
		drops(rain);
}

void UAWeather_drawSky( const IRegion2D& r )
{
	if (!s_captured)
		return;
	const Image *day = picture("UA_SkyDay"), *night = picture("UA_SkyNight"), *wet = picture("UA_SkyRain");
	const Image *sun = picture("UA_Sun"), *moon = picture("UA_Moon");
	if (!day || !night || !wet || !sun || !moon)
		return;
	const Real d = darkness(), rain = rainPower(), t = seconds();
	const Int w = r.hi.x - r.lo.x, h = r.hi.y - r.lo.y;
	IRegion2D clip = r;
	TheDisplay->setClipRegion(&clip);
	TheDisplay->enableClipping(TRUE);
	TheDisplay->drawImage(day, r.lo.x, r.lo.y, r.hi.x, r.hi.y);
	if (d > 0.0f)
		TheDisplay->drawImage(night, r.lo.x, r.lo.y, r.hi.x, r.hi.y, GameMakeColor(255, 255, 255, (Int)(255 * d)));
	// sun and moon cross the window in the 5 minutes they have
	const Real way = (t - (Int)(t / PHASE_SECONDS) * (Real)PHASE_SECONDS) / PHASE_SECONDS;
	const Int side = h * 44 / 100, x = r.lo.x + (Int)(w * (0.04f + 0.92f * way)) - side / 2, y = r.lo.y + (Int)(h * (0.09f + 0.32f * (2.0f * way - 1.0f) * (2.0f * way - 1.0f)));
	TheDisplay->drawImage(nightAt(TheGameLogic->getFrame()) ? moon : sun, x, y, x + side, y + side);
	if (rain > 0.0f)
		TheDisplay->drawImage(wet, r.lo.x, r.lo.y, r.hi.x, r.hi.y, GameMakeColor(255, 255, 255, (Int)(255 * rain)));
	TheDisplay->enableClipping(FALSE);

	const Int left = max(0, PHASE_SECONDS - (Int)(t - (Int)(t / PHASE_SECONDS) * (Real)PHASE_SECONDS));
	UnicodeString hint;
	hint.format(s_night ? L"\u041d\u0456\u0447: \u0443\u0441\u0456 \u0431\u0430\u0447\u0430\u0442\u044c \u043d\u0430 30%% \u0431\u043b\u0438\u0436\u0447\u0435, \u043a\u0440\u0456\u043c \u0434\u0440\u043e\u043d\u0430 \u0437 \u0442\u0435\u043f\u043b\u043e\u0432\u0456\u0437\u043e\u0440\u043e\u043c\n\u0414\u043e \u0440\u0430\u043d\u043a\u0443 %d:%02d" : L"\u0414\u0435\u043d\u044c: \u0432\u0438\u0434\u043d\u043e \u043d\u0430 \u043f\u043e\u0432\u043d\u0443\n\u0414\u043e \u043d\u043e\u0447\u0456 %d:%02d", left / 60, left % 60);
	if (rain > 0.0f || s_mud)
		hint.concat(L"\n\u0414\u043e\u0449: \u0442\u0430\u043d\u043a\u0438 \u043f\u043e\u0432\u0456\u043b\u044c\u043d\u0456\u0448\u0456 \u043d\u0430 30%, \u043a\u043e\u043b\u0435\u0441\u0430 \u043d\u0430 20%, \u043f\u0456\u0445\u043e\u0442\u0430 \u043d\u0430 10%");
	UAHud_hint(r, hint);
}
