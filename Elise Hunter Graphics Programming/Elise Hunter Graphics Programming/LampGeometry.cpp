#include "LampGeometry.h"
#include <cmath>
#include <algorithm>

static const float PI = 3.14159265f;

float BottleShape::radiusAt(float t) const
{
	// a straight taper from bottom to top, plus a sine bulge that peaks low down.
	// Keep in step with bottleRadius() in lamp_glass.frag.
	return radiusBottom + (radiusTop - radiusBottom) * t + bulge * std::sin(PI * std::pow(t, bulgePower));
}

// Normal of the profile segment from a to b, in the (radius, y) plane, pointing out:
// the tangent (dr, dy) turned a quarter to the right.
static glm::vec2 segmentNormal(const ProfilePoint& a, const ProfilePoint& b)
{
	return glm::normalize(glm::vec2(b.y - a.y, -(b.radius - a.radius)));
}

// Split long profile segments so the triangles come out roughly square. Small
// triangles light better and keep the copies shaderGeoText.geom sends along each crack small.
static std::vector<ProfilePoint> subdivide(const std::vector<ProfilePoint>& profile, float maxLength)
{
	std::vector<ProfilePoint> out;
	for (size_t i = 0; i + 1 < profile.size(); i++)
	{
		const ProfilePoint& a = profile[i];
		const ProfilePoint& b = profile[i + 1];
		const float length = glm::length(glm::vec2(b.radius - a.radius, b.y - a.y));
		const int pieces = std::max(1, (int)std::ceil(length / maxLength));
		for (int k = 0; k < pieces; k++)
		{
			const float t = (float)k / pieces;
			out.push_back({ a.radius + (b.radius - a.radius) * t, a.y + (b.y - a.y) * t, a.v + (b.v - a.v) * t });
		}
	}
	out.push_back(profile.back());
	return out;
}

void LampGeometry::buildLathe(Mesh& mesh, const std::vector<ProfilePoint>& sourceProfile, int segments, bool smooth)
{
	std::vector<Vertex> vertices;
	std::vector<unsigned int> indices;

	// a ring of 64 segments is about 0.04 wide at radius 0.4: match that up the profile
	const std::vector<ProfilePoint> profile = subdivide(sourceProfile, 0.06f);
	// hard edges only where the source profile has corners, not between the new points
	std::vector<bool> corner(profile.size(), false);
	for (size_t i = 0, j = 0; i < profile.size() && j < sourceProfile.size(); i++)
		if (profile[i].radius == sourceProfile[j].radius && profile[i].y == sourceProfile[j].y)
		{
			corner[i] = true;
			j++;
		}

	// one ring of segments + 1 vertices (the seam is doubled so u can run 0 to 1)
	auto addRing = [&](const ProfilePoint& p, glm::vec2 normal2d) -> unsigned int
	{
		const unsigned int first = (unsigned int)vertices.size();
		for (int s = 0; s <= segments; s++)
		{
			const float angle = (float)s / segments * 2.0f * PI;
			// angle runs anticlockwise seen from above, which is right to left seen from
			// outside: run u the other way so text on the texture reads forwards
			const float u = 1.0f - (float)s / segments;
			const float c = std::cos(angle), sn = std::sin(angle);
			Vertex v;
			v.position = glm::vec3(p.radius * c, p.y, p.radius * sn);
			v.normal = glm::normalize(glm::vec3(normal2d.x * c, normal2d.y, normal2d.x * sn));
			v.texCoord = glm::vec2(u, p.v);
			vertices.push_back(v);
		}
		return first;
	};

	// quads between ring a and ring b, wound so the outside faces out
	auto joinRings = [&](unsigned int a, unsigned int b)
	{
		for (int s = 0; s < segments; s++)
		{
			const unsigned int a0 = a + s, a1 = a + s + 1;
			const unsigned int b0 = b + s, b1 = b + s + 1;
			indices.push_back(a0); indices.push_back(b0); indices.push_back(a1);
			indices.push_back(a1); indices.push_back(b0); indices.push_back(b1);
		}
	};

	const size_t n = profile.size();
	if (smooth)
	{
		// one ring per point, normal averaged from the segments either side
		std::vector<unsigned int> rings;
		for (size_t i = 0; i < n; i++)
		{
			glm::vec2 normal(0.0f);
			if (i > 0)     normal += segmentNormal(profile[i - 1], profile[i]);
			if (i + 1 < n) normal += segmentNormal(profile[i], profile[i + 1]);
			rings.push_back(addRing(profile[i], glm::normalize(normal)));
		}
		for (size_t i = 0; i + 1 < n; i++)
			joinRings(rings[i], rings[i + 1]);
	}
	else
	{
		// sharp at the source profile's corners: a new ring (with that segment's own
		// normal) starts at every corner, and the points between share one ring each
		unsigned int previous = 0;
		for (size_t i = 0; i + 1 < n; i++)
		{
			const glm::vec2 normal = segmentNormal(profile[i], profile[i + 1]);
			const unsigned int a = (i == 0 || corner[i]) ? addRing(profile[i], normal) : previous;
			const unsigned int b = addRing(profile[i + 1], normal);
			joinRings(a, b);
			previous = b;
		}
	}

	mesh.init(vertices.data(), (unsigned int)vertices.size(), indices.data(), (unsigned int)indices.size());
}

// The base: a cone narrowing upward, a bevelled foot, and a lip the glass sits in.
// The texture's v runs 0 to 1 up the visible side; the underside gets a sliver.
void LampGeometry::buildBase(Mesh& mesh)
{
	const std::vector<ProfilePoint> profile = {
		{ 0.00f, 0.00f, 0.00f }, // centre of the underside
		{ 0.60f, 0.00f, 0.01f },
		{ 0.64f, 0.05f, 0.03f }, // foot bevel
		{ 0.62f, 0.11f, 0.08f },
		{ 0.38f, 0.90f, 0.92f }, // the long tapering side carries the pattern
		{ 0.40f, 0.93f, 0.96f }, // lip
		{ 0.34f, 0.98f, 1.00f },
		{ 0.00f, 0.98f, 1.00f }, // top, hidden under the glass
	};
	buildLathe(mesh, profile, 64, false);
}

void LampGeometry::buildGlass(Mesh& mesh, const BottleShape& shape)
{
	// open at both ends: the base and the cap cover them
	const int steps = 48;
	std::vector<ProfilePoint> profile;
	for (int i = 0; i <= steps; i++)
	{
		const float t = (float)i / steps;
		profile.push_back({ shape.radiusAt(t), shape.bottomY + t * shape.height, t });
	}
	buildLathe(mesh, profile, 72, true);
}

void LampGeometry::buildCap(Mesh& mesh, const BottleShape& shape)
{
	const float y = shape.topY();
	const float r = shape.radiusAt(1.0f);
	const std::vector<ProfilePoint> profile = {
		{ r - 0.01f, y - 0.05f, 0.00f }, // tucked over the glass neck
		{ r + 0.035f, y - 0.02f, 0.08f },
		{ r + 0.03f, y + 0.04f, 0.18f }, // rim
		{ 0.13f, y + 0.42f, 0.90f }, // cone
		{ 0.11f, y + 0.46f, 0.95f },
		{ 0.00f, y + 0.47f, 1.00f }, // flat top
	};
	buildLathe(mesh, profile, 64, false);
}

// six faces, four vertices each so every face keeps its own normal and uv
void LampGeometry::appendBox(std::vector<Vertex>& vertices, std::vector<unsigned int>& indices,
	const glm::vec3& lo, const glm::vec3& hi, bool facingIn)
{
	struct Face { glm::vec3 normal, u, v; };
	const Face faces[6] = {
		{ { 1, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 } },
		{ { -1, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 } },
		{ { 0, 1, 0 }, { 1, 0, 0 }, { 0, 0, -1 } },
		{ { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } },
		{ { 0, 0, 1 }, { 1, 0, 0 }, { 0, 1, 0 } },
		{ { 0, 0, -1 }, { -1, 0, 0 }, { 0, 1, 0 } },
	};
	const glm::vec3 centre = (lo + hi) * 0.5f;
	const glm::vec3 half = (hi - lo) * 0.5f;

	for (const Face& f : faces)
	{
		const unsigned int first = (unsigned int)vertices.size();
		const glm::vec3 faceCentre = centre + f.normal * half;
		const glm::vec3 du = f.u * half;
		const glm::vec3 dv = f.v * half;
		const glm::vec2 corners[4] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
		for (const glm::vec2& c : corners)
		{
			Vertex vert;
			vert.position = faceCentre + du * c.x + dv * c.y;
			vert.normal = facingIn ? -f.normal : f.normal;
			vert.texCoord = c * 0.5f + 0.5f;
			vertices.push_back(vert);
		}
		// (u, v, normal) is right-handed, so 0 1 2 is counter-clockwise seen from outside
		if (facingIn)
		{
			indices.insert(indices.end(), { first, first + 2, first + 1, first, first + 3, first + 2 });
		}
		else
		{
			indices.insert(indices.end(), { first, first + 1, first + 2, first, first + 2, first + 3 });
		}
	}
}

void LampGeometry::buildRoom(Mesh& mesh, const glm::vec3& minCorner, const glm::vec3& maxCorner)
{
	std::vector<Vertex> vertices;
	std::vector<unsigned int> indices;
	appendBox(vertices, indices, minCorner, maxCorner, true);
	mesh.init(vertices.data(), (unsigned int)vertices.size(), indices.data(), (unsigned int)indices.size());
}

void LampGeometry::buildTable(Mesh& mesh, const glm::vec3& topMin, const glm::vec3& topMax, float floorY)
{
	std::vector<Vertex> vertices;
	std::vector<unsigned int> indices;
	appendBox(vertices, indices, topMin, topMax, false);

	const float leg = 0.45f;
	const float inset = 0.35f;
	const float xs[2] = { topMin.x + inset, topMax.x - inset - leg };
	const float zs[2] = { topMin.z + inset, topMax.z - inset - leg };
	for (float x : xs)
		for (float z : zs)
			appendBox(vertices, indices, glm::vec3(x, floorY, z), glm::vec3(x + leg, topMin.y, z + leg), false);

	mesh.init(vertices.data(), (unsigned int)vertices.size(), indices.data(), (unsigned int)indices.size());
}
