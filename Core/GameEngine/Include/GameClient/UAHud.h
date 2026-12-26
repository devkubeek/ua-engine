// UA build: our own in-game interface (minimap, defence button, unit block, money, shop), see UAHud.cpp.
// It works only with a mod that has the pictures of tools/front/hud.py (UA_HLeft and so on); without it the stock control bar stays.
#pragma once

#include "Lib/BaseType.h"
#include "GameClient/Color.h"

class CommandButton;
class GameWindow;
class Image;
class Object;
class SpecialPowerTemplate;
class UnicodeString;

Bool UAHud_on();
enum { UAHUD_SIZE_MIN = 75, UAHUD_SIZE_MAX = 125 };
class OptionPreferences;
Int UAHud_size();												///< the player's size of the bar in percent, 100 = as it comes
void UAHud_setSize( Int percent, OptionPreferences *pref );	///< moves the bar at once; pref = nullptr: only a look at it
Real UAHud_barScale();							///< screen pixels per unit of the bar: 0.8 at 1920x1080
Real UAHud_letters( Real px );						///< screen pixels for a letter of px units of the bar
Real UAHud_scale();									///< the same for what stands over the field: 0.88 at 1920x1080
void UAHud_plate( const char *name, const IRegion2D& r );	///< metal of any size: UA_HPanel, UA_HKey, UA_HGold, UA_HRed, UA_HTile and their Hi, On, Off
void UAHud_forget();								///< the control bar windows are about to be made anew
void UAHud_reset();									///< a game ended
void UAHud_update();
void UAHud_drawBack();
void UAHud_drawFront();
void UAHud_drawLabels();

/// Rubizh map: the blue (West) or red (East) version of a picture: <name>_W, <name>_E. The side is that of the object,
/// or of the player at the screen. <name>_UA is the picture of the Ukrainian army. The picture itself when there is no such version.
const Image *UAHud_sideImage( const Image *image, const Object *owner = nullptr );
Int UAHud_side( const class Player *p );				///< Rubizh map: 1 = West, 2 = East, 0 = no sides here
Bool UAHud_fixedCamera();							///< Rubizh map: the camera cannot be turned, zoom only
Int UAHud_sideOfObject( const Object *obj );		///< the same for the owner of an object, creeps too
Bool UAHud_isElite( const Object *obj );				///< the black guard of the airfield
void UAHud_hint( const IRegion2D& r, const UnicodeString& t );	///< name to show when the mouse is over this place
void UAHud_worldClick( const ICoord2D& mouse );			///< a click on the map: the airfield shows its prizes
Int UAHud_chatTop();									///< upper edge of the line where the player writes
void UAHud_placeChat( GameWindow *parent, GameWindow *entry, GameWindow *type, GameWindow *clear );
void UAHud_drawPower( GameWindow *window );
void UAHud_drawPortrait( GameWindow *window );
void UAHud_panelDraw( GameWindow *window, class WinInstanceData *instData );
void UAHud_placePopup( GameWindow *popup, GameWindow *button );
void UAHud_tip( GameWindow *popup, GameWindow *button, const UnicodeString& name, const UnicodeString& cost, const UnicodeString& words );
const Image *UAHud_square( const Image *image, Int w, Int h );		///< the middle of a wide picture for a square place
void UAHud_squareWindow( GameWindow *window, const Image *image );
Bool UAHud_place( const struct UAHudRect& r, IRegion2D *out );	///< a rectangle of the plan 1920 x 1080 on the screen
Bool UAHud_topBar( Int cx );				///< draws the plate of the match bar at the top
void UAHud_topRect( const struct UAHudRect& r, IRegion2D *out );

// for the guide (UAGuide.cpp): where a thing of the interface is now, in pixels; FALSE = it is not there
enum UAHudSpot { UASPOT_RADAR, UASPOT_GLYPH, UASPOT_POWER, UASPOT_MONEY, UASPOT_STAR, UASPOT_WORKER, UASPOT_SHOP, UASPOT_STAFF };
Bool UAHud_spot( UAHudSpot what, IRegion2D *out );
Bool UAHud_buildSpot( const class ThingTemplate *building, IRegion2D *out );	///< the button that builds it, when a builder is selected
Bool UAHud_glyphReady();
Bool UAHud_sidePanel();								///< the shop or the staff is open on the right
Int UAHud_topEnd();										///< lower edge of all that the match bar draws at the top
Int UAHud_rightTop();									///< upper edge of the plate at the lower right corner

// the staff, help between friends (UACoalition.h)
Bool UAHud_staffMouse( Int msg, const ICoord2D& mouse );	///< a mouse event that no window took; TRUE = used
Bool UAHud_staffEscape();							///< TRUE = a place was being chosen, now it is not
Bool UAHud_staffKey();									///< Y: agrees to the strike of a friend; FALSE = nobody asks
void UAHud_staffShow( Bool open );			///< self-test
Real UAHud_aimCircle( Coord3D *at );			///< the circle under the mouse for a good of the shop, 0 = none
void UAHud_shopShow( Bool open, Bool all );	///< self-test; all = with the goods of the army

/// the object that carries out a "from shortcut" power: shop goods come from the player's shop
Object *UAShortcut_findObject( const CommandButton *command );

/// price of a shop power, 0 for all others (OCLSpecialPower.cpp takes the money)
UnsignedInt UAShop_powerCost( const SpecialPowerTemplate *power );
