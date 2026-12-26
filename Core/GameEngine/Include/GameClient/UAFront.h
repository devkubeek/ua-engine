// UA build: the main screen of RUBIZH, "the trace of the battle". Behind it lives the end of the last battle: after a victory
// a squad comes past its tank, after a defeat men go away down the road; before the first battle it is the field at dawn.
// The entries stand in a stone lintel along the top, below are the last battle and the one golden button. Pictures: tools/front.
#pragma once

#include "Lib/BaseType.h"
#include "Common/UnicodeString.h"
#include "GameClient/GameWindow.h"

enum UAFrontEntry
{
	UAFRONT_NOTHING = -1,
	UAFRONT_PLAY,				///< the page with everything one can play: UAMenu.h
	UAFRONT_AGAIN,			///< the same armies as in the last battle, starts at once
	UAFRONT_FRIENDS,		///< of the page "Play": the rooms of the network game
	UAFRONT_BOTS,				///< the same: a setup against bots
	UAFRONT_CONTINUE,		///< the same: a saved battle
	UAFRONT_BATTLES,		///< the battles of the last days and their replays: UAMenu.h
	UAFRONT_GUIDE,
	UAFRONT_SETTINGS,
	UAFRONT_EXIT,
	UAFRONT_TABLE,			///< the table of the battle that is shown: UAFront_battle()
	UAFRONT_HINTS,			///< before the first battle: a battle with hints
	UAFRONT_ARMIES,			///< a look at all armies: UAArmory.h
	UAFRONT_MARK				///< this and more: the marks of the last battles, newest first
};

/// the mod has the pictures; without them the older main screen is drawn
Bool UAFront_has();

/// again: what "once more" starts, empty = there is nothing to repeat
void UAFront_draw( const UnicodeString& again );
UAFrontEntry UAFront_at( const UnicodeString& again );		///< under the pointer

/// the stone with the entries alone, over another screen that belongs to it
void UAFront_drawRow( UAFrontEntry open );
UAFrontEntry UAFront_rowAt();					///< the entry of the stone under the pointer

/// the logo at the upper left of a page of the menu, it leads to the main screen. Returns how far the title moves to the right, 0 in a match
Real UAFront_pageLogo();
Bool UAFront_logoMouse( GameWindowMessage msg );		///< before the windows get it. TRUE: it was for the logo
void UAFront_update();						///< the way home, one page after the other

/// another number for every page of the menu, 0 outside of it: the display fades from one to the next
UnsignedInt UAFront_page();
void UAFront_leave();							///< an entry of the main screen was taken: the way to its screen is not shown
Bool UAFront_isLeaving();

/// a click on a mark of a battle: the screen shows that one
void UAFront_show( Int battle );
Int UAFront_battle();						///< which of UAHistory_all() is shown, -1 = there is none
