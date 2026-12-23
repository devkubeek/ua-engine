// UA build: the weather and the hour as the picture shows them (UAWeather.cpp works them out). Only the look: the game knows night and rain alone.
#pragma once

struct UAMood
{
	float night, rain;			///< as the game has them, 0..1
	float fog;					///< morning fog on the river and in the hollows
	float cloudy;				///< a closed sky: hardly any shadows
	float gold, dusk;			///< the warm evening, and the last minute before the night
	float flash;				///< lightning
};
