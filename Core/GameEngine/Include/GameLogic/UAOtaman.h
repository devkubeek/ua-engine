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
	static void robots( AIPlayer& ai, Object *factory );			///< every 5 s: the other bots buy a few robots in the drone factory and send them along a road
	static void earners( AIPlayer& ai );									///< every 5 s: bots of China, Korea and Russia buy hackers and set them to work
	static void chinaDrones( AIPlayer& ai );								///< every 5 s: bots of China buy and lead the drones of Rubizh
	static void usaDrones( AIPlayer& ai );									///< the same for the USA
	static void russiaDrones( AIPlayer& ai );								///< the same for Russia
	static void iranDrones( AIPlayer& ai );								///< the same for Iran
	static void israelDrones( AIPlayer& ai );								///< the same for Israel
	static void natoDrones( AIPlayer& ai );								///< the same for NATO
	static void koreaDrones( AIPlayer& ai );								///< the same for North Korea
	static Bool leads( AIPlayer& ai );										///< no attack teams from the scripts for this bot
	static void print( AIPlayer& ai );										///< for the self-test
	static Object *home( Player *p );											///< the command center of a player
	/// the bases of this map are small: trenches must leave room for the buildings that bring money and vehicles (all bots)
	static Bool roomFor( AIPlayer& ai, const ThingTemplate *plan );
	/// Rubizh map, Ukrainian army: time for one more power plant (all bots). TRUE also while none stands
	static Bool wantsPower( AIPlayer& ai );
	static Bool savingBot( AIPlayer& ai );									///< other bots of this map: they save for the superweapon now
	/// places for the large buildings are chosen while the base is still empty, no bot builds anything else there
	static LegalBuildCode legal( AIPlayer& ai, const Coord3D *at, const ThingTemplate *plan, Real angle, UnsignedInt options, const Object *builder, Player *p );
	static void noPlace( AIPlayer& ai, const ThingTemplate *plan );		///< the search found nothing: next time the yards outside the wall count too
	static void ownPlot( AIPlayer& ai, const ThingTemplate *plan, Coord3D *at, Real *angle );
	static Bool camera( Coord3D *at );										///< self-test: where the action is
	static Bool maySpend( AIPlayer& ai, Int cost );						///< FALSE = the bot saves for the drone export or the superweapon
	static Bool mayTrain( AIPlayer& ai, const ThingTemplate *what );
private:
	static Int reserve( AIPlayer& ai );
	static Bool savesForSuper( AIPlayer& ai );
	static void build( AIPlayer& ai );
	static Bool buildOne( AIPlayer& ai, const char *name );
	static Bool buildSuper( AIPlayer& ai );								///< the Flamingo; gives the saving a rest when there is no place
	static void train( AIPlayer& ai );
};
