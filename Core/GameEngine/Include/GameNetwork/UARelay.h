// UA build: "our own online". When the launcher passes GENERALSUA_RELAY (a wss:// address), every UDP socket of the game
// goes through a small relay server instead of the local network. Each game picks a virtual address (100.64.0.0/10), and
// the relay passes packets between the games of the room, broadcasts included, so the LAN lobby works over the internet.
#pragma once

#include "Lib/BaseType.h"

enum UARelayState { UARELAY_OFF, UARELAY_CONNECTING, UARELAY_ONLINE };

Bool UARelay_enabled();
UnsignedInt UARelay_virtualIP();                       ///< this game's address, host byte order; 0 when the relay is off
UARelayState UARelay_state();
void UARelay_bind(UnsignedShort port);
void UARelay_close(UnsignedShort port);
Int UARelay_write(const unsigned char *msg, UnsignedInt len, UnsignedInt ip, UnsignedShort port, UnsignedShort localPort);
Int UARelay_read(unsigned char *msg, UnsignedInt capacity, UnsignedShort localPort, UnsignedInt *ip, UnsignedShort *port);
