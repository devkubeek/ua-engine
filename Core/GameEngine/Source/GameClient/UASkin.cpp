// UA build: the look of an army, see UASkin.h

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/UALang.h"
#include "GameClient/UASkin.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/UACoalition.h"

#include <map>
#include <stdio.h>
#include <string>

void (*g_uaPaintWarm)( Int army, Int look ) = nullptr;

namespace
{
	struct Record { Int chosen = 0, ended = 0, won = 0; };
	std::map<std::string, Record> s_records;
	Bool s_read = FALSE, s_all = FALSE;

	Int s_looks[MAX_PLAYER_COUNT] = { 0 };
	Bool s_told = FALSE;			// the others know the look of this player

	/// another match has begun: everybody is plain again
	void freshen()
	{
		static UnsignedInt s_last = 0;
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (frame < s_last)
		{
			s_told = FALSE;
			for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
				s_looks[i] = 0;
		}
		s_last = frame;
	}

	struct Way { Int ended, won; };
	const Way WAYS[UASKIN_COUNT] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 0, 3 } };		// the same for every army

	struct Army { const char *faction; UASkinPaint paints[UASKIN_COUNT]; };
	const Army ARMIES[UASKIN_ARMIES] =
	{
		{ "FactionGLAToxinGeneral", {
			{ L"\u0417\u0432\u0438\u0447\u0430\u0439\u043d\u0438\u0439", L"Standard", { { 51, 64, 42 }, { 95, 112, 72 }, { 143, 154, 108 } }, 1.0f, 0.0f },
			{ L"\u0421\u0442\u0435\u043f", L"Steppe", { { 80, 63, 43 }, { 142, 117, 80 }, { 198, 175, 130 } }, 0.90f, 0.00f },
			{ L"\u0417\u0438\u043c\u0430", L"Winter", { { 104, 112, 118 }, { 178, 184, 186 }, { 226, 229, 228 } }, 0.62f, 0.26f },
			{ L"\u041d\u0456\u0447", L"Night", { { 32, 36, 41 }, { 63, 69, 77 }, { 108, 115, 125 } }, 0.86f, 0.00f },
		} },
		{ "FactionAmerica", {
			{ L"\u0417\u0432\u0438\u0447\u0430\u0439\u043d\u0438\u0439", L"Standard", { { 96, 78, 58 }, { 166, 140, 108 }, { 206, 180, 146 } }, 1.0f, 0.0f },
			{ L"\u041b\u0456\u0441", L"Woodland", { { 38, 46, 28 }, { 86, 98, 62 }, { 134, 144, 100 } }, 0.90f, 0.00f },
			{ L"\u0410\u043b\u044f\u0441\u043a\u0430", L"Alaska", { { 108, 118, 128 }, { 184, 192, 198 }, { 230, 234, 236 } }, 0.62f, 0.18f },
			{ L"\u0411\u0443\u0440\u044f", L"Storm", { { 38, 44, 48 }, { 84, 94, 100 }, { 136, 146, 150 } }, 0.88f, 0.00f },
		} },
		{ "FactionAmericaAirForceGeneral", {
			{ L"\u0417\u0432\u0438\u0447\u0430\u0439\u043d\u0438\u0439", L"Standard", { { 44, 54, 34 }, { 84, 98, 62 }, { 108, 72, 48 } }, 1.0f, 0.0f },
			{ L"\u0421\u0430\u0445\u0435\u043b\u044c", L"Sahel", { { 90, 72, 52 }, { 154, 126, 92 }, { 204, 178, 140 } }, 0.90f, 0.00f },
			{ L"\u0424\u0456\u043e\u0440\u0434", L"Fjord", { { 98, 108, 112 }, { 172, 180, 182 }, { 224, 228, 226 } }, 0.62f, 0.34f },
			{ L"\u0411\u0430\u0437\u0430\u043b\u044c\u0442", L"Basalt", { { 34, 36, 36 }, { 76, 80, 80 }, { 126, 130, 128 } }, 0.86f, 0.00f },
		} },
		{ "FactionAmericaSuperWeaponGeneral", {
			{ L"\u0417\u0432\u0438\u0447\u0430\u0439\u043d\u0438\u0439", L"Standard", { { 62, 60, 46 }, { 110, 106, 84 }, { 152, 148, 122 } }, 1.0f, 0.0f },
			{ L"\u041d\u0435\u0433\u0435\u0432", L"Negev", { { 104, 82, 54 }, { 176, 148, 104 }, { 222, 200, 156 } }, 0.88f, 0.00f },
			{ L"\u0425\u0435\u0440\u043c\u043e\u043d", L"Hermon", { { 110, 112, 112 }, { 186, 186, 182 }, { 232, 230, 224 } }, 0.62f, 0.15f },
			{ L"\u0413\u043e\u043b\u0430\u043d\u0438", L"Golan", { { 30, 34, 28 }, { 66, 72, 58 }, { 110, 116, 96 } }, 0.86f, 0.00f },
		} },
		{ "FactionChina", {
			{ L"\u0417\u0432\u0438\u0447\u0430\u0439\u043d\u0438\u0439", L"Standard", { { 28, 48, 40 }, { 58, 92, 76 }, { 110, 140, 118 } }, 1.0f, 0.0f },
			{ L"\u0413\u043e\u0431\u0456", L"Gobi", { { 92, 70, 42 }, { 168, 136, 84 }, { 218, 190, 136 } }, 0.90f, 0.00f },
			{ L"\u0422\u0438\u0431\u0435\u0442", L"Tibet", { { 92, 98, 100 }, { 164, 170, 168 }, { 214, 216, 208 } }, 0.66f, 0.20f },
			{ L"\u042e\u043d\u044c\u043d\u0430\u043d\u044c", L"Yunnan", { { 28, 40, 20 }, { 64, 84, 38 }, { 112, 130, 66 } }, 0.88f, 0.00f },
		} },
		{ "FactionChinaTankGeneral", {
			{ L"\u0417\u0432\u0438\u0447\u0430\u0439\u043d\u0438\u0439", L"Standard", { { 44, 56, 38 }, { 84, 104, 68 }, { 128, 146, 102 } }, 1.0f, 0.0f },
			{ L"\u0422\u0443\u043d\u0434\u0440\u0430", L"Tundra", { { 62, 56, 44 }, { 114, 104, 84 }, { 164, 152, 126 } }, 0.90f, 0.00f },
			{ L"\u0410\u0440\u043a\u0442\u0438\u043a\u0430", L"Arctic", { { 100, 108, 118 }, { 180, 186, 192 }, { 228, 232, 234 } }, 0.62f, 0.22f },
			{ L"\u0422\u0430\u0439\u0433\u0430", L"Taiga", { { 24, 34, 30 }, { 50, 68, 58 }, { 90, 110, 96 } }, 0.86f, 0.00f },
		} },
		{ "FactionGLADemolitionGeneral", {
			{ L"\u0417\u0432\u0438\u0447\u0430\u0439\u043d\u0438\u0439", L"Standard", { { 62, 46, 24 }, { 116, 88, 48 }, { 156, 126, 78 } }, 1.0f, 0.0f },
			{ L"\u0417\u0430\u0433\u0440\u043e\u0441", L"Zagros", { { 58, 56, 54 }, { 112, 108, 102 }, { 162, 156, 146 } }, 0.90f, 0.00f },
			{ L"\u0421\u043e\u043b\u043e\u043d\u0447\u0430\u043a", L"Salt flat", { { 120, 110, 94 }, { 190, 180, 158 }, { 232, 224, 204 } }, 0.66f, 0.20f },
			{ L"\u0413\u0456\u043b\u044f\u043d", L"Gilan", { { 26, 38, 24 }, { 62, 82, 50 }, { 108, 128, 84 } }, 0.88f, 0.00f },
		} },
		{ "FactionChinaNukeGeneral", {
			{ L"\u0417\u0432\u0438\u0447\u0430\u0439\u043d\u0438\u0439", L"Standard", { { 36, 50, 34 }, { 66, 88, 60 }, { 124, 140, 94 } }, 1.0f, 0.0f },
			{ L"\u041e\u0441\u0456\u043d\u044c", L"Autumn", { { 64, 50, 33 }, { 114, 91, 60 }, { 162, 137, 95 } }, 0.90f, 0.00f },
			{ L"\u041f\u0435\u043a\u0442\u0443\u0441\u0430\u043d", L"Paektu", { { 108, 112, 114 }, { 182, 184, 182 }, { 228, 228, 222 } }, 0.62f, 0.30f },
			{ L"\u0413\u0440\u0430\u043d\u0456\u0442", L"Granite", { { 36, 38, 42 }, { 80, 84, 90 }, { 128, 132, 138 } }, 0.86f, 0.00f },
		} },
	};

	AsciiString path()
	{
		AsciiString file = TheGlobalData->getPath_UserData();
		file.concat("UA_Looks.txt");
		return file;
	}

	Record& record( const AsciiString& faction )
	{
		if (!s_read)
		{
			s_read = TRUE;
			if (FILE *file = fopen(path().str(), "rb"))
			{
				char name[64];
				Record r;
				while (fscanf(file, "%63s %d %d %d", name, &r.chosen, &r.ended, &r.won) == 4)
					s_records[name] = r;
				fclose(file);
			}
		}
		return s_records[faction.str()];
	}

	void write()
	{
		FILE *file = fopen(path().str(), "wb");
		if (!file)
			return;
		for (const std::pair<const std::string, Record>& r : s_records)
			fprintf(file, "%s %d %d %d\n", r.first.c_str(), r.second.chosen, r.second.ended, r.second.won);
		fclose(file);
	}

	/// all drawn things of this player get their colour anew
	void paintAnew( const Player *player )
	{
		for (Drawable *d = TheGameClient->firstDrawable(); d; d = d->getNextDrawable())
			if (d->getObject() && d->getObject()->getControllingPlayer() == player && (d->isKindOf(KINDOF_VEHICLE) || d->isKindOf(KINDOF_AIRCRAFT)))
				d->setIndicatorColor(d->getObject()->getIndicatorColor());
	}
}

const UASkinPaint& UASkin_paint( Int army, Int look ) { return ARMIES[max(0, min(UASKIN_ARMIES - 1, army))].paints[max(0, min(UASKIN_COUNT - 1, look))]; }

Int UASkin_army( const AsciiString& faction )
{
	for (Int i = 0; i < UASKIN_ARMIES; ++i)
		if (faction.compare(ARMIES[i].faction) == 0)
			return i;
	return -1;
}

Bool UASkin_has( const AsciiString& faction ) { return UASkin_army(faction) >= 0; }

Bool UASkin_earned( const AsciiString& faction, Int look )
{
	if (look <= UASKIN_PLAIN || look >= UASKIN_COUNT)
		return look == UASKIN_PLAIN;
	const Record& r = record(faction);
	return UASkin_has(faction) && (s_all || (r.ended >= WAYS[look].ended && r.won >= WAYS[look].won));
}

UnicodeString UASkin_name( const AsciiString& faction, Int look )
{
	const UASkinPaint& p = UASkin_paint(UASkin_army(faction), look);
	return UnicodeString(UA_T(p.name, p.nameEn));
}

UnicodeString UASkin_howTo( const AsciiString& faction, Int look )
{
	UnicodeString text;
	if (UASkin_earned(faction, look))
		return text;
	const Way& w = WAYS[max(0, min(UASKIN_COUNT - 1, look))];
	if (w.won > 1)
		text.format(UA_T(L"\u0417\u0434\u043e\u0431\u0443\u0434\u044c %d \u043f\u0435\u0440\u0435\u043c\u043e\u0433\u0438 \u0446\u0456\u0454\u044e \u0430\u0440\u043c\u0456\u0454\u044e: %d \u0437 %d", L"Win %d battles with this army: %d of %d"), w.won, min(w.won, record(faction).won), w.won);
	else if (w.won > 0)
		text = UA_T(L"\u0417\u0434\u043e\u0431\u0443\u0434\u044c \u043f\u0435\u0440\u0435\u043c\u043e\u0433\u0443 \u0446\u0456\u0454\u044e \u0430\u0440\u043c\u0456\u0454\u044e", L"Win a battle with this army");
	else
		text = UA_T(L"\u0414\u043e\u0433\u0440\u0430\u0439 \u0434\u043e \u043a\u0456\u043d\u0446\u044f \u0431\u0456\u0439 \u0446\u0456\u0454\u044e \u0430\u0440\u043c\u0456\u0454\u044e", L"Finish a battle with this army");
	return text;
}

Int UASkin_chosen( const AsciiString& faction )
{
	if (!UASkin_has(faction))
		return UASKIN_PLAIN;
	const Int look = record(faction).chosen;
	return UASkin_earned(faction, look) ? look : (Int)UASKIN_PLAIN;
}

void UASkin_choose( const AsciiString& faction, Int look )
{
	if (!UASkin_earned(faction, look) || record(faction).chosen == look)
		return;
	record(faction).chosen = look;
	write();
}

// everything is open for now: how it is earned is not decided yet
namespace
{
	std::map<std::string, Int>& gears()
	{
		static std::map<std::string, Int> s_gears;
		static Bool s_gearsRead = FALSE;
		if (!s_gearsRead)
		{
			s_gearsRead = TRUE;
			AsciiString name = TheGlobalData->getPath_UserData();
			name.concat("UA_Gear.txt");
			if (FILE *file = fopen(name.str(), "rb"))
			{
				char faction[64];
				Int gear = 0;
				while (fscanf(file, "%63s %d", faction, &gear) == 2)
					s_gears[faction] = gear;
				fclose(file);
			}
		}
		return s_gears;
	}
}

Int UASkin_gear( const AsciiString& faction ) { return gears()[faction.str()]; }

void UASkin_wear( const AsciiString& faction, Int gear )
{
	gears()[faction.str()] = gear;
	AsciiString name = TheGlobalData->getPath_UserData();
	name.concat("UA_Gear.txt");
	if (FILE *file = fopen(name.str(), "wb"))
	{
		for (const std::pair<const std::string, Int>& g : gears())
			fprintf(file, "%s %d\n", g.first.c_str(), g.second);
		fclose(file);
	}
}

void UASkin_battle( const AsciiString& faction, Int won )
{
	if (won == 0)
		return;
	Record& r = record(faction);
	++r.ended;
	if (won > 0)
		++r.won;
	write();
}

void UASkin_testAll() { s_all = TRUE; }

//-------------------------------------------------------------------------------------------------
void UASkin_draw()
{
	freshen();
	if (s_told || TheGameLogic->getFrame() < 2 || TheGameLogic->isInReplayGame())
		return;
	s_told = TRUE;
	const Player *player = ThePlayerList->getLocalPlayer();
	if (!player || !player->getPlayerTemplate() || !UACoalition_on(player))
		return;
	const Int look = UASkin_chosen(player->getPlayerTemplate()->getName());
	if (look == UASKIN_PLAIN)
		return;
	GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_UA_COALITION);
	msg->appendIntegerArgument(UACOALITION_LOOK);
	msg->appendIntegerArgument(look);
	msg->appendIntegerArgument(0);
	Coord3D nowhere;
	nowhere.zero();
	msg->appendLocationArgument(nowhere);
}

void UASkin_set( const Player *player, Int look )
{
	if (!player || !player->getPlayerTemplate() || !UASkin_has(player->getPlayerTemplate()->getName()) || look < 0 || look >= UASKIN_COUNT)
		return;
	freshen();
	s_looks[player->getPlayerIndex()] = look;
	if (look && g_uaPaintWarm)
		g_uaPaintWarm(UASkin_army(player->getPlayerTemplate()->getName()), look);
	paintAnew(player);
}

Int UASkin_of( const Object *object )
{
	if (!object || !(object->isKindOf(KINDOF_VEHICLE) || object->isKindOf(KINDOF_AIRCRAFT)))
		return 0;
	const Player *player = object->getControllingPlayer();
	return player ? s_looks[player->getPlayerIndex()] : 0;
}
