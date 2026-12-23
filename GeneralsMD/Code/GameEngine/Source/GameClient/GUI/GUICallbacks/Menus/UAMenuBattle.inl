// UA build: the battle over the model of the map in the main menu. Everything lives in world units of the Rubizh map and is put on the
// picture with the camera the picture was made with (tools/dio). No engine calls here: tools/dio/preview.cpp draws the same battle to files.
#include "UAMenuBattleData.h"

namespace uamb
{
	enum { TANK = 0, SPRITES = 160, FX_FIRE = 160, FX_SMOKE = 176, FX_GLOW = 180, FX_STAR, FX_SHADE, FX_RING, CLOUD = 184, PICTURES = 188 };	///< pictures: 16 headings of 10 machines, then effects
	enum { MAX_UNITS = 64, MAX_FLYERS = 12, MAX_SHELLS = 64, MAX_PUFFS = 900, FRONT = 48 };

	/// what draws: centre and size in parts of the height of the picture, colour 0..1, light = added to the picture
	struct Canvas
	{
		virtual void sprite( int picture, float x, float y, float w, float h, float r, float g, float b, float a, bool light ) = 0;
		virtual void line( float x0, float y0, float x1, float y1, float width, float r, float g, float b, float a ) = 0;
	};

	struct V3 { float x, y, z; };
	inline V3 v3( float x, float y, float z ) { V3 v = { x, y, z }; return v; }
	inline float mix( float a, float b, float t ) { return a + (b - a) * t; }
	inline V3 mix( const V3& a, const V3& b, float t ) { return v3(mix(a.x, b.x, t), mix(a.y, b.y, t), mix(a.z, b.z, t)); }
	inline float clamp01( float v ) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

	struct Camera
	{
		V3 e, f, r, u;
		float th;
		static float dot( const V3& a, const V3& b ) { return a.x * b.x + a.y * b.y + a.z * b.z; }
		Camera()
		{
			e = v3(MB_CAM[0], MB_CAM[1], MB_CAM[2]);
			f = v3(MB_CAM[3] - e.x, MB_CAM[4] - e.y, MB_CAM[5] - e.z);
			const float l = sqrtf(dot(f, f));
			f = v3(f.x / l, f.y / l, f.z / l);
			const float k = sqrtf(f.x * f.x + f.y * f.y);
			r = v3(f.y / k, -f.x / k, 0.0f);
			u = v3(r.y * f.z, -r.x * f.z, r.x * f.y - r.y * f.x);
			th = tanf(MB_CAM[6] * 0.5f * 3.14159265f / 180.0f);
		}
		/// x and y in heights of the picture from its left upper corner; returns heights of the picture for one world unit
		float project( const V3& p, float *x, float *y ) const
		{
			const V3 q = v3(p.x - e.x, p.y - e.y, p.z - e.z);
			const float d = dot(q, f);
			*x = (dot(q, r) / d / (th * 16.0f / 9.0f) + 1.0f - MB_CAM[7]) * 0.5f * 16.0f / 9.0f;
			*y = (1.0f + MB_CAM[8] - dot(q, u) / d / th) * 0.5f;
			return 0.5f / (th * d);
		}
	};

	inline float ground( float x, float y )
	{
		float u = x / 100.0f, v = y / 100.0f;
		u = u < 0.0f ? 0.0f : u > 45.99f ? 45.99f : u;
		v = v < 0.0f ? 0.0f : v > 45.99f ? 45.99f : v;
		const int i = (int)u, j = (int)v;
		return mix(mix(MB_Z[j][i], MB_Z[j][i + 1], u - i), mix(MB_Z[j + 1][i], MB_Z[j + 1][i + 1], u - i), v - j);
	}

	struct Unit { bool on; int lane, side, kind, hp; float s, speed, reload, burn, heading; V3 pos; bool seen; };
	struct Flyer { bool on; int side, kind; float t, life, height, turn, reload, sway; V3 a, b, pos; float heading; bool hit; };
	struct Shell { bool on; int kind, side, flyer; float t, life, arc, trail; V3 a, b; };	///< kind: 0 tank round, 1 artillery rocket, 2 air-defence missile, 3 rocket from the air
	struct Puff { bool on; int kind; float t, life, size, grow, r, g, b, a; V3 pos, vel; };	///< kind: 0 smoke, 1 ball of fire, 2 glow, 3 star, 4 ring

	class Battle
	{
	public:
		Battle() : m_sky(0.0), m_seed(20261222u), m_time(0.0f), m_salvo(2.0f), m_salvoSide(0), m_planes(4.0f), m_heli(9.0f), m_next(0)
		{
			memset(m_units, 0, sizeof(m_units)); memset(m_flyers, 0, sizeof(m_flyers)); memset(m_shells, 0, sizeof(m_shells)); memset(m_puffs, 0, sizeof(m_puffs));
			for (int l = 0; l < 3; ++l)
				for (int s = 0; s < 2; ++s)
					m_spawn[l][s] = 0.5f + rnd() * 2.0f;
			// the fight has been going on for a while when the menu opens
			for (int i = 0; i < 900; ++i)
				update(1.0f / 30.0f);
		}

		void update( float dt )
		{
			if (dt > 0.1f) dt = 0.1f;
			m_time += dt;
			m_sky += dt;
			spawnUnits(dt);
			for (int i = 0; i < MAX_UNITS; ++i) if (m_units[i].on) moveUnit(m_units[i], dt);
			artillery(dt);
			air(dt);
			for (int i = 0; i < MAX_SHELLS; ++i) if (m_shells[i].on) moveShell(m_shells[i], dt);
			for (int i = 0; i < MAX_PUFFS; ++i)
			{
				Puff& p = m_puffs[i];
				if (!p.on) continue;
				p.t += dt;
				if (p.t >= p.life) { p.on = false; continue; }
				p.pos.x += p.vel.x * dt; p.pos.y += p.vel.y * dt; p.pos.z += p.vel.z * dt;
				p.size += p.grow * dt;
			}
			fires(dt);
		}

		void draw( Canvas& c )
		{
			// machines from the far edge of the map to the near one
			int order[MAX_UNITS], n = 0;
			for (int i = 0; i < MAX_UNITS; ++i)
				if (m_units[i].on && m_units[i].seen)
				{
					int k = n++;
					while (k > 0 && m_units[order[k - 1]].pos.y < m_units[i].pos.y) { order[k] = order[k - 1]; --k; }
					order[k] = i;
				}
			for (int k = 0; k < n; ++k)
			{
				const Unit& u = m_units[order[k]];
				const float dark = u.hp <= 0 ? 0.22f : 1.0f, fade = u.hp <= 0 ? clamp01(u.burn * 0.5f) : 1.0f;
				at(c, FX_SHADE, v3(u.pos.x, u.pos.y, u.pos.z), 210.0f, 115.0f, 1, 1, 1, 0.6f * fade, false);
				machine(c, u.kind, u.heading, v3(u.pos.x, u.pos.y, u.pos.z + 14.0f), 4.5f, dark, fade);
			}
			for (int i = 0; i < MAX_FLYERS; ++i)
				if (m_flyers[i].on && inside(m_flyers[i].pos))
					at(c, FX_SHADE, v3(m_flyers[i].pos.x + 120.0f, m_flyers[i].pos.y - 50.0f, ground(m_flyers[i].pos.x, m_flyers[i].pos.y)), 230.0f, 110.0f, 1, 1, 1, 0.45f, false);
			for (int i = 0; i < MAX_PUFFS; ++i) if (m_puffs[i].on && m_puffs[i].kind == 0) puff(c, m_puffs[i]);
			for (int i = 0; i < MAX_PUFFS; ++i) if (m_puffs[i].on && m_puffs[i].kind != 0) puff(c, m_puffs[i]);
			for (int i = 0; i < MAX_SHELLS; ++i) if (m_shells[i].on) shell(c, m_shells[i]);
			for (int i = 0; i < MAX_FLYERS; ++i)
				if (m_flyers[i].on)
				{
					const Flyer& f = m_flyers[i];
					const float edge = clamp01(f.t * 6.0f) * clamp01((1.0f - f.t) * 6.0f);
					machine(c, f.kind, f.heading, f.pos, f.kind < 8 ? 7.0f : 5.6f, 1.0f, edge);
					if (f.kind < 8)
						at(c, FX_GLOW, v3(f.pos.x - cosf(f.heading) * 135.0f, f.pos.y - sinf(f.heading) * 135.0f, f.pos.z), 110.0f, 110.0f, 1.0f, 0.62f, 0.25f, 0.8f * edge, true);
					else if (fmodf(m_time + i, 1.2f) < 0.12f)
						at(c, FX_STAR, f.pos, 120.0f, 120.0f, f.side ? 1.0f : 0.4f, f.side ? 0.2f : 0.7f, f.side ? 0.1f : 1.0f, 0.9f * edge, true);
				}
			clouds(c);
		}

	private:
		/// clouds between the eye and the model: they sail to the right, white over the West and red over the East
		void clouds( Canvas& c ) const
		{
			// where on the picture (heights), size, how fast, how thick
			static const struct { float x, y, w, speed, thick; } SKY[] =
			{
				{ 1.62f, 0.13f, 0.21f, 0.0050f, 0.85f }, { 1.00f, 0.185f, 0.13f, 0.0062f, 0.75f }, { 1.72f, 0.27f, 0.17f, 0.0078f, 0.70f }, { 0.62f, 0.33f, 0.14f, 0.0070f, 0.62f },
				{ 1.30f, 0.50f, 0.11f, 0.0092f, 0.50f }, { 0.55f, 0.74f, 0.19f, 0.0104f, 0.85f }, { 0.74f, 0.90f, 0.32f, 0.0135f, 0.92f }, { 1.48f, 0.88f, 0.26f, 0.0125f, 0.85f },
			};
			const float from = 0.42f, way = 1.62f;
			for (int pass = 0; pass < 2; ++pass)
				for (int i = 0; i < (int)(sizeof(SKY) / sizeof(SKY[0])); ++i)
				{
					const float t = fmodf(SKY[i].x - from + (float)m_sky * 3.2f * SKY[i].speed, way) / way;
					const float x = from + t * way, y = SKY[i].y + 0.008f * sinf((float)m_sky * 0.05f + i * 2.1f), w = SKY[i].w * (1.0f + 0.05f * sinf((float)m_sky * 0.07f + i));
					const float a = SKY[i].thick * clamp01(t * 6.0f) * clamp01((1.0f - t) * 6.0f), east = clamp01((x - 1.05f) / 0.45f);
					if (pass == 0)
						c.sprite(FX_SHADE, x - w * 0.10f, y + w * 0.62f, w * 0.95f, w * 0.40f, 1, 1, 1, a * 0.55f, false);
					else
						c.sprite(CLOUD + i % 4, x, y, w, w * 0.5f, mix(0.80f, 0.74f, east), mix(0.87f, 0.52f, east), mix(0.92f, 0.47f, east), a, false);
				}
		}

		double m_sky;	///< seconds
		unsigned m_seed;
		float m_time, m_salvo;
		int m_salvoSide;
		float m_planes, m_heli;
		int m_next;
		float m_spawn[3][2];
		Camera m_camera;
		Unit m_units[MAX_UNITS];
		Flyer m_flyers[MAX_FLYERS];
		Shell m_shells[MAX_SHELLS];
		Puff m_puffs[MAX_PUFFS];

		// its own dice: the game's random numbers stay as they are
		float rnd() { m_seed ^= m_seed << 13; m_seed ^= m_seed >> 17; m_seed ^= m_seed << 5; return (m_seed >> 8) / 16777216.0f; }
		float rnd( float a, float b ) { return a + (b - a) * rnd(); }
		static bool inside( const V3& p ) { return p.x > 20.0f && p.y > 20.0f && p.x < 4580.0f && p.y < 4580.0f; }

		void at( Canvas& c, int picture, const V3& p, float w, float h, float r, float g, float b, float a, bool light )
		{
			float x, y;
			const float k = m_camera.project(p, &x, &y);
			if (a > 0.004f)
				c.sprite(picture, x, y, w * k, h * k, r, g, b, a, light);
		}
		void machine( Canvas& c, int kind, float heading, const V3& p, float scale, float bright, float alpha )
		{
			float turn = (heading * 180.0f / 3.14159265f + MB_YAW) / 22.5f;
			int h = (int)floorf(turn + 0.5f) % 16;
			if (h < 0) h += 16;
			const float size = MB_SIZE[kind] * 64.0f / 61.0f * scale;
			at(c, kind * 16 + h, p, size, size, bright, bright, bright, alpha, false);
		}
		void puff( Canvas& c, const Puff& p )
		{
			const float t = p.t / p.life, size = p.size * 1.9f;		// a model on a table: fire and smoke are bigger than in life
			if (p.kind == 0) { const int i = (int)(&p - m_puffs) & 3; at(c, FX_SMOKE + i, p.pos, size, size, p.r, p.g, p.b, p.a * clamp01(t * 8.0f) * (1.0f - t), false); }
			else if (p.kind == 1) at(c, FX_FIRE + (int)(t * 15.99f), p.pos, size, size, 1, 1, 1, 1.0f, false);
			else if (p.kind == 2) at(c, FX_GLOW, p.pos, size, size * 0.72f, p.r, p.g, p.b, p.a * (1.0f - t) * (1.0f - t), true);
			else if (p.kind == 3) at(c, FX_STAR, p.pos, size, size, p.r, p.g, p.b, p.a * (1.0f - t), true);
			else at(c, FX_RING, p.pos, size, size * 0.6f, p.r, p.g, p.b, p.a * (1.0f - t), true);
		}
		Puff& add( int kind, const V3& pos, float life, float size, float grow, float r, float g, float b, float a )
		{
			Puff& p = m_puffs[m_next];
			m_next = (m_next + 1) % MAX_PUFFS;
			p.on = true; p.kind = kind; p.t = 0.0f; p.life = life; p.size = size; p.grow = grow; p.r = r; p.g = g; p.b = b; p.a = a; p.pos = pos; p.vel = v3(0, 0, 0);
			return p;
		}
		void smoke( const V3& pos, float life, float size, float grow, float shade, float a )
		{
			Puff& p = add(0, pos, life, size, grow, shade, shade * 0.96f, shade * 0.92f, a);
			p.vel = v3(rnd(16.0f, 34.0f), rnd(-6.0f, 10.0f), rnd(46.0f, 74.0f));
		}
		void blast( const V3& pos, float size )
		{
			add(2, pos, 0.55f, size * 5.0f, 0.0f, 1.0f, 0.62f, 0.26f, 0.95f);
			add(1, v3(pos.x, pos.y, pos.z + size * 0.35f), rnd(0.8f, 1.1f), size * 1.5f, size * 0.7f, 1, 1, 1, 1);
			if (size > 60.0f) add(4, pos, 0.45f, size * 0.8f, size * 7.0f, 1.0f, 0.75f, 0.5f, 0.4f);
			for (int i = 0; i < (size > 60.0f ? 4 : 2); ++i)
				smoke(v3(pos.x + rnd(-0.4f, 0.4f) * size, pos.y + rnd(-0.4f, 0.4f) * size, pos.z + size * 0.4f), rnd(2.4f, 4.6f), size * rnd(0.8f, 1.3f), size * 0.35f, rnd(0.16f, 0.32f), 0.62f);
		}
		void flash( const V3& pos, float size ) { add(3, pos, 0.14f, size, 0.0f, 1.0f, 0.86f, 0.55f, 1.0f); add(2, pos, 0.22f, size * 2.2f, 0.0f, 1.0f, 0.6f, 0.25f, 0.7f); }

		static V3 road( int lane, float s, bool *seen )
		{
			float t = s / MB_LEN[lane] * 96.0f;
			t = t < 0.0f ? 0.0f : t > 95.99f ? 95.99f : t;
			const int i = (int)t;
			const float *a = MB_LANE[lane][i], *b = MB_LANE[lane][i + 1];
			if (seen) *seen = a[3] + b[3] > 0.5f;
			return v3(mix(a[0], b[0], t - i), mix(a[1], b[1], t - i), mix(a[2], b[2], t - i));
		}

		void spawnUnits( float dt )
		{
			for (int l = 0; l < 3; ++l)
				for (int s = 0; s < 2; ++s)
				{
					if ((m_spawn[l][s] -= dt) > 0.0f) continue;
					int alive = 0, freeOne = -1;
					bool room = true;
					for (int i = 0; i < MAX_UNITS; ++i)
						if (!m_units[i].on) freeOne = i;
						else if (m_units[i].lane == l && m_units[i].side == s && m_units[i].hp > 0)
						{
							++alive;
							if ((s ? MB_LEN[l] - m_units[i].s : m_units[i].s) < 230.0f) room = false;
						}
					m_spawn[l][s] = rnd(2.2f, 6.0f);
					if (alive >= 5 || !room || freeOne < 0) continue;
					Unit& u = m_units[freeOne];
					u.on = true; u.lane = l; u.side = s; u.hp = 3; u.burn = 0.0f; u.reload = rnd(0.5f, 2.0f);
					u.kind = (s ? 3 : 0) + (int)(rnd() * 2.99f);
					u.s = s ? MB_LEN[l] - 5.0f : 5.0f;
					u.speed = rnd(78.0f, 96.0f);
					u.heading = 0.0f;
				}
		}

		void moveUnit( Unit& u, float dt )
		{
			if (u.hp <= 0)
			{
				if ((u.burn -= dt) <= 0.0f) { u.on = false; return; }
				if (rnd() < dt * 5.0f) smoke(v3(u.pos.x, u.pos.y, u.pos.z + 26.0f), rnd(2.0f, 4.0f), 40.0f, 26.0f, 0.12f, 0.6f);
				if (rnd() < dt * 7.0f) add(2, v3(u.pos.x, u.pos.y, u.pos.z + 16.0f), 0.3f, rnd(90.0f, 150.0f), 0.0f, 1.0f, 0.45f, 0.12f, 0.7f);
				return;
			}
			const float dir = u.side ? -1.0f : 1.0f;
			float gap = 1e9f, foe = 1e9f;
			Unit *enemy = nullptr;
			for (int i = 0; i < MAX_UNITS; ++i)
			{
				Unit& o = m_units[i];
				if (!o.on || &o == &u || o.lane != u.lane) continue;
				const float ahead = (o.s - u.s) * dir;
				if (o.side == u.side) { if (o.hp > 0 && ahead > 0.0f && ahead < gap) gap = ahead; }
				else if (o.hp > 0 && ahead > -60.0f && ahead < foe) { foe = ahead; enemy = &o; }
			}
			if (gap > 215.0f && foe > 560.0f) u.s += dir * u.speed * dt;
			if (u.s < 0.0f || u.s > MB_LEN[u.lane]) { u.on = false; return; }		// drove into the base of the enemy
			u.pos = road(u.lane, u.s, &u.seen);
			const V3 to = road(u.lane, u.s + dir * 45.0f, nullptr);
			if (fabsf(to.x - u.pos.x) + fabsf(to.y - u.pos.y) > 4.0f) u.heading = atan2f(to.y - u.pos.y, to.x - u.pos.x);
			// a column does not drive in one line
			const float aside = ((int)(&u - m_units) % 3 - 1) * 20.0f;
			u.pos.x -= sinf(u.heading) * aside; u.pos.y += cosf(u.heading) * aside;
			if ((u.reload -= dt) <= 0.0f && enemy && foe < 900.0f)
			{
				u.reload = rnd(1.1f, 2.9f);
				const V3 muzzle = v3(u.pos.x + cosf(u.heading) * 75.0f, u.pos.y + sinf(u.heading) * 75.0f, u.pos.z + 30.0f);
				flash(muzzle, 95.0f);
				const bool miss = rnd() < 0.45f;
				V3 aim = v3(enemy->pos.x, enemy->pos.y, enemy->pos.z + 14.0f);
				if (miss) { aim.x += rnd(-110.0f, 110.0f); aim.y += rnd(-110.0f, 110.0f); aim.z = ground(aim.x, aim.y); }
				Shell *s = fire(0, u.side, muzzle, aim, 0.28f, 10.0f);
				if (s) s->flyer = miss ? -1 : (int)(enemy - m_units);
			}
		}

		Shell *fire( int kind, int side, const V3& a, const V3& b, float life, float arc )
		{
			for (int i = 0; i < MAX_SHELLS; ++i)
				if (!m_shells[i].on)
				{
					Shell& s = m_shells[i];
					s.on = true; s.kind = kind; s.side = side; s.flyer = -1; s.t = 0.0f; s.life = life; s.arc = arc; s.trail = 0.0f; s.a = a; s.b = b;
					return &s;
				}
			return nullptr;
		}
		static V3 onWay( const Shell& s, float t ) { V3 p = mix(s.a, s.b, t); p.z += s.arc * 4.0f * t * (1.0f - t); return p; }

		void moveShell( Shell& s, float dt )
		{
			if (s.kind == 2 && s.flyer >= 0 && m_flyers[s.flyer].on) s.b = m_flyers[s.flyer].pos;
			s.t += dt / s.life;
			if (s.kind != 0 && (s.trail -= dt) <= 0.0f && s.t < 1.0f)
			{
				s.trail = 0.028f;
				Puff& p = add(0, onWay(s, s.t), s.kind == 3 ? 0.8f : 2.4f, 17.0f, 16.0f, 0.92f, 0.90f, 0.86f, 0.62f);
				p.vel = v3(12.0f, 3.0f, 4.0f);
			}
			if (s.t < 1.0f) return;
			s.on = false;
			if (s.kind == 0)
			{
				Unit *u = s.flyer >= 0 ? &m_units[s.flyer] : nullptr;
				if (u && u->on && u->hp > 0 && --u->hp <= 0) { u->burn = rnd(5.0f, 9.0f); blast(u->pos, 85.0f); }
				else blast(s.b, 34.0f);
			}
			else if (s.kind == 2)
			{
				Flyer *f = s.flyer >= 0 ? &m_flyers[s.flyer] : nullptr;
				if (f && f->on && f->hit) { blast(f->pos, 105.0f); f->on = false; }
				else blast(s.b, 60.0f);
			}
			else
			{
				blast(s.b, s.kind == 1 ? rnd(80.0f, 125.0f) : 48.0f);
				for (int i = 0; i < MAX_UNITS; ++i)
				{
					Unit& u = m_units[i];
					const float dx = u.pos.x - s.b.x, dy = u.pos.y - s.b.y;
					if (u.on && u.hp > 0 && u.side != s.side && dx * dx + dy * dy < 95.0f * 95.0f && --u.hp <= 0) u.burn = rnd(5.0f, 9.0f);
				}
			}
		}

		/// a place where the enemy is: his column or his half of the map
		V3 target( int side )
		{
			for (int k = 0; k < 6 && rnd() < 0.85f; ++k)
			{
				const Unit& u = m_units[(int)(rnd() * (MAX_UNITS - 0.01f))];
				if (u.on && u.hp > 0 && u.side != side) return v3(u.pos.x + rnd(-60.0f, 60.0f), u.pos.y + rnd(-60.0f, 60.0f), u.pos.z);
			}
			const float x = rnd(2700.0f, 3700.0f), y = rnd(500.0f, 4100.0f);
			const V3 p = side ? v3(4600.0f - x, 4600.0f - y, 0.0f) : v3(x, y, 0.0f);
			return v3(p.x, p.y, ground(p.x, p.y));
		}

		void artillery( float dt )
		{
			if ((m_salvo -= dt) > 0.0f) return;
			// a salvo of three rockets from one battery, then the turn of the other side
			static const float FROM[2][2] = { { 380.0f, 2600.0f }, { 560.0f, 1800.0f } };
			const int side = m_salvoSide / 3 % 2, gun = m_salvoSide / 6 % 2;
			V3 a = v3(FROM[gun][0], FROM[gun][1], 0.0f);
			if (side) a = v3(4600.0f - a.x, 4600.0f - a.y, 0.0f);
			a.z = ground(a.x, a.y) + 35.0f;
			const V3 b = target(side);
			const float dx = b.x - a.x, dy = b.y - a.y, distant = sqrtf(dx * dx + dy * dy);
			fire(1, side, a, b, distant / 1050.0f, distant * 0.20f);
			flash(a, 130.0f);
			for (int i = 0; i < 3; ++i) smoke(a, 1.6f, 45.0f, 40.0f, 0.8f, 0.5f);
			m_salvo = ++m_salvoSide % 3 ? 0.38f : rnd(1.0f, 2.4f);
		}

		Flyer *fly( int side, int kind, const V3& a, const V3& b, float speed )
		{
			for (int i = 0; i < MAX_FLYERS; ++i)
				if (!m_flyers[i].on)
				{
					Flyer& f = m_flyers[i];
					const float dx = b.x - a.x, dy = b.y - a.y;
					f.on = true; f.side = side; f.kind = kind; f.t = 0.0f; f.life = sqrtf(dx * dx + dy * dy) / speed; f.a = a; f.b = b; f.pos = a; f.hit = false;
					f.reload = rnd(0.6f, 1.6f); f.sway = rnd(-260.0f, 260.0f); f.heading = atan2f(dy, dx); f.height = 0.0f; f.turn = 0.0f;
					return &f;
				}
			return nullptr;
		}

		void air( float dt )
		{
			if ((m_planes -= dt) <= 0.0f)
			{
				m_planes = rnd(4.5f, 8.0f);
				const int side = rnd() < 0.5f ? 0 : 1;
				float y0 = rnd(900.0f, 3700.0f), y1 = rnd(900.0f, 3700.0f);
				const float x0 = side ? 5100.0f : -500.0f, x1 = side ? -500.0f : 5100.0f, back = side ? 150.0f : -150.0f, sway = rnd(-300.0f, 300.0f);
				for (int i = 0; i < 2; ++i)
					if (Flyer *f = fly(side, side ? 7 : 6, v3(x0 + i * back, y0 + i * 130.0f, 430.0f), v3(x1 + i * back, y1 + i * 130.0f, 430.0f), 900.0f)) f->sway = sway;
			}
			if ((m_heli -= dt) <= 0.0f)
			{
				m_heli = rnd(8.0f, 14.0f);
				const int side = rnd() < 0.5f ? 0 : 1;
				const float y = rnd(700.0f, 3900.0f);
				fly(side, side ? 9 : 8, side ? v3(4300.0f, 4600.0f - 2350.0f, 210.0f) : v3(300.0f, 2350.0f, 210.0f), side ? v3(900.0f, y, 230.0f) : v3(3700.0f, y, 230.0f), 210.0f);
			}
			for (int i = 0; i < MAX_FLYERS; ++i)
			{
				Flyer& f = m_flyers[i];
				if (!f.on) continue;
				f.t += dt / f.life;
				if (f.t >= 1.0f) { f.on = false; continue; }
				const V3 was = f.pos;
				f.pos = mix(f.a, f.b, f.t);
				f.pos.y += f.sway * sinf(f.t * 3.14159265f);
				if (f.t > 0.01f && dt > 0.0f) f.heading = atan2f(f.pos.y - was.y, f.pos.x - was.x);
				const bool over = f.side ? f.pos.x < 2500.0f : f.pos.x > 2100.0f;
				if (!inside(f.pos) || (f.reload -= dt) > 0.0f) continue;
				f.reload = f.kind < 8 ? rnd(0.5f, 1.4f) : rnd(0.9f, 2.2f);
				if (over && !f.hit && rnd() < (f.kind < 8 ? 0.45f : 0.22f))
				{
					// the launcher on the nearest gate tower of the other side answers
					static const float GATE[3][2] = { { 962.0f, 2310.0f }, { 566.0f, 3040.0f }, { 693.0f, 1542.0f } };
					float best = 1e12f;
					V3 from = v3(0, 0, 0);
					for (int k = 0; k < 3; ++k)
					{
						const float gx = f.side ? GATE[k][0] : 4600.0f - GATE[k][0], gy = f.side ? GATE[k][1] : 4600.0f - GATE[k][1];
						const float dx = gx - f.pos.x, dy = gy - f.pos.y, d = dx * dx + dy * dy;
						if (d < best) { best = d; from = v3(gx, gy, ground(gx, gy) + 70.0f); }
					}
					if (Shell *s = fire(2, 1 - f.side, from, f.pos, 0.5f + sqrtf(best) / 1700.0f, 90.0f)) { s->flyer = i; f.hit = rnd() < 0.6f; }
					flash(from, 120.0f);
				}
				if (over || f.kind >= 8)
				{
					const V3 to = target(f.side);
					const float dx = to.x - f.pos.x, dy = to.y - f.pos.y;
					if (dx * dx + dy * dy < 1300.0f * 1300.0f && dx * cosf(f.heading) + dy * sinf(f.heading) > -200.0f) fire(3, f.side, f.pos, to, 0.9f, 0.0f);
				}
			}
		}

		/// houses and woods that burn all the time
		void fires( float dt )
		{
			static const float AT[7][2] = { { 2950.0f, 3480.0f }, { 3150.0f, 2050.0f }, { 2830.0f, 1150.0f }, { 3480.0f, 1500.0f }, { 1750.0f, 2560.0f }, { 1880.0f, 1330.0f }, { 3400.0f, 3900.0f } };
			for (int i = 0; i < 7; ++i)
			{
				const V3 p = v3(AT[i][0], AT[i][1], ground(AT[i][0], AT[i][1]) + 20.0f);
				if (rnd() < dt * 2.6f) smoke(v3(p.x + rnd(-25.0f, 25.0f), p.y + rnd(-25.0f, 25.0f), p.z + 30.0f), rnd(4.5f, 7.5f), 50.0f, 26.0f, rnd(0.08f, 0.17f), 0.75f);
				if (rnd() < dt * 6.0f) add(2, p, 0.45f, rnd(120.0f, 230.0f), 0.0f, 1.0f, 0.42f, 0.10f, 0.75f);
			}
		}

		void shell( Canvas& c, const Shell& s )
		{
			const float t = s.t < 0.0f ? 0.0f : s.t;
			const V3 p = onWay(s, t);
			if (s.kind == 0)
			{
				const V3 q = onWay(s, t > 0.3f ? t - 0.3f : 0.0f);
				float x0, y0, x1, y1;
				const float k = m_camera.project(p, &x0, &y0);
				m_camera.project(q, &x1, &y1);
				const float r = s.side ? 1.0f : 1.0f, g = s.side ? 0.42f : 0.88f, b = s.side ? 0.25f : 0.45f;
				c.line(x1, y1, x0, y0, 14.0f * k, r, g, b, 0.95f);
				at(c, FX_GLOW, p, 110.0f, 110.0f, r, g, b, 1.0f, true);
				return;
			}
			at(c, FX_GLOW, p, s.kind == 3 ? 110.0f : 170.0f, s.kind == 3 ? 110.0f : 170.0f, 1.0f, 0.66f, 0.35f, 1.0f, true);
			at(c, FX_STAR, p, 130.0f, 130.0f, 1.0f, 0.95f, 0.8f, 1.0f, true);
		}
	};
}
