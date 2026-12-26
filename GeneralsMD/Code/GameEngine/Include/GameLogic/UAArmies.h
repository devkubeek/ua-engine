// UA build: on the Rubizh map each side has its own armies. The West (first three seats) is blue,
// the East is red. Other maps and the standard game are not touched.
// Everything here is read from data that all players of a match share, so it cannot put them out of sync.
#pragma once

#include "Common/PlayerTemplate.h"
#include "GameNetwork/GameInfo.h"
#include "GameClient/UALang.h"

#include <string.h>

enum { UA_SIDE_NONE = -1, UA_SIDE_WEST = 0, UA_SIDE_EAST = 1, UA_SIDE_SEATS = 3 };

struct UAArmy
{
	const char *side;			///< PlayerTemplate Side
	Int camp;					///< UA_SIDE_WEST or UA_SIDE_EAST
	const WideChar *label;		///< shown in the lobby instead of the text of the side, or null
};

inline const UAArmy *UAArmies_find( const PlayerTemplate *army )
{
	static const UAArmy s_armies[] =
	{
		{ "America",					UA_SIDE_WEST, nullptr },
		{ "AmericaAirForceGeneral",		UA_SIDE_WEST, UA_T(L"\u041d\u0410\u0422\u041e", L"NATO") },	// NATO
		{ "GLAToxinGeneral",			UA_SIDE_WEST, nullptr },	// Ukraine
		{ "AmericaSuperWeaponGeneral",	UA_SIDE_WEST, nullptr },	// Israel
		{ "China",						UA_SIDE_EAST, nullptr },
		{ "ChinaNukeGeneral",			UA_SIDE_EAST, nullptr },	// North Korea
		{ "ChinaTankGeneral",			UA_SIDE_EAST, nullptr },	// Russia
		{ "GLADemolitionGeneral",		UA_SIDE_EAST, UA_T(L"\u0406\u0440\u0430\u043d", L"Iran") },	// Iran
	};
	if (army)
		for (size_t i = 0; i < sizeof(s_armies) / sizeof(s_armies[0]); ++i)
			if (army->getSide().compareNoCase(s_armies[i].side) == 0)
				return &s_armies[i];
	return nullptr;
}

inline Bool UAArmies_onMap( AsciiString map )
{
	map.toLower();
	return strstr(map.str(), "ua rubizh 2") != nullptr;
}

/// the side of a slot by its seat; before the seat is known by its team
inline Int UAArmies_sideOfSlot( const GameSlot *slot )
{
	if (!slot)
		return UA_SIDE_NONE;
	const Int seat = slot->getStartPos();
	if (seat >= 0)
		return seat < UA_SIDE_SEATS ? UA_SIDE_WEST : UA_SIDE_EAST;
	const Int team = slot->getTeamNumber();
	return team == 0 ? UA_SIDE_WEST : team == 1 ? UA_SIDE_EAST : UA_SIDE_NONE;
}

/// may a player of this side play this army; UA_SIDE_NONE takes any army of the two sides
inline Bool UAArmies_allowed( const PlayerTemplate *army, Int side )
{
	const UAArmy *found = UAArmies_find(army);
	return found && (side == UA_SIDE_NONE || found->camp == side);
}

/// the colour of a seat: three shades of blue for the West, three of red for the East
inline void UAArmies_seatColor( Int seat, Int *color, Int *night )
{
	static const UnsignedInt s_day[2 * UA_SIDE_SEATS] =
		{ 0xFF2458E8, 0xFF1EC4EC, 0xFFB8E6FF, 0xFFF4291C, 0xFFFF9A1A, 0xFFB4003C };
	static const UnsignedInt s_night[2 * UA_SIDE_SEATS] =
		{ 0xFF193DA2, 0xFF1589A5, 0xFF81A1B3, 0xFFAB1D14, 0xFFB36C12, 0xFF7E002A };
	const Int i = seat >= 0 && seat < 2 * UA_SIDE_SEATS ? seat : 0;
	*color = (Int)s_day[i];
	if (night)
		*night = (Int)s_night[i];
}
