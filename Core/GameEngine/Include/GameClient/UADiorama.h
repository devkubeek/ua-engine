#pragma once

// UA build: one machine of an army on a small field of its own, in a chosen weather. The screen "Armies" (UAArmory.cpp) says what
// stands there, the device draws it (W3DDevice/GameClient/UADiorama.cpp). It belongs to the menu and knows nothing of a match.

#include "Lib/BaseType.h"

class ThingTemplate;

enum UADioramaWeather
{
	UADIO_DAY,
	UADIO_EVENING,
	UADIO_NIGHT,
	UADIO_RAIN,
	UADIO_FOG,
	UADIO_COUNT
};

struct UADiorama
{
	const ThingTemplate *thing;		///< null: nothing is shown and everything is given back
	UADioramaWeather weather;
	Real yaw, pitch;				///< radians: the machine turns, the camera goes up
	Real zoom;						///< 1 = the whole machine
	Int color;						///< of the army, 0xAARRGGBB
	Bool flies, house;				///< what flies is shown high in the sky
	const char *model, *animation;	///< the map gives this thing another body than the rules; null = as in the rules
	Bool calm;						///< nothing sways
	Int look;						///< 0 = as it leaves the factory, more = as it looks once bought better, see g_uaDioramaLooks
	const ThingTemplate *man;		///< a soldier who leans at the machine in the hall, null = nobody
	const char *manModel, *manAnimation;
	Bool manNear;					///< the camera is with him and not with the machine; zoom: 1 = all of him, more = his face
	Int gear;						///< what the soldier wears besides, UAWEAR_GLASSES and so on
	Color ground, groundHigh;		///< a tile: the colours it lies on, below and above
};

/// over the whole display, below what is drawn later. FALSE: there is no model
typedef Bool (*UADioramaDraw)( const UADiorama& what );
extern UADioramaDraw g_uaDioramaDraw;		///< set by the device, null without one

/// the detailed models this machine has, the plain one first; returns how many, at most UADIO_LOOKS
enum { UADIO_LOOKS = 4 };
typedef Int (*UADioramaLooks)( const ThingTemplate *thing, AsciiString models[UADIO_LOOKS] );
extern UADioramaLooks g_uaDioramaLooks;

/// things a detailed soldier can put on; each is a model of its own on his bones. Glasses and goggles both cover the eyes
enum { UAWEAR_GLASSES = 1, UAWEAR_GOGGLES = 2, UAWEAR_NIGHT = 4, UAWEAR_HELMET = 8 };
/// what there is for this soldier while he wears that; model: the body of the map, null = as in the rules
typedef Int (*UADioramaGear)( const ThingTemplate *man, const char *model, Int worn );
extern UADioramaGear g_uaDioramaGear;

/// the same machine small and still in a rectangle of the display, over what is drawn already; tile: 0..3, each with a colour of its own
typedef void (*UADioramaTile)( const UADiorama& what, Int tile, Int x, Int y, Int w, Int h );
extern UADioramaTile g_uaDioramaTile;
