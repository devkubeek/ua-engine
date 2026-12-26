// UA build: our own look of the menus. Drawn by code over the stock art, so no game textures are changed.
// It works only with a mod that has the pictures of the main screen (UAScenes.h).
#pragma once

#include "Lib/BaseType.h"
#include "GameClient/Color.h"

class GameWindow;
class Image;

enum UAStyleState
{
	UASTYLE_NORMAL,
	UASTYLE_HILITE,
	UASTYLE_PUSHED,
	UASTYLE_DISABLED
};

Bool UAStyle_on();

/// blue of the stock menus becomes our green, any other color stays
Color UAStyle_color( Color color );

/// button, input field and selected row; "primary" is the yellow main button of a screen
void UAStyle_button( Int x0, Int y0, Int x1, Int y1, UAStyleState state, Bool primary, UnsignedByte alpha = 255 );
void UAStyle_field( Int x0, Int y0, Int x1, Int y1, UAStyleState state, UnsignedByte alpha = 255 );
void UAStyle_row( Int x0, Int y0, Int x1, Int y1, Bool selected );
void UAStyle_frame( Int x0, Int y0, Int x1, Int y1 );
/// the worn rim of a field, tile or panel, in pixels; see uakit::edge
void UAStyle_edge( Int x0, Int y0, Int x1, Int y1, Real on = 0.0f, Bool chosen = FALSE, UnsignedByte alpha = 255 );
Bool UAStyle_isPrimary( const AsciiString& windowName );

/// the scene of the main screen or of the bunker, dimmed: the background of the menus behind their panels
/// FALSE: the mod has no such picture
Bool UAStyle_backdrop();

/// makes the map preview of a menu square like the maps, and larger when the caption above it can go (label may be null)
void UAStyle_squareMap( GameWindow *map, GameWindow *label );

/// draws our version of a stock menu image; FALSE: not one of them, draw it as usual
Bool UAStyle_image( const Image *image, Int x0, Int y0, Int x1, Int y1, Color color );
