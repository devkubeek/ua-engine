// UA build: the cage against drones, sold in the Rubizh shop. A tank under it takes a third less damage (+50% armour) and drives 10% slower.
#pragma once

class Object;
class Player;
class SpecialPowerTemplate;

enum { UACAGE_PRICE = 300, UACAGE_TANKS = 4 };

// ---- game logic, the same on every computer
Bool UACage_isPower( const SpecialPowerTemplate *power );
Bool UACage_fits( const Object *obj );									///< a heavy tracked machine without a cage
void UACage_buy( Player *player, const Coord3D *where );				///< up to UACAGE_TANKS of his tanks in the circle, as long as there is money
Real UACage_damage( const Object *obj, Real amount );					///< what is left of the damage
Real UACage_speed( const Object *obj );
void UACage_logicUpdate();												///< bots with money to spare buy cages too
