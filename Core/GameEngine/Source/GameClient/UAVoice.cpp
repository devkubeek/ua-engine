// UA build: every army of Rubizh speaks its own language. The rules give one voice event to units of several armies (an American, a NATO and an
// Israeli soldier all ask for RangerVoiceSelect), so the voice is chosen here, by the owner of the unit, the kind of the unit and what it does:
// UA_Vo_<army>_<inf|veh|air|eng|spec>_<select|move|attack|create>, made by tools/voices/make_voice_events.py. An event that is not there changes nothing.
// Only what is heard: the game knows nothing of it.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <map>

#include "Common/AudioEventInfo.h"
#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/Player.h"
#include "Common/PlayerTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAVoice.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"

namespace
{
	struct Army { const char *faction, *code; };
	const Army ARMIES[] = { { "FactionAmerica", "us" }, { "FactionAmericaAirForceGeneral", "nato" }, { "FactionAmericaSuperWeaponGeneral", "il" }, { "FactionChina", "cn" },
		{ "FactionChinaTankGeneral", "ru" }, { "FactionGLADemolitionGeneral", "ir" }, { "FactionChinaNukeGeneral", "kp" }, { "FactionGLAToxinGeneral", "ua" } };

	/// the end of the name of an event -> what is being done; the first one that fits
	struct Deed { const char *part, *what; };
	const Deed DEEDS[] = { { "die", nullptr }, { "falling", nullptr }, { "eject", nullptr }, { "upgrade", nullptr }, { "ping", nullptr }, { "cashcomplete", nullptr },
		{ "create", "create" }, { "mode", "select" }, { "select", "select" }, { "complete", "select" }, { "finished", "select" }, { "buildnot", "select" }, { "nobuild", "select" }, { "cantbuild", "select" },
		{ "depleted", "select" }, { "stolen", "select" }, { "lowfuel", "select" }, { "click", "select" },
		{ "attack", "attack" }, { "build", "attack" }, { "repair", "attack" }, { "clearmine", "attack" }, { "subdue", "attack" }, { "hack", "attack" }, { "plant", "attack" }, { "crush", "attack" }, { "launch", "attack" },
		{ "melee", "attack" }, { "rocket", "attack" }, { "firestorm", "attack" }, { "rapid", "attack" }, { "paint", "attack" }, { "detox", "attack" }, { "disguise", "attack" }, { "tnt", "attack" }, { "boobytrap", "attack" },
		{ "", "move" } };

	std::map<AsciiString, Int> s_said;		// which line of an event was the last one

	const char *codeOf( const Player *p )
	{
		if (p && p->getPlayerTemplate())
			for (const Army& a : ARMIES)
				if (p->getPlayerTemplate()->getName() == a.faction)
					return a.code;
		return nullptr;
	}

	const char *roleOf( const Object *obj )
	{
		if (obj->isKindOf(KINDOF_DOZER) || obj->isKindOf(KINDOF_STRUCTURE))
			return "eng";
		if (obj->isKindOf(KINDOF_DRONE))
			return "inf";		// its operator
		if (obj->isKindOf(KINDOF_HERO))
			return "spec";
		if (obj->isKindOf(KINDOF_INFANTRY))
			return "inf";
		if (obj->isKindOf(KINDOF_AIRCRAFT))
			return "air";
		return obj->isKindOf(KINDOF_VEHICLE) ? "veh" : nullptr;
	}

	const char *deedOf( const char *name )
	{
		for (const Deed& d : DEEDS)
			if (strstr(name, d.part))
				return d.what;
		return nullptr;
	}

	/// the voices of Ukraine have been there for longer and have names of their own
	void ukrainian( const char *role, const char *what, AsciiString *name )
	{
		const char *who = strcmp(role, "veh") == 0 ? "Tank" : strcmp(role, "air") == 0 ? "Jet" : strcmp(role, "eng") == 0 ? "Dozer" : "Sol";
		if (strcmp(role, "eng") == 0 && strcmp(what, "attack") == 0)
			what = "Build";
		name->format("UA_%s%c%s", who, toupper(what[0]), what + 1);
	}
}

Bool UAVoice_own( const AudioEventRTS *asked, AudioEventRTS *own )
{
	if (!UAHud_on() || !TheGameLogic || !TheGameLogic->isInGame() || !TheAudio)
		return FALSE;
	AsciiString low = asked->getEventName();
	low.toLower();
	const char *name = low.str();
	const Bool ours = strncmp(name, "ua_", 3) == 0;
	const char *voice = strstr(name, "voice");
	if (strncmp(name, "ua_vo_", 6) == 0 || (!ours && !voice))
		return FALSE;
	const AudioEventInfo *info = TheAudio->findAudioEventInfo(asked->getEventName());
	if (ours && (!info || !BitIsSet(info->m_type, ST_VOICE)))
		return FALSE;		// a sound
	if (!ours && info && !info->m_sounds.empty() && strncmp(info->m_sounds[0].str(), "ua_", 3) == 0)
		return FALSE;		// it has a sound of ours already: cries, signals

	AudioEventRTS who = *asked;		// its getters are not const
	const Object *obj = TheGameLogic->findObjectByID(who.getObjectID());
	if (!obj && who.getDrawableID() != INVALID_DRAWABLE_ID && TheGameClient)
	{
		const Drawable *draw = TheGameClient->findDrawableByID(who.getDrawableID());
		obj = draw ? draw->getObject() : nullptr;
	}
	const char *army = obj ? codeOf(obj->getControllingPlayer()) : nullptr, *role = obj ? roleOf(obj) : nullptr;
	const char *what = deedOf(ours ? name + 3 : voice + 5);
	if (!army || !role || !what || (ours && strcmp(army, "ua") == 0))
		return FALSE;

	AsciiString instead;
	if (strcmp(army, "ua") == 0)
		ukrainian(role, what, &instead);
	else
		instead.format("UA_Vo_%s_%s_%s", army, role, what);
	if (!TheAudio->findAudioEventInfo(instead))
		return FALSE;
	*own = *asked;
	own->setEventName(instead);
	own->setAudioEventInfo(nullptr);
	const auto last = s_said.find(instead);
	own->setPlayingAudioIndex(last == s_said.end() ? -1 : last->second);
	return TRUE;
}

void UAVoice_said( const AudioEventRTS *own )
{
	s_said[own->getEventName()] = own->getPlayingAudioIndex();
}
