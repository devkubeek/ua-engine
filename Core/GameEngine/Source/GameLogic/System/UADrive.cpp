// UA build, Rubizh map: tanks fight on the move, see UADrive.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "GameClient/UAHud.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIStateMachine.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Object.h"
#include "GameLogic/TurretAI.h"
#include "GameLogic/UADrive.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"

namespace
{
	const Real BACK_SHORT = 150.0f;				///< world units, about the range of a tank gun: farther away it turns round
	const Real BACK_SPEED = 0.6f;
	const Real BACK_AWAY = 0.34f;				///< cosine: the way leads at least 110 degrees off the enemy
	const UnsignedInt LOAD_LOSES = 3;			///< every third frame of driving does not count for loading: 1.5 times as long
	const Real DRIVES = 3.0f;					///< world units a second, slower than this it stands

	Bool onRubizh( const Object *obj )
	{
		const Player *owner = obj->getControllingPlayer();
		return owner && UAHud_side(owner) != 0;
	}

	Bool isMove( const AICommandParms *parms )
	{
		switch (parms->m_cmd)
		{
			case AICMD_MOVE_TO_POSITION:
			case AICMD_TIGHTEN_TO_POSITION:
			case AICMD_FOLLOW_PATH:
			case AICMD_FOLLOW_PATH_APPEND:
				return TRUE;
			default:
				return FALSE;
		}
	}

	/// a land vehicle with a turret that opens fire by itself, also while it drives
	Bool firesOnMove( const AIUpdateInterface *ai )
	{
		const Object *obj = ai->uaObject();
		if (!obj->isKindOf(KINDOF_VEHICLE) || obj->isKindOf(KINDOF_AIRCRAFT) || !ai->uaOpensFire() || !ai->isDoingGroundMovement())
			return FALSE;
		for (Int i = 0; i < MAX_TURRETS; ++i)
			if (ai->isTurretEnabled((WhichTurretType)i))
				return TRUE;
		return FALSE;
	}

	Bool firesAtGround( AIUpdateInterface *ai )
	{
		for (Int i = 0; i < MAX_TURRETS; ++i)
			if (const Object *target = ai->isTurretEnabled((WhichTurretType)i) ? ai->getTurretTargetObject((WhichTurretType)i) : nullptr)
				if (!target->isAirborneTarget())
					return TRUE;
		return FALSE;
	}

	/// It has a gun, not only a missile, that is made for aircraft: Shilka, Tunguska, Skyranger and the like
	Bool isFlak( const Object *obj )
	{
		const WeaponBonus none;
		for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
		{
			const Weapon *gun = obj->getWeaponInWeaponSlot((WeaponSlotType)i);
			if (gun && (gun->getAntiMask() & WEAPON_ANTI_AIRBORNE_VEHICLE) && !(gun->getAntiMask() & WEAPON_ANTI_GROUND)
				&& !gun->getTemplate()->getProjectileTemplate() && gun->getTemplate()->getPrimaryDamage(none) > 1.0f)	// less: a blank that only aims
				return TRUE;
		}
		return FALSE;
	}

	/// the enemy it should keep its front to: the one it fires at, else the nearest it knows of
	const Object *enemyOf( const Object *obj, const Object *target )
	{
		if (target && obj->getRelationship(target) == ENEMIES)
			return target;
		return TheAI->findClosestEnemy(obj, obj->getVisionRange(), AI::CAN_ATTACK | AI::UNFOGGED);
	}

	Bool backsOff( const Object *obj, const AIUpdateInterface *ai, const Coord3D *goal, const Object *target )
	{
		const Locomotor *drive = ai->getCurLocomotor();
		if (!drive || drive->getAppearance() != LOCO_TREADS)
			return FALSE;
		const Coord3D *at = obj->getPosition(), *front = obj->getUnitDirectionVector2D();
		const Real wayX = goal->x - at->x, wayY = goal->y - at->y, way = wayX * wayX + wayY * wayY;
		if (way > BACK_SHORT * BACK_SHORT || way < 1.0f || front->x * wayX + front->y * wayY >= 0.0f)
			return FALSE;
		const Object *enemy = enemyOf(obj, target);
		if (!enemy)
			return FALSE;
		const Real toX = enemy->getPosition()->x - at->x, toY = enemy->getPosition()->y - at->y;
		const Real away = -(toX * wayX + toY * wayY);
		return away > 0.0f && away * away >= BACK_AWAY * BACK_AWAY * way * (toX * toX + toY * toY);	// without roots
	}
}

UADriveOrder::UADriveOrder( AIUpdateInterface *ai, const AICommandParms *parms ) : m_ai(nullptr), m_parms(parms), m_target(nullptr), m_forced(FALSE)
{
	if (parms->m_cmdSource != CMD_FROM_PLAYER || !isMove(parms) || !onRubizh(ai->uaObject()) || !firesOnMove(ai))
		return;
	m_ai = ai;
	// the target of the order comes first: on the way to it the gun may be busy with another one
	Object *chosen = ai->isAttacking() ? ai->getGoalObject() : nullptr;
	for (Int i = 0; i < MAX_TURRETS && !m_target; ++i)
	{
		const TurretAI *turret = ai->uaTurret((WhichTurretType)i);
		if (!turret)
			continue;
		Object *now = ai->getTurretTargetObject((WhichTurretType)i);
		if (chosen && !chosen->isEffectivelyDead() && turret->friend_isAnyWeaponInRangeOf(chosen))
			m_target = chosen;
		else
			m_target = now;
		m_forced = now == m_target && turret->isForceAttacking();
	}
}

void UADriveOrder::taken()
{
	if (!m_ai || !m_ai->isMoving())
		return;
	const Object *obj = m_ai->uaObject();
	if (m_target && !m_target->isEffectivelyDead())
		for (Int i = 0; i < MAX_TURRETS; ++i)
		{
			TurretAI *turret = m_ai->uaTurret((WhichTurretType)i);
			if (turret && turret->isTurretEnabled() && turret->friend_isAnyWeaponInRangeOf(m_target))
				turret->uaKeepTarget(m_target, m_forced);
		}

	const Coord3D *goal = m_parms->m_cmd == AICMD_FOLLOW_PATH ? (m_parms->m_coords.empty() ? nullptr : &m_parms->m_coords.back())
		: m_parms->m_cmd == AICMD_FOLLOW_PATH_APPEND ? nullptr : &m_parms->m_pos;
	if (goal && backsOff(obj, m_ai, goal, m_target))
		m_ai->getCurLocomotor()->uaSetBacksOff(TRUE);
}

Object *UADrive_target( AIUpdateInterface *ai )
{
	const Object *obj = ai->uaObject();
	if (ai->getLastCommandSource() != CMD_FROM_PLAYER || !onRubizh(obj) || !firesOnMove(ai))
		return nullptr;
	for (Int i = 0; i < MAX_TURRETS; ++i)
	{
		Object *target = ai->getTurretTargetObject((WhichTurretType)i);
		if (target && obj->getRelationship(target) == ENEMIES && ai->uaTurret((WhichTurretType)i)->friend_isAnyWeaponInRangeOf(target))
			return target;
	}
	return nullptr;
}

Bool UADrive_keeps( const AIUpdateInterface *ai, const Object *target )
{
	return target && !target->isEffectivelyDead() && ai->isMoving() && !ai->getCurrentVictim() && onRubizh(ai->uaObject()) && firesOnMove(ai);
}

Bool UADrive_useless( const Object *obj, const Weapon *gun, const Object *target )
{
	return target && !(gun->getAntiMask() & WEAPON_ANTI_GROUND) && target->isKindOf(KINDOF_CAN_ATTACK) && !target->isAirborneTarget() && !target->isKindOf(KINDOF_PROJECTILE) && onRubizh(obj);
}

Real UADrive_speed( const AIUpdateInterface *ai )
{
	const Locomotor *drive = ai->getCurLocomotor();
	return drive && drive->uaBacksOff() ? BACK_SPEED : 1.0f;
}

void UADrive_reload( AIUpdateInterface *ai )
{
	const Object *obj = ai->uaObject();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (!ai->isMoving() || (now + obj->getID()) % LOAD_LOSES != 0 || !onRubizh(obj) || !firesOnMove(ai) || (isFlak(obj) && !firesAtGround(ai)))
		return;
	const PhysicsBehavior *physics = obj->getPhysics();
	if (!physics || physics->getVelocityMagnitude() * LOGICFRAMES_PER_SECOND < DRIVES)
		return;
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
	{
		Weapon *gun = obj->getWeaponInWeaponSlot((WeaponSlotType)i);
		if (!gun || ai->getWhichTurretForWeaponSlot((WeaponSlotType)i, nullptr) == TURRET_INVALID)
			continue;
		const WeaponStatus state = gun->getStatus();
		// both ends move, so the bar of loading and a change of the rate of fire stay right
		if ((state == RELOADING_CLIP || state == BETWEEN_FIRING_SHOTS) && gun->getLastReloadStartedFrame() < now)
		{
			gun->setLastReloadStartedFrame(gun->getLastReloadStartedFrame() + 1);
			gun->setPossibleNextShotFrame(gun->getPossibleNextShotFrame() + 1);
		}
		// a gun without a pause between shots (Shilka) is ready again one frame later and fires every second one: hold it for a frame
		else if (state == READY_TO_FIRE && gun->getLastShotFrame() != 0 && gun->getLastShotFrame() + 1 == now)
		{
			gun->setPossibleNextShotFrame(now + 2);
			gun->uaHold();
		}
	}
}
