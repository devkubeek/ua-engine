// UA build: day, night and rain on the Rubizh map (UAWeather.cpp).
#pragma once

#include "Lib/BaseType.h"

class Object;

// ---- game logic: the same on every computer, depends only on the frame and the seed of the match
void UAWeather_logicUpdate();						///< once per logic frame, right after the scripts
Real UAWeather_vision( const Object *obj );			///< share of the normal sight range
Real UAWeather_speed( Int appearance );				///< share of the normal speed, by LocomotorAppearance

// ---- the look: only what this player sees
void UAWeather_drawWorld();							///< every rendered frame, between the world and the interface
void UAWeather_look( Real *night, Real *rain );		///< 0..1 each, for the colours of the picture; 0 where there is no weather
void UAWeather_drawSky( const IRegion2D& r );		///< sky behind the clock of the match
struct UALamp { Coord3D pos; Real power; };
Int UAWeather_lamps( UALamp *out, Int most );		///< lamps near the camera that shine now
