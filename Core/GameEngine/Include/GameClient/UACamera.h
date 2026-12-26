// UA build: smooth movement of the camera. The player's scrolling starts and stops softly, the height over hills and
// the wheel zoom follow a spring without jumps, and all of it runs on an even clock made from the drawn frames.
// Only the picture at this computer: nothing here may be read by the game logic.
//
// Options.ini: SmoothCamera = no brings the stock movement back (also "smoothcam 0" in the self-test).

#pragma once

#include <algorithm>
#include <math.h>

namespace UACamera
{
	// Seconds. The scroll times say how long it takes to cover 63% of the change of speed.
	constexpr const Real SCROLL_START = 0.07f;		// keys and screen edge
	constexpr const Real SCROLL_STOP = 0.08f;
	constexpr const Real SCROLL_DRAG = 0.045f;		// right button: the hand already gives a soft speed
	constexpr const Real ZOOM_TIME = 0.16f;				// springs: about twice this time to arrive
	constexpr const Real GROUND_TIME = 0.35f;			// height of the ground, camera at rest
	constexpr const Real GROUND_TIME_MOVING = 0.55f;
	constexpr const Real EDGE_TIME = 0.10f;				// back into the map when the zoom moved its border

	// The Rubizh map: one height over the ground for everybody, whatever the screen or the options say. A match starts at
	// the standard height, the wheel only goes closer. For no zoom at all set CLOSEST_HEIGHT = STANDARD_HEIGHT.
	constexpr const Real STANDARD_HEIGHT = 560.0f;		// was about 505 on a 16:9 screen with the default option
	constexpr const Real CLOSEST_HEIGHT = 130.0f;

	inline Bool s_on = TRUE;
	inline Real s_frame = 1.0f / 60.0f;

	/// Once per drawn frame. Frame times jump around by some ms while the screen shows them evenly, so the raw time makes
	/// the ground tremble. One long frame does not make the camera leap.
	inline void tick( Real updateTime )
	{
		const Real t = std::clamp(updateTime, 0.5f * s_frame, 2.0f * s_frame);
		s_frame = std::clamp(s_frame + (t - s_frame) * 0.2f, 0.0005f, 0.1f);
	}

	inline Real frameTime() { return s_frame; }

	/// Speed goes to its target; returns the way made in this frame. Exact, so it is the same at any frame rate.
	inline Real glide( Real &speed, Real target, Real time, Real dt )
	{
		const Real left = expf(-dt / time);
		const Real way = target * dt + (speed - target) * time * (1.0f - left);
		speed = target + (speed - target) * left;
		return way;
	}

	/// Critically damped spring: value goes to target, its speed never jumps. Exact for a target that stands still.
	inline Real spring( Real value, Real target, Real &speed, Real time, Real dt )
	{
		const Real w = 2.0f / time;
		const Real left = expf(-w * dt);
		const Real off = value - target;
		const Real k = speed + w * off;
		speed = (speed - w * k * dt) * left;
		return target + (off + k * dt) * left;
	}
}
