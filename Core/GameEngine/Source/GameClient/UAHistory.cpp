// UA build: the battles of the last days, see UAHistory.h.
//
// The file: UTF-8, one thing in a line, parts divided by tabs.
//   B <when> <won> <seconds> <rubizh> <replay> <map> <kept>
//   P <side> <own> <colour> <killed> <lost> <razed> <earned> <army> <name>

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/Recorder.h"
#include "GameClient/UAHistory.h"
#include "GameClient/UALang.h"
#include "GameClient/UAMoment.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/GameLogic.h"

#include <stdlib.h>
#include <string>
#include <time.h>

namespace
{
	std::vector<UABattle> s_all;
	Bool s_read = FALSE;
	const char *const FOLDER = "UA_History";
	enum { MOST = 60 };

	AsciiString path()
	{
		AsciiString file = TheGlobalData->getPath_UserData();
		file.concat("UA_History.txt");
		return file;
	}

	std::string toUtf8( const UnicodeString& text )
	{
		std::string out;
		for (const WideChar *p = text.str(); *p; ++p)
		{
			const UnsignedInt c = (UnsignedInt)*p & 0x1fffff;
			if (c < 32)
				out += ' ';		// also the tab and the end of a line, which divide the file
			else if (c < 0x80)
				out += (char)c;
			else if (c < 0x800)
			{
				out += (char)(0xc0 | c >> 6);
				out += (char)(0x80 | (c & 63));
			}
			else if (c < 0x10000)
			{
				out += (char)(0xe0 | c >> 12);
				out += (char)(0x80 | (c >> 6 & 63));
				out += (char)(0x80 | (c & 63));
			}
			else
				out += '?';
		}
		return out;
	}

	UnicodeString fromUtf8( const std::string& text )
	{
		std::wstring out;
		for (size_t i = 0; i < text.size(); )
		{
			const unsigned char c = (unsigned char)text[i++];
			UnsignedInt v = c;
			const Int more = c >= 0xe0 && c < 0xf0 ? 2 : c >= 0xc0 && c < 0xe0 ? 1 : 0;
			if (c >= 0x80 && more == 0)
				continue;
			if (more)
				v = c & (more == 2 ? 15 : 31);
			for (Int n = 0; n < more && i < text.size(); ++n)
				v = v << 6 | ((unsigned char)text[i++] & 63);
			out += (wchar_t)v;
		}
		return UnicodeString(out.c_str());
	}

	std::vector<std::string> divide( const std::string& line )
	{
		std::vector<std::string> parts(1);
		for (char c : line)
			if (c == '\t')
				parts.push_back(std::string());
			else if (c != '\n' && c != '\r')
				parts.back() += c;
		return parts;
	}
	Int number( const std::string& s ) { return (Int)strtol(s.c_str(), nullptr, 10); }

	/// only names that this file makes itself, so that a changed list can never point to another file
	Bool ownReplay( const AsciiString& name )
	{
		const char *s = name.str();
		const size_t folder = strlen(FOLDER);
		if (strncmp(s, FOLDER, folder) != 0 || s[folder] != '/')
			return FALSE;
		for (s += folder + 1; *s; ++s)
			if (!((*s >= '0' && *s <= '9') || strcmp(s, ".rep") == 0))
				return strcmp(s, ".rep") == 0;
			else if (*s == '.')
				return TRUE;
		return FALSE;
	}

	AsciiString replayPath( const AsciiString& name )
	{
		AsciiString file = RecorderClass::getReplayDir();
		file.concat(name);
		return file;
	}

	void forgetReplay( const UABattle& b )
	{
		if (ownReplay(b.replay))
			remove(replayPath(b.replay).str());
		remove(UAHistory_photo(b).str());
	}

	void write()
	{
		AsciiString made = path();
		made.concat(".new");
		FILE *file = fopen(made.str(), "wb");
		if (!file)
			return;
		Bool good = TRUE;
		for (const UABattle& b : s_all)
		{
			good = fprintf(file, "B\t%lld\t%d\t%d\t%d\t%s\t%s\t%d\n", (long long)b.when, b.won, b.seconds, (int)b.rubizh, b.replay.str(), toUtf8(b.map).c_str(), (int)b.keep) > 0 && good;
			for (const UABattleRow& r : b.rows)
				good = fprintf(file, "P\t%d\t%d\t%u\t%d\t%d\t%d\t%d\t%s\t%s\n", r.side, (int)r.own, (unsigned)r.colour, r.killed, r.lost, r.razed, r.earned, toUtf8(r.army).c_str(), toUtf8(r.name).c_str()) > 0 && good;
		}
		good = fclose(file) == 0 && good;
		if (!good)
		{
			remove(made.str());
			return;
		}
		remove(path().str());		// Windows does not put a file over another
		rename(made.str(), path().str());
	}

	void read()
	{
		s_read = TRUE;
		s_all.clear();
		FILE *file = fopen(path().str(), "rb");
		if (!file)
			return;
		char line[1024];
		while (fgets(line, sizeof(line), file))
		{
			const std::vector<std::string> p = divide(line);
			if (p[0] == "B" && p.size() >= 7)
			{
				UABattle b;
				b.when = strtoll(p[1].c_str(), nullptr, 10);
				b.won = min(1, max(-1, number(p[2])));
				b.seconds = max(0, number(p[3]));
				b.rubizh = number(p[4]) != 0;
				b.replay = AsciiString(p[5].c_str());
				if (!ownReplay(b.replay))
					b.replay.clear();
				b.map = fromUtf8(p[6]);
				b.keep = p.size() > 7 && number(p[7]) != 0;
				s_all.push_back(b);
			}
			else if (p[0] == "P" && p.size() >= 10 && !s_all.empty() && s_all.back().rows.size() < 8)
			{
				UABattleRow r;
				r.side = number(p[1]) != 0;
				r.own = number(p[2]) != 0;
				r.colour = (Color)strtoul(p[3].c_str(), nullptr, 10);
				r.killed = number(p[4]);
				r.lost = number(p[5]);
				r.razed = number(p[6]);
				r.earned = number(p[7]);
				r.army = fromUtf8(p[8]);
				r.name = fromUtf8(p[9]);
				s_all.back().rows.push_back(r);
			}
		}
		fclose(file);

		// the old ones go. A clock that was wrong once must not remove everything, so only what is surely old
		const Int64 now = (Int64)time(nullptr);
		std::vector<UABattle> stay;
		for (const UABattle& b : s_all)
			if (!b.keep && (now - b.when > (Int64)UAHISTORY_KEEP_DAYS * 24 * 3600 || stay.size() >= MOST))
				forgetReplay(b);
			else
				stay.push_back(b);
		if (stay.size() != s_all.size())
		{
			s_all.swap(stay);
			write();
		}
	}
}

const std::vector<UABattle>& UAHistory_all()
{
	if (!s_read)
		read();
	return s_all;
}

void UAHistory_add( UABattle *battle, Bool withReplay )
{
	if (!s_read)
		read();
	battle->when = (Int64)time(nullptr);
	battle->replay.clear();
	if (withReplay)
	{
		AsciiString from = RecorderClass::getReplayDir();
		CreateDirectory(from.str(), nullptr);
		from.concat(FOLDER);
		CreateDirectory(from.str(), nullptr);
		AsciiString last = RecorderClass::getLastReplayFileName(), name;
		last.concat(RecorderClass::getReplayExtention());
		name.format("%s/%lld%s", FOLDER, (long long)battle->when, RecorderClass::getReplayExtention().str());
		if (CopyFile(replayPath(last).str(), replayPath(name).str(), FALSE))
			battle->replay = name;
	}
	// left there by the finale of this match
	const AsciiString made = UAHistory_photoToCome();
	if (UAMoment_result() != 0 && made.isNotEmpty())
		rename(made.str(), UAHistory_photo(*battle).str());
	s_all.insert(s_all.begin(), *battle);
	write();
	if (UASelfTest_on())
		fprintf(stderr, "[SELFTEST] HISTORY %d battles, won %d, %d s, replay %s\n", (int)s_all.size(), battle->won, battle->seconds, battle->replay.str());
}

void UAHistory_keep( Int battle, Bool on )
{
	if (battle < 0 || battle >= (Int)UAHistory_all().size())
		return;
	s_all[battle].keep = on;
	write();
}

UnicodeString UAHistory_when( const UABattle& b ) { return UAHistory_when(b.when); }

UnicodeString UAHistory_when( Int64 when )
{
	const time_t then = (time_t)when, now = time(nullptr);
	tm a = {}, c = {};
	if (const tm *v = localtime(&then))
		a = *v;
	if (const tm *v = localtime(&now))
		c = *v;
	const time_t before = now - 24 * 3600;
	tm y = {};
	if (const tm *v = localtime(&before))
		y = *v;
	UnicodeString out;
	if (a.tm_yday == c.tm_yday && a.tm_year == c.tm_year)
		out.format(UA_T(L"\u0441\u044c\u043e\u0433\u043e\u0434\u043d\u0456 %02d:%02d", L"today %02d:%02d"), a.tm_hour, a.tm_min);
	else if (a.tm_yday == y.tm_yday && a.tm_year == y.tm_year)
		out.format(UA_T(L"\u0432\u0447\u043e\u0440\u0430 %02d:%02d", L"yesterday %02d:%02d"), a.tm_hour, a.tm_min);
	else
		out.format(L"%02d.%02d %02d:%02d", a.tm_mday, a.tm_mon + 1, a.tm_hour, a.tm_min);
	return out;
}

AsciiString UAHistory_photo( const UABattle& battle )
{
	AsciiString name;
	name.format("%s/%lld.jpg", FOLDER, (long long)battle.when);
	return replayPath(name);
}

AsciiString UAHistory_photoToCome()
{
	if (!TheGameLogic || TheGameLogic->isInReplayGame())
		return AsciiString::TheEmptyString;
	AsciiString folder = RecorderClass::getReplayDir(), name;
	CreateDirectory(folder.str(), nullptr);
	folder.concat(FOLDER);
	CreateDirectory(folder.str(), nullptr);
	name.format("%s/next.jpg", FOLDER);
	return replayPath(name);
}

UnicodeString UAHistory_deed( const UABattle& battle, size_t row )
{
	const UABattleRow& me = battle.rows[row];
	Bool killed = me.killed > 0, razed = me.razed > 0, earned = me.earned > 0, trade = me.killed >= 5, careful = me.killed > 0;
	for (size_t i = 0; i < battle.rows.size(); ++i)
	{
		const UABattleRow& r = battle.rows[i];
		if (i == row)
			continue;
		killed = killed && me.killed > r.killed;
		razed = razed && me.razed > r.razed;
		earned = earned && me.earned > r.earned;
		trade = trade && me.killed * max(1, r.lost) > r.killed * max(1, me.lost);
		careful = careful && me.lost < r.lost;
	}
	UnicodeString line;
	if (battle.rows.size() > 1 && killed)
		line = UA_T(L"\u041d\u0430\u0439\u0431\u0456\u043b\u044c\u0448\u0435 \u0437\u043d\u0438\u0449\u0435\u043d\u043e\u0457 \u0442\u0435\u0445\u043d\u0456\u043a\u0438 \u0439 \u043f\u0456\u0445\u043e\u0442\u0438", L"Destroyed more than anybody else");
	else if (battle.rows.size() > 1 && razed)
		line = UA_T(L"\u0417\u043d\u0456\u0441 \u043d\u0430\u0439\u0431\u0456\u043b\u044c\u0448\u0435 \u0441\u043f\u043e\u0440\u0443\u0434", L"Razed the most buildings");
	else if (battle.rows.size() > 1 && trade)
		line.format(UA_T(L"\u041d\u0430\u0439\u043a\u0440\u0430\u0449\u0438\u0439 \u0440\u043e\u0437\u043c\u0456\u043d: %.1f \u0437\u0430 \u043e\u0434\u043d\u043e\u0433\u043e", L"Best trade: %.1f for each one lost"), (double)me.killed / max(1, me.lost));
	else if (battle.rows.size() > 1 && earned)
		line = UA_T(L"\u0417\u0430\u0440\u043e\u0431\u0438\u0432 \u043d\u0430\u0439\u0431\u0456\u043b\u044c\u0448\u0435 \u0433\u0440\u043e\u0448\u0435\u0439", L"Earned the most money");
	else if (battle.rows.size() > 1 && careful)
		line = UA_T(L"\u0412\u0442\u0440\u0430\u0442\u0438\u0432 \u043d\u0430\u0439\u043c\u0435\u043d\u0448\u0435", L"Lost the least");
	else if (me.razed > 0)
		line.format(UA_T(L"\u0417\u043d\u0435\u0441\u0435\u043d\u043e \u0441\u043f\u043e\u0440\u0443\u0434: %d", L"Buildings razed: %d"), me.razed);
	else if (me.killed > 0)
		line.format(UA_T(L"\u0417\u043d\u0438\u0449\u0435\u043d\u043e \u0432\u043e\u0440\u043e\u0436\u043e\u0433\u043e: %d", L"Enemies destroyed: %d"), me.killed);
	else
		line = UA_T(L"\u0422\u0440\u0438\u043c\u0430\u0432 \u0442\u0438\u043b", L"Held the rear");
	return line;
}
