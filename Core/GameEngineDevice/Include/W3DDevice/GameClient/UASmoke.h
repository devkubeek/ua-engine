// UA build: what a battle leaves over the land (UASmoke.cpp): smoke that hangs and drifts, dust that settles, burnt ground.
#pragma once

struct IDirect3DTexture8;

enum { UASMOKE_GREY = 0, UASMOKE_BLACK, UASMOKE_DUST, UASMOKE_CLEAR, UASMOKE_BURNT, UASMOKE_KINDS };	///< clear: troops push smoke and fog aside

/// Something at this place of the map (world units) sends up smoke or stirs the air. amount: 0..1 in the middle of it.
void UASmoke_add( int kind, float x, float y, float amount, float radius );
/// The dark smoke of one burning wreck, a tenth of a second of it. bank: it goes on as a wide bank with the wind; only for a few wrecks, or a battle drowns in it.
void UASmoke_column( float x, float y, float size, float strength, float time, bool bank );
/// Moves it all on to this time. 'air': red grey smoke, green clear, blue dust, alpha black smoke; 'marks': red burnt ground, green all smoke.
/// Both cover the map like the heights: uv = world * scale + move. rain washes the dust away. FALSE: there is none.
bool UASmoke_step( float seconds, float scale, float move, float rain, IDirect3DTexture8 **air, IDirect3DTexture8 **marks );
void UASmoke_clear();
void UASmoke_release();
