// UA build: day, night and rain on the Rubizh map (UAWeather.cpp).
#pragma once

#include "Lib/BaseType.h"

class Object;

// ---- game logic: the same on every computer, depends only on the frame and the seed of the match
void UAWeather_logicUpdate();						///< once per logic frame, right after the scripts
Int UAWeather_night();								///< number of the night, -1 = it is day
Real UAWeather_vision( const Object *obj );			///< share of the normal sight range
Real UAWeather_scout( const Object *obj );			///< share of the normal range in which it opens the map: artillery needs scouts
Real UAWeather_speed( Int appearance );				///< share of the normal speed, by LocomotorAppearance

// ---- the look: only what this player sees
void UAWeather_drawWorld();							///< every rendered frame, between the world and the interface
void UAWeather_force( Bool night, Real value );		///< self-test: fix the darkness or the rain, below 0 = as in the game
Bool UAWeather_rainSounds();
void UAWeather_forceHour( Real value );				///< self-test: place of the sun, 0..1
Bool UAWeather_shadowColor( UnsignedInt *colour );	///< strength of the shadows now; FALSE = as the map has it
void UAWeather_look( Real *night, Real *rain );		///< 0..1 each, for the colours of the picture; 0 where there is no weather
void UAWeather_drawSky( const IRegion2D& r );		///< sky behind the clock of the match

// ---- parts of our picture that can be switched off in the options for slow computers
enum { UALOOK_CORNERS = 0, UALOOK_GLOW, UALOOK_COUNT };
Bool UALook_on( Int what );
void UALook_set( Int what, Bool on );
const char *UALook_name( Int what );		///< its name in Options.ini
