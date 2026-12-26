// UA build: our own in-game interface.
//
// The stock control bar keeps working underneath: its windows, contexts and commands are the same, they only move
// to new places on plates drawn from our pictures (UA_H*, built by tools/front/hud.py together with UAHudLayout.h).
// New parts: the round defence button beside the minimap, health and name of the selection, and the shop panel.
// The shop shows the drones, nets and jammers of the command set UA_ShopPanelCommandSet and the goods of UAShop.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Energy.h"
#include "Common/MessageStream.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/OptionPreferences.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/UALang.h"
#include "GameClient/UAUnits.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/Eva.h"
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
#include "GameClient/UASkin.h"
#include "GameClient/UABorders.h"
#include "GameClient/UAStrikes.h"
#include "GameClient/UASignal.h"
#include "GameClient/UAStyle.h"
#include "GameClient/View.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/UABlackout.h"
#include "GameLogic/UACoalition.h"
#include "GameLogic/UACage.h"
#include "GameLogic/UAJammer.h"
#include "GameLogic/UASalvo.h"
#include "GameLogic/UAField.h"
#include "GameLogic/UAShop.h"
#include "GameLogic/UAGun.h"
#include "GameLogic/UAStrong.h"
#include "GameLogic/Weapon.h"

namespace
{
	enum { SHOP_ITEMS = 4, SHOP_TILES = 17, AF_ROWS = 7, AF_TILES = 4, AF_COLUMNS = 3 };
	const char *SHOP_OBJECT = "UA_RubizhHoldBeacon";
	const char *SHOP_SET = "UA_ShopPanelCommandSet";
	const char *GLYPH_BUTTON = "Command_UAHudHoldLine";
	const char *PRIZE_BUTTON = "Command_UAPanelSuperReset";
	const char *NIGHT_BUTTON = "Command_UAHudBlackout";

	enum { TXT_GLYPH, TXT_HEALTH, TXT_DAMAGE, TXT_ARMOR, TXT_NAME, TXT_POWER, TXT_SHOP, TXT_SHOP_TITLE, TXT_SHOP_HEAD, TXT_SHOP_HEAD2, TXT_SHOP_HEAD3, TXT_SHOP_HEAD4, TXT_SHOP_NOTE, TXT_LABEL,
		TXT_SHOP_TIP, TXT_SHOP_TIP2, TXT_ITEM, TXT_PRICE = TXT_ITEM + SHOP_TILES, TXT_AF_TAG = TXT_PRICE + SHOP_TILES, TXT_AF_TAG2, TXT_AF_TITLE, TXT_AF_STATE,
		TXT_AF_HEAD1, TXT_AF_HEAD2, TXT_AF_NOTE, TXT_AF_HP, TXT_AF_HIT, TXT_PRIZE, TXT_NIGHT, TXT_TIP_NAME, TXT_TIP_KEY, TXT_TIP_COST, TXT_AF_PRIZE, TXT_AF_GUARD = TXT_AF_PRIZE + AF_TILES,
		TXT_ST_BUTTON = TXT_AF_GUARD + AF_ROWS * AF_COLUMNS, TXT_ST_TITLE, TXT_ST_MARK, TXT_ST_HEAD, TXT_ST_STRIKE, TXT_ST_ASK, TXT_ST_ASK2,
		TXT_ST_FRIEND, TXT_ST_ITEM = TXT_ST_FRIEND + UACOALITION_FRIENDS, TXT_WATCH = TXT_ST_ITEM + UACOALITION_ITEMS, TXT_WATCH_HEAD = TXT_WATCH + 17, TXT_WATCH_NOTE, TXT_WATCH_WEST, TXT_WATCH_EAST, TXT_COUNT };

	DisplayString *s_text[TXT_COUNT] = {};
	GameWindow *s_master = nullptr, *s_glyph = nullptr, *s_shopButton = nullptr, *s_shop = nullptr;
	GameWindow *s_items[SHOP_ITEMS] = {};
	const CommandButton *s_itemCommand[SHOP_ITEMS] = {};
	Int s_masterY = 0;
	GameWindow *s_night = nullptr;
	DisplayString *s_tipText = nullptr;		///< the long part of a description
	UnicodeString s_tipName, s_tipKey, s_tipCost;
	// the airfield: sign over the island, panel, slot of the prize
	GameWindow *s_fieldTag = nullptr, *s_field = nullptr, *s_fieldClose = nullptr, *s_prize = nullptr, *s_prizeButton = nullptr;
	UnsignedInt s_prizeSince = 0;
	GameWindow *s_staffButton = nullptr, *s_staff = nullptr;		// help between friends
	enum { AIM_NOTHING, AIM_MARK, AIM_STRIKE, AIM_MINES, AIM_REPAIR, AIM_SMOKE, AIM_STRONG };
	Int s_aimGood = -1;										///< which strong good, with AIM_STRONG
	Int s_aim = AIM_NOTHING;							///< the next click on the map says where: of the staff or of the shop
	Int s_shopTip = -1;										///< place in the shop under the mouse
	UnicodeString s_shopTipName, s_shopTipWords;
	DisplayString *s_shopTipText = nullptr;

	// the first place of the windows that show a context (observer, construction and so on)
	struct Kept { GameWindow *window; Int x, y, w, h; GameFont *font; };
	std::vector<Kept> s_kept;

	const Color AMBER = GameMakeColor(236, 184, 78, 255), LIGHT = GameMakeColor(228, 230, 212, 255);
	const Color DIM = GameMakeColor(140, 148, 120, 255), GREEN = GameMakeColor(140, 214, 104, 255), SHADE = GameMakeColor(0, 0, 0, 210);
	const Color CARVED = GameMakeColor(44, 30, 8, 255);		///< letters cut into gold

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
		const Real k = UAHud_barScale(), w = (Real)TheDisplay->getWidth();
		if (x < 480.0f)
			return (Int)(x * k + 0.5f);
		if (x > 1500.0f)
			return (Int)(w - (1920.0f - x) * k + 0.5f);
		return (Int)(w * 0.5f + (x - 960.0f) * k + 0.5f);
	}

	Int hudY( Real y )
	{
		return (Int)(TheDisplay->getHeight() - (1080.0f - y) * UAHud_barScale() + 0.5f);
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

	/// the letters of the menu: narrow and heavy for headings, plain ones for the rest
	GameFont *font( Real px, Bool bold )
	{
		const Int points = (Int)(0.82f * UAHud_letters(px) + 0.5f);
		return TheWindowManager->winFindFont(bold && px >= 17 ? "UAOswald" : bold ? "UAInterBold" : "UAInter", points < 7 ? 7 : points, FALSE);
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
	void centred( Int slot, const IRegion2D& r, Real px, Bool bold, const UnicodeString& t, Color c, Color shade = SHADE, Bool left = FALSE )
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
		d->draw(left ? r.lo.x : (r.lo.x + r.hi.x - tw) / 2, (r.lo.y + r.hi.y - th) / 2, c, shade);
	}

	void drawPicture( const char *name, const IRegion2D& r )
	{
		const Image *image = picture(name);
		if (image)
			TheDisplay->drawImage(UAHud_square(image, r.hi.x - r.lo.x, r.hi.y - r.lo.y), r.lo.x, r.lo.y, r.hi.x, r.hi.y);
	}

	/// a sign with its clear edge: the picture is larger than the sign by 5 on each side
	void drawSign( const char *name, Real cx, Real cy, Real side )
	{
		if (const Image *image = picture(name))
		{
			const Int half = (Int)((side * 0.5f + 5.0f) * UAHud_barScale() + 0.5f);
			TheDisplay->drawImage(image, (Int)cx - half, (Int)cy - half, (Int)cx + half, (Int)cy + half);
		}
	}

	/// a whole button of metal, its shadow lies in a clear edge of 8 round the place
	void drawKey( const char *name, const IRegion2D& r )
	{
		const Int edge = (Int)(8 * UAHud_barScale() + 0.5f);
		if (const Image *image = picture(name))
			TheDisplay->drawImage(image, r.lo.x - edge, r.lo.y - edge, r.hi.x + edge, r.hi.y + edge);
	}

	/// a gauge of short segments with a light upper edge
	void gauge( const IRegion2D& r, Real part, Int red, Int green, Int blue, Int segments )
	{
		const Int pad = max(1, (Int)(2 * UAHud_barScale()));
		const Int x0 = r.lo.x + pad, y0 = r.lo.y + pad, w = r.hi.x - r.lo.x - 2 * pad, h = r.hi.y - r.lo.y - 2 * pad;
		if (part <= 0.0f || w <= 0 || h <= 0)
			return;
		if (part > 1.0f)
			part = 1.0f;
		const Int full = (Int)(w * part + 0.5f), gap = max(1, (Int)UAHud_barScale());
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
		TheDisplay->drawOpenRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, UAHud_barScale() > 1.5f ? 2.0f : 1.0f, GameMakeColor(255, 206, 110, 255));
	}

	/// name of the thing under the mouse, on a small plate above it
	void label( const IRegion2D& r, const wchar_t *what )
	{
		DisplayString *d = text(TXT_LABEL, font(14, TRUE), UnicodeString(what));
		Int w, h;
		d->getSize(&w, &h);
		const Int pad = max(4, (Int)(7 * UAHud_barScale()));
		Int x = (r.lo.x + r.hi.x - w) / 2 - pad;
		const Int above = r.lo.y - h - 2 * pad, y = above >= 2 ? above : r.hi.y + pad;
		x = max(2, min(x, (Int)TheDisplay->getWidth() - w - 2 * pad - 2));
		TheDisplay->drawFillRect(x, y, w + 2 * pad, h + pad, GameMakeColor(12, 14, 13, 240));
		TheDisplay->drawOpenRect(x, y, w + 2 * pad, h + pad, 1.0f, GameMakeColor(150, 122, 58, 255));
		d->draw(x + pad, y + pad / 2, GameMakeColor(236, 230, 214, 255), SHADE);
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

	const DamageType ARMOR_KINDS[] =
	{
		DAMAGE_SMALL_ARMS, DAMAGE_ARMOR_PIERCING, DAMAGE_INFANTRY_MISSILE,
		DAMAGE_EXPLOSION, DAMAGE_FLAME, DAMAGE_POISON,
	};
	enum { ARMOR_MAIN = 4 };	// the first four make the short number on the health bar

	Int armorOf( const Object *obj )
	{
		Int sum = 0;
		for (Int i = 0; i < ARMOR_MAIN; ++i)
			sum += max(0, stopped(obj, ARMOR_KINDS[i]));
		return sum / ARMOR_MAIN;
	}

	/// nullptr = not a weapon that takes health
	const wchar_t *damageName( DamageType type )
	{
		switch (type)
		{
			case DAMAGE_SMALL_ARMS: case DAMAGE_GATTLING: case DAMAGE_COMANCHE_VULCAN: return UA_T(L"\u043a\u0443\u043b\u0456", L"bullets");
			case DAMAGE_ARMOR_PIERCING: return UA_T(L"\u0441\u043d\u0430\u0440\u044f\u0434\u0438", L"shells");
			case DAMAGE_INFANTRY_MISSILE: case DAMAGE_JET_MISSILES: case DAMAGE_STEALTHJET_MISSILES: return UA_T(L"\u0440\u0430\u043a\u0435\u0442\u0438", L"rockets");
			case DAMAGE_EXPLOSION: case DAMAGE_AURORA_BOMB: case DAMAGE_LAND_MINE: return UA_T(L"\u0432\u0438\u0431\u0443\u0445\u0438", L"blasts");
			case DAMAGE_FLAME: case DAMAGE_MOLOTOV_COCKTAIL: return UA_T(L"\u0432\u043e\u0433\u043e\u043d\u044c", L"fire");
			case DAMAGE_POISON: return UA_T(L"\u043e\u0442\u0440\u0443\u0442\u0430", L"poison");
			case DAMAGE_RADIATION: return UA_T(L"\u0440\u0430\u0434\u0456\u0430\u0446\u0456\u044f", L"radiation");
			case DAMAGE_LASER: case DAMAGE_PARTICLE_BEAM: return UA_T(L"\u043b\u0430\u0437\u0435\u0440", L"laser");
			case DAMAGE_SNIPER: return UA_T(L"\u0441\u043d\u0430\u0439\u043f\u0435\u0440", L"sniper");
			case DAMAGE_MELEE: return UA_T(L"\u0437\u0431\u043b\u0438\u0437\u044c\u043a\u0430", L"melee");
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
			line.format(UA_T(L"\u0428\u043a\u043e\u0434\u0430 \u0437\u0430 \u043f\u043e\u0441\u0442\u0440\u0456\u043b: %d (%ls), \u0434\u0430\u043b\u044c\u043d\u0456\u0441\u0442\u044c %d\n", L"Damage per shot: %d (%ls), range %d\n"), damage, name, range);
			t.concat(line);
		}
		t.concat(UA_T(L"\u0411\u0440\u043e\u043d\u044f \u0433\u0430\u0441\u0438\u0442\u044c: ", L"Armour stops: "));
		for (Int i = 0; i < (Int)ARRAY_SIZE(ARMOR_KINDS); ++i)
		{
			line.format(i ? (i == 3 ? L",\n%ls %d%%" : L", %ls %d%%") : L"%ls %d%%", damageName(ARMOR_KINDS[i]), stopped(obj, ARMOR_KINDS[i]));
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

	const UAHudRect ST_BUTTON = UAR_Staff;

	/// the staff takes the right half of the row while it is there
	IRegion2D shopRect()
	{
		return area(s_staffButton && !s_staffButton->winIsHidden() ? UAR_ShopHalf : UAR_Shop);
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
		if (UABlackout_isPower(command->getSpecialPowerTemplate()))
			return UABlackout_state(ThePlayerList->getLocalPlayer()) == UABLACKOUT_READY ? 0 : -1;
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

	void staffAim( Int what )
	{
		TheInGameUI->setGUICommand(nullptr);
		TheInGameUI->placeBuildAvailable(nullptr, nullptr);
		s_aim = what;
	}

	void shopOrder( Int good, ObjectID target, const Coord3D& where )
	{
		GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_UA_SHOP);
		msg->appendIntegerArgument(good);
		msg->appendObjectIDArgument(target);
		msg->appendLocationArgument(where);
	}

	void openShop( Bool open )
	{
		if (!s_shop || open == shopOpen())
			return;
		s_shop->winHide(!open);
		if (open && s_field)
			s_field->winHide(TRUE);	// all of them stand at the right edge
		if (open && s_staff)
			s_staff->winHide(TRUE);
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
				if (shopObject())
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
		const IRegion2D r = shopRect();
		const Bool over = usable && mouseIn(r);
		// the way to spend money is the one golden thing on the bar
		UAHud_plate(!usable ? "UA_HKeyOff" : over || shopOpen() ? "UA_HGoldHi" : "UA_HGold", r);
		centred(TXT_SHOP, r, 25, TRUE, UnicodeString(UA_T(L"\u041c\u0410\u0413\u0410\u0417\u0418\u041d", L"SHOP")), usable ? CARVED : DIM, usable ? GameMakeColor(255, 226, 140, 120) : SHADE);
	}

	// The panel of the shop, 384 wide like the block of the money under it: twelve places in three columns. Above what can be
	// bought again and again (a net, a jammer, a repair and mines for a friend too), below what an army learns once.
	const UAHudRect SHOP_PANEL = { 1536.0f, 62.0f, 1920.0f, 770.0f }, SHOP_CLOSE = { 1880.0f, 70.0f, 1910.0f, 100.0f };
	// Closed it shows six big goods. Open it has five rows of smaller ones: the last row are the two strong goods of the army.
	// An army that can choose the gun of its tank has one row more: the panel grows upwards, or the pictures shrink where the
	// player has made the bar so large that nothing is left above.
	struct ShopLook { Real icon, row[6], more, strong, guns, top; };
	const ShopLook SHOP_FEW = { 104.0f, { 124.0f, 278.0f }, 434.0f, 0.0f, 0.0f, 62.0f };
	const ShopLook SHOP_ALL = { 80.0f, { 121.0f, 239.0f, 380.0f, 498.0f, 639.0f }, 358.0f, 617.0f, 0.0f, 62.0f };
	const ShopLook SHOP_GUNS = { 80.0f, { -20.0f, 98.0f, 239.0f, 357.0f, 639.0f, 498.0f }, 217.0f, 617.0f, 476.0f, -79.0f };
	const ShopLook SHOP_GUNS_LOW = { 60.0f, { 121.0f, 218.0f, 336.0f, 433.0f, 669.0f, 551.0f }, 315.0f, 648.0f, 530.0f, 62.0f };
	enum { TILE_MINES = 1, TILE_SMOKE = 2, TILE_REPAIR = 5, TILE_OWN = 6, TILE_STRONG = 12, TILE_GUN = 15 };
	const Int ITEM_TILE[SHOP_ITEMS] = { 0, 11, 3, 4 };		///< drone, drone with thermal sight, net, jammer

	/// a newcomer sees the six upper goods; whoever opened the lower half once keeps it open in later matches too
	Bool shopMore( Bool change = FALSE )
	{
		static Int s_more = -1;
		if (s_more >= 0 && !change)
			return s_more > 0;
		OptionPreferences pref;
		if (s_more < 0)
			s_more = pref["UAShopMore"].compareNoCase("yes") == 0;
		if (change)
		{
			s_more = !s_more;
			pref["UAShopMore"] = s_more ? "yes" : "no";
			pref.write();
		}
		return s_more > 0;
	}

	const ShopLook& shopLook()
	{
		if (!shopMore())
			return SHOP_FEW;
		if (!UAGun_sold(ThePlayerList->getLocalPlayer()))
			return SHOP_ALL;
		return hudY(SHOP_GUNS.top) > UAHud_topEnd() ? SHOP_GUNS : SHOP_GUNS_LOW;
	}

	/// from the top edge of the panel down
	UAHudRect shopTop( const UAHudRect& r )
	{
		const Real up = shopLook().top - SHOP_PANEL.y0;
		const UAHudRect out = { r.x0, r.y0 + up, r.x1, r.y1 + up };
		return out;
	}

	/// the line under the upper goods opens and closes the lower half
	UAHudRect shopLine( Real y )
	{
		const UAHudRect r = { SHOP_PANEL.x0 + 10.0f, y, SHOP_PANEL.x1 - 10.0f, y + 20.0f };
		return r;
	}

	UAHudRect shopPanel()
	{
		UAHudRect r = SHOP_PANEL;
		r.y0 = shopLook().top;
		if (!shopMore())
			r.y1 = SHOP_FEW.more + 34.0f;
		return r;
	}

	UAHudRect tileRect( Int tile )
	{
		const ShopLook& look = shopLook();
		const Real column = tile >= TILE_STRONG ? 0.25f + (tile % 3) * 1.5f : (Real)(tile % 3);
		const Real x = SHOP_PANEL.x0 + 14.0f + column * 122.0f + (112.0f - look.icon) * 0.5f, y = look.row[tile / 3];
		const UAHudRect r = { x, y, x + look.icon, y + look.icon };
		return r;
	}

	void placeShop()
	{
		place(s_shop, area(shopPanel(), FALSE));
		for (Int i = 0; i < SHOP_ITEMS; ++i)
			if (s_items[i])
			{
				place(s_items[i], area(tileRect(ITEM_TILE[i]), FALSE));
				s_items[i]->winHide(ITEM_TILE[i] >= TILE_OWN && !shopMore());
			}
	}

	/// the good of UAShop.h in this place, -1 = none
	Int tileGood( Int tile )
	{
		if (tile == TILE_MINES)
			return UASHOP_MINES;
		if (tile == TILE_REPAIR)
			return UASHOP_REPAIR;
		if (tile == TILE_SMOKE)
			return UASHOP_SMOKE;
		if (!shopMore())
			return -1;
		if (tile >= TILE_GUN)
			return UAGun_sold(ThePlayerList->getLocalPlayer()) ? UAGUN_FIRST + tile - TILE_GUN : -1;
		if (tile >= TILE_STRONG)
		{
			Int strong[UASTRONG_OWN];
			return tile - TILE_STRONG < UAStrong_goods(ThePlayerList->getLocalPlayer(), strong) ? strong[tile - TILE_STRONG] : -1;
		}
		Int goods[UASHOP_OWN];
		return tile >= TILE_OWN && tile - TILE_OWN < UAShop_goods(ThePlayerList->getLocalPlayer(), goods) ? goods[tile - TILE_OWN] : -1;
	}

	/// name and what stands under it; the picture dims when it cannot be bought now
	void tileText( Int tile, const UnicodeString& name, const UnicodeString& below, Color color, Bool dim )
	{
		const UAHudRect at = tileRect(tile);
		const Real mid = 0.5f * (at.x0 + at.x1), half = tile >= TILE_STRONG ? 88.0f : 61.0f;
		const UAHudRect n = { mid - half, at.y1 + 2.0f, mid + half, at.y1 + 19.0f }, b = { mid - half, at.y1 + 19.0f, mid + half, at.y1 + 37.0f };
		centred(TXT_ITEM + tile, area(n, FALSE), 12, TRUE, name, dim ? DIM : LIGHT);
		centred(TXT_PRICE + tile, area(b, FALSE), 14, TRUE, below, color);
	}

	/// the strongest good of an army: a double golden frame with heavy corners, a spark runs round it while it can be bought
	void strongFrame( const IRegion2D& r, Bool alive )
	{
		const Int w = r.hi.x - r.lo.x, h = r.hi.y - r.lo.y, t = max(2, (Int)(3 * UAHud_barScale())), c = w / 4;
		const Real wave = alive ? 0.5f + 0.5f * sinf((timeGetTime() % 100000u) * 0.003f) : 0.0f;
		const Color gold = alive ? GameMakeColor(236, 178, 62, 255) : GameMakeColor(118, 96, 48, 255);
		TheDisplay->drawOpenRect(r.lo.x - t, r.lo.y - t, w + 2 * t, h + 2 * t, (Real)t, GameMakeColor(236, 178, 62, (Int)(alive ? 120 + 90 * wave : 60)));
		for (Int i = 0; i < 4; ++i)
		{
			const Int x = i & 1 ? r.hi.x + t - c : r.lo.x - t, y = i & 2 ? r.hi.y : r.lo.y - t;
			TheDisplay->drawFillRect(x, y, c, t, gold);
			TheDisplay->drawFillRect(i & 1 ? r.hi.x : r.lo.x - t, i & 2 ? r.hi.y + t - c : r.lo.y - t, t, c, gold);
		}
		if (!alive)
			return;
		const Int round = 2 * (w + h);
		for (Int k = 0; k < 7; ++k)			// the spark and its tail
		{
			const Int at = (Int)((timeGetTime() % 3600u) * (Real)round / 3600.0f + round - k * t * 1.6f) % round;
			const Int x = at < w ? at : at < w + h ? w : at < 2 * w + h ? 2 * w + h - at : 0, y = at < w ? 0 : at < w + h ? at - w : at < 2 * w + h ? h : round - at;
			TheDisplay->drawFillRect(r.lo.x + x - t, r.lo.y + y - t, 2 * t, 2 * t, GameMakeColor(255, 236, 170, 230 - 32 * k));
		}
	}

	void shopTile( Int tile, Int good )
	{
		const Player *me = ThePlayerList->getLocalPlayer();
		Int left = 0;
		const UAShopState state = UAShop_state(me, good, &left);
		if (state == UASHOP_NOTHING)
			return;
		const IRegion2D r = area(tileRect(tile), FALSE);
		const Int w = r.hi.x - r.lo.x, h = r.hi.y - r.lo.y;
		const CommandButton *button = UAShop_button(good);
		const Image *image = UAShop_picture(good) ? picture(UAShop_picture(good)) : nullptr;
		if (!image && button)
			image = UAHud_sideImage(button->getButtonImage());
		TheDisplay->drawFillRect(r.lo.x, r.lo.y, w, h, GameMakeColor(6, 8, 4, 255));
		if (image)
			TheDisplay->drawImage(UAHud_square(image, w, h), r.lo.x, r.lo.y, r.hi.x, r.hi.y);

		UnicodeString below, words;
		Color color = AMBER;
		Bool dim = FALSE;
		below.format(L"$ %d", UAShop_price(me, good));
		words = UAShop_words(good);
		switch (state)
		{
			case UASHOP_BOUGHT:
				below = UnicodeString(UA_T(L"\u0454", L"owned"));
				color = GREEN;
				break;
			case UASHOP_COMING:
				below.format(UA_T(L"\u0457\u0434\u0435, %ls", L"in %ls"), clockText(left).str());
				color = LIGHT;
				break;
			case UASHOP_WAIT:
				below = clockText(left);
				color = LIGHT;
				dim = TRUE;
				break;
			case UASHOP_BUSY:
				dim = TRUE;
				words.concat(UAGun_is(good) ? UA_T(L"\n\n\u0417\u0430\u0447\u0435\u043a\u0430\u0439: \u0442\u0430\u043d\u043a\u0438 \u0441\u0430\u043c\u0435 \u043e\u0442\u0440\u0438\u043c\u0443\u044e\u0442\u044c \u0456\u043d\u0448\u0443 \u0433\u0430\u0440\u043c\u0430\u0442\u0443.", L"\n\nWait: your tanks are getting the other gun.") : UA_T(L"\n\n\u0417\u0430\u0447\u0435\u043a\u0430\u0439: \u043f\u043e\u043f\u0435\u0440\u0435\u0434\u043d\u044f \u043f\u043e\u043a\u0443\u043f\u043a\u0430 \u0449\u0435 \u0432 \u0434\u043e\u0440\u043e\u0437\u0456.", L"\n\nWait: your last purchase is still on its way."));
				break;
			case UASHOP_AFTER: case UASHOP_BUILDING:
			{
				UnicodeString need;
				need.format(UA_T(L"\n\n\u0421\u043f\u0435\u0440\u0448\u0443 \u043f\u043e\u0442\u0440\u0456\u0431\u043d\u043e: %ls", L"\n\nNeeded first: %ls"), UAShop_missing(good).str());
				words.concat(need);
				color = DIM;
				dim = TRUE;
				break;
			}
			case UASHOP_POOR:
				color = GameMakeColor(226, 110, 92, 255);
				break;
			default:
				break;
		}
		if (dim)
			TheDisplay->drawFillRect(r.lo.x, r.lo.y, w, h, GameMakeColor(10, 12, 8, 160));
		if (state == UASHOP_COMING)			// fills from below like a cup
		{
			const Int part = h - h * left / (UAGun_is(good) ? (Int)UAGUN_REFIT : 30 * LOGICFRAMES_PER_SECOND);
			TheDisplay->drawFillRect(r.lo.x, r.hi.y - part, w, part, GameMakeColor(242, 181, 58, 90));
		}
		const Bool aims = (good == UASHOP_MINES && s_aim == AIM_MINES) || (good == UASHOP_REPAIR && s_aim == AIM_REPAIR) || (good == UASHOP_SMOKE && s_aim == AIM_SMOKE) || (s_aim == AIM_STRONG && good == s_aimGood);
		TheDisplay->drawOpenRect(r.lo.x, r.lo.y, w, h, aims ? 3.0f : 1.0f, state == UASHOP_BOUGHT ? GREEN : aims ? AMBER : GameMakeColor(120, 124, 92, 255));
		if (mouseIn(r))
		{
			if (state == UASHOP_FOR_SALE)
				glow(r);
			s_shopTip = tile;
			s_shopTipName = UAShop_name(good);
			s_shopTipWords = words;
		}
		if (UAShop_strong(good))
			strongFrame(r, !dim);
		tileText(tile, UAShop_name(good), below, color, dim);
	}

	/// what the good under the mouse does, to the left of the panel
	void shopTipDraw()
	{
		const Real k = UAHud_barScale();
		const Int w = (Int)(330 * k), pad = (Int)(15 * k);
		if (!s_shopTipText)
			s_shopTipText = TheDisplayStringManager->newDisplayString();
		if (s_shopTipText->getFont() != font(15, FALSE))
			s_shopTipText->setFont(font(15, FALSE));
		s_shopTipText->setWordWrap(w - 2 * pad);
		if (s_shopTipText->getText().compare(s_shopTipWords) != 0)
			s_shopTipText->setText(s_shopTipWords);
		DisplayString *name = text(TXT_SHOP_TIP, font(17, TRUE), s_shopTipName);
		Int nw, nh, bw, bh;
		name->getSize(&nw, &nh);
		s_shopTipText->getSize(&bw, &bh);
		const Int h = nh + bh + (Int)(36 * k), x = area(SHOP_PANEL, FALSE).lo.x - w - max(6, (Int)(8 * k));
		const Int y = min(area(tileRect(s_shopTip), FALSE).lo.y, (Int)TheDisplay->getHeight() - h);
		IRegion2D back;
		back.lo.x = x; back.lo.y = y; back.hi.x = x + w; back.hi.y = y + h;
		UAHud_plate("UA_HPanel", back);
		name->draw(x + pad, y + (Int)(12 * k), AMBER, SHADE);
		s_shopTipText->draw(x + pad, y + (Int)(22 * k) + nh, LIGHT, SHADE);
	}

	void shopDraw( GameWindow *window, WinInstanceData *instData )
	{
		const Player *me = ThePlayerList->getLocalPlayer();
		if (!me || !me->getMoney())
			return;
		const IRegion2D all = area(shopPanel(), FALSE);
		UAHud_plate("UA_HPanel", all);
		const UAHudRect title = { SHOP_PANEL.x0 + 40.0f, 70.0f, SHOP_PANEL.x1 - 40.0f, 98.0f };
		const UAHudRect again = { SHOP_PANEL.x0 + 10.0f, 101.0f, SHOP_PANEL.x1 - 10.0f, 121.0f };
		centred(TXT_SHOP_TITLE, area(shopTop(title), FALSE), 19, TRUE, UnicodeString(UA_T(L"\u041c\u0410\u0413\u0410\u0417\u0418\u041d", L"SHOP")), AMBER);
		drawPicture(mouseIn(area(shopTop(SHOP_CLOSE), FALSE)) ? "UA_HCloseHi" : "UA_HClose", area(shopTop(SHOP_CLOSE), FALSE));
		centred(TXT_SHOP_HEAD, area(shopTop(again), FALSE), 13, TRUE, UnicodeString(UA_T(L"\u0429\u043e\u0440\u0430\u0437\u0443, \u0434\u043b\u044f \u0441\u0435\u0431\u0435 \u0439 \u0434\u043b\u044f \u0434\u0440\u0443\u0433\u0430", L"Any time, for you and your friends")), LIGHT);
		const IRegion2D line = area(shopLine(shopLook().more), FALSE);
		TheDisplay->drawFillRect(line.lo.x, line.lo.y - 2, line.hi.x - line.lo.x, 1, GameMakeColor(120, 124, 92, 200));
		const Bool overMore = mouseIn(line);
		if (overMore)
			glow(line);
		if (shopMore())
			centred(TXT_SHOP_HEAD2, line, 13, TRUE, UnicodeString(UA_T(L"\u0422\u0432\u043e\u044f \u0430\u0440\u043c\u0456\u044f, \u0440\u0430\u0437 \u043d\u0430 \u0432\u0435\u0441\u044c \u0431\u0456\u0439", L"Your army, once for the whole match")), overMore ? AMBER : LIGHT);
		else
			centred(TXT_SHOP_HEAD2, line, 15, TRUE, UnicodeString(UA_T(L"\u0429\u0415: \u0422\u041e\u0412\u0410\u0420\u0418 \u0422\u0412\u041e\u0404\u0407 \u0410\u0420\u041c\u0406\u0407", L"MORE: GOODS OF YOUR ARMY")), AMBER);

		if (shopMore())
		{
			const IRegion2D under = area(shopLine(shopLook().strong), FALSE);
			TheDisplay->drawFillRect(under.lo.x, under.lo.y - 2, under.hi.x - under.lo.x, 1, GameMakeColor(236, 178, 62, 200));
			centred(TXT_SHOP_HEAD3, under, 13, TRUE, UnicodeString(UA_T(L"\u0421\u0438\u043b\u044c\u043d\u0456 \u0442\u043e\u0432\u0430\u0440\u0438, \u0437 10-\u0457 \u0445\u0432\u0438\u043b\u0438\u043d\u0438", L"Strong goods, from minute 10")), AMBER);
			if (shopLook().guns > 0.0f)
			{
				const IRegion2D choice = area(shopLine(shopLook().guns), FALSE);
				TheDisplay->drawFillRect(choice.lo.x, choice.lo.y - 2, choice.hi.x - choice.lo.x, 1, GameMakeColor(120, 124, 92, 200));
				centred(TXT_SHOP_HEAD4, choice, 13, TRUE, UnicodeString(UA_T(L"\u0413\u0430\u0440\u043c\u0430\u0442\u0430 \u0434\u043b\u044f \u0422-64, \u043e\u0434\u043d\u0430 \u0437 \u0434\u0432\u043e\u0445", L"Gun for the T-64, one of two")), LIGHT);
			}
		}
		s_shopTip = -1;
		const UnsignedInt money = me->getMoney()->countMoney();
		for (Int i = 0; i < SHOP_ITEMS; ++i)
		{
			const CommandButton *c = s_itemCommand[i];
			if (!c || (ITEM_TILE[i] >= TILE_OWN && !shopMore()))
				continue;
			const SpecialPowerTemplate *power = c->getSpecialPowerTemplate();
			const Int wait = waitFor(c);
			const UnsignedInt cost = UAShop_powerCost(power);
			UnicodeString t;
			t.format(L"$ %d", (Int)cost);
			if (wait > 0)
				t = clockText(wait);
			const wchar_t *name = UACage_isPower(power) ? UA_T(L"\u0421\u0456\u0442\u043a\u0430", L"Net") : UAJammer_isPower(power) ? UA_T(L"\u0420\u0415\u0411", L"Jammer")
				: i == 0 ? UA_T(L"\u0420\u043e\u0437\u0432\u0456\u0434\u043d\u0438\u043a", L"Scout") : UA_T(L"\u0422\u0435\u043f\u043b\u043e\u0432\u0456\u0437\u043e\u0440", L"Thermal");
			tileText(ITEM_TILE[i], UnicodeString(name), t, wait > 0 ? LIGHT : wait < 0 || money < cost ? GameMakeColor(226, 110, 92, 255) : AMBER, wait != 0);
		}
		for (Int tile = 0; tile < SHOP_TILES; ++tile)
			if (tileGood(tile) >= 0)
				shopTile(tile, tileGood(tile));
		if (s_shopTip >= 0)
			shopTipDraw();
	}

	WindowMsgHandledType shopInput( GameWindow *window, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		const WindowMsgHandledType blocked = GameWinBlockInput(window, msg, 0, 0);
		if (msg != GWM_LEFT_UP)
			return blocked;
		if (mouseIn(area(shopTop(SHOP_CLOSE), FALSE)))
			openShop(FALSE);
		if (mouseIn(area(shopLine(shopLook().more), FALSE)))
		{
			shopMore(TRUE);
			placeShop();
		}
		for (Int tile = 0; tile < SHOP_TILES; ++tile)
		{
			const Int good = tileGood(tile);
			if (good < 0 || !mouseIn(area(tileRect(tile), FALSE)))
				continue;
			const UAShopState state = UAShop_state(ThePlayerList->getLocalPlayer(), good);
			if (state == UASHOP_POOR && TheEva)
				TheEva->setShouldPlay(EVA_InsufficientFunds);
			if (state != UASHOP_FOR_SALE)
				break;
			if (good >= UASHOP_MINES && !UAGun_is(good))
			{
				s_aimGood = good;
				staffAim(UAStrong_is(good) ? AIM_STRONG : good == UASHOP_MINES ? AIM_MINES : good == UASHOP_SMOKE ? AIM_SMOKE : AIM_REPAIR);		// the next click on the map takes the place
				openShop(FALSE);
			}
			else
			{
				Coord3D nowhere;
				nowhere.zero();
				shopOrder(good, INVALID_ID, nowhere);
			}
			break;
		}
		if (TheAudio)
		{
			AudioEventRTS click("GUIClick");
			TheAudio->addAudioEvent(&click);
		}
		return MSG_HANDLED;
	}

	// goods of the shop: only the picture; name, price and description come under the mouse
	void itemDraw( GameWindow *window, WinInstanceData *instData )
	{
		Int x, y, w, h;
		window->winGetScreenPosition(&x, &y);
		window->winGetSize(&w, &h);
		IRegion2D r;
		r.lo.x = x; r.lo.y = y; r.hi.x = x + w; r.hi.y = y + h;
		const Bool on = BitIsSet(window->winGetStatus(), WIN_STATUS_ENABLED);
		const Image *image = nullptr;
		for (Int i = 0; i < SHOP_ITEMS; ++i)
			if (s_items[i] == window && s_itemCommand[i])
			{
				const SpecialPowerTemplate *power = s_itemCommand[i]->getSpecialPowerTemplate();
				image = picture(UACage_isPower(power) ? "UA_ShopNet" : UAJammer_isPower(power) ? "UA_ShopJammer" : i == 0 ? "UA_ShopScout" : "UA_ShopThermal");
			}
		if (image)
		{
			TheDisplay->drawImage(UAHud_square(image, w, h), x, y, x + w, y + h);
			if (!on)
				TheDisplay->drawFillRect(x, y, w, h, GameMakeColor(10, 12, 8, 160));
			TheDisplay->drawOpenRect(x, y, w, h, 1.0f, GameMakeColor(120, 124, 92, 255));
		}
		else
			TheWindowManager->getPushButtonImageDrawFunc()(window, instData);
		if (on && mouseIn(r))
			glow(r);
	}

	/// night camouflage: bright when it can be used, a countdown while the base is dark
	void nightDraw( GameWindow *window, WinInstanceData *instData )
	{
		const IRegion2D r = area(UAR_Night);
		const Player *me = ThePlayerList->getLocalPlayer();
		const UABlackoutState state = UABlackout_state(me);
		const Bool ready = state == UABLACKOUT_READY, on = state == UABLACKOUT_ON, over = ready && mouseIn(r);
		const Real k = UAHud_barScale();
		UAHud_plate(over || on ? "UA_HKeyHi" : ready ? "UA_HKey" : "UA_HKeyOff", r);
		if (ready)			// it can be used now: the edge breathes
		{
			const Real wave = 0.5f + 0.5f * sinf((timeGetTime() % 100000u) * 0.004f);
			TheDisplay->drawOpenRect(r.lo.x + 2, r.lo.y + 2, r.hi.x - r.lo.x - 4, r.hi.y - r.lo.y - 4, k > 1.5f ? 2.0f : 1.0f, GameMakeColor(190, 214, 255, (Int)(40 + 150 * wave)));
		}
		drawSign(over || on ? "UA_HMoonHi" : ready ? "UA_HMoon" : "UA_HMoonOff", r.lo.x + 23 * k, 0.5f * (r.lo.y + r.hi.y), 30);
		IRegion2D t = r;
		t.lo.x += (Int)(40 * k); t.hi.x -= (Int)(3 * k);
		UnicodeString words(UA_T(L"\u0422\u0415\u041c\u041d\u041e", L"DARK"));
		if (on)
			words.format(UA_T(L"%d \u0441", L"%d s"), (UABlackout_framesLeft(me) + LOGICFRAMES_PER_SECOND - 1) / LOGICFRAMES_PER_SECOND);
		centred(TXT_NIGHT, t, on ? 24 : 17, TRUE, words, over || on ? AMBER : ready ? LIGHT : DIM);
	}

	// the shield of the lines stands in a round window, its time runs round it: a ring that is open below, where the words are
	void glyphDraw( GameWindow *window, WinInstanceData *instData )
	{
		const IRegion2D r = area(UAR_Glyph);
		const CommandButton *c = (const CommandButton *)GadgetButtonGetData(window);
		const Bool ready = BitIsSet(window->winGetStatus(), WIN_STATUS_ENABLED), over = ready && mouseIn(r);
		const Real k = UAHud_barScale(), cx = 0.5f * (r.lo.x + r.hi.x), cy = 0.5f * (r.lo.y + r.hi.y);
		Real part = ready ? 1.0f : 0.0f;
		if (!ready && c && shopObject())
			if (Object *obj = UAShortcut_findObject(c))
				if (SpecialPowerModuleInterface *m = obj->getSpecialPowerModule(c->getSpecialPowerTemplate()))
					part = min(1.0f, m->getPercentReady());
		const Real wave = 0.5f + 0.5f * sinf((timeGetTime() % 100000u) * 0.004f);
		enum { TICKS = 40 };
		for (Int i = 0; i < TICKS; ++i)
		{
			const Real turn = (0.5f + 0.125f + 0.75f * (i + 0.5f) / TICKS) * 2.0f * PI, sx = sinf(turn), sy = -cosf(turn);
			const Bool full = (i + 0.5f) / TICKS <= part;
			const Color col = !full ? GameMakeColor(66, 70, 62, 255) : ready ? GameMakeColor(255, 206, 104, (Int)(170 + 85 * wave)) : GameMakeColor(222, 166, 66, 255);
			TheDisplay->drawLine((Int)(cx + 43.0f * k * sx + 0.5f), (Int)(cy + 43.0f * k * sy + 0.5f), (Int)(cx + 50.0f * k * sx + 0.5f), (Int)(cy + 50.0f * k * sy + 0.5f), max(2.0f, 3.4f * k), col);
		}
		if (ready && UAStrikes_atHome())		// a superweapon is coming: this is the answer
		{
			const Real beat = 0.5f + 0.5f * sinf((timeGetTime() % 100000u) * 0.012f);
			TheDisplay->drawOpenRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, max(2.0f, 4.0f * k), GameMakeColor(255, 96, 70, (Int)(70 + 185 * beat)));
		}
		drawSign(!ready ? "UA_HGlyphOff" : over ? "UA_HGlyphHi" : "UA_HGlyph", cx, cy - 3.0f * k, 62);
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
		hi.format("UA_H%sHi", icon); off.format("UA_H%sOff", icon);
		AsciiString normal; normal.format("UA_H%s", icon);
		GadgetButtonSetEnabledImage(w, picture(normal.str()));
		GadgetButtonSetHiliteImage(w, picture(hi.str()));
		GadgetButtonSetHiliteSelectedImage(w, picture(hi.str()));
		GadgetButtonSetEnabledSelectedImage(w, picture(hi.str()));
		GadgetButtonSetDisabledImage(w, picture(off.str()));
		IRegion2D a = area(r);			// the picture has a clear edge of 8 for the shadow
		const Int edge = (Int)(8 * UAHud_barScale() + 0.5f);
		a.lo.x -= edge; a.lo.y -= edge; a.hi.x += edge; a.hi.y += edge;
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

	// Who lost his headquarters or came to look on: the list of the players, or the numbers of one of them, over the
	// empty places of the orders.
	enum { WATCH_PLAYERS = 8, WATCH_NAME = WATCH_PLAYERS, WATCH_NUMBERS };
	const char *const WATCH_INFO[] = { "StaticTextObsUnits", "StaticTextObsBuildings", "StaticTextObsUnitsKilled", "StaticTextObsUnitsLost",
		"StaticTextNumberOfUnits", "StaticTextNumberOfBuildings", "StaticTextNumberOfUnitsKilled", "StaticTextNumberOfUnitsLost" };
	Bool s_watchSides = FALSE;
	GameWindow *s_watch[WATCH_NUMBERS + ARRAY_SIZE(WATCH_INFO)] = {};

	void watchBack( GameWindow *, WinInstanceData * )
	{
		const Int edge = max(1, (Int)(3 * UAHud_barScale()));
		const IRegion2D r = area(UAR_Commands);
		TheDisplay->drawFillRect(r.lo.x - edge, r.lo.y - edge, r.hi.x - r.lo.x + 2 * edge, r.hi.y - r.lo.y + 2 * edge, GameMakeColor(10, 13, 11, 255));
	}

	IRegion2D windowArea( GameWindow *window )
	{
		IRegion2D r;
		window->winGetScreenPosition(&r.lo.x, &r.lo.y);
		window->winGetSize(&r.hi.x, &r.hi.y);
		r.hi.x += r.lo.x; r.hi.y += r.lo.y;
		return r;
	}

	/// the sign of an army as on the top plate, whole and not stretched
	void watchSign( const Player *p, const IRegion2D& r )
	{
		if (!p || !p->getPlayerTemplate())
			return;
		AsciiString key;
		key.format("UA_Army_%s", p->getPlayerTemplate()->getName().str());
		const Image *image = picture(key.str());
		if (!image)
			image = p->getPlayerTemplate()->getEnabledImage();
		if (!image)
			return;
		const Int side = min(r.hi.x - r.lo.x, r.hi.y - r.lo.y), x = (r.lo.x + r.hi.x - side) / 2, y = (r.lo.y + r.hi.y - side) / 2;
		TheDisplay->drawImage(image, x, y, x + side, y + side);
	}

	/// the colour of the player as a stripe: as letters a dark blue or violet can't be read
	void watchName( Int slot, IRegion2D r, Real px, const UnicodeString& name, Color colour )
	{
		const Int bar = max(2, (Int)(3 * UAHud_barScale() + 0.5f)), h = r.hi.y - r.lo.y;
		TheDisplay->drawFillRect(r.lo.x, r.lo.y + h / 6, bar, h - h / 3, colour);
		r.lo.x += 3 * bar;
		centred(slot, r, px, TRUE, name, LIGHT, SHADE, TRUE);
	}

	void watchButtonDraw( GameWindow *window, WinInstanceData * )
	{
		// the whole row is the button: sign, colour and name
		IRegion2D r = windowArea(window), sign = r;
		if (mouseIn(r))
			glow(r);
		Player *p = (Player *)GadgetButtonGetData(window);
		const Int in = max(1, (Int)(3 * UAHud_barScale() + 0.5f));
		sign.lo.x += in; sign.lo.y += in; sign.hi.y -= in; sign.hi.x = sign.lo.x + sign.hi.y - sign.lo.y;
		watchSign(p, sign);
		for (Int i = 0; p && i < WATCH_PLAYERS; ++i)
		{
			AsciiString n;
			n.format("ButtonPlayer%d", i);
			if (named(n.str()) != window || !s_watch[i])
				continue;
			r.lo.x = sign.hi.x + 2 * in;
			r.hi.x -= in;
			watchName(TXT_WATCH + i, r, 15, s_watchSides ? p->getPlayerDisplayName() : GadgetStaticTextGetText(s_watch[i]), p->getPlayerColor());
		}
	}

	void watchFlagDraw( GameWindow *window, WinInstanceData * )
	{
		watchSign(TheControlBar->getObserverLookAtPlayer(), windowArea(window));
	}

	/// West on the left and East on the right with a heading, or one after another where the map has no sides
	void watchSort()
	{
		GameWindow *sign[WATCH_PLAYERS];
		Int side[WATCH_PLAYERS], count[3] = {};
		for (Int i = 0; i < WATCH_PLAYERS; ++i)
		{
			AsciiString n;
			n.format("ButtonPlayer%d", i);
			sign[i] = named(n.str());
			const Bool there = sign[i] && !BitIsSet(sign[i]->winGetStatus(), WIN_STATUS_HIDDEN);
			side[i] = there ? UAHud_side((const Player *)GadgetButtonGetData(sign[i])) : -1;
			if (side[i] >= 0)
				++count[side[i]];
		}
		s_watchSides = count[0] == 0 && count[1] <= 3 && count[2] <= 3 && count[1] + count[2] > 0;
		const Real x0 = UAR_Commands.x0, y0 = UAR_Commands.y0, wide = (UAR_Commands.x1 - x0) * 0.5f, high = (UAR_Commands.y1 - y0) * 0.25f;
		Int row[3] = { 0, 1, 1 };
		for (Int i = 0; i < WATCH_PLAYERS; ++i)
		{
			if (side[i] < 0)
				continue;
			const Int column = s_watchSides ? side[i] - 1 : i / 4, line = s_watchSides ? row[side[i]]++ : i % 4;
			const Real x = x0 + column * wide, y = y0 + line * high;
			const UAHudRect at = { x + 5, y, x + wide - 6, y + high };
			place(sign[i], area(at));
		}
		if (s_watchSides)
		{
			const UAHudRect west = { x0 + 8, y0, x0 + wide, y0 + high }, east = { x0 + wide + 8, y0, x0 + 2 * wide, y0 + high };
			centred(TXT_WATCH_WEST, area(west), 17, TRUE, UnicodeString(UA_T(L"\u0417\u0410\u0425\u0406\u0414", L"WEST")), GameMakeColor(169, 201, 255, 255), SHADE, TRUE);
			centred(TXT_WATCH_EAST, area(east), 17, TRUE, UnicodeString(UA_T(L"\u0421\u0425\u0406\u0414", L"EAST")), GameMakeColor(255, 179, 156, 255), SHADE, TRUE);
		}
	}

	void watchListDraw( GameWindow *window, WinInstanceData *data )
	{
		watchBack(window, data);
		watchSort();
		const UAHudRect head = { UAR_Portrait.x0, 890.0f, UAR_Portrait.x1, 920.0f }, note = { UAR_Portrait.x0, 922.0f, UAR_Portrait.x1, 944.0f };
		centred(TXT_WATCH_HEAD, area(head), 22, TRUE, UnicodeString(UA_T(L"\u0413\u041b\u042f\u0414\u0410\u0427", L"WATCHING")), AMBER);
		centred(TXT_WATCH_NOTE, area(note), 13, FALSE, UnicodeString(UA_T(L"\u0412\u0438\u0431\u0435\u0440\u0438 \u0433\u0440\u0430\u0432\u0446\u044f", L"Choose a player")), LIGHT);
	}

	void watchTextDraw( GameWindow *window, WinInstanceData * )
	{
		Int slot = 0;
		while (slot < (Int)ARRAY_SIZE(s_watch) && s_watch[slot] != window)
			++slot;
		if (slot == (Int)ARRAY_SIZE(s_watch))
			return;
		IRegion2D r = windowArea(window);
		const UnicodeString t = GadgetStaticTextGetText(window);
		if (slot == WATCH_NAME)
			watchName(TXT_WATCH + slot, r, 20, t, window->winGetEnabledTextColor());
		else if (slot < WATCH_NUMBERS + (Int)ARRAY_SIZE(WATCH_INFO) / 2)
		{
			const wchar_t *const what[] = { UA_T(L"\u0412\u0456\u0439\u0441\u044c\u043a\u0430", L"Troops"), UA_T(L"\u0411\u0443\u0434\u0456\u0432\u043b\u0456", L"Buildings"),
				UA_T(L"\u0417\u043d\u0438\u0449\u0435\u043d\u043e", L"Destroyed"), UA_T(L"\u0412\u0442\u0440\u0430\u0447\u0435\u043d\u043e", L"Lost") };
			centred(TXT_WATCH + slot, r, 14, FALSE, UnicodeString(what[slot - WATCH_NUMBERS]), LIGHT);
		}
		else
			centred(TXT_WATCH + slot, r, 25, TRUE, t, AMBER);
	}

	void watchNothing( GameWindow *, WinInstanceData * ) {}

	void watchText( Int slot, const char *name, const UAHudRect& r )
	{
		s_watch[slot] = named(name);
		place(s_watch[slot], area(r));
		if (s_watch[slot])
			s_watch[slot]->winSetDrawFunc(watchTextDraw);
	}

	void watchLayout()
	{
		// "see through" would skip the drawing of these two
		if (GameWindow *list = named("ObserverPlayerListWindow"))
		{
			list->winClearStatus(WIN_STATUS_SEE_THRU);
			list->winSetDrawFunc(watchListDraw);
		}
		if (GameWindow *info = named("ObserverPlayerInfoWindow"))
		{
			info->winClearStatus(WIN_STATUS_SEE_THRU);
			info->winSetDrawFunc(watchBack);
		}
		for (Int i = 0; i < WATCH_PLAYERS; ++i)
		{
			AsciiString n;
			n.format("ButtonPlayer%d", i);
			if (GameWindow *w = named(n.str()))
				w->winSetDrawFunc(watchButtonDraw);
			n.format("StaticTextPlayer%d", i);
s_watch[i] = named(n.str());					// keeps the name, the button draws it
			if (s_watch[i])
			{
				s_watch[i]->winSetDrawFunc(watchNothing);
				s_watch[i]->winSetSize(0, 0);
			}
		}

		const Real x0 = UAR_Commands.x0, y0 = UAR_Commands.y0;
		const UAHudRect flag = { 614.0f, 867.0f, 728.0f, 981.0f }, name = { x0 + 6, y0 + 4, x0 + 420, y0 + 44 }, back = { x0 + 434, y0 + 4, UAR_Commands.x1 - 4, y0 + 42 };
		place("WinFlag", flag);
		place("WinGeneralPortrait", flag);
		if (GameWindow *w = named("WinFlag"))
			w->winSetDrawFunc(watchFlagDraw);
		place("ButtonCancel", back);
		if (GameWindow *w = named("ButtonCancel"))
			w->winSetFont(font(15, TRUE));
		watchText(WATCH_NAME, "StaticTextPlayerName", name);
		const Int columns = ARRAY_SIZE(WATCH_INFO) / 2;
		for (Int i = 0; i < 2 * columns; ++i)
		{
			const Real w = (UAR_Commands.x1 - x0) / columns, x = x0 + (i % columns) * w, y = i < columns ? y0 + 62 : y0 + 88;
			const UAHudRect r = { x + 2, y, x + w - 2, y + (i < columns ? 24 : 50) };
			watchText(WATCH_NUMBERS + i, WATCH_INFO[i], r);
		}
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
		s_on = UAStyle_on() && picture("UA_HLeft") != nullptr;
	}
	return s_on;
}

// the bar takes four fifths of what the 1920x1080 places say; on a small screen it stops shrinking, or nobody can read it
static const Real BAR_SIZE = 0.8f, BAR_LEAST = 0.6f;

Real UAHud_barScale()
{
	const Real byHeight = TheDisplay->getHeight() / 1080.0f, byWidth = TheDisplay->getWidth() / 1800.0f;
	const Real whole = byHeight < byWidth ? byHeight : byWidth;
	const Real k = max(whole * BAR_SIZE, min(whole, BAR_LEAST)) * UAHud_size() * 0.01f;
	return min(whole, k);		// more would push the three plates into each other
}

/// the player's own size of the bar in percent, 100 = as it comes; only for this computer
static Int s_hudSize = 0;

Int UAHud_size()
{
	if (!s_hudSize)
	{
		OptionPreferences pref;
		const OptionPreferences::const_iterator it = pref.find("UAHudSize");
		s_hudSize = it == pref.end() ? 100 : clamp<Int>(UAHUD_SIZE_MIN, atoi(it->second.str()), UAHUD_SIZE_MAX);
	}
	return s_hudSize;
}

void UAHud_setSize( Int percent, OptionPreferences *pref )
{
	percent = clamp<Int>(UAHUD_SIZE_MIN, percent, UAHUD_SIZE_MAX);
	const Bool other = percent != UAHud_size();
	s_hudSize = percent;
	if (pref)
	{
		AsciiString value;
		value.format("%d", percent);
		(*pref)["UAHudSize"] = value;
	}
	// in a match the windows of the bar move at once, also while the game is paused
	if (other && s_master && TheControlBar)
		TheControlBar->uaHudLayout();
}

/// a letter of px units at the size of the bar: the small ones shrink less than the metal round them
Real UAHud_letters( Real px )
{
	const Real tiny = px <= 16.0f ? 1.0f : px >= 24.0f ? 0.0f : (24.0f - px) / 8.0f;
	return px * UAHud_barScale() * (1.0f + 0.13f * tiny);
}

/// what stands over the field has its own size
Real UAHud_scale()
{
	const Real byHeight = TheDisplay->getHeight() / 1080.0f, byWidth = TheDisplay->getWidth() / 1800.0f;
	return 0.88f * min(byHeight, byWidth);
}

Object *UAShortcut_findObject( const CommandButton *command )
{
	Player *p = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	const SpecialPowerTemplate *power = command ? command->getSpecialPowerTemplate() : nullptr;
	if (!p || !power)
		return nullptr;
	if (UAShop_powerCost(power) > 0 || UASuperReset_isPower(power) || UABlackout_isPower(power))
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
			return UnicodeString(UA_T(L"\u0417\u0430\u0445\u043e\u043f\u0438\u043b\u0438 \u0441\u0435\u043f\u0430\u0440\u0430\u0442\u0438\u0441\u0442\u0438", L"Held by separatists"));
		if (state == AF_CRATES)
			return UnicodeString(UA_T(L"\u041f\u0440\u0438\u0437\u0438 \u043b\u0435\u0436\u0430\u0442\u044c \u043d\u0430 \u043f\u0435\u0440\u043e\u043d\u0456!", L"Prizes are on the apron!"));
		UnicodeString t;
		// the guard comes with wave 5; one wave a minute, RzA5Next counts down to the next one
		const Int left = state == AF_WAITING ? counter("RzAfTimer") : max(0, 4 - counter("RubizhWave")) * 60 * LOGICFRAMES_PER_SECOND + counter("RzA5Next");
		t.format(UA_T(L"\u0421\u0435\u043f\u0430\u0440\u0430\u0442\u0438\u0441\u0442\u0438 \u0447\u0435\u0440\u0435\u0437 %ls", L"Separatists in %ls"), clockText(max(0, left)).str());
		return t;
	}

	void openAirfield( Bool open )
	{
		if (!s_field || open == !s_field->winIsHidden())
			return;
		s_field->winHide(!open);
		if (open)
			openShop(FALSE);
		if (open && s_staff)
			s_staff->winHide(TRUE);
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
		const Real k = UAHud_barScale();
		UAHud_plate(over ? "UA_HTileOn" : "UA_HTile", r);
		const Int h = r.hi.y - r.lo.y, pad = (Int)(5 * k);
		IRegion2D icon;
		icon.lo.x = r.lo.x + pad; icon.lo.y = r.lo.y + pad; icon.hi.x = icon.lo.x + h - 2 * pad; icon.hi.y = r.hi.y - pad;
		drawPicture(over ? "UA_HCrateHi" : "UA_HCrate", icon);
		const Int state = airfieldState();
		DisplayString *a = text(TXT_AF_TAG, font(14, TRUE), UnicodeString(UA_T(L"\u0410\u0415\u0420\u041e\u0414\u0420\u041e\u041c", L"AIRFIELD"))), *b = text(TXT_AF_TAG2, font(12, FALSE), airfieldText(state));
		a->draw(icon.hi.x + pad, r.lo.y + (Int)(4 * k), AMBER, SHADE);
		b->draw(icon.hi.x + pad, r.lo.y + (Int)(22 * k), state == AF_CRATES ? GREEN : LIGHT, SHADE);
	}

	/// one line "a|b|c" of a text of the map, cut into parts; FALSE when there are no more lines
	Bool nextRow( const WideChar *& s, UnicodeString *part, Int parts )
	{
		if (!*s)
			return FALSE;
		for (Int i = 0; i < parts; ++i)
		{
			const WideChar *from = s;
			while (*s && *s != L'|' && *s != L'\n')
				++s;
			part[i].format(L"%.*ls", (Int)(s - from), from);
			if (*s == L'|')
				++s;
		}
		while (*s && *s != L'\n')
			++s;
		if (*s)
			++s;
		return TRUE;
	}

	Int rows( const AsciiString& label )
	{
		const UnicodeString all = TheGameText->fetch(label);
		const WideChar *s = all.str();
		UnicodeString one;
		Int n = 0;
		while (nextRow(s, &one, 1))
			++n;
		return n;
	}

	void tile( const UnicodeString& name, Int x, Int y, Int side )
	{
		AsciiString ascii;
		ascii.translate(name);
		TheDisplay->drawFillRect(x - 1, y - 1, side + 2, side + 2, GameMakeColor(6, 8, 4, 255));
		if (const Image *image = picture(ascii.str()))
			TheDisplay->drawImage(UAHud_square(image, side, side), x, y, x + side, y + side);
		TheDisplay->drawOpenRect(x - 1, y - 1, side + 2, side + 2, 1.0f, GameMakeColor(120, 124, 92, 255));
	}

	const Real AF_WIDTH = 392.0f, AF_TOP = 72.0f, AF_TILE = 80.0f, AF_ROW = 56.0f;

	Int airfieldHeight( Int round )
	{
		AsciiString guard;
		guard.format("RUBIZH:AfPanelGuard%d", round);
		return (Int)((AF_TOP + 26 + AF_TILE + 24 + 18 + 26 + AF_ROW * min(rows(guard), (Int)AF_ROWS) + 34) * UAHud_barScale());
	}

	void airfieldDraw( GameWindow *window, WinInstanceData *instData )
	{
		UAHud_panelDraw(window, instData);
		const Real k = UAHud_barScale();
		const IRegion2D r = placeOf(window);
		const Int state = airfieldState(), round = airfieldRound(state), pad = (Int)(18 * k), left = r.lo.x + pad, right = r.hi.x - pad;
		AsciiString guard, prize;
		guard.format("RUBIZH:AfPanelGuard%d", round); prize.format("RUBIZH:AfPanelPrize%d", round);
		IRegion2D head = r; head.lo.y += (Int)(11 * k); head.hi.y = head.lo.y + (Int)(26 * k);
		centred(TXT_AF_TITLE, head, 18, TRUE, UnicodeString(UA_T(L"\u0410\u0415\u0420\u041e\u0414\u0420\u041e\u041c", L"AIRFIELD")), AMBER);
		head.lo.y = head.hi.y; head.hi.y += (Int)(20 * k);
		centred(TXT_AF_STATE, head, 13, FALSE, airfieldText(state), state == AF_CRATES ? GREEN : LIGHT);
		const Color line = GameMakeColor(120, 124, 92, 110);

		// prizes: square pictures in a row, what each gives is under the mouse
		Int y = r.lo.y + (Int)(AF_TOP * k);
		TheDisplay->drawFillRect(left, y - (Int)(6 * k), right - left, 1, line);
		text(TXT_AF_HEAD1, font(13, TRUE), UnicodeString(UA_T(L"\u041f\u0420\u0418\u0417\u0418 \u0417\u0410 \u041f\u0415\u0420\u0415\u041c\u041e\u0413\u0423", L"PRIZES FOR VICTORY")))->draw(left, y, AMBER, SHADE);
		y += (Int)(26 * k);
		const Int side = (Int)(AF_TILE * k), gap = (right - left - AF_TILES * side) / (AF_TILES - 1);
		{
			const UnicodeString all = TheGameText->fetch(prize);
			const WideChar *s = all.str();
			UnicodeString part[3];
			for (Int n = 0; n < AF_TILES && nextRow(s, part, 3); ++n)
			{
				const Int x = left + n * (side + gap);
				tile(part[0], x, y, side);
				IRegion2D c;
				c.lo.x = x - gap / 2; c.hi.x = x + side + gap / 2; c.lo.y = y + side + (Int)(3 * k); c.hi.y = c.lo.y + (Int)(19 * k);
				centred(TXT_AF_PRIZE + n, c, 13, TRUE, part[1], GameMakeColor(255, 226, 150, 255));
				c.lo.x = x; c.hi.x = x + side; c.lo.y = y; c.hi.y = y + side;
				if (mouseIn(c))
				{
					glow(c);
					UAHud_hint(c, part[2]);
				}
			}
		}
		y += side + (Int)(24 * k) + (Int)(18 * k);

		// the guard: picture, name and number, health and damage of one in columns
		const Int hitX = right - (Int)(62 * k), hpX = hitX - (Int)(66 * k), icon = (Int)(48 * k);
		TheDisplay->drawFillRect(left, y - (Int)(6 * k), right - left, 1, line);
		text(TXT_AF_HEAD2, font(13, TRUE), UnicodeString(UA_T(L"\u0412\u041e\u0420\u041e\u0413\u0418", L"ENEMIES")))->draw(left, y, AMBER, SHADE);
		IRegion2D c;
		c.lo.y = y - (Int)(2 * k); c.hi.y = y + (Int)(18 * k);
		c.lo.x = hpX; c.hi.x = hitX;
		centred(TXT_AF_HP, c, 12, TRUE, UnicodeString(UA_T(L"\u0425\u041f", L"HP")), DIM);
		c.lo.x = hitX; c.hi.x = right;
		centred(TXT_AF_HIT, c, 12, TRUE, UnicodeString(UA_T(L"\u0428\u041a\u041e\u0414\u0410", L"DAMAGE")), DIM);
		y += (Int)(26 * k);
		{
			const UnicodeString all = TheGameText->fetch(guard);
			const WideChar *s = all.str();
			UnicodeString part[6];
			for (Int n = 0; n < AF_ROWS && nextRow(s, part, 6); ++n)
			{
				tile(part[0], left, y, icon);
				UnicodeString name;
				name.format(L"%ls x%ls", part[1].str(), part[2].str());
				DisplayString *d = text(TXT_AF_GUARD + n * AF_COLUMNS, font(14, TRUE), name);
				Int w, h;
				d->getSize(&w, &h);
				d->draw(left + icon + (Int)(11 * k), y + (icon - h) / 2, LIGHT, SHADE);
				c.lo.y = y; c.hi.y = y + icon;
				c.lo.x = hpX; c.hi.x = hitX;
				centred(TXT_AF_GUARD + n * AF_COLUMNS + 1, c, 15, TRUE, part[3], GREEN);
				c.lo.x = hitX; c.hi.x = right;
				centred(TXT_AF_GUARD + n * AF_COLUMNS + 2, c, 15, TRUE, part[4], GameMakeColor(240, 132, 96, 255));
				c.lo.x = left; c.hi.x = right;
				if (mouseIn(c))
				{
					TheDisplay->drawFillRect(left, y, right - left, icon, GameMakeColor(255, 206, 110, 26));
					UAHud_hint(c, part[5]);
				}
				y += (Int)(AF_ROW * k);
			}
		}
		head.lo.y = y; head.hi.y = y + (Int)(22 * k);
		centred(TXT_AF_NOTE, head, 12, FALSE, UnicodeString(round < 3 ? UA_T(L"\u0429\u043e\u0440\u0430\u0437\u0443 \u0432\u043e\u043d\u0438 \u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0456, \u0430 \u043f\u0440\u0438\u0437\u0438 \u043a\u0440\u0430\u0449\u0456", L"They get stronger each time, prizes get better") : UA_T(L"\u041d\u0430\u0439\u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0438\u0439 \u0437\u0430\u0433\u0456\u043d \u0456 \u043d\u0430\u0439\u043a\u0440\u0430\u0449\u0456 \u043f\u0440\u0438\u0437\u0438", L"The strongest squad and the best prizes")), DIM);
		const IRegion2D x = placeOf(s_fieldClose);
		drawPicture(mouseIn(x) ? "UA_HCloseHi" : "UA_HClose", x);
	}

	/// the slot of the prize; it lights up when the prize has just come
	void prizeDraw( GameWindow *window, WinInstanceData *instData )
	{
		UAHud_panelDraw(window, instData);
		const IRegion2D r = placeOf(window);
		const Real k = UAHud_barScale(), age = (timeGetTime() - s_prizeSince) / 1000.0f;
		const Real wave = 0.5f + 0.5f * sinf(age * (age < 8.0f ? 7.0f : 2.4f));
		const Int glowing = (Int)((age < 8.0f ? 210 : 70) * wave);
		for (Int i = 1; i <= 3; ++i)
			TheDisplay->drawOpenRect(r.lo.x - i, r.lo.y - i, r.hi.x - r.lo.x + 2 * i, r.hi.y - r.lo.y + 2 * i, 1.0f, GameMakeColor(255, 206, 110, glowing / i));
		IRegion2D t = r;
		t.lo.y = r.hi.y - (Int)(23 * k);
		const Int have = UASuperReset_count(ThePlayerList->getLocalPlayer());
		UnicodeString words;
		if (have > 1)
			words.format(UA_T(L"\u041f\u0420\u0418\u0417 x%d", L"PRIZE x%d"), have);
		else
			words = UnicodeString(UA_T(L"\u041f\u0420\u0418\u0417", L"PRIZE"));
		centred(TXT_PRIZE, t, 13, TRUE, words, AMBER);
	}

	void prizeButtonDraw( GameWindow *window, WinInstanceData *instData )
	{
		const IRegion2D r = placeOf(window);
		drawPicture("UA_ResetCameo", r);
		if (mouseIn(r))
			glow(r);	// what it does is said by the usual description of a button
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
		const Real k = UAHud_barScale();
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
				const Int w = (Int)(AF_WIDTH * k), h = airfieldHeight(round), c = (Int)(24 * k);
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
				const Int w = (Int)(98 * k), h = (Int)(112 * k), pad = (Int)(8 * k);
				put(s_prize, (hudX(UAR_ArtCentre.x1) + hudX(UAR_ArtRight.x0) - w) / 2, hudY(1046.0f) - h, w, h);
				if (s_prizeButton)
					put(s_prizeButton, pad, pad, w - 2 * pad, w - 2 * pad);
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

//-------------------------------------------------------------------------------------------------
// The staff: help between friends (UACoalition.h). A narrow panel at the right edge, opened by the button beside the
// shop: machines for a friend, a target for all, the joint strike. A place on the map is taken by the next click.
//-------------------------------------------------------------------------------------------------
namespace
{
	const UAHudRect ST_PANEL = { 1600.0f, 430.0f, 1906.0f, 768.0f }, ST_CLOSE = { 1872.0f, 438.0f, 1898.0f, 464.0f };
	const UAHudRect ST_MARK = { 1612.0f, 640.0f, 1894.0f, 674.0f }, ST_BAR = { 1612.0f, 700.0f, 1894.0f, 716.0f }, ST_STRIKE = { 1612.0f, 724.0f, 1894.0f, 758.0f };
	Int s_friend = 0;

	Player *staffPlayer()
	{
		Player *p = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		return TheGameLogic && TheGameLogic->isInGame() && UACoalition_on(p) ? p : nullptr;
	}

	Bool staffOpen() { return s_staff && !s_staff->winIsHidden(); }

	void openStaff( Bool open )
	{
		if (!s_staff || open == staffOpen())
			return;
		s_staff->winHide(!open);
		if (open)
		{
			openShop(FALSE);
			openAirfield(FALSE);
			s_staff->winBringToTop();
		}
	}

	UAHudRect friendRect( Int i, Int n )
	{
		const Real w = 282.0f / max(1, n);
		const UAHudRect r = { 1612.0f + i * w, 474.0f, 1612.0f + (i + 1) * w - (i + 1 < n ? 6.0f : 0.0f), 502.0f };
		return r;
	}

	UAHudRect itemRect( Int i )
	{
		const UAHudRect r = { 1612.0f + i * 97.0f, 510.0f, 1700.0f + i * 97.0f, 598.0f };
		return r;
	}

	void staffOrder( Int order, Int a, Int b, const Coord3D& where )
	{
		GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_UA_COALITION);
		msg->appendIntegerArgument(order);
		msg->appendIntegerArgument(a);
		msg->appendIntegerArgument(b);
		msg->appendLocationArgument(where);
	}

	/// a friend waits for the consent of this player
	const Player *staffAsker( Coord3D *where = nullptr )
	{
		const Player *me = staffPlayer(), *asker = me ? UACoalition_asks(UAHud_side(me), where) : nullptr;
		return asker != me ? asker : nullptr;
	}

	Bool staffAgree()
	{
		if (!staffAsker())
			return FALSE;
		Coord3D nowhere;
		nowhere.zero();
		staffOrder(UACOALITION_AGREE, 0, 0, nowhere);
		return TRUE;
	}

	void staffClick()
	{
		Player *me = staffPlayer(), *friends[UACOALITION_FRIENDS];
		if (!me)
			return;
		if (mouseIn(area(ST_CLOSE, FALSE)))
			openStaff(FALSE);
		const Int n = UACoalition_friends(me, friends);
		for (Int i = 0; i < n; ++i)
			if (mouseIn(area(friendRect(i, n), FALSE)))
				s_friend = i;
		const Player *to = n > 0 ? friends[min(s_friend, n - 1)] : nullptr;
		Coord3D nowhere;
		nowhere.zero();
		for (Int i = 0; i < UACOALITION_ITEMS; ++i)
			if (mouseIn(area(itemRect(i), FALSE)) && UACoalition_canSend(me, to, i))
				staffOrder(UACOALITION_SEND, to->getPlayerIndex(), i, nowhere);
		if (mouseIn(area(ST_MARK, FALSE)) && UACoalition_markWait(me) == 0)
			staffAim(AIM_MARK);
		if (mouseIn(area(ST_STRIKE, FALSE)) && !staffAgree() && !UACoalition_asks(UAHud_side(me), nullptr) && UACoalition_charge(me) >= 1.0f)
			staffAim(AIM_STRIKE);
	}

	WindowMsgHandledType staffInput( GameWindow *window, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		switch (msg)
		{
			case GWM_LEFT_DOWN: case GWM_LEFT_DRAG: case GWM_RIGHT_DOWN: case GWM_RIGHT_UP:
				return MSG_HANDLED;
			case GWM_LEFT_UP:
				if (window == s_staff)
					staffClick();
				else
					openStaff(!staffOpen());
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

	/// a button of the panel
	void plate( Int slot, const UAHudRect& at, Bool usable, Bool chosen, const UnicodeString& t )
	{
		const IRegion2D r = area(at, FALSE);
		UAHud_plate(!usable ? "UA_HKeyOff" : chosen || mouseIn(r) ? "UA_HKeyHi" : "UA_HKey", r);
		centred(slot, r, 15, TRUE, t, !usable ? DIM : chosen ? AMBER : LIGHT);
	}

	void staffButtonDraw( GameWindow *, WinInstanceData * )
	{
		const Player *me = staffPlayer();
		if (!me)
			return;
		const IRegion2D r = area(ST_BUTTON);
		const Bool lit = mouseIn(r) || staffOpen() || (staffAsker() && timeGetTime() / 400 % 2 == 0);
		UAHud_plate(lit ? "UA_HKeyHi" : "UA_HKey", r);
		IRegion2D t = r, bar = r;
		t.hi.y -= (r.hi.y - r.lo.y) / 9;
		centred(TXT_ST_BUTTON, t, 25, TRUE, UnicodeString(UA_T(L"\u0428\u0422\u0410\u0411", L"HQ")), lit ? AMBER : LIGHT);
		// the charge of the joint strike
		const Real charge = UACoalition_charge(me);
		bar.lo.x += (r.hi.x - r.lo.x) / 8; bar.hi.x -= (r.hi.x - r.lo.x) / 8;
		bar.hi.y -= (r.hi.y - r.lo.y) / 8; bar.lo.y = bar.hi.y - max(4, (r.hi.y - r.lo.y) / 9);
		TheDisplay->drawFillRect(bar.lo.x, bar.lo.y, bar.hi.x - bar.lo.x, bar.hi.y - bar.lo.y, GameMakeColor(14, 16, 15, 255));
		TheDisplay->drawFillRect(bar.lo.x + 1, bar.lo.y + 1, (Int)((bar.hi.x - bar.lo.x - 2) * min(1.0f, charge)), bar.hi.y - bar.lo.y - 2, charge >= 1.0f ? GREEN : AMBER);
	}

	void staffDraw( GameWindow *, WinInstanceData * )
	{
		Player *me = staffPlayer(), *friends[UACOALITION_FRIENDS];
		if (!me)
			return;
		const IRegion2D all = area(ST_PANEL, FALSE);
		UAHud_plate("UA_HPanel", all);
		const UAHudRect title = { 1640.0f, 438.0f, 1866.0f, 466.0f }, none = friendRect(0, 1);
		centred(TXT_ST_TITLE, area(title, FALSE), 18, TRUE, UnicodeString(UA_T(L"\u0428\u0422\u0410\u0411", L"HQ")), AMBER);
		drawPicture(mouseIn(area(ST_CLOSE, FALSE)) ? "UA_HCloseHi" : "UA_HClose", area(ST_CLOSE, FALSE));

		// machines for a friend
		const Int n = UACoalition_friends(me, friends);
		s_friend = max(0, min(s_friend, n - 1));
		if (n == 0)
			centred(TXT_ST_FRIEND, area(none, FALSE), 13, FALSE, UnicodeString(UA_T(L"\u0414\u0440\u0443\u0437\u0456\u0432 \u0443 \u0433\u0440\u0456 \u043d\u0435\u043c\u0430\u0454", L"No friends in this game")), DIM);
		for (Int i = 0; i < n; ++i)
		{
			UnicodeString t = UACoalition_name(friends[i]);
			if (n == 1)
				t.format(UA_T(L"\u041d\u0430\u0434\u0456\u0441\u043b\u0430\u0442\u0438: %ls", L"Send to: %ls"), UACoalition_name(friends[i]).str());
			plate(TXT_ST_FRIEND + i, friendRect(i, n), TRUE, i == s_friend, t);
			// bots have the same name: the color of the player tells them apart, as in the bar at the top
			const IRegion2D r = area(friendRect(i, n), FALSE);
			const Int line = max(2, (Int)(3 * UAHud_barScale()));
			TheDisplay->drawFillRect(r.lo.x + 1, r.hi.y - line - 1, r.hi.x - r.lo.x - 2, line, friends[i]->getPlayerColor());
		}
		for (Int i = 0; i < UACOALITION_ITEMS; ++i)
		{
			const ThingTemplate *thing = UACoalition_item(me, i);
			if (!thing)
				continue;
			const UAHudRect at = itemRect(i), under = { at.x0, at.y1 + 2.0f, at.x1, at.y1 + 24.0f };
			const IRegion2D r = area(at, FALSE);
			const Bool usable = n > 0 && UACoalition_canSend(me, friends[s_friend], i);
			TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, GameMakeColor(6, 8, 4, 255));
			if (const Image *image = UAHud_sideImage(thing->getButtonImage(), nullptr))
				TheDisplay->drawImage(UAHud_square(image, r.hi.x - r.lo.x, r.hi.y - r.lo.y), r.lo.x, r.lo.y, r.hi.x, r.hi.y);
			if (!usable)
				TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, GameMakeColor(10, 12, 8, 160));
			TheDisplay->drawOpenRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, 1.0f, GameMakeColor(120, 124, 92, 255));
			if (mouseIn(r))
			{
				if (usable)
					glow(r);
				UnicodeString hint = thing->getDisplayName();
				if (n > 0 && !UACoalition_canMake(me, i))
					hint.concat(UA_T(L"\n\u0421\u043f\u0435\u0440\u0448\u0443 \u0432\u0456\u0434\u043a\u0440\u0438\u0439 \u0457\u0457 \u0443 \u0441\u0432\u043e\u0457\u0439 \u0430\u0440\u043c\u0456\u0457", L"\nUnlock it in your own army first"));
				else if ((Int)me->getMoney()->countMoney() < thing->calcCostToBuild(me))
					hint.concat(UA_T(L"\n\u0411\u0440\u0430\u043a\u0443\u0454 \u0433\u0440\u043e\u0448\u0435\u0439", L"\nNot enough money"));
				IRegion2D over = r;		// above the panel, so the names of the friends stay free
				over.lo.y = all.lo.y;
				UAHud_hint(over, hint);
			}
			UnicodeString price;
			price.format(L"%d $", thing->calcCostToBuild(me));
			centred(TXT_ST_ITEM + i, area(under, FALSE), 14, TRUE, price, usable ? AMBER : DIM);
		}

		// a target for all
		const Int wait = UACoalition_markWait(me);
		UnicodeString t(UA_T(L"\u041f\u041e\u0417\u041d\u0410\u0427\u0418\u0422\u0418 \u0426\u0406\u041b\u042c", L"MARK A TARGET"));
		if (s_aim == AIM_MARK)
			t = UnicodeString(UA_T(L"\u041a\u041b\u0410\u0426\u041d\u0418 \u041f\u041e \u0426\u0406\u041b\u0406", L"CLICK THE TARGET"));
		else if (wait > 0)
			t.format(UA_T(L"\u041d\u041e\u0412\u0410 \u0426\u0406\u041b\u042c \u0427\u0415\u0420\u0415\u0417 %ls", L"NEW TARGET IN %ls"), clockText(wait).str());
		plate(TXT_ST_MARK, ST_MARK, wait == 0, s_aim == AIM_MARK, t);

		// the joint strike
		const UAHudRect head = { ST_BAR.x0, ST_BAR.y0 - 21.0f, ST_BAR.x1, ST_BAR.y0 - 2.0f };
		const Real charge = UACoalition_charge(me);
		const Bool ready = charge >= 1.0f;
		if (ready)
			t = UnicodeString(UA_T(L"\u0421\u043f\u0456\u043b\u044c\u043d\u0438\u0439 \u0443\u0434\u0430\u0440 \u0433\u043e\u0442\u043e\u0432\u0438\u0439", L"Joint strike ready"));
		else
			t.format(UA_T(L"\u0421\u043f\u0456\u043b\u044c\u043d\u0438\u0439 \u0443\u0434\u0430\u0440: %ls", L"Joint strike: %ls"), clockText(UACoalition_chargeLeft(me)).str());
		centred(TXT_ST_HEAD, area(head, FALSE), 13, TRUE, t, ready ? GREEN : LIGHT);
		const IRegion2D bar = area(ST_BAR, FALSE);
		TheDisplay->drawFillRect(bar.lo.x, bar.lo.y, bar.hi.x - bar.lo.x, bar.hi.y - bar.lo.y, GameMakeColor(6, 8, 4, 255));
		gauge(bar, charge, ready ? 120 : 214, ready ? 200 : 150, ready ? 84 : 52, 12);
		const Player *asker = UACoalition_asks(UAHud_side(me), nullptr);
		if (asker && asker != me)
			t = UnicodeString(UA_T(L"\u041f\u041e\u0413\u041e\u0414\u0418\u0422\u0418\u0421\u042f (Y)", L"AGREE (Y)"));
		else if (asker)
			t = UnicodeString(UA_T(L"\u0427\u0415\u041a\u0410\u0404\u041c\u041e \u041d\u0410 \u0414\u0420\u0423\u0413\u0410", L"WAITING FOR A FRIEND"));
		else
			t = UnicodeString(s_aim == AIM_STRIKE ? UA_T(L"\u041a\u041b\u0410\u0426\u041d\u0418, \u041a\u0423\u0414\u0418 \u0411\u0418\u0422\u0418", L"CLICK WHERE TO HIT") : UA_T(L"\u0423\u0414\u0410\u0420\u0418\u0422\u0418 \u0420\u0410\u0417\u041e\u041c", L"STRIKE TOGETHER"));
		plate(TXT_ST_STRIKE, ST_STRIKE, asker ? asker != me : ready, s_aim == AIM_STRIKE, t);
	}

	void cross( Int x, Int y, Int size, Color c )
	{
		const Real w = UAHud_barScale() > 1.5f ? 3.0f : 2.0f;
		const Int gap = size / 3;
		for (Int sx = -1; sx <= 1; sx += 2)
			for (Int sy = -1; sy <= 1; sy += 2)
			{
				TheDisplay->drawLine(x + sx * size, y + sy * size, x + sx * size, y + sy * gap, w, c);
				TheDisplay->drawLine(x + sx * size, y + sy * size, x + sx * gap, y + sy * size, w, c);
			}
	}

	/// marked targets, the place of the strike and the question to this player, over the map
	void drawStaff()
	{
		const Player *me = staffPlayer();
		if (!me)
			return;
		const Real k = UAHud_barScale();
		const Int floor = hudY(UAR_ArtCentre.y0);
		const Color red = GameMakeColor(255, 86, 60, 255);
		ICoord2D s;
		UACoalitionMark marks[UACOALITION_FRIENDS + 1];
		const Int n = UACoalition_marks(UAHud_side(me), marks);
		for (Int i = 0; i < n; ++i)
		{
			Coord3D at = *marks[i].target->getPosition();
			at.z += marks[i].target->getGeometryInfo().getMaxHeightAbovePosition() * 0.5f;
			if (TheTacticalView->worldToScreenTriReturn(&at, &s) == View::WTS_INSIDE_FRUSTUM && s.y < floor)
				cross(s.x, s.y, (Int)((30 + marks[i].framesLeft % LOGICFRAMES_PER_SECOND / 5) * k), red);
		}
		Coord3D where;
		if (UACoalition_asks(UAHud_side(me), &where) && TheTacticalView->worldToScreenTriReturn(&where, &s) == View::WTS_INSIDE_FRUSTUM && s.y < floor)
			cross(s.x, s.y, (Int)(46 * k), AMBER);
		if (s_aim != AIM_NOTHING && TheMouse && TheMouse->getMouseStatus())
			cross(TheMouse->getMouseStatus()->pos.x, TheMouse->getMouseStatus()->pos.y, (Int)((s_aim == AIM_MARK || s_aim == AIM_MINES ? 24 : 46) * k), s_aim == AIM_MARK ? red : s_aim == AIM_REPAIR || s_aim == AIM_SMOKE || s_aim == AIM_STRONG ? GREEN : AMBER);
		if (const Player *asker = staffAsker())
		{
			const Int w = (Int)(470 * k), h = (Int)(62 * k), y = (Int)(250 * k);
			IRegion2D r;
			r.lo.x = ((Int)TheDisplay->getWidth() - w) / 2; r.lo.y = y; r.hi.x = r.lo.x + w; r.hi.y = y + h;
			UAHud_plate("UA_HPanel", r);
			IRegion2D upper = r, lower = r;
			upper.lo.y += h / 10; upper.hi.y = lower.lo.y = y + h / 2; lower.hi.y -= h / 10;
			UnicodeString t;
			t.format(UA_T(L"%ls \u043f\u0440\u043e\u043f\u043e\u043d\u0443\u0454 \u0441\u043f\u0456\u043b\u044c\u043d\u0438\u0439 \u0443\u0434\u0430\u0440", L"%ls proposes a joint strike"), UACoalition_name(asker).str());
			centred(TXT_ST_ASK, upper, 17, TRUE, t, LIGHT);
			centred(TXT_ST_ASK2, lower, 17, TRUE, UnicodeString(UA_T(L"\u041d\u0430\u0442\u0438\u0441\u043d\u0438 Y, \u0449\u043e\u0431 \u043f\u043e\u0433\u043e\u0434\u0438\u0442\u0438\u0441\u044f", L"Press Y to agree")), AMBER);
		}
	}

	void updateStaff()
	{
		const Player *me = staffPlayer();
		if (s_staffButton && s_staffButton->winIsHidden() != (me == nullptr))
		{
			s_staffButton->winHide(me == nullptr);
			place(s_shopButton, shopRect());
		}
		if (!me || s_master->winIsHidden())
		{
			openStaff(FALSE);
			s_aim = AIM_NOTHING;
		}
		if (s_aim != AIM_NOTHING && TheInGameUI->getGUICommand())
			s_aim = AIM_NOTHING;		// another button wants a place on the map
	}
}

/// a mouse event that no window took; TRUE when the staff waited for it
Bool UAHud_staffMouse( Int msg, const ICoord2D& mouse )
{
	if (s_aim == AIM_NOTHING || !staffPlayer())
		return FALSE;
	switch (msg)
	{
		case GWM_LEFT_DOWN: case GWM_LEFT_DRAG: case GWM_LEFT_DOUBLE_CLICK: case GWM_RIGHT_DOWN: case GWM_RIGHT_DOUBLE_CLICK:
			return TRUE;
		case GWM_RIGHT_UP:
			s_aim = AIM_NOTHING;
			return TRUE;
		case GWM_LEFT_UP:
			break;
		default:
			return FALSE;
	}
	Coord3D at;
	at.zero();
	if (s_aim == AIM_STRIKE)
	{
		if (TheTacticalView->screenToTerrain(&mouse, &at))
			staffOrder(UACOALITION_ASK, 0, 0, at);
		s_aim = AIM_NOTHING;
		return TRUE;
	}
	if (s_aim == AIM_REPAIR || s_aim == AIM_SMOKE || s_aim == AIM_STRONG)
	{
		if (TheTacticalView->screenToTerrain(&mouse, &at))
			shopOrder(s_aim == AIM_STRONG ? s_aimGood : s_aim == AIM_SMOKE ? UASHOP_SMOKE : UASHOP_REPAIR, INVALID_ID, at);
		s_aim = AIM_NOTHING;
		return TRUE;
	}
	// a click beside a target waits for the next one
	const Drawable *d = TheTacticalView->pickDrawable(&mouse, FALSE, PICK_TYPE_SELECTABLE);
	const Object *obj = d ? d->getObject() : nullptr;
	if (s_aim == AIM_MINES)
	{
		if (UAShop_canMine(staffPlayer(), obj))
		{
			shopOrder(UASHOP_MINES, obj->getID(), at);
			s_aim = AIM_NOTHING;
		}
	}
	else if (UACoalition_canMark(staffPlayer(), obj))
	{
		staffOrder(UACOALITION_MARK, obj->getID(), 0, at);
		s_aim = AIM_NOTHING;
	}
	return TRUE;
}

Real UAHud_aimCircle( Coord3D *at )
{
	const Real radius = s_aim == AIM_STRONG ? UAStrong_radius(s_aimGood) : s_aim == AIM_SMOKE ? UAFIELD_SMOKE_RADIUS : s_aim == AIM_REPAIR ? UASHOP_REPAIR_RADIUS : 0.0f;
	return radius > 0.0f && TheMouse && TheMouse->getMouseStatus() && TheTacticalView->screenToTerrain(&TheMouse->getMouseStatus()->pos, at) ? radius : 0.0f;
}

void UAHud_shopShow( Bool open, Bool all )
{
	openShop(open);
	if (s_shop && all != shopMore())
	{
		shopMore(TRUE);
		placeShop();
	}
}

/// Escape lets the choice of a place go, else the panel stays as it is
Bool UAHud_staffEscape()
{
	const Bool was = s_aim != AIM_NOTHING;
	s_aim = AIM_NOTHING;
	return was;
}

/// the consent key; does nothing while nobody asks, so the key keeps its other uses
Bool UAHud_staffKey()
{
	const GameWindow *focus = TheWindowManager ? TheWindowManager->winGetFocus() : nullptr;
	if (focus && BitIsSet(const_cast<GameWindow *>(focus)->winGetStyle(), GWS_ENTRY_FIELD))
		return FALSE;
	return staffAgree();
}

void UAHud_staffShow( Bool open ) { openStaff(open); }

Bool UAHud_spot( UAHudSpot what, IRegion2D *out )
{
	GameWindow *w = nullptr;
	switch (what)
	{
		case UASPOT_RADAR:	w = named("LeftHUD"); break;
		case UASPOT_GLYPH:	w = s_glyph; break;
		case UASPOT_POWER:	w = named("PowerWindow"); break;
		case UASPOT_MONEY:	w = named("MoneyDisplay"); break;
		case UASPOT_STAR:	w = named("ButtonGeneral"); break;
		case UASPOT_WORKER:	w = named("ButtonIdleWorker"); break;
		case UASPOT_SHOP:	w = s_shopButton; break;
		case UASPOT_STAFF:	w = s_staffButton; break;
	}
	if (!s_master || s_master->winIsHidden() || !w || w->winIsHidden())
		return FALSE;
	*out = placeOf(w);
	return TRUE;
}

Bool UAHud_buildSpot( const ThingTemplate *building, IRegion2D *out )
{
	for (Int i = 1; i <= 14; ++i)
	{
		AsciiString name;
		name.format("ButtonCommand%2.2d", i);
		GameWindow *w = named(name.str());
		if (!w || w->winIsHidden() || (w->winGetParent() && w->winGetParent()->winIsHidden()))
			continue;
		const CommandButton *c = (const CommandButton *)GadgetButtonGetData(w);
		if (!c || c->getCommandType() != GUI_COMMAND_DOZER_CONSTRUCT || c->getThingTemplate() != building)
			continue;
		*out = placeOf(w);
		return TRUE;
	}
	return FALSE;
}

Bool UAHud_glyphReady()
{
	const CommandButton *c = s_glyph ? (const CommandButton *)GadgetButtonGetData(s_glyph) : nullptr;
	return c && shopObject() && waitFor(c) == 0;
}

Bool UAHud_sidePanel() { return shopOpen() || (s_staff && !s_staff->winIsHidden()); }
Int UAHud_topEnd()
{
	return (Int)(150.0f * UAHud_barScale() + 0.5f);		// the clock, the weather and the lanes are on one plate
}
Int UAHud_rightTop() { return hudY(UAR_ArtRight.y0); }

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
	if (s_staff && TheWindowManager)
		TheWindowManager->winDestroy(s_staff);
	s_shop = s_master = s_glyph = s_night = s_shopButton = s_staff = s_staffButton = nullptr;
	for (Int i = 0; i < SHOP_ITEMS; ++i)
	{
		s_items[i] = nullptr;
		s_itemCommand[i] = nullptr;
	}
	s_kept.clear();
	for (size_t i = 0; i < ARRAY_SIZE(s_watch); ++i)
		s_watch[i] = nullptr;
}

void UAHud_reset()
{
	openShop(FALSE);
	openAirfield(FALSE);
	openStaff(FALSE);
	s_aim = AIM_NOTHING;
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
	const UAHudRect plateLeft = { 0, 760, 434, 1080 }, plateCentre = { 556, 846, 1364, 1080 }, plateRight = { 1572, 800, 1920, 1080 };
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
	watchLayout();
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
	iconButton("ButtonOptions", UAR_Options, "Menu");
	iconButton("PopupCommunicator", UAR_Chat, "Chat");
	iconButton("ButtonPlaceBeacon", UAR_Beacon, "Ping");
	iconButton("ButtonIdleWorker", UAR_Worker, "Worker");
	iconButton("ButtonGeneral", UAR_General, "Star");
	m_generalButtonEnable = picture("UA_HStar");
	m_generalButtonHighlight = picture("UA_HStarHi");

	// money and power
	if (GameWindow *money = named("MoneyDisplay"))
	{
		place(money, area(UAR_Money));
		money->winSetFont(font(33, TRUE));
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
	if (!s_night)
		if (const CommandButton *c = findCommandButton(NIGHT_BUTTON))
		{
			s_night = makeButton(s_master, c);
			if (s_night)
				s_night->winSetDrawFunc(nightDraw);
		}
	place(s_night, area(UAR_Night));
	if (!s_shopButton)
	{
		s_shopButton = TheWindowManager->winCreate(s_master, WIN_STATUS_ENABLED | WIN_STATUS_NO_FOCUS, 0, 0, 10, 10, nullptr, nullptr);
		if (s_shopButton)
		{
			s_shopButton->winSetInputFunc(shopButtonInput);
			s_shopButton->winSetDrawFunc(shopButtonDraw);
		}
	}
	if (!s_staffButton && (s_staffButton = plain(s_master, staffInput, staffButtonDraw)))
		s_staffButton->winHide(TRUE);
	place(s_staffButton, area(ST_BUTTON));
	place(s_shopButton, shopRect());
	if (!s_staff && (s_staff = plain(nullptr, staffInput, staffDraw)))
		s_staff->winHide(TRUE);
	place(s_staff, area(ST_PANEL, FALSE));
	makeFieldWindows();

	if (!s_shop)
	{
		s_shop = TheWindowManager->winCreate(nullptr, WIN_STATUS_ENABLED | WIN_STATUS_NO_FOCUS, 0, 0, 10, 10, ControlBarSystem, nullptr);
		if (s_shop)
		{
			s_shop->winSetInputFunc(shopInput);
			s_shop->winSetDrawFunc(shopDraw);
			s_shop->winHide(TRUE);
			const CommandSet *goods = findCommandSet(SHOP_SET);
			for (Int i = 0, slot = 0; i < SHOP_ITEMS && slot < MAX_COMMANDS_PER_SET; ++slot)
			{
				const CommandButton *c = goods ? goods->getCommandButton(slot) : nullptr;
				if (!c || !c->getSpecialPowerTemplate() || UASalvo_isPower(c->getSpecialPowerTemplate()))
					continue;
				s_items[i] = makeButton(s_shop, c);
				if (!s_items[i])
					continue;
				s_items[i]->winSetDrawFunc(itemDraw);
				s_itemCommand[i++] = c;
			}
		}
	}
	if (s_shop)
	{
		placeShop();
	}
}

//-------------------------------------------------------------------------------------------------
void UAHud_update()
{
	if (!s_master || !UAHud_on() || !TheGameLogic || !TheInGameUI)
		return;
	updateField();
	updateStaff();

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

	if (s_night)
		s_night->winEnable(shopObject() && UABlackout_state(ThePlayerList->getLocalPlayer()) == UABLACKOUT_READY);
	if (s_glyph)
	{
		const CommandButton *c = (const CommandButton *)GadgetButtonGetData(s_glyph);
		s_glyph->winEnable(c && shopObject() && waitFor(c) == 0);
	}
}

//-------------------------------------------------------------------------------------------------
void UAHud_drawBack()
{
	drawPicture("UA_HLeft", area(UAR_ArtLeft));
	drawPicture("UA_HCentre", area(UAR_ArtCentre));
	drawPicture("UA_HRight", area(UAR_ArtRight));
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
		centred(TXT_GLYPH, area(UAR_GlyphText), 13, TRUE, UnicodeString(UA_T(L"\u0413\u041e\u0422\u041e\u0412\u041e", L"READY")), GREEN);
	else if (wait > 0)
		centred(TXT_GLYPH, area(UAR_GlyphText), 18, TRUE, clockText(wait), AMBER);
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
			name.format(UA_T(L"\u0412\u0438\u0431\u0440\u0430\u043d\u043e: %d", L"Selected: %d"), count);
		else if (draw->getTemplate())
			name = draw->getTemplate()->getDisplayName();
		if (count == 1 || !UAHud_fixedCamera())
		{
			const IRegion2D n = area(UAR_Name);
			TheDisplay->drawFillRect(n.lo.x, n.lo.y, n.hi.x - n.lo.x, n.hi.y - n.lo.y, GameMakeColor(12, 14, 13, 214));
			centred(TXT_NAME, n, 15, TRUE, name, LIGHT);
		}
	}
	if (obj && UAHud_fixedCamera() && TheInGameUI->getSelectCount() > 1)
		UAUnits_drawSelection(area(UAR_Portrait), area(UAR_Health));		// each machine by itself
	else if (obj)
	{
		const Int count = TheInGameUI->getSelectCount();
		UnicodeString name;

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
			if (part > 0.55f) gauge(r, part, 112, 186, 78, 1);
			else if (part > 0.25f) gauge(r, part, 226, 172, 58, 1);
			else gauge(r, part, 220, 70, 50, 1);
			UnicodeString t;
			t.format(L"%d / %d", (Int)(now + 0.5f), (Int)(most + 0.5f));
			centred(TXT_HEALTH, r, 19, TRUE, t, GameMakeColor(255, 255, 255, 255));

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
					t.format(UA_T(L"\u0428\u043a\u043e\u0434\u0430 %d", L"Damage %d"), damage);
					centred(TXT_DAMAGE, end, 15, TRUE, t, GameMakeColor(255, 226, 160, 255));
				}
				end.lo.x = r.hi.x - w; end.hi.x = r.hi.x;
				t.format(UA_T(L"\u0411\u0440\u043e\u043d\u044f %d%%", L"Armour %d%%"), armorOf(obj));
				centred(TXT_ARMOR, end, 15, TRUE, t, GameMakeColor(200, 224, 255, 255));
			}
		}
	}

	// experience to the next general's rank, under the star
	const Int need = player->getSkillPointsLevelUp() - player->getSkillPointsLevelDown();
	if (need > 0)
	{
		const Real part = (Real)(player->getSkillPoints() - player->getSkillPointsLevelDown()) / need;
		const UAHudRect e = { UAR_General.x0 + 9.0f, UAR_General.y1 - 11.0f, UAR_General.x1 - 9.0f, UAR_General.y1 - 6.0f };
		const IRegion2D r = area(e);
		TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, GameMakeColor(10, 13, 8, 220));
		if (part > 0.0f)
			TheDisplay->drawFillRect(r.lo.x, r.lo.y, (Int)((r.hi.x - r.lo.x) * (part > 1.0f ? 1.0f : part)), r.hi.y - r.lo.y, AMBER);
	}

	// beacons are only for games with people: the button has a dim icon otherwise
	GameWindow *beacon = named("ButtonPlaceBeacon");
	if (!beacon || beacon->winIsHidden())
		drawKey("UA_HPingOff", area(UAR_Beacon));
}

/// where a rectangle of the plan is on the screen now, with the bar sliding. FALSE = the interface is not ours or hidden
Bool UAHud_place( const UAHudRect& r, IRegion2D *out )
{
	if (!UAHud_on() || !s_master || s_master->winIsHidden())
		return FALSE;
	*out = area(r);
	return TRUE;
}

/// 1 = West, 2 = East, 0 = no sides on this map
static Int sideOfPlayer( const Player *p )
{
	if (!p || !TheScriptEngine || !ThePlayerList)
		return 0;
	// asked for thousands of things in a step: the names are written only once
	static AsciiString s_name[MAX_SLOTS], s_west[MAX_SLOTS], s_east[MAX_SLOTS];
	if (s_name[0].isEmpty())
		for (Int n = 0; n < MAX_SLOTS; ++n)
		{
			s_name[n].format("player%d", n);
			s_west[n].format("RzP%dW", n);
			s_east[n].format("RzP%dE", n);
		}
	for (Int n = 0; n < MAX_SLOTS; ++n)
		if (ThePlayerList->findPlayerWithNameKey(NAMEKEY(s_name[n])) == p)
			return TheScriptEngine->uaGetFlag(s_west[n]) ? 1 : TheScriptEngine->uaGetFlag(s_east[n]) ? 2 : 0;
	return 0;
}

Int UAHud_side( const Player *p ) { return sideOfPlayer(p); }

Bool UAHud_fixedCamera()
{
	return ThePlayerList && ThePlayerList->getLocalPlayer() && sideOfPlayer(ThePlayerList->getLocalPlayer()) != 0;
}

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

Bool UAHud_isElite( const Object *obj )
{
	if (!obj || !obj->getTeam() || strcmp(obj->getTeam()->getName().str(), "teamCAF") != 0)
		return FALSE;
	return !obj->isKindOf(KINDOF_STRUCTURE) || strcmp(obj->getTemplate()->getName().str(), "UA_AfPillbox") == 0 || strcmp(obj->getTemplate()->getName().str(), "UA_AfSam") == 0;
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
	UASkin_draw();
	if (!s_master || s_master->winIsHidden() || !UAHud_on() || !TheControlBar || !TheInGameUI || TheInGameUI->isQuitMenuVisible())
		return;
	Player *player = TheControlBar->getCurrentlyViewedPlayer();
	if (!player)
		return;
	drawStaff();
	UABorders_drawWords();
	UAStrikes_drawWords();
	UASignal_draw();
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
			IRegion2D r = area(*spots[i]);
			if (mouseIn(r))
			{
				r.lo.y = area(UAR_Portrait).lo.y - (Int)(20 * UAHud_barScale());		// above the plate, or it hides the orders
				label(r, statsText(o).str());
				return;
			}
		}
	}
	struct Hint { const UAHudRect *rect; const char *window; const wchar_t *name; };
	static const Hint hints[] =
	{
		{ &UAR_Options, "ButtonOptions", UA_T(L"\u041c\u0435\u043d\u044e \u0433\u0440\u0438", L"Game menu") },
		{ &UAR_Chat, "PopupCommunicator", UA_T(L"\u0413\u0440\u0430\u0432\u0446\u0456 \u0439 \u0447\u0430\u0442", L"Players and chat") },
		{ &UAR_Beacon, "ButtonPlaceBeacon", UA_T(L"\u041f\u043e\u0441\u0442\u0430\u0432\u0438\u0442\u0438 \u043c\u0430\u044f\u043a", L"Place a beacon") },
		{ &UAR_Worker, "ButtonIdleWorker", UA_T(L"\u0412\u0456\u043b\u044c\u043d\u0438\u0439 \u0431\u0443\u0434\u0456\u0432\u0435\u043b\u044c\u043d\u0438\u043a", L"Idle builder") },
		{ &UAR_General, "ButtonGeneral", UA_T(L"\u041d\u0430\u0432\u0438\u0447\u043a\u0438 \u0433\u0435\u043d\u0435\u0440\u0430\u043b\u0430", L"General's skills") },
		{ &UAR_Shop, nullptr, UA_T(L"\u041c\u0430\u0433\u0430\u0437\u0438\u043d: \u0434\u0440\u043e\u043d\u0438, \u0433\u0440\u0438\u043b\u0456, \u0420\u0415\u0411, \u0437\u0430\u043b\u043f \u0432\u0435\u0436", L"Shop: drones, cages, jammers, tower salvo") },
		{ &UAR_Money, nullptr, UA_T(L"\u0413\u0440\u043e\u0448\u0456", L"Money") },
	};
	for (size_t i = 0; i < ARRAY_SIZE(hints); ++i)
	{
		const IRegion2D r = hints[i].rect == &UAR_Shop ? shopRect() : area(*hints[i].rect);
		GameWindow *w = hints[i].window ? named(hints[i].window) : nullptr;
		const Bool there = !hints[i].window || (w && !w->winIsHidden());
		if (!mouseIn(r))
			continue;
		if (there && hints[i].window)
			glow(r);
		if (!there && hints[i].rect != &UAR_Beacon)
			continue;
		label(r, there ? hints[i].name : UA_T(L"\u041c\u0430\u044f\u043a: \u0442\u0456\u043b\u044c\u043a\u0438 \u0432 \u043e\u043d\u043b\u0430\u0439\u043d\u0456", L"Beacon: online games only"));
	}
	{
		const IRegion2D r = area(UAR_Power);
		Energy *energy = player->getEnergy();
		if (energy && mouseIn(r))
		{
			const Int used = energy->getConsumption(), made = energy->getProduction();
			UnicodeString t;
			if (used > made)
				t.format(UA_T(L"\u0415\u043d\u0435\u0440\u0433\u0456\u044f: \u043d\u0435 \u0432\u0438\u0441\u0442\u0430\u0447\u0430\u0454 %d\n\u0411\u0443\u0434\u0456\u0432\u043b\u0456 \u0431\u0435\u0440\u0443\u0442\u044c %d, \u0435\u043b\u0435\u043a\u0442\u0440\u043e\u0441\u0442\u0430\u043d\u0446\u0456\u0457 \u0434\u0430\u044e\u0442\u044c %d\n\u0420\u0430\u0434\u0430\u0440 \u0456 \u0437\u0430\u0445\u0438\u0441\u0442 \u0432\u0438\u043c\u043a\u043d\u0435\u043d\u0456, \u0431\u0443\u0434\u0443\u0454\u0442\u044c\u0441\u044f \u043f\u043e\u0432\u0456\u043b\u044c\u043d\u0456\u0448\u0435", L"Power: short by %d\nBuildings use %d, power plants give %d\nRadar and defences are off, building is slower"), used - made, used, made);
			else
				t.format(UA_T(L"\u0415\u043d\u0435\u0440\u0433\u0456\u044f: \u0437\u0430\u043f\u0430\u0441 %d\n\u0411\u0443\u0434\u0456\u0432\u043b\u0456 \u0431\u0435\u0440\u0443\u0442\u044c %d, \u0435\u043b\u0435\u043a\u0442\u0440\u043e\u0441\u0442\u0430\u043d\u0446\u0456\u0457 \u0434\u0430\u044e\u0442\u044c %d", L"Power: %d to spare\nBuildings use %d, power plants give %d"), made - used, used, made);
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
	const IRegion2D r = area(UAR_Power);
	const Real part = made > 0 ? (Real)used / made : 1.0f;
	const Bool low = used > made;
	if (low) gauge(r, 1.0f, 150, 44, 32, 1);
	else if (part > 0.85f) gauge(r, part, 206, 152, 50, 1);
	else gauge(r, part, 92, 158, 66, 1);
	UnicodeString t;
	if (low)
		t.format(UA_T(L"\u0431\u0440\u0430\u043a\u0443\u0454 \u0441\u0432\u0456\u0442\u043b\u0430: %d", L"power short by %d"), used - made);
	else
		t.format(UA_T(L"\u0441\u0432\u0456\u0442\u043b\u043e %d / %d", L"power %d / %d"), used, made);
	centred(TXT_POWER, r, 14, TRUE, t, low && timeGetTime() / 500 % 2 ? GameMakeColor(255, 214, 190, 255) : GameMakeColor(255, 255, 255, 255));
	const Real k = UAHud_barScale();
	drawSign(low ? "UA_HBoltOff" : "UA_HBoltHi", r.lo.x + 13 * k, 0.5f * (r.lo.y + r.hi.y), 20);
}

/// nothing selected: the emblem of the army stands in the frame of the portrait
void UAHud_drawPortrait( GameWindow *window )
{
	const Image *image = BitIsSet(window->winGetStatus(), WIN_STATUS_IMAGE) ? window->winGetEnabledImage(0) : nullptr;
	if (!image)
		return;
	// armies that were grown from another one have a crest of their own in the mod
	const Player *local = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (TheScriptEngine && TheScriptEngine->getCounter("RzA6Clock") && local && local->getPlayerTemplate())	// only on the Rubizh map
	{
		AsciiString key;
		key.format("UA_Crest_%s", local->getPlayerTemplate()->getName().str());
		if (const Image *crest = picture(key.str()))
			image = crest;
	}
	const IRegion2D r = area(UAR_Portrait);
	TheDisplay->drawImage(UAHud_square(image, r.hi.x - r.lo.x, r.hi.y - r.lo.y), r.lo.x, r.lo.y, r.hi.x, r.hi.y);
}

/// metal of any size: the four corners of a large picture, each up to the middle, so that nothing is stretched. The picture has a
/// clear edge of 8 round the metal for its shadow and two pixels for each unit of the plan
void UAHud_plate( const char *name, const IRegion2D& r )
{
	const Image *image = picture(name);
	if (!image)
		return;
	const Real k = UAHud_barScale();
	const Int edge = (Int)(8 * k + 0.5f), x0 = r.lo.x - edge, y0 = r.lo.y - edge, x1 = r.hi.x + edge, y1 = r.hi.y + edge, mx = (x0 + x1) / 2, my = (y0 + y1) / 2;
	const Int w = min(image->getImageWidth(), (Int)((x1 - x0) * 2 / k + 0.5f)), h = min(image->getImageHeight(), (Int)((y1 - y0) * 2 / k + 0.5f));
	struct Size { const Image *image; Int w, h; Bool operator<( const Size& o ) const { return image != o.image ? image < o.image : w != o.w ? w < o.w : h < o.h; } };
	struct Corners { Image *part[4]; };
	static std::map<Size, Corners> s_plates;
	const Size size = { image, w, h };
	std::map<Size, Corners>::iterator it = s_plates.find(size);
	if (it == s_plates.end())
	{
		Corners c;
		const Region2D all = *image->getUV();
		const Real u = (all.hi.x - all.lo.x) * w / image->getImageWidth() * 0.5f, v = (all.hi.y - all.lo.y) * h / image->getImageHeight() * 0.5f;
		for (Int i = 0; i < 4; ++i)
		{
			Image *part = c.part[i] = newInstance(Image);
			part->setName(image->getName());
			part->setFilename(image->getFilename());
			part->setTextureWidth(image->getTextureSize()->x);
			part->setTextureHeight(image->getTextureSize()->y);
			part->setStatus(image->getStatus());
			part->setRawTextureData(const_cast<void *>(image->getRawTextureData()));
			Region2D uv;
			uv.lo.x = i & 1 ? all.hi.x - u : all.lo.x; uv.hi.x = uv.lo.x + u;
			uv.lo.y = i & 2 ? all.hi.y - v : all.lo.y; uv.hi.y = uv.lo.y + v;
			part->setUV(&uv);
			ICoord2D half;
			half.x = w / 2; half.y = h / 2;
			part->setImageSize(&half);
		}
		it = s_plates.insert(std::make_pair(size, c)).first;
	}
	TheDisplay->drawImage(it->second.part[0], x0, y0, mx, my);
	TheDisplay->drawImage(it->second.part[1], mx, y0, x1, my);
	TheDisplay->drawImage(it->second.part[2], x0, my, mx, y1);
	TheDisplay->drawImage(it->second.part[3], mx, my, x1, y1);
}

void UAHud_panelDraw( GameWindow *window, WinInstanceData *instData )
{
	Int x, y, w, h;
	window->winGetScreenPosition(&x, &y);
	window->winGetSize(&w, &h);
	IRegion2D r;
	r.lo.x = x; r.lo.y = y; r.hi.x = x + w; r.hi.y = y + h;
	UAHud_plate("UA_HPanel", r);
}

/// the middle of a wide picture for a square place, so nothing is squeezed
const Image *UAHud_square( const Image *image, Int w, Int h )
{
	if (!image || w <= 0 || h <= 0 || !UAHud_on())
		return image;
	const Int iw = image->getImageWidth(), ih = image->getImageHeight();
	const Real place = (Real)w / h, own = ih > 0 ? (Real)iw / ih : 1.0f;
	const Bool wide = place > 1.5f && place < 1.8f && own > 0.9f && own < 1.45f;		// the portrait: above and below it goes
	if (!wide && (place < 0.9f || place > 1.1f || own < 1.1f || own > 1.7f))
		return image;
	static std::map<const Image *, Image *> s_cut, s_flat;
	Image *&cut = wide ? s_flat[image] : s_cut[image];
	if (!cut)
	{
		cut = newInstance(Image);
		cut->setName(image->getName());
		cut->setFilename(image->getFilename());
		cut->setTextureWidth(image->getTextureSize()->x);
		cut->setTextureHeight(image->getTextureSize()->y);
		cut->setStatus(image->getStatus());
		cut->setRawTextureData(const_cast<void *>(image->getRawTextureData()));
		Region2D uv = *image->getUV();
		const Real spare = (1.0f - (wide ? own / place : 1.0f / own)) * 0.5f;
		// a picture that lies on its side in the texture is wide along v
		if ((BitIsSet(image->getStatus(), IMAGE_STATUS_ROTATED_90_CLOCKWISE) != 0) != (wide != 0))
		{
			const Real d = (uv.hi.y - uv.lo.y) * spare;
			uv.lo.y += d; uv.hi.y -= d;
		}
		else
		{
			const Real d = (uv.hi.x - uv.lo.x) * spare;
			uv.lo.x += d; uv.hi.x -= d;
		}
		cut->setUV(&uv);
		ICoord2D size;
		size.x = wide ? iw : ih; size.y = wide ? (Int)(iw / place) : ih;
		cut->setImageSize(&size);
	}
	return cut;
}

/// order buttons outside our plates (superweapons at the side, skills of the general) become square too
void UAHud_squareWindow( GameWindow *window, const Image *image )
{
	if (!UAHud_on() || !image || !window || !TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
		return;
	const Real own = image->getImageHeight() > 0 ? (Real)image->getImageWidth() / image->getImageHeight() : 1.0f;
	Int x, y, w, h;
	window->winGetPosition(&x, &y);
	window->winGetSize(&w, &h);
	if (own < 1.1f || own > 1.7f || h < 12 || w * 10 < h * 11 || w * 10 > h * 16)		// the portrait is wider, it keeps its shape
		return;
	window->winSetPosition(x + (w - h) / 2, y);
	window->winSetSize(h, h);
}

namespace
{
	const Real TIP_WIDTH = 344.0f;

	void tipDraw( GameWindow *window, WinInstanceData *instData )
	{
		UAHud_panelDraw(window, instData);
		const IRegion2D r = placeOf(window);
		const Real k = UAHud_barScale();
		const Int pad = (Int)(15 * k);
		Int y = r.lo.y + (Int)(12 * k), w, h, right = r.hi.x - pad;
		if (!s_tipCost.isEmpty())
		{
			DisplayString *d = text(TXT_TIP_COST, font(16, TRUE), s_tipCost);
			d->getSize(&w, &h);
			d->draw(right - w, y, GameMakeColor(255, 206, 96, 255), SHADE);
			right -= w + (Int)(10 * k);
		}
		if (!s_tipKey.isEmpty())
		{
			DisplayString *d = text(TXT_TIP_KEY, font(13, TRUE), s_tipKey);
			d->getSize(&w, &h);
			const Int box = max(w, h) + (Int)(6 * k);
			TheDisplay->drawOpenRect(right - box, y, box, h + (Int)(4 * k), 1.0f, DIM);
			d->draw(right - (box + w) / 2, y + (Int)(2 * k), DIM, SHADE);
			right -= box + (Int)(8 * k);
		}
		DisplayString *d = text(TXT_TIP_NAME, font(16, TRUE), s_tipName);
		d->setWordWrap(right - r.lo.x - pad);
		d->getSize(&w, &h);
		d->draw(r.lo.x + pad, y, GameMakeColor(255, 236, 190, 255), SHADE);
		if (s_tipText && s_tipText->getTextLength() > 0)
		{
			y += h + (Int)(7 * k);
			TheDisplay->drawFillRect(r.lo.x + pad, y, r.hi.x - r.lo.x - 2 * pad, 1, GameMakeColor(150, 150, 110, 120));
			s_tipText->draw(r.lo.x + pad, y + (Int)(8 * k), LIGHT, SHADE);
		}
	}
}

/// the description of a button: name and key on the left, price on the right, the words under a line
void UAHud_tip( GameWindow *popup, GameWindow *button, const UnicodeString& name, const UnicodeString& cost, const UnicodeString& words )
{
	if (!popup)
		return;
	for (GameWindow *c = popup->winGetChild(); c; c = c->winGetNext())
		c->winHide(TRUE);
	popup->winSetDrawFunc(tipDraw);

	// "Name (&K)", "&Name" and "Name ($150)" -> the name and the key
	UnicodeString clean;
	s_tipKey.clear();
	const WideChar *s = name.str();
	for (Int i = 0; s[i]; ++i)
	{
		if (s[i] == L'(' && s[i + 1] == L'&' && s[i + 2] && s[i + 3] == L')')
		{
			s_tipKey.format(L"%lc", s[i + 2]);
			i += 3;
			continue;
		}
		if (s[i] == L'&' && s[i + 1])
		{
			s_tipKey.format(L"%lc", s[i + 1]);
			continue;
		}
		if (s[i] == L' ' && s[i + 1] == L'(' && s[i + 2] == L'$')
			break;
		clean.concat(s[i]);
	}
	clean.trim();
	s_tipName = clean;
	s_tipCost = cost;

	const Real k = UAHud_barScale();
	const Int w = (Int)(TIP_WIDTH * k), pad = (Int)(15 * k);
	if (!s_tipText)
		s_tipText = TheDisplayStringManager->newDisplayString();
	s_tipText->setFont(font(14, FALSE));
	s_tipText->setWordWrap(w - 2 * pad);
	UnicodeString body = words;
	body.trim();
	s_tipText->setText(body);

	// the name may need two lines when the price is long
	Int nw, nh, bw = 0, bh = 0, cw = 0, ch;
	if (!s_tipCost.isEmpty())
		text(TXT_TIP_COST, font(16, TRUE), s_tipCost)->getSize(&cw, &ch);
	DisplayString *d = text(TXT_TIP_NAME, font(16, TRUE), s_tipName);
	d->setWordWrap(w - 2 * pad - (cw > 0 ? cw + (Int)(10 * k) : 0) - (s_tipKey.isEmpty() ? 0 : (Int)(32 * k)));
	d->getSize(&nw, &nh);
	if (!body.isEmpty())
		s_tipText->getSize(&bw, &bh);
	popup->winSetSize(w, (Int)(12 * k) + nh + (body.isEmpty() ? 0 : (Int)(15 * k) + bh) + (Int)(13 * k));
	UAHud_placePopup(popup, button);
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
	const Int gap = max(6, (Int)(8 * UAHud_barScale())), right = (Int)TheDisplay->getWidth() - w - gap;
	Int x = bx + bw / 2 - w / 2, y;
	if (s_shop && s_shop->winIsChild(button))
	{
		x = area(SHOP_PANEL, FALSE).lo.x - w - gap;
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
	const Real k = UAHud_barScale();
	const Int cx = TheDisplay->getUILayoutOriginX() + TheDisplay->getUILayoutWidth() / 2;
	out->lo.x = cx + (Int)((r.x0 - 960.0f) * k); out->hi.x = cx + (Int)((r.x1 - 960.0f) * k);
	out->lo.y = (Int)(r.y0 * k); out->hi.y = (Int)(r.y1 * k);
}

Bool UAHud_topBar( Int cx )
{
	if (!UAHud_on() || !picture("UA_HTop"))
		return FALSE;
	IRegion2D r;
	UAHud_topRect(UAR_ArtTop, &r);
	drawPicture("UA_HTop", r);
	return TRUE;
}

/// the line of the in-game chat: in the middle, right above our plates
Int UAHud_chatTop() { return hudY(UAR_ArtCentre.y0) - (Int)(56 * UAHud_barScale()); }

void UAHud_placeChat( GameWindow *parent, GameWindow *entry, GameWindow *type, GameWindow *clear )
{
	if (!UAHud_on() || !parent)
		return;
	const Real k = UAHud_barScale();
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
