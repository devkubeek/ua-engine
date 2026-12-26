#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/FramePacer.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/OptionPreferences.h"
#include "Common/UASpike.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Gadget.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/MetaEvent.h"
#include "GameClient/UALang.h"
#include "GameClient/UASettings.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/NetworkInterface.h"
#include "WW3D2/rddesc.h"
#include "WW3D2/ww3d.h"

#include <algorithm>
#include <thread>
#include <vector>

static Int s_masterVolume = 100;
static Int s_grassAmount = 100;
static UAWasdMode s_wasd = UAWASD_OFF;
static Bool s_nextEnglish = FALSE;
static AsciiString s_pauseKey;
static Int s_signalKey = UASIGNALKEY_USUAL;

static Int uaPercent( const OptionPreferences &pref, const char *name )
{
	const OptionPreferences::const_iterator it = pref.find(name);
	return it == pref.end() ? 100 : clamp<Int>(0, atoi(it->second.str()), 100);
}

static Int uaSetPercent( OptionPreferences &pref, const char *name, Int percent )
{
	percent = clamp<Int>(0, percent, 100);
	AsciiString text;
	text.format("%d", percent);
	pref[name] = text;
	return percent;
}

static Bool uaInMatch()
{
	return TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
}

static Int uaValidLimit( Int fps )
{
	return fps <= 0 || fps > UALIMIT_MAX ? UALIMIT_NONE : max<Int>(UALIMIT_MIN, fps);
}

/// keys that never can be the one, whatever the key map says
static const WideChar *uaSignalKeyNever( Int key )
{
	static const Int CAMERA[] = { KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_W, KEY_A, KEY_S, KEY_D };
	static const Int LETTERS[] = { KEY_B, KEY_C, KEY_E, KEY_F, KEY_G, KEY_H, KEY_I, KEY_J, KEY_K, KEY_L, KEY_M, KEY_N, KEY_O, KEY_P, KEY_Q, KEY_R, KEY_T, KEY_U, KEY_V, KEY_X, KEY_Y, KEY_Z };
	static const Int GAME[] = { KEY_NONE, KEY_LOST, KEY_ESC, KEY_ENTER, KEY_KPENTER, KEY_BACKSPACE, KEY_SPACE, KEY_TAB, KEY_SYSREQ, KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9, KEY_0,
		KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6, KEY_F7, KEY_F8, KEY_F9, KEY_F10, KEY_F11, KEY_F12 };
	static const Int HELD[] = { KEY_LCTRL, KEY_RCTRL, KEY_LSHIFT, KEY_RSHIFT, KEY_LALT, KEY_RALT, KEY_CAPS, KEY_NUM, KEY_SCROLL };
	for (const Int k : CAMERA)
		if (k == key)
			return UA_T(L"\u0426\u044f \u043a\u043b\u0430\u0432\u0456\u0448\u0430 \u0440\u0443\u0445\u0430\u0454 \u043a\u0430\u0440\u0442\u0443, \u043e\u0431\u0435\u0440\u0438 \u0456\u043d\u0448\u0443", L"This key moves the map, choose another");
	for (const Int k : LETTERS)
		if (k == key)
			return UA_T(L"\u041b\u0456\u0442\u0435\u0440\u0438 \u0432\u0456\u0434\u0434\u0430\u044e\u0442\u044c \u043d\u0430\u043a\u0430\u0437\u0438, \u043e\u0431\u0435\u0440\u0438 \u0456\u043d\u0448\u0443 \u043a\u043b\u0430\u0432\u0456\u0448\u0443", L"Letters give orders, choose another key");
	for (const Int k : GAME)
		if (k == key)
			return UA_T(L"\u0426\u044f \u043a\u043b\u0430\u0432\u0456\u0448\u0430 \u0432\u0436\u0435 \u0437\u0430\u0439\u043d\u044f\u0442\u0430 \u0433\u0440\u043e\u044e, \u043e\u0431\u0435\u0440\u0438 \u0456\u043d\u0448\u0443", L"The game uses this key, choose another");
	for (const Int k : HELD)
		if (k == key)
			return UA_T(L"\u0426\u044f \u043a\u043b\u0430\u0432\u0456\u0448\u0430 \u043f\u0440\u0430\u0446\u044e\u0454 \u0440\u0430\u0437\u043e\u043c \u0437 \u0456\u043d\u0448\u0438\u043c\u0438, \u043e\u0431\u0435\u0440\u0438 \u0456\u043d\u0448\u0443", L"This key works together with others, choose another");
	return nullptr;
}

/// a saved name; one that is unknown or not allowed gives the usual way
static Int uaSignalKeyOf( const AsciiString &name )
{
	Int key = UASIGNALKEY_USUAL;
	if (name.compareNoCase("MOUSE3") == 0) return UASIGNALKEY_WHEEL;
	if (name.compareNoCase("MOUSE4") == 0) return KEY_MOUSE4;
	if (name.compareNoCase("MOUSE5") == 0) return KEY_MOUSE5;
	if (name.compareNoCase("102") == 0) return KEY_102;
	AsciiString full("KEY_");
	full.concat(name);
	for (const LookupListRec *rec = KeyNames; rec->name; rec++)
		if (stricmp(rec->name, full.str()) == 0)
			key = rec->value;
	return uaSignalKeyNever(key) ? (Int)UASIGNALKEY_USUAL : key;
}

void UASettings_load()
{
	OptionPreferences pref;

	// The choice in the game goes before SagePatch.ini, which the launcher writes. "No limit" is a large number and not
	// m_useFpsLimit = FALSE, because a new match and a change of details switch that one on again.
	OptionPreferences::const_iterator it = pref.find("UAFrameLimit");
	if (it != pref.end())
		TheWritableGlobalData->m_framesPerSecondLimit = uaValidLimit(atoi(it->second.str()));
	else if (!TheGlobalData->m_useFpsLimit)
		TheWritableGlobalData->m_framesPerSecondLimit = UALIMIT_NONE;
	TheWritableGlobalData->m_useFpsLimit = TRUE;

	it = pref.find("UAVSync");
	WW3D::Set_VSync(it == pref.end() || it->second.compareNoCase("no") != 0);

	s_masterVolume = uaPercent(pref, "UAMasterVolume");
	s_grassAmount = uaPercent(pref, "UAGrassAmount");

	it = pref.find("UALanguage");
	s_nextEnglish = it != pref.end() && it->second.compareNoCase("en") == 0;
	UALang_englishFlag() = s_nextEnglish != FALSE;

	it = pref.find("UAWasd");
	if (it != pref.end())
		s_wasd = it->second.compareNoCase("always") == 0 ? UAWASD_ALWAYS
			: it->second.compareNoCase("capslock") == 0 ? UAWASD_CAPSLOCK : UAWASD_OFF;

	it = pref.find("UAPauseKey");
	if (it != pref.end())
		s_pauseKey = it->second;

	it = pref.find("UASignalKey");
	s_signalKey = it == pref.end() ? (Int)UASIGNALKEY_USUAL : uaSignalKeyOf(it->second);

	it = pref.find("UASpeedLog");
	if (it != pref.end() && it->second.compareNoCase("yes") == 0 && !UASpike::s_file)
	{
		AsciiString path = TheGlobalData->getPath_UserData();
		path.concat("UASpeed.txt");
		UASpike::s_file = fopen(path.str(), "w");
	}
}

void UASettings_speedLogPicture( Int width, Int height )
{
	if (!UASpike::s_file)
		return;
	static UASpike::Clock::time_point s_last, s_since;
	static std::vector<float> s_ms;
	static Bool s_running = FALSE;
	const UASpike::Clock::time_point now = UASpike::Clock::now();
	if (!uaInMatch() || TheGameLogic->isLoadingMap())
	{
		s_running = FALSE;
		return;
	}
	if (!s_running)
	{
		s_running = TRUE;
		s_last = s_since = now;
		s_ms.clear();
		fprintf(UASpike::s_file, "[SPEED] card %s, picture %d x %d, limit %d, vsync %d, processor threads %u\n",
			WW3D::Get_Render_Device_Desc().Get_Device_Name(), width, height, UASettings_frameLimit(), (Int)UASettings_vsync(),
			std::thread::hardware_concurrency());
		return;
	}
	s_ms.push_back(std::chrono::duration<float, std::milli>(now - s_last).count());
	s_last = now;
	const double seconds = std::chrono::duration<double>(now - s_since).count();
	if (seconds < 5.0)
		return;
	std::sort(s_ms.begin(), s_ms.end());
	const size_t n = s_ms.size();
	fprintf(UASpike::s_file, "[SPEED] step %u: %.1f pictures a second, middle %.1f ms, worst hundredth %.1f ms, worst %.1f ms\n",
		TheGameLogic->getFrame(), n / seconds, s_ms[n / 2], s_ms[n - 1 - n / 100], s_ms[n - 1]);
	fflush(UASpike::s_file);	// also there if the game crashes
	s_ms.clear();
	s_since = now;
	if (ftell(UASpike::s_file) > 8 * 1024 * 1024)	// some hours
	{
		fclose(UASpike::s_file);
		UASpike::s_file = nullptr;
	}
}

Bool UASettings_nextEnglish()
{
	return s_nextEnglish;
}

void UASettings_setNextEnglish( OptionPreferences &pref, Bool english )
{
	s_nextEnglish = english;
	pref["UALanguage"] = english ? "en" : "uk";
}

UAWasdMode UASettings_wasd()
{
	return s_wasd;
}

void UASettings_setWasd( OptionPreferences &pref, UAWasdMode mode )
{
	s_wasd = mode;
	pref["UAWasd"] = mode == UAWASD_ALWAYS ? "always" : mode == UAWASD_CAPSLOCK ? "capslock" : "off";
}

UnsignedByte UASettings_mapKey( UnsignedByte key, UnsignedShort state )
{
	static const UnsignedByte from[4] = { KEY_W, KEY_S, KEY_A, KEY_D };
	static const UnsignedByte to[4] = { KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT };
	static Bool held[4] = { false, false, false, false };	// pressed as an arrow, so it has to come up as one

	Int i = 0;
	while (i < 4 && from[i] != key)
		++i;
	if (i == 4)
		return key;

	if (BitIsSet(state, KEY_STATE_UP))
	{
		const Bool wasArrow = held[i];
		held[i] = false;
		return wasArrow ? to[i] : key;
	}

	if (!BitIsSet(state, KEY_STATE_AUTOREPEAT))
	{
		const Bool on = s_wasd == UAWASD_ALWAYS || (s_wasd == UAWASD_CAPSLOCK && BitIsSet(state, KEY_STATE_CAPSLOCK));
		const GameWindow *focus = TheWindowManager ? TheWindowManager->winGetFocus() : nullptr;
		const Bool typing = focus && BitIsSet(const_cast<GameWindow *>(focus)->winGetStyle(), GWS_ENTRY_FIELD);
		// with Ctrl or Alt it stays a command of the game
		held[i] = on && uaInMatch() && !typing && !(state & (KEY_STATE_CONTROL | KEY_STATE_ALT));
	}
	return held[i] ? to[i] : key;
}

AsciiString UASettings_pauseKey()
{
	return s_pauseKey.isEmpty() ? AsciiString("F9") : s_pauseKey;
}

Bool UASettings_setPauseKey( OptionPreferences &pref, const char *name )
{
	if (!TheMetaMap || !TheMetaMap->setPauseKey(name))
		return FALSE;
	s_pauseKey = name;
	pref["UAPauseKey"] = name;
	return TRUE;
}

void UASettings_applyPauseKey()
{
	if (TheMetaMap && s_pauseKey.isNotEmpty())
		TheMetaMap->setPauseKey(s_pauseKey.str());
}

Int UASettings_signalKey()
{
	return s_signalKey;
}

void UASettings_setSignalKey( OptionPreferences &pref, Int key )
{
	s_signalKey = key;
	AsciiString name("usual");
	if (key == UASIGNALKEY_WHEEL) name = "MOUSE3";
	else if (key == KEY_MOUSE4) name = "MOUSE4";
	else if (key == KEY_MOUSE5) name = "MOUSE5";
	else if (key == KEY_102) name = "102";
	else if (key != UASIGNALKEY_USUAL)
		for (const LookupListRec *rec = KeyNames; rec->name; rec++)
			if (rec->value == key)
				name = rec->name + strlen("KEY_");
	pref["UASignalKey"] = name;		// a name and not the number, the numbers differ between systems
}

UnicodeString UASettings_signalKeyName( Int key )
{
	struct Named { Int key; const WideChar *name; };
	const Named NAMES[] =
	{
		{ UASIGNALKEY_USUAL, UA_T(L"` \u0430\u0431\u043e \u043a\u043e\u043b\u0456\u0449\u0430\u0442\u043a\u043e \u043c\u0438\u0448\u0456", L"` or the mouse wheel") }, { UASIGNALKEY_WHEEL, UA_T(L"\u041a\u043e\u043b\u0456\u0449\u0430\u0442\u043a\u043e \u043c\u0438\u0448\u0456", L"Mouse wheel, pressed") },
		{ KEY_MOUSE4, UA_T(L"\u0411\u0456\u0447\u043d\u0430 \u043a\u043d\u043e\u043f\u043a\u0430 \u043c\u0438\u0448\u0456 1", L"Side mouse button 1") }, { KEY_MOUSE5, UA_T(L"\u0411\u0456\u0447\u043d\u0430 \u043a\u043d\u043e\u043f\u043a\u0430 \u043c\u0438\u0448\u0456 2", L"Side mouse button 2") },
		{ KEY_102, UA_T(L"\u041a\u043b\u0430\u0432\u0456\u0448\u0430 \u0431\u0456\u043b\u044f \u043b\u0456\u0432\u043e\u0433\u043e Shift", L"Key beside the left Shift") },
		{ KEY_TICK, L"`" }, { KEY_MINUS, L"-" }, { KEY_EQUAL, L"=" }, { KEY_BACKSLASH, L"\\" }, { KEY_SLASH, L"/" },
		{ KEY_LBRACKET, UA_T(L"[  (\u0425)", L"[") }, { KEY_RBRACKET, UA_T(L"]  (\u0407)", L"]") }, { KEY_SEMICOLON, UA_T(L";  (\u0416)", L";") },
		{ KEY_APOSTROPHE, UA_T(L"'  (\u0404)", L"'") }, { KEY_COMMA, UA_T(L",  (\u0411)", L",") }, { KEY_PERIOD, UA_T(L".  (\u042e)", L".") },
		{ KEY_INS, L"Insert" }, { KEY_DEL, L"Delete" }, { KEY_HOME, L"Home" }, { KEY_END, L"End" }, { KEY_PGUP, L"Page Up" }, { KEY_PGDN, L"Page Down" },
		{ KEY_KPSTAR, L"Num *" }, { KEY_KPMINUS, L"Num -" }, { KEY_KPPLUS, L"Num +" }, { KEY_KPSLASH, L"Num /" }, { KEY_KPDEL, L"Num ." }
	};
	for (const Named &n : NAMES)
		if (n.key == key)
			return UnicodeString(n.name);
	static const Int PAD[] = { KEY_KP0, KEY_KP1, KEY_KP2, KEY_KP3, KEY_KP4, KEY_KP5, KEY_KP6, KEY_KP7, KEY_KP8, KEY_KP9 };
	UnicodeString name;
	for (Int i = 0; i < 10; ++i)
		if (PAD[i] == key)
			name.format(L"Num %d", i);
	return name;
}

const WideChar *UASettings_signalKeyRefusal( Int key )
{
	if (key == UASIGNALKEY_USUAL || key == UASIGNALKEY_WHEEL)
		return nullptr;
	if (const WideChar *why = uaSignalKeyNever(key))
		return why;
	const MetaMapRec *map = TheMetaMap ? TheMetaMap->getFirstMetaMapRec() : nullptr;
	for (; map; map = map->m_next)
		if (map->m_key == key && map->m_modState == NONE)
			return uaSignalKeyNever(KEY_SPACE);
	return UASettings_signalKeyName(key).isEmpty() ? uaSignalKeyNever(KEY_SPACE) : nullptr;	// a key of another land
}

Int UASettings_frameLimit()
{
	return uaValidLimit(TheGlobalData->m_framesPerSecondLimit);
}

void UASettings_setFrameLimit( OptionPreferences &pref, Int fps )
{
	fps = uaValidLimit(fps);
	AsciiString text;
	text.format("%d", fps == UALIMIT_NONE ? 0 : fps);
	pref["UAFrameLimit"] = text;

	TheWritableGlobalData->m_framesPerSecondLimit = fps;
	TheWritableGlobalData->m_useFpsLimit = TRUE;
	TheFramePacer->setFramesPerSecondLimit(fps);
	// A match that began at the lowest limit ran one step of the game per picture. With more pictures it needs its own clock.
	if (uaInMatch() && !TheNetwork)
		TheFramePacer->configureGameLogicRate(TheFramePacer->getLogicTimeScaleFps());
}

Bool UASettings_canSwitchVSync()
{
	return !uaInMatch() && WW3D::Can_Switch_VSync();
}

Bool UASettings_vsync()
{
	return !WW3D::Can_Switch_VSync() || WW3D::Get_VSync();
}

void UASettings_setVSync( OptionPreferences &pref, Bool on )
{
	if (!UASettings_canSwitchVSync())
		return;
	pref["UAVSync"] = on ? "yes" : "no";
	WW3D::Set_VSync(on);
}

Int UASettings_masterVolume()
{
	return s_masterVolume;
}

void UASettings_setMasterVolume( OptionPreferences &pref, Int percent )
{
	s_masterVolume = uaSetPercent(pref, "UAMasterVolume", percent);
	if (TheAudio)
		TheAudio->applyMasterGain();
}

Int UASettings_grassAmount()
{
	return s_grassAmount;
}

void UASettings_setGrassAmount( OptionPreferences &pref, Int percent )
{
	s_grassAmount = uaSetPercent(pref, "UAGrassAmount", percent);
}

Real UASettings_masterGain()
{
	return UA_FULL_VOLUME * s_masterVolume / 100.0f;
}
