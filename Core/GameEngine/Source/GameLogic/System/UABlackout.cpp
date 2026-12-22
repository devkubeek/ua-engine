// UA build, Rubizh map: «Нічне маскування». One use per night for the whole side. See UABlackout.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAWeather.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/UABlackout.h"

namespace
{
	enum { SECONDS = 20, MISS_PERCENT = 50, BOT_HURT = 3 };
	const UnsignedInt BOT_LOOK = 2 * LOGICFRAMES_PER_SECOND, BOT_RECENT = 3 * LOGICFRAMES_PER_SECOND;

	// the bases of UA Rubizh 2 (mapgen/base_layout.py), the East one is the mirror of the West one
	const Real MAP_SIDE = 4600.0f, BASE_Y = 2234.0f, BASE_RX = 975.0f, BASE_RY = 1008.0f;

	UnsignedInt s_until[3] = {};
	struct Fort { Coord3D pos; Int side; };
	std::vector<Fort> s_forts;				///< trenches and checkpoints of the lanes: they go dark together with the base
	const Real FORT_REACH = 140.0f;
	const UnsignedInt FORT_LOOK = LOGICFRAMES_PER_SECOND;

	void lookForForts()
	{
		s_forts.clear();
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!obj->isKindOf(KINDOF_STRUCTURE) || obj->isEffectivelyDead())
				continue;
			const char *name = obj->getTemplate()->getName().str();
			if (strncmp(name, "UA_RubizhFort", 13) != 0 && strncmp(name, "UA_RubizhGateFort", 17) != 0 && strcmp(name, "UA_RubizhPost") != 0)
				continue;
			Fort f;
			f.pos = *obj->getPosition();
			f.side = UAHud_sideOfObject(obj);
			if (f.side != 0)
				s_forts.push_back(f);
		}
	}

	Int s_night[3] = { -1, -1, -1 };		///< the night in which the side used it
}

Bool UABlackout_isPower( const SpecialPowerTemplate *power )
{
	return power && power->getName() == "SpecialPowerUABlackout";
}

Bool UABlackout_isDark( Int side )
{
	return side >= 1 && side <= 2 && TheGameLogic && TheGameLogic->getFrame() < s_until[side];
}

Int UABlackout_baseAt( const Coord3D *pos )
{
	const Bool west = pos->x < MAP_SIDE * 0.5f;
	const Real x = (west ? pos->x : MAP_SIDE - pos->x) / BASE_RX, y = ((west ? pos->y : MAP_SIDE - pos->y) - BASE_Y) / BASE_RY;
	if (x * x + y * y < 1.0f)
		return west ? 1 : 2;
	for (const Fort& f : s_forts)
		if ((f.pos.x - pos->x) * (f.pos.x - pos->x) + (f.pos.y - pos->y) * (f.pos.y - pos->y) < FORT_REACH * FORT_REACH)
			return f.side;
	return 0;
}

UABlackoutState UABlackout_state( const Player *player )
{
	const Int side = UAHud_side(player);
	if (side == 0)
		return UABLACKOUT_NONE;
	if (UABlackout_isDark(side))
		return UABLACKOUT_ON;
	const Int night = UAWeather_night();
	if (night < 0)
		return UABLACKOUT_DAY;
	return s_night[side] == night ? UABLACKOUT_USED : UABLACKOUT_READY;
}

Int UABlackout_framesLeft( const Player *player )
{
	const Int side = UAHud_side(player);
	return UABlackout_isDark(side) ? (Int)(s_until[side] - TheGameLogic->getFrame()) : 0;
}

void UABlackout_use( Player *player )
{
	if (!player || UABlackout_state(player) != UABLACKOUT_READY)
		return;
	const Int side = UAHud_side(player);
	s_night[side] = UAWeather_night();
	s_until[side] = TheGameLogic->getFrame() + SECONDS * LOGICFRAMES_PER_SECOND;

	const Int mine = UAHud_side(ThePlayerList->getLocalPlayer());
	UnicodeString t;
	if (mine == 0 || side == mine)
		t.format(L"%ls: \u043d\u0456\u0447\u043d\u0435 \u043c\u0430\u0441\u043a\u0443\u0432\u0430\u043d\u043d\u044f, \u0431\u0430\u0437\u0430 \u0439 \u043e\u043a\u043e\u043f\u0438 \u0431\u0435\u0437 \u0441\u0432\u0456\u0442\u043b\u0430 %d \u0441", player->getPlayerDisplayName().str(), (Int)SECONDS);
	else
		t = UnicodeString(L"\u0412\u043e\u0440\u043e\u0436\u0430 \u0431\u0430\u0437\u0430 \u0432\u0438\u043c\u043a\u043d\u0443\u043b\u0430 \u0441\u0432\u0456\u0442\u043b\u043e: \u043f\u043e\u043b\u043e\u0432\u0438\u043d\u0430 \u043f\u043e\u0441\u0442\u0440\u0456\u043b\u0456\u0432 \u043c\u0438\u043c\u043e");
	UAFeed_say(mine == 0 ? UAFEED_NOTE : side == mine ? UAFEED_GOOD : UAFEED_BAD, TRUE, t);
	UAFeed_voice(mine == 0 || side == mine ? "UA_Rz_mask" : "UA_Rz_maskfoe");
}

Bool UABlackout_misses( const Object *shooter, const Object *victim, Real *scatter )
{
	if (!shooter || !victim)
		return FALSE;
	const Int side = UABlackout_baseAt(victim->getPosition());
	if (!UABlackout_isDark(side) || UAHud_sideOfObject(victim) != side || UAHud_sideOfObject(shooter) == side)
		return FALSE;
	if (GameLogicRandomValue(1, 100) > MISS_PERCENT)
		return FALSE;
	// wide of the target, whatever its size
	*scatter = victim->getGeometryInfo().getBoundingCircleRadius() + GameLogicRandomValueReal(18.0f, 55.0f);
	return TRUE;
}

Bool UABlackout_hidesFlash( const Object *shooter )
{
	if (!shooter || !ThePlayerList)
		return FALSE;
	const Int side = UABlackout_baseAt(shooter->getPosition());
	return UABlackout_isDark(side) && UAHud_sideOfObject(shooter) == side && UAHud_side(ThePlayerList->getLocalPlayer()) != side;
}

void UABlackout_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame < 5)
	{
		s_forts.clear();
		for (Int i = 0; i < 3; ++i)
		{
			s_until[i] = 0;
			s_night[i] = -1;
		}
		return;
	}
	if (frame % FORT_LOOK == 0 || s_forts.empty())
		lookForForts();
	if (frame % BOT_LOOK != 0 || UAWeather_night() < 0)
		return;

	// bots: only on a side without people, when several buildings are under fire
	Player *bot[3] = {};
	Bool people[3] = {};
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		const Int side = p && p->isPlayerActive() ? UAHud_side(p) : 0;
		if (side == 0)
			continue;
		if (p->getPlayerType() == PLAYER_HUMAN)
			people[side] = TRUE;
		else if (!bot[side])
			bot[side] = p;
	}
	Int hurt[3] = {};
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!obj->isKindOf(KINDOF_STRUCTURE) || obj->isEffectivelyDead())
			continue;
		const BodyModuleInterface *body = obj->getBodyModule();
		const UnsignedInt *when = body ? body->getLastDamageTimestamp() : nullptr;
		if (!when || *when == 0 || *when + BOT_RECENT < frame)
			continue;
		const Int side = UABlackout_baseAt(obj->getPosition());
		if (side != 0 && UAHud_sideOfObject(obj) == side)
			++hurt[side];
	}
	for (Int side = 1; side <= 2; ++side)
		if (bot[side] && !people[side] && hurt[side] >= BOT_HURT)
			UABlackout_use(bot[side]);
}
