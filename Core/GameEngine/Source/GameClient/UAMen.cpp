// UA build: the men in the living pictures, see UAMen.h. Their pictures and the numbers in UAMenData.inc come from tools/front/art/men.py and men_pack.py.
//
// A man is one picture of his body without the head, a row of pictures of the head on its way between a few looks, and for one act the pictures
// of a hand that goes to the strap or to the radio. Breath, the weight that goes from leg to leg and small movements of the head bend the whole of it a
// little, each with a time of its own, so no two men move together and the picture has no end that could be seen.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/Display.h"
#include "GameClient/Image.h"
#include "GameClient/UAMen.h"

namespace
{
	struct Key { Real t; UnsignedByte picture; };				///< which picture stands at this second of an act
	struct Act { Bool hand; Real end; const Key *keys; Int count; };
	struct Box { Real x0, y0, x1, y1; };						///< parts of the picture of the scene
	struct Man
	{
		const char *name;
		Box body, head, hand;
		Real belt;				///< the pictures of the hand end here, the legs under it stay
		Real feet, hipX, hip, chestX, chest, neckX, neck, top;
		Real metre;				///< height of a metre at his place
		Bool sits;
		Real flight;			///< second of the pass at which his first act begins, below 0: he has none for it
		Int acts;
		Act act[3];
	};
	struct Scene { Int count; const Man *men; };

#include "UAMenData.inc"

	Real clamp01( Real v ) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }
	Real part( Real t, Real from, Real to ) { return clamp01((t - from) / (to - from)); }
	Real smooth( Real v ) { return v * v * (3.0f - 2.0f * v); }
	Real dice( Int n, Int what ) { const Real v = sinf((Real)(n & 1023) * 12.9898f + (Real)what * 78.233f) * 43758.547f; return v - floorf(v); }

	/// what he does now: number of the act and the second of it, or -1
	Int doing( const Man &man, Int who, Real t, Real flight, Real every, Real &age )
	{
		if (man.flight >= 0.0f && flight >= 0.0f)
		{
			// the aircraft come first; in the long time without them he does each of the other things once, in either order
			age = flight - man.flight;
			if (age >= 0.0f && age < man.act[0].end)
				return 0;
			const Int round = (Int)floorf(t / every);
			const Real free = every - man.act[0].end - 5.0f, slot = free / (man.acts - 1);
			age -= man.act[0].end + 2.5f;
			if (age < 0.0f)
				age += every;
			const Int n = (Int)(age / slot);
			if (n >= man.acts - 1)
				return -1;
			const Int act = 1 + (n + (dice(round, who * 7 + 1) > 0.5f ? 1 : 0)) % (man.acts - 1);
			age -= n * slot + 2.0f + dice(round, who * 7 + 2 + n) * max(0.0f, slot - man.act[act].end - 3.0f);
			return age >= 0.0f && age < man.act[act].end ? act : -1;
		}
		const Real slot = 19.0f + 4.3f * who, v = (t + 6.1f * who) / slot;
		const Int turn = (Int)floorf(v), act = (turn + who) % man.acts;
		age = (v - turn) * slot - 1.5f - dice(turn, who * 7 + 3) * max(0.0f, slot - man.act[act].end - 2.5f);
		return age >= 0.0f && age < man.act[act].end ? act : -1;
	}

	/// how his body is bent at this moment
	struct Bend
	{
		const Man &man;
		Real breath, lean, nodX, nodY;

		Bend( const Man &m, Int who, Real t ) : man(m)
		{
			// in for a good third, out a little longer, then a short rest
			const Real period = 3.5f + 0.47f * who, v = t / period + 0.31f * who, p = v - floorf(v);
			breath = p < 0.38f ? smooth(p / 0.38f) : 1.0f - smooth(part(p, 0.38f, 0.86f));
			// the weight rests for a while and goes over to the other leg
			const Real rest = 8.3f + 1.9f * who, w = t / rest + 0.4f * who;
			const Int n = (Int)floorf(w);
			lean = dice(n, who + 20) * 2.0f - 1.0f + (dice(n + 1, who + 20) - dice(n, who + 20)) * 2.0f * smooth(part((w - n) * rest, rest - 1.7f, rest));
			nodX = 0.0022f * sinf(t * 0.83f + who * 2.1f) + 0.0012f * sinf(t * 1.97f + who);
			nodY = 0.0012f * sinf(t * 1.13f + who * 1.3f);
		}

		/// a point of the picture of the scene goes to its new place
		void move( Real &u, Real &v ) const
		{
			const Real M = 16.0f / 9.0f / man.metre, x = (u - man.chestX) * M, y = (man.hip - v) / man.metre;		// in metres, from the chest and up from the hip
			const Real neck = (man.hip - man.neck) / man.metre, top = (man.hip - man.top) / man.metre, feet = (man.hip - man.feet) / man.metre;
			const Real ribs = (y - neck * 0.62f) / 0.20f, head = smooth(part(y, neck, top));
			Real dx = x * 0.024f * breath * expf(-ribs * ribs), dy = 0.0075f * breath * smooth(part(y, 0.02f, neck));
			if (man.sits)
				dx += 0.011f * lean * smooth(part(y, 0.0f, top));
			else
				dx += 0.021f * lean * (y < 0.0f ? smooth(part(y, feet, 0.0f)) : 1.0f - 0.35f * part(y, 0.0f, top));
			dx += nodX * head;
			dy += nodY * head;
			u += dx / M;
			v -= dy * man.metre;
		}
	};

	const Image *picture( const Man &man, const char *what, Int n )
	{
		AsciiString name;
		name.format("%s_%s%02d", man.name, what, n);
		return TheMappedImageCollection->findImageByName(name.str());
	}

	struct Ground { Real x, y, w, h; Color color; };

	void put( const Image *image, const Box &box, const Bend &bend, const Ground &on, Real alpha )
	{
		enum { COLS = 8, ROWS = 16 };
		if (!image || alpha < 0.004f)
			return;
		Coord2D points[(COLS + 1) * (ROWS + 1)], *p = points;
		for (Int r = 0; r <= ROWS; ++r)
			for (Int c = 0; c <= COLS; ++c, ++p)
			{
				Real u = box.x0 + (box.x1 - box.x0) * c / COLS, v = box.y0 + (box.y1 - box.y0) * r / ROWS;
				bend.move(u, v);
				p->x = on.x + u * on.w;
				p->y = on.y + v * on.h;
			}
		TheDisplay->drawImageMesh(image, COLS, ROWS, points, (Color)(((UnsignedInt)on.color & 0x00ffffffu) | ((UnsignedInt)(255.0f * clamp01(alpha)) << 24)));
	}

	/// the picture of this second; between two of them one goes over into the other and at least one is always whole
	void play( const Man &man, const char *what, const Act &act, Real age, const Box &box, const Bend &bend, const Ground &on )
	{
		Int n = 0;
		while (n < act.count - 2 && age >= act.keys[n + 1].t)
			++n;
		const Key &a = act.keys[n], &b = act.keys[n + 1];
		const Real k = part(age, a.t, b.t);
		if (a.picture == b.picture)
			put(picture(man, what, a.picture), box, bend, on, 1.0f);
		else if (k < 0.5f)
		{
			put(picture(man, what, b.picture), box, bend, on, k * 2.0f);
			put(picture(man, what, a.picture), box, bend, on, 1.0f);
			put(picture(man, what, b.picture), box, bend, on, k);
		}
		else
		{
			put(picture(man, what, a.picture), box, bend, on, 2.0f - k * 2.0f);
			put(picture(man, what, b.picture), box, bend, on, 1.0f);
			put(picture(man, what, a.picture), box, bend, on, 1.0f - k);
		}
	}
}

Bool UAMen_draw( UAMenScene scene, Real t, Real flight, Real every, Real x, Real y, Real w, Real h, Color color, Int from, Int to )
{
	const Scene &all = SCENES[scene];
	const Ground on = { x, y, w, h, color };
	for (Int who = from; who < all.count && who <= to; ++who)
	{
		const Man &man = all.men[who];
		const Image *body = picture(man, "B", 0);
		if (!body)
			return FALSE;
		const Bend bend(man, who, t);
		Real age = 0.0f;
		const Int now = doing(man, who, t, flight, every, age);
		if (now >= 0 && man.act[now].hand)
		{
			const Box legs = { man.body.x0, man.belt, man.body.x1, man.body.y1 };
			put(picture(man, "L", 0), legs, bend, on, 1.0f);
			play(man, "A", man.act[now], age, man.hand, bend, on);
			continue;
		}
		put(body, man.body, bend, on, 1.0f);
		if (now >= 0)
			play(man, "H", man.act[now], age, man.head, bend, on);
		else
			put(picture(man, "H", 0), man.head, bend, on, 1.0f);
	}
	return TRUE;
}
