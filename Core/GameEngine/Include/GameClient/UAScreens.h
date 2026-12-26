#pragma once

// UA build: our layout of the stock screens. Their windows keep names and work, only place and look are ours, so it does not
// matter where a .wnd puts them. Rules for every screen: title top left with a yellow bar, "back" bottom left, the one yellow
// button bottom right, Escape goes one step back.

#include "Lib/BaseType.h"
#include "Common/UnicodeString.h"

class WindowLayout;
class GameWindow;
class GameInfo;

/// the saved battles, at the end of the init of their page: "Continue" of the menu, or over the pause of a match
void UAScreens_saves( WindowLayout *layout, Bool overBattle );
Bool UAScreens_hasSaves();								///< there is something to continue
UnicodeString UAScreens_saveName();				///< "Rubizh 26.12 03:25"

/// the network game: rooms, who is here, chat. At the end of the init of its page
void UAScreens_online( WindowLayout *layout );
void UAScreens_direct( WindowLayout *layout );	///< the page "By address" of it

/// any message or question of the game, once its words and buttons are set. page: the .wnd it was made of; harm: "yes" cannot be taken back
void UAScreens_message( GameWindow *box, const char *page, const UnicodeString& title, const UnicodeString& body, Bool harm );

/// the load screen of a battle: our own drawing in place of the windows below root. FALSE: the mod has no picture for it
Bool UAScreens_load( GameWindow *root, GameInfo *game );
void UAScreens_loadProgress( Int slot, Int percent );
void UAScreens_loadDone();

/// the result of a battle, at the end of the init of its page. again: "once more" starts the same battle against bots
void UAScreens_score( WindowLayout *layout, Bool again, Bool chat );

/// the pause menu, when it opens. saves: the page with saved battles
void UAScreens_pause( WindowLayout *layout, Bool saves );

/// after the question about leaving was asked: its answers say what they do, the yellow one stays
void UAScreens_leaveQuestion( Bool match );
