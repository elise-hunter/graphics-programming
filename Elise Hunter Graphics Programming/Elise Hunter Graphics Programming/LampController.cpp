#include "LampController.h"
#include <glm\gtx\transform.hpp>
#include <algorithm>
#include <cmath>

// ROYGBIV
static const int COLOUR_COUNT = 7;
static const glm::vec3 COLOURS[COLOUR_COUNT] = {
	{ 1.00f, 0.12f, 0.08f }, // red
	{ 1.00f, 0.45f, 0.05f }, // orange
	{ 1.00f, 0.85f, 0.10f }, // yellow
	{ 0.15f, 0.90f, 0.25f }, // green
	{ 0.10f, 0.45f, 1.00f }, // blue
	{ 0.35f, 0.15f, 0.90f }, // indigo
	{ 0.75f, 0.25f, 1.00f }, // violet
};
static const char* COLOUR_NAMES[COLOUR_COUNT] = { "red", "orange", "yellow", "green", "blue", "indigo", "violet" };
static const float COLOUR_FADE_SECONDS = 0.5f;

// movement on the table
static const float MOVE_SPEED = 1.8f; // units per second
static const float FAST_MOVE_SPEED = 4.5f; // shift held: fast enough to shake
static const float MOVE_RESPONSE = 7.0f; // how quickly the lamp reaches the speed (1/s)

// spring-damper. k sets how fast the wax sloshes back (about 1.5 Hz here),
// damping ratio < 1 so it overshoots and settles like a liquid.
static const float SPRING_K = 90.0f;
static const float DAMPING_RATIO = 0.25f;
static const float SPRING_STEP = 1.0f / 240.0f; // fixed substep, stable at any frame rate
static const float MAX_LAG = 0.45f;
static const float SHAKE_LIMIT = 0.34f; // lag past this breaks the lamp

// on/off
static const float SWITCH_SECONDS = 1.5f; // glow fades in/out over this
static const float WARM_UP_SECONDS = 9.0f; // heat 0 -> 1 when on
static const float COOL_SECONDS = 5.0f; // heat 1 -> 0 when off
static const float SETTLE_SECONDS = 14.0f; // once cold, the pool takes this long to spread flat
static const float UNSETTLE_SECONDS = 4.0f; // and heaps back up this fast as it warms

// explode sequence
static const float EXPLODE_OUT = 1.1f; // seconds to fly apart
static const float EXPLODE_HOLD = 0.6f; // seconds in pieces
static const float EXPLODE_BACK = 1.6f; // seconds to rebuild

static float smooth01(float t)
{
	t = std::min(std::max(t, 0.0f), 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

LampController::LampController()
{
	pos = vel = acceleration = glm::vec3(0.0f);
	input = glm::vec2(0.0f);
	inputFast = false;
	boundsMin = glm::vec2(-1e9f);
	boundsMax = glm::vec2(1e9f);
	lag = lagVelocity = glm::vec3(0.0f);
	colourIndex = 0;
	fromColour = currentColour = COLOURS[0];
	colourFade = COLOUR_FADE_SECONDS;
	switchedOn = true;
	on = 1.0f;
	wax = 0.0f; // starts cold: the first warm-up shows on launch
	settled = 1.0f; // and it has been off long enough for the pool to lie flat
	explodeTime = -1.0f;
}

void LampController::setMoveInput(const glm::vec2& direction, bool fast)
{
	input = direction;
	if (glm::length(input) > 1.0f)
		input = glm::normalize(input);
	inputFast = fast;
}

void LampController::toggleOn()
{
	switchedOn = !switchedOn;
}

void LampController::nextColour()
{
	fromColour = currentColour; // fade from wherever the last fade had got to
	colourIndex = (colourIndex + 1) % COLOUR_COUNT;
	colourFade = 0.0f;
}

const char* LampController::colourName() const
{
	return COLOUR_NAMES[colourIndex];
}

void LampController::explode()
{
	if (explodeTime < 0.0f)
		explodeTime = 0.0f;
}

float LampController::explodeAmount() const
{
	if (explodeTime < 0.0f)
		return 0.0f;
	if (explodeTime < EXPLODE_OUT)
		return smooth01(explodeTime / EXPLODE_OUT);
	if (explodeTime < EXPLODE_OUT + EXPLODE_HOLD)
		return 1.0f;
	return 1.0f - smooth01((explodeTime - EXPLODE_OUT - EXPLODE_HOLD) / EXPLODE_BACK);
}

glm::mat4 LampController::modelMatrix() const
{
	// the lamp leans the way the wax lags, a little: it rocks when stopped hard
	glm::mat4 model = glm::translate(pos);
	const glm::vec3 flatLag(lag.x, 0.0f, lag.z);
	const float lean = glm::length(flatLag);
	if (lean > 1e-4f)
	{
		const glm::vec3 axis = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), flatLag));
		model = model * glm::rotate(lean * 0.12f, axis);
	}
	return model;
}

void LampController::updateMovement(float dt)
{
	const float speed = inputFast ? FAST_MOVE_SPEED : MOVE_SPEED;
	const glm::vec3 targetVel(input.x * speed, 0.0f, input.y * speed);
	const glm::vec3 oldVel = vel;
	vel += (targetVel - vel) * std::min(1.0f, MOVE_RESPONSE * dt);
	pos += vel * dt;

	// hitting the table edge stops the lamp dead: a jolt the wax feels
	for (int axis = 0; axis < 2; axis++)
	{
		const int c = axis == 0 ? 0 : 2;
		const float lo = axis == 0 ? boundsMin.x : boundsMin.y;
		const float hi = axis == 0 ? boundsMax.x : boundsMax.y;
		if (pos[c] < lo) { pos[c] = lo; vel[c] = 0.0f; }
		if (pos[c] > hi) { pos[c] = hi; vel[c] = 0.0f; }
	}

	acceleration = dt > 0.0f ? (vel - oldVel) / dt : glm::vec3(0.0f);
}

// x'' = -k x - c x' - a : the lamp's acceleration pushes the wax the other way,
// the spring pulls it back to the middle and the damper stops it sloshing forever.
void LampController::updateSpring(float dt)
{
	const float c = 2.0f * DAMPING_RATIO * std::sqrt(SPRING_K);
	float remaining = dt;
	while (remaining > 0.0f)
	{
		const float h = std::min(remaining, SPRING_STEP);
		const glm::vec3 force = -SPRING_K * lag - c * lagVelocity - acceleration;
		lagVelocity += force * h; // semi-implicit Euler: velocity first, then position
		lag += lagVelocity * h;
		remaining -= h;
	}
	lag.y = lagVelocity.y = 0.0f; // the lamp only moves on the table

	if (glm::length(lag) > SHAKE_LIMIT)
		explode(); // shaken too hard
	if (glm::length(lag) > MAX_LAG)
		lag = glm::normalize(lag) * MAX_LAG;
}

void LampController::update(float dt)
{
	dt = std::min(dt, 0.1f); // a long stall (dragging the window) must not fling the wax

	updateMovement(dt);
	updateSpring(dt);

	colourFade += dt;
	currentColour = glm::mix(fromColour, COLOURS[colourIndex], smooth01(colourFade / COLOUR_FADE_SECONDS));

	// the glow follows the switch over a second and a half
	const float target = switchedOn ? 1.0f : 0.0f;
	const float step = dt / SWITCH_SECONDS;
	on = on < target ? std::min(target, on + step) : std::max(target, on - step);

	// heat follows the glow, slowly: the wax only rises once it has warmed up
	if (switchedOn)
		wax = std::min(1.0f, wax + dt * on / WARM_UP_SECONDS);
	else
		wax = std::max(0.0f, wax - dt / COOL_SECONDS);

	// The off state: when the blobs have sunk, the heap they make slowly spreads into
	// a flat, wide pool. Warming up undoes it before the first blob leaves.
	if (!switchedOn && wax < 0.3f)
		settled = std::min(1.0f, settled + dt / SETTLE_SECONDS);
	else if (switchedOn)
		settled = std::max(0.0f, settled - dt * on / UNSETTLE_SECONDS);

	if (explodeTime >= 0.0f)
	{
		explodeTime += dt;
		if (explodeTime > EXPLODE_OUT + EXPLODE_HOLD + EXPLODE_BACK)
			explodeTime = -1.0f;
	}
}
