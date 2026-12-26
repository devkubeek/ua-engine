// UA build, Rubizh map: everything that shines at night: street lamps, trenches and dugouts, the bases, windows of the town,
// headlights. The light itself is made by the shaders (W3DPostProcess::drawLamps), so a hundred lamps cost little.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Energy.h"
#include "Common/GlobalData.h"
#include "Common/MapObject.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/Drawable.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALights.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UABlackout.h"

#include <unordered_map>

namespace
{
	enum Kind { STEADY, FIRE, BLINK, WINDOW };	// only the kitchen fire, the radio mast and one street lamp are not quite still

	/// a thing that shines: where the lamp hangs on it (forward, left, up), how far it reaches, colour
	struct Spec { const char *name; Real fwd, left, up, radius, r, g, b, halo; Kind kind; };
	/// signal bulbs of the drone export (tools/hangar/hangar.py has the same places): they blink by day too and light up nothing
	struct Bulb { Real fwd, left, up, r, g, b, halo, every, share, phase; };	///< period in seconds, share of it that is bright, start
	const Real HK = 1.30f, HX = -3.0f;
	const Bulb EXPORT_BULBS[] =
	{
		{ -31.0f, -26.0f, 41.4f, 1.0f, 0.16f, 0.10f, 6.0f, 1.8f, 0.45f, 0.0f },			// mast
		{ 22.6f, -13.5f, 24.5f, 1.0f, 0.62f, 0.12f, 6.0f, 1.0f, 0.40f, 0.0f },			// over the gate, by turns
		{ 22.6f, 13.5f, 24.5f, 1.0f, 0.62f, 0.12f, 6.0f, 1.0f, 0.40f, 0.5f },
		{ -33.0f, 0.0f, 26.6f, 0.70f, 0.88f, 1.0f, 4.5f, 1.6f, 0.24f, 0.00f },			// a light that runs along the roof
		{ -20.4f, 0.0f, 26.6f, 0.70f, 0.88f, 1.0f, 4.5f, 1.6f, 0.24f, 0.12f },
		{ -7.8f, 0.0f, 26.6f, 0.70f, 0.88f, 1.0f, 4.5f, 1.6f, 0.24f, 0.24f },
		{ 4.8f, 0.0f, 26.6f, 0.70f, 0.88f, 1.0f, 4.5f, 1.6f, 0.24f, 0.36f },
		{ 17.4f, 0.0f, 26.6f, 0.70f, 0.88f, 1.0f, 4.5f, 1.6f, 0.24f, 0.48f },
		{ 29.6f, -27.4f, 3.0f, 0.35f, 1.0f, 0.45f, 3.5f, 2.0f, 0.35f, 0.00f },			// round the pads
		{ 46.4f, -27.4f, 3.0f, 0.35f, 1.0f, 0.45f, 3.5f, 2.0f, 0.35f, 0.25f },
		{ 46.4f, -10.6f, 3.0f, 0.35f, 1.0f, 0.45f, 3.5f, 2.0f, 0.35f, 0.50f },
		{ 29.6f, -10.6f, 3.0f, 0.35f, 1.0f, 0.45f, 3.5f, 2.0f, 0.35f, 0.75f },
		{ 29.6f, 10.6f, 3.0f, 0.35f, 1.0f, 0.45f, 3.5f, 2.0f, 0.35f, 0.00f },
		{ 46.4f, 10.6f, 3.0f, 0.35f, 1.0f, 0.45f, 3.5f, 2.0f, 0.35f, 0.25f },
		{ 46.4f, 27.4f, 3.0f, 0.35f, 1.0f, 0.45f, 3.5f, 2.0f, 0.35f, 0.50f },
		{ 29.6f, 27.4f, 3.0f, 0.35f, 1.0f, 0.45f, 3.5f, 2.0f, 0.35f, 0.75f },
	};
	const char *EXPORT_NAME = "Ukraine_NewsTent";

	/// landing circle of the Lend-Lease base (tools/ukrbase/lendbase.py): a light that runs round it
	const Bulb PAD_BULBS[] =
	{
		{ 48.1f, 35.0f, 2.2f, 1.0f, 0.70f, 0.22f, 4.0f, 2.4f, 0.55f, 0.000f }, { 45.3f, 45.6f, 2.2f, 0.75f, 0.90f, 1.0f, 4.0f, 2.4f, 0.55f, 0.083f },
		{ 37.6f, 53.3f, 2.2f, 1.0f, 0.70f, 0.22f, 4.0f, 2.4f, 0.55f, 0.167f }, { 27.0f, 56.1f, 2.2f, 0.75f, 0.90f, 1.0f, 4.0f, 2.4f, 0.55f, 0.250f },
		{ 16.4f, 53.3f, 2.2f, 1.0f, 0.70f, 0.22f, 4.0f, 2.4f, 0.55f, 0.333f }, { 8.7f, 45.6f, 2.2f, 0.75f, 0.90f, 1.0f, 4.0f, 2.4f, 0.55f, 0.417f },
		{ 5.9f, 35.0f, 2.2f, 1.0f, 0.70f, 0.22f, 4.0f, 2.4f, 0.55f, 0.500f }, { 8.7f, 24.4f, 2.2f, 0.75f, 0.90f, 1.0f, 4.0f, 2.4f, 0.55f, 0.583f },
		{ 16.4f, 16.7f, 2.2f, 1.0f, 0.70f, 0.22f, 4.0f, 2.4f, 0.55f, 0.667f }, { 27.0f, 13.9f, 2.2f, 0.75f, 0.90f, 1.0f, 4.0f, 2.4f, 0.55f, 0.750f },
		{ 37.6f, 16.7f, 2.2f, 1.0f, 0.70f, 0.22f, 4.0f, 2.4f, 0.55f, 0.833f }, { 45.3f, 24.4f, 2.2f, 0.75f, 0.90f, 1.0f, 4.0f, 2.4f, 0.55f, 0.917f },
	};
	/// power plant (tools/ukrbase/powerst.py): diodes on the switch cabinets, the control cabin and the transformer, red lamps on stacks and masts
	const Bulb POWER_BULBS[] =
	{
		{ -4.5f, -31.6f, 9.2f, 0.25f, 1.0f, 0.40f, 1.2f, 1.1f, 0.70f, 0.00f }, { -0.4f, -31.6f, 9.2f, 0.25f, 1.0f, 0.40f, 1.2f, 1.7f, 0.80f, 0.30f },
		{ 3.7f, -31.6f, 9.2f, 1.0f, 0.62f, 0.12f, 1.2f, 0.7f, 0.50f, 0.10f }, { 7.8f, -31.6f, 9.2f, 0.25f, 1.0f, 0.40f, 1.2f, 1.3f, 0.75f, 0.60f },
		{ 11.5f, -29.2f, 12.2f, 0.25f, 1.0f, 0.40f, 1.2f, 2.3f, 0.85f, 0.20f }, { 16.2f, 9.0f, 11.0f, 0.35f, 0.70f, 1.0f, 1.4f, 0.9f, 0.60f, 0.00f },
		{ 7.0f, 9.0f, 11.0f, 0.35f, 0.70f, 1.0f, 1.4f, 0.9f, 0.60f, 0.50f }, { 9.5f, -2.0f, 17.5f, 1.0f, 0.62f, 0.12f, 1.2f, 1.9f, 0.60f, 0.40f },
		{ -31.0f, 25.0f, 38.2f, 1.0f, 0.16f, 0.10f, 5.5f, 2.2f, 0.50f, 0.00f }, { -31.0f, 7.5f, 38.2f, 1.0f, 0.16f, 0.10f, 5.5f, 2.2f, 0.50f, 0.50f },
		{ 0.0f, -2.8f, 39.5f, 1.0f, 0.16f, 0.10f, 4.5f, 2.2f, 0.50f, 0.25f }, { 32.0f, -2.8f, 39.5f, 1.0f, 0.16f, 0.10f, 4.5f, 2.2f, 0.50f, 0.75f },
	};
	/// command centre (tools/ukrbase/command.py): red lamp on the mast, lamps of the command cabin and of the buried post
	const Bulb COMMAND_BULBS[] =
	{
		{ 46.5f, -46.0f, 47.0f, 1.0f, 0.16f, 0.10f, 5.0f, 2.0f, 0.50f, 0.00f }, { 36.8f, -0.8f, 11.4f, 0.25f, 1.0f, 0.40f, 1.2f, 1.6f, 0.75f, 0.30f },
		{ 25.0f, -23.4f, 11.6f, 1.0f, 0.62f, 0.12f, 1.4f, 2.6f, 0.80f, 0.10f },
	};
	/// Chinese base (tools/chinabase/clights.py writes these rows and the lamps below)
	const Bulb COMMAND_CN[] =
	{
		{ -49.0f, -51.0f, 70.0f, 1.00f, 0.16f, 0.10f, 7.0f, 1.8f, 0.45f, 0.000f },
	};
	const Bulb WARFACTORY_CN[] =
	{
		{ 36.0f, 31.2f, 39.5f, 1.00f, 0.62f, 0.12f, 5.0f, 1.2f, 0.50f, 0.000f },
	};
	const Bulb SUPPLY_CN[] =
	{
		{ 33.0f, 25.0f, 52.0f, 1.00f, 0.62f, 0.12f, 5.0f, 1.2f, 0.50f, 0.000f },
	};
	const Bulb POWERPLANT_CN[] =
	{
		{ -7.9f, -13.8f, 43.3f, 1.00f, 0.16f, 0.10f, 5.0f, 2.4f, 0.50f, 0.000f },
		{ -26.0f, -9.8f, 43.3f, 1.00f, 0.16f, 0.10f, 5.0f, 2.4f, 0.50f, 0.333f },
		{ -20.4f, -27.5f, 43.3f, 1.00f, 0.16f, 0.10f, 5.0f, 2.4f, 0.50f, 0.667f },
	};
	const Bulb PROPAGANDA_CN[] =
	{
		{ -17.3f, 44.2f, 78.2f, 1.00f, 0.16f, 0.10f, 7.0f, 1.8f, 0.45f, 0.300f },
		{ -17.3f, 44.2f, 64.3f, 1.00f, 0.16f, 0.10f, 5.0f, 1.8f, 0.45f, 0.800f },
	};
	const Bulb INTERNET_CN[] =
	{
		{ -9.0f, -13.0f, 71.0f, 1.00f, 0.16f, 0.10f, 6.0f, 1.6f, 0.40f, 0.000f },
	};
	const Bulb AIRFIELD_CN[] =
	{
		{ -122.0f, -62.0f, 2.5f, 0.35f, 1.00f, 0.45f, 3.2f, 2.4f, 0.35f, 0.000f },
		{ -103.1f, -62.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.2f, 2.4f, 0.35f, 0.077f },
		{ -84.2f, -62.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.2f, 2.4f, 0.35f, 0.154f },
		{ -65.2f, -62.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.2f, 2.4f, 0.35f, 0.231f },
		{ -46.3f, -62.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.2f, 2.4f, 0.35f, 0.308f },
		{ -27.4f, -62.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.2f, 2.4f, 0.35f, 0.385f },
		{ -8.5f, -62.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.2f, 2.4f, 0.35f, 0.462f },
		{ 10.4f, -62.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.2f, 2.4f, 0.35f, 0.538f },
		{ 29.3f, -62.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.2f, 2.4f, 0.35f, 0.615f },
		{ 48.2f, -62.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.2f, 2.4f, 0.35f, 0.692f },
		{ 67.2f, -62.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.2f, 2.4f, 0.35f, 0.769f },
		{ 86.1f, -62.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.2f, 2.4f, 0.35f, 0.846f },
		{ 105.0f, -62.0f, 2.5f, 1.00f, 0.16f, 0.10f, 3.2f, 2.4f, 0.35f, 0.923f },
		{ -122.0f, -18.0f, 2.5f, 0.35f, 1.00f, 0.45f, 3.2f, 2.4f, 0.35f, 0.000f },
		{ -103.1f, -18.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.2f, 2.4f, 0.35f, 0.077f },
		{ -84.2f, -18.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.2f, 2.4f, 0.35f, 0.154f },
		{ -65.2f, -18.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.2f, 2.4f, 0.35f, 0.231f },
		{ -46.3f, -18.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.2f, 2.4f, 0.35f, 0.308f },
		{ -27.4f, -18.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.2f, 2.4f, 0.35f, 0.385f },
		{ -8.5f, -18.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.2f, 2.4f, 0.35f, 0.462f },
		{ 10.4f, -18.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.2f, 2.4f, 0.35f, 0.538f },
		{ 29.3f, -18.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.2f, 2.4f, 0.35f, 0.615f },
		{ 48.2f, -18.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.2f, 2.4f, 0.35f, 0.692f },
		{ 67.2f, -18.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.2f, 2.4f, 0.35f, 0.769f },
		{ 86.1f, -18.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.2f, 2.4f, 0.35f, 0.846f },
		{ 105.0f, -18.0f, 2.5f, 1.00f, 0.16f, 0.10f, 3.2f, 2.4f, 0.35f, 0.923f },
		{ -89.2f, 38.0f, 67.0f, 1.00f, 0.16f, 0.10f, 6.0f, 1.6f, 0.40f, 0.000f },
		{ 16.0f, 56.5f, 58.5f, 1.00f, 0.16f, 0.10f, 4.0f, 2.0f, 0.50f, 0.500f },
		{ -16.0f, 56.5f, 58.5f, 1.00f, 0.16f, 0.10f, 4.0f, 2.0f, 0.50f, 0.500f },
		{ 68.6f, 40.7f, 29.5f, 0.72f, 0.86f, 1.00f, 2.0f, 4.0f, 0.75f, 0.000f },
		{ 24.5f, 52.8f, 46.2f, 0.72f, 0.86f, 1.00f, 2.0f, 4.0f, 0.75f, 0.357f },
		{ 34.3f, 51.3f, 44.8f, 0.72f, 0.86f, 1.00f, 2.0f, 4.0f, 0.75f, 0.714f },
		{ 53.9f, 46.3f, 41.3f, 0.35f, 1.00f, 0.45f, 2.0f, 4.0f, 0.75f, 0.071f },
		{ 63.7f, 42.7f, 39.1f, 0.72f, 0.86f, 1.00f, 2.0f, 4.0f, 0.75f, 0.429f },
		{ 29.4f, 52.1f, 54.0f, 0.72f, 0.86f, 1.00f, 2.0f, 4.0f, 0.75f, 0.786f },
	};
	const Bulb NUCLEARMISSILE_CN[] =
	{
		{ 29.0f, -11.0f, 7.0f, 1.00f, 0.62f, 0.12f, 3.5f, 1.6f, 0.40f, 0.000f },
		{ 21.4f, 7.4f, 7.0f, 1.00f, 0.62f, 0.12f, 3.5f, 1.6f, 0.40f, 0.125f },
		{ 3.0f, 15.0f, 7.0f, 1.00f, 0.62f, 0.12f, 3.5f, 1.6f, 0.40f, 0.250f },
		{ -15.4f, 7.4f, 7.0f, 1.00f, 0.62f, 0.12f, 3.5f, 1.6f, 0.40f, 0.375f },
		{ -23.0f, -11.0f, 7.0f, 1.00f, 0.62f, 0.12f, 3.5f, 1.6f, 0.40f, 0.500f },
		{ -15.4f, -29.4f, 7.0f, 1.00f, 0.62f, 0.12f, 3.5f, 1.6f, 0.40f, 0.625f },
		{ 3.0f, -37.0f, 7.0f, 1.00f, 0.62f, 0.12f, 3.5f, 1.6f, 0.40f, 0.750f },
		{ 21.4f, -29.4f, 7.0f, 1.00f, 0.62f, 0.12f, 3.5f, 1.6f, 0.40f, 0.875f },
		{ -40.0f, 51.0f, 16.0f, 1.00f, 0.16f, 0.10f, 6.0f, 1.2f, 0.50f, 0.000f },
	};
	const Bulb SPEAKERTOWER_CN[] =
	{
		{ 0.0f, 0.0f, 53.0f, 1.00f, 0.16f, 0.10f, 5.0f, 1.4f, 0.50f, 0.000f },
	};
	/// American base (tools/usabase/ulights.py writes these rows and the lamps below)
	const Bulb COMMANDCENTER_AM[] =
	{
		{ -54.5f, 18.0f, 48.8f, 1.00f, 0.16f, 0.10f, 7.0f, 1.8f, 0.45f, 0.000f },
	};
	const Bulb SUPPLYCENTER_AM[] =
	{
		{ 39.9f, -2.8f, 3.0f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.000f },
		{ 28.2f, 8.9f, 3.0f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.125f },
		{ 11.8f, 8.9f, 3.0f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.250f },
		{ 0.1f, -2.8f, 3.0f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.375f },
		{ 0.1f, -19.2f, 3.0f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.500f },
		{ 11.8f, -30.9f, 3.0f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.625f },
		{ 28.2f, -30.9f, 3.0f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.750f },
		{ 39.9f, -19.2f, 3.0f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.875f },
	};
	const Bulb AIRFIELD_AM[] =
	{
		{ -105.0f, -52.0f, 2.5f, 0.35f, 1.00f, 0.45f, 3.5f, 2.0f, 0.35f, 0.000f },
		{ -84.0f, -52.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.091f },
		{ -63.0f, -52.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.182f },
		{ -42.0f, -52.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.273f },
		{ -21.0f, -52.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.364f },
		{ 0.0f, -52.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.455f },
		{ 21.0f, -52.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.545f },
		{ 42.0f, -52.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.636f },
		{ 63.0f, -52.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.727f },
		{ 84.0f, -52.0f, 2.5f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.818f },
		{ 105.0f, -52.0f, 2.5f, 1.00f, 0.16f, 0.10f, 3.5f, 2.0f, 0.35f, 0.909f },
		{ -105.0f, -28.5f, 2.5f, 0.35f, 1.00f, 0.45f, 3.5f, 2.0f, 0.35f, 0.000f },
		{ -84.0f, -28.5f, 2.5f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.091f },
		{ -63.0f, -28.5f, 2.5f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.182f },
		{ -42.0f, -28.5f, 2.5f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.273f },
		{ -21.0f, -28.5f, 2.5f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.364f },
		{ 0.0f, -28.5f, 2.5f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.455f },
		{ 21.0f, -28.5f, 2.5f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.545f },
		{ 42.0f, -28.5f, 2.5f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.636f },
		{ 63.0f, -28.5f, 2.5f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.727f },
		{ 84.0f, -28.5f, 2.5f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.818f },
		{ 105.0f, -28.5f, 2.5f, 1.00f, 0.16f, 0.10f, 3.5f, 2.0f, 0.35f, 0.909f },
		{ 72.5f, 58.5f, 55.5f, 1.00f, 0.16f, 0.10f, 6.0f, 1.6f, 0.40f, 0.000f },
	};
	const Bulb STRATEGYCENTER_AM[] =
	{
		{ 56.0f, 33.0f, 70.0f, 1.00f, 0.16f, 0.10f, 7.0f, 1.8f, 0.45f, 0.000f },
	};
	const Bulb SUPPLYDROPZONE_AM[] =
	{
		{ -17.1f, -17.1f, 5.8f, 1.00f, 0.16f, 0.10f, 5.0f, 1.6f, 0.40f, 0.500f },
		{ 17.1f, -17.1f, 5.8f, 1.00f, 0.16f, 0.10f, 5.0f, 1.6f, 0.40f, 0.750f },
		{ -23.0f, -14.0f, 32.5f, 1.00f, 0.16f, 0.10f, 5.0f, 1.6f, 0.40f, 0.000f },
	};
	const Bulb PATRIOTBATTERY_AM[] =
	{
		{ 8.1f, 12.0f, 29.5f, 1.00f, 0.16f, 0.10f, 4.0f, 1.6f, 0.40f, 0.000f },
	};
	const Bulb PARTICLECANNONUPLINK_AM[] =
	{
		{ 2.0f, 1.0f, 20.8f, 0.40f, 0.72f, 1.00f, 3.5f, 1.6f, 0.40f, 0.000f },
		{ -1.6f, 12.2f, 20.8f, 0.40f, 0.72f, 1.00f, 3.5f, 1.6f, 0.40f, 0.100f },
		{ -11.1f, 19.1f, 20.8f, 0.40f, 0.72f, 1.00f, 3.5f, 1.6f, 0.40f, 0.200f },
		{ -22.9f, 19.1f, 20.8f, 0.40f, 0.72f, 1.00f, 3.5f, 1.6f, 0.40f, 0.300f },
		{ -32.4f, 12.2f, 20.8f, 0.40f, 0.72f, 1.00f, 3.5f, 1.6f, 0.40f, 0.400f },
		{ -36.0f, 1.0f, 20.8f, 0.40f, 0.72f, 1.00f, 3.5f, 1.6f, 0.40f, 0.500f },
		{ -32.4f, -10.2f, 20.8f, 0.40f, 0.72f, 1.00f, 3.5f, 1.6f, 0.40f, 0.600f },
		{ -22.9f, -17.1f, 20.8f, 0.40f, 0.72f, 1.00f, 3.5f, 1.6f, 0.40f, 0.700f },
		{ -11.1f, -17.1f, 20.8f, 0.40f, 0.72f, 1.00f, 3.5f, 1.6f, 0.40f, 0.800f },
		{ -1.6f, -10.2f, 20.8f, 0.40f, 0.72f, 1.00f, 3.5f, 1.6f, 0.40f, 0.900f },
	};
	/// NATO base (tools/natobase/nlights.py writes these rows and the lamps below)
	const Bulb COMMANDCENTER_NT[] =
	{
		{ 33.0f, -46.0f, 59.5f, 1.00f, 0.16f, 0.10f, 6.0f, 1.8f, 0.45f, 0.000f },
	};
	const Bulb SUPPLYCENTER_NT[] =
	{
		{ 38.0f, -16.0f, 2.5f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.000f },
		{ 32.6f, -2.9f, 2.5f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.125f },
		{ 19.5f, 2.5f, 2.5f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.250f },
		{ 6.4f, -2.9f, 2.5f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.375f },
		{ 1.0f, -16.0f, 2.5f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.500f },
		{ 6.4f, -29.1f, 2.5f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.625f },
		{ 19.5f, -34.5f, 2.5f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.750f },
		{ 32.6f, -29.1f, 2.5f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.875f },
	};
	const Bulb POWERPLANT_NT[] =
	{
		{ -18.8f, 24.5f, 58.1f, 1.00f, 0.16f, 0.10f, 5.0f, 2.4f, 0.40f, 0.000f },
		{ -19.8f, 6.5f, 48.1f, 1.00f, 0.16f, 0.10f, 5.0f, 2.4f, 0.40f, 0.120f },
		{ -19.8f, -11.5f, 39.7f, 1.00f, 0.16f, 0.10f, 5.0f, 2.4f, 0.40f, 0.240f },
	};
	const Bulb AIRFIELD_NT[] =
	{
		{ 30.0f, 4.8f, 2.0f, 0.35f, 1.00f, 0.45f, 3.5f, 2.0f, 0.35f, 0.000f },
		{ 40.0f, 4.8f, 2.0f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.167f },
		{ 56.5f, 4.8f, 2.0f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.333f },
		{ 73.0f, 4.8f, 2.0f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.500f },
		{ 89.5f, 4.8f, 2.0f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.667f },
		{ 106.0f, 4.8f, 2.0f, 1.00f, 0.16f, 0.10f, 3.5f, 2.0f, 0.35f, 0.833f },
		{ 30.0f, -31.1f, 2.0f, 0.35f, 1.00f, 0.45f, 3.5f, 2.0f, 0.35f, 0.000f },
		{ 40.0f, -31.1f, 2.0f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.167f },
		{ 56.5f, -31.1f, 2.0f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.333f },
		{ 73.0f, -31.1f, 2.0f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.500f },
		{ 89.5f, -31.1f, 2.0f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.667f },
		{ 106.0f, -31.1f, 2.0f, 1.00f, 0.16f, 0.10f, 3.5f, 2.0f, 0.35f, 0.833f },
		{ 30.0f, -67.0f, 2.0f, 0.35f, 1.00f, 0.45f, 3.5f, 2.0f, 0.35f, 0.000f },
		{ 40.0f, -67.0f, 2.0f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.167f },
		{ 56.5f, -67.0f, 2.0f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.333f },
		{ 73.0f, -67.0f, 2.0f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.500f },
		{ 89.5f, -67.0f, 2.0f, 0.72f, 0.86f, 1.00f, 3.5f, 2.0f, 0.35f, 0.667f },
		{ 106.0f, -67.0f, 2.0f, 1.00f, 0.16f, 0.10f, 3.5f, 2.0f, 0.35f, 0.833f },
		{ 67.0f, 63.8f, 2.5f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.000f },
		{ 90.0f, 41.8f, 2.5f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.250f },
		{ 67.0f, 19.8f, 2.5f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.500f },
		{ 44.0f, 41.8f, 2.5f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.750f },
	};
	const Bulb STRATEGYCENTER_NT[] =
	{
		{ 16.0f, -42.5f, 24.5f, 1.00f, 0.16f, 0.10f, 5.0f, 1.8f, 0.45f, 0.000f },
	};
	const Bulb SUPPLYDROPZONE_NT[] =
	{
		{ 23.5f, 23.5f, 8.8f, 1.00f, 0.62f, 0.12f, 4.0f, 1.6f, 0.40f, 0.000f },
		{ -23.5f, 23.5f, 8.8f, 1.00f, 0.62f, 0.12f, 4.0f, 1.6f, 0.40f, 0.250f },
		{ -23.5f, -23.5f, 8.8f, 1.00f, 0.62f, 0.12f, 4.0f, 1.6f, 0.40f, 0.500f },
		{ 23.5f, -23.5f, 8.8f, 1.00f, 0.62f, 0.12f, 4.0f, 1.6f, 0.40f, 0.750f },
	};
	const Bulb PARTICLECANNONUPLINK_NT[] =
	{
		{ -26.5f, -16.0f, 54.5f, 1.00f, 0.16f, 0.10f, 6.0f, 1.6f, 0.40f, 0.000f },
	};
	/// Russian base (tools/rusbase/rlights.py writes these rows and the lamps below)
	const Bulb COMMAND_RF[] =
	{
		{ -37.0f, 37.5f, 92.5f, 1.00f, 0.16f, 0.10f, 7.0f, 1.8f, 0.45f, 0.000f },
		{ -35.0f, 35.5f, 62.0f, 1.00f, 0.16f, 0.10f, 5.0f, 1.8f, 0.45f, 0.500f },
	};
	const Bulb POWER_RF[] =
	{
		{ -12.0f, 1.8f, 45.5f, 1.00f, 0.16f, 0.10f, 4.5f, 2.0f, 0.45f, 0.000f },
		{ -2.5f, 11.5f, 45.5f, 1.00f, 0.16f, 0.10f, 4.5f, 2.0f, 0.45f, 0.000f },
	};
	const Bulb RESEARCH_RF[] =
	{
		{ -38.5f, 24.0f, 70.0f, 1.00f, 0.16f, 0.10f, 6.0f, 1.8f, 0.45f, 0.000f },
	};
	const Bulb LOGIST_RF[] =
	{
		{ -16.0f, 41.0f, 50.8f, 1.00f, 0.16f, 0.10f, 5.0f, 1.8f, 0.45f, 0.000f },
		{ -10.0f, 41.0f, 45.8f, 1.00f, 0.16f, 0.10f, 4.0f, 1.8f, 0.45f, 0.500f },
	};
	const Bulb AIRFIELD_RF[] =
	{
		{ 43.0f, 49.5f, 42.8f, 1.00f, 0.16f, 0.10f, 6.0f, 1.6f, 0.40f, 0.000f },
		{ -120.0f, 54.0f, 1.6f, 1.00f, 0.62f, 0.12f, 3.0f, 2.2f, 0.50f, 0.000f },
		{ -96.0f, 31.0f, 1.6f, 1.00f, 0.62f, 0.12f, 3.0f, 2.2f, 0.50f, 0.250f },
		{ -72.5f, 54.0f, 1.6f, 1.00f, 0.62f, 0.12f, 3.0f, 2.2f, 0.50f, 0.500f },
		{ -96.0f, 70.0f, 1.6f, 1.00f, 0.62f, 0.12f, 3.0f, 2.2f, 0.50f, 0.750f },
		{ 17.0f, -33.8f, 1.4f, 0.35f, 1.00f, 0.45f, 3.0f, 2.2f, 0.40f, 0.000f },
		{ 32.5f, -33.8f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.143f },
		{ 48.0f, -33.8f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.286f },
		{ 63.5f, -33.8f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.429f },
		{ 79.0f, -33.8f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.571f },
		{ 94.5f, -33.8f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.714f },
		{ 110.0f, -33.8f, 1.4f, 1.00f, 0.16f, 0.10f, 3.0f, 2.2f, 0.40f, 0.857f },
		{ 17.0f, -64.3f, 1.4f, 0.35f, 1.00f, 0.45f, 3.0f, 2.2f, 0.40f, 0.000f },
		{ 32.5f, -64.3f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.143f },
		{ 48.0f, -64.3f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.286f },
		{ 63.5f, -64.3f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.429f },
		{ 79.0f, -64.3f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.571f },
		{ 94.5f, -64.3f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.714f },
		{ 110.0f, -64.3f, 1.4f, 1.00f, 0.16f, 0.10f, 3.0f, 2.2f, 0.40f, 0.857f },
		{ 17.0f, 2.1f, 1.4f, 0.35f, 1.00f, 0.45f, 3.0f, 2.2f, 0.40f, 0.000f },
		{ 32.5f, 2.1f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.143f },
		{ 48.0f, 2.1f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.286f },
		{ 63.5f, 2.1f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.429f },
		{ 79.0f, 2.1f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.571f },
		{ 94.5f, 2.1f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.714f },
		{ 110.0f, 2.1f, 1.4f, 1.00f, 0.16f, 0.10f, 3.0f, 2.2f, 0.40f, 0.857f },
		{ 17.0f, -28.4f, 1.4f, 0.35f, 1.00f, 0.45f, 3.0f, 2.2f, 0.40f, 0.000f },
		{ 32.5f, -28.4f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.143f },
		{ 48.0f, -28.4f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.286f },
		{ 63.5f, -28.4f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.429f },
		{ 79.0f, -28.4f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.571f },
		{ 94.5f, -28.4f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.714f },
		{ 110.0f, -28.4f, 1.4f, 1.00f, 0.16f, 0.10f, 3.0f, 2.2f, 0.40f, 0.857f },
	};
	/// Israeli base (tools/isrbase/ilights.py writes these rows and the lamps below)
	const Bulb COMMANDCENTER_IL[] =
	{
		{ -12.2f, -31.5f, 74.5f, 1.00f, 0.16f, 0.10f, 5.0f, 1.8f, 0.45f, 0.000f },
	};
	const Bulb BARRACKS_IL[] =
	{
		{ 45.0f, -19.0f, 41.0f, 1.00f, 0.16f, 0.10f, 5.0f, 1.8f, 0.45f, 0.370f },
	};
	const Bulb WARFACTORY_IL[] =
	{
		{ -22.0f, 0.5f, 62.5f, 1.00f, 0.16f, 0.10f, 5.0f, 1.8f, 0.45f, 0.740f },
	};
	const Bulb SUPPLYCENTER_IL[] =
	{
		{ 20.0f, 34.0f, 2.5f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.000f },
		{ 2.5f, 16.5f, 2.5f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.250f },
		{ 20.0f, -1.0f, 2.5f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.500f },
		{ 37.5f, 16.5f, 2.5f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.750f },
	};
	const Bulb AIRFIELD_IL[] =
	{
		{ -96.2f, 75.6f, 2.5f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.000f },
		{ -74.7f, 54.1f, 2.5f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.250f },
		{ -96.2f, 32.6f, 2.5f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.500f },
		{ -117.7f, 54.1f, 2.5f, 1.00f, 0.62f, 0.12f, 3.5f, 2.0f, 0.50f, 0.750f },
		{ 52.5f, 50.5f, 63.0f, 1.00f, 0.16f, 0.10f, 5.0f, 1.8f, 0.45f, 0.480f },
	};
	const Bulb STRATEGYCENTER_IL[] =
	{
		{ 0.3f, 48.0f, 60.5f, 1.00f, 0.16f, 0.10f, 5.0f, 1.8f, 0.45f, 0.850f },
	};
	const Bulb SUPPLYDROPZONE_IL[] =
	{
		{ 24.5f, 24.5f, 3.0f, 1.00f, 0.62f, 0.12f, 4.0f, 1.6f, 0.40f, 0.000f },
		{ 24.5f, -24.5f, 3.0f, 1.00f, 0.62f, 0.12f, 4.0f, 1.6f, 0.40f, 0.250f },
		{ -24.5f, 24.5f, 3.0f, 1.00f, 0.62f, 0.12f, 4.0f, 1.6f, 0.40f, 0.500f },
		{ -24.5f, -24.5f, 3.0f, 1.00f, 0.62f, 0.12f, 4.0f, 1.6f, 0.40f, 0.750f },
	};
	const Bulb FIREBASE_IL[] =
	{
		{ -13.0f, -18.5f, 18.5f, 1.00f, 0.16f, 0.10f, 5.0f, 1.8f, 0.45f, 0.590f },
	};
	const Bulb PARTICLECANNONUPLINK_IL[] =
	{
		{ -21.0f, -21.0f, 51.5f, 1.00f, 0.16f, 0.10f, 5.0f, 1.8f, 0.45f, 0.960f },
	};
	const Bulb DF_FIELDHOSPITAL_IL[] =
	{
		{ 32.0f, 36.5f, 49.0f, 1.00f, 0.16f, 0.10f, 6.0f, 1.4f, 0.50f, 0.000f },
	};
	const Bulb DF_TUNNEL_IL[] =
	{
		{ -9.5f, 4.5f, 34.2f, 1.00f, 0.16f, 0.10f, 5.0f, 1.8f, 0.45f, 0.700f },
	};
	/// Iranian base (these rows and the lamps below are written by a script in tools/)
	const Bulb POWER_IN[] =
	{
		{ -33.0f, 1.5f, 69.5f, 1.00f, 0.16f, 0.10f, 5.0f, 1.8f, 0.45f, 0.000f },
		{ -33.0f, 14.0f, 69.5f, 1.00f, 0.16f, 0.10f, 5.0f, 1.8f, 0.45f, 0.333f },
		{ -33.0f, 26.5f, 69.5f, 1.00f, 0.16f, 0.10f, 5.0f, 1.8f, 0.45f, 0.667f },
	};
	const Bulb MISSILE_IN[] =
	{
		{ 0.0f, 0.0f, 28.5f, 1.00f, 0.16f, 0.10f, 6.0f, 1.4f, 0.40f, 0.000f },
	};
	const Bulb AIRFIELD_IN[] =
	{
		{ 81.0f, 55.0f, 53.5f, 1.00f, 0.16f, 0.10f, 7.0f, 1.6f, 0.40f, 0.000f },
		{ -120.0f, 54.0f, 1.6f, 1.00f, 0.62f, 0.12f, 3.0f, 2.2f, 0.50f, 0.000f },
		{ -96.0f, 31.0f, 1.6f, 1.00f, 0.62f, 0.12f, 3.0f, 2.2f, 0.50f, 0.250f },
		{ -72.5f, 54.0f, 1.6f, 1.00f, 0.62f, 0.12f, 3.0f, 2.2f, 0.50f, 0.500f },
		{ -96.0f, 70.0f, 1.6f, 1.00f, 0.62f, 0.12f, 3.0f, 2.2f, 0.50f, 0.750f },
		{ 17.0f, -33.8f, 1.4f, 0.35f, 1.00f, 0.45f, 3.0f, 2.2f, 0.40f, 0.000f },
		{ 32.5f, -33.8f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.143f },
		{ 48.0f, -33.8f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.286f },
		{ 63.5f, -33.8f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.429f },
		{ 79.0f, -33.8f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.571f },
		{ 94.5f, -33.8f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.714f },
		{ 110.0f, -33.8f, 1.4f, 1.00f, 0.16f, 0.10f, 3.0f, 2.2f, 0.40f, 0.857f },
		{ 17.0f, -64.3f, 1.4f, 0.35f, 1.00f, 0.45f, 3.0f, 2.2f, 0.40f, 0.000f },
		{ 32.5f, -64.3f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.143f },
		{ 48.0f, -64.3f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.286f },
		{ 63.5f, -64.3f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.429f },
		{ 79.0f, -64.3f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.571f },
		{ 94.5f, -64.3f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.714f },
		{ 110.0f, -64.3f, 1.4f, 1.00f, 0.16f, 0.10f, 3.0f, 2.2f, 0.40f, 0.857f },
		{ 17.0f, 2.1f, 1.4f, 0.35f, 1.00f, 0.45f, 3.0f, 2.2f, 0.40f, 0.000f },
		{ 32.5f, 2.1f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.143f },
		{ 48.0f, 2.1f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.286f },
		{ 63.5f, 2.1f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.429f },
		{ 79.0f, 2.1f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.571f },
		{ 94.5f, 2.1f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.714f },
		{ 110.0f, 2.1f, 1.4f, 1.00f, 0.16f, 0.10f, 3.0f, 2.2f, 0.40f, 0.857f },
		{ 17.0f, -28.4f, 1.4f, 0.35f, 1.00f, 0.45f, 3.0f, 2.2f, 0.40f, 0.000f },
		{ 32.5f, -28.4f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.143f },
		{ 48.0f, -28.4f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.286f },
		{ 63.5f, -28.4f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.429f },
		{ 79.0f, -28.4f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.571f },
		{ 94.5f, -28.4f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.714f },
		{ 110.0f, -28.4f, 1.4f, 1.00f, 0.16f, 0.10f, 3.0f, 2.2f, 0.40f, 0.857f },
	};
	const Bulb OIL_IN[] =
	{
		{ -6.5f, 12.0f, 52.5f, 1.00f, 0.16f, 0.10f, 6.0f, 1.8f, 0.45f, 0.000f },
	};
	/// North Korean base (these rows and the lamps below are written by a script in tools/)
	const Bulb POWER_KP[] =
	{
		{ -20.5f, 3.0f, 46.5f, 1.00f, 0.16f, 0.10f, 5.0f, 1.8f, 0.45f, 0.000f },
	};
	const Bulb AIRFIELD_KP[] =
	{
		{ 54.0f, 52.0f, 54.0f, 1.00f, 0.16f, 0.10f, 6.0f, 1.6f, 0.40f, 0.000f },
		{ -120.0f, 54.0f, 1.6f, 1.00f, 0.62f, 0.12f, 3.0f, 2.2f, 0.50f, 0.000f },
		{ -96.0f, 31.0f, 1.6f, 1.00f, 0.62f, 0.12f, 3.0f, 2.2f, 0.50f, 0.250f },
		{ -72.5f, 54.0f, 1.6f, 1.00f, 0.62f, 0.12f, 3.0f, 2.2f, 0.50f, 0.500f },
		{ -96.0f, 70.0f, 1.6f, 1.00f, 0.62f, 0.12f, 3.0f, 2.2f, 0.50f, 0.750f },
		{ 17.0f, -33.8f, 1.4f, 0.35f, 1.00f, 0.45f, 3.0f, 2.2f, 0.40f, 0.000f },
		{ 32.5f, -33.8f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.143f },
		{ 48.0f, -33.8f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.286f },
		{ 63.5f, -33.8f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.429f },
		{ 79.0f, -33.8f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.571f },
		{ 94.5f, -33.8f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.714f },
		{ 110.0f, -33.8f, 1.4f, 1.00f, 0.16f, 0.10f, 3.0f, 2.2f, 0.40f, 0.857f },
		{ 17.0f, -64.3f, 1.4f, 0.35f, 1.00f, 0.45f, 3.0f, 2.2f, 0.40f, 0.000f },
		{ 32.5f, -64.3f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.143f },
		{ 48.0f, -64.3f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.286f },
		{ 63.5f, -64.3f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.429f },
		{ 79.0f, -64.3f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.571f },
		{ 94.5f, -64.3f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.714f },
		{ 110.0f, -64.3f, 1.4f, 1.00f, 0.16f, 0.10f, 3.0f, 2.2f, 0.40f, 0.857f },
		{ 17.0f, 2.1f, 1.4f, 0.35f, 1.00f, 0.45f, 3.0f, 2.2f, 0.40f, 0.000f },
		{ 32.5f, 2.1f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.143f },
		{ 48.0f, 2.1f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.286f },
		{ 63.5f, 2.1f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.429f },
		{ 79.0f, 2.1f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.571f },
		{ 94.5f, 2.1f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.714f },
		{ 110.0f, 2.1f, 1.4f, 1.00f, 0.16f, 0.10f, 3.0f, 2.2f, 0.40f, 0.857f },
		{ 17.0f, -28.4f, 1.4f, 0.35f, 1.00f, 0.45f, 3.0f, 2.2f, 0.40f, 0.000f },
		{ 32.5f, -28.4f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.143f },
		{ 48.0f, -28.4f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.286f },
		{ 63.5f, -28.4f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.429f },
		{ 79.0f, -28.4f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.571f },
		{ 94.5f, -28.4f, 1.4f, 0.72f, 0.86f, 1.00f, 3.0f, 2.2f, 0.40f, 0.714f },
		{ 110.0f, -28.4f, 1.4f, 1.00f, 0.16f, 0.10f, 3.0f, 2.2f, 0.40f, 0.857f },
	};
	const Bulb RADAR_KP[] =
	{
		{ 13.5f, 32.0f, 33.5f, 1.00f, 0.16f, 0.10f, 5.0f, 1.8f, 0.45f, 0.000f },
		{ 15.0f, 27.0f, 27.5f, 1.00f, 0.16f, 0.10f, 4.0f, 1.8f, 0.45f, 0.500f },
	};
	/// other buildings with signal bulbs. Places are in units of the game. starves = dark while its owner has too little power
	struct BulbSet { const char *name; const Bulb *bulbs; Int count; Bool starves; };
	const BulbSet BULB_SETS[] =
	{
		{ "Ukraine_DonationBin", PAD_BULBS, ARRAY_SIZE(PAD_BULBS), TRUE },
		{ "UkrainePowerPlant", POWER_BULBS, ARRAY_SIZE(POWER_BULBS), FALSE },
		{ "KN_CommandCenter", COMMAND_BULBS, ARRAY_SIZE(COMMAND_BULBS), FALSE },
		{ "NorthKorea_PowerPlant", POWER_KP, ARRAY_SIZE(POWER_KP), FALSE },
		{ "NorthKorea_Airfield", AIRFIELD_KP, ARRAY_SIZE(AIRFIELD_KP), FALSE },
		{ "NorthKorea_RadarStation", RADAR_KP, ARRAY_SIZE(RADAR_KP), FALSE },
		{ "BaathIraqPowerPlant", POWER_IN, ARRAY_SIZE(POWER_IN), FALSE },
		{ "BaathIraqScudStorm", MISSILE_IN, ARRAY_SIZE(MISSILE_IN), FALSE },
		{ "BaathIraqairfield", AIRFIELD_IN, ARRAY_SIZE(AIRFIELD_IN), FALSE },
		{ "BaathIraqOilSupply", OIL_IN, ARRAY_SIZE(OIL_IN), FALSE },
		{ "RU_RussianCommandCenter", COMMAND_RF, ARRAY_SIZE(COMMAND_RF), FALSE },
		{ "Russia_Powerplant", POWER_RF, ARRAY_SIZE(POWER_RF), FALSE },
		{ "RU_ResearchCenter", RESEARCH_RF, ARRAY_SIZE(RESEARCH_RF), FALSE },
		{ "Tank_ChinaInternetCenter", LOGIST_RF, ARRAY_SIZE(LOGIST_RF), FALSE },
		{ "RU_Airfield", AIRFIELD_RF, ARRAY_SIZE(AIRFIELD_RF), FALSE },
		{ "AirF_AmericaCommandCenter", COMMANDCENTER_NT, ARRAY_SIZE(COMMANDCENTER_NT), FALSE },
		{ "AirF_AmericaSupplyCenter", SUPPLYCENTER_NT, ARRAY_SIZE(SUPPLYCENTER_NT), FALSE },
		{ "AirF_AmericaPowerPlant", POWERPLANT_NT, ARRAY_SIZE(POWERPLANT_NT), FALSE },
		{ "AirF_AmericaAirfield", AIRFIELD_NT, ARRAY_SIZE(AIRFIELD_NT), FALSE },
		{ "AirF_AmericaStrategyCenter", STRATEGYCENTER_NT, ARRAY_SIZE(STRATEGYCENTER_NT), FALSE },
		{ "AirF_AmericaSupplyDropZone", SUPPLYDROPZONE_NT, ARRAY_SIZE(SUPPLYDROPZONE_NT), FALSE },
		{ "AirF_AmericaParticleCannonUplink", PARTICLECANNONUPLINK_NT, ARRAY_SIZE(PARTICLECANNONUPLINK_NT), FALSE },
		{ "SupW_AmericaCommandCenter", COMMANDCENTER_IL, ARRAY_SIZE(COMMANDCENTER_IL), FALSE },
		{ "SupW_AmericaBarracks", BARRACKS_IL, ARRAY_SIZE(BARRACKS_IL), FALSE },
		{ "SupW_AmericaWarFactory", WARFACTORY_IL, ARRAY_SIZE(WARFACTORY_IL), FALSE },
		{ "SupW_AmericaSupplyCenter", SUPPLYCENTER_IL, ARRAY_SIZE(SUPPLYCENTER_IL), FALSE },
		{ "SupW_AmericaAirfield", AIRFIELD_IL, ARRAY_SIZE(AIRFIELD_IL), FALSE },
		{ "SupW_AmericaStrategyCenter", STRATEGYCENTER_IL, ARRAY_SIZE(STRATEGYCENTER_IL), FALSE },
		{ "SupW_AmericaSupplyDropZone", SUPPLYDROPZONE_IL, ARRAY_SIZE(SUPPLYDROPZONE_IL), FALSE },
		{ "SupW_AmericaFireBase", FIREBASE_IL, ARRAY_SIZE(FIREBASE_IL), FALSE },
		{ "SupW_AmericaParticleCannonUplink", PARTICLECANNONUPLINK_IL, ARRAY_SIZE(PARTICLECANNONUPLINK_IL), FALSE },
		{ "DF_FieldHospital", DF_FIELDHOSPITAL_IL, ARRAY_SIZE(DF_FIELDHOSPITAL_IL), FALSE },
		{ "DF_Tunnel", DF_TUNNEL_IL, ARRAY_SIZE(DF_TUNNEL_IL), FALSE },
		{ "AmericaCommandCenter", COMMANDCENTER_AM, ARRAY_SIZE(COMMANDCENTER_AM), FALSE },
		{ "AmericaSupplyCenter", SUPPLYCENTER_AM, ARRAY_SIZE(SUPPLYCENTER_AM), FALSE },
		{ "AmericaAirfield", AIRFIELD_AM, ARRAY_SIZE(AIRFIELD_AM), FALSE },
		{ "AmericaStrategyCenter", STRATEGYCENTER_AM, ARRAY_SIZE(STRATEGYCENTER_AM), FALSE },
		{ "AmericaSupplyDropZone", SUPPLYDROPZONE_AM, ARRAY_SIZE(SUPPLYDROPZONE_AM), FALSE },
		{ "AmericaPatriotBattery", PATRIOTBATTERY_AM, ARRAY_SIZE(PATRIOTBATTERY_AM), FALSE },
		{ "AmericaParticleCannonUplink", PARTICLECANNONUPLINK_AM, ARRAY_SIZE(PARTICLECANNONUPLINK_AM), FALSE },
		{ "ChinaCommandCenter", COMMAND_CN, ARRAY_SIZE(COMMAND_CN), FALSE },
		{ "ChinaWarFactory", WARFACTORY_CN, ARRAY_SIZE(WARFACTORY_CN), FALSE },
		{ "ChinaSupplyCenter", SUPPLY_CN, ARRAY_SIZE(SUPPLY_CN), FALSE },
		{ "ChinaPowerPlant", POWERPLANT_CN, ARRAY_SIZE(POWERPLANT_CN), FALSE },
		{ "ChinaPropagandaCenter", PROPAGANDA_CN, ARRAY_SIZE(PROPAGANDA_CN), FALSE },
		{ "ChinaInternetCenter", INTERNET_CN, ARRAY_SIZE(INTERNET_CN), FALSE },
		{ "ChinaAirfield", AIRFIELD_CN, ARRAY_SIZE(AIRFIELD_CN), FALSE },
		{ "ChinaNuclearMissileLauncher", NUCLEARMISSILE_CN, ARRAY_SIZE(NUCLEARMISSILE_CN), FALSE },
		{ "ChinaSpeakerTower", SPEAKERTOWER_CN, ARRAY_SIZE(SPEAKERTOWER_CN), FALSE },
	};

	/// prize crates: a golden beat over the box, by day too, and light on the ground around it at night
	const Bulb CRATE_BULB = { 0.0f, 0.0f, 20.0f, 1.0f, 0.78f, 0.25f, 15.0f, 1.3f, 0.92f, 0.0f };
	const Spec CRATE_SPEC = { "", 0.0f, 0.0f, 26.0f, 170.0f, 1.00f, 0.80f, 0.40f, 0.0f, STEADY };

	const Spec SPECS[] =
	{
		{ "UA_RzLamp", 0.0f, 0.0f, 25.0f, 135.0f, 1.00f, 0.72f, 0.36f, 8.0f, STEADY },
		{ "UA_BdLight", 0.0f, 0.0f, 31.0f, 170.0f, 1.00f, 0.78f, 0.46f, 9.0f, STEADY },
		{ "SoccerStadiumLight", 0.0f, 0.0f, 44.0f, 210.0f, 1.00f, 0.84f, 0.56f, 11.0f, STEADY },
		{ "UA_TwFlood", 0.0f, 0.0f, 60.0f, 220.0f, 1.00f, 0.84f, 0.56f, 11.0f, STEADY },
		{ "UA_TwGuard", 0.0f, 0.0f, 40.0f, 130.0f, 0.95f, 0.78f, 0.48f, 6.0f, STEADY },
		{ "UA_TwCtrl", 0.0f, 0.0f, 50.0f, 130.0f, 0.95f, 0.82f, 0.55f, 5.0f, STEADY },
		{ "UA_TwCellar", 12.0f, 0.0f, 13.0f, 70.0f, 0.60f, 0.90f, 0.55f, 4.0f, STEADY },
		{ "UA_TwChurch", 0.0f, 0.0f, 20.0f, 90.0f, 1.00f, 0.72f, 0.38f, 0.0f, STEADY },
		{ "UA_TwMine", 0.0f, 0.0f, 62.0f, 60.0f, 0.90f, 0.12f, 0.07f, 5.0f, BLINK },
		// the lanes: a lantern at every trench, dugout and checkpoint
		{ "UA_RubizhFort", 0.0f, 0.0f, 24.0f, 115.0f, 0.95f, 0.62f, 0.28f, 4.0f, STEADY },
		{ "UA_RubizhPost", 0.0f, 0.0f, 22.0f, 110.0f, 0.95f, 0.62f, 0.28f, 4.0f, STEADY },
		{ "UA_RubizhOkop", 0.0f, 0.0f, 20.0f, 85.0f, 0.90f, 0.58f, 0.26f, 3.0f, STEADY },
		// gate towers (tools/cliff/gatewall.py has the same places): the searchlight with its spot on the road outside, lamps at the
		// foot on both sides, a red signal lamp on the radar of the launcher
		{ "UA_RubizhGateFort", 26.0f, -26.0f, 42.0f, 90.0f, 0.95f, 0.92f, 0.80f, 11.0f, STEADY },
		{ "UA_RubizhGateFort", 120.0f, -40.0f, 14.0f, 210.0f, 0.88f, 0.86f, 0.76f, 0.0f, STEADY },
		{ "UA_RubizhGateFort", 40.0f, 22.0f, 20.0f, 95.0f, 1.00f, 0.72f, 0.36f, 6.0f, STEADY },
		{ "UA_RubizhGateFort", -46.0f, 0.0f, 22.0f, 120.0f, 1.00f, 0.74f, 0.40f, 7.0f, STEADY },
		{ "UA_RubizhGateFort", -22.0f, 13.0f, 57.0f, 24.0f, 0.90f, 0.10f, 0.06f, 5.0f, BLINK },
		{ "UA_RubizhGateFortB", 26.0f, 26.0f, 42.0f, 90.0f, 0.95f, 0.92f, 0.80f, 11.0f, STEADY },
		{ "UA_RubizhGateFortB", 120.0f, 40.0f, 14.0f, 210.0f, 0.88f, 0.86f, 0.76f, 0.0f, STEADY },
		{ "UA_RubizhGateFortB", 40.0f, -22.0f, 20.0f, 95.0f, 1.00f, 0.72f, 0.36f, 6.0f, STEADY },
		{ "UA_RubizhGateFortB", -46.0f, 0.0f, 22.0f, 120.0f, 1.00f, 0.74f, 0.40f, 7.0f, STEADY },
		{ "UA_RubizhGateFortB", -22.0f, -13.0f, 57.0f, 24.0f, 0.90f, 0.10f, 0.06f, 5.0f, BLINK },
		// the bridge over the gate: a lamp under each end of the deck
		{ "UA_BpNet", 0.0f, 34.0f, 22.0f, 100.0f, 1.00f, 0.76f, 0.42f, 6.0f, STEADY },
		{ "UA_BpNet", 0.0f, -34.0f, 22.0f, 100.0f, 1.00f, 0.76f, 0.42f, 6.0f, STEADY },
		// posts on the rampart beside the gate: a searchlight at the near end, a lamp by the dugout
		{ "UA_BpSideA", 8.0f, -36.0f, 15.0f, 110.0f, 0.95f, 0.90f, 0.76f, 8.0f, STEADY },
		{ "UA_BpSideA", -12.0f, 20.0f, 14.0f, 95.0f, 1.00f, 0.70f, 0.34f, 6.0f, STEADY },
		{ "UA_BpSideB", 8.0f, 36.0f, 15.0f, 110.0f, 0.95f, 0.90f, 0.76f, 8.0f, STEADY },
		{ "UA_BpSideB", -12.0f, -20.0f, 14.0f, 95.0f, 1.00f, 0.70f, 0.34f, 6.0f, STEADY },
		// the bases
		{ "UA_RubizhHQ",				0.0f, 0.0f, 85.0f, 250.0f, 0.42f, 0.33f, 0.20f, 0.0f, STEADY },
		{ "UA_BdTents", 10.0f, 0.0f, 14.0f, 90.0f, 0.80f, 0.54f, 0.25f, 0.0f, STEADY },
		{ "UA_BdTentsE", 10.0f, 0.0f, 14.0f, 90.0f, 0.80f, 0.54f, 0.25f, 0.0f, STEADY },
		{ "UA_BdKitchen", 0.0f, 0.0f, 12.0f, 100.0f, 0.95f, 0.50f, 0.18f, 5.0f, FIRE },
		{ "UA_BdRadio", 0.0f, 0.0f, 46.0f, 60.0f, 0.60f, 0.10f, 0.07f, 5.0f, BLINK },
		{ "UA_BdMotorPool", 0.0f, 0.0f, 28.0f, 120.0f, 0.90f, 0.72f, 0.44f, 0.0f, STEADY },
		{ "UA_BdSupplies", 0.0f, 0.0f, 22.0f, 90.0f, 0.85f, 0.62f, 0.34f, 0.0f, STEADY },
		{ "UA_BdNest", 0.0f, 0.0f, 16.0f, 70.0f, 0.85f, 0.54f, 0.25f, 3.0f, STEADY },
		{ "UA_BdAA", 0.0f, 0.0f, 16.0f, 70.0f, 0.80f, 0.50f, 0.24f, 0.0f, STEADY },
		// light falls out of the gate of the drone export
		{ "Ukraine_NewsTent", 38.0f, 0.0f, 20.0f, 135.0f, 0.95f, 0.76f, 0.46f, 0.0f, STEADY },
		// Lend-Lease base: light tower, gate of the hall, soft light over the landing circle
		{ "KN_CommandCenter", 47.0f, 17.0f, 25.5f, 120.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },		// street lamp at the gate
		{ "KN_CommandCenter", 9.0f, 34.3f, 15.0f, 80.0f, 0.95f, 0.74f, 0.42f, 0.0f, STEADY },		// garage
		{ "KN_CommandCenter", 9.0f, -11.0f, 14.5f, 60.0f, 0.95f, 0.66f, 0.34f, 3.0f, STEADY },		// entrance
		// North Korean base
		{ "NorthKorea_CommandCenter", 32.2f, 57.0f, 29.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "NorthKorea_CommandCenter", 23.0f, 39.4f, 13.0f, 70.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "NorthKorea_CommandCenter", 38.0f, -21.5f, 11.0f, 70.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "NorthKorea_CommandCenter", 50.0f, -46.0f, 33.0f, 45.0f, 1.00f, 0.62f, 0.12f, 5.0f, STEADY },
		{ "NorthKorea_InternetCenter", 4.1f, -40.9f, 27.5f, 95.0f, 0.70f, 0.59f, 0.39f, 6.0f, STEADY },
		{ "NorthKorea_InternetCenter", 41.8f, 1.1f, 27.5f, 95.0f, 0.70f, 0.59f, 0.39f, 6.0f, STEADY },
		{ "NorthKorea_InternetCenter", 17.0f, -17.0f, 13.0f, 65.0f, 0.56f, 0.62f, 1.00f, 0.0f, STEADY },
		{ "NorthKorea_PowerPlant", 22.0f, 27.2f, 25.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "NorthKorea_PowerPlant", 2.0f, -6.0f, 12.0f, 50.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "NorthKorea_TurretBunker", 21.0f, 0.0f, 8.0f, 55.0f, 1.00f, 0.62f, 0.12f, 0.0f, STEADY },
		{ "NorthKorea_Barracks", 34.8f, -10.0f, 27.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "NorthKorea_Barracks", -5.0f, 10.0f, 12.0f, 60.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "NorthKorea_Barracks", -5.0f, -11.0f, 12.0f, 50.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "Nuke_ChinaSupplyCenter", 46.8f, 14.6f, 28.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "Nuke_ChinaSupplyCenter", 8.0f, -43.2f, 28.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "Nuke_ChinaSupplyCenter", -3.0f, 2.0f, 15.0f, 65.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "Nuke_ChinaSupplyCenter", -22.0f, -44.5f, 10.0f, 45.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "NorthKorea_WarFactory", 51.8f, 6.0f, 31.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "NorthKorea_WarFactory", 37.0f, -27.1f, 17.0f, 85.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "NorthKorea_WarFactory", 31.5f, 58.0f, 15.0f, 75.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "NorthKorea_Airfield", 39.2f, 9.0f, 35.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "NorthKorea_Airfield", -58.4f, 10.9f, 35.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "NorthKorea_Airfield", -118.8f, 24.6f, 32.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "NorthKorea_Airfield", -69.5f, -49.0f, 14.0f, 65.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "NorthKorea_Airfield", -69.5f, -13.1f, 14.0f, 65.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "NorthKorea_Airfield", -23.0f, 17.0f, 14.0f, 65.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "NorthKorea_Airfield", 12.0f, 17.0f, 14.0f, 65.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "NorthKorea_RadarStation", 9.0f, 26.0f, 8.0f, 40.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "NorthKorea_PropagandaCenter", 35.8f, -45.6f, 27.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "NorthKorea_PropagandaCenter", 33.0f, 0.0f, 17.0f, 90.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "NorthKorea_PropagandaCenter", 28.0f, 0.0f, 42.0f, 60.0f, 1.00f, 0.16f, 0.10f, 0.0f, STEADY },
		{ "NorthKorea_ResearchCenter", 20.8f, 2.0f, 27.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "NorthKorea_ResearchCenter", 5.0f, -31.0f, 10.0f, 55.0f, 0.56f, 0.62f, 1.00f, 0.0f, STEADY },
		{ "NorthKorea_ResearchCenter", 1.0f, -1.0f, 11.0f, 50.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "NorthKorea_SpeakerTower", 7.5f, -7.5f, 4.0f, 40.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "NorthKorea_SAM", 13.5f, -7.0f, 5.0f, 40.0f, 1.00f, 0.62f, 0.12f, 3.0f, STEADY },
		{ "NorthKorea_SAM", -7.0f, 13.5f, 5.0f, 40.0f, 1.00f, 0.62f, 0.12f, 3.0f, STEADY },
		// Iranian base
		{ "BaathIraqcommandcenter", 36.0f, 48.7f, 29.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "BaathIraqcommandcenter", 15.0f, 5.0f, 13.0f, 65.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "BaathIraqcommandcenter", -17.0f, -17.0f, 13.0f, 55.0f, 0.56f, 0.62f, 1.00f, 0.0f, STEADY },
		{ "BaathIraqSaddamPalace", 31.2f, -27.0f, 26.5f, 90.0f, 0.70f, 0.59f, 0.39f, 6.0f, STEADY },
		{ "BaathIraqSaddamPalace", -32.0f, 46.2f, 26.5f, 90.0f, 0.70f, 0.59f, 0.39f, 6.0f, STEADY },
		{ "BaathIraqSaddamPalace", 16.0f, 0.0f, 13.0f, 75.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "BaathIraqSaddamPalace", 8.0f, -32.0f, 13.0f, 50.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "BaathIraqSaddamPalace", 8.0f, 32.0f, 13.0f, 50.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "BaathIraqPowerPlant", 17.6f, -46.9f, 28.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "BaathIraqPowerPlant", 18.8f, 43.0f, 28.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "BaathIraqPowerPlant", 17.0f, -15.0f, 12.0f, 60.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "BaathIraqPowerPlant", 42.0f, 0.0f, 12.0f, 60.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "BaathIraqScudStorm", -57.1f, -56.1f, 29.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "BaathIraqScudStorm", 60.1f, -56.1f, 29.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "BaathIraqScudStorm", 18.0f, -18.0f, 9.0f, 70.0f, 1.00f, 0.62f, 0.12f, 0.0f, STEADY },
		{ "BaathIraqScudStorm", -18.0f, 18.0f, 9.0f, 70.0f, 1.00f, 0.62f, 0.12f, 0.0f, STEADY },
		{ "BaathIraqsupplydepo", 43.8f, 11.6f, 28.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "BaathIraqsupplydepo", -44.8f, 6.0f, 28.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "BaathIraqsupplydepo", -23.0f, 9.0f, 14.0f, 65.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "BaathIraqBarracks", 32.1f, -41.1f, 27.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "BaathIraqBarracks", 4.0f, 28.0f, 12.0f, 55.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "BaathIraqBarracks", -7.0f, -5.0f, 11.0f, 50.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "BaathIraqwarfactory", 33.8f, 8.0f, 30.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "BaathIraqwarfactory", 28.0f, -13.0f, 16.0f, 80.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "BaathIraqwarfactory", 28.0f, 31.5f, 16.0f, 80.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "BaathIraqsupportfactory", 39.1f, -53.1f, 28.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "BaathIraqsupportfactory", 41.0f, -13.0f, 16.0f, 80.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "BaathIraqsupportfactory", 37.0f, 25.0f, 14.0f, 50.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "BaathIraqdetentioncenter", 27.0f, 18.2f, 30.5f, 95.0f, 0.70f, 0.59f, 0.39f, 6.0f, STEADY },
		{ "BaathIraqdetentioncenter", -11.1f, -47.6f, 30.5f, 95.0f, 0.70f, 0.59f, 0.39f, 6.0f, STEADY },
		{ "BaathIraqdetentioncenter", 43.0f, -43.0f, 27.0f, 90.0f, 0.56f, 0.62f, 1.00f, 6.0f, STEADY },
		{ "BaathIraqdetentioncenter", -3.0f, -1.5f, 14.0f, 60.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "BaathIraqairfield", 40.2f, 9.0f, 35.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "BaathIraqairfield", -57.4f, 10.9f, 35.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "BaathIraqairfield", -118.8f, 9.6f, 32.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "BaathIraqairfield", -21.0f, 25.0f, 15.0f, 65.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "BaathIraqairfield", 16.0f, 25.0f, 15.0f, 65.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "BaathIraqairfield", -67.0f, -31.5f, 18.0f, 85.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "BaathIraqairfield", 69.0f, 48.0f, 13.0f, 50.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "BaathIraqOilSupply", -22.1f, -22.1f, 26.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "BaathIraqOilSupply", 22.5f, 22.0f, 27.0f, 70.0f, 1.00f, 0.62f, 0.12f, 7.0f, STEADY },
		{ "BaathIraqStatue", 8.0f, -8.0f, 4.0f, 45.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "BaathIraqStatue", 0.0f, 0.0f, 31.0f, 40.0f, 1.00f, 0.62f, 0.12f, 4.0f, STEADY },
		{ "BaathIraqStingerSite", -3.0f, 4.0f, 9.5f, 55.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "BaathIraqbunker", 17.0f, 0.0f, 11.5f, 45.0f, 1.00f, 0.62f, 0.12f, 0.0f, STEADY },
		{ "BaathIraqbunker", 0.0f, -17.0f, 11.5f, 45.0f, 1.00f, 0.62f, 0.12f, 0.0f, STEADY },
		// Russian base
		{ "RU_RussianCommandCenter", 38.2f, -25.0f, 29.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "RU_RussianCommandCenter", 7.0f, 23.0f, 14.0f, 70.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "RU_RussianCommandCenter", 17.0f, -26.0f, 13.0f, 60.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "RU_Barracks", 17.2f, 0.5f, 28.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "RU_Barracks", 35.0f, 6.0f, 13.0f, 60.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "RU_Barracks", 8.0f, -22.0f, 13.0f, 60.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "RU_TankWarehouse", 48.1f, -55.1f, 31.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "RU_TankWarehouse", 47.0f, -37.8f, 17.0f, 85.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "RU_TankWarehouse", 47.0f, 37.5f, 17.0f, 85.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "RU_TankWarehouse", 42.0f, 0.0f, 15.0f, 55.0f, 0.56f, 0.62f, 1.00f, 0.0f, STEADY },
		{ "Russia_Powerplant", -24.6f, -32.6f, 25.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "Russia_Powerplant", 28.0f, -17.0f, 12.0f, 45.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "Russia_Powerplant", 4.0f, -6.0f, 13.0f, 45.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "RU_MissileFactory", 58.5f, 34.8f, 30.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "RU_MissileFactory", 43.0f, 12.0f, 16.0f, 80.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "RU_MissileFactory", 33.0f, -31.0f, 16.0f, 65.0f, 0.56f, 0.62f, 1.00f, 0.0f, STEADY },
		{ "RU_ResearchCenter", 19.0f, 34.3f, 28.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "RU_ResearchCenter", -5.0f, -20.0f, 13.0f, 55.0f, 0.56f, 0.62f, 1.00f, 0.0f, STEADY },
		{ "RU_ResearchCenter", 14.0f, 10.0f, 13.0f, 55.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "Tank_ChinaSupplyCenter", 51.0f, 27.3f, 31.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "Tank_ChinaSupplyCenter", 35.0f, -8.0f, 16.0f, 75.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "Tank_ChinaSupplyCenter", 12.0f, 29.0f, 16.0f, 65.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "Tank_ChinaInternetCenter", 23.3f, 5.6f, 30.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "Tank_ChinaInternetCenter", 7.0f, -29.0f, 12.0f, 60.0f, 0.56f, 0.62f, 1.00f, 0.0f, STEADY },
		{ "Tank_ChinaInternetCenter", 5.0f, 32.0f, 13.0f, 55.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "RU_Airfield", 61.2f, 8.0f, 35.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "RU_Airfield", -62.4f, 9.9f, 35.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "RU_Airfield", -120.8f, 9.6f, 32.5f, 105.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "RU_Airfield", -21.0f, 33.0f, 15.0f, 65.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "RU_Airfield", 9.5f, 33.0f, 15.0f, 65.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "RU_Airfield", 48.0f, 31.0f, 15.0f, 60.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		// NATO base
		{ "AirF_AmericaCommandCenter", 15.3f, 14.5f, 27.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "AirF_AmericaCommandCenter", 15.3f, -14.5f, 27.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "AirF_AmericaCommandCenter", 23.0f, 0.0f, 15.0f, 80.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AirF_AmericaCommandCenter", -5.0f, 47.0f, 15.0f, 70.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AirF_AmericaCommandCenter", 3.0f, 33.0f, 53.0f, 45.0f, 0.56f, 0.62f, 1.00f, 0.0f, STEADY },
		{ "AirF_AmericaBarracks", 43.8f, 5.0f, 27.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "AirF_AmericaBarracks", 2.2f, -4.5f, 27.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "AirF_AmericaBarracks", 18.0f, -32.0f, 13.0f, 55.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AirF_AmericaBarracks", 18.0f, 28.0f, 13.0f, 55.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AirF_AmericaWarFactory", 17.5f, 6.8f, 27.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "AirF_AmericaWarFactory", 46.8f, -59.0f, 27.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "AirF_AmericaWarFactory", 51.0f, -31.0f, 16.0f, 90.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AirF_AmericaWarFactory", 5.0f, 37.0f, 15.0f, 60.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AirF_AmericaSupplyCenter", 36.5f, 4.5f, 27.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "AirF_AmericaSupplyCenter", 10.3f, -34.3f, 25.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "AirF_AmericaSupplyCenter", -6.0f, -16.0f, 16.0f, 65.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AirF_AmericaSupplyCenter", 19.5f, 12.0f, 16.0f, 65.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AirF_AmericaPowerPlant", 7.1f, -25.8f, 18.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "AirF_AmericaPowerPlant", 16.0f, 12.0f, 12.0f, 60.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AirF_AmericaAirfield", 21.0f, 58.0f, 31.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "AirF_AmericaAirfield", 48.3f, 62.3f, 31.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "AirF_AmericaAirfield", -71.4f, 11.8f, 31.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "AirF_AmericaAirfield", -48.0f, 10.0f, 15.0f, 75.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AirF_AmericaAirfield", -12.2f, 10.0f, 15.0f, 75.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AirF_AmericaAirfield", -71.0f, -49.0f, 15.0f, 75.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AirF_AmericaAirfield", -71.0f, -13.0f, 15.0f, 75.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AirF_AmericaStrategyCenter", 31.0f, 43.0f, 27.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "AirF_AmericaStrategyCenter", 31.0f, -13.5f, 27.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "AirF_AmericaStrategyCenter", 20.0f, 0.0f, 15.0f, 80.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AirF_AmericaSupplyDropZone", 0.0f, 0.0f, 15.0f, 65.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AirF_AmericaFireBase", 8.0f, -6.0f, 11.0f, 40.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AirF_AmericaPatriotBattery", 7.0f, -6.0f, 11.0f, 40.0f, 0.14f, 0.40f, 1.00f, 0.0f, STEADY },
		{ "AirF_AmericaParticleCannonUplink", -8.3f, 27.4f, 26.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "AirF_AmericaParticleCannonUplink", 50.8f, -22.9f, 26.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "AirF_AmericaParticleCannonUplink", 24.5f, 0.0f, 24.8f, 80.0f, 0.14f, 0.40f, 1.00f, 0.0f, STEADY },
		// Israeli base
		{ "SupW_AmericaCommandCenter", 17.2f, 13.0f, 26.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "SupW_AmericaCommandCenter", 35.8f, -24.5f, 26.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "SupW_AmericaCommandCenter", 16.0f, 34.5f, 16.0f, 90.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "SupW_AmericaCommandCenter", -5.0f, -3.0f, 15.0f, 60.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "SupW_AmericaCommandCenter", 51.0f, 10.0f, 12.0f, 45.0f, 0.56f, 0.62f, 1.00f, 0.0f, STEADY },
		{ "SupW_AmericaBarracks", 8.0f, -8.8f, 25.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "SupW_AmericaBarracks", 15.0f, -17.0f, 13.0f, 60.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "SupW_AmericaBarracks", -10.0f, 5.0f, 14.0f, 55.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "SupW_AmericaWarFactory", 52.0f, -31.0f, 17.0f, 90.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "SupW_AmericaWarFactory", 52.0f, 32.5f, 17.0f, 90.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "SupW_AmericaSupplyCenter", 36.8f, 38.9f, 25.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "SupW_AmericaSupplyCenter", -8.0f, 28.0f, 15.0f, 60.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "SupW_AmericaSupplyCenter", -8.0f, 4.0f, 15.0f, 60.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "SupW_AmericaSupplyCenter", 12.0f, -42.0f, 13.0f, 60.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "SupW_AmericaPowerPlant", -15.0f, -34.5f, 12.0f, 50.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "SupW_AmericaPowerPlant", -3.8f, 12.5f, 8.0f, 45.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "SupW_AmericaAirfield", 37.1f, 5.8f, 29.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "SupW_AmericaAirfield", -57.7f, 15.3f, 29.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "SupW_AmericaAirfield", -60.0f, 17.0f, 15.0f, 75.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "SupW_AmericaAirfield", -20.0f, 17.0f, 15.0f, 75.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "SupW_AmericaAirfield", 58.0f, -47.0f, 15.0f, 75.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "SupW_AmericaAirfield", 58.0f, -80.0f, 15.0f, 75.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "SupW_AmericaStrategyCenter", 32.0f, -3.5f, 26.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "SupW_AmericaStrategyCenter", 36.0f, 30.0f, 15.0f, 75.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "SupW_AmericaStrategyCenter", 15.0f, -58.0f, 12.0f, 50.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "SupW_AmericaSupplyDropZone", -29.0f, 28.0f, 12.0f, 45.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "SupW_AmericaPatriotBattery", 8.0f, -8.0f, 9.0f, 40.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "SupW_AmericaFireBase", -12.0f, 13.0f, 9.0f, 45.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "SupW_AmericaParticleCannonUplink", -7.3f, -26.4f, 25.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "SupW_AmericaParticleCannonUplink", 22.5f, -26.0f, 12.0f, 70.0f, 0.14f, 0.40f, 1.00f, 0.0f, STEADY },
		{ "SupW_AmericaParticleCannonUplink", 50.5f, 6.0f, 12.0f, 70.0f, 0.14f, 0.40f, 1.00f, 0.0f, STEADY },
		{ "SupW_AmericaParticleCannonUplink", -15.0f, -16.0f, 12.0f, 55.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "DF_FieldHospital", 28.8f, -7.5f, 23.2f, 90.0f, 0.70f, 0.59f, 0.39f, 5.0f, STEADY },
		{ "DF_FieldHospital", 3.0f, 12.0f, 15.0f, 60.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "DF_FieldHospital", 19.0f, -9.0f, 14.0f, 60.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "DF_FieldHospital", 14.0f, -26.0f, 13.0f, 60.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "DF_Tunnel", 35.0f, 0.0f, 11.0f, 55.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "DF_Tunnel", 12.0f, -30.0f, 10.0f, 45.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		// American base
		{ "AmericaCommandCenter", 25.1f, 16.4f, 37.5f, 95.0f, 0.56f, 0.62f, 1.00f, 5.0f, STEADY },
		{ "AmericaCommandCenter", 53.2f, -63.0f, 37.5f, 95.0f, 0.56f, 0.62f, 1.00f, 5.0f, STEADY },
		{ "AmericaCommandCenter", 18.0f, -29.0f, 13.0f, 85.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AmericaCommandCenter", 26.0f, 45.0f, 17.0f, 75.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AmericaCommandCenter", 4.0f, 3.0f, 64.0f, 45.0f, 0.56f, 0.62f, 1.00f, 0.0f, STEADY },
		{ "AmericaBarracks", 2.9f, -10.9f, 35.5f, 95.0f, 0.56f, 0.62f, 1.00f, 5.0f, STEADY },
		{ "AmericaBarracks", 50.1f, -40.6f, 35.5f, 95.0f, 0.56f, 0.62f, 1.00f, 5.0f, STEADY },
		{ "AmericaBarracks", 8.0f, -1.0f, 13.0f, 60.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AmericaBarracks", 47.0f, 28.0f, 13.0f, 60.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AmericaWarFactory", 17.0f, 5.2f, 36.5f, 95.0f, 0.56f, 0.62f, 1.00f, 5.0f, STEADY },
		{ "AmericaWarFactory", 50.4f, -56.9f, 36.5f, 95.0f, 0.56f, 0.62f, 1.00f, 5.0f, STEADY },
		{ "AmericaWarFactory", 53.0f, -32.0f, 16.0f, 90.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AmericaWarFactory", -2.0f, 30.0f, 18.0f, 75.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AmericaSupplyCenter", -5.0f, -33.7f, 35.5f, 95.0f, 0.56f, 0.62f, 1.00f, 5.0f, STEADY },
		{ "AmericaSupplyCenter", 41.0f, 27.2f, 35.5f, 95.0f, 0.56f, 0.62f, 1.00f, 5.0f, STEADY },
		{ "AmericaSupplyCenter", 0.0f, -14.0f, 17.0f, 70.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AmericaSupplyCenter", 0.0f, 30.0f, 17.0f, 70.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AmericaPowerPlant", -20.0f, -12.2f, 28.5f, 95.0f, 0.56f, 0.62f, 1.00f, 5.0f, STEADY },
		{ "AmericaPowerPlant", 17.0f, -16.0f, 16.0f, 50.0f, 0.56f, 0.62f, 1.00f, 0.0f, STEADY },
		{ "AmericaPowerPlant", 9.5f, 8.0f, 8.0f, 40.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AmericaAirfield", 52.0f, 33.2f, 38.0f, 95.0f, 0.56f, 0.62f, 1.00f, 5.0f, STEADY },
		{ "AmericaAirfield", 83.8f, 29.6f, 38.0f, 95.0f, 0.56f, 0.62f, 1.00f, 5.0f, STEADY },
		{ "AmericaAirfield", -82.9f, 35.9f, 38.0f, 95.0f, 0.56f, 0.62f, 1.00f, 5.0f, STEADY },
		{ "AmericaAirfield", -48.5f, 31.0f, 17.0f, 80.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AmericaAirfield", 17.5f, 31.0f, 17.0f, 80.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AmericaAirfield", 61.0f, 47.0f, 48.0f, 50.0f, 0.56f, 0.62f, 1.00f, 0.0f, STEADY },
		{ "AmericaStrategyCenter", 36.9f, -21.9f, 37.5f, 95.0f, 0.56f, 0.62f, 1.00f, 5.0f, STEADY },
		{ "AmericaStrategyCenter", -55.8f, -24.6f, 35.5f, 95.0f, 0.56f, 0.62f, 1.00f, 5.0f, STEADY },
		{ "AmericaStrategyCenter", -15.0f, -28.0f, 14.5f, 75.0f, 0.14f, 0.40f, 1.00f, 0.0f, STEADY },
		{ "AmericaStrategyCenter", 43.0f, 1.5f, 14.5f, 80.0f, 0.14f, 0.40f, 1.00f, 0.0f, STEADY },
		{ "AmericaSupplyDropZone", 0.0f, 0.0f, 15.0f, 70.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AmericaPatriotBattery", 5.0f, -8.0f, 12.0f, 45.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AmericaFireBase", -13.0f, 0.0f, 13.0f, 60.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		{ "AmericaParticleCannonUplink", 15.8f, 15.6f, 36.5f, 95.0f, 0.56f, 0.62f, 1.00f, 5.0f, STEADY },
		{ "AmericaParticleCannonUplink", -39.0f, -31.7f, 36.5f, 95.0f, 0.56f, 0.62f, 1.00f, 5.0f, STEADY },
		{ "AmericaParticleCannonUplink", -2.0f, -14.0f, 37.0f, 95.0f, 0.14f, 0.40f, 1.00f, 0.0f, STEADY },
		{ "AmericaParticleCannonUplink", 45.0f, 8.0f, 18.0f, 75.0f, 0.70f, 0.59f, 0.39f, 0.0f, STEADY },
		// Chinese base
		{ "ChinaCommandCenter", 50.5f, 56.4f, 23.2f, 95.0f, 1.00f, 0.84f, 0.56f, 5.0f, STEADY },
		{ "ChinaCommandCenter", 8.0f, 30.8f, 23.2f, 95.0f, 1.00f, 0.84f, 0.56f, 5.0f, STEADY },
		{ "ChinaCommandCenter", 48.0f, -19.8f, 23.2f, 95.0f, 1.00f, 0.84f, 0.56f, 5.0f, STEADY },
		{ "ChinaCommandCenter", 6.0f, -10.0f, 16.0f, 80.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "ChinaCommandCenter", -2.0f, 43.0f, 17.0f, 70.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "ChinaBarracks", 30.1f, 14.7f, 20.5f, 95.0f, 1.00f, 0.84f, 0.56f, 5.0f, STEADY },
		{ "ChinaBarracks", 30.1f, -34.0f, 18.6f, 95.0f, 1.00f, 0.84f, 0.56f, 5.0f, STEADY },
		{ "ChinaBarracks", 7.4f, -24.8f, 15.6f, 75.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "ChinaWarFactory", 51.2f, -3.0f, 25.2f, 95.0f, 1.00f, 0.84f, 0.56f, 5.0f, STEADY },
		{ "ChinaWarFactory", 51.5f, -54.4f, 25.2f, 95.0f, 1.00f, 0.84f, 0.56f, 5.0f, STEADY },
		{ "ChinaWarFactory", 51.5f, 55.4f, 25.2f, 95.0f, 1.00f, 0.84f, 0.56f, 5.0f, STEADY },
		{ "ChinaWarFactory", 15.0f, -27.0f, 18.0f, 85.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "ChinaWarFactory", 32.0f, 29.0f, 28.0f, 85.0f, 0.72f, 0.86f, 1.00f, 0.0f, STEADY },
		{ "ChinaSupplyCenter", 45.2f, 2.5f, 24.2f, 95.0f, 1.00f, 0.84f, 0.56f, 5.0f, STEADY },
		{ "ChinaSupplyCenter", 45.2f, -25.0f, 24.2f, 95.0f, 1.00f, 0.84f, 0.56f, 5.0f, STEADY },
		{ "ChinaSupplyCenter", 5.0f, -12.0f, 23.0f, 85.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "ChinaSupplyCenter", 33.0f, 25.0f, 34.0f, 80.0f, 0.72f, 0.86f, 1.00f, 0.0f, STEADY },
		{ "ChinaPowerPlant", 28.5f, -8.6f, 16.5f, 95.0f, 1.00f, 0.84f, 0.56f, 5.0f, STEADY },
		{ "ChinaPowerPlant", 3.3f, -29.8f, 16.5f, 95.0f, 1.00f, 0.84f, 0.56f, 5.0f, STEADY },
		{ "ChinaPowerPlant", 11.1f, -3.7f, 13.3f, 70.0f, 0.72f, 0.86f, 1.00f, 0.0f, STEADY },
		{ "ChinaPropagandaCenter", 21.1f, 0.0f, 24.0f, 100.0f, 1.00f, 0.45f, 0.30f, 0.0f, STEADY },
		{ "ChinaInternetCenter", 29.2f, -12.0f, 22.2f, 95.0f, 1.00f, 0.84f, 0.56f, 5.0f, STEADY },
		{ "ChinaInternetCenter", 29.2f, 13.0f, 22.2f, 95.0f, 1.00f, 0.84f, 0.56f, 5.0f, STEADY },
		{ "ChinaInternetCenter", 17.0f, -6.0f, 25.0f, 80.0f, 0.45f, 0.75f, 1.00f, 0.0f, STEADY },
		{ "ChinaAirfield", -49.5f, 23.0f, 17.0f, 62.0f, 0.72f, 0.86f, 1.00f, 0.0f, STEADY },
		{ "ChinaAirfield", -16.5f, 23.0f, 17.0f, 62.0f, 0.72f, 0.86f, 1.00f, 0.0f, STEADY },
		{ "ChinaAirfield", 16.5f, 23.0f, 17.0f, 62.0f, 0.72f, 0.86f, 1.00f, 0.0f, STEADY },
		{ "ChinaAirfield", 49.5f, 23.0f, 17.0f, 62.0f, 0.72f, 0.86f, 1.00f, 0.0f, STEADY },
		{ "ChinaAirfield", -42.0f, 33.0f, 47.0f, 60.0f, 0.45f, 0.75f, 1.00f, 0.0f, STEADY },
		{ "ChinaAirfield", 42.0f, 33.0f, 47.0f, 60.0f, 0.45f, 0.75f, 1.00f, 0.0f, STEADY },
		{ "ChinaAirfield", 0.0f, 28.0f, 53.0f, 62.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "ChinaAirfield", -88.0f, 23.0f, 30.0f, 60.0f, 0.72f, 0.86f, 1.00f, 0.0f, STEADY },
		{ "ChinaAirfield", 87.0f, 23.0f, 12.0f, 50.0f, 0.72f, 0.86f, 1.00f, 0.0f, STEADY },
		{ "ChinaNuclearMissileLauncher", 39.0f, 24.4f, 25.2f, 95.0f, 1.00f, 0.84f, 0.56f, 5.0f, STEADY },
		{ "ChinaNuclearMissileLauncher", 38.7f, -27.0f, 25.2f, 95.0f, 1.00f, 0.84f, 0.56f, 5.0f, STEADY },
		{ "ChinaNuclearMissileLauncher", -10.0f, -48.2f, 25.2f, 95.0f, 1.00f, 0.84f, 0.56f, 5.0f, STEADY },
		{ "ChinaNuclearMissileLauncher", 3.0f, -11.0f, 17.0f, 85.0f, 1.00f, 0.62f, 0.12f, 0.0f, STEADY },
		{ "ChinaSpeakerTower", 7.0f, -7.0f, 25.0f, 70.0f, 1.00f, 0.45f, 0.30f, 0.0f, STEADY },
		{ "ChinaBunker", 13.0f, 0.0f, 8.0f, 45.0f, 1.00f, 0.84f, 0.56f, 0.0f, STEADY },
		{ "Ukraine_DonationBin", 0.0f, -26.5f, 33.5f, 150.0f, 1.00f, 0.84f, 0.56f, 9.0f, STEADY },
		{ "Ukraine_DonationBin", 2.0f, 0.0f, 18.0f, 85.0f, 0.95f, 0.74f, 0.42f, 0.0f, STEADY },
		{ "Ukraine_DonationBin", 27.0f, 35.0f, 14.0f, 75.0f, 0.55f, 0.72f, 0.95f, 0.0f, STEADY },
		// power plant: lamp under the portal, windows of the control cabin, a cold one at the transformer
		{ "UkrainePowerPlant", 2.0f, -8.0f, 31.0f, 135.0f, 1.00f, 0.84f, 0.56f, 7.0f, STEADY },
		{ "UkrainePowerPlant", 36.0f, -30.0f, 10.0f, 60.0f, 0.95f, 0.66f, 0.34f, 3.0f, STEADY },
		{ "UkrainePowerPlant", 14.0f, 2.0f, 16.0f, 60.0f, 0.42f, 0.62f, 0.95f, 0.0f, STEADY },
		// launch site of the Flamingo (tools/ukrbase/flamingo.py): lamps on the poles by the blast wall, the command cabin, a red one on the mast
		{ "UA_Flamingo", -45.0f, -66.0f, 31.0f, 140.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "UA_Flamingo", -45.0f, 66.0f, 31.0f, 140.0f, 1.00f, 0.84f, 0.56f, 6.0f, STEADY },
		{ "UA_Flamingo", 48.0f, -34.0f, 14.0f, 80.0f, 0.95f, 0.66f, 0.34f, 3.0f, STEADY },
		{ "UA_Flamingo", 61.5f, 11.0f, 45.0f, 30.0f, 0.90f, 0.12f, 0.07f, 5.0f, BLINK },
		// the airfield
		{ "UA_AfPillbox", 0.0f, 0.0f, 22.0f, 95.0f, 0.90f, 0.42f, 0.18f, 4.0f, STEADY },
		{ "UA_AfHangar", 40.0f, 0.0f, 34.0f, 150.0f, 0.95f, 0.78f, 0.50f, 0.0f, STEADY },
		{ "UA_AfMedTower", 0.0f, 0.0f, 40.0f, 120.0f, 0.40f, 0.80f, 0.42f, 0.0f, STEADY },
		// the Ukrainian airfield: floodlights, cabin and mast of the tower, entrance of the tent, then bulbs along the runway
		{ "UkraineAirfield", 18.5f, 9.0f, 28.5f, 150.0f, 1.00f, 0.84f, 0.56f, 9.0f, STEADY },
		{ "UkraineAirfield", -83.0f, 8.0f, 28.5f, 150.0f, 1.00f, 0.84f, 0.56f, 9.0f, STEADY },
		{ "UkraineAirfield", 68.5f, 7.8f, 28.5f, 130.0f, 1.00f, 0.84f, 0.56f, 9.0f, STEADY },
		{ "UkraineAirfield", 58.0f, 34.0f, 30.0f, 60.0f, 0.60f, 0.85f, 0.60f, 0.0f, STEADY },
		{ "UkraineAirfield", 53.5f, 49.0f, 46.0f, 24.0f, 0.90f, 0.10f, 0.06f, 5.0f, BLINK },
		{ "UkraineAirfield", 35.0f, 18.0f, 9.0f, 45.0f, 0.95f, 0.70f, 0.38f, 3.0f, STEADY },
		{ "UkraineAirfield", -97.5f, -66.5f, 2.0f, 18.0f, 0.85f, 0.92f, 1.00f, 3.0f, STEADY },
		{ "UkraineAirfield", -57.5f, -66.5f, 2.0f, 18.0f, 0.85f, 0.92f, 1.00f, 3.0f, STEADY },
		{ "UkraineAirfield", -17.5f, -66.5f, 2.0f, 18.0f, 0.85f, 0.92f, 1.00f, 3.0f, STEADY },
		{ "UkraineAirfield", 22.5f, -66.5f, 2.0f, 18.0f, 0.85f, 0.92f, 1.00f, 3.0f, STEADY },
		{ "UkraineAirfield", 62.5f, -66.5f, 2.0f, 18.0f, 0.85f, 0.92f, 1.00f, 3.0f, STEADY },
		{ "UkraineAirfield", 102.5f, -66.5f, 2.0f, 18.0f, 0.85f, 0.92f, 1.00f, 3.0f, STEADY },
		{ "UkraineAirfield", -97.5f, 5.0f, 2.0f, 18.0f, 0.85f, 0.92f, 1.00f, 3.0f, STEADY },
		{ "UkraineAirfield", 82.5f, 5.0f, 2.0f, 18.0f, 0.85f, 0.92f, 1.00f, 3.0f, STEADY },
		{ "UkraineAirfield", 102.5f, 5.0f, 2.0f, 18.0f, 0.85f, 0.92f, 1.00f, 3.0f, STEADY },
		{ "GuardTower", 0.0f, 0.0f, 40.0f, 130.0f, 0.95f, 0.78f, 0.48f, 6.0f, STEADY },
	};

	/// lights that a power plant has only with its paid upgrade
	const Spec RODS[] =
	{
		{ "AirF_AmericaPowerPlant", -7.8f, -20.0f, 18.0f, 55.0f, 0.20f, 0.46f, 0.10f, 0.0f, STEADY },
		{ "AirF_AmericaPowerPlant", 3.3f, -24.0f, 8.0f, 45.0f, 0.20f, 0.46f, 0.10f, 0.0f, STEADY },
		{ "AirF_AmericaPowerPlant", 17.2f, -20.0f, 21.0f, 40.0f, 0.14f, 0.40f, 1.00f, 0.0f, STEADY },
		{ "SupW_AmericaPowerPlant", -4.2f, 11.0f, 49.8f, 85.0f, 0.72f, 0.58f, 0.28f, 9.0f, STEADY },
		{ "SupW_AmericaPowerPlant", 6.0f, -8.0f, 22.0f, 75.0f, 0.72f, 0.58f, 0.28f, 0.0f, STEADY },
		{ "SupW_AmericaPowerPlant", 12.2f, 18.8f, 16.0f, 40.0f, 0.14f, 0.40f, 1.00f, 0.0f, STEADY },
		{ "AmericaPowerPlant", -7.2f, 7.8f, 31.0f, 26.0f, 0.16f, 0.46f, 0.14f, 0.0f, STEADY },
		{ "AmericaPowerPlant", 3.5f, 7.8f, 28.5f, 24.0f, 0.16f, 0.46f, 0.14f, 0.0f, STEADY },
	};

	/// houses that have people in them
	const char *HOUSES[] = { "StanApartment02", "GermanTownHouse1", "AsianApartmentSingle01", "GermanTownHouse2", "StanApartment01", "AsianRetailStore01",
		"ConvienceStore", "AsianOffice01", "SovietBuilding", "GasStation", "FarmHouse", "RiverHouse01", "RiverHouse02",
		"UA_TwBlock5", "UA_TwBlockS", "UA_TwBlockHit", "UA_TwTower9", "UA_TwOldA", "UA_TwShop", "UA_TwFood", "UA_TwPharm", "UA_TwPost", "UA_TwHall", "UA_TwGas",
		"UA_TwHut", "UA_TwHutB", "UA_TwHutC", "UA_TwHutT", "UA_TwHutU" };

	struct Source
	{
		Coord3D pos;
		ObjectID owner;			///< INVALID_ID = a part of the map
		Real fwd, up;			///< headlights: before the vehicle
		Real radius, r, g, b, halo;
		Kind kind;
		Int base;				///< side whose base it stands in
		Bool moves, secret;		///< secret = shown only where the player sees right now
		UnsignedInt seed;
		const Bulb *bulb;		///< a signal bulb, else null
	};
	Bool s_bulbs = FALSE;		///< there are signal bulbs: collect by day too
	std::vector<Source> s_sources;
	UnsignedInt s_when = 0;

	const Spec *specOf( const char *name )
	{
		for (const Spec& s : SPECS)
			if (strcmp(s.name, name) == 0)
				return &s;
		return nullptr;
	}

	Bool isHouse( const char *name )
	{
		for (const char *h : HOUSES)
			if (strcmp(h, name) == 0)
				return TRUE;
		return FALSE;
	}

	/// What the tables say about a kind of thing. It is asked once a second for every thing on the map, so the names are
	/// compared only the first time (that comparing took 20 ms, a visible jerk every second).
	enum What { NOTHING, CRATE, SPEC, HOUSE, MACHINE };	///< MACHINE: any other building or vehicle
	std::unordered_map<const ThingTemplate *, What> s_what;
	struct MapLamp { const char *name; Coord3D at; Real angle; };	///< a copy, so nothing hangs when the map goes away
	std::vector<MapLamp> s_mapLamps;	///< lamps that are only a part of the map
	Bool s_mapRead = FALSE;

	What whatOf( const ThingTemplate *t )
	{
		const auto found = s_what.find(t);
		if (found != s_what.end())
			return found->second;
		const char *name = t->getName().str();
		What w = NOTHING;
		if (strncmp(name, "UA_Drop", 7) == 0 || strncmp(name, "UA_AfCrate", 10) == 0)
			w = CRATE;
		else if (specOf(name))
			w = SPEC;
		else if (isHouse(name))
			w = HOUSE;
		else if (t->isKindOf(KINDOF_STRUCTURE) || t->isKindOf(KINDOF_VEHICLE))
			w = MACHINE;
		s_what[t] = w;
		return w;
	}

	void put( const Spec& s, const Coord3D& at, Real angle, ObjectID owner, Bool secret )
	{
		Source q;
		const Real c = Cos(angle), n = Sin(angle);
		q.pos.x = at.x + s.fwd * c - s.left * n;
		q.pos.y = at.y + s.fwd * n + s.left * c;
		q.pos.z = at.z + s.up;
		q.owner = owner; q.fwd = q.up = 0.0f;
		q.radius = s.radius; q.r = s.r; q.g = s.g; q.b = s.b; q.halo = s.halo; q.kind = s.kind;
		q.base = UABlackout_baseAt(&q.pos);
		q.moves = FALSE; q.secret = secret; q.bulb = nullptr;
		q.seed = (UnsignedInt)(at.x * 7.0f) * 73856093u ^ (UnsignedInt)(at.y * 7.0f) * 19349663u;
		q.seed ^= q.seed >> 15;
		s_sources.push_back(q);
	}

	/// a thing may have several lamps: one line of the table for each
	void putAll( const char *name, const Coord3D& at, Real angle, ObjectID owner, Bool secret )
	{
		for (const Spec& s : SPECS)
			if (strcmp(s.name, name) == 0)
				put(s, at, angle, owner, secret);
	}

	void look()
	{
		s_sources.clear();
		s_bulbs = FALSE;
		// lamps and decorations that the game keeps as pictures, not as things: they are known only from the map
		std::vector<const Object *> buildings;
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->isKindOf(KINDOF_STRUCTURE) && !obj->isEffectivelyDead() && UAHud_sideOfObject(obj) != 0)
				buildings.push_back(obj);
		if (!s_mapRead)
		{
			s_mapRead = TRUE;
			for (MapObject *m = MapObject::getFirstMapObject(); m; m = m->getNext())
			{
				const ThingTemplate *t = m->getThingTemplate();
				const Spec *spec = t && (t->isKindOf(KINDOF_CLEARED_BY_BUILD) || t->isKindOf(KINDOF_PROP)) ? specOf(t->getName().str()) : nullptr;
				if (spec)
					s_mapLamps.push_back({ spec->name, *m->getLocation(), m->getAngle() });
			}
		}
		for (const MapLamp& m : s_mapLamps)
		{
			Coord3D at = m.at;
			// somebody has built over it
			Bool gone = FALSE;
			for (const Object *b : buildings)
			{
				const Real dx = b->getPosition()->x - at.x, dy = b->getPosition()->y - at.y, r = b->getGeometryInfo().getMajorRadius();
				if (dx * dx + dy * dy < r * r) { gone = TRUE; break; }
			}
			if (gone)
				continue;
			at.z += TheTerrainLogic->getGroundHeight(at.x, at.y);
			putAll(m.name, at, m.angle, INVALID_ID, FALSE);
		}

		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!obj->getTemplate())
				continue;
			const What what = whatOf(obj->getTemplate());
			if (what == NOTHING)
				continue;
			const char *name = obj->getTemplate()->getName().str();
			// a crate has no health: the game counts it as dead from the start
			if (what == CRATE)
			{
				put(CRATE_SPEC, *obj->getPosition(), 0.0f, obj->getID(), FALSE);
				const Spec beat = { name, 0.0f, 0.0f, CRATE_BULB.up, 0.0f, CRATE_BULB.r, CRATE_BULB.g, CRATE_BULB.b, CRATE_BULB.halo, BLINK };
				put(beat, *obj->getPosition(), 0.0f, obj->getID(), FALSE);
				s_sources.back().bulb = &CRATE_BULB;
				s_bulbs = TRUE;
				continue;
			}
			if (obj->isEffectivelyDead() || obj->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION))
				continue;
			const Int side = UAHud_sideOfObject(obj);
			if (what == SPEC)
			{
				const BulbSet *set = nullptr;
				for (const BulbSet& b : BULB_SETS)
					if (strcmp(name, b.name) == 0)
						set = &b;
				const Player *owner = obj->getControllingPlayer();
				if (set && set->starves && owner && !owner->getEnergy()->hasSufficientPower())
					continue;
				if (set)
					for (Int i = 0; i < set->count; ++i)
					{
						const Bulb& u = set->bulbs[i];
						const Spec one = { name, u.fwd, u.left, u.up, 0.0f, u.r, u.g, u.b, u.halo, BLINK };
						put(one, *obj->getPosition(), obj->getOrientation(), obj->getID(), TRUE);
						s_sources.back().bulb = &u;
						s_bulbs = TRUE;
					}
				putAll(name, *obj->getPosition(), obj->getOrientation(), obj->getID(), side != 0);
				const Drawable *shown = obj->getDrawable();
				if (shown && shown->getModelConditionFlags().test(MODELCONDITION_POWER_PLANT_UPGRADED))
					for (const Spec& s : RODS)
						if (strcmp(s.name, name) == 0)
							put(s, *obj->getPosition(), obj->getOrientation(), obj->getID(), side != 0);
				if (strcmp(name, EXPORT_NAME) == 0)
					for (const Bulb& u : EXPORT_BULBS)
					{
						const Spec one = { name, (u.fwd + HX) * HK, u.left * HK, u.up * HK, 0.0f, u.r, u.g, u.b, u.halo, BLINK };
						put(one, *obj->getPosition(), obj->getOrientation(), obj->getID(), TRUE);
						s_sources.back().bulb = &u;
						s_bulbs = TRUE;
					}
				continue;
			}
			const Real size = obj->getGeometryInfo().getMajorRadius();
			if (what == HOUSE)
			{
				// light falls out of the windows on two sides; some people sleep, some watch television
				const UnsignedInt h = obj->getID() * 2654435761u;
				const Bool tv = (h >> 13) % 9 == 0;
				Spec s = { name, size * 0.95f, size * 0.25f, 17.0f, size * 0.9f + 62.0f, tv ? 0.40f : 0.88f, tv ? 0.50f : 0.60f, tv ? 0.66f : 0.30f, 0.0f, WINDOW };
				if ((h >> 8) % 100 < 88)
					put(s, *obj->getPosition(), obj->getOrientation(), obj->getID(), FALSE);
				s.fwd = -s.fwd; s.left = -s.left; s.r = 0.84f; s.g = 0.56f; s.b = 0.27f;
				if ((h >> 18) % 100 < 72)
					put(s, *obj->getPosition(), obj->getOrientation(), obj->getID(), FALSE);
				continue;
			}
			if (side == 0)
				continue;
			if (obj->isKindOf(KINDOF_STRUCTURE))
			{
				if (size < 12.0f)
					continue;
				// buildings of the players: a lamp over the entrance
				const Bool shop = obj->isKindOf(KINDOF_FS_WARFACTORY) || obj->isKindOf(KINDOF_FS_AIRFIELD) || obj->isKindOf(KINDOF_FS_POWER);
				const Spec s = { name, size * 0.95f, 0.0f, 26.0f, size * 1.1f + 62.0f, 0.92f, shop ? 0.72f : 0.65f, shop ? 0.46f : 0.34f, 0.0f, STEADY };
				put(s, *obj->getPosition(), obj->getOrientation(), obj->getID(), TRUE);
			}
			else if (obj->isKindOf(KINDOF_VEHICLE) && !obj->isKindOf(KINDOF_AIRCRAFT) && !obj->isKindOf(KINDOF_DRONE))
			{
				const Spec s = { name, 0.0f, 0.0f, 8.0f, 52.0f, 0.70f, 0.60f, 0.40f, 0.0f, STEADY };
				put(s, *obj->getPosition(), 0.0f, obj->getID(), TRUE);
				s_sources.back().moves = TRUE;
				s_sources.back().fwd = size + 26.0f;
				s_sources.back().up = 9.0f;
			}
		}
	}
}

void UALights_forget()
{
	s_sources.clear();
	s_what.clear();
	s_mapLamps.clear();
	s_mapRead = FALSE;
	s_when = 0;
}

Int UALights_collect( Real night, UALight *out, Int most )
{
	// lamps go on when it is getting dark
	const Real power = min(1.0f, max(0.0f, (night - 0.25f) * 1.5f));
	const Bool day = power <= 0.0f;
	if (!TheTacticalView || !ThePlayerList || !ThePartitionManager || !TheTerrainLogic || !TheGameLogic)
		return 0;
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (s_when == 0 || frame + 1 < s_when || frame >= s_when + LOGICFRAMES_PER_SECOND)
	{
		if (frame + 1 < s_when)
			UALights_forget();	// another match
		s_when = frame + 1;
		look();
	}
	const Int me = ThePlayerList->getLocalPlayer()->getPlayerIndex(), w = TheDisplay->getWidth(), h = TheDisplay->getHeight();
	const Real t = (timeGetTime() % 3600000u) / 1000.0f;
	Int n = 0;
	for (const Source& s : s_sources)
	{
		if (n >= most)
			break;
		if (UABlackout_isDark(s.base) || (day && !s.bulb))
			continue;
		Coord3D at = s.pos;
		if (s.owner != INVALID_ID)
		{
			const Object *obj = TheGameLogic->findObjectByID(s.owner);
			if (!obj || (obj->isEffectivelyDead() && !obj->isKindOf(KINDOF_CRATE)))
				continue;
			if (obj->isDisabledByType(DISABLED_UNDERPOWERED))	// no power, no lamps; the grey of the building says the same
				continue;
			if (s.moves)
			{
				const Drawable *d = obj->getDrawable();
				if (!d || d->isDrawableEffectivelyHidden() || obj->getContainedBy())
					continue;
				const Coord3D *p = d->getPosition();
				const Real a = d->getOrientation();
				at.x = p->x + s.fwd * Cos(a); at.y = p->y + s.fwd * Sin(a); at.z = p->z + s.up;
				if (UABlackout_isDark(UABlackout_baseAt(&at)))
					continue;
			}
		}
		ICoord2D c;
		if (TheTacticalView->worldToScreenTriReturn(&at, &c) == View::WTS_INVALID || c.x < -w / 5 || c.x > w + w / 5 || c.y < -h / 5 || c.y > h + h / 3)
			continue;
		Coord3D ground = at;
		const CellShroudStatus seen = ThePartitionManager->getShroudStatusForPlayer(me, &ground);
		if (seen == CELLSHROUD_SHROUDED || (s.secret && seen != CELLSHROUD_CLEAR))
			continue;

		if (s.bulb)
		{
			const Real beat = t / s.bulb->every + 1.0f - s.bulb->phase, part = beat - floorf(beat);
			if (part >= s.bulb->share)
				continue;
			const Real p = Sin(part / s.bulb->share * PI) * (0.75f + 0.25f * power);
			UALight& o = out[n++];
			o.pos = at;
			o.radius = 0.0f;
			o.r = s.r * p; o.g = s.g * p; o.b = s.b * p;
			o.halo = s.halo;
			continue;
		}
		// not all at once: each at its own moment of the dusk, and none jumps to full light
		Real p = min(1.0f, max(0.0f, (night - 0.25f - 0.50f * (Real)(s.seed * 2654435761u >> 22) / 1023.0f) / 0.22f));
		p *= p * (3.0f - 2.0f * p);
		const Real shift = (Real)(s.seed % 1000u) * 0.0173f;
		if (s.kind == FIRE)
			p *= 0.91f + 0.05f * Sin(t * 5.1f + shift) + 0.04f * Sin(t * 8.7f + shift * 2.3f);
		else if (s.kind == BLINK)
		{
			const Real beat = t * 0.6f + shift, part = beat - floorf(beat);
			p *= part < 0.45f ? Sin(part / 0.45f * PI) : 0.0f;
		}
		else if (s.kind == WINDOW && s.b > s.r)
			p *= 0.90f + 0.10f * Sin(t * 1.3f + shift) * Sin(t * 3.1f + shift);
		else if (s.halo > 0.0f && s.owner == INVALID_ID && s.seed % 23u == 7u)
		{
			// a tired lamp: it shines quietly and winks for a moment every ten seconds or so
			const Real beat = t * 0.09f + shift, part = beat - floorf(beat);
			if (part > 0.94f)
				p *= Sin(part * 900.0f) > 0.1f ? 1.0f : 0.25f;
		}
		if (p <= 0.01f)
			continue;
		UALight& o = out[n++];
		o.pos = at;
		o.radius = s.radius;
		// the tone of all lamps: deep amber, as from an old bulb
		o.r = s.r * p; o.g = s.g * 0.87f * p; o.b = s.b * 0.58f * p;
		o.halo = s.halo;
	}
	return n;
}
