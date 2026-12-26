// UA build, Rubizh map: how friends of one side help each other. Everybody keeps an own army, base and money.
// 1. Send a machine: it is paid by the sender, drives to the friend's base and belongs to the friend.
// 2. Mark a target: the whole side sees it for a while and does a little more damage to it.
// 3. Joint strike: charges by itself, faster with kills, costs nothing. One asks, one friend agrees (a bot does at once).
// Who does not use it notices nothing. Game logic, the same on every computer: orders come as MSG_UA_COALITION.
#pragma once

#include "Lib/BaseType.h"

class DamageInfoInput;
class Object;
class Player;
class ThingTemplate;
class UnicodeString;

enum { UACOALITION_ITEMS = 3, UACOALITION_FRIENDS = 2 };
enum UACoalitionOrder { UACOALITION_SEND, UACOALITION_MARK, UACOALITION_ASK, UACOALITION_AGREE, UACOALITION_SIGNAL, UACOALITION_LOOK };

// ---- game logic
void UACoalition_logicUpdate();
/// SEND: a = index of the friend, b = which machine; MARK: a = object; ASK: where; SIGNAL: a = UASignalKind, where; LOOK: a = UASkin, only drawn. Everything is checked here.
void UACoalition_order( Player *player, Int order, Int a, Int b, const Coord3D& where );
Real UACoalition_damage( const Object *victim, const DamageInfoInput& in, Real amount );
void UACoalition_killed( const Player *killer, const Object *victim );

// ---- questions of the panel, they change nothing
Bool UACoalition_on( const Player *player );									///< alive and on a side of Rubizh
UnicodeString UACoalition_name( const Player *player );									///< of a person, for a bot the name of its army
Int UACoalition_friends( const Player *player, Player *out[UACOALITION_FRIENDS] );	///< living players of the same side
const ThingTemplate *UACoalition_item( const Player *player, Int which );	///< a machine that this army can send, or null
Bool UACoalition_canMake( const Player *player, Int which );				///< has the building and all that this machine needs
Bool UACoalition_canSend( Player *player, const Player *to, Int which );
Bool UACoalition_canMark( const Player *player, const Object *target );		///< a soldier, machine or building of the enemy that he sees
Bool UACoalition_hasMarked( const Player *player, const Object *target );	///< the target carries a mark of this player
Int UACoalition_markWait( const Player *player );							///< frames until the player may mark again
Int UACoalition_signalWait( const Player *player );						///< frames until the player may signal again
Real UACoalition_charge( const Player *player );							///< 0..1
Int UACoalition_chargeLeft( const Player *player );						///< frames, without further kills
const Player *UACoalition_asks( Int side, Coord3D *where );		///< who waits for consent to a strike, or null
struct UACoalitionMark { const Object *target; Int framesLeft; };
Int UACoalition_marks( Int side, UACoalitionMark out[UACOALITION_FRIENDS + 1] );
void UACoalition_fill( Int side );														///< self-test: the strike is charged
