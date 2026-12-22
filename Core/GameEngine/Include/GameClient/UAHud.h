// UA build: our own in-game interface (minimap, defence button, unit block, money, shop), see UAHud.cpp.
// It works only with a mod that has the picture UA_HudLeft; without it the stock control bar stays.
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
Real UAHud_scale();									///< screen pixels per HUD unit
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
Bool UAHud_topBar( Int cx );				///< draws the plate of the match bar at the top
void UAHud_topRect( const struct UAHudRect& r, IRegion2D *out );

/// the object that carries out a "from shortcut" power: shop goods come from the player's shop
Object *UAShortcut_findObject( const CommandButton *command );

/// price of a shop power, 0 for all others (OCLSpecialPower.cpp takes the money)
UnsignedInt UAShop_powerCost( const SpecialPowerTemplate *power );
