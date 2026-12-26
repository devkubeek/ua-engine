#pragma once

// UA build: the look of an army. One paint for all its vehicles, only to the eye: nobody gets stronger by it.
// It is earned by battles on Rubizh with that army and chosen on the screen "Armies" (UAArmory.h). What was earned and chosen
// lies in UA_Looks.txt beside Options.ini. At the start of a match every computer tells the others its look through MSG_UA_COALITION
// (UACOALITION_LOOK); it is drawn only and never read by the logic of the game.
// The paint itself is put on by UAPaint.cpp. In the colour of a model the look stands in the alpha byte: 255 - look.

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"
#include "Common/UnicodeString.h"

class Object;
class Player;

enum { UASKIN_PLAIN, UASKIN_COUNT = 4, UASKIN_ARMIES = 8 };		// look 1, 2 and 3 are the paints of each army, see the table in UASkin.cpp

struct UASkinPaint
{
	const WideChar *name, *nameEn;
	UnsignedByte tone[3][3];		///< dark, middle, bright
	Real power, worn;						///< how flat the old light becomes; how much has come off
};
const UASkinPaint& UASkin_paint( Int army, Int look );			///< army: place in the table

Bool UASkin_has( const AsciiString& faction );								///< this army has paints
Bool UASkin_earned( const AsciiString& faction, Int look );
UnicodeString UASkin_name( const AsciiString& faction, Int look );
Int UASkin_army( const AsciiString& faction );									///< place in the table, -1 = has no paints
UnicodeString UASkin_howTo( const AsciiString& faction, Int look );		///< what has still to be done for it, empty = earned
Int UASkin_chosen( const AsciiString& faction );
void UASkin_choose( const AsciiString& faction, Int look );				///< an earned one, kept on this computer
Int UASkin_gear( const AsciiString& faction );									///< what the soldiers of the army wear besides in the screen, bits of UADiorama.h
void UASkin_wear( const AsciiString& faction, Int gear );				///< kept on this computer, in UA_Gear.txt
void UASkin_battle( const AsciiString& faction, Int won );					///< a battle on Rubizh ended: 1 victory, -1 defeat, 0 left

// ---- in a match
void UASkin_draw();																		///< every picture: tells the others once
void UASkin_set( const Player *player, Int look );							///< the word of a player arrived
Int UASkin_of( const Object *object );												///< 0 for all that is not a vehicle or aircraft

/// colour of a model with the look in it
inline Int UASkin_color( Int color, Int look ) { return (color & 0xffffff) ? (Int)((color & 0xffffff) | (UnsignedInt)(255 - look) << 24) : color; }
inline Int UASkin_inColor( Int color ) { const Int n = 255 - (Int)((UnsignedInt)color >> 24); return n > 0 && n < UASKIN_COUNT ? n : 0; }

/// set by the device: a paint is prepared little by little, so that the first machine does not hold the picture
extern void (*g_uaPaintWarm)( Int army, Int look );

/// self-test: all looks are earned
void UASkin_testAll();
