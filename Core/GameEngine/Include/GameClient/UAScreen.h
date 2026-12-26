#pragma once

// UA build: the size of the picture that fits the screen the game is on ("Resolution = auto" in Options.ini).
// FALSE when the screen cannot be asked; the values then stay as they are.
Bool UAScreen_autoSize( Int *width, Int *height );
