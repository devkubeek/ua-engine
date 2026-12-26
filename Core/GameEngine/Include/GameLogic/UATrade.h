// UA build, Rubizh map: the money of three armies. Russia: oil terminals that burn, and mobilisation. Iran: oil and the Strait of Hormuz.
// Israel: arms sold on the strength of what they destroyed.
#pragma once

#include "Lib/BaseType.h"

class CommandButton;
class Object;
class Player;
class SpecialPowerTemplate;
class UnicodeString;

/// TRUE = this building is paid here, *boost comes on top of its DepositAmount (below zero where it earns less)
Bool UATrade_boost( const Object *obj, Int base, Int *boost );
void UATrade_killed( const Player *killer, const Object *victim );			///< an enemy was destroyed: the record of the Israeli arms grows
Bool UATrade_isPower( const SpecialPowerTemplate *power );
void UATrade_use( const Object *home, const SpecialPowerTemplate *power );	///< one of the two buttons was pressed
void UATrade_logicUpdate();													///< once per logic frame: soldiers arrive, the strait opens, bots act
void UATrade_describe( const CommandButton *button, UnicodeString& text );	///< drawing only: the present numbers under the text of a button
