// Made by hud_art.py: places on a 1920x1080 screen. Do not edit by hand.
#pragma once

struct UAHudRect { Real x0, y0, x1, y1; };

static const UAHudRect UAR_ArtLeft = { 0.0f, 738.0f, 460.0f, 1080.0f };
static const UAHudRect UAR_ArtCentre = { 572.0f, 846.0f, 1348.0f, 1080.0f };
static const UAHudRect UAR_ArtRight = { 1544.0f, 776.0f, 1920.0f, 1080.0f };
static const UAHudRect UAR_ArtTop = { 484.0f, 0.0f, 1436.0f, 82.0f };
static const UAHudRect UAR_ArtShop = { 1536.0f, 530.0f, 1920.0f, 850.0f };
static const UAHudRect UAR_Radar = { 18.0f, 762.0f, 318.0f, 1062.0f };
static const UAHudRect UAR_Options = { 341.0f, 960.0f, 384.0f, 1003.0f };
static const UAHudRect UAR_Chat = { 392.0f, 960.0f, 435.0f, 1003.0f };
static const UAHudRect UAR_Beacon = { 341.0f, 1012.0f, 384.0f, 1055.0f };
static const UAHudRect UAR_Worker = { 392.0f, 1012.0f, 435.0f, 1055.0f };
static const UAHudRect UAR_Glyph = { 349.0f, 783.0f, 429.0f, 863.0f };
static const UAHudRect UAR_GlyphText = { 345.0f, 872.0f, 433.0f, 890.0f };
static const UAHudRect UAR_Night = { 362.0f, 898.0f, 416.0f, 952.0f };
static const UAHudRect UAR_Portrait = { 602.0f, 868.0f, 740.0f, 1006.0f };
static const UAHudRect UAR_Name = { 602.0f, 1045.0f, 740.0f, 1063.0f };
static const UAHudRect UAR_Commands = { 760.0f, 864.0f, 1317.0f, 1022.0f };
static const UAHudRect UAR_Health = { 764.0f, 1038.0f, 1312.6f, 1061.0f };
static const UAHudRect UAR_Queue = { 1586.0f, 796.0f, 1904.0f, 906.0f };
static const UAHudRect UAR_Power = { 1580.0f, 918.0f, 1898.0f, 933.0f };
static const UAHudRect UAR_Money = { 1580.0f, 952.0f, 1818.0f, 998.0f };
static const UAHudRect UAR_General = { 1840.0f, 946.0f, 1898.0f, 1004.0f };
static const UAHudRect UAR_Shop = { 1580.0f, 1016.0f, 1900.0f, 1062.0f };
static const UAHudRect UAR_ScoreW = { 832.0f, 12.0f, 880.0f, 52.0f };
static const UAHudRect UAR_ScoreE = { 1040.0f, 12.0f, 1088.0f, 52.0f };
static const UAHudRect UAR_Clock = { 894.0f, 8.0f, 1026.0f, 62.0f };
static const UAHudRect UAR_ShopTitle = { 1572.0f, 550.0f, 1850.0f, 582.0f };
static const UAHudRect UAR_ShopClose = { 1866.0f, 550.0f, 1900.0f, 582.0f };
static const UAHudRect UAR_Upgrade[5] = {
	{ 602.0f, 1013.0f, 627.2f, 1038.2f },
	{ 630.2f, 1013.0f, 655.4f, 1038.2f },
	{ 658.4f, 1013.0f, 683.6f, 1038.2f },
	{ 686.6f, 1013.0f, 711.8f, 1038.2f },
	{ 714.8f, 1013.0f, 740.0f, 1038.2f },
};
static const UAHudRect UAR_Cmd[14] = {
	{ 764.0f, 868.0f, 835.0f, 939.0f },
	{ 764.0f, 947.0f, 835.0f, 1018.0f },
	{ 843.6f, 868.0f, 914.6f, 939.0f },
	{ 843.6f, 947.0f, 914.6f, 1018.0f },
	{ 923.2f, 868.0f, 994.2f, 939.0f },
	{ 923.2f, 947.0f, 994.2f, 1018.0f },
	{ 1002.8f, 868.0f, 1073.8f, 939.0f },
	{ 1002.8f, 947.0f, 1073.8f, 1018.0f },
	{ 1082.4f, 868.0f, 1153.4f, 939.0f },
	{ 1082.4f, 947.0f, 1153.4f, 1018.0f },
	{ 1162.0f, 868.0f, 1233.0f, 939.0f },
	{ 1162.0f, 947.0f, 1233.0f, 1018.0f },
	{ 1241.6f, 868.0f, 1312.6f, 939.0f },
	{ 1241.6f, 947.0f, 1312.6f, 1018.0f },
};
static const UAHudRect UAR_Queue_[9] = {
	{ 1590.0f, 800.0f, 1692.0f, 902.0f },
	{ 1702.0f, 801.5f, 1748.0f, 847.5f },
	{ 1752.5f, 801.5f, 1798.5f, 847.5f },
	{ 1803.0f, 801.5f, 1849.0f, 847.5f },
	{ 1853.5f, 801.5f, 1899.5f, 847.5f },
	{ 1702.0f, 854.5f, 1748.0f, 900.5f },
	{ 1752.5f, 854.5f, 1798.5f, 900.5f },
	{ 1803.0f, 854.5f, 1849.0f, 900.5f },
	{ 1853.5f, 854.5f, 1899.5f, 900.5f },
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
	{ 1564.0f, 616.0f, 1640.0f, 692.0f },
	{ 1650.0f, 616.0f, 1726.0f, 692.0f },
	{ 1736.0f, 616.0f, 1812.0f, 692.0f },
	{ 1822.0f, 616.0f, 1898.0f, 692.0f },
	{ 1564.0f, 726.0f, 1640.0f, 802.0f },
	{ 1650.0f, 726.0f, 1726.0f, 802.0f },
	{ 1736.0f, 726.0f, 1812.0f, 802.0f },
	{ 1822.0f, 726.0f, 1898.0f, 802.0f },
};
static const UAHudRect UAR_Price[8] = {
	{ 1564.0f, 698.0f, 1640.0f, 715.0f },
	{ 1650.0f, 698.0f, 1726.0f, 715.0f },
	{ 1736.0f, 698.0f, 1812.0f, 715.0f },
	{ 1822.0f, 698.0f, 1898.0f, 715.0f },
	{ 1564.0f, 808.0f, 1640.0f, 825.0f },
	{ 1650.0f, 808.0f, 1726.0f, 825.0f },
	{ 1736.0f, 808.0f, 1812.0f, 825.0f },
	{ 1822.0f, 808.0f, 1898.0f, 825.0f },
};
