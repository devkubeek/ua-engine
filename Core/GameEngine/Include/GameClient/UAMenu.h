#pragma once

// UA build: the pages of ours that lie over the main screen: "Play" with a few large pictures to choose from, and "My battles"
// with the battles of the last days, their tables and replays. Neither is more than one step from the main screen, and what
// "Play" opens comes back to it.

#include "Lib/BaseType.h"
#include "GameClient/UAFront.h"

void UAMenu_play();
void UAMenu_battles( Int battle = 0 );		///< of UAHistory_all(): the one that is chosen

Bool UAMenu_isOpen();
Bool UAMenu_key( UnsignedByte key );		///< Escape closes the page. TRUE: used

/// what was chosen on the page before it closed; the main screen asks for it and does it. Once
UAFrontEntry UAMenu_takeEntry();

/// the main screen came up: the page is shown again from which he went away. TRUE: it is
Bool UAMenu_back();
/// a match begins: after it the main screen itself is shown
void UAMenu_forget( Bool all = FALSE );

/// for tests: -2 watches the replay of the first battle, -1 "Play", 0 and more a battle
void UAMenu_test( Int what );
