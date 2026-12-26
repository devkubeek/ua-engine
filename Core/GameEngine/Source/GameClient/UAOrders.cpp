// UA build: the answer on the ground to an order to go, see UAOrders.h.
#include "PreRTS.h"

#include "GameClient/UAOrders.h"
#include "GameClient/UAStyle.h"
#include "GameLogic/TerrainLogic.h"

static UAOrder s_orders[UAORDERS_MOST];
static Int s_count = 0;

Bool UAOrders_on()
{
	return UAStyle_on();
}

Int UAOrders_list( const UAOrder **out )
{
	const UnsignedInt now = timeGetTime();
	Int left = 0;
	for (Int i = 0; i < s_count; ++i)
		if (now - s_orders[i].start < UAORDER_LIFE)
			s_orders[left++] = s_orders[i];
	s_count = left;
	*out = s_orders;
	return s_count;
}

void UAOrders_mark( const Coord3D &at, UAOrder::Kind kind )
{
	const UAOrder *orders;
	UAOrders_list(&orders);
	if (!TheTerrainLogic)
		return;
	if (s_count == UAORDERS_MOST)
	{
		for (Int i = 1; i < s_count; ++i)
			s_orders[i - 1] = s_orders[i];
		--s_count;
	}
	UAOrder &o = s_orders[s_count++];
	o.at = at;
	o.kind = kind;
	o.start = timeGetTime();
	const PathfindLayerEnum layer = TheTerrainLogic->getHighestLayerForDestination(&at);
	o.at.z = TheTerrainLogic->getLayerHeight(at.x, at.y, layer, &o.up);
	Real water;
	if (layer == LAYER_GROUND && TheTerrainLogic->isUnderwater(at.x, at.y, &water))
	{
		o.at.z = water;
		o.up.x = o.up.y = 0.0f;
		o.up.z = 1.0f;
	}
}
