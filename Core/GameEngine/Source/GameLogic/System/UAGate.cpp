// UA build: gate towers pay in quarters. See UAGate.h.
// Game logic: runs the same way on every computer.
// The map names its gate towers Rz<W|E>G<lane><number>. Its scripts «Rubizh bounty <tower> player<n>» give 800 $ to every attacker when
// a tower falls; here they get the price of the last quarter, and the first three are paid by the engine.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <map>

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Scripts.h"
#include "GameLogic/UAGate.h"

namespace
{
	const Int PRICE = 200, QUARTERS = 4;
	const UnsignedInt LOOK = 10;						///< frames from look to look

	struct Tower { Int left, side; UnsignedInt seen; };		///< quarters that have not been paid yet, whose it is, when it last stood

	std::map<ObjectID, Tower> s_towers;
	UnsignedInt s_looked = 0;

	/// quarters that are still there, 1..4; a shot of the last bit counts as the whole quarter only when it is gone
	Int quarters( const Object *obj )
	{
		const BodyModuleInterface *body = obj->getBodyModule();
		const Real most = body ? body->getMaxHealth() : 0.0f;
		return most > 0.0f ? max(1, min(QUARTERS, (Int)REAL_TO_INT_CEIL(QUARTERS * body->getHealth() / most))) : QUARTERS;
	}

	/// the scripts of the map pay only the last quarter
	void lowerBounty( const Object *obj )
	{
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			AsciiString name;
			name.format("Rubizh bounty %s player%d", obj->getName().str(), i);
			const Script *script = TheScriptEngine->findScriptByName(name);
			for (ScriptAction *a = script ? script->getAction() : nullptr; a; a = a->getNext())
				if (a->getActionType() == ScriptAction::PLAYER_GIVE_MONEY && a->getNumParameters() > 1 && a->getParameter(1)->getInt() > PRICE)
					a->getParameter(1)->friend_setInt(PRICE);
		}
	}

	void pay( ObjectID id, const Tower& tower, Int count )
	{
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player *p = ThePlayerList->getNthPlayer(i);
			if (UAHud_side(p) != 3 - tower.side || !p->isPlayerActive())
				continue;
			p->getMoney()->deposit(count * PRICE, FALSE, FALSE);
			if (p->isLocalPlayer())
			{
				UnicodeString t;
				t.format(UA_T(L"+%d $ \u0437\u0430 \u0447\u0432\u0435\u0440\u0442\u044c \u0432\u0435\u0436\u0456 \u0431\u0456\u043b\u044f \u0432\u043e\u0440\u0456\u0442", L"+%d $ for a quarter of a gate tower"), count * PRICE);
				UAFeed_say(UAFEED_MONEY, FALSE, t);
			}
		}
		if (UASelfTest_on())
			fprintf(stderr, "[GATE] tower %d: %d quarters paid, frame %u\n", (Int)id, count, TheGameLogic->getFrame());
	}
}

namespace
{
	const Real BEHIND_GATES = 0.5f;			///< damage to the headquarters while only one gate is open
	Int s_open[3] = {};									///< open gates of a side

	/// the map asked for two open gates; its scripts for that are switched off
	void headquarters( Int side, Bool fresh )
	{
		const char tag = side == 1 ? 'W' : 'E';
		Int open = 0;
		for (Int lane = 0; lane < 3; ++lane)
		{
			Bool stands = FALSE, was = FALSE;
			for (Int i = 0; i < 2; ++i)
			{
				AsciiString name;
				name.format("Rz%cG%d%d", tag, lane, i);
				const Object *tower = TheScriptEngine->getUnitNamed(name);
				stands = stands || (tower && !tower->isEffectivelyDead());
				was = was || TheScriptEngine->didUnitExist(name);
			}
			open += was && !stands ? 1 : 0;
		}
		s_open[side] = open;
		AsciiString name;
		if (fresh)
		{
			name.format("Rubizh HQ half %c", tag);
			TheScriptEngine->uaEnableScript(name, FALSE);
			name.format("Rubizh HQ open %c", tag);
			TheScriptEngine->uaEnableScript(name, FALSE);
		}
		name.format("RzHQ%c", tag);
		Object *hq = TheScriptEngine->getUnitNamed(name);
		static Bool s_stood[3] = {};
		const Bool stands = hq && !hq->isEffectivelyDead();
		if (UASelfTest_on() && !fresh && s_stood[side] && !stands)
			fprintf(stderr, "[GATE] headquarters %c has fallen, open gates %d, frame %u\n", tag, open, TheGameLogic->getFrame());
		s_stood[side] = stands;
		if (open == 0 || TheGameLogic->getFrame() < UAGATE_HQ_SAFE || !hq || !hq->getBodyModule() || !hq->getBodyModule()->isIndestructible())
			return;
		hq->getBodyModule()->setIndestructible(FALSE);
		name.format("RzHQOpen%c", tag);
		TheScriptEngine->uaSetFlag(name, TRUE);
		if (UASelfTest_on())
			fprintf(stderr, "[GATE] headquarters %c can be hurt, frame %u\n", tag, TheGameLogic->getFrame());
	}
}

Real UAGate_damage( const Object *victim, Real amount )
{
	const char *n = victim ? victim->getName().str() : "";
	if (amount <= 0.0f || strncmp(n, "RzHQ", 4) != 0)
		return amount;
	return s_open[n[4] == 'W' ? 1 : 2] == 1 ? amount * BEHIND_GATES : amount;
}

Bool UAGate_isTower( const Object *obj )
{
	const char *n = obj ? obj->getName().str() : "";
	return n[0] == 'R' && n[1] == 'z' && (n[2] == 'W' || n[2] == 'E') && n[3] == 'G' && n[4] >= '0' && n[4] <= '9';
}

void UAGate_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame % LOOK != 7)
		return;
	const Bool fresh = frame != s_looked + LOOK;
	if (fresh)															// a new match or a loaded one: what is gone now has been paid
		s_towers.clear();
	s_looked = frame;
	headquarters(1, fresh);
	headquarters(2, fresh);
	for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!UAGate_isTower(obj) || obj->isEffectivelyDead())
			continue;
		const Int now = quarters(obj);
		std::map<ObjectID, Tower>::iterator it = s_towers.find(obj->getID());
		if (it == s_towers.end())
		{
			lowerBounty(obj);
			it = s_towers.insert(std::make_pair(obj->getID(), Tower{ now, obj->getName().str()[2] == 'W' ? 1 : 2, frame })).first;
		}
		it->second.seen = frame;
		if (now < it->second.left)
		{
			pay(it->first, it->second, it->second.left - now);
			it->second.left = now;
		}
	}
	// one that fell at a blow: the map pays the last quarter, the rest is still due
	for (std::map<ObjectID, Tower>::iterator it = s_towers.begin(); it != s_towers.end(); )
	{
		if (it->second.seen == frame)
		{
			++it;
			continue;
		}
		if (it->second.left > 1)
			pay(it->first, it->second, it->second.left - 1);
		it = s_towers.erase(it);
	}
}
