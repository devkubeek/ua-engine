// UA build: every army of Rubizh speaks its own language (UAVoice.cpp).
#pragma once

#include "Lib/BaseType.h"

class AudioEventRTS;

Bool UAVoice_own( const AudioEventRTS *asked, AudioEventRTS *own );	///< TRUE = this is said instead, by a voice of the army that owns the unit
void UAVoice_said( const AudioEventRTS *own );						///< remember the line, so that it is not said twice in a row
