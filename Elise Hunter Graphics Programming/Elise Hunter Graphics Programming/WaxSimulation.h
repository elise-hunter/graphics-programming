#pragma once
#include <glm\glm.hpp>
#include "LampGeometry.h"

// The shape of the wax at one moment: where each blob is, how big and how
// stretched, plus the pool at the bottom. Worked out once per frame on the CPU and
// sent to lamp_glass.frag as uniforms. The shader used to work all of this out for
// every pixel of the glass, although every pixel got the same answer.
//
// Spheres 0..5 are the blobs, 6..8 the droplets blobs 0, 2 and 4 shed on the way up.
struct WaxShape
{
	static const int BLOB_COUNT = 6;
	static const int CHILD_COUNT = 3;
	static const int SPHERE_COUNT = BLOB_COUNT + CHILD_COUNT; // SPHERE_COUNT in lamp_glass.frag

	glm::vec4 spheres[SPHERE_COUNT]; // centre in lamp space (xyz), radius (w)
	float scaleY[SPHERE_COUNT]; // < 1 draws the sphere out vertically, > 1 flattens it
	glm::vec3 poolCentre;
	glm::vec3 poolScale; // pool radius in x and z, height in y
	glm::vec3 swingDir; // the slosh's direction, lamp space
	float swingStretch; // how far the blobs stretch along it
};

namespace WaxSimulation
{
	// time: seconds. heat and settle: LampController's. lag and lagVelocity: the
	// spring-damper's offset and velocity, already turned into lamp space.
	WaxShape compute(const BottleShape& bottle, float time, float heat, float settle,
	                 const glm::vec3& lag, const glm::vec3& lagVelocity);
}
