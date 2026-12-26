// UA build: big announcements at the top of the screen on the Rubizh map: a breakthrough, a checkpoint gone,
// a platoon of machines destroyed (UAAnnounce.cpp). They only read the match: nothing here changes the game.
#pragma once

#include "Lib/BaseType.h"

class Object;

void UAAnnounce_logicUpdate();									///< looks at the match, every frame of the game
void UAAnnounce_killed( const Object *killer, const Object *victim );	///< every kill comes here
void UAAnnounce_draw();
Bool UAAnnounce_showing();									///< one is on the screen now
void UAAnnounce_reset();
void UAAnnounce_test( Int what );								///< self-test: show this one now
