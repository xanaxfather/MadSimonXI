#pragma once

#include "fun_internal.hpp"

#include <cstdio>
#include <string>

// Places, signs and monsters: helpers of the events with rules of their own, from
// events_odd.cpp, events_lucky.cpp, events_silly.cpp and events_weird.cpp.

namespace Chaos::Odd
{
	using namespace Chaos::Fun;

	const Vector Up(0.0f, 0.0f, 1.0f);

	template <typename T, size_t N>
	const T &Pick(const T (&list)[N], unsigned index) { return list[index % N]; }

	inline unsigned Seed(const Run_t &r) { return static_cast<unsigned>(r.seed); }
	inline float FlatDistance(const Vector &a, const Vector &b) { return Vector(a.x - b.x, a.y - b.y, 0.0f).Length(); }
	inline float Speed() { return Me()->v.velocity.Length2D(); }
	inline bool IsHeld(int key) { return (Buttons() & key) != 0; }

	inline Vector Feet()
	{
		return Me()->v.origin - Vector(0.0f, 0.0f, (Me()->v.flags & FL_DUCKING) ? 18.0f : 36.0f);
	}

	// A direction on the floor, in degrees to the left of where Simon looks
	inline Vector Direction(float angle)
	{
		const float yaw = (Yaw() + angle) / 57.29578f;
		return Vector(cosf(yaw), sinf(yaw), 0.0f);
	}

	// A place on the floor in this direction, seen from Simon, never in a wall.
	inline Vector FloorAt(float angle, float dist)
	{
		const Vector dir = Direction(angle), eyes = Eyes();
		const Vector at = Trace(eyes, eyes + dir * (dist + 24.0f)) - dir * 24.0f;
		return Vector(at.x, at.y, FloorBelow(at));
	}

	// The one of a few random places that is the furthest away
	inline Vector DistantFloor(float dist)
	{
		Vector best = FloorAt(0.0f, dist);
		for (int i = 0; i < 8; i++)
		{
			const Vector at = FloorAt(Random(0.0f, 360.0f), dist);
			if (FlatDistance(at, Feet()) > FlatDistance(best, Feet()))
				best = at;
		}
		return best;
	}

	// Where the keys say he wants to go, zero if nowhere
	inline Vector Wish()
	{
		auto held = [](int key) { return IsHeld(key) ? 1.0f : 0.0f; };
		const Vector wish = FlatForward() * (held(IN_FORWARD) - held(IN_BACK)) + Right() * (held(IN_MOVERIGHT) - held(IN_MOVELEFT));
		return wish.Length() > 0.5f ? wish.Normalize() : Vector(0.0f, 0.0f, 0.0f);
	}

	// Runs faster than the game lets him, in the direction of the keys.
	inline void RunAt(const Run_t &r, float speed)
	{
		HoldVar("sv_maxspeed", 2000.0f);
		const Vector dir = Wish();
		auto &&v = Me()->v.velocity;
		if (OnGround() && dir.Length() > 0.5f)
			v = v + dir * std::clamp(speed - (v.x * dir.x + v.y * dir.y), 0.0f, 4000.0f * r.dt);
	}

	// Where the bullets seem to come from
	inline Vector Muzzle()
	{
		return Eyes() + Forward() * 22.0f + Right() * 7.0f - Vector(0.0f, 0.0f, 8.0f);
	}

	inline void Sparkle(const Vector &at, const Color &color, int count, float speed = 60.0f, bool falls = true)
	{
		for (int i = 0; i < count; i++)
			Spark(at, RandomDir() * speed, color, Random(0.4f, 0.9f), falls);
	}

	// Signs

	inline void Bubble(const Vector &at, const char *text)
	{
		float x, y;
		if (!ToPage(at, x, y))
			return;
		const float w = TextWidth(text, 15) + 20.0f;
		x = std::clamp(x - w / 2.0f, 8.0f, max(8.0f, Width() - w - 8.0f));
		y = std::clamp(y - 34.0f, 60.0f, 460.0f);
		Rect(x, y, w, 26.0f, Color(245, 245, 240), 0.92f);
		Outline(x, y, w, 26.0f, Color(30, 30, 30), 0.9f);
		Rect(x + w / 2.0f - 4.0f, y + 26.0f, 8.0f, 6.0f, Color(245, 245, 240), 0.92f);
		Text(x + 10.0f, y + 4.0f, text, 15, Color(20, 20, 20));
	}

	// Two events can have a box at once: each title keeps its row while it is drawn.
	inline float MeterTop(const char *title)
	{
		static struct { std::string title; float at = 0.0f; } s_rows[3];
		const float now = G::Engine.GetClientTime();
		auto is_used = [&](auto &&row) { return !row.title.empty() && now >= row.at && now - row.at < 0.5f; };
		int found = -1;
		for (int i = 2; i >= 0; i--)
		{
			if (!is_used(s_rows[i]))
				found = i;
		}
		for (int i = 0; i < 3; i++)
		{
			if (is_used(s_rows[i]) && s_rows[i].title == title)
				found = i;
		}
		if (found < 0)
			found = 2;
		s_rows[found] = { title, now };
		return 196.0f + found * 88.0f; // Below the list of events
	}

	// A small box with a title and a bar, on the right
	inline void Meter(const char *title, float part, const Color &color, const char *below = nullptr)
	{
		const float x = Width() - 250.0f, y = MeterTop(title);
		Rect(x, y, 220.0f, 52.0f, Color(18, 18, 22), 0.85f);
		Outline(x, y, 220.0f, 52.0f, Color(0, 0, 0), 0.6f);
		Text(x + 12.0f, y + 6.0f, title, 14, White);
		Rect(x + 12.0f, y + 30.0f, 196.0f, 10.0f, Color(0, 0, 0), 0.8f);
		Rect(x + 12.0f, y + 30.0f, 196.0f * Clamp01(part), 10.0f, color, 1.0f);
		if (below)
			Text(x + 12.0f, y + 58.0f, below, 14, Dim);
	}

	// Monsters

	inline ModelFx_t &Look()
	{
		gFrame.has_models = true;
		return gFrame.models;
	}

	inline bool IsInView(const edict_t *ent)
	{
		return DotProduct((Middle(ent) - Eyes()).Normalize(), Forward()) >= 0.55f;
	}

	inline bool CanReach(const edict_t *ent)
	{
		TraceResult tr;
		G::Server.pfnTraceLine(Eyes(), Middle(ent), ignore_monsters, Me(), &tr);
		return tr.flFraction > 0.98f;
	}

	inline bool IsSeen(const edict_t *ent) { return IsInView(ent) && CanReach(ent); }

	// Stops it for this moment. Has to be repeated on every frame.
	inline void HoldStill(edict_t *ent)
	{
		ent->v.nextthink = max(ent->v.nextthink, Now() + 0.1f);
		ent->v.framerate = 0.0f;
		ent->v.velocity.x = ent->v.velocity.y = 0.0f;
	}

	inline void Release(edict_t *ent)
	{
		if (ent->v.framerate == 0.0f)
			ent->v.framerate = 1.0f;
	}

	// Slides it over the floor, friction would hold it otherwise.
	inline void Slide(edict_t *ent, const Vector &velocity)
	{
		if (ent->v.flags & FL_ONGROUND)
			Toss(ent, Vector(velocity.x, velocity.y, 40.0f));
		else
		{
			ent->v.velocity.x = velocity.x;
			ent->v.velocity.y = velocity.y;
		}
	}

	// Away from Simon, over the floor
	inline Vector Away(const edict_t *ent)
	{
		Vector dir = ent->v.origin - Me()->v.origin;
		dir.z = 0.0f;
		return dir.Length() > 1.0f ? dir.Normalize() : FlatForward();
	}

	inline Vector Head(const edict_t *ent)
	{
		return Vector(ent->v.origin.x, ent->v.origin.y, ent->v.absmin.z + max(ent->v.size.z, 60.0f) + 4.0f);
	}

	// How many of them have died since the last frame. Keeps the list in 'refs'.
	// A body still has half of the health that the monster had.
	inline bool IsDead(const edict_t *ent) { return ent->v.health <= 0.0f || ent->v.deadflag != DEAD_NO; }
	inline int Kills(Run_t &r)
	{
		int dead = 0;
		for (auto &&ref : r.refs)
		{
			auto ent = ref.Get();
			dead += ent && IsDead(ent);
		}
		r.refs.clear();
		for (auto ent : KnownMonsters())
			r.refs.push_back(ent);
		return dead;
	}
}
