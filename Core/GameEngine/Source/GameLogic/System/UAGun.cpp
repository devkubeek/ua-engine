// UA build: see UAGun.h
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <unordered_map>

#include "GameLogic/UAGun.h"

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/UANames.h"

namespace
{
	/// the tanks with a choice; the second name is the other face of the same tank
	const struct Kind { const char *army, *tanks[2], *building; } KINDS[] =
	{
		{ "GLAToxinGeneral", { "UkT64ChassisOne", "UkT64ChassisTwo" }, "Ukraine_Warehouse" },
	};
	const WeaponSetType SETS[UAGUN_KINDS] = { WEAPONSET_CRATEUPGRADE_ONE, WEAPONSET_CRATEUPGRADE_TWO };
	const Real ON_WALLS = 0.8f;									///< of the long gun: against walls it stays as strong as the gun of the factory

	struct Choice { Int now, next; UnsignedInt due; };
	Choice s_choice[MAX_PLAYER_COUNT] = {};

	const Kind *kindOf( const Player *player )
	{
		if (player && player->getPlayerTemplate())
			for (const Kind& k : KINDS)
				if (player->getPlayerTemplate()->getSide().compareNoCase(k.army) == 0)
					return &k;
		return nullptr;
	}

	const ThingTemplate *findTank( const char *name )
	{
		const ThingTemplate *t = TheThingFactory->findTemplate(name, FALSE);
		return t ? t : TheThingFactory->findTemplate(UANames_ours(name), FALSE);
	}

	const WeaponTemplate *gunOf( const ThingTemplate *tank, Int gun )
	{
		WeaponSetFlags flags;
		if (gun >= 0)
			flags.set(SETS[gun]);
		const WeaponTemplateSet *set = tank->findWeaponTemplateSet(flags);
		return set ? set->getNth(PRIMARY_WEAPON) : nullptr;
	}

	Bool hasChoice( const ThingTemplate *tank )
	{
		return tank && gunOf(tank, 0) != gunOf(tank, -1) && gunOf(tank, 1) != gunOf(tank, -1);
	}

	std::unordered_map<const ThingTemplate *, Bool> s_known;		///< of this match

	Bool isTank( const Object *obj )
	{
		if (!obj->isKindOf(KINDOF_VEHICLE))
			return FALSE;
		const auto known = s_known.find(obj->getTemplate());
		if (known != s_known.end())
			return known->second;
		Bool& is = s_known[obj->getTemplate()];
		is = FALSE;
		for (const Kind& k : KINDS)
			for (const char *name : k.tanks)
			{
				const ThingTemplate *t = findTank(name);
				if (t && obj->getTemplate()->isEquivalentTo(t) && hasChoice(t))
					is = TRUE;
			}
		return is;
	}

	/// a saved game keeps the flags of the scripts, so the choice is written there
	AsciiString flagName( Int player, Int good, Bool coming = FALSE )
	{
		AsciiString name;
		name.format(coming ? "UAGunNext%d_%d" : "UAGun%d_%d", player, good);
		return name;
	}

	void choose( Int player, Int good )
	{
		s_choice[player].now = good;
		s_choice[player].next = 0;
		for (Int g = UAGUN_FIRST; g < UAGUN_END; ++g)
		{
			TheScriptEngine->uaSetFlag(flagName(player, g), g == good);
			TheScriptEngine->uaSetFlag(flagName(player, g, TRUE), FALSE);
		}
	}

	void refit( Object *tank, Int good )
	{
		for (Int i = 0; i < UAGUN_KINDS; ++i)
			if (tank->testWeaponSetFlag(SETS[i]) && good != UAGUN_FIRST + i)
				tank->clearWeaponSetFlag(SETS[i]);
		if (good && !tank->testWeaponSetFlag(SETS[good - UAGUN_FIRST]))
			tank->setWeaponSetFlag(SETS[good - UAGUN_FIRST]);
	}
}

void UAGun_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0;
	const Bool jumped = frame != s_last + 1;		// another match or a loaded one
	s_last = frame;
	if (!TheScriptEngine || !ThePlayerList || !TheScriptEngine->getCounter("RzA6Clock"))
		return;
	if (jumped)
	{
		s_known.clear();
		for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
		{
			s_choice[i] = Choice();
			for (Int g = UAGUN_FIRST; g < UAGUN_END; ++g)
			{
				if (TheScriptEngine->uaGetFlag(flagName(i, g)))
					s_choice[i].now = g;
				if (TheScriptEngine->uaGetFlag(flagName(i, g, TRUE)))
					s_choice[i].next = g;			// a loaded game delivers at once what was on the way, like the shop
			}
		}
	}
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		if (!s_choice[i].next || frame < s_choice[i].due)
			continue;
		choose(i, s_choice[i].next);
		const Player *player = i < ThePlayerList->getPlayerCount() ? ThePlayerList->getNthPlayer(i) : nullptr;
		if (player && player->isLocalPlayer() && TheInGameUI)
			TheInGameUI->message(UnicodeString(UA_T(L"\u041d\u043e\u0432\u0456 \u0433\u0430\u0440\u043c\u0430\u0442\u0438 \u0432\u0436\u0435 \u043d\u0430 \u0432\u0441\u0456\u0445 \u0442\u0430\u043d\u043a\u0430\u0445", L"The new guns are on all your tanks")));
		if (UASelfTest_on())
			fprintf(stderr, "[GUN] player %d has gun %d, frame %u\n", i, s_choice[i].now, frame);
	}
	if (frame % (LOGICFRAMES_PER_SECOND / 3) != 5)
		return;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		const Player *owner = obj->getControllingPlayer();
		if (!owner || obj->isEffectivelyDead() || !isTank(obj))
			continue;
		const Int good = s_choice[owner->getPlayerIndex()].now;
		if (good != UAGun_on(obj))
			refit(obj, good);
	}
}

Bool UAGun_sold( const Player *player )
{
	const Kind *k = kindOf(player);
	return k && hasChoice(findTank(k->tanks[0]));
}

const char *UAGun_building( const Player *player )
{
	const Kind *k = kindOf(player);
	return k ? k->building : nullptr;
}

Int UAGun_of( const Player *player ) { return player ? s_choice[player->getPlayerIndex()].now : 0; }

Int UAGun_coming( const Player *player, Int *framesLeft )
{
	const Choice c = player ? s_choice[player->getPlayerIndex()] : Choice();
	if (framesLeft)
		*framesLeft = c.next ? max(1, (Int)(c.due - TheGameLogic->getFrame())) : 0;
	return c.next;
}

void UAGun_order( Player *player, Int good )
{
	Choice& c = s_choice[player->getPlayerIndex()];
	c.next = good;
	c.due = TheGameLogic->getFrame() + UAGUN_REFIT;
	TheScriptEngine->uaSetFlag(flagName(player->getPlayerIndex(), good, TRUE), TRUE);
}

Real UAGun_damage( const Object *victim, const DamageInfoInput& in, Real amount )
{
	if (in.m_damageType != DAMAGE_ARMOR_PIERCING || amount <= 0.0f || !victim->isKindOf(KINDOF_STRUCTURE))
		return amount;
	const Object *tank = TheGameLogic->findObjectByID(in.m_sourceID);
	return tank && UAGun_on(tank) == UAGUN_LONG ? amount * ON_WALLS : amount;
}

Int UAGun_on( const Object *tank )
{
	for (Int i = 0; i < UAGUN_KINDS; ++i)
		if (tank->testWeaponSetFlag(SETS[i]) && isTank(tank))
			return UAGUN_FIRST + i;
	return 0;
}
