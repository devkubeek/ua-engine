// UA build: the light, the air and the colours of the picture for the weather and the hour (UASky.cpp has the table).
#pragma once

#include "GameClient/UAMood.h"

struct UASkyLook
{
	// what the water shows
	float low[3], high[3];		///< the sky near the edge of the land and above
	float glitter[3];			///< the sun or the moon in it
	float puffs;				///< how clearly clouds stand out
	float ripples;
	float glitterLong, glitterWide;	///< size of the streak
	float mirror;				///< how much of banks, trees and bridges
	// what lies on the land
	float beam[3], shade[3];	///< in the light, in the shadow
	float lift;					///< light in the darkest places
	float soft;					///< how fast a shadow gets softer away from the thing
	float strength;				///< strength of all shadows
	float clouds;				///< shadows of the clouds
	float glints;				///< on wet ground
	// what hangs in the air
	float haze[3], far_;
	float fog[3], fogThick, fogTop, fogTorn;
	float smoke;				///< how bright it is
	// the last touch
	float darkTint[3], lightTint[3];
	float colour, contrast, bright;
};

void UASky_of( const UAMood &mood, UASkyLook *look );
void UASky_twilight( float sun );				///< 1, 0 when the moon takes over from the sun: then the light has no direction and there are no shadows
/// Where the sun or the moon shines from in the water and on wet ground: over the far side of the picture, or nobody would ever see it there. way: 0 = it rises, 1 = it sets
void UASky_glitterFrom( const UAMood &mood, float way, float to[3] );
