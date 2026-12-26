// UA build, Rubizh map: contributions of the member states, the income of the army of NATO (its command center).
#pragma once

#include "Lib/BaseType.h"

class CommandButton;
class Object;
class UnicodeString;

/// TRUE = this building is paid by contributions, *boost comes on top of its DepositAmount (below zero where it earns nothing)
Bool UAAlliance_boost( const Object *obj, Int base, Int *boost );
void UAAlliance_logicUpdate();																							///< once per logic frame: bots buy the steps
void UAAlliance_describe( const CommandButton *button, UnicodeString& text );	///< drawing only: the present state under the text of the two steps
