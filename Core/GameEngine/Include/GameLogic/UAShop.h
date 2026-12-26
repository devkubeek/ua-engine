// UA build, Rubizh map: the shop sells everything that is bought once for the whole army. Buildings give troops, the shop
// gives skills, and help for a friend: nets, jammers, repair, mines. A good is an upgrade of the rules: here is only who may buy it, what building it needs and in what order.
// The buttons of these upgrades vanish from the buildings (UAShop_hides), and an order of a bot to a building comes here.
// Drones, cages and jammers of the shop are special powers, see UAShop_powerCost and UACage.h.
// Game logic, the same on every computer: orders come as MSG_UA_SHOP.
#pragma once

#include "Lib/BaseType.h"

class AIPlayer;
class CommandButton;
class Image;
class Object;
class Player;
class ThingTemplate;
class UnicodeString;
class UpgradeTemplate;

enum { UASHOP_OWN = 5 };									///< most goods of one army, capture included
/// goods that are not upgrades of the army: a building or a circle on the map gets them, his own or of a friend
enum { UASHOP_MINES = 1000, UASHOP_REPAIR, UASHOP_SMOKE, UASHOP_MINES_PRICE = 600, UASHOP_REPAIR_PRICE = 800, UASHOP_SMOKE_PRICE = 500 };
const Real UASHOP_REPAIR_RADIUS = 90.0f;

enum UAShopState
{
	UASHOP_NOTHING,			///< no such good here
	UASHOP_FOR_SALE,
	UASHOP_POOR,				///< not enough money
	UASHOP_BUILDING,		///< needs a building first
	UASHOP_AFTER,				///< needs another good first
	UASHOP_BUSY,				///< another purchase of his is on the way
	UASHOP_COMING,
	UASHOP_WAIT,				///< may be bought again a little later
	UASHOP_BOUGHT,
};

// ---- game logic
void UAShop_logicUpdate();
void UAShop_order( Player *player, Int good, ObjectID target, const Coord3D& where );	///< everything is checked here
Bool UAShop_hides( const UpgradeTemplate *upgrade );						///< sold by the shop of this map, or not sold at all
Bool UAShop_buy( Player *player, const UpgradeTemplate *upgrade );	///< a bot wants it; FALSE = not now
Bool UAShop_canMine( const Player *player, const Object *building );	///< a building of his side without mines

// ---- questions of the panel, they change nothing
Int UAShop_goods( const Player *player, Int out[UASHOP_OWN] );				///< goods of his army; the first one is the capture of buildings
UAShopState UAShop_state( const Player *player, Int good, Int *framesLeft = nullptr );
Int UAShop_price( const Player *player, Int good );
const CommandButton *UAShop_button( Int good );												///< for the picture
const char *UAShop_picture( Int good );																///< our own picture, may be missing in the mod
Bool UAShop_strong( Int good );								///< one for each army: a frame of its own in the shop
UnicodeString UAShop_name( Int good );
UnicodeString UAShop_words( Int good );
UnicodeString UAShop_missing( Int good );															///< the building it needs, or the good before it
Int UAShop_find( const Player *player, const char *upgrade );					///< self-test
void UAShop_dump();																										///< self-test: every good that lacks something in the rules
