// UA build: see UAMetal.h. Where the program or a picture is missing the models are drawn as before.

#include "W3DDevice/GameClient/UAMetal.h"

#include "Common/FileSystem.h"
#include "W3DDevice/GameClient/UALightShaders.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "WW3D2/dx8renderer.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/matinfo.h"
#include "WW3D2/mesh.h"
#include "WW3D2/Renderer.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/texture.h"
#include "WW3D2/vertmaterial.h"

#include <ctype.h>
#include <map>
#include <math.h>
#include <string>
#include <string.h>

namespace
{
	enum { SKY_WIDE = 128, BALL = 64, BALLS = 4 };
	DWORD s_program = 0;
	Bool s_refused = FALSE;
	IDirect3DTexture8 *s_sky = nullptr;
	Vector3 s_filled[4];						// the colours that the picture of the sky has now, and where up is in it
	UAMetalLight s_light;
	Matrix3D s_camera;
	std::map<std::string, TextureClass *> s_reliefs;		// by the plain name of the texture, null: it has none

	/// "#-2#ua_leohd.tga" is "ua_leohd.tga" in a paint. Empty: not a large texture
	std::string plainName( const char *name )
	{
		if (name && name[0] == '#')
		{
			name = strchr(name + 1, '#');
			if (name)
				++name;
		}
		const char *dot = name ? strrchr(name, '.') : nullptr;
		const Bool large = dot && dot - name > 2 && _strnicmp(dot - 2, "HD", 2) == 0, team = dot && dot - name > 4 && _strnicmp(dot - 4, "HDTm", 4) == 0;
		if (!large && !team)
			return std::string();
		std::string plain(name, dot);
		for (char& c : plain)
			c = (char)tolower((unsigned char)c);
		return plain;
	}

	TextureClass *reliefOf( const std::string& plain )
	{
		auto found = s_reliefs.find(plain);
		if (found != s_reliefs.end())
			return found->second;
		TextureClass *relief = nullptr;
		if (TheFileSystem->doesFileExist(("Art\\Textures\\" + plain + "nm.dds").c_str()))
			relief = W3DDisplay::m_assetManager->Get_Texture((plain + "nm.tga").c_str());
		s_reliefs[plain] = relief;
		return relief;
	}


	/// from the world into the space of the camera, turn only
	Vector3 turned( const Vector3& v )
	{
		Vector3 made;
		Matrix3D::Inverse_Rotate_Vector(s_camera, v, &made);
		return made;
	}

	/// what is round the machine as four balls side by side, see machine() in tools/gfx/shaders.py: the light on it, then what it mirrors, from
	/// blurred to sharp. Here from three colours; a hall brings its own picture
	Bool fillSky()
	{
		const Vector3 wanted[4] = { s_light.above, s_light.horizon, s_light.below, turned(Vector3(0.0f, 0.0f, 1.0f)) };
		if (s_sky && wanted[0] == s_filled[0] && wanted[1] == s_filled[1] && wanted[2] == s_filled[2] && (wanted[3] - s_filled[3]).Length2() < 1.0e-6f)
			return TRUE;
		if (!s_sky && (FAILED(DX8Wrapper::_Get_D3D_Device8()->CreateTexture(BALL * BALLS, BALL, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &s_sky)) || !s_sky))
			return FALSE;
		// from straight down to straight up, with a bright edge of the sky
		Vector3 row[SKY_WIDE];
		for (Int i = 0; i < SKY_WIDE; ++i)
		{
			const Real x = 2.0f * i / (SKY_WIDE - 1) - 1.0f, edge = (x - 0.03f) / 0.05f;
			row[i] = x > 0.0f ? wanted[1] + (wanted[0] - wanted[1]) * powf(min(1.0f, x * 1.5f), 0.6f) : wanted[2] * (1.0f + 0.5f * x);
			row[i] += wanted[1] * (0.35f * expf(-edge * edge));
		}
		DWORD line[BALLS][SKY_WIDE];
		for (Int k = 0; k < BALLS; ++k)
		{
			const Real wide = k == 1 ? 0.35f : k == 2 ? 0.18f : 0.012f;
			for (Int i = 0; i < SKY_WIDE; ++i)
			{
				Vector3 sum(0.0f, 0.0f, 0.0f);
				Real all = 0.0f;
				for (Int d = 0; d < SKY_WIDE; ++d)
				{
					const Real off = (d - i) / 64.0f / wide, w = expf(-0.5f * off * off);
					sum += row[d] * w;
					all += w;
				}
				sum *= 1.0f / all;
				if (k == 0)
				{
					const Real light = 1.0f + 0.22f * (2.0f * i / (SKY_WIDE - 1) - 1.0f);
					sum = Vector3(light, light, light);
				}
				DWORD color = 0xff;
				for (Int c = 0; c < 3; ++c)
					color = (color << 8) | (DWORD)(sqrtf(min(1.0f, max(0.0f, sum[c] / 4.0f))) * 255.0f + 0.5f);
				line[k][i] = color;
			}
		}
		D3DLOCKED_RECT lock;
		if (FAILED(s_sky->LockRect(0, &lock, nullptr, 0)))
			return FALSE;
		for (Int y = 0; y < BALL; ++y)
		{
			DWORD *to = (DWORD *)((BYTE *)lock.pBits + y * lock.Pitch);
			for (Int x = 0; x < BALL; ++x)
			{
				const Real u = ((x + 0.5f) / BALL - 0.5f) / 0.49f, v = ((y + 0.5f) / BALL - 0.5f) / 0.49f;
				const Real back = min(1.0f, 2.0f * (u * u + v * v) - 1.0f), k = sqrtf(max(0.0f, 2.0f * (1.0f - back)));
				const Real up = u * k * wanted[3].X + v * k * wanted[3].Y + back * wanted[3].Z;
				const Int at = min(SKY_WIDE - 1, max(0, (Int)((up * 0.5f + 0.5f) * (SKY_WIDE - 1) + 0.5f)));
				for (Int b = 0; b < BALLS; ++b)
					to[b * BALL + x] = line[b][at];
			}
		}
		s_sky->UnlockRect(0);
		for (Int c = 0; c < 4; ++c)
			s_filled[c] = wanted[c];
		return TRUE;
	}

	struct Kept { D3DTEXTURESTAGESTATETYPE state; DWORD value; };
	const Kept STAGE[] =
	{
		{ D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT3 }, { D3DTSS_TEXCOORDINDEX, 0 }, { D3DTSS_ADDRESSU, 0 }, { D3DTSS_ADDRESSV, 0 },
		{ D3DTSS_MINFILTER, D3DTEXF_LINEAR }, { D3DTSS_MAGFILTER, D3DTEXF_LINEAR }, { D3DTSS_MIPFILTER, D3DTEXF_LINEAR },
		{ D3DTSS_MAXANISOTROPY, 1 }, { D3DTSS_MIPMAPLODBIAS, 0 },
	};
	enum { STATES = sizeof(STAGE) / sizeof(STAGE[0]) };
	enum { MORE = 3 };							// stage 1 the relief, 2 the picture of the sky, 3 the map of the sun
	const float SHARPER = -0.5f;		// half a step towards the larger picture: the squares of the paint keep their edges
	const Kept COLOUR[] = { { D3DTSS_MINFILTER, D3DTEXF_ANISOTROPIC }, { D3DTSS_MAGFILTER, D3DTEXF_LINEAR }, { D3DTSS_MIPFILTER, D3DTEXF_LINEAR }, { D3DTSS_MAXANISOTROPY, 16 }, { D3DTSS_MIPMAPLODBIAS, 0 } };
	enum { COLOURS = sizeof(COLOUR) / sizeof(COLOUR[0]) };
	DWORD s_keptColour[COLOURS];
	DWORD s_kept[MORE][STATES];
	D3DMATRIX s_turns[MORE], s_toShade;
	IDirect3DBaseTexture8 *s_textures[MORE];
	DWORD s_even;

	/// the mesh is ready to be drawn as ever; what is changed here goes past the memory of the wrapper and is put back by after()
	Bool before( MeshClass *mesh, TextureBaseClass *texture, const Matrix3D& world )
	{
		const std::string plain = texture ? plainName(texture->Get_Texture_Name()) : std::string();
		TextureClass *relief = plain.empty() ? nullptr : reliefOf(plain);
		// a mesh that bends has its relief in one pose only: "<texture>LNm" is for the leaning one
		const Bool bends = mesh->Peek_Model()->Get_Flag(MeshGeometryClass::SKIN);
		Bool posed = FALSE;
		if (TextureClass *lean = relief && bends && s_light.posed ? reliefOf(plain + "l") : nullptr)
		{
			if (!lean->Is_Initialized())
				lean->Init();
			posed = lean->Is_Initialized();
			if (posed)
				relief = lean;
		}
		if (!relief || !relief->Is_Initialized() || !relief->Peek_D3D_Base_Texture() || !s_light.round_ && !fillSky())
			return FALSE;
		LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
		if (!s_program && FAILED(dev->CreatePixelShader(UALightShaders::Machine, &s_program)))
		{
			s_program = 0;
			s_refused = TRUE;
			uaMetalEnd();
			return FALSE;
		}
		Renderer::Apply_Render_State_Changes();

		dev->GetRenderState(D3DRS_NORMALIZENORMALS, &s_even);
		dev->SetRenderState(D3DRS_NORMALIZENORMALS, FALSE);		// their length says how much light comes to the place, see occlude() in UADiorama.cpp
		const D3DMATRIX plainTurn = { { { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 } } };
		for (Int i = 0; i < MORE; ++i)
		{
			const DWORD stage = i + 1;
			const D3DTRANSFORMSTATETYPE turn = (D3DTRANSFORMSTATETYPE)(D3DTS_TEXTURE0 + stage);
			s_textures[i] = nullptr;
			dev->GetTexture(stage, &s_textures[i]);
			dev->GetTransform(turn, &s_turns[i]);
			dev->SetTransform(turn, i == 2 ? &s_toShade : &plainTurn);
			for (Int k = 0; k < STATES; ++k)
			{
				dev->GetTextureStageState(stage, STAGE[k].state, &s_kept[i][k]);
				DWORD value = STAGE[k].value;
				if (STAGE[k].state == D3DTSS_TEXCOORDINDEX)
					value = i ? D3DTSS_TCI_CAMERASPACEPOSITION : D3DTSS_TCI_CAMERASPACENORMAL;
				else if (STAGE[k].state == D3DTSS_ADDRESSU || STAGE[k].state == D3DTSS_ADDRESSV)
					value = i ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP;
				else if (STAGE[k].state == D3DTSS_MIPFILTER && i)
					value = D3DTEXF_NONE;
				else if (i == 2 && (STAGE[k].state == D3DTSS_MINFILTER || STAGE[k].state == D3DTSS_MAGFILTER))
					value = D3DTEXF_POINT;
				if (i == 0)						// the relief is seen as slanting as the colour
				{
					if (STAGE[k].state == D3DTSS_MINFILTER)
						value = D3DTEXF_ANISOTROPIC;
					else if (STAGE[k].state == D3DTSS_MAXANISOTROPY)
						value = 16;
					else if (STAGE[k].state == D3DTSS_MIPMAPLODBIAS)
						value = *(const DWORD *)&SHARPER;
				}
				dev->SetTextureStageState(stage, STAGE[k].state, value);
			}
		}
		for (Int k = 0; k < COLOURS; ++k)
		{
			dev->GetTextureStageState(0, COLOUR[k].state, &s_keptColour[k]);
			dev->SetTextureStageState(0, COLOUR[k].state, COLOUR[k].state == D3DTSS_MIPMAPLODBIAS ? *(const DWORD *)&SHARPER : COLOUR[k].value);
		}
		dev->SetTexture(1, relief->Peek_D3D_Base_Texture());
		dev->SetTexture(2, s_light.round_ ? s_light.round_ : s_sky);
		dev->SetTexture(3, s_light.shade);

		// wheels turn: their relief would turn with the light baked into it
		const char *name = mesh->Get_Name();
		std::string part = name ? name : "";
		for (char& c : part)
			c = (char)tolower((unsigned char)c);
		const Bool flat = part.find("wheel") != std::string::npos || part.find("tire") != std::string::npos || (bends && !posed);
		// the colour of the player lies in the material of these meshes: the light takes it on, that is the same product
		Vector3 dye(1.0f, 1.0f, 1.0f);
		if (part.find("housecolor") != std::string::npos)
			if (MaterialInfoClass *material = mesh->Get_Material_Info())
			{
				if (material->Vertex_Material_Count() > 0 && material->Peek_Vertex_Material(0))
					material->Peek_Vertex_Material(0)->Get_Diffuse(&dye);
				REF_PTR_RELEASE(material);
			}
		float c[8][4] = {};
		Vector3 axis[3] = { world.Get_X_Vector(), world.Get_Y_Vector(), world.Get_Z_Vector() };
		for (Vector3& a : axis)
		{
			a.Normalize();				// a machine is made larger or smaller to fit the picture
			a = turned(a);
		}
		const Vector3 sun = turned(s_light.toSun), back = turned(s_light.toBack);
		for (Int r = 0; r < 3; ++r)
		{
			c[r][0] = axis[0][r];
			c[r][1] = axis[1][r];
			c[r][2] = axis[2][r];
			c[3][r] = sun[r];
			c[4][r] = s_light.sun[r] * dye[r];
			c[5][r] = back[r];
			c[6][r] = s_light.back[r] * dye[r];
			c[7][r] = s_light.ambient[r] * dye[r];
		}
		c[3][3] = flat ? 0.0f : 1.0f;
		c[4][3] = s_light.gloss * (flat ? s_light.round_ ? 0.75f : 0.4f : 1.0f);	// under the open sky the running faces of the wheels would look like chrome
		c[6][3] = world.Get_X_Vector().Length() * s_light.open_;		// a larger machine has shorter normals
		c[7][3] = s_light.sky;
		dev->SetPixelShaderConstant(0, c, 8);
		dev->SetPixelShader(s_program);
		return TRUE;
	}

	void after()
	{
		LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
		dev->SetPixelShader(0);
		dev->SetRenderState(D3DRS_NORMALIZENORMALS, s_even);
		for (Int k = 0; k < COLOURS; ++k)
			dev->SetTextureStageState(0, COLOUR[k].state, s_keptColour[k]);
		for (Int i = 0; i < MORE; ++i)
		{
			const DWORD stage = i + 1;
			dev->SetTransform((D3DTRANSFORMSTATETYPE)(D3DTS_TEXTURE0 + stage), &s_turns[i]);
			for (Int k = 0; k < STATES; ++k)
				dev->SetTextureStageState(stage, STAGE[k].state, s_kept[i][k]);
			dev->SetTexture(stage, s_textures[i]);
			if (s_textures[i])
				s_textures[i]->Release();
			s_textures[i] = nullptr;
		}
	}
}

void uaMetalBegin( const UAMetalLight& light, const Matrix3D& camera )
{
	if (s_refused || !W3DDisplay::m_assetManager)
		return;
	s_light = light;
	s_camera = camera;
	// from the space of the camera to the place on the map of the sun and the depth there
	s_toShade = D3DMATRIX();
	s_toShade.m[3][2] = -1.0f;
	if (light.shade)
	{
		const Vector3 place = camera.Get_Translation() - light.shadeFrom, axis[3] = { camera.Get_X_Vector(), camera.Get_Y_Vector(), camera.Get_Z_Vector() };
		for (Int r = 0; r < 4; ++r)
		{
			const Vector3& v = r < 3 ? axis[r] : place;
			s_toShade.m[r][0] = Vector3::Dot_Product(light.shadeRight, v) / light.shadeWide + (r == 3 ? 0.5f : 0.0f);
			s_toShade.m[r][1] = -Vector3::Dot_Product(light.shadeUp, v) / light.shadeWide + (r == 3 ? 0.5f : 0.0f);
			s_toShade.m[r][2] = Vector3::Dot_Product(light.shadeAway, v) / light.shadeDeep;
		}
	}
	g_uaBeforeMesh = before;
	g_uaAfterMesh = after;
}

void uaMetalEnd()
{
	g_uaBeforeMesh = nullptr;
}

Bool uaMetalWorn()
{
	for (const auto& r : s_reliefs)
		if (r.second && !s_refused)
			return TRUE;
	return FALSE;
}

Bool uaMetalReady( const char *texture )
{
	const std::string plain = plainName(texture);
	TextureClass *relief = plain.empty() || s_refused ? nullptr : reliefOf(plain);
	if (relief && !relief->Is_Initialized())
		relief->Init();
	return !relief || relief->Is_Initialized();
}

void uaMetalDrop( const std::function<Bool( const char *texture )>& worn )
{
	for (auto it = s_reliefs.begin(); it != s_reliefs.end();)
	{
		if (worn(it->first.c_str()))
		{
			++it;
			continue;
		}
		if (it->second)
		{
			it->second->Invalidate();
			it->second->Release_Ref();
		}
		it = s_reliefs.erase(it);
	}
}

void uaMetalRelease()
{
	uaMetalEnd();
	uaMetalDrop([]( const char * ) { return (Bool)FALSE; });
	if (s_sky)
		s_sky->Release();
	s_sky = nullptr;
	if (s_program && DX8Wrapper::_Get_D3D_Device8())
		DX8Wrapper::_Get_D3D_Device8()->DeletePixelShader(s_program);
	s_program = 0;
}
