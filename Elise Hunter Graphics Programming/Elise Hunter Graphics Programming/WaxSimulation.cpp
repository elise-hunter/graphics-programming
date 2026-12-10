#include "WaxSimulation.h"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <algorithm>

// Moved here from lamp_glass.frag, where it ran once per pixel. The logic is the
// same line for line; the GLSL built-ins it used are written out below.

static const float PI = 3.14159265f;

// the heat cycle, as fractions of one blob's cycle (see heatCycle)
static const float RISE_END = 0.55f;
static const float TOP_END = 0.70f;
static const float FALL_END = 0.90f;

static float fract(float x) { return x - std::floor(x); }
static float clamp01(float x) { return std::min(std::max(x, 0.0f), 1.0f); }
static float mix(float a, float b, float t) { return a + (b - a) * t; }
static float smoothstep(float e0, float e1, float x)
{
	const float t = clamp01((x - e0) / (e1 - e0));
	return t * t * (3.0f - 2.0f * t);
}

// A pseudo-random 0..1 from a float, by mixing its bits with an integer hash
// (Chris Wellons' "lowbias32", nullprogram.com/blog/2018/07/31). It replaces the
// usual fract(sin(x) * 43758.5453) one-liner, whose answer depends on how exactly
// each GPU computes sin of a large number: this gives the same bits on any CPU or
// GPU, so the CPU and a shader agree to the last digit.
static float hash(float n)
{
	std::uint32_t h;
	std::memcpy(&h, &n, sizeof h); // the float's bits, like GLSL's floatBitsToUint
	h ^= h >> 16;
	h *= 0x7feb352dU;
	h ^= h >> 15;
	h *= 0x846ca68bU;
	h ^= h >> 16;
	return (float)(h >> 8) / 16777216.0f; // top 24 bits: exact in a float, 0 up to just under 1
}

// smooth 1D value noise, for the irregular heat cycle
static float noise1(float x)
{
	const float i = std::floor(x), f = fract(x);
	return mix(hash(i), hash(i + 1.0f), f * f * (3.0f - 2.0f * f));
}

static float bottleRadius(const BottleShape& bottle, float y)
{
	return bottle.radiusAt(clamp01((y - bottle.bottomY) / bottle.height));
}

// One blob cycle, f = 0..1:
// 0.00-0.55 rise: heated by the bulb, lifts slowly and eases to a stop
// 0.55-0.70 top:  rests under the cap, flattens and cools
// 0.70-0.90 fall: drops, faster than it rose
// 0.90-1.00 pool: rests at the bottom, warming up again
// height 0 (bottom)..1 (top); rising = vertical speed, -1 (fastest fall)..1; spread 0..1 = how flat at the top.
static void heatCycle(float f, float& height, float& rising, float& spread)
{
	const float SPEED_SCALE = 1.0f / 7.5f; // the fall's top speed (1.5 / 0.2) becomes -1
	spread = 0.0f;
	if (f < RISE_END)
	{
		const float u = f / RISE_END;
		height = mix(u, u * u * (3.0f - 2.0f * u), 0.7f);
		rising = mix(1.0f, 6.0f * u * (1.0f - u), 0.7f) / RISE_END * SPEED_SCALE;
	}
	else if (f < TOP_END)
	{
		const float u = (f - RISE_END) / (TOP_END - RISE_END);
		height = 1.0f;
		rising = 0.0f;
		spread = std::sin(PI * u);
	}
	else if (f < FALL_END)
	{
		const float u = (f - TOP_END) / (FALL_END - TOP_END);
		height = 1.0f - u * u * (3.0f - 2.0f * u);
		rising = -6.0f * u * (1.0f - u) / (FALL_END - TOP_END) * SPEED_SCALE;
	}
	else
	{
		height = 0.0f;
		rising = 0.0f;
	}
}

// One blob: where it is now, how big, how fast it is moving (-1..1), how far it has
// flattened at the top, where it is in its cycle (f) and how warm it is (lift, 0 pooled .. 1).
static void blob(const BottleShape& bottle, float time, float heat, float settle, const glm::vec3& lag,
                 int i, glm::vec3& centre, float& radius, float& rising, float& spread, float& f, float& lift)
{
	const float fi = (float)i;
	const float glassBottom = bottle.bottomY;
	const float glassHeight = bottle.height;
	const float glassWall = bottle.wall;

	// each blob has its own slow period, and noise in the phase so the cycles drift
	// in and out of step instead of repeating like clockwork
	const float speed = 0.04f + 0.03f * hash(fi + 0.5f);   // cycles per second
	const float phase = time * speed + hash(fi + 3.1f) + 0.25f * noise1(time * 0.05f + fi * 1.9f);
	f = fract(phase);

	float height;
	heatCycle(f, height, rising, spread);
	// a little wobble on the way up and down, none while resting
	const float moving = smoothstep(0.0f, 0.1f, height) * (1.0f - spread);
	height = clamp01(height + 0.06f * (noise1(time * 0.3f + fi * 5.7f) - 0.5f) * moving);

	// how hot this blob is: each one needs a bit more heat before it leaves the pool,
	// so after switching on they set off one by one
	lift = smoothstep(0.35f + 0.06f * fi, 0.7f + 0.05f * fi, heat);
	rising *= lift;
	spread *= lift;

	const float yLow = glassBottom + 0.25f;
	const float yHigh = glassBottom + glassHeight - 0.35f;
	const float yPool = glassBottom + 0.10f;
	float y = mix(yPool, mix(yLow, yHigh, height), lift);

	// cold blobs left in the pool melt into it as it settles
	const float cold = settle * (1.0f - lift);
	y -= 0.05f * cold;

	radius = mix(0.085f, 0.15f, hash(fi + 1.7f)) * mix(0.75f, 1.0f, lift) * (1.0f - 0.75f * cold);
	radius *= 1.0f + 0.2f * spread;   // spreads out as it flattens

	// drift around the bottle, kept clear of the glass at this height
	const float room = std::max(bottleRadius(bottle, y) - glassWall - radius * 0.9f, 0.0f);
	const float angle = fi * 2.39996f + 1.5f * noise1(time * 0.08f + fi * 3.3f);
	const float wander = std::min((0.2f + 0.6f * hash(fi + 5.0f)) * room, room);
	centre = glm::vec3(std::cos(angle) * wander, y, std::sin(angle) * wander);

	// Response to movement: the wax lags behind the lamp. Blobs high up swing
	// further than the pool, like the free end of a pendulum.
	const float h = clamp01((y - glassBottom) / glassHeight);
	centre.x += lag.x * (0.35f + 0.9f * h);
	centre.z += lag.z * (0.35f + 0.9f * h);
}

WaxShape WaxSimulation::compute(const BottleShape& bottle, float time, float heat, float settle,
                                const glm::vec3& lag, const glm::vec3& lagVelocity)
{
	WaxShape w;
	const float glassBottom = bottle.bottomY;

	// The pool at the bottom: wide and flat while hot. Just after switching off the
	// sunken blobs heap it up into a mound; as it cools it settles flatter and wider.
	const float hot = smoothstep(0.3f, 0.9f, heat);
	const float poolRadius = bottleRadius(bottle, glassBottom + 0.1f) - bottle.wall;
	const float coldWidth = mix(0.85f, 1.06f, settle);
	const float coldHeight = mix(0.26f, 0.15f, settle);
	const float width = poolRadius * mix(coldWidth, 1.0f, hot);
	w.poolCentre = glm::vec3(lag.x * 0.3f, glassBottom + 0.02f, lag.z * 0.3f);
	w.poolScale = glm::vec3(width, mix(coldHeight, 0.12f, hot), width);

	// stretch along the slosh: the faster the wax swings, the longer the blobs
	const float swing = std::sqrt(lagVelocity.x * lagVelocity.x + lagVelocity.z * lagVelocity.z);
	w.swingDir = swing > 1e-4f ? glm::vec3(lagVelocity.x, 0.0f, lagVelocity.z) / swing : glm::vec3(1.0f, 0.0f, 0.0f);
	w.swingStretch = 1.0f + std::min(swing * 0.6f, 0.7f);

	const float yPool = glassBottom + 0.10f;
	for (int i = 0; i < WaxShape::BLOB_COUNT; i++)
	{
		glm::vec3 centre;
		float radius, rising, spread, f, lift;
		blob(bottle, time, heat, settle, lag, i, centre, radius, rising, spread, f, lift);
		// moving blobs are drawn out vertically, like real wax in a column of rising
		// liquid; resting under the cap they spread out flat
		w.scaleY[i] = (1.0f + 0.6f * spread) / (1.0f + 0.45f * std::abs(rising));

		if (i % 2 == 0)
		{
			// Pinch-off: early in the rise a droplet hangs from the bottom of the blob and
			// stretches it into a pear. It lags further behind until the smooth minimum
			// can no longer bridge the gap: the neck thins and breaks, and the droplet,
			// too small to keep its heat, sinks back into the pool and melts in.
			const int c = WaxShape::BLOB_COUNT + i / 2;
			const float hang = radius * 0.8f * smoothstep(0.03f, 0.14f, f);
			const float drop = std::pow(smoothstep(0.12f, RISE_END * 0.9f, f), 1.6f);   // 0 attached .. 1 back in the pool
			const glm::vec3 child(centre.x * mix(1.0f, 0.6f, drop), mix(centre.y - hang, yPool, drop), centre.z * mix(1.0f, 0.6f, drop));
			const float childRadius = radius * 0.55f * lift
			                        * smoothstep(0.0f, 0.08f, f) * (1.0f - smoothstep(RISE_END * 0.9f, RISE_END, f));
			w.spheres[c] = glm::vec4(child, childRadius);
			w.scaleY[c] = 1.0f / (1.0f + 1.6f * drop * (1.0f - drop));   // stretched while it falls

			// the parent is a little smaller once the droplet has gone, and takes it back
			// from the pool while it rests at the bottom
			radius *= 1.0f - 0.12f * drop * lift * (1.0f - smoothstep(FALL_END, 1.0f, f));
		}
		w.spheres[i] = glm::vec4(centre, radius);
	}
	return w;
}
