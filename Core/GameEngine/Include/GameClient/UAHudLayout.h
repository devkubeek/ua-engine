// Made by tools/front/hud.py: places on a 1920x1080 screen, the same numbers cut the metal. Do not edit by hand.
#pragma once

struct UAHudRect { Real x0, y0, x1, y1; };

static const UAHudRect UAR_ArtLeft = { 0.0f, 752.0f, 448.0f, 1080.0f };
static const UAHudRect UAR_ArtCentre = { 548.0f, 838.0f, 1372.0f, 1080.0f };
static const UAHudRect UAR_ArtRight = { 1564.0f, 790.0f, 1920.0f, 1080.0f };
static const UAHudRect UAR_ArtTop = { 508.0f, 0.0f, 1412.0f, 156.0f };
static const UAHudRect UAR_Radar = { 18.0f, 780.0f, 300.0f, 1062.0f };
static const UAHudRect UAR_Glyph = { 314.0f, 770.0f, 426.0f, 882.0f };
static const UAHudRect UAR_GlyphText = { 330.0f, 858.0f, 410.0f, 880.0f };
static const UAHudRect UAR_Night = { 314.0f, 890.0f, 426.0f, 936.0f };
static const UAHudRect UAR_Options = { 314.0f, 943.0f, 368.0f, 1000.0f };
static const UAHudRect UAR_Chat = { 372.0f, 943.0f, 426.0f, 1000.0f };
static const UAHudRect UAR_Beacon = { 314.0f, 1005.0f, 368.0f, 1062.0f };
static const UAHudRect UAR_Worker = { 372.0f, 1005.0f, 426.0f, 1062.0f };
static const UAHudRect UAR_Portrait = { 577.0f, 867.0f, 765.0f, 980.0f };
static const UAHudRect UAR_Name = { 577.0f, 957.0f, 765.0f, 980.0f };
static const UAHudRect UAR_Commands = { 782.0f, 864.0f, 1344.0f, 1021.0f };
static const UAHudRect UAR_Health = { 577.0f, 1034.0f, 1343.0f, 1067.0f };
static const UAHudRect UAR_Units = { 560.0f, 786.0f, 1364.0f, 834.0f };
static const UAHudRect UAR_Queue = { 1590.0f, 816.0f, 1904.0f, 914.0f };
static const UAHudRect UAR_Power = { 1590.0f, 922.0f, 1904.0f, 942.0f };
static const UAHudRect UAR_Money = { 1590.0f, 950.0f, 1838.0f, 1008.0f };
static const UAHudRect UAR_General = { 1846.0f, 948.0f, 1906.0f, 1010.0f };
static const UAHudRect UAR_Shop = { 1590.0f, 1017.0f, 1906.0f, 1071.0f };
static const UAHudRect UAR_ShopHalf = { 1590.0f, 1017.0f, 1756.0f, 1071.0f };
static const UAHudRect UAR_Staff = { 1762.0f, 1017.0f, 1906.0f, 1071.0f };
static const UAHudRect UAR_ScoreW = { 838.0f, 8.0f, 884.0f, 54.0f };
static const UAHudRect UAR_ScoreE = { 1036.0f, 8.0f, 1082.0f, 54.0f };
static const UAHudRect UAR_Clock = { 892.0f, 2.0f, 1028.0f, 62.0f };
static const UAHudRect UAR_Weather = { 886.0f, 67.0f, 1034.0f, 91.0f };
static const UAHudRect UAR_Lanes = { 620.0f, 92.0f, 1300.0f, 136.0f };
static const UAHudRect UAR_Upgrade[5] = {
	{ 576.0f, 987.0f, 608.0f, 1019.0f },
	{ 615.5f, 987.0f, 647.5f, 1019.0f },
	{ 655.0f, 987.0f, 687.0f, 1019.0f },
	{ 694.5f, 987.0f, 726.5f, 1019.0f },
	{ 734.0f, 987.0f, 766.0f, 1019.0f },
};
static const UAHudRect UAR_Cmd[14] = {
	{ 785.0f, 867.0f, 855.0f, 937.0f },
	{ 785.0f, 948.0f, 855.0f, 1018.0f },
	{ 866.0f, 867.0f, 936.0f, 937.0f },
	{ 866.0f, 948.0f, 936.0f, 1018.0f },
	{ 947.0f, 867.0f, 1017.0f, 937.0f },
	{ 947.0f, 948.0f, 1017.0f, 1018.0f },
	{ 1028.0f, 867.0f, 1098.0f, 937.0f },
	{ 1028.0f, 948.0f, 1098.0f, 1018.0f },
	{ 1109.0f, 867.0f, 1179.0f, 937.0f },
	{ 1109.0f, 948.0f, 1179.0f, 1018.0f },
	{ 1190.0f, 867.0f, 1260.0f, 937.0f },
	{ 1190.0f, 948.0f, 1260.0f, 1018.0f },
	{ 1271.0f, 867.0f, 1341.0f, 937.0f },
	{ 1271.0f, 948.0f, 1341.0f, 1018.0f },
};
static const UAHudRect UAR_Queue_[9] = {
	{ 1593.0f, 819.0f, 1685.0f, 911.0f },
	{ 1700.0f, 818.0f, 1743.0f, 861.0f },
	{ 1751.0f, 818.0f, 1794.0f, 861.0f },
	{ 1802.0f, 818.0f, 1845.0f, 861.0f },
	{ 1853.0f, 818.0f, 1896.0f, 861.0f },
	{ 1700.0f, 869.0f, 1743.0f, 912.0f },
	{ 1751.0f, 869.0f, 1794.0f, 912.0f },
	{ 1802.0f, 869.0f, 1845.0f, 912.0f },
	{ 1853.0f, 869.0f, 1896.0f, 912.0f },
};
static const UAHudRect UAR_West[3] = {
	{ 742.0f, 4.0f, 828.0f, 58.0f },
	{ 650.0f, 4.0f, 736.0f, 58.0f },
	{ 558.0f, 4.0f, 644.0f, 58.0f },
};
static const UAHudRect UAR_East[3] = {
	{ 1092.0f, 4.0f, 1178.0f, 58.0f },
	{ 1184.0f, 4.0f, 1270.0f, 58.0f },
	{ 1276.0f, 4.0f, 1362.0f, 58.0f },
};
