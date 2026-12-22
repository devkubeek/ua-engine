// UA build: Dota-style pause for network games. Any player presses Shift+P: every peer stops at the same logic frame
// (the network simply holds the next frame), and any player presses it again to go on. The commands travel as
// hidden chat lines, which are handled the moment they arrive, so they still work while the frames are held.
#pragma once

#include "Lib/BaseType.h"

class UnicodeString;

void UAPause_reset();
void UAPause_toggleRequest();                                                         ///< the local player pressed the pause key
Bool UAPause_handleChat(const UnicodeString &text, const UnicodeString &playerName); ///< TRUE if the line was a pause command
Bool UAPause_blocksFrame(UnsignedInt frame);                                         ///< TRUE while the network must hold this frame
Bool UAPause_isActive();
void UAPause_localToggle();                                                           ///< F9 in a game without network: 3 s countdown, then pause or resume
void UAPause_localUpdate();                                                           ///< runs the local countdowns, every client frame
Bool UAPause_banner(UnicodeString &title, UnicodeString &sub);                       ///< TRUE while a pause banner should be on screen

// UA build: team drawing on the minimap, like Dota. Ctrl + drag on the minimap draws a line that the player's allies
// see on their minimap for a few seconds. Strokes travel as hidden chat lines too.
struct Coord3D;
enum { UA_DRAW_MAX_POINTS = 24 };
struct UADrawStroke
{
	Int n;
	Real x[UA_DRAW_MAX_POINTS], y[UA_DRAW_MAX_POINTS];
	UnsignedInt color;
	UnsignedInt startMs;
};
void UADraw_begin(const Coord3D &world);
void UADraw_add(const Coord3D &world);
void UADraw_end();
Bool UADraw_isDrawing();
Int UADraw_strokes(const UADrawStroke **out);   ///< strokes still shown (the one being drawn included); prunes old ones
Real UADraw_alpha(const UADrawStroke &s);       ///< 1 while fresh, fading to 0 at the end of its life

// UA build: team ping, like Dota. Alt + click on the minimap, or on the ground with nothing of yours selected (and the
// stock beacon command too), shows pulsing rings in the player's colour for a moment, on the ground and on the minimap,
// to the player and the allies. No object is created: a ping is a stroke with a single point.
void UAPing_place(const Coord3D &world);
inline Bool UADraw_isPing(const UADrawStroke &s) { return s.n == 1; }
/// Rings of a ping: radius as a share of the full size (0..1) and opacity (0..1) of ring 0 or 1 at this moment.
void UAPing_ring(const UADrawStroke &s, Int ring, Real *radius, Real *alpha);

class Player;
/// The colour a player draws and pings with. On the Rubizh maps armies wear the side's colour, so every player gets
/// a personal one there (shown under the name in the top bar); elsewhere it is the player's own colour.
UnsignedInt UADraw_playerColor(const Player *player);
