// UA build: six rockets for the gates of a lane without trenches. See UASalvo.h.
// Game logic: runs the same way on every computer.
// The upgrade switches the weapon set of the towers (UA_RubizhGateFort.ini) and with it the picture: both rows of tubes.
// The map names its buildings Rz<W|E><L|G><lane><number>: L = trench, G = gate tower.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/UALang.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/UASalvo.h"
#include "GameLogic/UATrench.h"

namespace
{
	enum { LANES = 3 };

	const UpgradeTemplate *upgrade()
	{
		return TheUpgradeCenter ? TheUpgradeCenter->findUpgrade("Upgrade_UAGateSalvo") : nullptr;
	}

	/// 'L' = trench, 'G' = gate tower, 0 = something else
	char kindOf( const Object *obj, Int *side, Int *lane )
	{
		const char *n = obj->getName().str();
		if (n[0] != 'R' || n[1] != 'z' || (n[2] != 'W' && n[2] != 'E') || (n[3] != 'L' && n[3] != 'G') || n[4] < '0' || n[4] >= '0' + LANES)
			return 0;
		*side = n[2] == 'W' ? 1 : 2;
		*lane = n[4] - '0';
		return n[3];
	}
}

Bool UASalvo_isPower( const SpecialPowerTemplate *power )
{
	return power && power->getName() == "SpecialPowerUASalvo";
}

void UASalvo_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame % LOGICFRAMES_PER_SECOND != 11 || !upgrade())
		return;
	static Bool s_seen[3][LANES] = {};			// this lane had trenches: other maps and the first frames give nothing away
	if (frame < 2 * LOGICFRAMES_PER_SECOND)
		memset(s_seen, 0, sizeof(s_seen));
	Int trenches[3][LANES] = {}, side, lane;
	for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (kindOf(obj, &side, &lane) == 'L' && !obj->isEffectivelyDead() && UATrench_holds(obj))
			++trenches[side][lane];
	Bool lost[3][LANES] = {}, any = FALSE;
	for (side = 1; side <= 2; ++side)
		for (lane = 0; lane < LANES; ++lane)
		{
			lost[side][lane] = s_seen[side][lane] && trenches[side][lane] == 0;
			any = any || lost[side][lane];
			s_seen[side][lane] = trenches[side][lane] > 0;
		}
	if (!any)
		return;
	Bool given[3] = {};
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (kindOf(obj, &side, &lane) == 'G' && lost[side][lane] && !obj->isEffectivelyDead() && !obj->hasUpgrade(upgrade()))
		{
			obj->giveUpgrade(upgrade());
			given[side] = TRUE;
			if (UASelfTest_on())
				fprintf(stderr, "[SALVO] %s fires six, frame %u\n", obj->getName().str(), frame);
		}
	const Int mine = UAHud_side(ThePlayerList->getLocalPlayer());
	for (side = 1; side <= 2; ++side)
		if (given[side] && mine != 0)
			UAFeed_say(side == mine ? UAFEED_GOOD : UAFEED_BAD, TRUE, UnicodeString(side == mine
				? UA_T(L"\u041e\u043a\u043e\u043f\u0438 \u0434\u043e\u0440\u043e\u0433\u0438 \u0432\u043f\u0430\u043b\u0438: \u0432\u0435\u0436\u0456 \u0431\u0456\u043b\u044f \u0432\u043e\u0440\u0456\u0442 \u0431\u2019\u044e\u0442\u044c \u043f\u043e 6 \u0440\u0430\u043a\u0435\u0442", L"The trenches of a road are lost: its gate towers now fire 6 rockets")
				: UA_T(L"\u0412\u043e\u0440\u043e\u0436\u0456 \u0432\u0435\u0436\u0456 \u0431\u0456\u043b\u044f \u0432\u043e\u0440\u0456\u0442 \u0442\u0435\u043f\u0435\u0440 \u0431\u2019\u044e\u0442\u044c \u043f\u043e 6 \u0440\u0430\u043a\u0435\u0442", L"Enemy gate towers now fire 6 rockets")));
}

Int UASalvo_towers( Int side )
{
	Int n = 0, s, lane;
	for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		n += kindOf(obj, &s, &lane) == 'G' && s == side && obj->hasUpgrade(upgrade()) ? 1 : 0;
	return n;
}
