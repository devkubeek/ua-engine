// UA build: sparks over the fires and ash that floats through the battle (UAEmbers.cpp). Only the look.
#pragma once

struct UAFire { float x, y, z, size; };		///< size: 1 = a burning vehicle

struct UAEmbersLook
{
	float view[16], projection[16];		///< as Direct3D has them
	float eye[3];
	float seconds;
	float bright;						///< of the ash, 1 by day
	float rain;
};

void UAEmbers_draw( const UAEmbersLook &look, const UAFire *fires, int count );
void UAEmbers_release();
