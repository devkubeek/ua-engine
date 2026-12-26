// UA build, Rubizh map: how tanks fight on the move (UADrive.cpp). No buttons, everything follows from the usual orders:
// - an order to drive does not make the gun forget its target: it stays on it while it is in range, then takes the nearest enemy;
// - a short order to drive away from the enemy: a tracked machine that faces him backs off with its front to him, slower.
//   A far one turns round and drives off at full speed, the gun fires back;
// - guns on turrets load a third slower while the machine drives, anti-aircraft guns only when they fire at the ground.
// Only machines that open fire by themselves: artillery that waits for an order stays as it is. Bots do not back off.
// Game logic, the same on every computer: nothing is stored but the target of the turret and one flag of the locomotor.
#pragma once

#include "Lib/BaseType.h"

class AIUpdateInterface;
class Object;
class Weapon;
struct AICommandParms;

/// Lives while a machine takes an order: remembers what it fights before the order, gives it back after it
class UADriveOrder
{
public:
	UADriveOrder( AIUpdateInterface *ai, const AICommandParms *parms );
	void taken();									///< the order is carried out from now on
private:
	AIUpdateInterface *m_ai;						///< null = this order changes nothing
	const AICommandParms *m_parms;
	Object *m_target;
	Bool m_forced;
};

Object *UADrive_target( AIUpdateInterface *ai );	///< what the gun of a machine led by a player is firing at now. Null: nothing, or not our rule
Bool UADrive_keeps( const AIUpdateInterface *ai, const Object *target );	///< the gun of a driving machine goes on with its target after a shot (it used to look for a new one)
Bool UADrive_useless( const Object *obj, const Weapon *gun, const Object *target );	///< a missile for aircraft does not keep a tank in range
Real UADrive_speed( const AIUpdateInterface *ai );	///< share of the normal speed: backing off is slower
void UADrive_reload( AIUpdateInterface *ai );		///< once a frame for every machine that drives
