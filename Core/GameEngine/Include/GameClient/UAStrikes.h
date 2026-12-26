// UA build, Rubizh map: a superweapon is on its way: a circle on the ground and the seconds that are left (UAStrikes.cpp).
// Only a picture on this computer; what is coming is known to the game logic (UABaseHold.h).
#pragma once

#include <vector>

struct UABorderLine;
struct UAStrike;

void UAStrikes_launched( const UAStrike& strike );					///< words in the list of events, a mark on the small map
void UAStrikes_lines( std::vector<UABorderLine>& lines );			///< the circles, for every picture
void UAStrikes_drawWords();
bool UAStrikes_atHome();											///< one is coming to the base of this player and the screens are down
