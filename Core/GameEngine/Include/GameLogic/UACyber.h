// UA build, Rubizh map: how the army of North Korea earns: the crypto raid of its cyber centre and the contract for shells.
#pragma once

#include "Lib/BaseType.h"

class CommandButton;
class Object;
class SpecialPowerTemplate;
class UnicodeString;

/// TRUE = this building is an arms factory of the contract, *boost comes on top of its DepositAmount (below zero where it earns nothing)
Bool UACyber_boost( const Object *obj, Int base, Int *boost );
Bool UACyber_isPower( const SpecialPowerTemplate *power );
void UACyber_raid( const Object *centre );					///< the button was pressed: the enemies are warned, the money goes later
void UACyber_logicUpdate();									///< once per logic frame: ends the raids, bots raid and sign the contract
void UACyber_describe( const CommandButton *button, UnicodeString& text );	///< drawing only: the present numbers under the text of both buttons
