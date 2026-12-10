#pragma once
#include <glm\glm.hpp>

// Everything the lamp does over time, kept on the CPU and sent to the shaders as
// uniforms. No GL calls in here.
class LampController
{
public:
	LampController();

	void update(float dt);

	// input
	void setMoveInput(const glm::vec2& direction, bool fast); // x and z on the table, -1..1
	void toggleOn();
	void nextColour();
	void explode();

	// read by the renderer
	glm::vec3 position() const { return pos; }
	glm::mat4 modelMatrix() const;
	glm::vec3 waxOffset() const { return lag; } // spring-damper lag, world units
	glm::vec3 waxVelocity() const { return lagVelocity; }
	glm::vec3 colour() const { return currentColour; }
	float onAmount() const { return on; } // 0 off .. 1 on, eased
	float heat() const { return wax; } // 0 cold .. 1 hot, lags behind on
	float settle() const { return settled; } // 0 .. 1: the cold pool spreading flat after switching off
	float explodeAmount() const; // 0 whole .. 1 in pieces
	bool isOn() const { return switchedOn; }
	const char* colourName() const;

	// table edges the lamp stays inside
	void setBounds(const glm::vec2& minXZ, const glm::vec2& maxXZ) { boundsMin = minXZ; boundsMax = maxXZ; }

private:
	void updateMovement(float dt);
	void updateSpring(float dt);

	// movement
	glm::vec3 pos, vel;
	glm::vec2 input;
	bool inputFast;
	glm::vec2 boundsMin, boundsMax;
	glm::vec3 acceleration;

	// spring-damper: lag is where the wax sits relative to the lamp
	glm::vec3 lag, lagVelocity;

	// colour
	int colourIndex;
	glm::vec3 fromColour, currentColour;
	float colourFade;   // seconds since the last change

	// on/off and heat
	bool switchedOn;
	float on;
	float wax;
	float settled;

	// explode: seconds into the break-apart-and-rebuild sequence, < 0 when idle
	float explodeTime;
};
