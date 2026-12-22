// UA build: the setup screen of the Rubizh map, for the skirmish and for the network room.
// Two sides with three seats each instead of eight rows and spots on the map. The stock gadgets are kept and
// only stand elsewhere, so everything they do (army, bots, money) works as before.
#pragma once

#include "Lib/BaseType.h"

class GameInfo;
class GameWindow;

struct UALobbyParts
{
	const char *layout;				///< "SkirmishGameOptionsMenu.wnd"
	GameWindow *start;				///< the button Start; its parent holds all other gadgets
	GameWindow **player;			///< MAX_SLOTS each; player[0] may be null, then the name entry is used
	GameWindow *name;
	GameWindow **army;
	GameWindow *cash;
	GameWindow *limit;
	Bool network;
};

AsciiString UALobby_map();		///< the Rubizh map, empty when it is not installed (then the stock screen stays)
void UALobby_open();			///< the screen has just been created
void UALobby_close();

/// every frame: gives everybody a seat and a team, puts the gadgets in place. TRUE: seats changed, the others must hear of it
Bool UALobby_update( GameInfo *game, const UALobbyParts& parts );

/// the seat whose button "sit here" was pressed, or -1
Int UALobby_seatOf( const GameWindow *control );
/// the player "who" moves to this seat, a bot there takes his old one. FALSE: a person sits there
Bool UALobby_sit( GameInfo *game, Int who, Int seat );
