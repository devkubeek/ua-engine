// UA build: see UAWarm.h. Without this the first picture of a match took 0.6 s, the second 0.3 s, and every new unit a jerk of its own:
// textures and models are read when they are first drawn, and the graphics card gets its programs then, too.
//
// 1. The world itself is drawn a few times below the load screen: ground, trees, grass, water, shadows and all shaders that are on.
// 2. Pipelines that earlier matches needed (fire, smoke, night, rain) are made from a list the driver keeps.
// 3. Models, animations and textures: first what the player can build, then the others, then damaged and destroyed ones.
//
// There is no fixed time: it ends when all is done. MOST_SECONDS only keeps a slow computer from loading for ever.

#include <stdlib.h>
#include <windows.h>

#include "Common/file.h"
#include "Common/FileSystem.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Image.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/View.h"
#include "GameLogic/Object.h"
#include "GameLogic/Scripts.h"
#include "GameLogic/SidesList.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UAMud.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"
#include "GraphicsDriver/GraphicsDriver.h"
#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "W3DDevice/GameClient/UAWarm.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "WW3D2/hanim.h"
#include "WW3D2/texture.h"

#include <chrono>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace
{
	const double MOST_SECONDS = 12.0;
	const double TURN = 0.1;							///< seconds of work between two pictures of the load screen
	const UnsignedInt MOST_TEXTURE_BYTES = 700u * 1024u * 1024u;
	enum { DEEPEST = 4, FULL_LIST = 1500 };

	Bool s_sceneBelow = FALSE;

	typedef std::chrono::steady_clock Clock;
	double since( Clock::time_point t ) { return std::chrono::duration<double>(Clock::now() - t).count(); }

	struct SceneBelow
	{
		SceneBelow() { s_sceneBelow = TRUE; }
		~SceneBelow() { s_sceneBelow = FALSE; }		// also when the player quits, which comes as an exception
	};

	struct Want
	{
		const ThingTemplate *what;
		Color colour;
		Int depth;
	};

	class Warmer
	{
	public:
		explicit Warmer( Display::WarmUpProgress progress ) : m_progress(progress), m_began(Clock::now()), m_turn(Clock::now()) { }

		void run( Bool scene );

	private:
		void show( Real done ) { m_progress(done); m_turn = Clock::now(); }
		void breathe( Real done ) { if (since(m_turn) > TURN) show(done); }
		Bool late() const { return since(m_began) > MOST_SECONDS; }

		void drawScene( Int times, Real done );
		void pipelines();
		void smallTextures();
		void textures( Real done );
		void look( Coord3D at, Real done );

		void collect();
		void addPlayer( Player *player, std::vector<Want> &first );
		void addScripted( std::vector<Want> &soon, std::vector<Want> &later );
		void addScripts( Script *script, std::vector<Want> &soon, std::vector<Want> &later );
		void add( std::vector<Want> &list, const ThingTemplate *what, Color colour, Int depth );
		void addCommands( std::vector<Want> &list, const AsciiString &setName, Color colour, Int depth );
		void model( const Want &want, Bool damaged );
		void animations( const ModelConditionInfo &state );

		Display::WarmUpProgress m_progress;
		Clock::time_point m_began, m_turn;
		std::vector<Want> m_wants;
		std::set<std::pair<const ThingTemplate *, Color> > m_known;
		std::set<std::string> m_images;
		Int m_models = 0, m_animations = 0, m_textures = 0, m_left = 0;
		UnsignedInt m_bytes = 0;
	};

	Color colourOf( Player *player )
	{
		// as W3DModelDraw does it, or the coloured copy would be made a second time
		return TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT ? player->getPlayerNightColor() : player->getPlayerColor();
	}

	void Warmer::drawScene( Int times, Real done )
	{
		SceneBelow below;
		for (Int i = 0; i < times; ++i)
			show(done);
	}

	void Warmer::look( Coord3D at, Real done )
	{
		at.z = 0.0f;		// on the ground
		TheTacticalView->lookAt(&at);
		drawScene(1, done);
	}

	void Warmer::pipelines()
	{
		std::string seed;
		if (File *file = TheFileSystem->openFile("Data\\UA_Pipelines.txt", File::READ | File::BINARY))
		{
			seed.resize(max(0, min((Int)file->size(), 2000000)));
			const Int got = seed.empty() ? 0 : file->read(&seed[0], (Int)seed.size());
			seed.resize(max(0, got));
			file->close();
		}
		AsciiString path = TheGlobalData->getPath_UserData();
		path.concat("UA_Pipelines.txt");
		Int most = 0;
		do
		{
			m_left = GeneralsX::Graphics::warmPipelines(path.str(), seed.empty() ? nullptr : seed.c_str(), (UnsignedInt)(TURN * 1000.0));
			most = max(most, m_left);
			show(0.15f + (most ? 0.15f * (most - m_left) / most : 0.0f));
		} while (m_left > 0 && !late());
	}

	/// Particles and the pictures of the buttons
	void Warmer::smallTextures()
	{
		TheParticleSystemManager->preloadAssets(TheGlobalData->m_timeOfDay);
		for (const std::string &name : m_images)
			if (TextureClass *texture = W3DDisplay::m_assetManager->Get_Texture(name.c_str(), MIP_LEVELS_1))	// as W3DDisplay::drawImage
				texture->Release_Ref();
		textures(0.4f);
	}

	/// Everything the asset manager knows by name but has not read yet
	void Warmer::textures( Real done )
	{
		std::vector<TextureClass *> todo;
		HashTemplateIterator<StringClass, TextureClass *> it(W3DDisplay::m_assetManager->Texture_Hash());
		for (it.First(); !it.Is_Done(); it.Next())
		{
			TextureClass *texture = it.Peek_Value();
			if (texture && !texture->Is_Initialized() && !texture->Get_Texture_Name().Is_Empty())
			{
				texture->Add_Ref();
				todo.push_back(texture);
			}
		}
		struct Release
		{
			std::vector<TextureClass *> &list;
			~Release() { for (TextureClass *texture : list) texture->Release_Ref(); }
		} release = { todo };
		for (TextureClass *texture : todo)
		{
			if (m_bytes > MOST_TEXTURE_BYTES || late())
				return;
			texture->Init();
			m_bytes += texture->Get_Texture_Memory_Usage();
			++m_textures;
			breathe(done);
		}
	}

	void Warmer::add( std::vector<Want> &list, const ThingTemplate *what, Color colour, Int depth )
	{
		if (!what)
			return;
		what = (const ThingTemplate *)what->getFinalOverride();
		if (m_known.insert(std::make_pair(what, colour)).second)
		{
			const Want want = { what, colour, depth };
			list.push_back(want);
		}
	}

	void Warmer::addCommands( std::vector<Want> &list, const AsciiString &setName, Color colour, Int depth )
	{
		const CommandSet *set = setName.isEmpty() ? nullptr : TheControlBar->findCommandSet(setName);
		for (Int i = 0; set && i < MAX_COMMANDS_PER_SET; ++i)
		{
			const CommandButton *button = set->getCommandButton(i);
			if (!button)
				continue;
			const Image *image = button->getButtonImage();
			if (image && !BitIsSet(image->getStatus(), IMAGE_STATUS_RAW_TEXTURE) && !image->getFilename().isEmpty())
				m_images.insert(image->getFilename().str());
			if (button->getCommandType() == GUI_COMMAND_UNIT_BUILD || button->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT)
				add(list, button->getThingTemplate(), colour, depth);
		}
	}

	struct Seed { std::vector<const Object *> objects; };
	void takeObject( Object *obj, void *seed ) { ((Seed *)seed)->objects.push_back(obj); }

	/// What stands there, what it can build, what that can build
	void Warmer::addPlayer( Player *player, std::vector<Want> &list )
	{
		const Color colour = colourOf(player);
		Seed seed;
		player->iterateObjects(takeObject, &seed);
		for (const Object *obj : seed.objects)
		{
			const size_t before = list.size();
			add(list, obj->getTemplate(), colour, 0);
			if (list.size() > before)
				addCommands(list, obj->getCommandSetString(), colour, 1);
		}
		// teams of the map: the waves
		const Player::PlayerTeamList *teams = player->getPlayerTeams();
		for (Player::PlayerTeamList::const_iterator t = teams->begin(); t != teams->end(); ++t)
		{
			const TeamTemplateInfo *info = (*t)->getTemplateInfo();
			for (Int i = 0; i < info->m_numUnitsInfo; ++i)
				if (!info->m_unitsInfo[i].unitThingName.isEmpty())
					add(list, TheThingFactory->findTemplate(info->m_unitsInfo[i].unitThingName, FALSE), colour, DEEPEST);
		}
		for (size_t i = 0; i < list.size() && list.size() < FULL_LIST; ++i)
		{
			const Want want = list[i];		// a copy: the list grows
			if (want.depth < DEEPEST)
				addCommands(list, want.what->friend_getCommandSetString(), colour, want.depth + 1);
			const WeaponTemplateSetVector &sets = want.what->getWeaponTemplateSets();
			for (WeaponTemplateSetVector::const_iterator s = sets.begin(); s != sets.end(); ++s)
				for (Int slot = 0; slot < WEAPONSLOT_COUNT; ++slot)
					if (const WeaponTemplate *weapon = s->getNth((WeaponSlotType)slot))
						add(list, weapon->getProjectileTemplate(), colour, DEEPEST);
		}
	}

	/// Things the scripts of the map create by name. The first wave comes in the first two seconds and brought a jerk of 0.3 s.
	void Warmer::addScripts( Script *script, std::vector<Want> &soon, std::vector<Want> &later )
	{
		static const char LOOK[] = "RzSk_";		// soldiers of a wave in the look of an army: RzSk_<side>_<kind>, only sides that play are needed
		for (; script; script = script->getNext())
			for (ScriptAction *action = script->getAction(); action; action = action->getNext())
			{
				const ThingTemplate *what = nullptr;
				const TeamPrototype *team = nullptr;
				for (Int i = 0; i < action->getNumParameters(); ++i)
				{
					const Parameter *parameter = action->getParameter(i);
					if (!parameter || parameter->getString().isEmpty())
						continue;
					if (parameter->getParameterType() == Parameter::OBJECT_TYPE)
						what = TheThingFactory->findTemplate(parameter->getString(), FALSE);
					else if (parameter->getParameterType() == Parameter::TEAM)
						team = TheTeamFactory->findTeamPrototype(parameter->getString());
				}
				Player *owner = team ? team->getControllingPlayer() : nullptr;
				if (!what || !owner)
					continue;
				Bool plays = strncmp(what->getName().str(), LOOK, sizeof(LOOK) - 1) != 0;
				for (Int i = 0; !plays && i < ThePlayerList->getPlayerCount(); ++i)
				{
					AsciiString look(LOOK);
					look.concat(ThePlayerList->getNthPlayer(i)->getSide());
					look.concat("_");
					plays = what->getName().startsWith(look.str());
				}
				add(plays ? soon : later, what, colourOf(owner), DEEPEST);
			}
	}

	void Warmer::addScripted( std::vector<Want> &soon, std::vector<Want> &later )
	{
		for (Int i = 0; i < TheSidesList->getNumSides(); ++i)
		{
			ScriptList *list = TheSidesList->getSideInfo(i)->getScriptList();
			if (!list)
				continue;
			addScripts(list->getScript(), soon, later);
			for (ScriptGroup *group = list->getScriptGroup(); group; group = group->getNext())
				addScripts(group->getScript(), soon, later);
		}
	}

	void Warmer::collect()
	{
		std::vector<Want> later;
		addScripted(m_wants, later);
		// what the map brings at once, then the player of this computer; the others take turns: when the time is up, everybody has got something
		std::vector<std::vector<Want> > others;
		Player *local = ThePlayerList->getLocalPlayer();
		if (local)
			addPlayer(local, m_wants);
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player *player = ThePlayerList->getNthPlayer(i);
			if (!player || player == local)
				continue;
			others.push_back(std::vector<Want>());
			addPlayer(player, others.back());
		}
		for (size_t at = 0, more = 1; more; ++at)
		{
			more = 0;
			for (const std::vector<Want> &list : others)
				if (at < list.size())
				{
					m_wants.push_back(list[at]);
					more = 1;
				}
		}
		m_wants.insert(m_wants.end(), later.begin(), later.end());
	}

	void Warmer::animations( const ModelConditionInfo &state )
	{
		for (const W3DAnimationInfo &animation : state.m_animations)
			if (HAnimClass *handle = animation.getAnimHandle())
			{
				handle->Release_Ref();
				++m_animations;
			}
	}

	void Warmer::model( const Want &want, Bool damaged )
	{
		const ModuleInfo &modules = want.what->getDrawModuleInfo();
		for (Int i = 0; i < modules.getCount(); ++i)
		{
			const ModuleData *any = modules.getNthData(i);
			const W3DModelDrawModuleData *data = any ? any->getAsW3DModelDrawModuleData() : nullptr;
			if (!data)
				continue;
			const Int colour = data->m_okToChangeModelColor ? want.colour : 0;
			std::set<std::string> done;
			for (const ModelConditionInfo &state : data->m_conditionStates)
			{
				if (state.m_modelName.isEmpty() || state.m_conditionsYesVec.empty())
					continue;
				const ModelConditionFlags &when = state.m_conditionsYesVec[0];
				const Bool broken = when.test(MODELCONDITION_DAMAGED) || when.test(MODELCONDITION_REALLY_DAMAGED) || when.test(MODELCONDITION_RUBBLE);
				if (broken != damaged)
					continue;
				if (done.insert(state.m_modelName.str()).second)
				{
					// the manager keeps the coloured and scaled copy by its name, the object itself is not needed
					if (RenderObjClass *object = W3DDisplay::m_assetManager->Create_Render_Obj(state.m_modelName.str(), want.what->getAssetScale(), colour))
					{
						object->Release_Ref();
						++m_models;
					}
				}
				animations(state);
			}
			// the first thing of its kind asks for these too: a soldier has dozens, each in a file of its own, a jerk of 0.1 s
			if (damaged)
				for (const TransitionMap::value_type &transition : data->m_transitionMap)
					animations(transition.second);
		}
	}

	void Warmer::run( Bool scene )
	{
		show(0.0f);
		if (scene)
			drawScene(1, 0.05f);
		const double first = since(m_began);
		pipelines();
		const double programs = since(m_began);
		collect();
		smallTextures();
		const double littleOnes = since(m_began);
		Int waiting = 0;
		for (Int damaged = 0; damaged < 2; ++damaged)
			for (size_t i = 0; i < m_wants.size(); ++i)
			{
				if (late() || m_bytes > MOST_TEXTURE_BYTES)
				{
					++waiting;
					continue;
				}
				const Real done = 0.4f + 0.5f * (damaged * m_wants.size() + i) / (2.0f * m_wants.size());
				model(m_wants[i], damaged != 0);
				if (since(m_turn) > TURN || i + 1 == m_wants.size())
				{
					textures(done);
					show(done);
				}
			}
		// where the ground gets soft: a map of 0.2 s that the first picture of the match asked for. It is made from the finished terrain alone.
		AsciiString map = TheGlobalData->m_mapName;
		map.toLower();
		if (strstr(map.str(), "ua rubizh 2"))
			UAMud_soft(0.0f, 0.0f);
		const double models = since(m_began);
		if (scene)
		{
			// other corners of the map have other ground and other things on it; back at home nothing is left to do for the first picture
			const Coord3D home = TheTacticalView->getPosition();
			Region3D all;
			TheTerrainLogic->getExtent(&all);
			for (Int i = 0; i < 5 && !late(); ++i)
			{
				Coord3D at;
				at.set(all.lo.x + (all.hi.x - all.lo.x) * (i == 4 ? 0.5f : i % 2 ? 0.75f : 0.25f), all.lo.y + (all.hi.y - all.lo.y) * (i == 4 ? 0.5f : i / 2 ? 0.75f : 0.25f), 0.0f);
				look(at, 0.9f + 0.015f * i);
			}
			look(home, 0.98f);
			drawScene(2, 1.0f);
		}
		fprintf(stderr, "[WARM] %.1f s: first picture %.2f, pipelines %.2f, small textures %.2f, models %.2f, the map %.2f; %d kinds of things, %d models, %d animations, %d textures, %u MB; not done: %d things, %d pipelines\n",
			since(m_began), first, programs - first, littleOnes - programs, models - littleOnes, since(m_began) - models,
			(Int)m_wants.size(), m_models, m_animations, m_textures, m_bytes >> 20, waiting, m_left);
		fflush(stderr);
	}
}

Bool UAWarm_sceneBelow()
{
	return s_sceneBelow;
}

void UAWarm_run( Bool scene, Display::WarmUpProgress progress )
{
	if (!progress || !W3DDisplay::m_assetManager || !TheTacticalView || !ThePlayerList || !TheControlBar)
		return;
	Warmer(progress).run(scene);
}
