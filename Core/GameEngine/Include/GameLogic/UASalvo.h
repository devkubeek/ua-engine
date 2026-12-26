// UA build, Rubizh map: when the last trench of a lane has fallen, the two gate towers of that lane get their upper row of tubes and
// fire six rockets instead of three, for nothing. So a lost lane does not end the match at once.
// The towers carry the upgrade, so saves need nothing more. It was once sold in the shop («Залп на 6 ракет»).
#pragma once

#include "Lib/BaseType.h"

class SpecialPowerTemplate;

// ---- game logic, the same on every computer
Bool UASalvo_isPower( const SpecialPowerTemplate *power );		///< the old good of the shop: not for sale, does nothing
void UASalvo_logicUpdate();
Int UASalvo_towers( Int side );																///< self-test: towers with six rockets
