// UA build, Rubizh map: the warning of a superweapon. See UAStrikes.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Radar.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/UABorders.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UARange.h"
#include "GameClient/UAStrikes.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/UABaseHold.h"

namespace
{
	enum { POINTS = 96, TXT_TIME = 0, TXT_WHAT, TXT_COUNT };
	DisplayString *s_text[TXT_COUNT] = {};

	struct Laid { Real x, y, radius; UABorderLine line; };
	std::vector<Laid> s_laid;					///< the ground does not move: a circle is laid once

	Int mySide() { return ThePlayerList && ThePlayerList->getLocalPlayer() ? UAHud_side(ThePlayerList->getLocalPlayer()) : 0; }

	const UABorderLine& circle( const UAStrike& s )
	{
		for (const Laid& l : s_laid)
			if (l.x == s.at.x && l.y == s.at.y && l.radius == s.radius)
				return l.line;
		if (s_laid.size() > 12)
			s_laid.clear();
		s_laid.emplace_back();
		Laid& l = s_laid.back();
		l.x = s.at.x; l.y = s.at.y; l.radius = s.radius;
		for (Int i = 0; i < POINTS; ++i)
		{
			const Real a = 2.0f * PI * i / POINTS, c = cosf(a), n = sinf(a), in = max(1.0f, s.radius - 30.0f);
			const UABorderLine::Point p = { s.at.x + c * s.radius, s.at.y + n * s.radius, UARange_ground(s.at.x + c * s.radius, s.at.y + n * s.radius) };
			const UABorderLine::Point q = { s.at.x + c * in, s.at.y + n * in, UARange_ground(s.at.x + c * in, s.at.y + n * in) };
			l.line.at.push_back(p);
			l.line.inner.push_back(q);
		}
		return l.line;
	}

	DisplayString *text( Int slot, const UnicodeString& t, Real size )
	{
		if (!s_text[slot])
			s_text[slot] = TheDisplayStringManager->newDisplayString();
		GameFont *font = TheFontLibrary->getFont(AsciiString("UAInterBold"), max(8, (Int)(size * 0.75f * UAHud_scale() + 0.5f)), FALSE);
		if (!font)
			font = TheFontLibrary->getFont(AsciiString("Arial"), max(8, (Int)(size * 0.75f * UAHud_scale() + 0.5f)), TRUE);
		if (font && s_text[slot]->getFont() != font)
			s_text[slot]->setFont(font);
		if (s_text[slot]->getText().compare(t) != 0)
			s_text[slot]->setText(t);
		return s_text[slot];
	}
}

void UAStrikes_launched( const UAStrike& strike )
{
	const Int mine = mySide();
	if (TheRadar)
		TheRadar->createEvent(&strike.at, strike.side == mine ? RADAR_EVENT_INFORMATION : RADAR_EVENT_UNDER_ATTACK, 8.0f);
	if (mine == 0 || strike.side == mine)
		return;
	if (strike.base == mine)
		UAFeed_say(UAFEED_BAD, TRUE, UnicodeString(UA_T(L"\u0421\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u044f \u043b\u0435\u0442\u0438\u0442\u044c \u043d\u0430 \u043d\u0430\u0448\u0443 \u0431\u0430\u0437\u0443!", L"A superweapon is coming to our base!")));
	else
		UAFeed_say(UAFEED_BAD, TRUE, UnicodeString(UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u0437\u0430\u043f\u0443\u0441\u0442\u0438\u0432 \u0441\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u044e!", L"The enemy has fired a superweapon!")));
}

bool UAStrikes_atHome()
{
	const Int mine = mySide();
	if (mine == 0 || UABaseHold_framesLeft(mine) > 0)
		return false;
	for (const UAStrike& s : UABaseHold_strikes())
		if (s.base == mine && s.side != mine && TheGameLogic->getFrame() < s.hits + 2 * LOGICFRAMES_PER_SECOND)
			return true;
	return false;
}

void UAStrikes_lines( std::vector<UABorderLine>& lines )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const Int mine = mySide();
	for (const UAStrike& s : UABaseHold_strikes())
	{
		UABorderLine line = circle(s);
		line.colour = s.side == mine ? UABorderLine::TIGHT : UABorderLine::SHUT;
		// it beats, quicker when the blow is near
		const Real left = now < s.hits ? (Real)(s.hits - now) / LOGICFRAMES_PER_SECOND : 0.0f;
		line.strong = 0.7f + 0.3f * sinf((timeGetTime() % 100000u) * (left < 3.0f ? 0.016f : 0.007f));
		lines.push_back(line);
	}
}

void UAStrikes_drawWords()
{
	if (!UAHud_on() || !TheTacticalView || !TheDisplay)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Int mine = mySide();
	// one plate: the blow that comes first, those on the own base before all others
	const UAStrike *next = nullptr;
	for (const UAStrike& s : UABaseHold_strikes())
	{
		if (now >= s.hits + 2 * LOGICFRAMES_PER_SECOND)
			continue;
		const Bool home = s.base == mine && s.side != mine, was = next && next->base == mine && next->side != mine;
		if (!next || (home && !was) || (home == was && s.hits < next->hits))
			next = &s;
	}
	if (!next)
		return;
	const Bool home = next->base == mine && next->side != mine;
	UnicodeString time, what;
	if (now < next->hits)
		time.format(UA_T(L"\u0423\u0434\u0430\u0440 \u0437\u0430 %d \u0441", L"Impact in %d s"), (Int)((next->hits - now + LOGICFRAMES_PER_SECOND - 1) / LOGICFRAMES_PER_SECOND));
	else
		time = UnicodeString(UA_T(L"\u0423\u0434\u0430\u0440!", L"Impact!"));
	if (home)
		what = UABaseHold_framesLeft(mine) > 0 ? UnicodeString(UA_T(L"\u0411\u0430\u0437\u0430 \u043f\u0456\u0434 \u0449\u0438\u0442\u0430\u043c\u0438", L"The base is under shields"))
			: UAHud_glyphReady() ? UnicodeString(UA_T(L"\u0422\u0438\u0441\u043d\u0438 \u00ab\u0422\u0440\u0438\u043c\u0430\u0442\u0438 \u0440\u0443\u0431\u0456\u0436!\u00bb", L"Press \"Hold the line!\"")) : UnicodeString(UA_T(L"\u0429\u0438\u0442\u0438 \u0449\u0435 \u043d\u0435 \u0433\u043e\u0442\u043e\u0432\u0456", L"The shields are not ready yet"));
	else
		what = next->side == mine ? UnicodeString(UA_T(L"\u041d\u0430\u0448\u0430 \u0441\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u044f", L"Our superweapon")) : UnicodeString(UA_T(L"\u0412\u043e\u0440\u043e\u0436\u0430 \u0441\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u044f", L"Enemy superweapon"));

	const Real k = UAHud_scale();
	DisplayString *one = text(TXT_TIME, time, 34.0f), *two = text(TXT_WHAT, what, 22.0f);
	Int w1 = 0, h1 = 0, w2 = 0, h2 = 0;
	one->getSize(&w1, &h1);
	two->getSize(&w2, &h2);
	const Int pad = (Int)(12 * k), bar = max(3, (Int)(5 * k)), edge = (Int)(7 * k), w = max(w1, w2) + 2 * pad + bar, h = h1 + h2 + 2 * edge;
	const Int wide = TheDisplay->getWidth(), top = (Int)(150 * k), low = (Int)(TheDisplay->getHeight() - (1080.0f - 726.0f) * k);
	// over the middle of the circle; when that is not in the picture, in the middle at the top
	ICoord2D p;
	p.x = wide / 2;
	p.y = top + h;
	Coord3D mid = next->at;
	mid.z = UARange_ground(mid.x, mid.y);
	ICoord2D s;
	if (TheTacticalView->worldToScreenTriReturn(&mid, &s) == View::WTS_INSIDE_FRUSTUM && s.y > top && s.y < low)
		p = s;
	const Int x = max((Int)(12 * k), min(wide - w - (Int)(12 * k), p.x - w / 2)), y = max(top, min(low - h, p.y - h));
	const Color red = GameMakeColor(224, 96, 78, 255), amber = GameMakeColor(242, 181, 58, 255), shade = GameMakeColor(0, 0, 0, 200);
	TheDisplay->drawFillRect(x, y, w, h, GameMakeColor(10, 14, 8, 224));
	TheDisplay->drawOpenRect(x, y, w, h, max(1.0f, k), GameMakeColor(86, 98, 74, 255));
	TheDisplay->drawFillRect(x, y, bar, h, next->side == mine ? amber : red);
	one->draw(x + bar + pad, y + edge, next->side == mine ? amber : GameMakeColor(255, 138, 116, 255), shade);
	two->draw(x + bar + pad, y + edge + h1, GameMakeColor(239, 236, 226, 255), shade);
}
