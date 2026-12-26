// UA build: music on the Rubizh map that follows the match. Half a dozen times a minute at most it goes from calm to tension, to battle and back,
// always on a bar of the track that plays. Tension and battle of one colour have the same tempo and key, so they change into each other
// like two parts of one piece. Everything here is read from what this player sees anyway and is only heard: no rule, no random number of the match.
// The tracks: tools/sounds/make_music.py, their names: Data/INI/Music/UA_MusicOwn.ini. Without them the music of the map goes on as before.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAMusic.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"

namespace
{
	enum Mood { CALM, TENSE, BATTLE, MOODS };
	enum { COLOURS = 3 };
	UnsignedInt frames( Real seconds ) { return (UnsignedInt)(seconds * LOGICFRAMES_PER_SECOND); }
	const Real LOOK_SECONDS = 0.5f, JUST_NOW_SECONDS = 2.0f;

	/// tempo and length as make_music.py makes them: bars of four beats, then the last chord dies away
	struct Track { Real bpm; Int bars; Real tail; };
	const Track TRACKS[MOODS][COLOURS] = {
		{ { 84.0f, 56, 5.0f }, { 92.0f, 64, 5.0f }, { 76.0f, 56, 5.0f } },
		{ { 128.0f, 64, 4.0f }, { 142.0f, 64, 4.0f }, { 104.0f, 48, 4.0f } },
		{ { 128.0f, 80, 4.0f }, { 142.0f, 88, 4.0f }, { 104.0f, 64, 4.0f } } };
	const char *const NAMES[MOODS] = { "Calm", "Tense", "Battle" };

	// how much is going on, 0..1: where a mood begins, where it ends and how long it must have been so
	const Real TENSE_FROM = 0.14f, TENSE_TO = 0.06f, BATTLE_FROM = 0.52f, BATTLE_TO = 0.27f;
	const Real RISE_SECONDS = 2.5f, FALL_SECONDS = 7.0f;
	const Int STAY_SECONDS[MOODS] = { 10, 8, 24 };
	const Real NEAR_VIEW = 700.0f;

	Bool s_on = FALSE, s_over = FALSE, s_streak = FALSE;
	Mood s_mood = CALM;
	Int s_colour = 0, s_turn = 0, s_calms = 0, s_forced = -1;
	Real s_heat = 0.0f;
	UnsignedInt s_looked = 0, s_since = 0, s_tried = 0, s_unduck = 0;
	AsciiString s_track;
	const char *s_after = "";		// what is heard under the picture of the end

	Bool onOurMap() { return UAHud_on() && TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() && TheAudio && ThePlayerList; }

	AsciiString trackName( Mood mood, Int colour )
	{
		AsciiString name;
		name.format("UA_Music%s%d", NAMES[mood], colour + 1);
		return name;
	}

	Bool exists( const AsciiString& track ) { return TheAudio->findAudioEventInfo(track) != nullptr; }

	Real barSeconds( const Track& t ) { return 240.0f / t.bpm; }
	Real passSeconds( const Track& t ) { return t.bars * barSeconds(t) + t.tail; }

	const char *armyOf( const Player *p ) { return p && p->getPlayerTemplate() ? p->getPlayerTemplate()->getName().str() : ""; }
	Bool isUkraine( const Player *p ) { return strcmp(armyOf(p), "FactionGLAToxinGeneral") == 0; }

	/// 0 guitars, 1 choir and big drums, 2 dulcimer and lute
	Int ownColour()
	{
		const char *army = armyOf(ThePlayerList->getLocalPlayer());
		if (strcmp(army, "FactionGLAToxinGeneral") == 0 || strcmp(army, "FactionGLADemolitionGeneral") == 0)
			return 2;
		return strncmp(army, "FactionChina", 12) == 0 ? 1 : 0;
	}

	/// what this player is living through right now: own machines that shoot or are hit, those of friends a little, the endless waves of the front hardly
	Real look( UnsignedInt now )
	{
		const Player *me = ThePlayerList->getLocalPlayer();
		const Int mine = UAHud_side(me);
		const Coord3D eye = TheTacticalView ? TheTacticalView->getPosition() : Coord3D();
		const UnsignedInt JUST_NOW = frames(JUST_NOW_SECONDS);
		Real sum = 0.0f;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			const UnsignedInt shot = obj->getLastShotFiredFrame();
			const BodyModuleInterface *body = obj->getBodyModule();
			const UnsignedInt *hit = body ? body->getLastDamageTimestamp() : nullptr;
			const Bool shoots = shot != 0 && shot <= now && now - shot < JUST_NOW, suffers = hit && *hit != 0 && *hit <= now && now - *hit < JUST_NOW;
			if (!shoots && !suffers)
				continue;
			const Player *owner = obj->getControllingPlayer();
			if (mine != 0 && UAHud_sideOfObject(obj) != mine)
				continue;
			Real weight = owner == me ? 1.0f : owner && owner->getPlayerTemplate() && UAHud_side(owner) != 0 ? 0.3f : 0.12f;
			if (suffers && obj->isKindOf(KINDOF_STRUCTURE))
				weight *= 2.0f;
			const Coord3D *at = obj->getPosition();
			const Real dx = at->x - eye.x, dy = at->y - eye.y;
			if (dx * dx + dy * dy > NEAR_VIEW * NEAR_VIEW)
				weight *= 0.4f;
			sum += weight;
		}
		return 1.0f - expf(-sum / 5.0f);
	}

	void play( const AsciiString& track, Real grid, Real late, Real fadeOut, Real fadeIn, Real from, Real once, Real skip = 0.0f )
	{
		UAMusicStep step = { track, grid, late, fadeOut, fadeIn, from, once, skip };
		if (TheAudio->uaMusicTo(step))
			s_track = track;
		if (UASelfTest_on())
			fprintf(stderr, "[SELFTEST] MOOD frame %u heat %.2f track %s grid %.2f\n", TheGameLogic->getFrame(), s_heat, track.str(), grid);
	}

	/// there is only one second track of a mood in a row; the colour of the army comes back again and again
	Int colourNow() { return s_turn % 2 == 0 ? s_colour : (s_colour + 1 + (s_turn / 2) % 2) % COLOURS; }

	void change( Mood to, UnsignedInt now )
	{
		const Track& old = TRACKS[s_mood][colourNow()];
		const Real bar = barSeconds(old);
		if (to == CALM)
			s_turn = ++s_calms;		// not always the same beginning
		else if (s_mood == CALM)
			s_turn = 0;
		const AsciiString next = trackName(to, colourNow());
		if (to > s_mood)
			// a battle track calls to arms for eight bars first; when the tension has done that already, it begins with the drums
			play(next, bar, 0.0f, s_mood == CALM ? bar : 0.35f, 0.0f, 0.0f, 0.0f, s_mood == TENSE ? 8.0f * barSeconds(TRACKS[to][colourNow()]) : 0.0f);
		else if (to == TENSE)
			play(next, 4.0f * bar, 0.0f, 2.0f * bar, bar, 0.3f, 0.0f);
		else
			play(next, 2.0f * bar, 0.8f * bar, 2.0f * bar, 2.0f, 0.0f, 0.0f);
		s_mood = to;
		s_since = now;
	}

	void begin( UnsignedInt now )
	{
		s_on = TRUE;
		s_colour = ownColour();
		s_turn = s_calms = 0;
		s_mood = CALM;
		s_heat = 0.0f;
		s_since = now;
	}
}

void UAMusic_reset()
{
	if (s_unduck != 0 && TheAudio)
		TheAudio->uaMusicDuck(1.0f, 0.1f);
	s_on = s_over = s_streak = FALSE;
	s_looked = s_since = s_tried = s_unduck = 0;
	s_track.clear();
}

void UAMusic_force( Int mood ) { s_forced = mood; }

/// The picture of the end stands as long as the player looks at it: a quiet piece grows out of the last chord and goes round.
/// Only the clock of the sound counts here, the match may stand still.
static void afterwards()
{
	const Real FROM = 8.0f, AT = 12.0f, PASS = 48.0f, TAIL = 5.0f;
	if (!exists(s_after))
		return;
	const Real at = TheAudio->uaMusicTime(s_track);
	if (at < 0.0f && !TheAudio->isMusicPlaying())
		play(s_after, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f);
	else if (s_track != s_after)
	{
		if (at >= FROM)
			play(s_after, AT, 0.0f, 3.0f, 3.0f, 0.0f, 0.0f);
	}
	else if (at >= PASS - 1.0f)
		play(s_after, at < PASS - 0.3f ? PASS : 0.0f, 0.0f, TAIL, 0.0f, 0.0f, 0.0f);
}

void UAMusic_update()
{
	if (!onOurMap())
		return;
	if (s_over)
	{
		afterwards();
		return;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < frames(LOOK_SECONDS) || (s_on && now >= s_looked && now - s_looked < frames(LOOK_SECONDS)))
		return;
	if (!s_on && !exists(trackName(BATTLE, 0)))
		return;
	const Real seconds = s_on ? min((now - s_looked) / (Real)LOGICFRAMES_PER_SECOND, 2.0f) : 0.0f;
	s_looked = now;
	if (!s_on)
		begin(now);
	if (s_unduck != 0 && now >= s_unduck)
	{
		TheAudio->uaMusicDuck(1.0f, 1.2f);
		s_unduck = 0;
	}

	const Real seen = look(now);
	s_heat += (seen - s_heat) * (1.0f - expf(-seconds / (seen > s_heat ? RISE_SECONDS : FALL_SECONDS)));

	// something else plays: the music of the load screen, a script, or nothing because the music has just been switched on
	const Real at = TheAudio->uaMusicTime(s_track);
	if (s_track.isEmpty() || at < 0.0f)
	{
		if (s_tried == 0 || now - s_tried >= frames(2.0f))
		{
			s_tried = now;
			play(trackName(s_mood, colourNow()), 0.0f, TheAudio->isMusicPlaying() ? 1.5f : 0.0f, 2.5f, 2.0f, 0.0f, 0.0f);
		}
		return;
	}

	Mood to = s_mood;
	if (s_forced >= CALM && s_forced < MOODS)
		to = (Mood)s_forced;
	else if (s_heat >= BATTLE_FROM)
		to = BATTLE;
	else if (s_heat >= TENSE_FROM && s_mood == CALM)
		to = TENSE;
	else if (s_mood == BATTLE && s_heat <= BATTLE_TO)
		to = TENSE;
	else if (s_mood == TENSE && s_heat <= TENSE_TO)
		to = CALM;
	// upwards at once, except from a calm that has just begun; downwards only after some time
	const UnsignedInt stayed = now - s_since;
	if (to != s_mood && (s_forced >= 0 || stayed >= frames((Real)STAY_SECONDS[s_mood]) || (to == BATTLE && s_heat > 0.7f)))
	{
		change(to, now);
		return;
	}

	// the end of the track: another one of the same mood
	const Track& t = TRACKS[s_mood][colourNow()];
	const Real pass = passSeconds(t);
	if (at >= pass - 1.0f)
	{
		++s_turn;
		play(trackName(s_mood, colourNow()), at < pass - 0.2f ? pass : 0.0f, 0.0f, 0.1f, 0.0f, 0.0f, 0.0f);
	}
}

Bool UAMusic_leads() { return TheAudio && onOurMap() && exists(trackName(BATTLE, 0)); }

Bool UAMusic_finale( const AsciiString& speech )
{
	const char *who = speech.str();
	if (!onOurMap() || strlen(who) < 13 || !exists("UA_MusicWin"))
		return FALSE;
	const Player *me = ThePlayerList->getLocalPlayer();
	const Int loser = who[12] == 'w' || who[12] == 'W' ? 1 : 2, mine = UAHud_side(me);
	const Bool lost = mine == loser;
	// the words come first, so the music begins softly under them. Ukraine has won: a few bars of the arkan at the end
	play(lost ? "UA_MusicLose" : isUkraine(me) && exists("UA_MusicWinArkan") ? "UA_MusicWinArkan" : "UA_MusicWin", 0.0f, 0.0f, 0.3f, 3.0f, 0.3f, 15.0f);
	s_after = lost ? "UA_MusicAfterLose" : "UA_MusicAfterWin";
	s_over = TRUE;
	return TheAudio->uaMusicTime(s_track) >= 0.0f;
}

void UAMusic_streak()
{
	if (!onOurMap() || !s_on || s_over || s_streak || !isUkraine(ThePlayerList->getLocalPlayer()))
		return;
	AudioEventRTS arkan("UA_ArkanStreak");
	if (!TheAudio->isValidAudioEvent(&arkan))
		return;
	s_streak = TRUE;		// once in a match, else it is no surprise
	TheAudio->uaMusicDuck(0.18f, 0.3f);
	s_unduck = TheGameLogic->getFrame() + frames(5.0f);
	arkan.setPlayerIndex(ThePlayerList->getLocalPlayer()->getPlayerIndex());
	TheAudio->addAudioEvent(&arkan);
	if (UASelfTest_on())
		fprintf(stderr, "[SELFTEST] ARKAN frame %u\n", TheGameLogic->getFrame());
}
