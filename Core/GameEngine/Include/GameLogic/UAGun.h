// UA build, Rubizh map: the shop sells a gun for the main tank of an army, one of two, for all tanks of the kind, present
// and new. Changing to the other gun costs the whole price again and takes the same minute.
// What a gun does stands in the rules: the tank has two more weapon sets, CRATEUPGRADE_ONE (long) and CRATEUPGRADE_TWO
// (high explosive). Without them in the rules the shop does not offer the guns. A model can show the barrel by the same
// two conditions, WEAPONSET_CRATEUPGRADE_ONE and _TWO.
// Game logic, the same on every computer: the order comes as MSG_UA_SHOP.
#pragma once

#include "Lib/BaseType.h"

class DamageInfoInput;
class Object;
class Player;

/// numbers of the goods, see UAShop.h
enum { UAGUN_FIRST = 1020, UAGUN_LONG = UAGUN_FIRST, UAGUN_BURST, UAGUN_END, UAGUN_KINDS = UAGUN_END - UAGUN_FIRST, UAGUN_PRICE = 1200 };
const UnsignedInt UAGUN_REFIT = 60 * LOGICFRAMES_PER_SECOND;

inline Bool UAGun_is( Int good ) { return good >= UAGUN_FIRST && good < UAGUN_END; }

void UAGun_logicUpdate();
Bool UAGun_sold( const Player *player );								///< this army has a tank with a choice
const char *UAGun_building( const Player *player );			///< that has to stand before
Int UAGun_of( const Player *player );									///< the good his tanks have now, 0 = the gun of the factory
Int UAGun_coming( const Player *player, Int *framesLeft = nullptr );		///< the good that is on the way, 0 = none
void UAGun_order( Player *player, Int good );					///< already paid and allowed
Real UAGun_damage( const Object *victim, const DamageInfoInput& in, Real amount );		///< the long gun does not break walls faster

// ---- display
Int UAGun_on( const Object *tank );										///< the good this machine carries, 0 = none; everybody may see it
