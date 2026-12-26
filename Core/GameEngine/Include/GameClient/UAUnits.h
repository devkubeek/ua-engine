// UA build, Rubizh map: units ("взводи"). Every four tanks from the factory become a numbered unit by themselves, and the
// player's own groups (Ctrl + number) stand in the same row of tiles above the middle plate. A click on a tile or its number
// selects the unit. All of it lives on this player's computer: only the usual orders of selection go to the others.
#pragma once

#include "Lib/BaseType.h"
#include "Common/GameType.h"

class Drawable;
class Object;
class OptionPreferences;
struct IRegion2D;
struct ICoord2D;

/// once a picture, over the interface: the row of tiles. FALSE = nothing to show
void UAUnits_draw();
/// more than one thing is selected: its kinds in the place of the portrait, each machine in the place of the health bar
void UAUnits_drawSelection( const IRegion2D& portrait, const IRegion2D& health );
/// a mouse event before the windows get it; TRUE = used
Bool UAUnits_mouse( Int msg, const ICoord2D& mouse );
/// a number key: selects the unit, the second press looks at it. FALSE = the unit is a group of the engine, or there is none
Bool UAUnits_key( Int number );
/// the camera goes to the unit; FALSE as above
Bool UAUnits_look( Int number );
/// the others of the unit of this machine that can be selected now; only for units that formed by themselves
void UAUnits_mates( const Object *obj, std::list<Drawable *> *add );
/// number of the unit or group of a thing of this player, 0 = none
Int UAUnits_numberOf( ObjectID id );
/// a match ended
void UAUnits_reset();

/// the setting: units form by themselves
Bool UAUnits_auto();
void UAUnits_setAuto( Bool on, OptionPreferences *pref );
