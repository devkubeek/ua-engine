#pragma once

// UA build: settings of the engine that the page of options reads and writes. Every "set" acts at once and puts the
// value into the preferences it is given; writing the file (pref.write()) stays with the page.
// The size of the picture is in UAScreen.h.

#include "Common/AsciiString.h"
#include "Common/UnicodeString.h"

class OptionPreferences;

enum
{
	UALIMIT_MIN = 30,
	UALIMIT_MAX = 240,
	UALIMIT_DEFAULT = 120,
	UALIMIT_NONE = 1000		///< any number above UALIMIT_MAX means the same
};

/// all of them from Options.ini, once at the start before the screen and the sound are opened
void UASettings_load();

/// "UAFrameLimit": pictures a second, 0 in the file is "no limit". The game itself keeps its 30 steps a second.
Int UASettings_frameLimit();
void UASettings_setFrameLimit( OptionPreferences &pref, Int fps );

/// "UAVSync": yes or no. Some drivers of Windows cannot switch it, and it is not switched during a match: grey the box then.
Bool UASettings_canSwitchVSync();
Bool UASettings_vsync();
void UASettings_setVSync( OptionPreferences &pref, Bool on );

/// "UAMasterVolume": 0 to 100 percent, over music, effects, voices, menu and films
Int UASettings_masterVolume();
void UASettings_setMasterVolume( OptionPreferences &pref, Int percent );

/// "UAGrassAmount": 0 to 100 percent of the tufts, seen within half a second
Int UASettings_grassAmount();
void UASettings_setGrassAmount( OptionPreferences &pref, Int percent );

/// "UALanguage": uk or en, the language of the texts. The choice takes effect at the next start, see UALang.h
Bool UASettings_nextEnglish();
void UASettings_setNextEnglish( OptionPreferences &pref, Bool english );

/// "UAWasd": off, always or capslock. W A S D then move the camera in a match instead of giving orders.
enum UAWasdMode { UAWASD_OFF = 0, UAWASD_ALWAYS, UAWASD_CAPSLOCK };
UAWasdMode UASettings_wasd();
void UASettings_setWasd( OptionPreferences &pref, UAWasdMode mode );
/// for the keyboard: the key the game is to see. "state" is the KEY_STATE_ bits of the event.
UnsignedByte UASettings_mapKey( UnsignedByte key, UnsignedShort state );

/// "UAPauseKey": name of the second pause key without "KEY_", e.g. F9. Without it F9 or UAKeys.ini stays.
AsciiString UASettings_pauseKey();
/// FALSE if there is no key of that name
Bool UASettings_setPauseKey( OptionPreferences &pref, const char *name );
/// once, after the key map is read
void UASettings_applyPauseKey();

/// "UASignalKey": what opens the wheel of quick signals. The usual way is the key left of 1 and the pressed mouse wheel;
/// a chosen key (a KEY_ code) or the wheel alone takes the place of both.
enum { UASIGNALKEY_USUAL = 0, UASIGNALKEY_WHEEL = 0x100 };
Int UASettings_signalKey();
void UASettings_setSignalKey( OptionPreferences &pref, Int key );
/// for the page: "[", "Num 5", "mouse wheel"
UnicodeString UASettings_signalKeyName( Int key );
/// why this key cannot be the one, in the language of the game; null = it can
const WideChar *UASettings_signalKeyRefusal( Int key );

/// how loud 100 percent is: 1.0 is what the game was before. Half of the amplitude is 6 dB less.
const Real UA_FULL_VOLUME = 0.5f;

/// for the sound drivers: what everything is multiplied with
Real UASettings_masterGain();

/// "UASpeedLog = yes": UASpeed.txt next to Options.ini says how long the pictures of a match take, for a player to send.
/// Card, size of the picture and times; no names, no paths, nothing goes over the network. Called once a picture.
void UASettings_speedLogPicture( Int width, Int height );
