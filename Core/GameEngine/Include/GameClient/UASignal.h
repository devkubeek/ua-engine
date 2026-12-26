// UA build, Rubizh map: quick signals between friends (UASignal.cpp). Only the look and the input: the order goes over
// the network as MSG_UA_COALITION with UACOALITION_SIGNAL, a number and a place; every computer writes its own language.
#pragma once

#include "Lib/BaseType.h"

class Player;

/// the first one is a quick tap, the others stand on the wheel clockwise from the top
enum UASignalKind { UASIGNAL_LOOK, UASIGNAL_ATTACK, UASIGNAL_COMING, UASIGNAL_GATHER, UASIGNAL_BACK, UASIGNAL_CAREFUL, UASIGNAL_HELP, UASIGNAL_COUNT };

/// from the game logic of every computer; shows nothing to the other side
void UASignal_show( const Player *from, Int kind, const Coord3D& where );
/// a mouse or key event before anybody else sees it; TRUE: the wheel took it
Bool UASignal_mouse( Int gwm, const ICoord2D& mouse );
Bool UASignal_key( UnsignedByte key, UnsignedByte state );
void UASignal_send( Int kind, const Coord3D& where );
void UASignal_draw();														///< marks, wheel; over the map, under the pointer
void UASignal_reset();
