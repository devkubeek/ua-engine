// UA build: puts the paint of a look (UASkin.h) on the finished textures of an army while they are read, so no second set of
// large files is needed. The textures are DXT1: only the two colours of each block of 4 x 4 pixels are changed, that is quick and
// keeps the light, the dirt and the lines. Steel, rubber, glass, lamps and white marks stay. tools/armory/paint.py is the first try of it.

#include "always.h"
#include "GameClient/UASkin.h"
#include "W3DDevice/GameClient/UAPaint.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "WW3D2/ddsfile.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/texture.h"

#include <math.h>
#include <string.h>
#include <vector>

namespace
{
	enum { UKRAINE, USA, NATO, ISRAEL, CHINA, RUSSIA, IRAN, KOREA };		// in the order of UASkin.cpp
	enum Old { GREEN, GREY, TAN, LAND, BOTH };		// what the machine is painted with now; LAND = green and all kinds of sand
	struct Sheet { const char *name; Int army; Old old; Real gain; };	// gain: how much lighter the old paint is taken, so that all machines of an army match
	const Sheet SHEETS[] =
	{
		{ "ua_leo2", UKRAINE, GREEN, 1.0f }, { "ua_t64bm", UKRAINE, GREEN, 1.15f }, { "ua_m1ua", UKRAINE, GREEN, 1.0f }, { "ua_bmp2", UKRAINE, GREEN, 1.2f }, { "ua_l200n", UKRAINE, GREEN, 1.1f }, { "ua_himars", UKRAINE, GREEN, 1.2f },
		{ "ua_pzh", UKRAINE, GREEN, 1.0f }, { "ua_bohdana", UKRAINE, GREEN, 1.2f }, { "ua_novator", UKRAINE, GREEN, 1.2f }, { "ua_shilka", UKRAINE, GREEN, 1.15f }, { "ua_gepard", UKRAINE, GREEN, 1.0f }, { "ua_iris", UKRAINE, GREEN, 1.2f },
		{ "ua_mtlb", UKRAINE, GREEN, 1.15f }, { "ua_kozak", UKRAINE, GREEN, 1.15f }, { "ua_trml", UKRAINE, GREEN, 1.2f }, { "ua_mi24", UKRAINE, GREEN, 1.1f }, { "ua_ugvgun", UKRAINE, GREEN, 1.15f }, { "ua_ugvflak", UKRAINE, GREEN, 1.15f },
		{ "ua_ugvmine", UKRAINE, GREEN, 1.1f }, { "ua_nightbmb", UKRAINE, GREEN, 1.1f }, { "ua_fpvdrone", UKRAINE, GREEN, 1.1f }, { "ua_drncargo", UKRAINE, GREEN, 1.1f },
		{ "ua_f16", UKRAINE, GREY, 1.0f }, { "ua_mig29", UKRAINE, GREY, 1.1f }, { "ua_mirage", UKRAINE, GREY, 1.05f }, { "ua_bayraktar", UKRAINE, GREY, 0.75f }, { "ua_scoutdrn", UKRAINE, GREY, 0.75f },
		{ "am_a10c", USA, GREY, 1.16f }, { "am_ac130j", USA, GREY, 1.09f }, { "am_ah64e", USA, LAND, 2.00f }, { "am_ampv", USA, TAN, 0.91f }, { "am_b21", USA, GREY, 0.93f },
		{ "am_b52j", USA, GREY, 1.04f }, { "am_c17a", USA, GREY, 0.82f }, { "am_ch47f", USA, LAND, 1.92f }, { "am_dozer", USA, TAN, 0.94f }, { "am_f15ex", USA, GREY, 1.14f },
		{ "am_f22", USA, GREY, 1.02f }, { "am_f35", USA, GREY, 1.52f }, { "am_fury", USA, GREY, 0.98f }, { "am_guardian", USA, TAN, 0.88f }, { "am_humvee", USA, TAN, 0.94f },
		{ "am_leonidas", USA, TAN, 0.88f }, { "am_m109a7", USA, TAN, 0.81f }, { "am_m1a2", USA, TAN, 0.81f }, { "am_m1e3", USA, TAN, 0.81f }, { "am_reaper", USA, GREY, 0.86f },
		{ "am_sentry", USA, TAN, 1.02f }, { "am_spydrone", USA, GREY, 0.81f }, { "am_typhon", USA, TAN, 0.85f }, { "am_wavecar", USA, TAN, 0.82f }, { "ua_humvee", USA, TAN, 1.19f },
		{ "ua_m1a2", USA, TAN, 0.70f },
		{ "nt_a400m", NATO, GREY, 1.04f }, { "nt_boxer", NATO, LAND, 1.39f }, { "nt_cv90", NATO, LAND, 1.32f }, { "nt_caesar", NATO, LAND, 1.39f }, { "nt_centauro", NATO, LAND, 1.35f },
		{ "nt_europuls", NATO, LAND, 1.35f }, { "nt_gripene", NATO, GREY, 1.00f }, { "nt_h145m", NATO, LAND, 1.47f }, { "nt_hornet", NATO, GREY, 1.52f }, { "nt_kodiak", NATO, LAND, 1.43f },
		{ "nt_leclerc", NATO, LAND, 1.32f }, { "nt_leo2a7", NATO, LAND, 1.32f }, { "nt_link", NATO, GREY, 1.00f }, { "nt_nh90", NATO, LAND, 1.52f }, { "nt_patria", NATO, LAND, 1.35f },
		{ "nt_rafale", NATO, GREY, 1.02f }, { "nt_rapid", NATO, LAND, 1.43f }, { "nt_skyranger", NATO, LAND, 1.39f }, { "nt_themis", NATO, LAND, 1.47f }, { "nt_tiger", NATO, LAND, 1.47f },
		{ "nt_tornado", NATO, GREY, 1.00f }, { "nt_typhoon", NATO, GREY, 1.00f }, { "nt_vector", NATO, GREY, 0.98f }, { "nt_wavecar", NATO, LAND, 1.43f },
		{ "il_alfa", ISRAEL, LAND, 1.22f }, { "il_barak", ISRAEL, LAND, 0.83f }, { "il_c130", ISRAEL, GREY, 0.91f }, { "il_d9", ISRAEL, LAND, 1.25f }, { "il_eitan", ISRAEL, LAND, 1.09f },
		{ "il_f15", ISRAEL, LAND, 0.85f }, { "il_f35", ISRAEL, GREY, 1.04f }, { "il_harop", ISRAEL, GREY, 0.76f }, { "il_hermes", ISRAEL, GREY, 0.72f }, { "il_jaguar", ISRAEL, LAND, 1.22f },
		{ "il_m113", ISRAEL, LAND, 1.11f }, { "il_machbet", ISRAEL, LAND, 1.14f }, { "il_merk2", ISRAEL, LAND, 1.02f }, { "il_merk3", ISRAEL, LAND, 1.02f }, { "il_merk4", ISRAEL, LAND, 1.00f },
		{ "il_namer", ISRAEL, LAND, 1.06f }, { "il_nemmera", ISRAEL, LAND, 1.02f }, { "il_puls", ISRAEL, LAND, 1.04f }, { "il_radar", ISRAEL, LAND, 1.16f }, { "il_roem", ISRAEL, LAND, 1.06f },
		{ "il_rooster", ISRAEL, LAND, 1.28f }, { "il_saraf", ISRAEL, LAND, 1.72f }, { "il_sufa", ISRAEL, LAND, 0.85f }, { "il_wavecar", ISRAEL, LAND, 1.16f }, { "il_yanshuf", ISRAEL, LAND, 1.67f },
		{ "cn_atgm", CHINA, LAND, 1.52f }, { "cn_blowfish", CHINA, GREY, 0.94f }, { "cn_df15", CHINA, LAND, 1.47f }, { "cn_df17", CHINA, LAND, 1.56f }, { "cn_dozer", CHINA, LAND, 1.56f },
		{ "cn_ew", CHINA, LAND, 1.52f }, { "cn_gj11", CHINA, GREY, 1.06f }, { "cn_h6k", CHINA, GREY, 0.82f }, { "cn_hj10", CHINA, LAND, 1.52f }, { "cn_hpm", CHINA, LAND, 1.47f },
		{ "cn_j10c", CHINA, GREY, 0.77f }, { "cn_j16", CHINA, GREY, 1.22f }, { "cn_j20a", CHINA, GREY, 1.28f }, { "cn_jiutian", CHINA, GREY, 0.77f }, { "cn_pcl181", CHINA, LAND, 1.52f },
		{ "cn_pgl625", CHINA, LAND, 1.43f }, { "cn_pgz95", CHINA, LAND, 1.52f }, { "cn_plz05a", CHINA, LAND, 1.47f }, { "cn_qn506", CHINA, LAND, 1.47f }, { "cn_robotwolf", CHINA, LAND, 1.43f },
		{ "cn_vn20", CHINA, LAND, 1.52f }, { "cn_wingloong", CHINA, GREY, 0.75f }, { "cn_y20", CHINA, GREY, 0.83f }, { "cn_z8l", CHINA, LAND, 1.52f }, { "cn_zbd04a", CHINA, LAND, 1.52f },
		{ "cn_zbl08", CHINA, LAND, 1.43f }, { "cn_zsl10", CHINA, LAND, 1.47f }, { "cn_ztz100", CHINA, LAND, 1.52f }, { "cn_ztz96a", CHINA, LAND, 1.47f }, { "cn_ztz96b", CHINA, LAND, 1.47f },
		{ "cn_ztz99a", CHINA, LAND, 1.43f },
		{ "rf_bmd4m", RUSSIA, LAND, 1.19f }, { "rf_bmot", RUSSIA, LAND, 1.22f }, { "rf_bmp2m", RUSSIA, LAND, 1.19f }, { "rf_btr82a", RUSSIA, LAND, 1.19f }, { "rf_imr3", RUSSIA, LAND, 1.28f },
		{ "rf_il76", RUSSIA, GREY, 0.83f }, { "rf_iskander", RUSSIA, LAND, 1.32f }, { "rf_ka52m", RUSSIA, BOTH, 1.67f }, { "rf_kamaz", RUSSIA, LAND, 1.52f }, { "rf_krasukha", RUSSIA, LAND, 1.25f },
		{ "rf_lancet", RUSSIA, GREY, 0.77f }, { "rf_mig35", RUSSIA, GREY, 0.91f }, { "rf_mstas", RUSSIA, LAND, 1.19f }, { "rf_orlan", RUSSIA, GREY, 0.76f }, { "rf_pantsir", RUSSIA, LAND, 1.25f },
		{ "rf_s400", RUSSIA, LAND, 1.39f }, { "rf_su24m", RUSSIA, GREY, 0.94f }, { "rf_su25", RUSSIA, LAND, 1.32f }, { "rf_su34", RUSSIA, GREY, 1.16f }, { "rf_su35s", RUSSIA, GREY, 1.19f },
		{ "rf_su57", RUSSIA, GREY, 1.11f }, { "rf_t72b3m", RUSSIA, LAND, 1.22f }, { "rf_t80bvm", RUSSIA, LAND, 1.22f }, { "rf_t90m", RUSSIA, LAND, 1.22f }, { "rf_tos1a", RUSSIA, LAND, 1.22f },
		{ "rf_tornadog", RUSSIA, LAND, 1.32f }, { "rf_tornados", RUSSIA, LAND, 1.35f }, { "rf_ural", RUSSIA, LAND, 1.32f }, { "rf_uran", RUSSIA, LAND, 1.72f }, { "rf_wavecar", RUSSIA, LAND, 1.22f },
		{ "rf_zoopark", RUSSIA, LAND, 1.19f },
		{ "in_ababil", IRAN, LAND, 0.75f }, { "in_bmp2", IRAN, LAND, 1.19f }, { "in_boragh", IRAN, LAND, 1.22f }, { "in_c130", IRAN, LAND, 1.09f }, { "in_dozer", IRAN, LAND, 1.28f },
		{ "in_fajr5", IRAN, LAND, 1.32f }, { "in_karrar", IRAN, LAND, 1.19f }, { "in_kheibar", IRAN, LAND, 1.25f }, { "in_khordad15", IRAN, LAND, 1.39f }, { "in_kowsar", IRAN, GREY, 0.96f },
		{ "in_mi17", IRAN, LAND, 1.16f }, { "in_mig29", IRAN, GREY, 0.94f }, { "in_mohajer", IRAN, LAND, 0.72f }, { "in_raad1", IRAN, LAND, 1.22f }, { "in_radar", IRAN, LAND, 1.25f },
		{ "in_safir74", IRAN, LAND, 1.19f }, { "in_shahedtruck", IRAN, LAND, 1.06f }, { "in_shilka", IRAN, LAND, 1.16f }, { "in_su25", IRAN, LAND, 1.06f }, { "in_t72s", IRAN, LAND, 1.19f },
		{ "in_truck", IRAN, LAND, 1.16f }, { "in_wavecar", IRAN, LAND, 1.19f },
		{ "kp_chonma", KOREA, LAND, 1.56f }, { "kp_hwasong", KOREA, LAND, 1.61f }, { "kp_il76", KOREA, LAND, 1.52f }, { "kp_kn25", KOREA, LAND, 1.56f }, { "kp_koksan", KOREA, LAND, 1.52f },
		{ "kp_m1991", KOREA, LAND, 1.56f }, { "kp_m1992", KOREA, LAND, 1.56f }, { "kp_m2010", KOREA, LAND, 1.52f }, { "kp_mi17", KOREA, LAND, 1.72f }, { "kp_mig29", KOREA, GREY, 0.88f },
		{ "kp_pt85", KOREA, LAND, 1.52f }, { "kp_saetbyol", KOREA, BOTH, 0.81f }, { "kp_songun", KOREA, LAND, 1.52f }, { "kp_truck", KOREA, LAND, 1.47f }, { "kp_vtt", KOREA, LAND, 1.52f },
		{ "kp_wavecar", KOREA, LAND, 1.52f }, { "kp_zpu", KOREA, LAND, 1.52f },
	};
	enum { SHEET_COUNT = sizeof(SHEETS) / sizeof(SHEETS[0]) };

	Real clamp01( Real x ) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }

	Real grain( Int x, Int y )
	{
		UnsignedInt n = (UnsignedInt)x * 374761393u + (UnsignedInt)y * 668265263u;
		n = (n ^ (n >> 13)) * 1274126177u;
		return ((n ^ (n >> 16)) & 0xffff) / 65535.0f;
	}
	Real cloud( Real x, Real y )
	{
		const Int i = (Int)x, j = (Int)y;
		Real u = x - i, v = y - j;
		u = u * u * (3.0f - 2.0f * u);
		v = v * v * (3.0f - 2.0f * v);
		return (grain(i, j) * (1.0f - u) + grain(i + 1, j) * u) * (1.0f - v) + (grain(i, j + 1) * (1.0f - u) + grain(i + 1, j + 1) * u) * v;
	}

	struct Dye
	{
		const UASkinPaint& paint;
		const Sheet& sheet;
		Real curve[256];
		Dye( const UASkinPaint& p, const Sheet& s ) : paint(p), sheet(s)
		{
			for (Int i = 0; i < 256; ++i)
				curve[i] = powf(clamp01(i / 255.0f * s.gain / 0.66f), p.power);
		}
		UnsignedShort turn( UnsignedShort c, Real keep ) const
		{
			Real r = ((c >> 11) & 31) / 31.0f, g = ((c >> 5) & 63) / 63.0f, b = (c & 31) / 31.0f;
			const Real light = 0.30f * r + 0.59f * g + 0.11f * b, top = max(0.001f, max(r, max(g, b)));
			// the white cross stays white; on a paint that is itself white the crews make it dark
			if (sheet.army == UKRAINE && sheet.old == GREEN && min(r, min(g, b)) > 0.59f && top - min(r, min(g, b)) < 0.095f)
			{
				const Bool snow = paint.tone[2][0] > 210 && paint.tone[2][2] > 210;
				return snow ? (UnsignedShort)((Int)(light * 0.27f * 31.0f + 0.5f) << 11 | (Int)(light * 0.30f * 63.0f + 0.5f) << 5 | (Int)(light * 0.24f * 31.0f + 0.5f)) : c;
			}
			Real mask;
			if (sheet.old == GREEN)
			{
				const Real green = clamp01(((g - b) / top - 0.06f) / 0.10f) * clamp01((g - r * 0.97f) / top / 0.04f + 0.5f) * clamp01((light - 0.06f) / 0.06f);
				const Real warm = (r - b) / top, brown = clamp01((warm - 0.12f) / 0.12f) * clamp01((0.55f - warm) / 0.12f) * clamp01((light - 0.22f) / 0.08f);
				mask = max(green, brown);
			}
			else
			{
				mask = 0.0f;
				if (sheet.old != GREY)
				{
					const Real warm = (r - b) / top;
					mask = clamp01((warm - 0.06f) / 0.06f) * clamp01((0.62f - warm) / 0.10f) * clamp01((light - 0.14f) / 0.07f);
					if (sheet.old != TAN)
						mask = max(mask, clamp01(((g - b) / top - 0.06f) / 0.10f) * clamp01((g - r * 0.97f) / top / 0.04f + 0.5f) * clamp01((light - 0.06f) / 0.06f));
				}
				if (sheet.old == GREY || sheet.old == BOTH)		// from grey to blue; what is warm is a mark or a lamp
					mask = max(mask, clamp01((b - r) / top / 0.05f + 1.0f) * clamp01((light - 0.09f) / 0.07f));
			}
			mask *= keep;
			if (mask <= 0.0f)
				return c;
			const Real t = curve[(Int)(light * 255.0f)];
			Real made[3];
			for (Int i = 0; i < 3; ++i)
			{
				const Real a = paint.tone[0][i] / 255.0f, m = paint.tone[1][i] / 255.0f, z = paint.tone[2][i] / 255.0f;
				made[i] = t < 0.22f ? a * t / 0.22f : t < 0.58f ? a + (m - a) * (t - 0.22f) / 0.36f : m + (z - m) * (t - 0.58f) / 0.42f;
			}
			r += (made[0] - r) * mask;
			g += (made[1] - g) * mask;
			b += (made[2] - b) * mask;
			return (UnsignedShort)((Int)(r * 31.0f + 0.5f) << 11 | (Int)(g * 63.0f + 0.5f) << 5 | (Int)(b * 31.0f + 0.5f));
		}
		/// one block: two colours and sixteen times two bits
		void block( unsigned char *d, Real u, Real v ) const
		{
			Real keep = 1.0f;
			if (paint.worn > 0.0f)
			{
				const Real spots = cloud(u * 64.0f, v * 64.0f) * 0.5f + cloud(u * 220.0f, v * 220.0f) * 0.3f + cloud(u * 512.0f, v * 512.0f) * 0.2f;
				keep = 1.0f - 0.85f * clamp01((spots - (1.0f - paint.worn) + 0.06f) / 0.07f);
			}
			UnsignedShort a = (UnsignedShort)(d[0] | d[1] << 8), b = (UnsignedShort)(d[2] | d[3] << 8);
			const Bool four = a > b;		// the order says whether the block has four colours or three and a hole
			a = turn(a, keep);
			b = turn(b, keep);
			if (four && a == b)
			{
				if (b > 0)
					--b;
				else
					++a;
			}
			if (four != (a > b) && a != b)
			{
				const UnsignedShort c = a;
				a = b;
				b = c;
				for (Int i = 4; i < 8; ++i)
					if (four)
						d[i] ^= 0x55;									// 0 and 1, 2 and 3 change places
					else
						d[i] ^= (unsigned char)(~(d[i] >> 1) & 0x55);	// only 0 and 1
			}
			d[0] = (unsigned char)a; d[1] = (unsigned char)(a >> 8);
			d[2] = (unsigned char)b; d[3] = (unsigned char)(b >> 8);
		}
	};

	/// "ua_leo2.tga" -> its place in the table, -1 = is not painted. "ua_leo2hd.tga", the large one for the screen of the armies, has the same place
	Int sheetOf( const char *name )
	{
		if (!name || name[0] == 0 || name[1] == 0 || name[2] != '_')
			return -1;
		for (Int i = 0; i < SHEET_COUNT; ++i)
		{
			const size_t n = strlen(SHEETS[i].name);
			if (_strnicmp(name, SHEETS[i].name, n) == 0 && (name[n] == '.' || (_strnicmp(name + n, "hd", 2) == 0 && name[n + 2] == '.')))
				return i;
		}
		return -1;
	}

	Int s_warm[UASKIN_ARMIES][UASKIN_COUNT] = { { 0 } };		// how far the table is ready for this look, 0 = nobody asked; one more than that
	void askWarm( Int army, Int look ) { if (army >= 0 && army < UASKIN_ARMIES && look > 0 && look < UASKIN_COUNT && !s_warm[army][look]) s_warm[army][look] = 1; }
}

TextureClass *uaPaintTexture( TextureClass *texture, Int look )
{
	const Int sheet = texture && look > 0 && look < UASKIN_COUNT ? sheetOf(texture->Get_Texture_Name()) : -1;
	if (sheet < 0 || !DX8Wrapper::Get_Current_Caps()->Support_DXTC())
		return nullptr;
	DDSFileClass file(texture->Get_Full_Path(), texture->Get_Reduction());
	if (!file.Is_Available() || file.Get_Format() != WW3D_FORMAT_DXT1 || !file.Load())
		return nullptr;
	const Int levels = file.Get_Mip_Level_Count();
	IDirect3DTexture8 *made = DX8Wrapper::_Create_DX8_Texture(file.Get_Width(0), file.Get_Height(0), WW3D_FORMAT_DXT1, (MipCountType)levels);
	if (!made)
		return nullptr;
	const Dye dye(UASkin_paint(SHEETS[sheet].army, look), SHEETS[sheet]);
	std::vector<unsigned char> row;
	for (Int level = 0; level < levels; ++level)
	{
		const Int across = max(1, (Int)(file.Get_Width(level) + 3) / 4), down = max(1, (Int)(file.Get_Height(level) + 3) / 4);
		const unsigned char *from = file.Get_Memory_Pointer(level);
		D3DLOCKED_RECT to;
		if (!from || FAILED(made->LockRect(level, &to, nullptr, 0)))
			continue;
		row.resize(across * 8);
		for (Int y = 0; y < down; ++y)
		{
			memcpy(&row[0], from + y * across * 8, across * 8);
			for (Int x = 0; x < across; ++x)
				dye.block(&row[x * 8], (x + 0.5f) / across, (y + 0.5f) / down);
			memcpy((unsigned char *)to.pBits + y * to.Pitch, &row[0], across * 8);
		}
		made->UnlockRect(level);
	}
	TextureClass *painted = NEW_REF(TextureClass, (made));
	made->Release();
	painted->Get_Filter().Set_Mag_Filter(texture->Get_Filter().Get_Mag_Filter());
	painted->Get_Filter().Set_Min_Filter(texture->Get_Filter().Get_Min_Filter());
	painted->Get_Filter().Set_Mip_Mapping(texture->Get_Filter().Get_Mip_Mapping());
	painted->Get_Filter().Set_U_Addr_Mode(texture->Get_Filter().Get_U_Addr_Mode());
	painted->Get_Filter().Set_V_Addr_Mode(texture->Get_Filter().Get_V_Addr_Mode());
	return painted;
}

Bool uaPaintable( const char *name ) { return sheetOf(name) >= 0; }

void uaPaintInit() { g_uaPaintWarm = askWarm; }

void uaPaintFrame()
{
	if (!W3DDisplay::m_assetManager)
		return;
	for (Int army = 0; army < UASKIN_ARMIES; ++army)
		for (Int look = 1; look < UASKIN_COUNT; ++look)
		{
			Int& next = s_warm[army][look];
			while (next > 0 && next <= SHEET_COUNT && SHEETS[next - 1].army != army)
				++next;
			if (next == 0 || next > SHEET_COUNT)
				continue;
			AsciiString name(SHEETS[next++ - 1].name);
			name.concat(".tga");
			if (TextureClass *plain = W3DDisplay::m_assetManager->Get_Texture(name.str()))
			{
				if (TextureClass *painted = W3DDisplay::m_assetManager->uaPainted(plain, look))
					painted->Release_Ref();		// it stays in the table of the textures
				plain->Release_Ref();
			}
			return;		// one a picture
		}
}
