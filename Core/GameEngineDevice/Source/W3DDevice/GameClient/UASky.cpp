// UA build: the light, the air and the colours of the picture for the weather and the hour.
#include "W3DDevice/GameClient/UASky.h"

#include <math.h>

namespace
{
	enum { NUMBERS = sizeof(UASkyLook) / sizeof(float) };
	static_assert(sizeof(UASkyLook) == NUMBERS * sizeof(float), "only numbers");

	//                         low sky               high sky              glitter               puffs ripl  long  wide  mirror
	//                         beam                  shade                 lift    soft    small  clouds glints
	//                         haze                  far    fog                   thick top  torn  smoke
	//                         dark tint             light tint            colour contrast bright
	const UASkyLook DAY = {    { 0.50f, 0.59f, 0.66f }, { 0.17f, 0.31f, 0.50f }, { 1.00f, 0.93f, 0.78f }, 0.75f, 0.19f, 0.24f, 0.085f, 0.62f,
	                           { 1.84f, 1.57f, 1.20f }, { 0.43f, 0.51f, 0.66f }, 0.080f, 0.075f, 0.96f, 0.40f, 0.80f,
	                           { 0.74f, 0.69f, 0.60f }, 0.62f, { 0.80f, 0.81f, 0.80f }, 0.0f, 0.30f, 0.7f, 1.00f,
	                           { 0.99f, 1.00f, 1.02f }, { 1.02f, 1.00f, 0.98f }, 1.02f, 0.30f, 1.32f };
	const UASkyLook GOLD = {   { 0.42f, 0.46f, 0.47f }, { 0.13f, 0.30f, 0.62f }, { 0.80f, 0.62f, 0.36f }, 0.90f, 0.17f, 0.34f, 0.085f, 0.62f,
	                           { 2.08f, 1.52f, 0.88f }, { 0.41f, 0.49f, 0.66f }, 0.080f, 0.080f, 0.98f, 0.30f, 1.00f,
	                           { 0.76f, 0.67f, 0.55f }, 0.68f, { 0.82f, 0.75f, 0.65f }, 0.0f, 0.30f, 0.7f, 1.02f,
	                           { 0.99f, 1.00f, 1.02f }, { 1.02f, 1.00f, 0.98f }, 0.94f, 0.30f, 1.35f };
	const UASkyLook DUSK = {   { 0.46f, 0.42f, 0.44f }, { 0.16f, 0.29f, 0.54f }, { 0.52f, 0.35f, 0.24f }, 0.80f, 0.15f, 0.36f, 0.090f, 0.62f,
	                           { 1.70f, 1.12f, 0.80f }, { 0.48f, 0.54f, 0.70f }, 0.080f, 0.090f, 0.95f, 0.16f, 0.95f,
	                           { 0.56f, 0.49f, 0.50f }, 0.72f, { 0.60f, 0.56f, 0.58f }, 0.10f, 0.28f, 0.7f, 0.80f,
	                           { 0.99f, 1.00f, 1.02f }, { 1.02f, 1.00f, 0.98f }, 0.92f, 0.28f, 1.22f };
	const UASkyLook CLOUDY = { { 0.56f, 0.59f, 0.62f }, { 0.36f, 0.40f, 0.45f }, { 0.34f, 0.35f, 0.36f }, 0.55f, 0.17f, 0.30f, 0.60f, 0.55f,
	                           { 1.13f, 1.12f, 1.12f }, { 0.76f, 0.81f, 0.90f }, 0.060f, 0.200f, 0.70f, 0.10f, 0.50f,
	                           { 0.62f, 0.65f, 0.68f }, 0.72f, { 0.70f, 0.73f, 0.75f }, 0.0f, 0.30f, 0.7f, 0.86f,
	                           { 0.96f, 0.99f, 1.06f }, { 1.02f, 1.00f, 0.98f }, 0.90f, 0.27f, 1.17f };
	const UASkyLook FOG = {    { 0.72f, 0.74f, 0.75f }, { 0.62f, 0.66f, 0.69f }, { 0.22f, 0.21f, 0.18f }, 0.10f, 0.06f, 0.30f, 0.60f, 0.30f,
	                           { 1.18f, 1.15f, 1.08f }, { 0.84f, 0.88f, 0.94f }, 0.050f, 0.240f, 0.60f, 0.08f, 0.20f,
	                           { 0.76f, 0.78f, 0.78f }, 0.95f, { 0.78f, 0.80f, 0.81f }, 0.56f, 0.13f, 0.9f, 0.95f,
	                           { 0.99f, 1.00f, 1.03f }, { 1.02f, 1.00f, 0.97f }, 0.88f, 0.24f, 1.15f };
	const UASkyLook RAIN = {   { 0.40f, 0.44f, 0.48f }, { 0.25f, 0.29f, 0.34f }, { 0.30f, 0.32f, 0.35f }, 0.40f, 0.24f, 0.30f, 0.80f, 0.40f,
	                           { 1.18f, 1.21f, 1.24f }, { 0.92f, 0.99f, 1.08f }, 0.055f, 0.220f, 0.62f, 0.06f, 0.14f,
	                           { 0.47f, 0.52f, 0.57f }, 1.05f, { 0.56f, 0.60f, 0.64f }, 0.0f, 0.30f, 0.6f, 0.62f,
	                           { 0.92f, 0.99f, 1.10f }, { 0.98f, 1.00f, 1.02f }, 0.88f, 0.29f, 1.34f };
	const UASkyLook NIGHT = {  { 0.105f, 0.145f, 0.225f }, { 0.035f, 0.055f, 0.105f }, { 0.66f, 0.74f, 0.88f }, 0.60f, 0.17f, 0.55f, 0.13f, 0.50f,
	                           { 1.88f, 1.95f, 1.92f }, { 1.02f, 1.15f, 1.32f }, 0.060f, 0.080f, 0.72f, 0.12f, 0.75f,
	                           { 0.150f, 0.185f, 0.250f }, 0.70f, { 0.21f, 0.25f, 0.32f }, 0.22f, 0.24f, 0.8f, 0.36f,
	                           { 0.88f, 0.97f, 1.14f }, { 1.01f, 1.01f, 1.02f }, 1.00f, 0.32f, 1.02f };
	const UASkyLook NIGHT_DULL = { { 0.080f, 0.100f, 0.140f }, { 0.045f, 0.060f, 0.090f }, { 0.10f, 0.11f, 0.13f }, 0.30f, 0.22f, 0.40f, 0.60f, 0.35f,
	                           { 1.50f, 1.60f, 1.66f }, { 1.20f, 1.32f, 1.50f }, 0.055f, 0.200f, 0.60f, 0.05f, 0.14f,
	                           { 0.130f, 0.155f, 0.195f }, 0.95f, { 0.19f, 0.22f, 0.27f }, 0.10f, 0.28f, 0.7f, 0.30f,
	                           { 0.88f, 0.98f, 1.12f }, { 0.99f, 1.01f, 1.03f }, 0.88f, 0.28f, 1.00f };

	void towards( UASkyLook *a, const UASkyLook &b, float k )
	{
		if (k <= 0.0f)
			return;
		float *x = (float *)a;
		const float *y = (const float *)&b;
		for (int i = 0; i < NUMBERS; ++i)
			x[i] += (y[i] - x[i]) * k;
	}
}

void UASky_of( const UAMood &m, UASkyLook *look )
{
	*look = DAY;
	towards(look, GOLD, m.gold);
	towards(look, DUSK, m.dusk);
	towards(look, CLOUDY, m.cloudy);
	towards(look, FOG, m.fog);
	towards(look, RAIN, m.rain);
	if (m.night > 0.0f)
	{
		UASkyLook dark = NIGHT;
		const float dull = m.rain > m.cloudy ? m.rain : m.cloudy;
		towards(&dark, NIGHT_DULL, dull);
		if (m.fog > 0.0f)
			dark.fogThick += (0.42f - dark.fogThick) * m.fog;
		towards(look, dark, m.night);
	}
	// lightning: cold light over everything for a moment, never a white screen
	const float f = m.flash * 0.55f;
	for (int i = 0; i < 3; ++i)
	{
		const float cold = 0.85f + 0.15f * i;
		look->beam[i] *= 1.0f + 0.55f * f * cold;
		look->shade[i] *= 1.0f + 0.75f * f * cold;
		look->haze[i] *= 1.0f + 0.9f * f * cold;
		look->low[i] *= 1.0f + 1.4f * f;
		look->high[i] *= 1.0f + 1.4f * f;
	}
	look->smoke *= 1.0f + 0.8f * f;
}

void UASky_glitterFrom( const UAMood &m, float way, float to[3] )
{
	const float low = m.gold > m.dusk ? m.gold : m.dusk;
	const float x = (way - 0.5f) * -0.70f, z = 0.62f - 0.22f * low - 0.06f * m.night, y = sqrtf(1.0f - z * z - x * x);
	to[0] = x; to[1] = y; to[2] = z;
}
