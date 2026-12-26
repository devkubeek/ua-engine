// UA build: the guide for people who play RUBIZH for the first time (UAGuide.cpp). First a simple understanding
// of what to do (question at the first start, first battle, the line with the next goal at the top), then strategies (second
// battle, offered after the first victory). Hints in any battle, and the page "How to play" (main menu and F1).
// It only reads the match of this computer and gives no orders, so it cannot put a network game out of sync.
// The texts are in tools/guide/texts.txt.
#pragma once

#include "Lib/BaseType.h"

class AsciiString;
class Player;

void UAGuide_open();							///< the page "How to play", from the menu or in a match
Bool UAGuide_isOpen();						///< that page, or a question of the guide
Bool UAGuide_ask();								///< main menu is there: a question at the first start and one after the first victory. TRUE = it is open

void UAGuide_firstBattle();						///< from the main screen into the first battle, with easy enemies and hints

/// for the setup of a match: 1 = the first battle with easy enemies, 2 = the second one about playing together, else 0. Tells it once
Int UAGuide_takeBattle();

Bool UAGuide_isNew();							///< he has not won a battle yet
Bool UAGuide_hints();							///< hints in battle are on
void UAGuide_setHints( Bool on, class OptionPreferences *pref = nullptr );	///< with "pref" the caller writes the file

Bool UAGuide_key( UnsignedByte key, Bool ctrl = FALSE );	///< F1 or Escape pressed; TRUE = used. After Ctrl + F1 the key is a place of the camera
void UAGuide_draw();							///< over all windows, once a picture
void UAGuide_reset();							///< a match ended
Bool UAGuide_hidesPopup( const AsciiString& label );	///< the window with all rules at the start of a match

// what happened in the match
void UAGuide_bought( const Player *who );		///< something from the shop
void UAGuide_sent( const Player *who );			///< a machine for a friend
void UAGuide_finale( Int lostSide );				///< a headquarters fell: 1 = West, 2 = East

void UAGuide_test( const char *what, Int n );	///< self-test: "battle" 1..2, "step" n, "hint" n, "page" n, "ask" 1..2, "close"
