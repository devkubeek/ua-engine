#pragma once

// UA build: the battles of the last days. When the table after a battle opens, what it shows goes into a small file on the
// computer of this player (UA_History.txt beside Options.ini) together with a copy of the replay. Nothing is sent anywhere.
// What is older than KEEP_DAYS is removed when the game starts, unless the player marked it; replays that the player saved under a name are never touched.

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"
#include "Common/UnicodeString.h"
#include "GameClient/Color.h"

#include <vector>

struct UABattleRow
{
	Int side = 0;						///< 0 West or the own team, 1 East or the enemies
	Bool own = FALSE;
	UnicodeString name, army;
	Color colour = 0;
	Int killed = 0, lost = 0, razed = 0, earned = 0;
};

struct UABattle
{
	Int won = 0;						///< 1 victory, -1 defeat, 0 left before the end
	Int seconds = 0;
	Bool rubizh = FALSE;		///< West against East, not teams
	Int64 when = 0;					///< clock of the computer, seconds
	Bool keep = FALSE;			///< marked by the player: it does not get old
	UnicodeString map;
	AsciiString replay;			///< name in the folder of replays, empty: none
	std::vector<UABattleRow> rows;
};

enum { UAHISTORY_KEEP_DAYS = 3 };

/// newest first. Read and cleaned once, when it is asked for the first time
const std::vector<UABattle>& UAHistory_all();

/// keeps the battle, its replay is copied from the file that the game wrote last. Fills in when and replay
void UAHistory_add( UABattle *battle, Bool withReplay );

/// the mark of the player on a battle of UAHistory_all()
void UAHistory_keep( Int battle, Bool on );

/// "today 03:25"
UnicodeString UAHistory_when( const UABattle& battle );
UnicodeString UAHistory_when( Int64 when );			///< the same for any time, in seconds

/// The falling headquarters of the match that runs now is saved at this path; UAHistory_add gives the picture to its battle.
/// Empty: this match does not come into the history
AsciiString UAHistory_photoToCome();
/// of a battle; the file need not be there
AsciiString UAHistory_photo( const UABattle& battle );

/// what this player did best, one short line
UnicodeString UAHistory_deed( const UABattle& battle, size_t row );
