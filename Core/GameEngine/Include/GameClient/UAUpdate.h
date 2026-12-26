// UA build: "an update is ready" in the main menu, for the separate game RUBIZH.
// The program that starts the game (starter/ on branch claude/project-thread-7vi0mq of the launcher part) sets
// GENERALSUA_USER_DIR and keeps looking at the update server while the game runs. The two talk through small files there:
//   update.txt      written by the starter: lines "state=available|none", "version=", "mb="
//   update.request  written by the game when the player presses the button; the game then closes, the starter does the rest
// Without the variable GENERALSUA_STARTER (old launcher, self-test) nothing of this happens.
#pragma once

#include "Lib/BaseType.h"

Bool UAUpdate_available();					///< a newer version is waiting: no network match until it is installed
void UAUpdate_draw();						///< the panel at the top right of the main menu
Bool UAUpdate_isOver();						///< the pointer is over the button "update"
void UAUpdate_remind();						///< the player wanted a network match: the panel says why not
Bool UAUpdate_request();					///< TRUE: the wish is written, the game can close
void UAUpdate_shutdown();					///< gives the texts back before the game closes
