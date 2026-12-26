// UA build, Rubizh map: the black helicopter of the airfield is led by the engine, map scripts are too slow and blind for it.
#pragma once

void UAAirfield_logicUpdate();		///< once per logic frame
class Object;
class Player;
Bool UAAirfield_prize( const Object *crate, Player *who, UnsignedInt money );		///< the money crate of the airfield is for the whole side. FALSE = another crate
Real UAAirfield_damage( const Object *victim, Real amount );		///< gates suffer more while the prize of the third guard lasts
