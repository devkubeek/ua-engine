// UA build, Rubizh map: money for help between friends. When a friend destroys something of an enemy player, a part of its
// worth goes to whoever protected or repaired the friend's machine, a smaller part to whoever marked the target.
// A net, a jammer or smoke counts only after it has really stopped a hit, and not longer than a minute. Nobody is paid for himself.
// Game logic, the same on every computer.
#pragma once

#include "Lib/BaseType.h"

class Object;
class Player;

enum UAHelpKind { UAHELP_CAGE, UAHELP_JAMMER, UAHELP_SMOKE, UAHELP_KINDS };

void UAHelp_logicUpdate();
void UAHelp_gave( const Player *player, const Object *machine, UAHelpKind kind );				///< he bought it for this machine
void UAHelp_worked( const Object *machine, UAHelpKind kind );											///< it has just stopped a part of a hit, or a drone
void UAHelp_repaired( const Player *player, const Object *machine, Real points );
void UAHelp_killed( const Object *killer, const Object *victim );
