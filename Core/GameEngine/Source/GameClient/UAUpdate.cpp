// UA build: "an update is ready" in the main menu (UAUpdate.h).

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "GameClient/Display.h"
#include "GameClient/UALang.h"
#include "GameClient/UAScenes.h"
#include "GameClient/UAUpdate.h"

#include <cstdlib>

namespace
{
	const UnsignedInt LOOK_EVERY = 2000, REMIND_FOR = 6000;	// milliseconds
	const Real PANEL[4] = { 930.0f, 82.0f, 310.0f, 48.0f }, BUTTON[4] = { 1130.0f, 90.0f, 102.0f, 32.0f };	// under the row of entries, at the right of 1280 x 720

	Bool s_available = FALSE, s_failed = FALSE;
	UnicodeString s_version, s_size;
	UnsignedInt s_lookedAt = 0, s_remindedAt = 0;

	Bool started()
	{
		static const Bool s_on = getenv("GENERALSUA_STARTER") != nullptr;
		return s_on;
	}

	AsciiString path( const char *name )
	{
		AsciiString p = TheGlobalData->getPath_UserData();
		p.concat(name);
		return p;
	}

	/// only plain letters: the file holds a version and a number
	UnicodeString plain( const char *s )
	{
		UnicodeString out;
		for (Int i = 0; s[i] >= 32 && s[i] < 127 && i < 24; ++i)
			out.concat((WideChar)s[i]);
		return out;
	}

	void look()
	{
		const UnsignedInt now = timeGetTime();
		if (s_lookedAt && now - s_lookedAt < LOOK_EVERY)
			return;
		s_lookedAt = now ? now : 1;
		s_available = FALSE;	// no file or no network: play on
		FILE *f = fopen(path("update.txt").str(), "r");
		if (!f)
			return;
		char row[128];
		while (fgets(row, sizeof(row), f))
		{
			if (strncmp(row, "state=available", 15) == 0)
				s_available = TRUE;
			else if (strncmp(row, "version=", 8) == 0)
				s_version = plain(row + 8);
			else if (strncmp(row, "mb=", 3) == 0)
				s_size = plain(row + 3);
		}
		fclose(f);
	}
}

Bool UAUpdate_available()
{
	if (!started() || !TheGlobalData)
		return FALSE;
	look();
	return s_available;
}

Bool UAUpdate_isOver()
{
	return UAUpdate_available() && uakit::isOver(BUTTON[0], BUTTON[1], BUTTON[2], BUTTON[3]);
}

void UAUpdate_remind()
{
	const UnsignedInt now = timeGetTime();
	s_remindedAt = now ? now : 1;
}

void UAUpdate_draw()
{
	using namespace uakit;
	if (!UAUpdate_available() || !TheDisplay)
		return;
	const Bool remind = s_remindedAt && timeGetTime() - s_remindedAt < REMIND_FOR;
	panel(PANEL[0], PANEL[1], PANEL[2], PANEL[3], GameMakeColor(9, 15, 11, 225), 0.0f, remind || s_failed);
	const Real on = glow("update", UAUpdate_isOver());
	const Real drop = plate(BUTTON[0], BUTTON[1], BUTTON[2], BUTTON[3], on, GOLD);

	// the version and its size; or why the network match does not open
	UnicodeString first, second;
	if (s_failed)
	{
		first = UnicodeString(UA_T(L"\u041d\u0435 \u0432\u0434\u0430\u043b\u043e\u0441\u044f \u043f\u043e\u0447\u0430\u0442\u0438", L"Could not start"));
		second = UnicodeString(UA_T(L"\u0441\u043f\u0440\u043e\u0431\u0443\u0439 \u0449\u0435 \u0440\u0430\u0437", L"please try again"));
	}
	else
	{
		first = UnicodeString(UA_T(L"\u0404 \u043e\u043d\u043e\u0432\u043b\u0435\u043d\u043d\u044f ", L"Update "));
		first.concat(s_version);
		if (remind)
			second = UnicodeString(UA_T(L"\u043f\u043e\u0442\u0440\u0456\u0431\u043d\u0435 \u0434\u043b\u044f \u0433\u0440\u0438 \u043e\u043d\u043b\u0430\u0439\u043d", L"needed to play online"));
		else if (!s_size.isEmpty() && s_size.compare(L"0") != 0)
		{
			second = s_size;
			second.concat(UA_T(L" \u041c\u0411", L" MB"));
		}
	}
	const Bool two = !second.isEmpty();
	text("update1", first, STRONG, 14.0f, PANEL[0] + 14.0f, PANEL[1] + (two ? 5.0f : 0.0f), 180.0f, two ? 20.0f : PANEL[3], -1, rgb(TEXT));
	if (two)
		text("update2", second, BODY, 12.0f, PANEL[0] + 14.0f, PANEL[1] + 25.0f, 184.0f, 17.0f, -1, remind || s_failed ? rgb(BRIGHT) : rgb(MUTED));
	text("update3", UnicodeString(UA_T(L"\u041e\u041d\u041e\u0412\u0418\u0422\u0418", L"UPDATE")), TITLE, 16.0f, BUTTON[0], BUTTON[1] + drop, BUTTON[2], BUTTON[3], 0, rgb(INK));
}

Bool UAUpdate_request()
{
	s_failed = TRUE;
	FILE *f = fopen(path("update.request").str(), "w");
	if (!f)
		return FALSE;
	const Bool ok = fputs("update\n", f) >= 0;
	if (fclose(f) != 0 || !ok)
		return FALSE;
	s_failed = FALSE;
	return TRUE;
}

void UAUpdate_shutdown()
{
	uakit::release();
}
