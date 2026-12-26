// UA build: day, night and rain on the Rubizh map (UAWeather.cpp).
#pragma once

#include "Lib/BaseType.h"
#include "GameClient/UAMood.h"

class Object;

// ---- game logic: the same on every computer, depends only on the frame and the seed of the match
void UAWeather_logicUpdate();						///< once per logic frame, right after the scripts
Int UAWeather_night();								///< number of the night, -1 = it is day
Real UAWeather_vision( const Object *obj );			///< share of the normal sight range
Real UAWeather_scout( const Object *obj );			///< share of the normal range in which it opens the map: artillery needs scouts
Real UAWeather_speed( Int appearance );				///< share of the normal speed of those on foot, by LocomotorAppearance; vehicles: UAMud.h
Bool UAWeather_mud();								///< soft ground is wet now

// ---- the look: only what this player sees
void UAWeather_drawWorld();							///< every rendered frame, between the world and the interface
void UAWeather_loaded();								///< a saved match has just been loaded
void UAWeather_force( Bool night, Real value );		///< self-test: fix the darkness or the rain, below 0 = as in the game
Bool UAWeather_rainSounds();
void UAWeather_forceHour( Real value );				///< self-test: place of the sun, 0..1
Bool UAWeather_shadowColor( UnsignedInt *colour );	///< strength of the shadows now; FALSE = as the map has it
void UAWeather_look( Real *night, Real *rain );		///< 0..1 each, for the colours of the picture; 0 where there is no weather
void UAWeather_mood( UAMood *mood );				///< the same with all that only the picture has: fog, clouds, evening, lightning
void UAWeather_forceMood( const char *name, Real value );	///< self-test: fog, cloudy, gold, dusk, flash; below 0 = as in the game
Bool UAWeather_sun( Coord3D *to );					///< towards the sun or the moon at this very moment, length 1; the light of the ground follows in steps. FALSE: the map has its own sun
Bool UAWeather_between( Real c[3] );				///< the light of the ground is filled in in small steps: what is missing to the light of this very moment (red, green, blue). FALSE: no shaders to add it
Real UAWeather_twilight();							///< 1, and 0 in the moment when the moon takes over from the sun on the other side of the sky: no shadows then
Real UAWeather_way();								///< how far the sun or the moon has gone, 0 = it rises, 1 = it sets
Bool UAWeather_active();							///< is this a match with our weather (the Rubizh map)
enum UAWeatherSign { UASIGN_SUN, UASIGN_MOON, UASIGN_DUSK, UASIGN_CLOUD, UASIGN_RAIN, UASIGN_STORM, UASIGN_MIST, UASIGN_COUNT };
Int UAWeather_sign( Int *next, Int *left );		///< what the sky does now, as one sign; what comes next and in how many seconds. The same for everybody, -1 = no weather here
void UAWeather_drawSky( const IRegion2D& r );		///< sky behind the clock of the match

// ---- parts of our picture that can be switched off in the options for slow computers
enum { UALOOK_CORNERS = 0, UALOOK_GLOW, UALOOK_BOXES, UALOOK_SUN = UALOOK_BOXES, UALOOK_AIR, UALOOK_WET, UALOOK_GROUND, UALOOK_SHADOWS, UALOOK_MOOD, UALOOK_GRAIN, UALOOK_WATER, UALOOK_CULL, UALOOK_FIRE, UALOOK_SMOKE, UALOOK_COUNT };	///< the first UALOOK_BOXES have a box in the options menu
Bool UALook_on( Int what );
void UALook_set( Int what, Bool on );
const char *UALook_name( Int what );		///< its name in Options.ini
Real UALook_deep();							///< 0..1: how much deeper and cooler shadows are by day and in the evening (UAShadowDepth in Options.ini, percent)
void UALook_setDeep( Real value );
Real UALook_hull();							///< 0..1: how much vehicles and soldiers in the sun keep the colour of their paint (UAHullColour in Options.ini, percent)
void UALook_setHull( Real value );

class AudioEventRTS;
void UAWeather_fire( UnsignedInt key, UnsignedInt object, const Coord3D &at, Bool strong );	///< something burns there in this picture: the nearest few are heard
void UAWeather_fireSounds();		///< once a picture, before the fires of that picture are told
void UAWeather_fireJet( UnsignedInt object );	///< the ammunition of this wreck goes up
void UAWeather_farBattle( const AudioEventRTS *event );	///< a gun or an explosion beyond earshot: this player hears it as thunder of the front
