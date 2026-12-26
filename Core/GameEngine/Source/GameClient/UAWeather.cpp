// UA build: day, night and rain on the Rubizh map.
//
// Day and night change every 5 minutes, only the first day is twice as long: the first big battle is fought in daylight. Rain comes at random, but the times follow from the seed of the match, so
// every computer has the same weather and nothing has to be sent. The first half of this file is game logic: it must
// not read anything that belongs to one player. The second half is only the look.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/UASpike.h"
#include "Common/AudioEventRTS.h"
#include "Common/AudioEventInfo.h"
#include "Common/GameAudio.h"
#include "Common/GameLOD.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Color.h"
#include "GameClient/UALang.h"
#include "GameClient/Display.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALights.h"
#include "GameClient/UAWeather.h"
#include "GameClient/View.h"
#include "Common/OptionPreferences.h"
#include "GameLogic/UACoalition.h"
#include "GameLogic/UACage.h"
#include "GameLogic/UAJammer.h"
#include "GameLogic/UACivil.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/UABlackout.h"
#include "GameLogic/UAAirfield.h"
#include "GameLogic/UAAlliance.h"
#include "GameLogic/UADroneExport.h"
#include "GameLogic/UACargoDrone.h"
#include "GameLogic/UACyber.h"
#include "GameLogic/UATrade.h"
#include "GameLogic/UAOtaman.h"
#include "GameLogic/UASalvo.h"
#include "GameLogic/UAShop.h"
#include "GameLogic/UAField.h"
#include "GameLogic/UAGun.h"
#include "GameLogic/UAStrong.h"
#include "GameLogic/UAGate.h"
#include "GameLogic/UATrench.h"
#include "GameLogic/UAHelp.h"
#include "GameLogic/UAScout.h"
#include "GameLogic/UASuperReset.h"
#include "GameLogic/UATraffic.h"
#include "GameLogic/UABaseHold.h"

namespace
{
	enum { PHASE_SECONDS = 300, FIRST_DAY_SECONDS = 600, RAIN_SLOT_SECONDS = 225, RAIN_CHANCE = 55, MUD_DELAY = 8, RELOOK_FRAMES = 30 };
	const Real NIGHT_VISION = 0.7f;

	Bool s_on = FALSE, s_night = FALSE, s_mud = FALSE;
	Real s_forceNight = -1.0f, s_forceRain = -1.0f, s_forceHour = -1.0f;	// only the self-test sets these

	UnsignedInt hash( UnsignedInt a, UnsignedInt b )
	{
		UnsignedInt h = a * 374761393u + b * 668265263u + 0x9e3779b9u;
		h = (h ^ (h >> 13)) * 1274126177u;
		return h ^ (h >> 16);
	}

	/// the days and nights of a match in one row: 0 is the first day, odd numbers are nights. All in the unit of 'at', 'second' of them are one second
	struct Phase { UnsignedInt number, begins, length; };
	Phase phaseAt( UnsignedInt at, UnsignedInt second )
	{
		const UnsignedInt first = FIRST_DAY_SECONDS * second, length = PHASE_SECONDS * second;
		if (at < first)
			return { 0, 0, first };
		const UnsignedInt n = (at - first) / length;
		return { n + 1, first + n * length, length };
	}

	Bool nightAt( UnsignedInt frame ) { return (phaseAt(frame, LOGICFRAMES_PER_SECOND).number & 1) != 0; }

	/// the rain of a slot in seconds of the match; FALSE = this slot is dry. The first one always is: a match begins in clear weather
	Bool rainOf( UnsignedInt slot, Int *from, Int *to )
	{
		const UnsignedInt h = hash(GetGameLogicRandomSeed(), slot);
		if (slot == 0 || (Int)(h % 100) >= RAIN_CHANCE)
			return FALSE;
		*from = (Int)slot * RAIN_SLOT_SECONDS + 25 + (Int)((h >> 8) % 75);
		*to = *from + 63 + (Int)((h >> 16) % 57);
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
/// a step that was long gets a line with its name in the log
#define UA_PART(what) { UASpike spike(#what, 4.0); what(); }

void UAWeather_logicUpdate()
{
	UA_PART(UAShop_logicUpdate);			// first: it knows what the buildings sell
	UA_PART(UAGun_logicUpdate);
	UA_PART(UASuperReset_logicUpdate);
	UA_PART(UAAirfield_logicUpdate);
	UA_PART(UADroneExport_logicUpdate);
	UA_PART(UAAlliance_logicUpdate);
	UA_PART(UACyber_logicUpdate);
	UA_PART(UATrade_logicUpdate);
	UA_PART(UACoalition_logicUpdate);
	UA_PART(UAField_logicUpdate);
	UA_PART(UAStrong_logicUpdate);
	UA_PART(UAGate_logicUpdate);
	UA_PART(UATrench_logicUpdate);
	UA_PART(UAHelp_logicUpdate);
	UA_PART(UACargoDrone_logicUpdate);
	UA_PART(UAScout_logicUpdate);
	UA_PART(UAOtaman::logicUpdate);
	const UnsignedInt frame = TheGameLogic->getFrame();
	s_on = TheScriptEngine && TheScriptEngine->getCounter("RzA6Clock") != nullptr;
	s_night = s_on && nightAt(frame);
	UA_PART(UABlackout_logicUpdate);
	UA_PART(UACage_logicUpdate);
	UA_PART(UAJammer_logicUpdate);
	UA_PART(UASalvo_logicUpdate);
	UA_PART(UATraffic_logicUpdate);
	UA_PART(UABaseHold_logicUpdate);
	UA_PART(UACivil_logicUpdate);
	s_mud = s_on && (s_forceRain >= 0.0f ? s_forceRain > 0.5f : rainAt(frame, MUD_DELAY));	// the ground gets wet a little later and dries a little later
	if (!s_on)
		return;

	// the sight of everybody has changed: look again, a part of the objects per frame
	const Phase phase = phaseAt(frame, LOGICFRAMES_PER_SECOND);
	const UnsignedInt passed = frame - phase.begins;
	if (phase.number > 0 && passed < RELOOK_FRAMES)
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if ((UnsignedInt)obj->getID() % RELOOK_FRAMES == passed)
				obj->handlePartitionCellMaintenance();
}

Int UAWeather_night()
{
	return s_night ? (Int)phaseAt(TheGameLogic->getFrame(), LOGICFRAMES_PER_SECOND).number : -1;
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
	const Real DUSK_SECONDS = 24.0f, RAIN_FADE_SECONDS = 10.0f;

	Bool s_captured = FALSE, s_wasNight = FALSE, s_wasRain = FALSE;
	Bool s_known = FALSE;		// s_lit is in use
	UnsignedInt s_lastFrame = 0;
	GlobalData::TerrainLighting s_dayGround[MAX_GLOBAL_LIGHTS], s_dayThings[MAX_GLOBAL_LIGHTS];

	Real seconds() { return (Real)TheGameLogic->getFrame() / LOGICFRAMES_PER_SECOND; }

	/// the day or night of this moment, in seconds
	struct Now { Int number; Real in, length; };
	Now now()
	{
		const Phase p = phaseAt(TheGameLogic->getFrame(), LOGICFRAMES_PER_SECOND);
		return { (Int)p.number, (Real)(TheGameLogic->getFrame() - p.begins) / LOGICFRAMES_PER_SECOND, (Real)p.length / LOGICFRAMES_PER_SECOND };
	}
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
		const Now p = now();
		const Int n = p.number;
		const Real in = p.in, phase = p.length, here = (n & 1) ? 1.0f : 0.0f;
		Real d = here;
		if (n > 0 && in < DUSK_SECONDS * 0.5f)
			d = (1.0f - here) + (here * 2.0f - 1.0f) * (0.5f + in / DUSK_SECONDS);
		else if (phase - in < DUSK_SECONDS * 0.5f)
			d = here + (1.0f - here * 2.0f) * (0.5f - (phase - in) / DUSK_SECONDS);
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
		const Now p = now();
		return p.in / p.length;
	}

	const Real SOUTH = -0.55f;	// the sun stands behind the camera: the walls the player sees are lit

	void sunAt( Real t, Coord3D *sun )
	{
		sun->set(Cos(PI * t), SOUTH, 0.55f + 0.80f * Sin(PI * t));
		sun->normalize();
	}

	/// the light comes from the sun of this moment; low light is warm, close to the change it is weak, so nobody sees the jump
	void moveSun( GlobalData::TerrainLighting *l, Real t, Real d )
	{
		Coord3D sun;
		sunAt(t, &sun);
		l->lightPos.x = -sun.x; l->lightPos.y = -sun.y; l->lightPos.z = -sun.z;
		const Real edge = min(t, 1.0f - t), weak = 0.45f + 0.55f * clamp01(edge / 0.035f), low = clamp01(1.0f - edge / 0.20f), warm = low * low * (1.0f - d);
		l->diffuse.red *= weak * (1.0f + 0.10f * warm);
		l->diffuse.green *= weak * (1.0f - 0.16f * warm);
		l->diffuse.blue *= weak * (1.0f - 0.42f * warm);
		// the moon rises where the sun did not set: while they change, the same light comes from the whole sky, and no slope turns dark or bright at once
		const Real sky = 1.0f - smooth01(edge / 0.030f), up = max(0.0f, -l->lightPos.z) * sky;
		l->ambient.red += l->diffuse.red * up; l->ambient.green += l->diffuse.green * up; l->ambient.blue += l->diffuse.blue * up;
		l->diffuse.red *= 1.0f - sky; l->diffuse.green *= 1.0f - sky; l->diffuse.blue *= 1.0f - sky;
	}

	/// the light that is laid into the ground, the trees and the roads
	struct Light
	{
		GlobalData::TerrainLighting ground[MAX_GLOBAL_LIGHTS], things[MAX_GLOBAL_LIGHTS];
		Real shadow, way;
	};
	Light s_lit, s_next;		// what lies in them now, and what is being made
	Bool s_making = FALSE;

	void lightOf( Real d, Real wet, Real t, Light *out )
	{
		// soft shadows from the moon, almost none in the rain
		out->shadow = (1.0f - 0.30f * d) * (1.0f - 0.85f * wet) * clamp01(min(t, 1.0f - t) / 0.035f);
		out->way = t;
		for (Int i = 0; i < MAX_GLOBAL_LIGHTS; ++i)
		{
			GlobalData::TerrainLighting &ground = out->ground[i], &things = out->things[i];
			ground = s_dayGround[i];
			things = s_dayThings[i];
			tint(&ground.ambient, 0.42f, 0.47f, 0.70f, d, wet);
			tint(&ground.diffuse, 0.25f, 0.31f, 0.50f, d, wet);
			tint(&things.ambient, 0.47f, 0.52f, 0.76f, d, wet);
			tint(&things.diffuse, 0.29f, 0.35f, 0.54f, d, wet);
			if (i == 0)
			{
				moveSun(&ground, t, d);
				moveSun(&things, t, d);
			}
		}
	}

	/// how bright level ground is in this light, as the ground buffer has it: 1 at most
	void levelOf( const Light& light, Real c[3] )
	{
		const RGBColor &a = light.ground[0].ambient;
		c[0] = a.red; c[1] = a.green; c[2] = a.blue;
		for (Int i = 0; i < min(TheGlobalData->m_numGlobalLights, (Int)MAX_GLOBAL_LIGHTS); ++i)
		{
			const Real up = clamp01(-light.ground[i].lightPos.z);
			const RGBColor &d = light.ground[i].diffuse;
			c[0] += up * d.red; c[1] += up * d.green; c[2] += up * d.blue;
		}
		for (Int k = 0; k < 3; ++k)
			c[k] = min(1.0f, max(0.02f, c[k]));
	}

	void useLight( const Light& light )
	{
		s_lit = light;
		s_shadow = light.shadow;
		s_making = FALSE;
		const TimeOfDay tod = TheGlobalData->m_timeOfDay;
		for (Int i = 0; i < MAX_GLOBAL_LIGHTS; ++i)
		{
			TheWritableGlobalData->m_terrainLighting[tod][i] = light.ground[i];
			TheWritableGlobalData->m_terrainObjectsLighting[tod][i] = light.things[i];
		}
		TheWritableGlobalData->setTimeOfDay(tod);
		TheDisplay->setTimeOfDay(tod);
	}

	Bool soundLog()
	{
		static const Bool s_test = getenv("UA_SELFTEST") != nullptr;
		return s_test;
	}

	/// a sound of the weather that runs as long as its weather does and gets louder and softer with it
	struct Ambience
	{
		const char *name;
		AudioHandle handle;
		Real level;		// the volume it was last given
		Int check;

		void set( Real power )
		{
			if (power < (handle ? 0.02f : 0.08f))
			{
				if (handle)
				{
					TheAudio->removeAudioEvent(handle);
					handle = 0;
					if (soundLog())
						fprintf(stderr, "[SELFTEST] sound %s off\n", name);
				}
				return;
			}
			const AudioEventInfo *info = TheAudio->findAudioEventInfo(name);
			if (!info)
				return;
			// a loud battle can take the channel away: then it starts again
			if (handle && ++check > 90)
			{
				check = 0;
				if (!TheAudio->isCurrentlyPlaying(handle))
					handle = 0;
			}
			const Real want = info->m_volume * min(1.0f, power);
			if (!handle)
			{
				TheAudio->setAudioEventVolumeOverride(name, want);
				level = want;
				check = 0;
				AudioEventRTS loop(name);
				handle = TheAudio->addAudioEvent(&loop);
				if (soundLog())
					fprintf(stderr, "[SELFTEST] sound %s on\n", name);
			}
			else if (fabs(want - level) > 0.004f)
			{
				level = want;
				TheAudio->setAudioEventVolumeOverride(name, want);
			}
		}
	};
	Ambience s_rainSound = { "UA_RainLoop", 0, 0.0f, 0 }, s_windSound = { "UA_WindLoop", 0, 0.0f, 0 };

	/// lightning: at most one in a dozen seconds; the seconds since the one of this dozen, below 0 = none yet or none at all
	Real strikeSince( Real t, UnsignedInt *hashed )
	{
		const Int k = (Int)(t / 12.0f);
		const UnsignedInt h = hash(GetGameLogicRandomSeed() + 29u, k);
		if (hashed)
			*hashed = h;
		return h % 100 < 55 ? t - k * 12.0f - 1.0f - (Real)((h >> 8) % 900) / 100.0f : -1.0f;
	}

	Int s_thundered = -1;	// the dozen of seconds whose thunder has been heard

	/// thunder comes a moment after its lightning
	void thunder()
	{
		const Real t = seconds();
		const Int k = (Int)(t / 12.0f);
		if (k == s_thundered)
			return;
		UnsignedInt h;
		const Real late = strikeSince(t, &h), delay = 0.6f + (Real)((h >> 16) % 120) / 100.0f;
		if (late < delay || late > delay + 0.5f)
			return;
		s_thundered = k;
		AudioEventRTS bang("UA_Thunder");
		if (TheAudio->findAudioEventInfo("UA_Thunder"))
			TheAudio->addAudioEvent(&bang);
		if (soundLog())
			fprintf(stderr, "[SELFTEST] thunder at %.1f s, %.1f s after the flash\n", t, late);
	}

	/// everything of the weather that is heard; all 0 = silence. Only this player hears it, the game knows nothing of it
	void weatherSounds( Real rain, Real cloudy, Bool lightning )
	{
		if (!TheAudio)
			return;
		s_rainSound.set(rain);
		s_windSound.set(max(rain, 0.6f * cloudy));		// the wind rises before the rain, as the sky closes
		if (lightning && rain > 0.6f)
			thunder();
	}

	const Image *picture( const char *name ) { return TheMappedImageCollection ? TheMappedImageCollection->findImageByName(name) : nullptr; }
}

void UAWeather_force( Bool night, Real value ) { (night ? s_forceNight : s_forceRain) = value; }

// ---- what burns is heard: strong fires, and embers when the flames die down. Only the nearest few, and one for wrecks that lie together
namespace
{
	struct Fire { UnsignedInt key, object; Coord3D at; Bool strong; Real distance; };
	struct FireSound { AudioHandle handle; Bool strong; UnsignedInt again; };
	std::vector<Fire> s_fires;
	std::map<UnsignedInt, FireSound> s_fireSounds;
}

void UAWeather_fire( UnsignedInt key, UnsignedInt object, const Coord3D &at, Bool strong )
{
	if (s_fires.size() < 256)
		s_fires.push_back({ key, object, at, strong, 0.0f });
}

void UAWeather_fireSounds()
{
	if (!TheAudio)
		return;
	const AudioEventInfo *info = TheAudio->findAudioEventInfo("UA_FireWreck");
	if (!s_on || !info || !TheAudio->findAudioEventInfo("UA_FireEmber"))
		s_fires.clear();
	const Coord3D ear = *TheAudio->getListenerPosition();
	for (Fire &f : s_fires)
	{
		Coord3D way = f.at;
		way.sub(ear);
		f.distance = way.length() * (s_fireSounds.count(f.key) ? 0.85f : 1.0f);		// what is heard already is not changed for a little less
	}
	std::sort(s_fires.begin(), s_fires.end(), [](const Fire &a, const Fire &b) { return a.distance < b.distance; });
	std::vector<const Fire *> heard;
	for (const Fire &f : s_fires)
	{
		if (heard.size() >= 4 || f.distance > info->m_maxDistance * 0.9f)
			break;
		Bool beside = FALSE;
		for (const Fire *h : heard)
			beside = beside || sqr(h->at.x - f.at.x) + sqr(h->at.y - f.at.y) < sqr(60.0f);
		if (!beside)
			heard.push_back(&f);
	}
	for (auto it = s_fireSounds.begin(); it != s_fireSounds.end(); )
	{
		Bool stays = FALSE;
		for (const Fire *h : heard)
			stays = stays || (h->key == it->first && h->strong == it->second.strong);
		if (stays)
		{
			++it;
			continue;
		}
		TheAudio->removeAudioEvent(it->second.handle);
		it = s_fireSounds.erase(it);
	}
	const UnsignedInt now = timeGetTime();
	for (const Fire *h : heard)
	{
		FireSound &sound = s_fireSounds.insert({ h->key, { 0, h->strong, now } }).first->second;
		if ((sound.handle && TheAudio->isCurrentlyPlaying(sound.handle)) || (Int)(now - sound.again) < 0)
			continue;
		AudioEventRTS event(h->strong ? "UA_FireWreck" : "UA_FireEmber");
		if (h->object)
			event.setObjectID((ObjectID)h->object);
		else
			event.setPosition(&h->at);
		sound.handle = TheAudio->addAudioEvent(&event);
		sound.again = now + 1000;
	}
	s_fires.clear();
}

void UAWeather_fireJet( UnsignedInt object )
{
	if (!s_on || !TheAudio || !TheAudio->findAudioEventInfo("UA_FireJet"))
		return;
	AudioEventRTS event("UA_FireJet", (ObjectID)object);
	TheAudio->addAudioEvent(&event);
}

/// Only what the player may know: the place has to be in sight of the own side. Nothing here touches the game or its random numbers.
void UAWeather_farBattle( const AudioEventRTS *event )
{
	static const char *const LOUD[] = { "Explosion", "TankDie", "CarDie", "BuildingDie", "MineExplosion", "UA_HitFpv", "StrategyCenter_ArtilleryRound",
		"InfernoCannon", "NukeCannon", "PaladinTank", "OverlordTank", "ScudStorm", "ScudLauncherWeapon", "SmerchRocket", "BM21Grad", "Burantino" };
	static UnsignedInt s_next = 0, s_dice = 1;
	if (!s_on || !TheAudio || !ThePartitionManager || !event->isPositionalAudio() || !event->getAudioEventInfo())
		return;
	const UnsignedInt now = timeGetTime();
	if (now < s_next && s_next - now < 60000)
		return;
	const char *name = event->getEventName().str();
	Bool loud = FALSE;
	for (const char *part : LOUD)
		loud = loud || strncmp(name, part, strlen(part)) == 0;
	const Coord3D *pos = loud ? const_cast<AudioEventRTS *>(event)->getCurrentPosition() : nullptr;
	const Player *me = rts::getObservedOrLocalPlayer();
	if (!pos || !me || !TheAudio->findAudioEventInfo("UA_FarBoom"))
		return;
	Coord3D way = *pos;
	const Coord3D ear = *TheAudio->getListenerPosition();
	way.sub(ear);
	const Real distance = way.length();
	if (distance <= event->getAudioEventInfo()->m_maxDistance || ThePartitionManager->getShroudStatusForPlayer(me->getPlayerIndex(), pos) != CELLSHROUD_CLEAR)
		return;
	way.scale(600.0f / distance);		// it comes from there, but close enough for the ear
	way.add(ear);
	AudioEventRTS boom("UA_FarBoom", &way);
	boom.setVolume(TheAudio->findAudioEventInfo("UA_FarBoom")->m_volume * max(0.45f, 1.0f - distance / 6000.0f));
	s_dice = s_dice * 1103515245u + 12345u;
	s_next = now + 1100 + (s_dice >> 16) % 2200;
	TheAudio->addAudioEvent(&boom);
}

Bool UAWeather_rainSounds() { return s_rainSound.handle && TheAudio->isCurrentlyPlaying(s_rainSound.handle); }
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

Bool UAWeather_sun( Coord3D *to )
{
	if (!UAWeather_active())
		return FALSE;
	sunAt(way(), to);
	return TRUE;
}

Bool UAWeather_between( Real c[3] )
{
	c[0] = c[1] = c[2] = 1.0f;
	if (!UAWeather_active() || !s_known || !UALook_on(UALOOK_SUN) || !TheGlobalData->m_enablePostProcessing)
		return FALSE;
	Light now;
	Real level[3], lit[3];
	lightOf(darkness(), rainPower(), way(), &now);
	levelOf(now, level);
	levelOf(s_lit, lit);
	for (Int k = 0; k < 3; ++k)
		c[k] = min(1.5f, max(0.67f, level[k] / lit[k]));
	return TRUE;
}

Real UAWeather_twilight()
{
	if (!UAWeather_active() || s_forceHour >= 0.0f)
		return 1.0f;
	const Now p = now();
	if (p.number == 0 && p.in < p.length * 0.5f)
		return 1.0f;
	return smooth01((min(p.in, p.length - p.in) - 0.5f) / 9.0f);
}

Real UAWeather_way() { return UAWeather_active() ? way() : 0.5f; }

void UAWeather_mood( UAMood *m )
{
	UAWeather_look(&m->night, &m->rain);
	m->fog = m->cloudy = m->gold = m->dusk = m->flash = 0.0f;
	if (!UAWeather_active() || !UALook_on(UALOOK_MOOD))
		return;
	const Now p = now();
	const Real t = seconds(), phase = p.length;
	const Int n = p.number;
	const Bool day = s_forceNight >= 0.0f ? s_forceNight < 0.5f : (n & 1) == 0;
	const Real at = way();		// 0..1 of this day or night

	// the sky closes before the rain and opens after it; some dry times are grey too
	for (Int slot = max(0, (Int)(t / RAIN_SLOT_SECONDS) - 1), last = slot + 2; slot <= last; ++slot)
	{
		Int from, to;
		Real k = 0.0f;
		if (rainOf(slot, &from, &to))
			k = min(clamp01((t - from + 40.0f) / 35.0f), clamp01((to + 32.0f - t) / 32.0f));
		else if (slot > 0 && hash(GetGameLogicRandomSeed() + 7u, slot) % 100 < 30)
			k = 0.85f * min(clamp01((t - slot * RAIN_SLOT_SECONDS) / 31.0f), clamp01(((slot + 1) * RAIN_SLOT_SECONDS - t) / 31.0f));
		m->cloudy = max(m->cloudy, smooth01(k));
	}
	if (day)
	{
		m->gold = max(smooth01((at - 0.62f) / 0.20f), 0.7f * smooth01(1.0f - at / 0.12f));
		m->dusk = smooth01((at - 0.88f) / 0.10f);
	}
	else if (s_forceNight < 0.0f)
	{
		// the evening goes on into the first dark, the morning begins in the last
		const Real in = at * phase, left = phase - in;
		m->dusk = smooth01(1.0f - in / 14.0f);
		m->gold = max(m->dusk, 0.7f * smooth01(1.0f - left / 14.0f));
	}
	m->gold *= 1.0f - 0.85f * m->cloudy;
	m->dusk *= 1.0f - 0.85f * m->cloudy;
	// fog comes in the last minute of some nights and goes when the sun is up; never at the start of a match
	{
		const Int morning = (n + 1) / 2;		// night n = 1 leads to morning 1
		const Real since = t - (FIRST_DAY_SECONDS + (morning * 2 - 1) * PHASE_SECONDS);
		if (morning > 0 && hash(GetGameLogicRandomSeed() + 13u, morning) % 100 < 65)
			m->fog = smooth01((since + 45.0f) / 40.0f) * smooth01((100.0f - since) / 45.0f) * (1.0f - m->rain);
	}
	// lightning: two soft beats
	if (m->rain > 0.6f)
	{
		const Real late = strikeSince(t, nullptr);
		if (late > 0.0f && late < 1.5f)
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
		weatherSounds(0.0f, 0.0f, FALSE);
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
		s_known = FALSE;
		s_wasNight = s_night;
		s_wasRain = rainPower() > 0.0f;
		s_thundered = -1;
		UALights_forget();
	}
	s_lastFrame = frame;

	const Real d = darkness(), rain = rainPower();
	// The light changes all the time. The ground, the trees and the roads carry it in their buffers, and to fill those takes long: it is done
	// anew when it is off by a hardly visible part, in small steps, and the shaders add the rest in every picture (UAWeather_between).
	Light now;
	lightOf(d, rain, way(), &now);
	Real off[3];
	const Bool shaders = UAWeather_between(off);
	Real level[3], lit[3], worst = 1.0f;
	if (s_known)
	{
		levelOf(now, level);
		levelOf(s_lit, lit);
		for (Int k = 0; k < 3; ++k)
			worst = max(worst, max(level[k] / lit[k], lit[k] / level[k]));
	}
	static const Bool s_test = getenv("UA_SELFTEST") != nullptr;
	if (!s_known || worst > 1.35f)
	{
		s_known = TRUE;
		TheDisplay->uaPrepareLight(nullptr);
		useLight(now);
		if (s_test)
			fprintf(stderr, "[SELFTEST] new light at once\n");
	}
	else if (s_making)
	{
		if (TheDisplay->uaPrepareLight(s_next.ground))
		{
			const UnsignedInt began = timeGetTime();
			useLight(s_next);
			if (s_test)
				fprintf(stderr, "[SELFTEST] new light in %u ms, step %.3f\n", timeGetTime() - began, worst);
		}
	}
	else if (worst > (shaders ? 1.015f : 1.05f) || fabs(now.way - s_lit.way) > 1.0f / SUN_STEPS)
	{
		s_next = now;
		s_making = TRUE;
		TheDisplay->uaPrepareLight(s_next.ground);
	}
	if (s_night != s_wasNight)
	{
		s_wasNight = s_night;
		UAFeed_say(UAFEED_SKY, s_night, UnicodeString(s_night ? UA_T(L"\u041d\u0430\u0441\u0442\u0430\u043b\u0430 \u043d\u0456\u0447: \u0443\u0441\u0456 \u0431\u0430\u0447\u0430\u0442\u044c \u043d\u0430 30% \u0431\u043b\u0438\u0436\u0447\u0435", L"Night has fallen: everyone sees 30% less far") : UA_T(L"\u0421\u0432\u0456\u0442\u0430\u0454: \u0432\u0438\u0434\u043d\u043e \u044f\u043a \u0443\u0434\u0435\u043d\u044c", L"Dawn: full daylight sight")));
		if (s_night)
			UAFeed_voice("UA_Rz_night");
	}
	if ((rain > 0.0f) != s_wasRain)
	{
		s_wasRain = rain > 0.0f;
		UAFeed_say(UAFEED_SKY, FALSE, UnicodeString(s_wasRain ? UA_T(L"\u041f\u043e\u0447\u0430\u0432\u0441\u044f \u0434\u043e\u0449: \u0442\u0435\u0445\u043d\u0456\u043a\u0430 \u0432'\u044f\u0437\u043d\u0435 \u0432 \u0431\u043e\u043b\u043e\u0442\u0456", L"Rain has started: vehicles bog down in the mud") : UA_T(L"\u0414\u043e\u0449 \u0437\u0430\u043a\u0456\u043d\u0447\u0438\u0432\u0441\u044f", L"The rain has stopped")));
	}
	UAMood mood;
	UAWeather_mood(&mood);
	weatherSounds(rain, mood.cloudy, UALook_on(UALOOK_MOOD));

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

Int UAWeather_sign( Int *next, Int *left )
{
	if (!UAWeather_active() || !s_captured)
		return -1;
	UAMood mood;
	UAWeather_mood(&mood);
	const Now p = now();
	const Bool night = s_forceNight >= 0.0f ? s_forceNight > 0.5f : nightAt(TheGameLogic->getFrame());
	*next = night ? UASIGN_SUN : UASIGN_MOON;
	*left = max(0, (Int)(p.length - p.in + 0.999f));
	// a rain that begins or ends before that
	const Int t = (Int)seconds();
	Int from, to;
	for (Int slot = t / RAIN_SLOT_SECONDS; slot <= t / RAIN_SLOT_SECONDS + 1; ++slot)
	{
		if (!rainOf(slot, &from, &to) || t >= to)
			continue;
		if (t < from && from - t < *left)
		{
			*next = UASIGN_RAIN;
			*left = from - t;
		}
		else if (t >= from && to - t < *left)
		{
			*next = night ? UASIGN_MOON : UASIGN_SUN;
			*left = to - t;
		}
		break;
	}
	if (mood.rain > 0.5f)
		return UASIGN_STORM;		// every rain of ours has thunder
	if (mood.rain > 0.05f)
		return UASIGN_RAIN;
	if (mood.fog > 0.35f)
		return UASIGN_MIST;
	if (mood.cloudy > 0.55f)
		return UASIGN_CLOUD;
	if (night)
		return UASIGN_MOON;
	return mood.dusk > 0.3f ? UASIGN_DUSK : UASIGN_SUN;
}

void UAWeather_drawSky( const IRegion2D& r )
{
	if (!s_captured)
		return;
	const Image *day = picture("UA_SkyDay"), *night = picture("UA_SkyNight"), *wet = picture("UA_SkyRain");
	const Image *sun = picture("UA_Sun"), *moon = picture("UA_Moon");
	if (!day || !night || !wet || !sun || !moon)
		return;
	const Real d = darkness(), rain = rainPower();
	const Int w = r.hi.x - r.lo.x, h = r.hi.y - r.lo.y;
	IRegion2D clip = r;
	TheDisplay->setClipRegion(&clip);
	TheDisplay->enableClipping(TRUE);
	TheDisplay->drawImage(day, r.lo.x, r.lo.y, r.hi.x, r.hi.y);
	if (d > 0.0f)
		TheDisplay->drawImage(night, r.lo.x, r.lo.y, r.hi.x, r.hi.y, GameMakeColor(255, 255, 255, (Int)(255 * d)));
	// sun and moon cross the window in the minutes they have
	const Now p = now();
	const Real way = 1.0f - p.in / p.length;	// east is on the right
	// the sign under the clock says it clearly, here it only passes by behind the numbers
	const Int side = h * 44 / 100, x = r.lo.x + (Int)(w * (0.04f + 0.92f * way)) - side / 2, y = r.lo.y + (Int)(h * (0.09f + 0.32f * (2.0f * way - 1.0f) * (2.0f * way - 1.0f)));
	TheDisplay->drawImage(nightAt(TheGameLogic->getFrame()) ? moon : sun, x, y, x + side, y + side);
	if (rain > 0.0f)
		TheDisplay->drawImage(wet, r.lo.x, r.lo.y, r.hi.x, r.hi.y, GameMakeColor(255, 255, 255, (Int)(255 * rain)));
	TheDisplay->drawFillRect(r.lo.x, r.lo.y, w, h, GameMakeColor(8, 11, 14, 96));
	TheDisplay->enableClipping(FALSE);

	const Int left = max(0, (Int)p.length - (Int)p.in);
	UnicodeString hint;
	hint.format(s_night ? UA_T(L"\u041d\u0456\u0447: \u0443\u0441\u0456 \u0431\u0430\u0447\u0430\u0442\u044c \u043d\u0430 30%% \u0431\u043b\u0438\u0436\u0447\u0435, \u043a\u0440\u0456\u043c \u0434\u0440\u043e\u043d\u0430 \u0437 \u0442\u0435\u043f\u043b\u043e\u0432\u0456\u0437\u043e\u0440\u043e\u043c\n\u0414\u043e \u0440\u0430\u043d\u043a\u0443 %d:%02d", L"Night: everyone sees 30%% less far, except the drone with a thermal camera\nDawn in %d:%02d") : UA_T(L"\u0414\u0435\u043d\u044c: \u0432\u0438\u0434\u043d\u043e \u043d\u0430 \u043f\u043e\u0432\u043d\u0443\n\u0414\u043e \u043d\u043e\u0447\u0456 %d:%02d", L"Day: full sight\nNightfall in %d:%02d"), left / 60, left % 60);
	if (rain > 0.0f || s_mud)
		hint.concat(UA_T(L"\n\u0414\u043e\u0449: \u043d\u0430 \u0491\u0440\u0443\u043d\u0442\u0456 \u0433\u0443\u0441\u0435\u043d\u0438\u0446\u0456 \u043f\u043e\u0432\u0456\u043b\u044c\u043d\u0456\u0448\u0456 \u043d\u0430 30%, \u043a\u043e\u043b\u0435\u0441\u0430 \u043d\u0430 20% \u0456 \u0431\u0443\u043a\u0441\u0443\u044e\u0442\u044c, \u043d\u0430 \u0434\u043e\u0440\u043e\u0433\u0430\u0445 \u043d\u0456; \u043f\u0456\u0445\u043e\u0442\u0430 \u043d\u0430 10%", L"\nRain: on soil tracks are 30% slower, wheels 20% slower and slipping, roads are fine; infantry 10% slower"));
	UAHud_hint(r, hint);
}

//-------------------------------------------------------------------------------------------------
namespace
{
	Int s_look[UALOOK_COUNT] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
}

const char *UALook_name( Int what )
{
	static const char *NAMES[UALOOK_COUNT] = { "UACornerShadows", "UAGlow", "UASun", "UAAir", "UAPuddles", "UAGround", "UAShadows", "UAMood", "UAGrain", "UAReflections", "UACull", "UAFire", "UAWreckSmoke" };
	return NAMES[what];
}

Bool UALook_on( Int what )
{
	if (s_look[what] < 0)
	{
		OptionPreferences prefs;
		for (Int i = 0; i < UALOOK_COUNT; ++i)
		{
			// a slow computer starts without the heavy new part; Options.ini can still ask for it, and for the film grain
			const Bool strong = i != UALOOK_GRAIN && (i < UALOOK_BOXES || i == UALOOK_CULL || !TheGameLODManager || TheGameLODManager->getStaticLODLevel() >= STATIC_GAME_LOD_HIGH);
			s_look[i] = prefs.getBool(UALook_name(i), strong) ? 1 : 0;
		}
	}
	return s_look[what] != 0;
}

static Real s_deep = -1.0f, s_hull = -1.0f;

static Real percent( const char *name )
{
	OptionPreferences prefs;
	return min(100, max(0, prefs.getInt(name, 100))) / 100.0f;
}

Real UALook_deep()
{
	if (s_deep < 0.0f)
		s_deep = percent("UAShadowDepth");
	return s_deep;
}

Real UALook_hull()
{
	if (s_hull < 0.0f)
		s_hull = percent("UAHullColour");
	return s_hull;
}

void UALook_setHull( Real value )
{
	s_hull = min(1.0f, max(0.0f, value));
}

void UALook_setDeep( Real value )
{
	s_deep = min(1.0f, max(0.0f, value));
}

void UALook_set( Int what, Bool on )
{
	s_look[what] = on ? 1 : 0;
}
