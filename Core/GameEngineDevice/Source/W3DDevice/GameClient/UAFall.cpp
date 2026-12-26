// UA build: the headquarters falls, and everybody sees it.
//
// For the rules the building is gone in the moment it has no health left. Here a picture of it stays: the camera flies there, more
// and more explodes, then it breaks down into its own dust. It is a model in the scene and not an object of the match, so nothing
// can be different for the players of a network match.

#include "W3DDevice/GameClient/UAFall.h"

#include "GameClient/FXList.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAMoment.h"
#include "GameClient/View.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/GameClient/W3DView.h"
#include "WW3D2/rendobj.h"

#include <math.h>

namespace
{
	const char *const MODEL = "UA_RzHQ_D";
	const Real BREAKS = 1.9f, LIES = 4.6f;			///< seconds: it begins to go down, it is down

	struct Place { Bool known; Matrix3D at; Real high, wide; };
	Place s_place[2];							// West, East
	UnsignedInt s_looked = 0;
	RenderObjClass *s_model = nullptr;
	Bool s_runs = FALSE;
	Int s_next = 0;

	/// what goes off, when and where: parts of the width and of the height
	struct Blow { Real second, x, y, z; const char *system; const char *effect; };
	const Blow BLOWS[] =
	{
		// the camera comes while it still stands; the photo of the battle is taken at 1.08 s, so nothing great before
		{ 0.05f, 0.30f, -0.18f, 0.55f, "", "FX_StructureTinyDeath" },
		{ 0.70f, -0.32f, 0.22f, 0.35f, "", "FX_StructureTinyDeath" },
		{ 1.15f, 0.0f, 0.0f, 0.4f, "StructureTransitionLargeExplosion", "FX_StructureMediumDeath" },
		{ 1.55f, 0.08f, 0.30f, 0.70f, "StructureTransitionLargeExplosion", "FX_StructureMediumDeath" },
		{ 1.95f, -0.12f, -0.34f, 0.25f, "", "FX_StructureTinyDeath" },
		{ 2.30f, 0.36f, 0.12f, 0.20f, "", "FX_StructureTinyDeath" },
		{ 2.95f, 0.10f, -0.15f, 0.10f, "StructureTransitionLargeShockwave", "FX_StructureSmallDeath" },
		{ 3.45f, -0.20f, 0.30f, 0.05f, "", "FX_StructureTinyDeath" },
	};

	void forget()
	{
		if (s_model)
		{
			if (W3DDisplay::m_3DScene)
				W3DDisplay::m_3DScene->Remove_Render_Object(s_model);
			REF_PTR_RELEASE(s_model);
		}
		s_runs = FALSE;
		s_next = 0;
	}

	/// both stand from the first second of a match to its end, so to look now and then is enough
	void look()
	{
		static const char *const NAME[2] = { "RzHQW", "RzHQE" };
		const UnsignedInt now = TheGameLogic->getFrame();
		if (now < s_looked)
			s_place[0].known = s_place[1].known = FALSE;		// another match
		else if (now - s_looked < LOGICFRAMES_PER_SECOND && s_looked != 0)
			return;
		s_looked = now;
		for (Int i = 0; i < 2; ++i)
		{
			const Object *obj = s_place[i].known || !TheScriptEngine ? nullptr : TheScriptEngine->getUnitNamed(AsciiString(NAME[i]));
			const Drawable *shown = obj ? obj->getDrawable() : nullptr;
			if (!shown)
				continue;
			s_place[i].at = *shown->getTransformMatrix();
			s_place[i].high = max(20.0f, obj->getGeometryInfo().getMaxHeightAbovePosition());
			s_place[i].wide = max(20.0f, obj->getGeometryInfo().getMajorRadius());
			s_place[i].known = TRUE;
		}
	}

	/// The match is decided: the picture shows the ground round the place without the fog of war. The match itself knows nothing of it
	void lift( const Coord3D& at )
	{
		const Real REACH = 900.0f;
		Int x0, y0, x1, y1;
		ThePartitionManager->worldToCell(at.x - REACH, at.y - REACH, &x0, &y0);
		ThePartitionManager->worldToCell(at.x + REACH, at.y + REACH, &x1, &y1);
		x0 = max(0, x0); y0 = max(0, y0);
		x1 = min(ThePartitionManager->getCellCountX() - 1, x1); y1 = min(ThePartitionManager->getCellCountY() - 1, y1);
		for (Int y = y0; y <= y1; ++y)
			for (Int x = x0; x <= x1; ++x)
				TheDisplay->setShroudLevel(x, y, CELLSHROUD_CLEAR);
	}

	void begin( const Place& p )
	{
		forget();
		s_runs = TRUE;
		Coord3D at;
		at.set(p.at.Get_X_Translation(), p.at.Get_Y_Translation(), p.at.Get_Z_Translation());
		lift(at);
		if (W3DDisplay::m_assetManager && W3DDisplay::m_3DScene)
		{
			s_model = W3DDisplay::m_assetManager->Create_Render_Obj(MODEL, 1.0f, 0);
			if (s_model)
			{
				s_model->Set_Transform(p.at);
				W3DDisplay::m_3DScene->Add_Render_Object(s_model);
			}
		}
		if (TheTacticalView)
		{
			TheTacticalView->lockUserControlUntilFrame(TheGameLogic->getFrame() + 3600 * LOGICFRAMES_PER_SECOND);
			at.y += p.high * 0.7f;			// its top is seen too
			TheTacticalView->moveCameraTo(&at, 1000, 0, FALSE, 0.3f, 0.6f);
			// always the same distance in the end: who had looked from near stood inside the building. From there it goes back at once
			const Real whole = static_cast<W3DView *>(TheTacticalView)->uaWholeZoom(at.x, at.y), near_ = whole * 0.52f;
			TheTacticalView->zoomCamera(near_, TheTacticalView->getZoom() < near_ ? 900 : 3000, 0.2f, 0.5f);
		}
	}
}

void uaMoveFall()
{
	if (!TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame() || !UAHud_on())
	{
		if (s_runs)
			forget();
		return;
	}
	look();
	Real t = 0.0f;
	Int loser = 0;
	if (!UAMoment_falls(&t, &loser))
	{
		if (s_runs)
		{
			forget();
			if (TheTacticalView)
				TheTacticalView->lockUserControlUntilFrame(0);
		}
		return;
	}
	const Place& p = s_place[loser == 2 ? 1 : 0];
	if (!p.known)
		return;
	if (!s_runs)
		begin(p);

	const Vector3 base = p.at.Get_Translation();
	for (; s_next < (Int)ARRAY_SIZE(BLOWS) && t >= BLOWS[s_next].second; ++s_next)
	{
		const Blow& b = BLOWS[s_next];
		Coord3D at;
		at.set(base.X + b.x * p.wide * 1.4f, base.Y + b.y * p.wide * 1.4f, base.Z + b.z * p.high);
		if (TheFXListStore)
		{
			FXList::s_uaSeen = TRUE;
			FXList::doFXPos(TheFXListStore->findFXList(b.effect), &at);
			FXList::s_uaSeen = FALSE;
		}
		const ParticleSystemTemplate *what = TheParticleSystemManager ? TheParticleSystemManager->findTemplate(AsciiString(b.system)) : nullptr;
		if (ParticleSystem *system = what ? TheParticleSystemManager->createParticleSystem(what) : nullptr)
			system->setPosition(&at);
		if (TheTacticalView)
			TheTacticalView->shake(&at, s_next == 2 || s_next == 3 || s_next == 6 ? View::SHAKE_STRONG : View::SHAKE_NORMAL);
		if (s_next == 3)
			uaPlumeAt(at, 2.2f, 40.0f);
	}

	if (!s_model)
		return;
	// it trembles, leans to one side and goes down faster and faster, with a stop where the upper floor meets the lower
	const Real down = min(1.0f, max(0.0f, (t - BREAKS) / (LIES - BREAKS)));
	const Real way = down < 0.45f ? 1.7f * down * down : 0.344f + 0.656f * powf((down - 0.45f) / 0.55f, 1.6f);
	const Real tremble = (t < BREAKS ? 0.25f * t / BREAKS : 0.9f * (1.0f - down * 0.6f));
	Matrix3D m(p.at);
	m.Set_Translation(Vector3(base.X + tremble * sinf(t * 61.0f), base.Y + tremble * sinf(t * 53.0f + 1.0f), base.Z - way * p.high * 1.05f));
	m.Rotate_X(0.20f * way * way);
	m.Rotate_Y(-0.13f * way);
	s_model->Set_Transform(m);
}
