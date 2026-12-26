#pragma once

// UA build: the moments outside of the fight. The start of the game (three shots like a trailer, then the name) and the end of a
// match on our map: the headquarters falls, dust closes the picture and out of it comes victory or defeat, for each side its own.
// It stays until the player goes on. Everything here is only drawn: nothing is random for the game and no rule is touched.

/// the pictures are there: without them the game starts and ends as before
Bool UAMoment_hasIntro();
void UAMoment_startIntro();
Bool UAMoment_introRuns();					///< until the name has been seen; it stays while the menu loads
void UAMoment_introOver();					///< the menu begins to load: keep the name until it is there

Bool UAMoment_alone();						///< there is no menu and no world to be drawn, only this picture
Bool UAMoment_wantsMouse();					///< the pointer belongs on it

/// the headquarters of a side (1 West, 2 East) is lost: the end begins. Nothing for somebody who only watches
void UAMoment_fall( Int loser );
/// for the world: TRUE while the building is seen to fall, with the second of it
Bool UAMoment_falls( Real *second, Int *loser );
Bool UAMoment_end();						///< TRUE: ours is shown, no window with victory or defeat is needed
Bool UAMoment_holds();						///< the match waits with its end until the player goes on
void UAMoment_over();						///< the table is there
void UAMoment_newMatch();
Int UAMoment_result();						///< of the finale of this match: 1 won, -1 lost, 0 there was none
Bool UAMoment_backdrop();					///< the same picture behind the table, darker. FALSE: this match had none

/// the main screen after a battle (GUI/UAFront.cpp): the same picture without an end, with soldiers that walk. side: 1 West, 2 East.
/// calm: nothing moves
Bool UAMoment_menuHas( Bool won, Int side );
void UAMoment_menu( Bool won, Int side, Bool calm );
/// How bright a photo of a battle is. In the middle of a flash or in thick dust it shows nothing: such a one is worse than none
struct UAPhotoLight
{
	Int count = 0, white = 0;
	Real sum = 0.0f, squares = 0.0f;

	void add( Int red, Int green, Int blue )
	{
		const Int light = (red * 77 + green * 151 + blue * 28) >> 8;
		++count;
		white += light >= 225;
		sum += light;
		squares += (Real)(light * light);
	}
	Bool good() const
	{
		if (count == 0)
			return FALSE;
		const Real mean = sum / count, spread = squares / count - mean * mean;
		return mean > 14.0f && mean < 185.0f && white * 5 < count * 2 && spread > 64.0f;
	}
};

/// a JPEG of the player on the display; the last one stays in memory. FALSE: there is none, or nothing can be seen on it
Bool UAMoment_photo( const char *path, Int x0, Int y0, Int x1, Int y1 );
void UAMoment_photoOver();					///< the menu closes, or the display goes: out of the memory

void UAMoment_loading( Int percent );		///< of the load screen below
/// over everything; loadScreen: that one is below
void UAMoment_draw( Bool loadScreen );
Bool UAMoment_covers();						///< the picture of the start hides everything below it

/// a key or a mouse button went down. TRUE = it was meant for us
Bool UAMoment_press();

/// for tests: one moment at a fixed second. kind: 0 start, 1 victory West, 2 victory East, 3 defeat West, 4 defeat East, -1 = off
void UAMoment_test( Int kind, Real second );
