// UA build: day, night and rain on the Rubizh map.
//
// Day and night change every 5 minutes. Rain comes at random, but the times follow from the seed of the match, so
// every computer has the same weather and nothing has to be sent. The first half of this file is game logic: it must
// not read anything that belongs to one player. The second half is only the look.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GameLOD.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Color.h"
#include "GameClient/Display.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALights.h"
#include "GameClient/UAWeather.h"
#include "GameClient/View.h"
#include "Common/OptionPreferences.h"
#include "GameLogic/UACage.h"
#include "GameLogic/UACivil.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/UABlackout.h"
#include "GameLogic/UAAirfield.h"
#include "GameLogic/UADroneExport.h"
#include "GameLogic/UAOtaman.h"
#include "GameLogic/UASalvo.h"
#include "GameLogic/UASuperReset.h"
#include "GameLogic/UATraffic.h"

namespace
{
	enum { PHASE_SECONDS = 300, RAIN_SLOT_SECONDS = 180, RAIN_CHANCE = 55, MUD_DELAY = 8, RELOOK_FRAMES = 30 };
	const Real NIGHT_VISION = 0.7f;

	Bool s_on = FALSE, s_night = FALSE, s_mud = FALSE;
	Real s_forceNight = -1.0f, s_forceRain = -1.0f, s_forceHour = -1.0f;	// only the self-test sets these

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
	UASuperReset_logicUpdate();
	UAAirfield_logicUpdate();
	UADroneExport_logicUpdate();
	UAOtaman::logicUpdate();
	const UnsignedInt frame = TheGameLogic->getFrame();
	s_on = TheScriptEngine && TheScriptEngine->getCounter("RzA6Clock") != nullptr;
	s_night = s_on && nightAt(frame);
	UABlackout_logicUpdate();
	UACage_logicUpdate();
	UASalvo_logicUpdate();
	UATraffic_logicUpdate();
	UACivil_logicUpdate();
	s_mud = s_on && (s_forceRain >= 0.0f ? s_forceRain > 0.5f : rainAt(frame, MUD_DELAY));	// the ground gets wet a little later and dries a little later
	if (!s_on)
		return;

	// the sight of everybody has changed: look again, a part of the objects per frame
	const UnsignedInt phase = PHASE_SECONDS * LOGICFRAMES_PER_SECOND, passed = frame % phase;
	if (frame >= phase && passed < RELOOK_FRAMES)
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if ((UnsignedInt)obj->getID() % RELOOK_FRAMES == passed)
				obj->handlePartitionCellMaintenance();
}

Int UAWeather_night()
{
	return s_night ? (Int)(TheGameLogic->getFrame() / (PHASE_SECONDS * LOGICFRAMES_PER_SECOND)) : -1;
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

Real UAWeather_scout( const Object *obj )
{
	const Real vision = UAWeather_vision(obj);
	if (!s_on || !obj || !obj->getTemplate() || !obj->isKindOf(KINDOF_VEHICLE) || obj->isKindOf(KINDOF_AIRCRAFT))
		return vision;
	// guns and rocket launchers of all armies: they fire further than they see, so somebody has to stand in front
	static const char *const ARTILLERY[] = { "Himars", "MLRS", "Gvozdika", "Grad", "BM21", "Orkan", "Smerch", "Burantino", "BMD20", "rocket_truck",
		"Tomahawk", "ScudLauncher", "MissileLauncher", "BalisticMissile", "NukeLauncher", "NukeMissile", "InfernoCannon", "M109", "K9Thunder",
		"Howitzer", "ShellArtillery", "TowedArtillery" };
	const char *name = obj->getTemplate()->getName().str();
	for (const char *part : ARTILLERY)
		if (strstr(name, part))
			return vision * 0.35f;
	return vision;
}

Real UAWeather_speed( Int appearance )
{
	if (!s_mud)
		return 1.0f;
	switch (appearance)
	{
		case LOCO_LEGS_TWO: case LOCO_CLIMBER: return 0.9f;
		default: return 1.0f;
	}
}

Bool UAWeather_mud()
{
	return s_mud;
}

//-------------------------------------------------------------------------------------------------
// The look
//-------------------------------------------------------------------------------------------------
namespace
{
	enum { SUN_STEPS = 60 };
	const Real DUSK_SECONDS = 12.0f, RAIN_FADE_SECONDS = 6.0f;

	Bool s_captured = FALSE, s_wasNight = FALSE, s_wasRain = FALSE;
	Int s_applied = -1;
	UnsignedInt s_lastFrame = 0;
	GlobalData::TerrainLighting s_dayGround[MAX_GLOBAL_LIGHTS], s_dayThings[MAX_GLOBAL_LIGHTS];
	AudioHandle s_rainSound = 0;

	Real seconds() { return (Real)TheGameLogic->getFrame() / LOGICFRAMES_PER_SECOND; }
	Real clamp01( Real x ) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }

	/// 0 = full day, 1 = full night; the change is spread around the moment it counts for the game
	// only the self-test sets these
	enum { FORCED = 5 };
	const char *const FORCE_NAMES[FORCED] = { "fog", "cloudy", "gold", "dusk", "flash" };
	Real s_forceMood[FORCED] = { -1.0f, -1.0f, -1.0f, -1.0f, -1.0f };
	Real smooth01( Real x ) { x = clamp01(x); return x * x * (3.0f - 2.0f * x); }
	Real s_shadow = 1.0f;

	Real darkness()
	{
		if (s_forceNight >= 0.0f)
			return s_forceNight;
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
		if (s_forceRain >= 0.0f)
			return s_forceRain;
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

	/// how far the sun or the moon has gone on its way over the map, 0 = it rises in the east, 1 = it sets in the west
	Real way()
	{
		if (s_forceHour >= 0.0f)
			return s_forceHour;
		const Real t = seconds() / PHASE_SECONDS;
		return t - floorf(t);
	}

	/// the light comes from the sun of this moment; low light is warm, close to the change it is weak, so nobody sees the jump
	void moveSun( GlobalData::TerrainLighting *l, Real south, Real t, Real d )
	{
		Coord3D sun;
		sun.set(Cos(PI * t), south, 0.55f + 0.80f * Sin(PI * t));
		sun.normalize();
		l->lightPos.x = -sun.x; l->lightPos.y = -sun.y; l->lightPos.z = -sun.z;
		const Real edge = min(t, 1.0f - t), weak = 0.45f + 0.55f * clamp01(edge / 0.035f), low = clamp01(1.0f - edge / 0.20f), warm = low * low * (1.0f - d);
		l->diffuse.red *= weak * (1.0f + 0.10f * warm);
		l->diffuse.green *= weak * (1.0f - 0.16f * warm);
		l->diffuse.blue *= weak * (1.0f - 0.42f * warm);
	}

	void applyLight( Real d, Real wet, Real t )
	{
		// soft shadows from the moon, almost none in the rain
		s_shadow = (1.0f - 0.30f * d) * (1.0f - 0.85f * wet) * clamp01(min(t, 1.0f - t) / 0.035f);
		const TimeOfDay tod = TheGlobalData->m_timeOfDay;
		for (Int i = 0; i < MAX_GLOBAL_LIGHTS; ++i)
		{
			GlobalData::TerrainLighting ground = s_dayGround[i], things = s_dayThings[i];
			tint(&ground.ambient, 0.42f, 0.47f, 0.70f, d, wet);
			tint(&ground.diffuse, 0.25f, 0.31f, 0.50f, d, wet);
			tint(&things.ambient, 0.47f, 0.52f, 0.76f, d, wet);
			tint(&things.diffuse, 0.29f, 0.35f, 0.54f, d, wet);
			if (i == 0)
			{
				const Real south = -0.55f;	// the sun stands behind the camera: the walls the player sees are lit
				moveSun(&ground, south, t, d);
				moveSun(&things, south, t, d);
			}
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
		// a loud battle can take the channel of the rain away: then it starts again
		static Int s_check = 0;
		if (rain && s_rainSound && ++s_check > 90)
		{
			s_check = 0;
			if (!TheAudio->isCurrentlyPlaying(s_rainSound))
				s_rainSound = 0;
		}
		if (rain && !s_rainSound)
		{
			s_check = 0;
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

	const Image *picture( const char *name ) { return TheMappedImageCollection ? TheMappedImageCollection->findImageByName(name) : nullptr; }
}

void UAWeather_force( Bool night, Real value ) { (night ? s_forceNight : s_forceRain) = value; }
Bool UAWeather_rainSounds() { return s_rainSound && TheAudio->isCurrentlyPlaying(s_rainSound); }
void UAWeather_forceHour( Real value ) { s_forceHour = value; }

Bool UAWeather_shadowColor( UnsignedInt *colour )
{
	if (!s_on || !s_captured)
		return FALSE;
	const UnsignedInt v = (UnsignedInt)(255.0f - 100.0f * s_shadow);
	*colour = 0x7f000000u | v << 16 | v << 8 | v;
	return TRUE;
}

void UAWeather_forceMood( const char *name, Real value )
{
	for (Int i = 0; i < FORCED; ++i)
		if (strcmp(name, FORCE_NAMES[i]) == 0)
			s_forceMood[i] = value;
}

Real UAWeather_way() { return UAWeather_active() ? way() : 0.5f; }

void UAWeather_mood( UAMood *m )
{
	UAWeather_look(&m->night, &m->rain);
	m->fog = m->cloudy = m->gold = m->dusk = m->flash = 0.0f;
	if (!UAWeather_active() || !UALook_on(UALOOK_MOOD))
		return;
	const Real t = seconds(), phase = (Real)PHASE_SECONDS;
	const Int n = (Int)(t / phase);
	const Bool day = s_forceNight >= 0.0f ? s_forceNight < 0.5f : (n & 1) == 0;
	const Real at = way();		// 0..1 of this day or night

	// the sky closes before the rain and opens after it; some dry times are grey too
	for (Int slot = max(0, (Int)(t / RAIN_SLOT_SECONDS) - 1), last = slot + 2; slot <= last; ++slot)
	{
		Int from, to;
		Real k = 0.0f;
		if (rainOf(slot, &from, &to))
			k = min(clamp01((t - from + 32.0f) / 28.0f), clamp01((to + 26.0f - t) / 26.0f));
		else if (hash(GetGameLogicRandomSeed() + 7u, slot) % 100 < 30)
			k = 0.85f * min(clamp01((t - slot * RAIN_SLOT_SECONDS) / 25.0f), clamp01(((slot + 1) * RAIN_SLOT_SECONDS - t) / 25.0f));
		m->cloudy = max(m->cloudy, smooth01(k));
	}
	if (day)
	{
		m->gold = max(smooth01((at - 0.62f) / 0.20f), 0.7f * smooth01(1.0f - at / 0.12f));
		m->dusk = smooth01((at - 0.88f) / 0.10f);
		m->gold *= 1.0f - 0.85f * m->cloudy;
		m->dusk *= 1.0f - 0.85f * m->cloudy;
	}
	// fog comes in the last minute of some nights and goes when the sun is up
	{
		const Int morning = (n + 1) / 2;		// night n = 1 leads to morning 1
		const Real since = t - morning * 2 * phase;
		if (hash(GetGameLogicRandomSeed() + 13u, morning) % 100 < 65)
			m->fog = smooth01((since + 45.0f) / 40.0f) * smooth01((100.0f - since) / 45.0f) * (1.0f - m->rain);
	}
	// lightning: at most one in a dozen seconds, two soft beats
	if (m->rain > 0.6f)
	{
		const Int k = (Int)(t / 12.0f);
		const UnsignedInt h = hash(GetGameLogicRandomSeed() + 29u, k);
		const Real late = t - k * 12.0f - 1.0f - (Real)((h >> 8) % 900) / 100.0f;
		if (h % 100 < 55 && late > 0.0f && late < 1.5f)
			m->flash = min(1.0f, late / 0.06f) * (0.7f * exp(-late * 7.0f) + (late > 0.28f ? exp(-(late - 0.28f) * 5.0f) : 0.0f));
	}
	Real *part[FORCED] = { &m->fog, &m->cloudy, &m->gold, &m->dusk, &m->flash };
	for (Int i = 0; i < FORCED; ++i)
		if (s_forceMood[i] >= 0.0f)
			*part[i] = s_forceMood[i];
}

void UAWeather_look( Real *night, Real *rain )
{
	const Bool on = s_on && s_captured && TheGameLogic && TheGameLogic->isInGame();
	*night = on ? darkness() : 0.0f;
	*rain = on ? rainPower() : 0.0f;
}

Bool UAWeather_active()
{
	return s_on && s_captured && TheGameLogic && TheGameLogic->isInGame();
}

void UAWeather_loaded()
{
	s_captured = FALSE;		// the map has brought its own light again: take it as the day and find the lamps anew
}

void UAWeather_drawWorld()
{
	const UnsignedInt frame = TheGameLogic ? TheGameLogic->getFrame() : 0;
	if (!s_on || !TheGameLogic->isInGame() || !TheDisplay || !UAHud_on())
	{
		if (s_captured)
			UALights_forget();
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
		UALights_forget();
	}
	s_lastFrame = frame;

	const Real d = darkness(), rain = rainPower();
	const Int step = ((Int)(d * 14.0f + 0.5f) * 100 + (Int)(rain * 5.0f + 0.5f)) * 100 + (Int)(way() * SUN_STEPS);	// the ground is lit again only on a visible change
	if (step != s_applied)
	{
		s_applied = step;
		const UnsignedInt began = timeGetTime();
		applyLight((step / 10000) / 14.0f, (step / 100 % 100) / 5.0f, (step % 100 + 0.5f) / SUN_STEPS);
		static const Bool s_test = getenv("UA_SELFTEST") != nullptr;
		if (s_test)
			fprintf(stderr, "[SELFTEST] new light in %u ms\n", timeGetTime() - began);
	}
	if (s_night != s_wasNight)
	{
		s_wasNight = s_night;
		UAFeed_say(UAFEED_SKY, s_night, UnicodeString(s_night ? L"\u041d\u0430\u0441\u0442\u0430\u043b\u0430 \u043d\u0456\u0447: \u0443\u0441\u0456 \u0431\u0430\u0447\u0430\u0442\u044c \u043d\u0430 30% \u0431\u043b\u0438\u0436\u0447\u0435" : L"\u0421\u0432\u0456\u0442\u0430\u0454: \u0432\u0438\u0434\u043d\u043e \u044f\u043a \u0443\u0434\u0435\u043d\u044c"));
		if (s_night)
			UAFeed_voice("UA_Rz_night");
	}
	if ((rain > 0.0f) != s_wasRain)
	{
		s_wasRain = rain > 0.0f;
		UAFeed_say(UAFEED_SKY, FALSE, UnicodeString(s_wasRain ? L"\u041f\u043e\u0447\u0430\u0432\u0441\u044f \u0434\u043e\u0449: \u0442\u0435\u0445\u043d\u0456\u043a\u0430 \u0432'\u044f\u0437\u043d\u0435 \u0432 \u0431\u043e\u043b\u043e\u0442\u0456" : L"\u0414\u043e\u0449 \u0437\u0430\u043a\u0456\u043d\u0447\u0438\u0432\u0441\u044f"));
	}
	sound(rain > 0.25f);

	const Int w = TheDisplay->getWidth(), h = TheDisplay->getHeight();
	const Bool shaded = UALook_on(UALOOK_SUN) && TheGlobalData->m_enablePostProcessing;	// then the light itself has changed
	if (d > 0.01f && !shaded)
		TheDisplay->drawFillRect(0, 0, w, h, GameMakeColor(5, 9, 28, (Int)(40 * d)));
	if (rain > 0.01f && !shaded)
		TheDisplay->drawFillRect(0, 0, w, h, GameMakeColor(70, 80, 92, (Int)(34 * rain)));

	// the shine around the lamps themselves; what they light up is made by the shaders
	const Image *glow = picture("UA_LampGlow");
	if (glow)
	{
		static UALight lights[160];
		const Int n = UALights_collect(d, lights, ARRAY_SIZE(lights));
		for (Int i = 0; i < n; ++i)
		{
			if (lights[i].halo <= 0.0f)
				continue;
			Coord3D low = lights[i].pos;
			low.z -= 25.0f;
			ICoord2D a, b;
			if (TheTacticalView->worldToScreenTriReturn(&lights[i].pos, &a) == View::WTS_INVALID || TheTacticalView->worldToScreenTriReturn(&low, &b) == View::WTS_INVALID)
				continue;
			const Int r = max(5, (Int)(abs(b.y - a.y) * lights[i].halo * 0.1f));
			TheDisplay->drawImage(glow, a.x - r, a.y - r, a.x + r, a.y + r, GameMakeColor((Int)(225 * lights[i].r), (Int)(225 * lights[i].g), (Int)(225 * lights[i].b), 255), Display::DRAW_IMAGE_ADDITIVE);
		}
	}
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
	const Real way = 1.0f - (t - (Int)(t / PHASE_SECONDS) * (Real)PHASE_SECONDS) / PHASE_SECONDS;	// east is on the right
	const Int side = h * 44 / 100, x = r.lo.x + (Int)(w * (0.04f + 0.92f * way)) - side / 2, y = r.lo.y + (Int)(h * (0.09f + 0.32f * (2.0f * way - 1.0f) * (2.0f * way - 1.0f)));
	TheDisplay->drawImage(nightAt(TheGameLogic->getFrame()) ? moon : sun, x, y, x + side, y + side);
	if (rain > 0.0f)
		TheDisplay->drawImage(wet, r.lo.x, r.lo.y, r.hi.x, r.hi.y, GameMakeColor(255, 255, 255, (Int)(255 * rain)));
	TheDisplay->enableClipping(FALSE);

	const Int left = max(0, PHASE_SECONDS - (Int)(t - (Int)(t / PHASE_SECONDS) * (Real)PHASE_SECONDS));
	UnicodeString hint;
	hint.format(s_night ? L"\u041d\u0456\u0447: \u0443\u0441\u0456 \u0431\u0430\u0447\u0430\u0442\u044c \u043d\u0430 30%% \u0431\u043b\u0438\u0436\u0447\u0435, \u043a\u0440\u0456\u043c \u0434\u0440\u043e\u043d\u0430 \u0437 \u0442\u0435\u043f\u043b\u043e\u0432\u0456\u0437\u043e\u0440\u043e\u043c\n\u0414\u043e \u0440\u0430\u043d\u043a\u0443 %d:%02d" : L"\u0414\u0435\u043d\u044c: \u0432\u0438\u0434\u043d\u043e \u043d\u0430 \u043f\u043e\u0432\u043d\u0443\n\u0414\u043e \u043d\u043e\u0447\u0456 %d:%02d", left / 60, left % 60);
	if (rain > 0.0f || s_mud)
		hint.concat(L"\n\u0414\u043e\u0449: \u043d\u0430 \u0491\u0440\u0443\u043d\u0442\u0456 \u0433\u0443\u0441\u0435\u043d\u0438\u0446\u0456 \u043f\u043e\u0432\u0456\u043b\u044c\u043d\u0456\u0448\u0456 \u043d\u0430 30%, \u043a\u043e\u043b\u0435\u0441\u0430 \u043d\u0430 20% \u0456 \u0431\u0443\u043a\u0441\u0443\u044e\u0442\u044c, \u043d\u0430 \u0434\u043e\u0440\u043e\u0433\u0430\u0445 \u043d\u0456; \u043f\u0456\u0445\u043e\u0442\u0430 \u043d\u0430 10%");
	UAHud_hint(r, hint);
}

//-------------------------------------------------------------------------------------------------
namespace
{
	Int s_look[UALOOK_COUNT] = { -1, -1, -1, -1, -1, -1, -1, -1 };
}

const char *UALook_name( Int what )
{
	static const char *NAMES[UALOOK_COUNT] = { "UACornerShadows", "UAGlow", "UASun", "UAAir", "UAPuddles", "UAGround", "UAShadows", "UAMood" };
	return NAMES[what];
}

Bool UALook_on( Int what )
{
	if (s_look[what] < 0)
	{
		OptionPreferences prefs;
		for (Int i = 0; i < UALOOK_COUNT; ++i)
		{
			// a slow computer starts without the heavy new part; Options.ini can still ask for it
			const Bool strong = i < UALOOK_BOXES || !TheGameLODManager || TheGameLODManager->getStaticLODLevel() >= STATIC_GAME_LOD_HIGH;
			s_look[i] = prefs.getBool(UALook_name(i), strong) ? 1 : 0;
		}
	}
	return s_look[what] != 0;
}

void UALook_set( Int what, Bool on )
{
	s_look[what] = on ? 1 : 0;
}
