// Made by hud_art.py: places on a 1920x1080 screen. Do not edit by hand.
#pragma once

struct UAHudRect { Real x0, y0, x1, y1; };

static const UAHudRect UAR_ArtLeft = { 0.0f, 738.0f, 460.0f, 1080.0f };
static const UAHudRect UAR_ArtCentre = { 496.0f, 860.0f, 1424.0f, 1080.0f };
static const UAHudRect UAR_ArtRight = { 1544.0f, 794.0f, 1920.0f, 1080.0f };
static const UAHudRect UAR_ArtTop = { 484.0f, 0.0f, 1436.0f, 82.0f };
static const UAHudRect UAR_ArtShop = { 1556.0f, 286.0f, 1920.0f, 864.0f };
static const UAHudRect UAR_Radar = { 18.0f, 762.0f, 318.0f, 1062.0f };
static const UAHudRect UAR_Options = { 341.0f, 922.0f, 384.0f, 966.0f };
static const UAHudRect UAR_Chat = { 392.0f, 922.0f, 435.0f, 966.0f };
static const UAHudRect UAR_Beacon = { 341.0f, 976.0f, 384.0f, 1020.0f };
static const UAHudRect UAR_Worker = { 392.0f, 976.0f, 435.0f, 1020.0f };
static const UAHudRect UAR_Glyph = { 343.0f, 786.0f, 435.0f, 878.0f };
static const UAHudRect UAR_GlyphText = { 345.0f, 887.0f, 433.0f, 908.0f };
static const UAHudRect UAR_Portrait = { 526.0f, 884.0f, 690.0f, 1000.0f };
static const UAHudRect UAR_Name = { 526.0f, 1040.0f, 690.0f, 1060.0f };
static const UAHudRect UAR_Commands = { 710.0f, 880.0f, 1388.0f, 1016.0f };
static const UAHudRect UAR_Health = { 714.0f, 1034.0f, 1384.0f, 1058.0f };
static const UAHudRect UAR_Queue = { 1576.0f, 814.0f, 1904.0f, 900.0f };
static const UAHudRect UAR_Power = { 1580.0f, 914.0f, 1898.0f, 930.0f };
static const UAHudRect UAR_Money = { 1580.0f, 950.0f, 1818.0f, 998.0f };
static const UAHudRect UAR_General = { 1836.0f, 946.0f, 1900.0f, 1002.0f };
static const UAHudRect UAR_Shop = { 1580.0f, 1016.0f, 1900.0f, 1062.0f };
static const UAHudRect UAR_ScoreW = { 832.0f, 12.0f, 880.0f, 52.0f };
static const UAHudRect UAR_ScoreE = { 1040.0f, 12.0f, 1088.0f, 52.0f };
static const UAHudRect UAR_Clock = { 894.0f, 8.0f, 1026.0f, 62.0f };
static const UAHudRect UAR_ShopTitle = { 1592.0f, 306.0f, 1850.0f, 340.0f };
static const UAHudRect UAR_ShopClose = { 1864.0f, 306.0f, 1902.0f, 340.0f };
static const UAHudRect UAR_Upgrade[5] = {
	{ 526.0f, 1009.0f, 557.0f, 1032.0f },
	{ 559.2f, 1009.0f, 590.2f, 1032.0f },
	{ 592.4f, 1009.0f, 623.4f, 1032.0f },
	{ 625.6f, 1009.0f, 656.6f, 1032.0f },
	{ 658.8f, 1009.0f, 689.8f, 1032.0f },
};
static const UAHudRect UAR_Cmd[14] = {
	{ 714.0f, 884.0f, 802.0f, 943.0f },
	{ 714.0f, 952.0f, 802.0f, 1011.0f },
	{ 811.0f, 884.0f, 899.0f, 943.0f },
	{ 811.0f, 952.0f, 899.0f, 1011.0f },
	{ 908.0f, 884.0f, 996.0f, 943.0f },
	{ 908.0f, 952.0f, 996.0f, 1011.0f },
	{ 1005.0f, 884.0f, 1093.0f, 943.0f },
	{ 1005.0f, 952.0f, 1093.0f, 1011.0f },
	{ 1102.0f, 884.0f, 1190.0f, 943.0f },
	{ 1102.0f, 952.0f, 1190.0f, 1011.0f },
	{ 1199.0f, 884.0f, 1287.0f, 943.0f },
	{ 1199.0f, 952.0f, 1287.0f, 1011.0f },
	{ 1296.0f, 884.0f, 1384.0f, 943.0f },
	{ 1296.0f, 952.0f, 1384.0f, 1011.0f },
};
static const UAHudRect UAR_Queue_[9] = {
	{ 1580.0f, 818.0f, 1638.0f, 854.0f },
	{ 1645.0f, 818.0f, 1703.0f, 854.0f },
	{ 1710.0f, 818.0f, 1768.0f, 854.0f },
	{ 1775.0f, 818.0f, 1833.0f, 854.0f },
	{ 1840.0f, 818.0f, 1898.0f, 854.0f },
	{ 1580.0f, 860.0f, 1638.0f, 896.0f },
	{ 1645.0f, 860.0f, 1703.0f, 896.0f },
	{ 1710.0f, 860.0f, 1768.0f, 896.0f },
	{ 1775.0f, 860.0f, 1833.0f, 896.0f },
};
static const UAHudRect UAR_West[3] = {
	{ 729.0f, 9.0f, 823.0f, 55.0f },
	{ 629.0f, 9.0f, 723.0f, 55.0f },
	{ 529.0f, 9.0f, 623.0f, 55.0f },
};
static const UAHudRect UAR_East[3] = {
	{ 1097.0f, 9.0f, 1191.0f, 55.0f },
	{ 1197.0f, 9.0f, 1291.0f, 55.0f },
	{ 1297.0f, 9.0f, 1391.0f, 55.0f },
};
static const UAHudRect UAR_Item[8] = {
	{ 1584.0f, 386.0f, 1734.0f, 460.0f },
	{ 1746.0f, 386.0f, 1896.0f, 460.0f },
	{ 1584.0f, 500.0f, 1734.0f, 574.0f },
	{ 1746.0f, 500.0f, 1896.0f, 574.0f },
	{ 1584.0f, 614.0f, 1734.0f, 688.0f },
	{ 1746.0f, 614.0f, 1896.0f, 688.0f },
	{ 1584.0f, 728.0f, 1734.0f, 802.0f },
	{ 1746.0f, 728.0f, 1896.0f, 802.0f },
};
static const UAHudRect UAR_Price[8] = {
	{ 1584.0f, 466.0f, 1734.0f, 485.0f },
	{ 1746.0f, 466.0f, 1896.0f, 485.0f },
	{ 1584.0f, 580.0f, 1734.0f, 599.0f },
	{ 1746.0f, 580.0f, 1896.0f, 599.0f },
	{ 1584.0f, 694.0f, 1734.0f, 713.0f },
	{ 1746.0f, 694.0f, 1896.0f, 713.0f },
	{ 1584.0f, 808.0f, 1734.0f, 827.0f },
	{ 1746.0f, 808.0f, 1896.0f, 827.0f },
};
