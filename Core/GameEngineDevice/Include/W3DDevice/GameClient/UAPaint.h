#pragma once

// UA build: paints of the looks of an army (UASkin.h) on the textures of its vehicles

class TextureClass;

Bool uaPaintable( const char *name );
TextureClass *uaPaintTexture( TextureClass *texture, Int look );	///< a new one, or null
void uaPaintInit();
void uaPaintFrame();		///< prepares one of the asked textures
