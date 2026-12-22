// UA build: our own in-game interface.
//
// The stock control bar keeps working underneath: its windows, contexts and commands are the same, they only move
// to new places on plates drawn from our pictures (UA_Hud*.tga, built by hud_art.py together with UAHudLayout.h).
// New parts: the round defence button beside the minimap, health and name of the selection, and the shop panel.
// The shop shows the buttons of the command set UA_ShopPanelCommandSet, so new goods need only INI and a power.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Energy.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Mouse.h"
#include "GameClient/UAHud.h"
#include "GameLogic/UASuperReset.h"
#include "GameClient/UAHudLayout.h"
#include "GameClient/UAStyle.h"
#include "GameClient/View.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Weapon.h"

namespace
{
	enum { SHOP_ITEMS = 8, AF_ROWS = 6 };
	const Real SHOP_LIFT = 74.0f;	// the shop panel stands above the money block
	const char *SHOP_OBJECT = "UA_RubizhHoldBeacon";
	const char *SHOP_SET = "UA_ShopPanelCommandSet";
	const char *GLYPH_BUTTON = "Command_UAHudHoldLine";
	const char *PRIZE_BUTTON = "Command_UAPanelSuperReset";

	enum { TXT_GLYPH, TXT_HEALTH, TXT_DAMAGE, TXT_ARMOR, TXT_NAME, TXT_POWER, TXT_SHOP, TXT_SHOP_TITLE, TXT_SHOP_HEAD, TXT_LABEL,
		TXT_ITEM, TXT_PRICE = TXT_ITEM + SHOP_ITEMS, TXT_AF_TAG = TXT_PRICE + SHOP_ITEMS, TXT_AF_TAG2, TXT_AF_TITLE, TXT_AF_STATE,
		TXT_AF_HEAD1, TXT_AF_HEAD2, TXT_AF_NOTE, TXT_PRIZE, TXT_AF_PRIZE, TXT_AF_GUARD = TXT_AF_PRIZE + AF_ROWS, TXT_COUNT = TXT_AF_GUARD + AF_ROWS };

	DisplayString *s_text[TXT_COUNT] = {};
	GameWindow *s_master = nullptr, *s_glyph = nullptr, *s_shopButton = nullptr, *s_shop = nullptr, *s_shopClose = nullptr;
	GameWindow *s_items[SHOP_ITEMS] = {};
	const CommandButton *s_itemCommand[SHOP_ITEMS] = {};
	Int s_masterY = 0;
	// the airfield: sign over the island, panel, slot of the prize
	GameWindow *s_fieldTag = nullptr, *s_field = nullptr, *s_fieldClose = nullptr, *s_prize = nullptr, *s_prizeButton = nullptr;
	UnsignedInt s_prizeSince = 0;

	// the first place of the windows that show a context (observer, construction and so on)
	struct Kept { GameWindow *window; Int x, y, w, h; GameFont *font; };
	std::vector<Kept> s_kept;

	const Color AMBER = GameMakeColor(236, 184, 78, 255), LIGHT = GameMakeColor(228, 230, 212, 255);
	const Color DIM = GameMakeColor(140, 148, 120, 255), GREEN = GameMakeColor(140, 214, 104, 255), SHADE = GameMakeColor(0, 0, 0, 210);

	GameWindow *named( const char *name )
	{
		AsciiString full; full.format("ControlBar.wnd:%s", name);
		return TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey(full));
	}

	const Image *picture( const char *name )
	{
		return TheMappedImageCollection ? TheMappedImageCollection->findImageByName(name) : nullptr;
	}

	Int hudX( Real x )
	{
		const Real k = UAHud_scale(), w = (Real)TheDisplay->getWidth();
		if (x < 480.0f)
			return (Int)(x * k + 0.5f);
		if (x > 1500.0f)
			return (Int)(w - (1920.0f - x) * k + 0.5f);
		return (Int)(w * 0.5f + (x - 960.0f) * k + 0.5f);
	}

	Int hudY( Real y )
	{
		return (Int)(TheDisplay->getHeight() - (1080.0f - y) * UAHud_scale() + 0.5f);
	}

	// while the bar slides in or out its plates and texts move with it
	Int slide()
	{
		if (!s_master)
			return 0;
		Int x, y;
		s_master->winGetScreenPosition(&x, &y);
		return y - s_masterY;
	}

	IRegion2D area( const UAHudRect& r, Bool moving = TRUE, Real lift = 0.0f )
	{
		IRegion2D out;
		const Int dy = moving ? slide() : 0;
		out.lo.x = hudX(r.x0); out.lo.y = hudY(r.y0 - lift) + dy;
		out.hi.x = hudX(r.x1); out.hi.y = hudY(r.y1 - lift) + dy;
		return out;
	}

	Bool mouseIn( const IRegion2D& r )
	{
		if (!TheMouse || !TheMouse->getMouseStatus())
			return FALSE;
		const ICoord2D &m = TheMouse->getMouseStatus()->pos;
		return m.x >= r.lo.x && m.x < r.hi.x && m.y >= r.lo.y && m.y < r.hi.y;
	}

	void place( GameWindow *window, const IRegion2D& r )
	{
		if (!window)
			return;
		Int px = 0, py = 0;
		if (window->winGetParent())
			window->winGetParent()->winGetScreenPosition(&px, &py);
		window->winSetPosition(r.lo.x - px, r.lo.y - py);
		window->winSetSize(r.hi.x - r.lo.x, r.hi.y - r.lo.y);
	}

	void place( const char *name, const UAHudRect& r ) { place(named(name), area(r)); }

	GameFont *font( Real px, Bool bold )
	{
		Int size = (Int)(px * 0.935f * UAHud_scale() + 0.5f);
		return TheWindowManager->winFindFont("Arial", size < 7 ? 7 : size, bold);
	}

	DisplayString *text( Int slot, GameFont *f, const UnicodeString& t )
	{
		if (!s_text[slot])
			s_text[slot] = TheDisplayStringManager->newDisplayString();
		DisplayString *d = s_text[slot];
		if (d->getFont() != f)
			d->setFont(f);
		if (d->getText().compare(t) != 0)
			d->setText(t);
		return d;
	}

	/// one line in the middle of a place; a line that is too long loses its end
	void centred( Int slot, const IRegion2D& r, Real px, Bool bold, const UnicodeString& t, Color c )
	{
		DisplayString *d = text(slot, font(px, bold), t);
		const Int w = r.hi.x - r.lo.x;
		static UnicodeString s_long[TXT_COUNT], s_short[TXT_COUNT];
		static Int s_width[TXT_COUNT] = {};
		if (d->getWidth() > w - 4 && t.getLength() > 3)
		{
			if (s_long[slot].compare(t) != 0 || s_width[slot] != w)
			{
				Int n = t.getLength();
				UnicodeString cut = t;
				while (n > 2 && d->getWidth() > w - 4)
				{
					--n;
					cut.format(L"%.*ls.", n, t.str());
					d->setText(cut);
				}
				s_long[slot] = t; s_short[slot] = cut; s_width[slot] = w;
			}
			d->setText(s_short[slot]);
		}
		Int tw, th;
		d->getSize(&tw, &th);
		d->draw((r.lo.x + r.hi.x - tw) / 2, (r.lo.y + r.hi.y - th) / 2, c, SHADE);
	}

	void drawPicture( const char *name, const IRegion2D& r )
	{
		const Image *image = picture(name);
		if (image)
			TheDisplay->drawImage(image, r.lo.x, r.lo.y, r.hi.x, r.hi.y);
	}

	/// a gauge of short segments with a light upper edge
	void gauge( const IRegion2D& r, Real part, Int red, Int green, Int blue, Int segments )
	{
		const Int pad = max(1, (Int)(2 * UAHud_scale()));
		const Int x0 = r.lo.x + pad, y0 = r.lo.y + pad, w = r.hi.x - r.lo.x - 2 * pad, h = r.hi.y - r.lo.y - 2 * pad;
		if (part <= 0.0f || w <= 0 || h <= 0)
			return;
		if (part > 1.0f)
			part = 1.0f;
		const Int full = (Int)(w * part + 0.5f), gap = max(1, (Int)UAHud_scale());
		TheDisplay->drawFillRect(x0, y0, full, h, GameMakeColor(red * 3 / 4, green * 3 / 4, blue * 3 / 4, 255));
		TheDisplay->drawFillRect(x0, y0, full, max(1, h * 45 / 100), GameMakeColor(red, green, blue, 255));
		TheDisplay->drawFillRect(x0, y0 + max(1, h / 8), full, max(1, h / 8), GameMakeColor(min(255, red + 70), min(255, green + 60), min(255, blue + 60), 255));
		for (Int i = 1; i < segments; ++i)
		{
			const Int x = x0 + w * i / segments;
			if (x < x0 + full)
				TheDisplay->drawFillRect(x, y0, gap, h, GameMakeColor(12, 16, 10, 170));
		}
	}

	void glow( const IRegion2D& r )
	{
		TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, GameMakeColor(255, 200, 90, 46));
		TheDisplay->drawOpenRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, UAHud_scale() > 1.5f ? 2.0f : 1.0f, GameMakeColor(255, 206, 110, 255));
	}

	/// name of the thing under the mouse, on a small plate above it
	void label( const IRegion2D& r, const wchar_t *what )
	{
		DisplayString *d = text(TXT_LABEL, font(14, TRUE), UnicodeString(what));
		Int w, h;
		d->getSize(&w, &h);
		const Int pad = max(4, (Int)(7 * UAHud_scale()));
		Int x = (r.lo.x + r.hi.x - w) / 2 - pad;
		const Int above = r.lo.y - h - 2 * pad, y = above >= 2 ? above : r.hi.y + pad;
		x = max(2, min(x, (Int)TheDisplay->getWidth() - w - 2 * pad - 2));
		TheDisplay->drawFillRect(x, y, w + 2 * pad, h + pad, GameMakeColor(12, 16, 10, 240));
		TheDisplay->drawOpenRect(x, y, w + 2 * pad, h + pad, 1.0f, AMBER);
		d->draw(x + pad, y + pad / 2, GameMakeColor(255, 224, 160, 255), SHADE);
	}

	// what the top bar wants to say about the thing under the mouse; drawn over everything else
	UnicodeString s_hint;
	IRegion2D s_hintArea;

	/// how much of the damage of this kind the armour stops, in percent
	Int stopped( const Object *obj, DamageType type )
	{
		DamageInfoInput hit;
		hit.m_damageType = type;
		hit.m_amount = 100.0f;
		return 100 - (Int)(obj->estimateDamage(hit) + 0.5f);
	}

	struct Kind { DamageType type; const wchar_t *name; };
	const Kind ARMOR_KINDS[] =
	{
		{ DAMAGE_SMALL_ARMS, L"\u043a\u0443\u043b\u0456" }, { DAMAGE_ARMOR_PIERCING, L"\u0441\u043d\u0430\u0440\u044f\u0434\u0438" }, { DAMAGE_INFANTRY_MISSILE, L"\u0440\u0430\u043a\u0435\u0442\u0438" },
		{ DAMAGE_EXPLOSION, L"\u0432\u0438\u0431\u0443\u0445\u0438" }, { DAMAGE_FLAME, L"\u0432\u043e\u0433\u043e\u043d\u044c" }, { DAMAGE_POISON, L"\u043e\u0442\u0440\u0443\u0442\u0430" },
	};
	enum { ARMOR_MAIN = 4 };	// the first four make the short number on the health bar

	Int armorOf( const Object *obj )
	{
		Int sum = 0;
		for (Int i = 0; i < ARMOR_MAIN; ++i)
			sum += max(0, stopped(obj, ARMOR_KINDS[i].type));
		return sum / ARMOR_MAIN;
	}

	/// nullptr = not a weapon that takes health
	const wchar_t *damageName( DamageType type )
	{
		switch (type)
		{
			case DAMAGE_SMALL_ARMS: case DAMAGE_GATTLING: case DAMAGE_COMANCHE_VULCAN: return L"\u043a\u0443\u043b\u0456";
			case DAMAGE_ARMOR_PIERCING: return L"\u0441\u043d\u0430\u0440\u044f\u0434\u0438";
			case DAMAGE_INFANTRY_MISSILE: case DAMAGE_JET_MISSILES: case DAMAGE_STEALTHJET_MISSILES: return L"\u0440\u0430\u043a\u0435\u0442\u0438";
			case DAMAGE_EXPLOSION: case DAMAGE_AURORA_BOMB: case DAMAGE_LAND_MINE: return L"\u0432\u0438\u0431\u0443\u0445\u0438";
			case DAMAGE_FLAME: case DAMAGE_MOLOTOV_COCKTAIL: return L"\u0432\u043e\u0433\u043e\u043d\u044c";
			case DAMAGE_POISON: return L"\u043e\u0442\u0440\u0443\u0442\u0430";
			case DAMAGE_RADIATION: return L"\u0440\u0430\u0434\u0456\u0430\u0446\u0456\u044f";
			case DAMAGE_LASER: case DAMAGE_PARTICLE_BEAM: return L"\u043b\u0430\u0437\u0435\u0440";
			case DAMAGE_SNIPER: return L"\u0441\u043d\u0430\u0439\u043f\u0435\u0440";
			case DAMAGE_MELEE: return L"\u0437\u0431\u043b\u0438\u0437\u044c\u043a\u0430";
			default: return nullptr;
		}
	}

	/// damage of one shot with all bonuses, 0 = no such weapon
	Int damageOf( const Object *obj, Int slot, const wchar_t **name = nullptr, Int *range = nullptr )
	{
		const Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)slot);
		const wchar_t *kind = w ? damageName(w->getDamageType()) : nullptr;
		if (!kind)
			return 0;
		if (name) *name = kind;
		if (range) *range = (Int)(w->getAttackRange(obj) + 0.5f);
		return (Int)(w->getPrimaryDamage(obj) + 0.5f);
	}

	UnicodeString statsText( const Object *obj )
	{
		UnicodeString t, line;
		for (Int slot = 0; slot < WEAPONSLOT_COUNT; ++slot)
		{
			const wchar_t *name = L"";
			Int range = 0;
			const Int damage = damageOf(obj, slot, &name, &range);
			if (damage <= 0)
				continue;
			line.format(L"\u0423\u0440\u043e\u043d \u0437\u0430 \u043f\u043e\u0441\u0442\u0440\u0456\u043b: %d (%ls), \u0434\u0430\u043b\u044c\u043d\u0456\u0441\u0442\u044c %d\n", damage, name, range);
			t.concat(line);
		}
		t.concat(L"\u0411\u0440\u043e\u043d\u044f \u0433\u0430\u0441\u0438\u0442\u044c: ");
		for (Int i = 0; i < (Int)ARRAY_SIZE(ARMOR_KINDS); ++i)
		{
			line.format(i ? (i == 3 ? L",\n%ls %d%%" : L", %ls %d%%") : L"%ls %d%%", ARMOR_KINDS[i].name, stopped(obj, ARMOR_KINDS[i].type));
			t.concat(line);
		}
		return t;
	}

	UnicodeString clockText( UnsignedInt frames )
	{
		const Int secs = (frames + LOGICFRAMES_PER_SECOND - 1) / LOGICFRAMES_PER_SECOND;
		UnicodeString t;
		t.format(L"%d:%02d", secs / 60, secs % 60);
		return t;
	}

	Object *shopObject()
	{
		static const ThingTemplate *s_thing = nullptr;
		if (!s_thing && TheThingFactory)
			s_thing = TheThingFactory->findTemplate(SHOP_OBJECT, FALSE);
		Player *p = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		if (!s_thing || !p || !p->isPlayerActive() || !TheGameLogic || !TheGameLogic->isInGame())
			return nullptr;
		return p->findAnyExistingObjectWithThingTemplate(s_thing);
	}

	/// frames until the power is ready, 0 = ready, -1 = nobody has it
	Int waitFor( const CommandButton *command )
	{
		if (UASuperReset_isPower(command->getSpecialPowerTemplate()) && UASuperReset_count(ThePlayerList->getLocalPlayer()) == 0)
			return -1;	// a prize that the player has not won yet
		Object *obj = UAShortcut_findObject(command);
		SpecialPowerModuleInterface *m = obj ? obj->getSpecialPowerModule(command->getSpecialPowerTemplate()) : nullptr;
		if (!m)
			return -1;
		if (m->isReady())
			return 0;
		const Int left = (Int)m->getReadyFrame() - (Int)TheGameLogic->getFrame();
		return left > 1 ? left : 1;
	}

	Bool shopOpen() { return s_shop && !s_shop->winIsHidden(); }

	void openShop( Bool open )
	{
		if (!s_shop || open == shopOpen())
			return;
		s_shop->winHide(!open);
		if (open)
			s_shop->winBringToTop();
	}

	WindowMsgHandledType shopButtonInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
	{
		switch (msg)
		{
			case GWM_LEFT_DOWN: case GWM_LEFT_DRAG: case GWM_RIGHT_DOWN: case GWM_RIGHT_UP:
				return MSG_HANDLED;
			case GWM_LEFT_UP:
				if (window == s_shopClose)
					openShop(FALSE);
				else if (shopObject())
					openShop(!shopOpen());
				if (TheAudio)
				{
					AudioEventRTS click("GUIClick");
					TheAudio->addAudioEvent(&click);
				}
				return MSG_HANDLED;
			default:
				return MSG_IGNORED;
		}
	}

	void shopButtonDraw( GameWindow *window, WinInstanceData *instData )
	{
		const Bool usable = shopObject() != nullptr;
		const IRegion2D r = area(UAR_Shop);
		const Bool over = usable && mouseIn(r);
		if (over || shopOpen())
			glow(r);
		const Int h = (r.hi.y - r.lo.y) * 8 / 10, y = (r.lo.y + r.hi.y - h) / 2;
		IRegion2D icon; icon.lo.x = r.lo.x + (r.hi.x - r.lo.x) / 6; icon.lo.y = y; icon.hi.x = icon.lo.x + h; icon.hi.y = y + h;
		drawPicture(!usable ? "UA_Icon_crateOff" : over ? "UA_Icon_crateHi" : "UA_Icon_crate", icon);
		IRegion2D t = r; t.lo.x = icon.hi.x;
		centred(TXT_SHOP, t, 18, TRUE, UnicodeString(L"\u041c\u0410\u0413\u0410\u0417\u0418\u041d"), usable ? AMBER : DIM);
	}

	void shopCloseDraw( GameWindow *window, WinInstanceData *instData )
	{
		const IRegion2D r = area(UAR_ShopClose, FALSE, SHOP_LIFT);
		const Bool over = mouseIn(r);
		if (over)
			glow(r);
		IRegion2D i = r;
		const Int side = min(r.hi.x - r.lo.x, r.hi.y - r.lo.y);
		i.lo.x = (r.lo.x + r.hi.x - side) / 2; i.hi.x = i.lo.x + side;
		drawPicture(over ? "UA_Icon_closeHi" : "UA_Icon_close", i);
	}

	void shopDraw( GameWindow *window, WinInstanceData *instData )
	{
		drawPicture("UA_HudShopPanel", area(UAR_ArtShop, FALSE, SHOP_LIFT));
		centred(TXT_SHOP_TITLE, area(UAR_ShopTitle, FALSE, SHOP_LIFT), 18, TRUE, UnicodeString(L"\u041c\u0410\u0413\u0410\u0417\u0418\u041d"), AMBER);
		UAHudRect head = { UAR_Item[0].x0, UAR_ShopTitle.y1 + 15.0f, UAR_Item[1].x1, UAR_Item[0].y0 - 3.0f };
		centred(TXT_SHOP_HEAD, area(head, FALSE, SHOP_LIFT), 13, TRUE, UnicodeString(L"\u0414\u0440\u043e\u043d\u0438"), LIGHT);

		Player *p = ThePlayerList->getLocalPlayer();
		const UnsignedInt money = p && p->getMoney() ? p->getMoney()->countMoney() : 0;
		for (Int i = 0; i < SHOP_ITEMS; ++i)
		{
			const CommandButton *c = s_itemCommand[i];
			if (!c)
				continue;
			const Int wait = waitFor(c);
			const UnsignedInt cost = UAShop_powerCost(c->getSpecialPowerTemplate());
			UnicodeString t;
			Color color = AMBER;
			if (wait > 0)
			{
				t = clockText(wait);
				color = LIGHT;
			}
			else
			{
				t.format(L"$ %d", (Int)cost);
				if (wait < 0 || money < cost)
					color = GameMakeColor(226, 110, 92, 255);
			}
			centred(TXT_PRICE + i, area(UAR_Price[i], FALSE, SHOP_LIFT), 13, TRUE, t, color);
		}
	}

	// the item buttons draw their picture, the name goes over it
	void itemDraw( GameWindow *window, WinInstanceData *instData )
	{
		TheWindowManager->getPushButtonImageDrawFunc()(window, instData);
		for (Int i = 0; i < SHOP_ITEMS; ++i)
		{
			if (s_items[i] != window || !s_itemCommand[i])
				continue;
			IRegion2D r = area(UAR_Item[i], FALSE, SHOP_LIFT);
			if (BitIsSet(window->winGetStatus(), WIN_STATUS_ENABLED) && mouseIn(r))
				glow(r);
			// "Name ($150)" -> "Name"
			UnicodeString full = TheGameText->fetch(s_itemCommand[i]->getTextLabel()), t;
			const WideChar *s = full.str();
			Int n = 0;
			while (s[n] && !(s[n] == L' ' && s[n + 1] == L'('))
				++n;
			t.format(L"%.*ls", n, s);
			r.lo.y = r.hi.y - (r.hi.y - r.lo.y) * 30 / 100;
			TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, GameMakeColor(8, 11, 6, 190));
			centred(TXT_ITEM + i, r, 12, TRUE, t, LIGHT);
			return;
		}
	}

	// the defence button is round: the stock drawing of buttons knows only squares
	void glyphDraw( GameWindow *window, WinInstanceData *instData )
	{
		const IRegion2D r = area(UAR_Glyph);
		const Bool ready = BitIsSet(window->winGetStatus(), WIN_STATUS_ENABLED);
		drawPicture(!ready ? "UA_HudGlyphOff" : mouseIn(r) ? "UA_HudGlyphHi" : "UA_HudGlyph", r);
	}

	GameWindow *makeButton( GameWindow *parent, const CommandButton *command )
	{
		WinInstanceData inst;
		inst.init();
		BitSet(inst.m_style, GWS_PUSH_BUTTON | GWS_MOUSE_TRACK);
		GameWindow *b = TheWindowManager->gogoGadgetPushButton(parent, WIN_STATUS_ENABLED | WIN_STATUS_IMAGE | WIN_STATUS_NO_FOCUS,
																													 0, 0, 10, 10, &inst, nullptr, TRUE);
		if (!b)
			return nullptr;
		b->winSetStatus(WIN_STATUS_USE_OVERLAY_STATES);
		TheControlBar->setControlCommand(b, command);
		GadgetButtonSetText(b, UnicodeString::TheEmptyString);
		return b;
	}

	void iconButton( const char *window, const UAHudRect& r, const char *icon )
	{
		GameWindow *w = named(window);
		if (!w)
			return;
		AsciiString hi, off;
		hi.format("UA_Icon_%sHi", icon); off.format("UA_Icon_%sOff", icon);
		AsciiString normal; normal.format("UA_Icon_%s", icon);
		GadgetButtonSetEnabledImage(w, picture(normal.str()));
		GadgetButtonSetHiliteImage(w, picture(hi.str()));
		GadgetButtonSetHiliteSelectedImage(w, picture(hi.str()));
		GadgetButtonSetEnabledSelectedImage(w, picture(hi.str()));
		GadgetButtonSetDisabledImage(w, picture(off.str()));
		IRegion2D a = area(r);
		const Int side = min(a.hi.x - a.lo.x, a.hi.y - a.lo.y);
		a.lo.x = (a.lo.x + a.hi.x - side) / 2; a.hi.x = a.lo.x + side;
		a.lo.y = (a.lo.y + a.hi.y - side) / 2; a.hi.y = a.lo.y + side;
		place(w, a);
		w->winSetTooltipFunc(nullptr);	// the name shows at once, see UAHud_drawFront
	}

	void keep( GameWindow *w )
	{
		for (size_t i = 0; i < s_kept.size(); ++i)
			if (s_kept[i].window == w)
				return;
		Kept k;
		k.window = w; k.font = w->winGetFont();
		w->winGetScreenPosition(&k.x, &k.y);
		w->winGetSize(&k.w, &k.h);
		s_kept.push_back(k);
		for (GameWindow *c = w->winGetChild(); c; c = c->winGetNext())
			keep(c);
	}

	/// shrinks a whole context window with everything in it into a new place
	void fit( const char *name, const UAHudRect& to )
	{
		GameWindow *root = named(name);
		if (!root)
			return;
		keep(root);
		const IRegion2D r = area(to);
		Kept base = s_kept[0];
		for (size_t i = 0; i < s_kept.size(); ++i)
			if (s_kept[i].window == root)
				base = s_kept[i];
		if (base.w <= 0 || base.h <= 0)
			return;
		const Real sx = (Real)(r.hi.x - r.lo.x) / base.w, sy = (Real)(r.hi.y - r.lo.y) / base.h;
		for (size_t i = 0; i < s_kept.size(); ++i)
		{
			const Kept &k = s_kept[i];
			if (k.window != root && !root->winIsChild(k.window))
				continue;
			IRegion2D n;
			n.lo.x = r.lo.x + (Int)((k.x - base.x) * sx); n.lo.y = r.lo.y + (Int)((k.y - base.y) * sy);
			n.hi.x = n.lo.x + (Int)(k.w * sx); n.hi.y = n.lo.y + (Int)(k.h * sy);
			place(k.window, n);
			if (k.font)
			{
				Int size = (Int)(k.font->pointSize * sy * 1.1f);
				k.window->winSetFont(TheWindowManager->winFindFont(k.font->nameString, size < 7 ? 7 : size, k.font->bold));
			}
		}
	}

	void hide( const char *name )
	{
		GameWindow *w = named(name);
		if (w)
			w->winHide(TRUE);
	}
}

//-------------------------------------------------------------------------------------------------
Bool UAHud_on()
{
	static Bool s_on = FALSE;
	static Int s_tries = 5000;
	if (!s_on && s_tries > 0 && TheMappedImageCollection && TheDisplay)
	{
		--s_tries;
		s_on = UAStyle_on() && picture("UA_HudLeft") != nullptr;
	}
	return s_on;
}

Real UAHud_scale()
{
	const Real byHeight = TheDisplay->getHeight() / 1080.0f, byWidth = TheDisplay->getWidth() / 1800.0f;
	return (byHeight < byWidth ? byHeight : byWidth) * 0.88f;
}

Object *UAShortcut_findObject( const CommandButton *command )
{
	Player *p = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	const SpecialPowerTemplate *power = command ? command->getSpecialPowerTemplate() : nullptr;
	if (!p || !power)
		return nullptr;
	if (UAShop_powerCost(power) > 0 || UASuperReset_isPower(power))
		return shopObject();
	return p->findMostReadyShortcutSpecialPowerOfType(power->getSpecialPowerType());
}

//-------------------------------------------------------------------------------------------------
// The airfield in the river: a click shows who guards it and what for (like the pit of Roshan), and the prize that a
// player has won lies in a slot between the unit block and the money.
//-------------------------------------------------------------------------------------------------
namespace
{
	enum { AF_CLOSED, AF_GUARDED, AF_CRATES, AF_WAITING };

	Int counter( const char *name )
	{
		const TCounter *c = TheScriptEngine ? TheScriptEngine->getCounter(name) : nullptr;
		return c ? c->value : 0;
	}

	/// middle of the island in the world; FALSE on maps without it
	Bool airfieldPlace( Coord3D *at )
	{
		if (!UAHud_on() || !TheGameLogic || !TheGameLogic->isInGame() || !TheTerrainLogic)
			return FALSE;
		const Waypoint *w = TheTerrainLogic->getWaypointByName("AfC1");
		if (!w)
			return FALSE;
		*at = *w->getLocation();
		at->x -= 15.0f;
		at->y += 20.0f;
		at->z = TheTerrainLogic->getGroundHeight(at->x, at->y);
		return TRUE;
	}

	Bool cratesLie()
	{
		static UnsignedInt s_looked = 0;
		static Bool s_lie = FALSE;
		const UnsignedInt now = TheGameLogic->getFrame();
		if (now - s_looked >= LOGICFRAMES_PER_SECOND / 2 || now < s_looked)
		{
			s_looked = now;
			s_lie = FALSE;
			for (const Object *o = TheGameLogic->getFirstObject(); o && !s_lie; o = o->getNextObject())
				s_lie = strncmp(o->getTemplate()->getName().str(), "UA_AfCrate", 10) == 0;
		}
		return s_lie;
	}

	Int airfieldState()
	{
		if (TheScriptEngine->uaGetFlag("RzAfLive"))
			return AF_GUARDED;
		if (cratesLie())
			return AF_CRATES;
		return counter("RzAfRound") > 0 ? AF_WAITING : AF_CLOSED;
	}

	/// which guard and prizes to show: those that are there now, or the next ones
	Int airfieldRound( Int state )
	{
		const Int done = counter("RzAfRound");
		return max(1, min(3, state == AF_GUARDED || state == AF_CRATES ? done : done + 1));
	}

	UnicodeString airfieldText( Int state )
	{
		if (state == AF_GUARDED)
			return UnicodeString(L"\u041e\u0445\u043e\u0440\u043e\u043d\u0430 \u043d\u0430 \u043c\u0456\u0441\u0446\u0456");
		if (state == AF_CRATES)
			return UnicodeString(L"\u041f\u0440\u0438\u0437\u0438 \u043b\u0435\u0436\u0430\u0442\u044c \u043d\u0430 \u043f\u0435\u0440\u043e\u043d\u0456!");
		UnicodeString t;
		// the guard comes with wave 5; one wave a minute, RzA5Next counts down to the next one
		const Int left = state == AF_WAITING ? counter("RzAfTimer") : max(0, 4 - counter("RubizhWave")) * 60 * LOGICFRAMES_PER_SECOND + counter("RzA5Next");
		t.format(L"\u041e\u0445\u043e\u0440\u043e\u043d\u0430 \u0431\u0443\u0434\u0435 \u0447\u0435\u0440\u0435\u0437 %ls", clockText(max(0, left)).str());
		return t;
	}

	void openAirfield( Bool open )
	{
		if (!s_field || open == !s_field->winIsHidden())
			return;
		s_field->winHide(!open);
		if (open)
			s_field->winBringToTop();
	}

	WindowMsgHandledType airfieldInput( GameWindow *window, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		switch (msg)
		{
			case GWM_LEFT_DOWN: case GWM_LEFT_DRAG: case GWM_RIGHT_DOWN: case GWM_RIGHT_UP:
				return MSG_HANDLED;
			case GWM_LEFT_UP:
				openAirfield(window == s_fieldTag && s_field && s_field->winIsHidden());
				if (TheAudio)
				{
					AudioEventRTS click("GUIClick");
					TheAudio->addAudioEvent(&click);
				}
				return MSG_HANDLED;
			default:
				return MSG_IGNORED;
		}
	}

	IRegion2D placeOf( GameWindow *w )
	{
		Int x, y, cx, cy;
		w->winGetScreenPosition(&x, &y);
		w->winGetSize(&cx, &cy);
		IRegion2D r;
		r.lo.x = x; r.lo.y = y; r.hi.x = x + cx; r.hi.y = y + cy;
		return r;
	}

	/// the sign over the island
	void airfieldTagDraw( GameWindow *window, WinInstanceData * )
	{
		const IRegion2D r = placeOf(window);
		const Bool over = mouseIn(r);
		const Real k = UAHud_scale();
		TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, over ? GameMakeColor(44, 52, 28, 236) : GameMakeColor(14, 18, 11, 206));
		UAStyle_frame(r.lo.x, r.lo.y, r.hi.x, r.hi.y);
		const Int h = r.hi.y - r.lo.y, pad = (Int)(5 * k);
		IRegion2D icon;
		icon.lo.x = r.lo.x + pad; icon.lo.y = r.lo.y + pad; icon.hi.x = icon.lo.x + h - 2 * pad; icon.hi.y = r.hi.y - pad;
		drawPicture(over ? "UA_Icon_crateHi" : "UA_Icon_crate", icon);
		const Int state = airfieldState();
		DisplayString *a = text(TXT_AF_TAG, font(14, TRUE), UnicodeString(L"\u0410\u0415\u0420\u041e\u0414\u0420\u041e\u041c")), *b = text(TXT_AF_TAG2, font(12, FALSE), airfieldText(state));
		a->draw(icon.hi.x + pad, r.lo.y + (Int)(4 * k), AMBER, SHADE);
		b->draw(icon.hi.x + pad, r.lo.y + (Int)(22 * k), state == AF_CRATES ? GREEN : LIGHT, SHADE);
	}

	/// lines "picture|words" of a text of the map; returns the y under the last one
	Int listDraw( const AsciiString& label, Int slot, Int x, Int y, Int right, Color colour )
	{
		const Real k = UAHud_scale();
		const Int iw = (Int)(54 * k), ih = (Int)(43 * k), step = (Int)(49 * k);
		const UnicodeString all = TheGameText->fetch(label);
		const WideChar *s = all.str();
		for (Int n = 0; n < AF_ROWS && *s; ++n)
		{
			char name[64];
			Int i = 0;
			while (*s && *s != L'|' && i < 63)
				name[i++] = (char)*s++;
			name[i] = 0;
			if (*s == L'|')
				++s;
			const WideChar *from = s;
			while (*s && *s != L'\n')
				++s;
			UnicodeString words;
			words.format(L"%.*ls", (Int)(s - from), from);
			if (*s)
				++s;
			TheDisplay->drawFillRect(x, y, iw, ih, GameMakeColor(6, 8, 4, 255));
			if (const Image *image = picture(name))
				TheDisplay->drawImage(image, x + 1, y + 1, x + iw - 1, y + ih - 1);
			DisplayString *d = text(slot + n, font(14, FALSE), words);
			Int w, h;
			d->getSize(&w, &h);
			d->draw(x + iw + (Int)(10 * k), y + (ih - h) / 2, colour, SHADE);
			y += step;
		}
		return y;
	}

	Int lines( const AsciiString& label )
	{
		const UnicodeString all = TheGameText->fetch(label);
		Int n = 1;
		for (const WideChar *s = all.str(); *s; ++s)
			n += *s == L'\n' && s[1] ? 1 : 0;
		return min(n, (Int)AF_ROWS);
	}

	void airfieldDraw( GameWindow *window, WinInstanceData *instData )
	{
		UAHud_panelDraw(window, instData);
		const Real k = UAHud_scale();
		const IRegion2D r = placeOf(window);
		const Int state = airfieldState(), round = airfieldRound(state), x = r.lo.x + (Int)(18 * k);
		AsciiString guard, prize;
		guard.format("RUBIZH:AfGuard%d", round); prize.format("RUBIZH:AfPrize%d", round);
		IRegion2D head = r; head.lo.y += (Int)(10 * k); head.hi.y = head.lo.y + (Int)(26 * k);
		centred(TXT_AF_TITLE, head, 18, TRUE, UnicodeString(L"\u0410\u0415\u0420\u041e\u0414\u0420\u041e\u041c"), AMBER);
		head.lo.y = head.hi.y; head.hi.y += (Int)(20 * k);
		centred(TXT_AF_STATE, head, 13, FALSE, airfieldText(state), state == AF_CRATES ? GREEN : LIGHT);
		Int y = head.hi.y + (Int)(8 * k);
		text(TXT_AF_HEAD1, font(13, TRUE), UnicodeString(L"\u041f\u0420\u0418\u0417\u0418 \u0417\u0410 \u041f\u0415\u0420\u0415\u041c\u041e\u0413\u0423"))->draw(x, y, AMBER, SHADE);
		y = listDraw(prize, TXT_AF_PRIZE, x, y + (Int)(21 * k), r.hi.x, GameMakeColor(255, 226, 150, 255)) + (Int)(6 * k);
		text(TXT_AF_HEAD2, font(13, TRUE), UnicodeString(L"\u041e\u0425\u041e\u0420\u041e\u041d\u0410"))->draw(x, y, AMBER, SHADE);
		y = listDraw(guard, TXT_AF_GUARD, x, y + (Int)(21 * k), r.hi.x, LIGHT);
		text(TXT_AF_NOTE, font(12, FALSE), UnicodeString(round < 3 ? L"\u0429\u043e\u0440\u0430\u0437\u0443 \u043e\u0445\u043e\u0440\u043e\u043d\u0430 \u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0430, \u0430 \u043f\u0440\u0438\u0437\u0438 \u043a\u0440\u0430\u0449\u0456" : L"\u041d\u0430\u0439\u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0430 \u043e\u0445\u043e\u0440\u043e\u043d\u0430 \u0456 \u043d\u0430\u0439\u043a\u0440\u0430\u0449\u0456 \u043f\u0440\u0438\u0437\u0438"))->draw(x, y + (Int)(2 * k), DIM, SHADE);
		const IRegion2D c = placeOf(s_fieldClose);
		drawPicture(mouseIn(c) ? "UA_Icon_closeHi" : "UA_Icon_close", c);
	}

	/// the slot of the prize; it lights up when the prize has just come
	void prizeDraw( GameWindow *window, WinInstanceData *instData )
	{
		UAHud_panelDraw(window, instData);
		const IRegion2D r = placeOf(window);
		const Real k = UAHud_scale(), age = (timeGetTime() - s_prizeSince) / 1000.0f;
		const Real wave = 0.5f + 0.5f * sinf(age * (age < 8.0f ? 7.0f : 2.4f));
		const Int glowing = (Int)((age < 8.0f ? 210 : 70) * wave);
		for (Int i = 1; i <= 3; ++i)
			TheDisplay->drawOpenRect(r.lo.x - i, r.lo.y - i, r.hi.x - r.lo.x + 2 * i, r.hi.y - r.lo.y + 2 * i, 1.0f, GameMakeColor(255, 206, 110, glowing / i));
		IRegion2D t = r;
		t.lo.y = r.hi.y - (Int)(23 * k);
		const Int have = UASuperReset_count(ThePlayerList->getLocalPlayer());
		UnicodeString words;
		if (have > 1)
			words.format(L"\u041f\u0420\u0418\u0417 x%d", have);
		else
			words = UnicodeString(L"\u041f\u0420\u0418\u0417");
		centred(TXT_PRIZE, t, 13, TRUE, words, AMBER);
	}

	void prizeButtonDraw( GameWindow *window, WinInstanceData *instData )
	{
		const IRegion2D r = placeOf(window);
		drawPicture("UA_ResetCameo", r);
		if (mouseIn(r))
		{
			glow(r);
			UAHud_hint(r, UnicodeString(L"\u041e\u0414\u041d\u041e\u0420\u0410\u0417\u041e\u0412\u0418\u0419 \u041f\u0420\u0418\u0417: \u043f\u0435\u0440\u0435\u0437\u0430\u0440\u044f\u0434\u043a\u0430 \u0441\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u0457\n\u0423\u0441\u044f \u0442\u0432\u043e\u044f \u0441\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u044f, \u0449\u043e \u0437\u0430\u0440\u044f\u0434\u0436\u0430\u0454\u0442\u044c\u0441\u044f, \u043e\u0434\u0440\u0430\u0437\u0443 \u0433\u043e\u0442\u043e\u0432\u0430.\n\u041d\u0430\u0442\u0438\u0441\u043d\u0443\u0432, \u0456 \u043f\u0440\u0438\u0437 \u0437\u043d\u0438\u043a\u0430\u0454."));
		}
	}

	GameWindow *plain( GameWindow *parent, GameWinInputFunc input, GameWinDrawFunc draw )
	{
		GameWindow *w = TheWindowManager->winCreate(parent, WIN_STATUS_ENABLED | WIN_STATUS_NO_FOCUS, 0, 0, 10, 10, ControlBarSystem, nullptr);
		if (w)
		{
			w->winSetInputFunc(input);
			w->winSetDrawFunc(draw);
		}
		return w;
	}

	void put( GameWindow *w, Int x, Int y, Int cx, Int cy )
	{
		w->winSetPosition(x, y);
		w->winSetSize(cx, cy);
	}

	void makeFieldWindows()
	{
		if (!s_fieldTag && (s_fieldTag = plain(nullptr, airfieldInput, airfieldTagDraw)))
			s_fieldTag->winHide(TRUE);
		if (!s_field && (s_field = plain(nullptr, GameWinBlockInput, airfieldDraw)))
		{
			s_field->winHide(TRUE);
			s_fieldClose = plain(s_field, airfieldInput, []( GameWindow *, WinInstanceData * ) {});
		}
		if (!s_prize && (s_prize = plain(nullptr, GameWinBlockInput, prizeDraw)))
		{
			s_prize->winHide(TRUE);
			if (const CommandButton *c = TheControlBar->findCommandButton(PRIZE_BUTTON))
				if ((s_prizeButton = makeButton(s_prize, c)))
					s_prizeButton->winSetDrawFunc(prizeButtonDraw);
		}
	}

	void updateField()
	{
		const Real k = UAHud_scale();
		const Bool usable = s_master && !s_master->winIsHidden() && !TheInGameUI->isQuitMenuVisible();
		Coord3D at;
		const Bool here = usable && airfieldPlace(&at);
		if (s_fieldTag)
		{
			ICoord2D s;
			at.z += 75.0f;
			const Int w = (Int)(236 * k), h = (Int)(43 * k);
			Bool show = here && TheTacticalView->worldToScreenTriReturn(&at, &s) == View::WTS_INSIDE_FRUSTUM;
			show = show && s.y - h > (Int)(110 * k) && s.y < hudY(UAR_ArtCentre.y0) && s.x > w / 2 && s.x < (Int)TheDisplay->getWidth() - w / 2;
			if (show)
				put(s_fieldTag, s.x - w / 2, s.y - h, w, h);
			if (show == s_fieldTag->winIsHidden())
				s_fieldTag->winHide(!show);
		}
		if (s_field && !s_field->winIsHidden())
		{
			if (!here)
				openAirfield(FALSE);
			else
			{
				const Int round = airfieldRound(airfieldState());
				AsciiString guard, prize;
				guard.format("RUBIZH:AfGuard%d", round); prize.format("RUBIZH:AfPrize%d", round);
				const Int w = (Int)(330 * k), h = (Int)((64 + 21 + 6 + 21 + 26 + 49 * (lines(guard) + lines(prize))) * k), c = (Int)(24 * k);
				put(s_field, (Int)TheDisplay->getWidth() - w - (Int)(14 * k), (Int)(76 * k), w, h);
				if (s_fieldClose)
					put(s_fieldClose, w - c - (Int)(9 * k), (Int)(9 * k), c, c);
			}
		}
		if (s_prize)
		{
			const Bool show = usable && shopObject() && UASuperReset_count(ThePlayerList->getLocalPlayer()) > 0;
			if (show)
			{
				const Int w = (Int)(112 * k), h = (Int)(108 * k), pad = (Int)(7 * k);
				put(s_prize, (hudX(UAR_ArtCentre.x1) + hudX(UAR_ArtRight.x0) - w) / 2, hudY(1046.0f) - h, w, h);
				if (s_prizeButton)
					put(s_prizeButton, pad, pad, w - 2 * pad, (w - 2 * pad) * 4 / 5);
			}
			if (show == s_prize->winIsHidden())
			{
				if (show)
					s_prizeSince = timeGetTime();
				s_prize->winHide(!show);
			}
		}
	}

	void forgetField()
	{
		GameWindow *all[] = { s_fieldTag, s_field, s_prize };
		for (GameWindow *w : all)
			if (w && TheWindowManager)
				TheWindowManager->winDestroy(w);
		s_fieldTag = s_field = s_fieldClose = s_prize = s_prizeButton = nullptr;
	}
}

/// a click on the world while nothing is selected that could get an order
void UAHud_worldClick( const ICoord2D& mouse )
{
	Coord3D at, ground;
	if (!s_field || !airfieldPlace(&at) || TheInGameUI->getGUICommand() || !TheTacticalView->screenToTerrain(&mouse, &ground))
		return;
	const Real x = (ground.x - at.x) / 165.0f, y = (ground.y - at.y) / 310.0f;
	if (x * x + y * y < 1.0f)
	{
		const Drawable *d = TheInGameUI->getFirstSelectedDrawable();
		const Object *o = d ? d->getObject() : nullptr;
		if (!o || !o->isLocallyControlled() || o->isKindOf(KINDOF_IMMOBILE))
			openAirfield(TRUE);
	}
	else
		openAirfield(FALSE);
}

//-------------------------------------------------------------------------------------------------
void UAHud_forget()
{
	forgetField();
	if (s_shop && TheWindowManager)
		TheWindowManager->winDestroy(s_shop);
	s_shop = s_shopClose = s_master = s_glyph = s_shopButton = nullptr;
	for (Int i = 0; i < SHOP_ITEMS; ++i)
	{
		s_items[i] = nullptr;
		s_itemCommand[i] = nullptr;
	}
	s_kept.clear();
}

void UAHud_reset()
{
	openShop(FALSE);
	openAirfield(FALSE);
}

/// puts every window of the control bar in its place on our plates; runs after each change of the stock scheme
void ControlBar::uaHudLayout()
{
	if (!UAHud_on())
		return;
	s_master = m_contextParent[ CP_MASTER ];
	if (!s_master)
		return;

	// before anything moves: the first places of the context windows
	static const char *contexts[] = { "BeaconWindow", "UnderConstructionWindow", "ObserverPlayerInfoWindow", "ObserverPlayerListWindow", "OCLTimerWindow" };
	for (size_t i = 0; i < ARRAY_SIZE(contexts); ++i)
		if (GameWindow *w = named(contexts[i]))
			keep(w);

	s_masterY = hudY(UAR_ArtLeft.y0);
	m_defaultControlBarPosition.x = 0;
	m_defaultControlBarPosition.y = s_masterY;
	s_master->winSetPosition(0, s_masterY);
	s_master->winSetSize(TheDisplay->getWidth(), TheDisplay->getHeight() - s_masterY);

	// clicks go to the world everywhere but on the three plates
	const UAHudRect plateLeft = { 0, 742, 456, 1080 }, plateCentre = { 500, 864, 1420, 1080 }, plateRight = { 1548, 798, 1920, 1080 };
	GameWindow *centre = named("CenterBackground");
	place(centre, area(plateCentre));
	Int block = 0;
	for (GameWindow *w = s_master->winGetChild(); w; w = w->winGetNext())
	{
		if (w == centre || w->winGetChild() || w->winGetInputFunc() != GameWinBlockInput)
			continue;
		const AsciiString &n = w->winGetInstanceData()->m_decoratedNameString;
		if (n.isNotEmpty() && !n.endsWith(":"))
			continue;
		if (block < 2)
			place(w, area(block == 0 ? plateLeft : plateRight));
		else
			w->winHide(TRUE);
		++block;
	}

	// commands and the other contexts
	if (m_contextParent[ CP_COMMAND ])
		place(m_contextParent[ CP_COMMAND ], area(UAR_Commands));
	for (Int i = 0; i < MAX_COMMANDS_PER_SET && i < (Int)ARRAY_SIZE(UAR_Cmd); ++i)
		place(m_commandWindows[i], area(UAR_Cmd[i]));
	for (size_t i = 0; i < ARRAY_SIZE(contexts); ++i)
		fit(contexts[i], UAR_Commands);
	m_commandButtonBorderBuildColor = m_commandButtonBorderActionColor = GAME_COLOR_UNDEFINED;
	m_commandButtonBorderUpgradeColor = m_commandButtonBorderSystemColor = GAME_COLOR_UNDEFINED;

	// minimap, portrait with upgrades, build queue
	place("LeftHUD", UAR_Radar);
	const UAHudRect unit = { UAR_Portrait.x0, UAR_Portrait.y0, UAR_Portrait.x1, UAR_Upgrade[0].y1 };
	place(m_rightHUDWindow, area(unit));
	place(m_rightHUDUnitSelectParent, area(unit));
	place(m_rightHUDCameoWindow, area(UAR_Portrait));
	for (Int i = 0; i < MAX_RIGHT_HUD_UPGRADE_CAMEOS && i < (Int)ARRAY_SIZE(UAR_Upgrade); ++i)
		place(m_rightHUDUpgradeCameos[i], area(UAR_Upgrade[i]));
	if (GameWindow *queue = m_contextParent[ CP_BUILD_QUEUE ])
	{
		if (queue->winGetParent() != s_master)
			queue->winSetParent(s_master);
		place(queue, area(UAR_Queue));
		for (size_t i = 0; i < ARRAY_SIZE(UAR_Queue_); ++i)
		{
			AsciiString n; n.format("ButtonQueue%02d", (Int)i + 1);
			GameWindow *w = named(n.str());
			place(w, area(UAR_Queue_[i]));
			if (w)
				GadgetButtonSetDisabledImage(w, nullptr);
		}
	}

	// small buttons
	iconButton("ButtonOptions", UAR_Options, "menu");
	iconButton("PopupCommunicator", UAR_Chat, "chat");
	iconButton("ButtonPlaceBeacon", UAR_Beacon, "ping");
	iconButton("ButtonIdleWorker", UAR_Worker, "wrench");
	iconButton("ButtonGeneral", UAR_General, "star");
	m_generalButtonEnable = picture("UA_Icon_star");
	m_generalButtonHighlight = picture("UA_Icon_starHi");

	// money and power
	if (GameWindow *money = named("MoneyDisplay"))
	{
		place(money, area(UAR_Money));
		money->winSetFont(font(25, TRUE));
		money->winSetEnabledTextColors(GameMakeColor(255, 196, 84, 255), SHADE);
		money->winSetTooltipFunc(nullptr);
	}
	place("PowerWindow", UAR_Power);
	if (GameWindow *power = named("PowerWindow"))
		power->winSetTooltipFunc(nullptr);

	// parts that our look does not have
	hide("ButtonLarge"); hide("ButtonSmall"); hide("ButtonMedium");
	hide("GeneralsExp"); hide("ExpBarForeground"); hide("WinUAttack");

	// the generals' powers panel: a plain dark plate
	if (GameWindow *science = m_contextParent[ CP_PURCHASE_SCIENCE ])
		science->winSetDrawFunc(UAHud_panelDraw);

	// our own buttons
	if (!s_glyph)
		if (const CommandButton *c = findCommandButton(GLYPH_BUTTON))
		{
			s_glyph = makeButton(s_master, c);
			if (s_glyph)
				s_glyph->winSetDrawFunc(glyphDraw);
		}
	place(s_glyph, area(UAR_Glyph));
	if (!s_shopButton)
	{
		s_shopButton = TheWindowManager->winCreate(s_master, WIN_STATUS_ENABLED | WIN_STATUS_NO_FOCUS, 0, 0, 10, 10, nullptr, nullptr);
		if (s_shopButton)
		{
			s_shopButton->winSetInputFunc(shopButtonInput);
			s_shopButton->winSetDrawFunc(shopButtonDraw);
		}
	}
	place(s_shopButton, area(UAR_Shop));
	makeFieldWindows();

	if (!s_shop)
	{
		s_shop = TheWindowManager->winCreate(nullptr, WIN_STATUS_ENABLED | WIN_STATUS_NO_FOCUS, 0, 0, 10, 10, ControlBarSystem, nullptr);
		if (s_shop)
		{
			s_shop->winSetInputFunc(GameWinBlockInput);
			s_shop->winSetDrawFunc(shopDraw);
			s_shop->winHide(TRUE);
			s_shopClose = TheWindowManager->winCreate(s_shop, WIN_STATUS_ENABLED | WIN_STATUS_NO_FOCUS, 0, 0, 10, 10, nullptr, nullptr);
			if (s_shopClose)
			{
				s_shopClose->winSetInputFunc(shopButtonInput);
				s_shopClose->winSetDrawFunc(shopCloseDraw);
			}
			const CommandSet *goods = findCommandSet(SHOP_SET);
			for (Int i = 0; i < SHOP_ITEMS; ++i)
			{
				const CommandButton *c = goods ? goods->getCommandButton(i) : nullptr;
				if (!c || !c->getSpecialPowerTemplate())
					continue;
				s_items[i] = makeButton(s_shop, c);
				if (!s_items[i])
					continue;
				s_items[i]->winSetDrawFunc(itemDraw);
				s_itemCommand[i] = c;
			}
		}
	}
	if (s_shop)
	{
		place(s_shop, area(UAR_ArtShop, FALSE, SHOP_LIFT));
		place(s_shopClose, area(UAR_ShopClose, FALSE, SHOP_LIFT));
		for (Int i = 0; i < SHOP_ITEMS; ++i)
			place(s_items[i], area(UAR_Item[i], FALSE, SHOP_LIFT));
	}
}

//-------------------------------------------------------------------------------------------------
void UAHud_update()
{
	if (!s_master || !UAHud_on() || !TheGameLogic || !TheInGameUI)
		return;
	updateField();

	if (shopOpen())
	{
		// the panel goes away with the bar, without a shop, and as soon as a drone is picked and needs a place on the map
		Bool close = s_master->winIsHidden() || !shopObject();
		const CommandButton *pending = TheInGameUI->getGUICommand();
		Player *p = ThePlayerList->getLocalPlayer();
		const UnsignedInt money = p && p->getMoney() ? p->getMoney()->countMoney() : 0;
		for (Int i = 0; i < SHOP_ITEMS && !close; ++i)
		{
			if (!s_items[i])
				continue;
			if (pending && pending == s_itemCommand[i])
				close = TRUE;
			GadgetButtonSetEnabledImage(s_items[i], UAHud_sideImage(s_itemCommand[i]->getButtonImage()));
			s_items[i]->winEnable(waitFor(s_itemCommand[i]) == 0 && money >= UAShop_powerCost(s_itemCommand[i]->getSpecialPowerTemplate()));
		}
		if (close)
			openShop(FALSE);
	}

	if (s_glyph)
	{
		const CommandButton *c = (const CommandButton *)GadgetButtonGetData(s_glyph);
		s_glyph->winEnable(c && shopObject() && waitFor(c) == 0);
	}
}

//-------------------------------------------------------------------------------------------------
void UAHud_drawBack()
{
	const Int dy = slide();
	const Image *beam = picture("UA_HudBeam");
	if (beam)
	{
		const Int y0 = hudY(1054.0f) + dy, y1 = hudY(1080.0f) + dy;
		TheDisplay->drawImage(beam, hudX(440.0f), y0, hudX(512.0f), y1);
		TheDisplay->drawImage(beam, hudX(1408.0f), y0, hudX(1560.0f), y1);
	}
	drawPicture("UA_HudLeft", area(UAR_ArtLeft));
	drawPicture("UA_HudCentre", area(UAR_ArtCentre));
	drawPicture("UA_HudRight", area(UAR_ArtRight));
}

void UAHud_drawFront()
{
	Player *player = TheControlBar->getCurrentlyViewedPlayer();
	if (!player || !TheInGameUI)
		return;

	// an attack on the base: the frame of the minimap blinks red
	if (GameWindow *alarm = named("WinUAttack"))
	{
		if (!BitIsSet(alarm->winGetStatus(), WIN_STATUS_ENABLED))
		{
			const IRegion2D r = area(UAR_Radar);
			for (Int i = 0; i < 3; ++i)
				TheDisplay->drawOpenRect(r.lo.x - i, r.lo.y - i, r.hi.x - r.lo.x + 2 * i, r.hi.y - r.lo.y + 2 * i, 1.0f, GameMakeColor(255, 64, 44, 255));
		}
	}

	// defence button: ready or the time left
	const CommandButton *glyph = s_glyph ? (const CommandButton *)GadgetButtonGetData(s_glyph) : nullptr;
	const Int wait = glyph && shopObject() ? waitFor(glyph) : -1;
	if (wait == 0)
		centred(TXT_GLYPH, area(UAR_GlyphText), 12, TRUE, UnicodeString(L"\u0413\u041e\u0422\u041e\u0412\u041e"), GREEN);
	else if (wait > 0)
		centred(TXT_GLYPH, area(UAR_GlyphText), 13, TRUE, clockText(wait), AMBER);
	else
		centred(TXT_GLYPH, area(UAR_GlyphText), 12, TRUE, UnicodeString(L"\u2014"), DIM);

	// the selection: name and health
	Drawable *draw = TheInGameUI->getFirstSelectedDrawable();
	Object *obj = draw ? draw->getObject() : nullptr;
	if (obj)
	{
		const Int count = TheInGameUI->getSelectCount();
		UnicodeString name;
		if (count > 1)
			name.format(L"\u0412\u0438\u0431\u0440\u0430\u043d\u043e: %d", count);
		else if (draw->getTemplate())
			name = draw->getTemplate()->getDisplayName();
		centred(TXT_NAME, area(UAR_Name), 12, TRUE, name, GameMakeColor(206, 220, 176, 255));

		Real now = 0.0f, most = 0.0f;
		const DrawableList *all = TheInGameUI->getAllSelectedDrawables();
		for (DrawableListCIt it = all->begin(); it != all->end(); ++it)
		{
			Object *o = (*it) ? (*it)->getObject() : nullptr;
			BodyModuleInterface *body = o ? o->getBodyModule() : nullptr;
			if (body)
			{
				now += body->getHealth();
				most += body->getMaxHealth();
			}
		}
		if (most > 0.0f)
		{
			const Real part = now / most;
			const IRegion2D r = area(UAR_Health);
			if (part > 0.55f) gauge(r, part, 104, 176, 62, 40);
			else if (part > 0.25f) gauge(r, part, 214, 168, 50, 40);
			else gauge(r, part, 206, 72, 50, 40);
			UnicodeString t;
			t.format(L"%d / %d", (Int)(now + 0.5f), (Int)(most + 0.5f));
			centred(TXT_HEALTH, r, 12, TRUE, t, GameMakeColor(255, 255, 255, 255));

			// one unit: damage on the left end of the bar, armour on the right end; details under the mouse
			if (count == 1)
			{
				Int damage = 0;
				for (Int slot = 0; slot < WEAPONSLOT_COUNT && damage <= 0; ++slot)
					damage = damageOf(obj, slot);
				IRegion2D end = r;
				const Int w = (r.hi.x - r.lo.x) / 4;
				if (damage > 0)
				{
					end.hi.x = r.lo.x + w;
					t.format(L"\u0423\u0440\u043e\u043d %d", damage);
					centred(TXT_DAMAGE, end, 12, TRUE, t, GameMakeColor(255, 226, 160, 255));
				}
				end.lo.x = r.hi.x - w; end.hi.x = r.hi.x;
				t.format(L"\u0411\u0440\u043e\u043d\u044f %d%%", armorOf(obj));
				centred(TXT_ARMOR, end, 12, TRUE, t, GameMakeColor(200, 224, 255, 255));
			}
		}
	}

	// experience to the next general's rank, under the star
	const Int need = player->getSkillPointsLevelUp() - player->getSkillPointsLevelDown();
	if (need > 0)
	{
		const Real part = (Real)(player->getSkillPoints() - player->getSkillPointsLevelDown()) / need;
		const UAHudRect e = { UAR_General.x0 + 6.0f, UAR_General.y1 - 9.0f, UAR_General.x1 - 6.0f, UAR_General.y1 - 5.0f };
		const IRegion2D r = area(e);
		TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, GameMakeColor(10, 13, 8, 220));
		if (part > 0.0f)
			TheDisplay->drawFillRect(r.lo.x, r.lo.y, (Int)((r.hi.x - r.lo.x) * (part > 1.0f ? 1.0f : part)), r.hi.y - r.lo.y, AMBER);
	}

	// beacons are only for games with people: the button has a dim icon otherwise
	GameWindow *beacon = named("ButtonPlaceBeacon");
	if (!beacon || beacon->winIsHidden())
		drawPicture("UA_Icon_pingOff", area(UAR_Beacon));
}

/// 1 = West, 2 = East, 0 = no sides on this map
static Int sideOfPlayer( const Player *p )
{
	if (!p || !TheScriptEngine || !ThePlayerList)
		return 0;
	for (Int n = 0; n < MAX_SLOTS; ++n)
	{
		AsciiString name; name.format("player%d", n);
		if (ThePlayerList->findPlayerWithNameKey(NAMEKEY(name)) != p)
			continue;
		AsciiString west, east;
		west.format("RzP%dW", n); east.format("RzP%dE", n);
		return TheScriptEngine->uaGetFlag(west) ? 1 : TheScriptEngine->uaGetFlag(east) ? 2 : 0;
	}
	return 0;
}

Int UAHud_side( const Player *p ) { return sideOfPlayer(p); }

Int UAHud_sideOfObject( const Object *obj )
{
	Int side = sideOfPlayer(obj->getControllingPlayer());
	// buildings of the map belong to the creeps of a side
	if (side == 0 && obj->getTeam())
	{
		const char *team = obj->getTeam()->getName().str();
		side = strstr(team, "CW") ? 1 : strstr(team, "CE") ? 2 : 0;
	}
	return side;
}

const Image *UAHud_sideImage( const Image *image, const Object *owner )
{
	if (!image || !UAHud_on() || !TheMappedImageCollection || !TheGameLogic || !TheGameLogic->isInGame())
		return image;
	struct Versions { const Image *west, *east, *ukraine; };
	static std::map<const Image *, Versions> s_versions;
	std::map<const Image *, Versions>::iterator it = s_versions.find(image);
	if (it == s_versions.end())
	{
		AsciiString west = image->getName(), east = image->getName(), ukraine = image->getName();
		west.concat("_W"); east.concat("_E"); ukraine.concat("_UA");
		Versions v;
		v.west = TheMappedImageCollection->findImageByName(west);
		v.east = TheMappedImageCollection->findImageByName(east);
		v.ukraine = TheMappedImageCollection->findImageByName(ukraine);
		it = s_versions.insert(std::make_pair(image, v)).first;
	}
	// the Ukrainian army has its own pictures, also for the orders it shares with others
	if (it->second.ukraine)
	{
		const Player *p = owner ? owner->getControllingPlayer() : ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		if (p && p->getPlayerTemplate() && p->getPlayerTemplate()->getName() == "FactionGLAToxinGeneral")
			return it->second.ukraine;
	}
	if (!it->second.west || !it->second.east)
		return image;
	const Int side = owner ? UAHud_sideOfObject(owner) : ThePlayerList ? sideOfPlayer(ThePlayerList->getLocalPlayer()) : 0;
	return side == 1 ? it->second.west : side == 2 ? it->second.east : image;
}

/// after the whole interface: the name of whatever is under the mouse, at once and without the stock delay
void UAHud_hint( const IRegion2D& r, const UnicodeString& t )
{
	if (!mouseIn(r))
		return;
	s_hint = t;
	s_hintArea = r;
}

void UAHud_drawLabels()
{
	const UnicodeString hint = s_hint;
	s_hint.clear();
	if (!s_master || s_master->winIsHidden() || !UAHud_on() || !TheControlBar || !TheInGameUI || TheInGameUI->isQuitMenuVisible())
		return;
	Player *player = TheControlBar->getCurrentlyViewedPlayer();
	if (!player)
		return;
	if (!hint.isEmpty())
	{
		label(s_hintArea, hint.str());
		return;
	}
	if (TheInGameUI->getSelectCount() == 1)
	{
		const Drawable *d = TheInGameUI->getFirstSelectedDrawable();
		const Object *o = d ? d->getObject() : nullptr;
		const UAHudRect *spots[] = { &UAR_Portrait, &UAR_Health };
		for (size_t i = 0; o && o->getBodyModule() && i < ARRAY_SIZE(spots); ++i)
		{
			const IRegion2D r = area(*spots[i]);
			if (mouseIn(r))
			{
				label(r, statsText(o).str());
				return;
			}
		}
	}
	struct Hint { const UAHudRect *rect; const char *window; const wchar_t *name; };
	static const Hint hints[] =
	{
		{ &UAR_Options, "ButtonOptions", L"\u041c\u0435\u043d\u044e \u0433\u0440\u0438" },
		{ &UAR_Chat, "PopupCommunicator", L"\u0413\u0440\u0430\u0432\u0446\u0456 \u0439 \u0447\u0430\u0442" },
		{ &UAR_Beacon, "ButtonPlaceBeacon", L"\u041f\u043e\u0441\u0442\u0430\u0432\u0438\u0442\u0438 \u043c\u0430\u044f\u043a" },
		{ &UAR_Worker, "ButtonIdleWorker", L"\u0412\u0456\u043b\u044c\u043d\u0438\u0439 \u0431\u0443\u0434\u0456\u0432\u0435\u043b\u044c\u043d\u0438\u043a" },
		{ &UAR_General, "ButtonGeneral", L"\u041d\u0430\u0432\u0438\u0447\u043a\u0438 \u0433\u0435\u043d\u0435\u0440\u0430\u043b\u0430" },
		{ &UAR_Shop, nullptr, L"\u041c\u0430\u0433\u0430\u0437\u0438\u043d: \u0434\u0440\u043e\u043d\u0438" },
		{ &UAR_Money, nullptr, L"\u0413\u0440\u043e\u0448\u0456" },
	};
	for (size_t i = 0; i < ARRAY_SIZE(hints); ++i)
	{
		const IRegion2D r = area(*hints[i].rect);
		GameWindow *w = hints[i].window ? named(hints[i].window) : nullptr;
		const Bool there = !hints[i].window || (w && !w->winIsHidden());
		if (!mouseIn(r))
			continue;
		if (there && hints[i].window)
			glow(r);
		if (!there && hints[i].rect != &UAR_Beacon)
			continue;
		label(r, there ? hints[i].name : L"\u041c\u0430\u044f\u043a: \u0442\u0456\u043b\u044c\u043a\u0438 \u0432 \u043e\u043d\u043b\u0430\u0439\u043d\u0456");
	}
	{
		const IRegion2D r = area(UAR_Power);
		Energy *energy = player->getEnergy();
		if (energy && mouseIn(r))
		{
			const Int used = energy->getConsumption(), made = energy->getProduction();
			UnicodeString t;
			if (used > made)
				t.format(L"\u0415\u043d\u0435\u0440\u0433\u0456\u044f: \u043d\u0435 \u0432\u0438\u0441\u0442\u0430\u0447\u0430\u0454 %d\n\u0411\u0443\u0434\u0456\u0432\u043b\u0456 \u0431\u0435\u0440\u0443\u0442\u044c %d, \u0435\u043b\u0435\u043a\u0442\u0440\u043e\u0441\u0442\u0430\u043d\u0446\u0456\u0457 \u0434\u0430\u044e\u0442\u044c %d\n\u0420\u0430\u0434\u0430\u0440 \u0456 \u0437\u0430\u0445\u0438\u0441\u0442 \u0432\u0438\u043c\u043a\u043d\u0435\u043d\u0456, \u0431\u0443\u0434\u0443\u0454\u0442\u044c\u0441\u044f \u043f\u043e\u0432\u0456\u043b\u044c\u043d\u0456\u0448\u0435", used - made, used, made);
			else
				t.format(L"\u0415\u043d\u0435\u0440\u0433\u0456\u044f: \u0437\u0430\u043f\u0430\u0441 %d\n\u0411\u0443\u0434\u0456\u0432\u043b\u0456 \u0431\u0435\u0440\u0443\u0442\u044c %d, \u0435\u043b\u0435\u043a\u0442\u0440\u043e\u0441\u0442\u0430\u043d\u0446\u0456\u0457 \u0434\u0430\u044e\u0442\u044c %d", made - used, used, made);
			label(r, t.str());
		}
	}
}

void UAHud_drawPower( GameWindow *window )
{
	Player *player = TheControlBar->getCurrentlyViewedPlayer();
	Energy *energy = player ? player->getEnergy() : nullptr;
	if (!energy)
		return;
	const Int used = energy->getConsumption(), made = energy->getProduction();
	if (used <= 0 && made <= 0)
		return;
	IRegion2D r = area(UAR_Power), bolt = r;
	const Int side = (r.hi.y - r.lo.y) * 13 / 10, middle = (r.lo.y + r.hi.y) / 2;
	bolt.hi.x = bolt.lo.x + side; bolt.lo.y = middle - side / 2; bolt.hi.y = bolt.lo.y + side;
	r.lo.x = bolt.hi.x;
	const Real part = made > 0 ? (Real)used / made : 1.0f;
	if (used > made) gauge(r, 1.0f, 206, 72, 50, 20);
	else if (part > 0.85f) gauge(r, part, 222, 168, 54, 20);
	else gauge(r, part, 104, 176, 62, 20);
	UnicodeString t;
	t.format(L"%d / %d", used, made);
	centred(TXT_POWER, r, 10, TRUE, t, GameMakeColor(255, 255, 255, 255));
	drawPicture(used > made ? "UA_HudBoltLow" : "UA_HudBolt", bolt);
}

/// nothing selected: the emblem of the army stands in the frame of the portrait
void UAHud_drawPortrait( GameWindow *window )
{
	const Image *image = BitIsSet(window->winGetStatus(), WIN_STATUS_IMAGE) ? window->winGetEnabledImage(0) : nullptr;
	if (!image)
		return;
	const IRegion2D r = area(UAR_Portrait);
	TheDisplay->drawImage(image, r.lo.x, r.lo.y, r.hi.x, r.hi.y);
}

void UAHud_panelDraw( GameWindow *window, WinInstanceData *instData )
{
	Int x, y, w, h;
	window->winGetScreenPosition(&x, &y);
	window->winGetSize(&w, &h);
	TheDisplay->drawFillRect(x, y, w, h, GameMakeColor(14, 18, 11, 238));
	UAStyle_frame(x, y, x + w, y + h);
	UAStyle_frame(x + 3, y + 3, x + w - 3, y + h - 3);
}

/// the description of a button: above the plate it is on, or to the left of the shop
void UAHud_placePopup( GameWindow *popup, GameWindow *button )
{
	if (!popup || !button || !s_master)
		return;
	Int bx, by, bw, bh, w, h;
	button->winGetScreenPosition(&bx, &by);
	button->winGetSize(&bw, &bh);
	popup->winGetSize(&w, &h);
	const Int gap = max(6, (Int)(8 * UAHud_scale())), right = (Int)TheDisplay->getWidth() - w - gap;
	Int x = bx + bw / 2 - w / 2, y;
	if (s_shop && s_shop->winIsChild(button))
	{
		x = hudX(UAR_ArtShop.x0) - w - gap;
		y = by;
	}
	else if (bx < hudX(UAR_ArtLeft.x1))
		y = hudY(UAR_ArtLeft.y0) - h - gap;
	else if (bx > hudX(UAR_ArtRight.x0))
		y = min(by, hudY(UAR_ArtRight.y0)) - h - gap;
	else
		y = min(by, hudY(UAR_ArtCentre.y0)) - h - gap;
	popup->winSetPosition(max(gap, min(x, right)), max(gap, y));
}

//-------------------------------------------------------------------------------------------------
void UAHud_topRect( const UAHudRect& r, IRegion2D *out )
{
	const Real k = UAHud_scale();
	const Int cx = TheDisplay->getUILayoutOriginX() + TheDisplay->getUILayoutWidth() / 2;
	out->lo.x = cx + (Int)((r.x0 - 960.0f) * k); out->hi.x = cx + (Int)((r.x1 - 960.0f) * k);
	out->lo.y = (Int)(r.y0 * k); out->hi.y = (Int)(r.y1 * k);
}

Bool UAHud_topBar( Int cx )
{
	if (!UAHud_on() || !picture("UA_HudTop"))
		return FALSE;
	IRegion2D r;
	UAHud_topRect(UAR_ArtTop, &r);
	drawPicture("UA_HudTop", r);
	return TRUE;
}

/// the line of the in-game chat: in the middle, right above our plates
Int UAHud_chatTop() { return hudY(UAR_ArtCentre.y0) - (Int)(56 * UAHud_scale()); }

void UAHud_placeChat( GameWindow *parent, GameWindow *entry, GameWindow *type, GameWindow *clear )
{
	if (!UAHud_on() || !parent)
		return;
	const Real k = UAHud_scale();
	const Int w = (Int)(860 * k), h = (Int)(46 * k), pad = (Int)(7 * k), typeW = (Int)(150 * k), clearW = clear ? (Int)(110 * k) : 0;
	parent->winSetPosition(((Int)TheDisplay->getWidth() - w) / 2, hudY(UAR_ArtCentre.y0) - h - (Int)(10 * k));
	parent->winSetSize(w, h);
	parent->winSetDrawFunc(UAHud_panelDraw);
	if (type)
	{
		type->winSetPosition(pad, pad);
		type->winSetSize(typeW, h - 2 * pad);
		type->winSetFont(font(14, TRUE));
	}
	if (entry)
	{
		entry->winSetPosition(pad + typeW, pad);
		entry->winSetSize(w - typeW - clearW - 3 * pad, h - 2 * pad);
		entry->winSetFont(font(15, FALSE));
	}
	if (clear)
	{
		clear->winSetPosition(w - clearW - pad, pad);
		clear->winSetSize(clearW, h - 2 * pad);
		clear->winSetFont(font(13, TRUE));
	}
}
