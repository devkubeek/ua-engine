// UA build: the page of settings by categories, see UAOptionsPage.h. Everything is laid out for 1280x720 and
// scaled to the screen.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/Display.h"
#include "GameClient/UAScenes.h"
#include "GameClient/UALang.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/Mouse.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAOptionsPage.h"
#include "GameClient/UASettings.h"
#include "GameClient/UAStyle.h"
#include "GameClient/UAWeather.h"

#include <vector>

const char *const UA_PAUSE_KEYS[] = { "F9", "F10", "F11", "F12", "F8", "F7" };
const Int UA_PAUSE_KEY_COUNT = ARRAY_SIZE(UA_PAUSE_KEYS);

static_assert(UALOOK_COUNT <= UAOptionsValues::LOOKS, "UAOptionsValues::look is too small");

namespace
{
	enum Category { CAT_GAME, CAT_SCREEN, CAT_SOUND, CAT_CONTROLS, CATEGORY_COUNT };
	enum Kind { KIND_CHECK, KIND_SLIDER, KIND_LIST, KIND_KEY };

	struct Control
	{
		Kind kind;
		Int x, y, w, h;			///< the part that reacts
		Int *value;
		Int low, high, step;
		const wchar_t *label, *note;
		Int labelX, labelY;
		std::vector<UnicodeString> options;
		Bool enabled, restart, fps, noText;
	};

	enum { PRESETS = 4, LIST_ROWS = 10, ASK_NONE = 0, ASK_SAVE };

	// the sets of quality: low, medium, high, best
	const Int PRESET_DETAIL[PRESETS] = { 0, 1, 2, 3 };
	const Int PRESET_AA[PRESETS] = { 0, 1, 2, 2 };
	const Int PRESET_GRASS[PRESETS] = { 0, 40, 70, 100 };
	struct LookPreset { Int what; Int on[PRESETS]; };
	const LookPreset PRESET_LOOKS[] =
	{
		{ UALOOK_GROUND,  { 0, 0, 1, 1 } }, { UALOOK_SHADOWS, { 0, 1, 1, 1 } }, { UALOOK_CORNERS, { 0, 0, 1, 1 } },
		{ UALOOK_GLOW,    { 0, 1, 1, 1 } }, { UALOOK_SUN,     { 1, 1, 1, 1 } }, { UALOOK_AIR,     { 0, 0, 1, 1 } },
		{ UALOOK_WATER,   { 0, 0, 1, 1 } }, { UALOOK_WET,     { 0, 1, 1, 1 } }, { UALOOK_MOOD,    { 0, 1, 1, 1 } }
	};

	UAOptionsValues s_values, s_before;
	UAOptionsSetup s_setup;
	UAOptionsActions s_actions;
	std::vector<UnicodeString> s_resolutions;
	std::vector<Control> s_controls;
	Int s_category = CAT_GAME;
	Bool s_more = FALSE;	///< of the screen: its rare switches are shown
	Int s_moreFrom = 99;	///< the first of the rare rows, they stand apart below the others
	Int s_open = -1;		///< the control whose list is open
	Int s_first = 0;		///< its first line shown
	Int s_drag = -1;
	Int s_ask = ASK_NONE;
	Bool s_catch = FALSE;	///< the next key or mouse button is the choice
	const wchar_t *s_refused = nullptr;	///< why the last one was not taken

	std::vector<DisplayString *> s_strings;
	size_t s_used = 0;

	Real s_scale = 1.0f;
	Int s_left = 0, s_top = 0;

	Int sx( Int x ) { return s_left + REAL_TO_INT(x * s_scale); }
	Int sy( Int y ) { return s_top + REAL_TO_INT(y * s_scale); }
	Int ss( Int n ) { const Int v = REAL_TO_INT(n * s_scale); return v < 1 ? 1 : v; }

	void fit()
	{
		const Real byWidth = TheDisplay->getWidth() / 1280.0f, byHeight = TheDisplay->getHeight() / 720.0f;
		s_scale = byWidth < byHeight ? byWidth : byHeight;
		s_left = REAL_TO_INT((TheDisplay->getWidth() - 1280 * s_scale) / 2);
		s_top = REAL_TO_INT((TheDisplay->getHeight() - 720 * s_scale) / 2);
	}

	void fill( Int x, Int y, Int w, Int h, Color c ) { TheDisplay->drawFillRect(sx(x), sy(y), sx(x + w) - sx(x), sy(y + h) - sy(y), c); }

	const Color INK = GameMakeColor(232, 230, 218, 255);
	const Color NOTE = GameMakeColor(207, 211, 189, 255);
	const Color DIM = GameMakeColor(169, 177, 143, 255);
	const Color MUTED = GameMakeColor(95, 106, 78, 255);
	const Color AMBER = GameMakeColor(242, 181, 58, 255);
	const Color DARK = GameMakeColor(23, 20, 10, 255);
	const Color LINE = GameMakeColor(86, 99, 66, 255);
	const Color PANEL = GameMakeColor(10, 14, 8, 224);
	const Color FIELD = GameMakeColor(8, 11, 6, 236);
	const Color SHADE = GameMakeColor(0, 0, 0, 160);

	enum Align { AT_LEFT, AT_CENTER, AT_RIGHT };

	/// one line of text; y is its middle
	void text( Int x, Int y, const UnicodeString &t, Int px, Bool bold, Color c, Align align = AT_LEFT )
	{
		if (s_used == s_strings.size())
			s_strings.push_back(TheDisplayStringManager->newDisplayString());
		DisplayString *d = s_strings[s_used++];
		const Int size = REAL_TO_INT(px * 0.935f * s_scale + 0.5f);
		GameFont *font = TheWindowManager->winFindFont(bold && px >= 18 ? "UAOswald" : bold ? "UAInterBold" : "UAInter", size < 7 ? 7 : size, FALSE);
		if (d->getFont() != font)
			d->setFont(font);
		if (d->getText().compare(t) != 0)
			d->setText(t);
		Int w, h;
		d->getSize(&w, &h);
		const Int left = align == AT_LEFT ? sx(x) : align == AT_CENTER ? sx(x) - w / 2 : sx(x) - w;
		d->draw(left, sy(y) - h / 2, c, SHADE);
	}

	Bool mouseIn( Int x, Int y, Int w, Int h )
	{
		const ICoord2D &m = TheMouse->getMouseStatus()->pos;
		return m.x >= sx(x) && m.y >= sy(y) && m.x < sx(x + w) && m.y < sy(y + h);
	}

	/// 0..1, the soft change of the thing at that place
	Real soft( Int x, Int y, Bool over )
	{
		char key[24];
		snprintf(key, sizeof(key), "opt%d_%d", x, y);
		return uakit::glow(key, over);
	}

	void button( Int x, Int y, Int w, Int h, const wchar_t *label, Int px, Bool primary )
	{
		const Bool over = s_open < 0 && mouseIn(x, y, w, h);
		const Real drop = uakit::plate(x, y, w, h, soft(x, y, over), primary ? uakit::GOLD : uakit::DARK);
		text(x + w / 2, y + h / 2 + REAL_TO_INT(drop), UnicodeString(label), px, TRUE, primary ? DARK : INK, AT_CENTER);
	}

	std::vector<UnicodeString> words( const wchar_t *a, const wchar_t *b, const wchar_t *c = nullptr, const wchar_t *d = nullptr, const wchar_t *e = nullptr )
	{
		std::vector<UnicodeString> list;
		const wchar_t *const all[] = { a, b, c, d, e };
		for (const wchar_t *w : all)
			if (w)
				list.push_back(UnicodeString(w));
		return list;
	}

	Control &add( Kind kind, const wchar_t *label, const wchar_t *note, Int labelX, Int labelY, Int x, Int y, Int w, Int h, Int *value )
	{
		Control c;
		c.kind = kind; c.label = label; c.note = note; c.labelX = labelX; c.labelY = labelY;
		c.x = x; c.y = y; c.w = w; c.h = h; c.value = value; c.low = 0; c.high = 100; c.step = 1;
		c.enabled = TRUE; c.restart = FALSE; c.fps = FALSE; c.noText = FALSE;
		s_controls.push_back(c);
		return s_controls.back();
	}

	// the rows of the categories other than graphics
	const Int ROW = 62, FIRST_ROW = 118, MORE_H = 38, LABEL_X = 312, FIELD_X = 708;
	Int rowY( Int row ) { return FIRST_ROW + row * ROW + (row >= s_moreFrom ? MORE_H : 0) + (s_category == CAT_SCREEN ? 56 : 0); }
	const Int USUAL_X = FIELD_X + 276, USUAL_W = 124;		// back to the usual key of the wheel of signals
	struct Place { Int x, y, w, h; };
	const Place PRESET = { 418, 112, 140, 36 }, MORE = { 312, 548, 420, 40 }, LESS = { 312, 112, 220, 36 };
	const Int FOOT_Y = 626, FOOT_H = 56;

	Control &sliderRow( Int row, const wchar_t *label, const wchar_t *note, Int *value, Int low = 0, Int high = 100 )
	{
		const Int y = rowY(row);
		Control &c = add(KIND_SLIDER, label, note, LABEL_X, y, FIELD_X, y + 4, 400, 28, value);
		c.low = low; c.high = high;
		return c;
	}

	Control &checkRow( Int row, const wchar_t *label, const wchar_t *note, Int *value )
	{
		const Int y = rowY(row);
		return add(KIND_CHECK, label, note, LABEL_X, y, FIELD_X, y + 6, 160, 24, value);
	}

	Control &listRow( Int row, const wchar_t *label, const wchar_t *note, Int *value, const std::vector<UnicodeString> &options )
	{
		const Int y = rowY(row);
		Control &c = add(KIND_LIST, label, note, LABEL_X, y, FIELD_X, y + 2, 400, 34, value);
		c.options = options;
		return c;
	}

	void build()
	{
		s_controls.clear();
		s_moreFrom = 99;
		UAOptionsValues &v = s_values;
		switch (s_category)
		{
		case CAT_GAME:
			s_moreFrom = 4;
			// in both languages, so that nobody gets stuck in the wrong one
			listRow(0, L"\u041c\u043e\u0432\u0430 / Language", UA_T(L"\u0422\u0435\u043a\u0441\u0442\u0438 \u0433\u0440\u0438, \u0433\u043e\u043b\u043e\u0441\u0438 \u0442\u0456 \u0441\u0430\u043c\u0456", L"Texts of the game, voices stay the same"), &v.language,
				words(L"\u0423\u043a\u0440\u0430\u0457\u043d\u0441\u044c\u043a\u0430", L"English")).restart = TRUE;
			checkRow(1, UA_T(L"\u041f\u0456\u0434\u043a\u0430\u0437\u043a\u0438 \u0432 \u0431\u043e\u044e", L"Hints in battle"), UA_T(L"\u041a\u043e\u0440\u043e\u0442\u043a\u0456 \u043f\u043e\u0440\u0430\u0434\u0438, \u043a\u043e\u043b\u0438 \u0432\u043e\u043d\u0438 \u043f\u043e\u0442\u0440\u0456\u0431\u043d\u0456", L"Short tips when you need them"), &v.hints);
			checkRow(2, UA_T(L"\u0422\u0430\u043d\u043a\u0438 \u0437\u0431\u0438\u0440\u0430\u044e\u0442\u044c\u0441\u044f \u0443 \u0432\u0437\u0432\u043e\u0434\u0438", L"Tanks form units"), UA_T(L"\u041a\u043e\u0436\u043d\u0456 \u0447\u043e\u0442\u0438\u0440\u0438 \u043e\u0442\u0440\u0438\u043c\u0443\u044e\u0442\u044c \u0441\u0432\u043e\u044e \u0446\u0438\u0444\u0440\u0443", L"Every four get a number of their own"), &v.platoons);
			checkRow(3, UA_T(L"\u0414\u043e\u0445\u0456\u0434 \u0437\u0430 \u0445\u0432\u0438\u043b\u0438\u043d\u0443", L"Income per minute"), UA_T(L"\u041f\u043e\u043a\u0430\u0437\u0443\u0432\u0430\u0442\u0438 \u0431\u0456\u043b\u044f \u0433\u0440\u043e\u0448\u0435\u0439", L"Show it next to the money"), &v.moneyPerMinute);
			checkRow(4, UA_T(L"\u0412\u043e\u0433\u043e\u043d\u044c \u0443 \u0432\u0456\u0434\u043f\u043e\u0432\u0456\u0434\u044c", L"Return fire"), UA_T(L"\u042e\u043d\u0456\u0442\u0438 \u0441\u0430\u043c\u0456 \u0432\u0456\u0434\u043f\u043e\u0432\u0456\u0434\u0430\u044e\u0442\u044c \u043d\u0430 \u043e\u0431\u0441\u0442\u0440\u0456\u043b", L"Units answer enemy fire themselves"), &v.retaliation);
			checkRow(5, UA_T(L"\u0406\u0442\u0438 \u0437 \u0431\u043e\u0454\u043c \u043f\u043e\u0434\u0432\u0456\u0439\u043d\u0438\u043c \u043a\u043b\u0456\u043a\u043e\u043c", L"Attack-move by double click"), UA_T(L"\u0414\u043e\u0440\u043e\u0433\u043e\u044e \u0430\u0442\u0430\u043a\u0443\u044e\u0442\u044c \u0432\u043e\u0440\u043e\u0433\u0456\u0432", L"They attack enemies on the way"), &v.doubleClick);
			break;
		case CAT_SCREEN:
		{
			if (s_more)
			{
				std::vector<UnicodeString> detail = words(UA_T(L"\u041d\u0438\u0437\u044c\u043a\u0430", L"Low"), UA_T(L"\u0421\u0435\u0440\u0435\u0434\u043d\u044f", L"Medium"), UA_T(L"\u0412\u0438\u0441\u043e\u043a\u0430", L"High"), UA_T(L"\u041d\u0430\u0439\u0432\u0438\u0449\u0430", L"Highest"));
				if (v.detail > 3)
					detail.push_back(UnicodeString(UA_T(L"\u0421\u0432\u043e\u044f", L"Custom")));
				Control &d = add(KIND_LIST, UA_T(L"\u0414\u0435\u0442\u0430\u043b\u0456\u0437\u0430\u0446\u0456\u044f", L"Detail"), UA_T(L"\u041c\u043e\u0434\u0435\u043b\u0456 \u0439 \u0442\u0435\u043a\u0441\u0442\u0443\u0440\u0438", L"Models and textures"), 312, 164, 518, 166, 220, 34, &v.detail);
				d.options = detail; d.enabled = !s_setup.inMatch; d.restart = TRUE;
				Control &a = add(KIND_LIST, UA_T(L"\u0417\u0433\u043b\u0430\u0434\u0436\u0443\u0432\u0430\u043d\u043d\u044f", L"Anti-aliasing"), UA_T(L"\u0420\u0456\u0432\u043d\u0456\u0448\u0456 \u043a\u0440\u0430\u0457", L"Smoother edges"), 788, 164, 994, 166, 220, 34, &v.antiAlias);
				a.options = words(UA_T(L"\u0412\u0438\u043c\u043a\u043d\u0435\u043d\u043e", L"Off"), L"2\u00d7", L"4\u00d7", L"8\u00d7"); a.restart = TRUE;

				static const struct { Int what; const wchar_t *label, *note; } LOOKS[] =
				{
					{ UALOOK_GROUND, UA_T(L"\u0414\u0435\u0442\u0430\u043b\u044c\u043d\u0430 \u0437\u0435\u043c\u043b\u044f", L"Detailed ground"), UA_T(L"\u0424\u0430\u043a\u0442\u0443\u0440\u0430 \u0491\u0440\u0443\u043d\u0442\u0443 \u0439 \u0434\u043e\u0440\u0456\u0433", L"Texture of soil and roads") }, { UALOOK_SHADOWS, UA_T(L"\u041c\u2019\u044f\u043a\u0456 \u0442\u0456\u043d\u0456 \u0432\u0456\u0434 \u0441\u043e\u043d\u0446\u044f", L"Soft sun shadows"), UA_T(L"\u0414\u0435\u0440\u0435\u0432\u0430, \u0442\u0435\u0445\u043d\u0456\u043a\u0430, \u0431\u0443\u0434\u0456\u0432\u043b\u0456", L"Trees, vehicles, buildings") },
					{ UALOOK_CORNERS, UA_T(L"\u0422\u0456\u043d\u0456 \u0432 \u043a\u0443\u0442\u0430\u0445", L"Shadows in corners"), UA_T(L"\u0411\u0456\u043b\u044f \u043e\u0441\u043d\u043e\u0432 \u0456 \u0432 \u0449\u0456\u043b\u0438\u043d\u0430\u0445", L"At bases and in gaps") }, { UALOOK_GLOW, UA_T(L"\u0421\u044f\u0439\u0432\u043e \u0441\u0432\u0456\u0442\u043b\u0430", L"Light glow"), UA_T(L"\u041e\u0440\u0435\u043e\u043b \u0432\u0456\u0434 \u0432\u043e\u0433\u043d\u044e \u0439 \u043b\u0430\u043c\u043f", L"Halo around fire and lamps") },
					{ UALOOK_SUN, UA_T(L"\u041a\u043e\u043b\u0456\u0440 \u0441\u043e\u043d\u0446\u044f", L"Sun colour"), UA_T(L"\u0412\u0456\u0434\u0442\u0456\u043d\u043e\u043a \u0437\u0430 \u0433\u043e\u0434\u0438\u043d\u043e\u044e \u0434\u043d\u044f", L"Tint by time of day") }, { UALOOK_AIR, UA_T(L"\u0414\u0438\u043c\u043a\u0430 \u0439 \u043c\u0430\u0440\u0435\u0432\u043e", L"Haze and heat shimmer"), UA_T(L"\u041f\u043e\u0432\u0456\u0442\u0440\u044f \u0432\u0434\u0430\u043b\u0438\u043d\u0456 \u0442\u0430 \u043d\u0430\u0434 \u0432\u043e\u0433\u043d\u0435\u043c", L"Air far away and over fire") },
					{ UALOOK_WATER, UA_T(L"\u0412\u0456\u0434\u043e\u0431\u0440\u0430\u0436\u0435\u043d\u043d\u044f \u0443 \u0432\u043e\u0434\u0456", L"Water reflections"), UA_T(L"\u0411\u0435\u0440\u0435\u0433 \u0456 \u0442\u0435\u0445\u043d\u0456\u043a\u0430 \u0443 \u0440\u0456\u0447\u0446\u0456", L"Banks and vehicles in the river") }, { UALOOK_WET, UA_T(L"\u041a\u0430\u043b\u044e\u0436\u0456", L"Puddles"), UA_T(L"\u041c\u043e\u043a\u0440\u0430 \u0437\u0435\u043c\u043b\u044f \u043f\u0456\u0441\u043b\u044f \u0434\u043e\u0449\u0443", L"Wet ground after rain") },
					{ UALOOK_MOOD, UA_T(L"\u041f\u043e\u0433\u043e\u0434\u0430 \u0439 \u043d\u0430\u0441\u0442\u0440\u043e\u0457", L"Weather and moods"), UA_T(L"\u0422\u0443\u043c\u0430\u043d, \u0437\u0430\u0445\u0456\u0434, \u0431\u043b\u0438\u0441\u043a\u0430\u0432\u043a\u0438", L"Fog, sunset, lightning") }
				};
				for (Int i = 0; i < (Int)ARRAY_SIZE(LOOKS); ++i)
				{
					const Int x = i % 2 ? 788 : 312, y = 216 + i / 2 * 60;
					Control &c = add(KIND_CHECK, LOOKS[i].label, LOOKS[i].note, x, y, x + 390, y + 6, 24, 24, &v.look[LOOKS[i].what]);
					c.noText = TRUE;
					// the water mirrors only with the haze
					c.enabled = LOOKS[i].what != UALOOK_WATER || v.look[UALOOK_AIR];
				}
				Control &g = add(KIND_SLIDER, UA_T(L"\u0413\u0443\u0441\u0442\u043e\u0442\u0430 \u0442\u0440\u0430\u0432\u0438", L"Grass density"), UA_T(L"\u041c\u0435\u043d\u0448\u0435 \u0442\u0440\u0430\u0432\u0438, \u0431\u0456\u043b\u044c\u0448\u0435 \u043a\u0430\u0434\u0440\u0456\u0432", L"Less grass, more frames"), 312, 516, 588, 520, 560, 28, &v.grass);
				g.high = 100;
				{
					Control &c = add(KIND_CHECK, UA_T(L"\u0412\u0435\u0440\u0442\u0438\u043a\u0430\u043b\u044c\u043d\u0430 \u0441\u0438\u043d\u0445\u0440\u043e\u043d\u0456\u0437\u0430\u0446\u0456\u044f", L"Vertical sync"), UA_T(L"\u041f\u0440\u0438\u0431\u0438\u0440\u0430\u0454 \u0440\u043e\u0437\u0440\u0438\u0432\u0438 \u043a\u0430\u0440\u0442\u0438\u043d\u043a\u0438", L"Removes tearing of the picture"), 788, 456, 1178, 462, 24, 24, &v.vsync);
					c.noText = TRUE;
					c.enabled = s_setup.canSwitchVSync;
				}
				{
					Control &c = add(KIND_CHECK, UA_T(L"\u041a\u0443\u0440\u0441\u043e\u0440 \u043d\u0435 \u0432\u0438\u0445\u043e\u0434\u0438\u0442\u044c \u0437 \u0433\u0440\u0438", L"Keep the cursor in the game"), UA_T(L"\u0417\u0440\u0443\u0447\u043d\u043e \u0437 \u0434\u0432\u043e\u043c\u0430 \u0435\u043a\u0440\u0430\u043d\u0430\u043c\u0438", L"Handy with two screens"), 312, 564, 702, 570, 24, 24, &v.cursorInside);
					c.noText = TRUE;
				}
				break;
			}
			Control &r = listRow(0, UA_T(L"\u0420\u043e\u0437\u0434\u0456\u043b\u044c\u043d\u0456\u0441\u0442\u044c", L"Resolution"), UA_T(L"\u0410\u0432\u0442\u043e \u0431\u0435\u0440\u0435 \u0440\u043e\u0437\u043c\u0456\u0440 \u0442\u0432\u043e\u0433\u043e \u0435\u043a\u0440\u0430\u043d\u0430", L"Auto takes the size of your screen"), &v.resolution, s_resolutions);
			r.enabled = !s_setup.inMatch;
			// the last step of the slider is "no limit"
			sliderRow(1, UA_T(L"\u041b\u0456\u043c\u0456\u0442 \u043a\u0430\u0434\u0440\u0456\u0432", L"Frame limit"), UA_T(L"\u041c\u0435\u043d\u0448\u0435 \u043a\u0430\u0434\u0440\u0456\u0432, \u0442\u0438\u0445\u0456\u0448\u0438\u0439 \u043a\u043e\u043c\u043f\u2019\u044e\u0442\u0435\u0440", L"Fewer frames, quieter computer"), &v.frameLimit, UALIMIT_MIN, UALIMIT_MAX + 10).fps = TRUE;
			sliderRow(2, UA_T(L"\u042f\u0441\u043a\u0440\u0430\u0432\u0456\u0441\u0442\u044c", L"Brightness"), UA_T(L"\u0421\u0432\u0456\u0442\u043b\u0456\u0448\u0430 \u0447\u0438 \u0442\u0435\u043c\u043d\u0456\u0448\u0430 \u043a\u0430\u0440\u0442\u0438\u043d\u043a\u0430", L"Lighter or darker picture"), &v.brightness);
			sliderRow(3, UA_T(L"\u0420\u043e\u0437\u043c\u0456\u0440 \u0456\u043d\u0442\u0435\u0440\u0444\u0435\u0439\u0441\u0443 \u0432 \u0431\u043e\u044e", L"Interface size in battle"), UA_T(L"\u041c\u0456\u043d\u0456-\u043a\u0430\u0440\u0442\u0430, \u043d\u0430\u043a\u0430\u0437\u0438, \u043c\u0430\u0433\u0430\u0437\u0438\u043d, \u0432\u0435\u0440\u0445", L"Minimap, orders, shop, top plate"), &v.hudSize, UAHUD_SIZE_MIN, UAHUD_SIZE_MAX).step = 5;
			break;
		}
		case CAT_SOUND:
			sliderRow(0, UA_T(L"\u0417\u0430\u0433\u0430\u043b\u044c\u043d\u0430 \u0433\u0443\u0447\u043d\u0456\u0441\u0442\u044c", L"Master volume"), UA_T(L"\u0423\u0441\u0456 \u0437\u0432\u0443\u043a\u0438 \u0440\u0430\u0437\u043e\u043c", L"All sounds together"), &v.master);
			sliderRow(1, UA_T(L"\u041c\u0443\u0437\u0438\u043a\u0430", L"Music"), UA_T(L"\u041c\u0435\u043d\u044e \u0439 \u0431\u0456\u0439", L"Menu and battle"), &v.music);
			sliderRow(2, UA_T(L"\u0415\u0444\u0435\u043a\u0442\u0438", L"Effects"), UA_T(L"\u041f\u043e\u0441\u0442\u0440\u0456\u043b\u0438, \u0432\u0438\u0431\u0443\u0445\u0438, \u0442\u0435\u0445\u043d\u0456\u043a\u0430", L"Shots, explosions, vehicles"), &v.effects);
			sliderRow(3, UA_T(L"\u0413\u043e\u043b\u043e\u0441\u0438", L"Voices"), UA_T(L"\u0412\u0456\u0434\u043f\u043e\u0432\u0456\u0434\u0456 \u044e\u043d\u0456\u0442\u0456\u0432 \u0456 \u0434\u0438\u043a\u0442\u043e\u0440", L"Unit replies and the announcer"), &v.voices);
			checkRow(4, UA_T(L"\u0417\u0432\u0443\u043a \u0443 \u0437\u0433\u043e\u0440\u043d\u0443\u0442\u0456\u0439 \u0433\u0440\u0456", L"Sound when minimised"), UA_T(L"\u0427\u0443\u0442\u0438 \u0433\u0440\u0443, \u043a\u043e\u043b\u0438 \u0442\u0438 \u0432 \u0456\u043d\u0448\u043e\u043c\u0443 \u0432\u0456\u043a\u043d\u0456", L"Hear the game while in another window"), &v.soundInBackground);
			break;
		case CAT_CONTROLS:
		{
			s_moreFrom = 4;
			// the order of UAWasdMode
			listRow(0, UA_T(L"\u041a\u0430\u043c\u0435\u0440\u0430 \u043d\u0430 WASD", L"Camera on WASD"), UA_T(L"\u041b\u0456\u0442\u0435\u0440\u0438 \u0440\u0443\u0445\u0430\u044e\u0442\u044c \u043a\u0430\u043c\u0435\u0440\u0443, \u044f\u043a \u0441\u0442\u0440\u0456\u043b\u043a\u0438", L"Letters move the camera like arrows"), &v.wasd,
				words(UA_T(L"\u0412\u0438\u043c\u043a\u043d\u0435\u043d\u043e", L"Off"), UA_T(L"\u0417\u0430\u0432\u0436\u0434\u0438", L"Always"), UA_T(L"\u041f\u043e\u043a\u0438 \u0443\u0432\u0456\u043c\u043a\u043d\u0435\u043d\u0438\u0439 Caps Lock", L"While Caps Lock is on")));
			sliderRow(1, UA_T(L"\u0428\u0432\u0438\u0434\u043a\u0456\u0441\u0442\u044c \u043a\u0430\u043c\u0435\u0440\u0438", L"Camera speed"), UA_T(L"\u041f\u0440\u043e\u043a\u0440\u0443\u0442\u043a\u0430 \u043a\u043b\u0430\u0432\u0456\u0448\u0430\u043c\u0438 \u0439 \u043c\u0438\u0448\u0435\u044e", L"Scrolling with keys and mouse"), &v.scroll, s_setup.scrollMin, s_setup.scrollMax);
			checkRow(2, UA_T(L"\u041f\u0440\u043e\u043a\u0440\u0443\u0442\u043a\u0430 \u0431\u0456\u043b\u044f \u043a\u0440\u0430\u044e", L"Edge scrolling"), UA_T(L"\u041a\u0443\u0440\u0441\u043e\u0440 \u0431\u0456\u043b\u044f \u043a\u0440\u0430\u044e \u0440\u0443\u0445\u0430\u0454 \u043a\u0430\u043c\u0435\u0440\u0443", L"Cursor at the edge moves the camera"), &v.edgeScroll);
			add(KIND_KEY, UA_T(L"\u041a\u043e\u043b\u0435\u0441\u043e \u0441\u0438\u0433\u043d\u0430\u043b\u0456\u0432", L"Signal wheel"), UA_T(L"\u0422\u0440\u0438\u043c\u0430\u0439, \u0449\u043e\u0431 \u043f\u043e\u0434\u0430\u0442\u0438 \u0441\u0438\u0433\u043d\u0430\u043b \u0434\u0440\u0443\u0437\u044f\u043c", L"Hold it to signal your friends"), LABEL_X, rowY(3), FIELD_X, rowY(3) + 2, 260, 34, &v.signalKey);
			checkRow(4, UA_T(L"\u0410\u043b\u044c\u0442\u0435\u0440\u043d\u0430\u0442\u0438\u0432\u043d\u0430 \u043c\u0438\u0448\u0430", L"Alternate mouse"), UA_T(L"\u041d\u0430\u043a\u0430\u0437\u0438 \u043f\u0440\u0430\u0432\u043e\u044e \u043a\u043d\u043e\u043f\u043a\u043e\u044e", L"Orders with the right button"), &v.alternateMouse);
			checkRow(5, UA_T(L"\u041f\u0440\u043e\u043a\u0440\u0443\u0442\u043a\u0430 \u043f\u0440\u0430\u0432\u043e\u044e \u043a\u043d\u043e\u043f\u043a\u043e\u044e", L"Right button scrolling"), UA_T(L"\u0420\u0430\u0437\u043e\u043c \u0437 \u0430\u043b\u044c\u0442\u0435\u0440\u043d\u0430\u0442\u0438\u0432\u043d\u043e\u044e \u043c\u0438\u0448\u0435\u044e", L"Together with the alternate mouse"), &v.rightScroll).enabled = v.alternateMouse != 0;
			std::vector<UnicodeString> keys;
			for (Int i = 0; i < UA_PAUSE_KEY_COUNT; ++i)
			{
				UnicodeString key;
				key.translate(AsciiString(UA_PAUSE_KEYS[i]));
				keys.push_back(key);
			}
			listRow(6, UA_T(L"\u041a\u043b\u0430\u0432\u0456\u0448\u0430 \u043f\u0430\u0443\u0437\u0438", L"Pause key"), UA_T(L"\u041f\u0430\u0443\u0437\u0430 \u0432 \u043c\u0435\u0440\u0435\u0436\u0435\u0432\u0456\u0439 \u0433\u0440\u0456", L"Pause in a network game"), &v.pauseKey, keys);
			break;
		}
		default:
			break;
		}
	}

	Int currentPreset()
	{
		for (Int p = 0; p < PRESETS; ++p)
		{
			Bool same = s_values.grass == PRESET_GRASS[p] && s_values.antiAlias == PRESET_AA[p]
				&& (s_setup.inMatch || s_values.detail == PRESET_DETAIL[p]);
			for (const LookPreset &l : PRESET_LOOKS)
				same = same && (s_values.look[l.what] != 0) == (l.on[p] != 0);
			if (same)
				return p;
		}
		return -1;
	}

	void usePreset( Int p )
	{
		s_values.grass = PRESET_GRASS[p];
		s_values.antiAlias = PRESET_AA[p];
		if (!s_setup.inMatch)
			s_values.detail = PRESET_DETAIL[p];
		for (const LookPreset &l : PRESET_LOOKS)
			s_values.look[l.what] = l.on[p];
	}

	Bool changed()
	{
		return memcmp(&s_values, &s_before, sizeof(s_values)) != 0;
	}

	void slide( const Control &c )
	{
		const Int left = sx(c.x), width = max<Int>(1, sx(c.x + c.w) - left);
		const Real part = clamp(0.0f, (TheMouse->getMouseStatus()->pos.x - left) / (Real)width, 1.0f);
		Int value = c.low + REAL_TO_INT(part * (c.high - c.low) + 0.5f);
		if (c.fps)
			value = value > UALIMIT_MAX ? UALIMIT_NONE : (value + 2) / 5 * 5;
		value = c.low + (value - c.low + c.step / 2) / c.step * c.step;
		*c.value = value;
		if (c.value == &s_values.hudSize)
			UAHud_setSize(value, nullptr);
	}

	/// without saving: the bar gets its size back
	void leave()
	{
		UAHud_setSize(s_before.hudSize, nullptr);
		s_actions.cancel();
	}

	/// the lines of the open list: below the field, or above it when there is no room
	void listPlace( const Control &c, Int &y, Int &rows )
	{
		rows = min<Int>(LIST_ROWS, (Int)c.options.size());
		y = c.y + c.h;
		if (y + rows * 30 > 712)
			y = c.y - rows * 30;
	}

	void drawControl( const Control &c )
	{
		const Color label = c.enabled ? INK : MUTED;
		text(c.labelX, c.labelY + 9, UnicodeString(c.label), 15, FALSE, label);
		if (c.restart)
		{
			// the mark stands after the name
			Int w, h;
			s_strings[s_used - 1]->getSize(&w, &h);
			text(c.labelX + REAL_TO_INT(w / s_scale) + 6, c.labelY + 9, UnicodeString(L"*"), 17, TRUE, AMBER);
		}
		if (c.kind == KIND_KEY && s_refused)
			text(c.labelX, c.labelY + 29, UnicodeString(s_refused), 14, FALSE, GameMakeColor(240, 128, 108, 255));
		else
			text(c.labelX, c.labelY + 29, UnicodeString(c.note), 14, FALSE, c.enabled ? NOTE : MUTED);

		const Int middle = c.y + c.h / 2;
		switch (c.kind)
		{
		case KIND_CHECK:
			fill(c.x, middle - 10, 20, 20, FIELD);
			uakit::edge(c.x, middle - 10, 20, 20, soft(c.x, middle, c.enabled && s_open < 0 && mouseIn(c.x, c.y, c.w, c.h)), FALSE, c.enabled ? 255 : 110);
			if (*c.value)
				fill(c.x + 5, middle - 5, 10, 10, c.enabled ? AMBER : MUTED);
			if (!c.noText)
				text(c.x + 30, middle, UnicodeString(*c.value ? UA_T(L"\u0423\u0432\u0456\u043c\u043a\u043d\u0435\u043d\u043e", L"On") : UA_T(L"\u0412\u0438\u043c\u043a\u043d\u0435\u043d\u043e", L"Off")), 15, FALSE, c.enabled ? GameMakeColor(201, 204, 184, 255) : MUTED);
			break;
		case KIND_SLIDER:
		{
			const Int value = c.fps && *c.value > UALIMIT_MAX ? c.high : clamp(c.low, *c.value, c.high);
			const Int filled = c.w * (value - c.low) / max<Int>(1, c.high - c.low);
			fill(c.x, middle - 2, c.w, 4, GameMakeColor(44, 51, 37, 255));
			fill(c.x, middle - 2, filled, 4, c.enabled ? AMBER : MUTED);
			fill(c.x + filled - 5, middle - 10, 10, 20, c.enabled ? GameMakeColor(200, 212, 172, 255) : MUTED);
			UnicodeString shown;
			if (c.fps)
			{
				if (*c.value > UALIMIT_MAX)
					shown = UA_T(L"\u0411\u0435\u0437 \u043b\u0456\u043c\u0456\u0442\u0443", L"No limit");
				else
					shown.format(L"%d", *c.value);
			}
			else
				shown.format(L"%d%%", *c.value);
			text(c.x + c.w + 16, middle, shown, 15, FALSE, label);
			break;
		}
		case KIND_KEY:
			fill(c.x, c.y, c.w, c.h, FIELD);
			uakit::edge(c.x, c.y, c.w, c.h, soft(c.x, c.y, s_open < 0 && mouseIn(c.x, c.y, c.w, c.h)), s_catch);
			if (s_catch)
				text(c.x + 12, middle, UnicodeString(UA_T(L"\u041d\u0430\u0442\u0438\u0441\u043d\u0438 \u043a\u043b\u0430\u0432\u0456\u0448\u0443\u2026", L"Press a key\u2026")), 15, FALSE, AMBER);
			else
				text(c.x + 12, middle, UASettings_signalKeyName(*c.value), 15, FALSE, label);
			if (s_catch)
				text(c.x + c.w + 16, middle, UnicodeString(UA_T(L"Esc: \u044f\u043a \u0431\u0443\u043b\u043e", L"Esc: as it was")), 14, FALSE, NOTE);
			else if (*c.value != UASIGNALKEY_USUAL)
				button(USUAL_X, c.y, USUAL_W, c.h, UA_T(L"\u0422\u0438\u043f\u043e\u0432\u0430", L"Default"), 15, FALSE);
			break;
		case KIND_LIST:
		{
			fill(c.x, c.y, c.w, c.h, FIELD);
			uakit::edge(c.x, c.y, c.w, c.h, soft(c.x, c.y, c.enabled && mouseIn(c.x, c.y, c.w, c.h) && s_open < 0), FALSE, c.enabled ? 255 : 110);
			if (*c.value >= 0 && *c.value < (Int)c.options.size())
				text(c.x + 12, middle, c.options[*c.value], 15, FALSE, label);
			// the arrow of the list
			for (Int i = 0; i < 6; ++i)
				fill(c.x + c.w - 22 + i, middle - 3 + i, 11 - 2 * i, 1, c.enabled ? GameMakeColor(200, 212, 172, 255) : MUTED);
			break;
		}
		}
	}

	void pageDraw( GameWindow *window, WinInstanceData * )
	{
		// the menu below takes the keyboard when its fade ends, and Escape would no longer reach this page
		if (TheWindowManager->winGetFocus() != window)
			TheWindowManager->winSetFocus(window);
		fit();
		build();
		s_used = 0;
		const Int width = TheDisplay->getWidth(), height = TheDisplay->getHeight();
		// in a match the page steps aside while the size of the bar changes, so that the bar itself can be seen
		if (s_setup.inMatch && s_drag >= 0 && s_drag < (Int)s_controls.size() && s_controls[s_drag].value == &s_values.hudSize)
		{
			const Control &c = s_controls[s_drag];
			uakit::panel(288, c.labelY - 14, 952, 68, GameMakeColor(10, 14, 8, 255));
			drawControl(c);
			return;
		}
		if (s_setup.inMatch)
			TheDisplay->drawFillRect(0, 0, width, height, GameMakeColor(8, 11, 7, 226));
		else if (!UAStyle_backdrop())
			TheDisplay->drawFillRect(0, 0, width, height, GameMakeColor(5, 9, 7, 255));

		uakit::title(UnicodeString(UA_T(L"\u041d\u0410\u041b\u0410\u0428\u0422\u0423\u0412\u0410\u041d\u041d\u042f", L"SETTINGS")));
		text(1240, 60, s_setup.version, 13, FALSE, DIM, AT_RIGHT);

		static const wchar_t *const CATEGORIES[CATEGORY_COUNT] = { UA_T(L"\u0413\u0440\u0430", L"Game"), UA_T(L"\u0415\u043a\u0440\u0430\u043d", L"Screen"), UA_T(L"\u0417\u0432\u0443\u043a", L"Sound"), UA_T(L"\u041a\u0435\u0440\u0443\u0432\u0430\u043d\u043d\u044f", L"Controls") };
		uakit::panel(40, 100, 232, 510, PANEL);
		for (Int i = 0; i < CATEGORY_COUNT; ++i)
		{
			const Int y = 101 + i * 56;
			if (i == s_category)
				uakit::plate(45, y + 4, 222, 48, 0.0f, uakit::GOLD);
			else
			{
				uakit::rowLight(43, y, 226, 55, soft(43, y, mouseIn(41, y, 230, 56) && s_open < 0 && s_ask == ASK_NONE));
				fill(52, y + 55, 208, 1, GameMakeColor(44, 51, 37, 255));
			}
			text(63, y + 28, UnicodeString(CATEGORIES[i]), 20, TRUE, i == s_category ? DARK : GameMakeColor(201, 204, 184, 255));
		}

		uakit::panel(288, 100, 952, 510, PANEL);

		if (s_category == CAT_SCREEN && s_more)
			button(LESS.x, LESS.y, LESS.w, LESS.h, UA_T(L"\u0414\u043e \u0433\u043e\u043b\u043e\u0432\u043d\u043e\u0433\u043e", L"To the main ones"), 15, FALSE);
		else if (s_category == CAT_SCREEN)
		{
			button(MORE.x, MORE.y, MORE.w, MORE.h, UA_T(L"\u0429\u0435: \u0442\u0440\u0430\u0432\u0430, \u0442\u0456\u043d\u0456, \u0432\u043e\u0434\u0430, \u0437\u0433\u043b\u0430\u0434\u0436\u0443\u0432\u0430\u043d\u043d\u044f", L"More: grass, shadows, water, smoothing"), 15, FALSE);
			static const wchar_t *const NAMES[PRESETS] = { UA_T(L"\u041d\u0438\u0437\u044c\u043a\u0430", L"Low"), UA_T(L"\u0421\u0435\u0440\u0435\u0434\u043d\u044f", L"Medium"), UA_T(L"\u0412\u0438\u0441\u043e\u043a\u0430", L"High"), UA_T(L"\u041d\u0430\u0439\u043a\u0440\u0430\u0449\u0430", L"Best") };
			text(312, 130, UnicodeString(UA_T(L"\u042f\u043a\u0456\u0441\u0442\u044c", L"Quality")), 15, FALSE, INK);
			const Int now = currentPreset();
			for (Int p = 0; p < PRESETS; ++p)
				button(PRESET.x + p * 150, PRESET.y, PRESET.w, PRESET.h, NAMES[p], 15, p == now);
			fill(312, 162, 904, 1, LINE);
		}
		if (s_moreFrom < 99)
		{
			const Int y = rowY(s_moreFrom) - 24;
			text(312, y, UnicodeString(UA_T(L"\u0429\u0435", L"More")), 14, FALSE, DIM);
			fill(348, y, 868, 1, LINE);
		}

		Bool restart = FALSE;
		for (const Control &c : s_controls)
		{
			drawControl(c);
			restart = restart || c.restart;
		}
		if (restart)
			text(s_more ? 788 : 312, s_more ? 576 : 598, UnicodeString(UA_T(L"* \u0437\u043c\u0456\u043d\u0438\u0442\u044c\u0441\u044f \u043f\u0456\u0441\u043b\u044f \u043f\u0435\u0440\u0435\u0437\u0430\u043f\u0443\u0441\u043a\u0443 \u0433\u0440\u0438", L"* changes after a restart of the game")), 13, FALSE, DIM);

		button(40, FOOT_Y, 207, FOOT_H, UA_T(L"\u041d\u0430\u0437\u0430\u0434", L"Back"), 18, FALSE);
		button(780, FOOT_Y, 200, FOOT_H, UA_T(L"\u0422\u0438\u043f\u043e\u0432\u0456", L"Defaults"), 18, FALSE);
		button(1000, FOOT_Y, 240, FOOT_H, UA_T(L"\u0417\u0431\u0435\u0440\u0435\u0433\u0442\u0438", L"Save"), 22, TRUE);

		// texts are drawn over all boxes drawn before them, so the list and the question come last
		if (s_open >= 0 && s_open < (Int)s_controls.size())
		{
			const Control &c = s_controls[s_open];
			Int y, rows;
			listPlace(c, y, rows);
			fill(c.x, y, c.w, rows * 30, GameMakeColor(8, 11, 6, 255));
			for (Int i = 0; i < rows; ++i)
			{
				const Int n = s_first + i;
				uakit::rowLight(c.x + 2, y + i * 30, c.w - 4, 30, soft(c.x + 2, y + i * 30, mouseIn(c.x, y + i * 30, c.w, 30)), n == *c.value);
				text(c.x + 12, y + i * 30 + 15, c.options[n], 15, FALSE, INK);
			}
			uakit::edge(c.x, y, c.w, rows * 30, 0.0f, TRUE);
		}

		if (s_ask == ASK_SAVE)
		{
			TheDisplay->drawFillRect(0, 0, width, height, GameMakeColor(0, 0, 0, 170));
			uakit::panel(390, 270, 500, 180, GameMakeColor(10, 14, 8, 255));
			text(640, 320, UnicodeString(UA_T(L"\u0417\u0431\u0435\u0440\u0435\u0433\u0442\u0438 \u0437\u043c\u0456\u043d\u0438?", L"Save the changes?")), 24, TRUE, INK, AT_CENTER);
			button(410, 380, 150, 48, UA_T(L"\u041d\u0430\u0437\u0430\u0434", L"Back"), 16, FALSE);
			button(570, 380, 150, 48, UA_T(L"\u041d\u0435 \u0437\u0431\u0435\u0440\u0456\u0433\u0430\u0442\u0438", L"Don't save"), 16, FALSE);
			button(730, 380, 140, 48, UA_T(L"\u0417\u0431\u0435\u0440\u0435\u0433\u0442\u0438", L"Save"), 16, TRUE);
		}
	}

	/// the row of the wheel of signals got a key or a mouse button; "why" says no at once
	void caught( Int key, const wchar_t *why = nullptr )
	{
		s_refused = why ? why : UASettings_signalKeyRefusal(key);
		uakit::click(s_refused != nullptr);
		if (s_refused)
			return;				// and waits for the next one
		s_values.signalKey = key;
		s_catch = FALSE;
	}

	/// the actions may destroy the screen: nothing of the page is used after them
	void back()
	{
		if (s_catch)
		{
			s_catch = FALSE;
			s_refused = nullptr;
		}
		else if (s_open >= 0)
			s_open = -1;
		else if (s_ask != ASK_NONE)
			s_ask = ASK_NONE;
		else if (s_more)
			s_more = FALSE;
		else if (changed())
			s_ask = ASK_SAVE;
		else
			leave();
	}

	void press()
	{
		if (s_catch)			// a click lets the choice go
		{
			s_catch = FALSE;
			s_refused = nullptr;
			uakit::click();
			return;
		}
		s_refused = nullptr;
		if (s_ask == ASK_SAVE)
		{
			if (mouseIn(410, 380, 150, 48) || mouseIn(570, 380, 150, 48) || mouseIn(730, 380, 140, 48))
				uakit::click();
			if (mouseIn(410, 380, 150, 48))
				s_ask = ASK_NONE;
			else if (mouseIn(570, 380, 150, 48))
				leave();
			else if (mouseIn(730, 380, 140, 48))
				s_actions.apply(s_values);
			return;
		}
		if (s_open >= 0 && s_open < (Int)s_controls.size())
		{
			const Control &c = s_controls[s_open];
			Int y, rows;
			listPlace(c, y, rows);
			for (Int i = 0; i < rows; ++i)
				if (mouseIn(c.x, y + i * 30, c.w, 30))
				{
					*c.value = s_first + i;
					uakit::click();
				}
			s_open = -1;
			return;
		}
		for (Int i = 0; i < CATEGORY_COUNT; ++i)
			if (mouseIn(41, 101 + i * 56, 230, 56))
			{
				s_category = i;
				s_more = FALSE;
				uakit::click();
				build();
				return;
			}
		if (s_category == CAT_SCREEN && (s_more ? mouseIn(LESS.x, LESS.y, LESS.w, LESS.h) : mouseIn(MORE.x, MORE.y, MORE.w, MORE.h)))
		{
			s_more = !s_more;
			uakit::click();
			build();
			return;
		}
		if (s_category == CAT_SCREEN && !s_more)
			for (Int p = 0; p < PRESETS; ++p)
				if (mouseIn(PRESET.x + p * 150, PRESET.y, PRESET.w, PRESET.h))
				{
					usePreset(p);
					uakit::click();
					return;
				}
		for (Int i = 0; i < (Int)s_controls.size(); ++i)
		{
			const Control &c = s_controls[i];
			if (c.kind == KIND_KEY && *c.value != UASIGNALKEY_USUAL && mouseIn(USUAL_X, c.y, USUAL_W, c.h))
			{
				*c.value = UASIGNALKEY_USUAL;
				uakit::click();
				return;
			}
			if (!mouseIn(c.x - 6, c.y, c.w + 12, c.h))
				continue;
			if (c.kind != KIND_SLIDER || !c.enabled)		// a slider sounds once, when it is let go
				uakit::click(!c.enabled);
			if (!c.enabled)
				return;
			if (c.kind == KIND_CHECK)
				*c.value = *c.value ? 0 : 1;
			else if (c.kind == KIND_KEY)
				s_catch = TRUE;
			else if (c.kind == KIND_SLIDER)
			{
				s_drag = i;
				slide(c);
			}
			else
			{
				s_open = i;
				s_first = clamp<Int>(0, *c.value - LIST_ROWS / 2, max<Int>(0, (Int)c.options.size() - LIST_ROWS));
			}
			return;
		}
		if (mouseIn(40, FOOT_Y, 207, FOOT_H) || mouseIn(780, FOOT_Y, 200, FOOT_H) || mouseIn(1000, FOOT_Y, 240, FOOT_H))
			uakit::click();
		if (mouseIn(40, FOOT_Y, 207, FOOT_H))
			back();
		else if (mouseIn(780, FOOT_Y, 200, FOOT_H))
		{
			s_actions.defaults(s_values);
			UAHud_setSize(s_values.hudSize, nullptr);
		}
		else if (mouseIn(1000, FOOT_Y, 240, FOOT_H))
			s_actions.apply(s_values);
	}

	WindowMsgHandledType pageInput( GameWindow *, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
	{
		switch (msg)
		{
		case GWM_CHAR:
			if (mData1 == KEY_ESC)
			{
				if (BitIsSet(mData2, KEY_STATE_UP))
					back();
				return MSG_HANDLED;
			}
			return MSG_IGNORED;
		case GWM_LEFT_DOWN:
			press();
			return MSG_HANDLED;
		case GWM_LEFT_DRAG:
			if (s_drag >= 0 && s_drag < (Int)s_controls.size())
				slide(s_controls[s_drag]);
			return MSG_HANDLED;
		case GWM_LEFT_UP:
			if (s_drag >= 0)
				uakit::click();
			s_drag = -1;
			return MSG_HANDLED;
		case GWM_WHEEL_UP:
		case GWM_WHEEL_DOWN:
			if (s_open >= 0 && s_open < (Int)s_controls.size())
				s_first = clamp<Int>(0, s_first + (msg == GWM_WHEEL_UP ? -1 : 1),
					max<Int>(0, (Int)s_controls[s_open].options.size() - LIST_ROWS));
			return MSG_HANDLED;
		case GWM_RIGHT_DOWN:
			if (s_catch)
				caught(UASIGNALKEY_USUAL, UA_T(L"\u0426\u044f \u043a\u043d\u043e\u043f\u043a\u0430 \u0432\u0456\u0434\u0434\u0430\u0454 \u043d\u0430\u043a\u0430\u0437\u0438, \u043e\u0431\u0435\u0440\u0438 \u0456\u043d\u0448\u0443", L"This button gives orders, choose another"));
			return MSG_HANDLED;
		case GWM_MIDDLE_DOWN:
			if (s_catch)
				caught(UASIGNALKEY_WHEEL);
			return MSG_HANDLED;
		case GWM_RIGHT_UP:
		case GWM_MIDDLE_UP:
			return MSG_HANDLED;
		default:
			return MSG_IGNORED;
		}
	}

	WindowMsgHandledType pageSystem( GameWindow *, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
	{
		if (msg == GWM_INPUT_FOCUS)
		{
			if (mData1 == TRUE)
				*(Bool *)mData2 = TRUE;
			return MSG_HANDLED;
		}
		if (msg == GWM_DESTROY)
		{
			for (DisplayString *d : s_strings)
				TheDisplayStringManager->freeDisplayString(d);
			s_strings.clear();
			return MSG_HANDLED;
		}
		return MSG_IGNORED;
	}
}

void UAOptionsPage_open( GameWindow *parent, const UAOptionsValues &values, const UAOptionsSetup &setup, const UAOptionsActions &actions )
{
	if (!parent || !TheDisplay || !TheMouse)
		return;
	s_values = values;
	s_before = values;
	s_setup = setup;
	s_actions = actions;
	s_resolutions.assign(setup.resolutions, setup.resolutions + setup.resolutionCount);
	s_category = CAT_GAME;
	s_more = FALSE;
	s_open = s_drag = -1;
	s_ask = ASK_NONE;
	s_catch = FALSE;
	s_refused = nullptr;

	for (GameWindow *child = parent->winGetChild(); child; child = child->winGetNext())
		child->winHide(TRUE);
	const Int width = TheDisplay->getWidth(), height = TheDisplay->getHeight();
	parent->winSetPosition(0, 0);
	parent->winSetSize(width, height);
	GameWindow *page = TheWindowManager->winCreate(parent, WIN_STATUS_ENABLED, 0, 0, width, height, pageSystem, nullptr);
	if (!page)
		return;
	page->winSetDrawFunc(pageDraw);
	page->winSetInputFunc(pageInput);
	page->winBringToTop();
	TheWindowManager->winSetFocus(page);
}

Bool UAOptionsPage_key( Int key, Bool down )
{
	static Int s_taken = KEY_NONE;		// its release and its repeats go nowhere either
	if (key == s_taken)
	{
		if (!down)
			s_taken = KEY_NONE;
		return TRUE;
	}
	if (!s_catch || !down)
		return FALSE;
	s_taken = key;
	if (key == KEY_ESC)
	{
		s_catch = FALSE;
		s_refused = nullptr;
	}
	else
		caught(key);
	return TRUE;
}
