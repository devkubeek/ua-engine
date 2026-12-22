// UA build: a prize of the airfield on the Rubizh map. Used once, it makes all superweapons of its owner ready at once.
#pragma once

#include "Lib/BaseType.h"

class Player;
class SpecialPowerTemplate;

Bool UASuperReset_isPower( const SpecialPowerTemplate *power );
Int UASuperReset_count( const Player *player );				///< how many the player has
void UASuperReset_give( Player *player );					///< game logic: took the crate
void UASuperReset_use( Player *player );					///< game logic: pressed the button
void UASuperReset_logicUpdate();							///< once per logic frame: a new match, and the bots
