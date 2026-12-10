#pragma once
#include <vector>
#include <glm\glm.hpp>
#include "Mesh.h"

// The lamp is built in code: each part is a 2D profile (radius, height) spun
// around the y axis. Lamp space: y up, the base sits on y = 0.

// One point on a profile. v is the texture coordinate up the part, given per
// point so a part can spend its texture on the side that shows.
struct ProfilePoint
{
	float radius;
	float y;
	float v;
};

// The glass. The same numbers go to lamp_glass.frag as uniforms, so the mesh
// and the raymarched inside always have the same shape.
struct BottleShape
{
	float bottomY = 0.98f; // where the glass leaves the base
	float height = 2.22f;
	float radiusBottom = 0.30f;
	float radiusTop = 0.20f;
	float bulge = 0.20f; // extra radius at the widest point
	float bulgePower = 0.7f; // < 1 moves the widest point down, like a real lamp
	float wall = 0.025f; // glass thickness: the wax stays inside radius - wall

	// t = 0 at the bottom of the glass, 1 at the top
	float radiusAt(float t) const;
	float topY() const { return bottomY + height; }
};

namespace LampGeometry
{
	// segments: slices around the axis. smooth: average normals between profile
	// segments (glass) or keep each segment flat for sharp edges (base, cap).
	void buildLathe(Mesh& mesh, const std::vector<ProfilePoint>& profile, int segments, bool smooth);

	void buildBase(Mesh& mesh);
	void buildGlass(Mesh& mesh, const BottleShape& shape);
	void buildCap(Mesh& mesh, const BottleShape& shape);

	// a box with its faces pointing in (the room) or out (table parts)
	void appendBox(std::vector<Vertex>& vertices, std::vector<unsigned int>& indices,
		const glm::vec3& minCorner, const glm::vec3& maxCorner, bool facingIn);
	void buildRoom(Mesh& mesh, const glm::vec3& minCorner, const glm::vec3& maxCorner);
	void buildTable(Mesh& mesh, const glm::vec3& topMin, const glm::vec3& topMax, float floorY);
}
