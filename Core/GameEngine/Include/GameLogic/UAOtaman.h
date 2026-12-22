// UA build, Rubizh map: the bot «Отаман». On other maps it is the Maverick AI of GeneralsX as it is; on Rubizh this file
// leads it: one road per bot, fights together with the waves, falls back, repairs, builds a set plan (UAOtaman.cpp).
#pragma once

#include "Common/GameType.h"
#include "Common/BuildAssistant.h"

class AIPlayer;
class Object;
class Player;
class ThingTemplate;

class UAOtaman			// a class only because AIPlayer names it as a friend
{
public:
	static Bool update( AIPlayer& ai, ObjectID busyMan );	///< every logic frame of the bot. FALSE = not our map, play as Maverick
	static void logicUpdate();														///< once per logic frame: bots fetch crates
	static Bool leads( AIPlayer& ai );										///< no attack teams from the scripts for this bot
	static void print( AIPlayer& ai );										///< for the self-test
	static Object *home( Player *p );											///< the command center of a player
	/// the bases of this map are small: trenches must leave room for the buildings that bring money and vehicles (all bots)
	static Bool roomFor( AIPlayer& ai, const ThingTemplate *plan );
	static Bool savingBot( AIPlayer& ai );									///< other bots of this map: they save for the superweapon now
	/// places for the large buildings are chosen while the base is still empty, no bot builds anything else there
	static LegalBuildCode legal( AIPlayer& ai, const Coord3D *at, const ThingTemplate *plan, Real angle, UnsignedInt options, const Object *builder, Player *p );
	static void ownPlot( AIPlayer& ai, const ThingTemplate *plan, Coord3D *at, Real *angle );
	static Bool camera( Coord3D *at );										///< self-test: where the action is
	static Bool maySpend( AIPlayer& ai, Int cost );						///< FALSE = the bot saves for the drone export or the superweapon
	static Bool mayTrain( AIPlayer& ai, const ThingTemplate *what );
private:
	static Int reserve( AIPlayer& ai );
	static Bool savesForSuper( AIPlayer& ai );
	static void build( AIPlayer& ai );
	static Bool buildOne( AIPlayer& ai, const char *name );
	static void train( AIPlayer& ai );
};
