// UA build: «Залп на 6 ракет», sold in the Rubizh shop. Bought once for the whole side: the launchers of all its gate towers
// get their upper row of tubes and fire six rockets instead of three. The towers carry the upgrade, so saves need nothing more.
#pragma once

#include "Lib/BaseType.h"

class Player;
class SpecialPowerTemplate;

enum { UASALVO_PRICE = 5000 };
enum UASalvoState { UASALVO_NONE, UASALVO_FOR_SALE, UASALVO_BOUGHT };	///< NONE = no sides here, or no tower left

// ---- game logic, the same on every computer
Bool UASalvo_isPower( const SpecialPowerTemplate *power );
UASalvoState UASalvo_state( const Player *player );
void UASalvo_buy( Player *player );
void UASalvo_logicUpdate();						///< rich bots buy it too
