#version 450

// Shader 3 (wax) and Shader 2 (glass) on the bottle.
// For each pixel of the bottle, follow the view ray inside and raymarch the wax:
// spheres blended together so they merge and split. Then add the glass on top:
// a reflection of the room, stronger at steep angles and blurred by smudges.
// The raymarch happens in lamp space, so the wax moves and leans with the lamp.

in vec3 worldPos;
in vec3 restPos;
in vec3 worldNormal;
in vec2 TexCoords;
in vec3 lampPos;
flat in vec2 chunk;

out vec4 FragColour;

// the explosion's chunks: keep in step with chunkOf() in shaderGeoText.geom
const float CHUNK_PI = 3.14159265;
const float SECTORS = 7.0;
const float BAND_HEIGHT = 0.42;
vec2 chunkOf(vec3 p)
{
	float angle = atan(p.z, p.x);
	float sector = floor((angle + CHUNK_PI) / (2.0 * CHUNK_PI) * SECTORS + 0.35 * sin(p.y * 11.0));
	float band = floor(p.y / BAND_HEIGHT + 0.3 * sin(angle * 5.0 + p.y * 3.0));
	return vec2(mod(sector, SECTORS), band);
}

layout (std140, binding = 0) uniform CameraBlock
{
	mat4 view;
	mat4 projection;
	vec3 cameraPos;
	float pad;
} cam;

// lamp state, from LampController
uniform float lampOn; // glow, 0 .. 1
uniform float explodeAmount; // 0 .. 1: the wax fades out as the glass breaks
uniform vec3 waxColour;
uniform mat4 invModel; // world to lamp space

// The wax's shape this frame, worked out on the CPU (WaxSimulation).
// Spheres 0..5 are the blobs, 6..8 the droplets that break off blobs 0, 2 and 4.
const int SPHERE_COUNT = 9; // WaxShape::SPHERE_COUNT
uniform vec4 waxSpheres[SPHERE_COUNT]; // centre (xyz), radius (w)
uniform float waxScaleY[SPHERE_COUNT]; // below 1 stretches a sphere tall, above 1 flattens it
uniform vec3 poolCentre;
uniform vec3 poolScale; // pool radius in x and z, height in y
uniform vec3 swingDir; // the sloshing stretches every blob along this
uniform float swingStretch;

uniform bool blobCulling; // B key: each pixel only checks the spheres its ray passes near

// bottle shape: the same numbers BottleShape uses to build the mesh
uniform float glassBottom;
uniform float glassHeight;
uniform float radiusBottom;
uniform float radiusTop;
uniform float bulge;
uniform float bulgePower;
uniform float glassWall;

// glass, with fixed texture units matching the C++
layout (binding = 0) uniform samplerCube cubeOn;
layout (binding = 1) uniform samplerCube cubeOff;
layout (binding = 2) uniform sampler2D smudgeTexture;
uniform vec3 lightColour;
uniform vec3 moonColour;
uniform float exposure;

const float PI = 3.14159265;
const int MAX_STEPS = 90;
const float BLEND = 0.24; // how close blobs get before they start to merge
const vec3 MOON_DIR = normalize(vec3(0.25, -0.45, 1.0));

// shape

// keep in step with BottleShape::radiusAt in LampGeometry.cpp
float bottleRadius(float y)
{
	float t = clamp((y - glassBottom) / glassHeight, 0.0, 1.0);
	return radiusBottom + (radiusTop - radiusBottom) * t + bulge * sin(PI * pow(t, bulgePower));
}

// Negative inside the liquid. The side distance is scaled down a little
// because the radius changes with height, so the march doesn't overshoot.
float insideBottle(vec3 p)
{
	float side = (length(p.xz) - (bottleRadius(p.y) - glassWall)) * 0.8;
	float ends = max(glassBottom + 0.05 - p.y, p.y - (glassBottom + glassHeight - 0.06));
	return max(side, ends);
}

// smooth minimum: joins two shapes with a soft blend (Inigo Quilez)
float smin(float a, float b, float k)
{
	float h = max(k - abs(a - b), 0.0) / k;
	return min(a, b) - h * h * k * 0.25;
}

// a sphere stretched along dir by squashing the point the other way
float stretchedSphere(vec3 q, float radius, vec3 dir, float stretch)
{
	q -= dir * dot(q, dir) * (1.0 - 1.0 / stretch);
	return length(q) - radius;
}

// wax

float sphereDistance(int i, vec3 p)
{
	vec3 b = p - waxSpheres[i].xyz;
	b.y *= waxScaleY[i];
	// flattening makes the distance too big, so divide it back down to stay safe
	return stretchedSphere(b, waxSpheres[i].w, swingDir, swingStretch) / max(waxScaleY[i], 1.0);
}

// Blob culling: most rays only pass near 2 or 3 of the 9 spheres, so list just
// those before marching. "Near" includes the stretching and twice the blend
// distance, so leaving the others out doesn't change the picture.
// The list is a bitmask, not an array: it was measured faster on the GPU.
uint activeMask;

void cullSpheres(vec3 ro, vec3 rd, float maxT)
{
	activeMask = 0u;
	for (int i = 0; i < SPHERE_COUNT; i++)
	{
		if (blobCulling)
		{
			// how far this sphere can reach, including stretch and blending
			float scaleY = waxScaleY[i];
			float reach = (waxSpheres[i].w + 2.0 * BLEND * max(scaleY, 1.0)) * swingStretch / min(scaleY, 1.0);
			// closest point on the ray to the sphere's centre
			vec3 toCentre = waxSpheres[i].xyz - ro;
			float along = clamp(dot(toCentre, rd), 0.0, maxT);
			vec3 miss = toCentre - rd * along;
			if (dot(miss, miss) > reach * reach)
				continue;
		}
		activeMask |= 1u << i;
	}
}

float waxDistance(vec3 p)
{
	vec3 q = (p - poolCentre) / poolScale;
	float d = (length(q) - 1.0) * min(poolScale.y, poolScale.x);

	for (int i = 0; i < SPHERE_COUNT; i++)
		if ((activeMask & (1u << i)) != 0u)
			d = smin(d, sphereDistance(i, p), BLEND);

	// the wax can't leave the glass
	return max(d, insideBottle(p));
}

// just the floating blobs, without the pool: these cast shadows on the glass
float blobsDistance(vec3 p)
{
	float d = 1e3;
	for (int i = 0; i < SPHERE_COUNT; i++)
		if ((activeMask & (1u << i)) != 0u)
			d = smin(d, sphereDistance(i, p), BLEND);
	return d;
}

// the wax's surface direction, from tiny steps either side of p
vec3 waxNormal(vec3 p)
{
	const vec2 e = vec2(0.003, 0.0);
	return normalize(vec3(
		waxDistance(p + e.xyy) - waxDistance(p - e.xyy),
		waxDistance(p + e.yxy) - waxDistance(p - e.yxy),
		waxDistance(p + e.yyx) - waxDistance(p - e.yyx)));
}

// Soft shadow: march from p towards the light and remember the closest
// near miss with the blobs (Inigo Quilez). 1 is fully lit, 0 is in shadow.
float waxShadow(vec3 p, vec3 lightPos)
{
	vec3 toLight = lightPos - p;
	float maxT = length(toLight);
	vec3 dir = toLight / maxT;
	float lit = 1.0;
	float t = 0.03;
	for (int s = 0; s < 28 && t < maxT; s++)
	{
		float h = blobsDistance(p + dir * t);
		lit = min(lit, 7.0 * h / t);
		if (lit < 0.01)
			break;
		t += clamp(h, 0.02, 0.12);
	}
	return smoothstep(0.0, 1.0, clamp(lit, 0.0, 1.0));
}

// room and glass

vec3 environment(vec3 dir, float blur)
{
	return mix(textureLod(cubeOff, dir, blur).rgb, textureLod(cubeOn, dir, blur).rgb, lampOn);
}

void main()
{
	// a triangle on a crack: keep only this copy's side, so the crack is a smooth curve
	if (chunk.x >= 0.0 && chunkOf(lampPos) != chunk)
		discard;

	vec3 N = normalize(worldNormal);
	bool shard = !gl_FrontFacing;
	if (shard)
		N = -N;
	vec3 V = normalize(cam.cameraPos - worldPos);

	// the room seen through the glass with no wax in the way, bent by the liquid
	vec3 throughDir = refract(-V, N, 1.0 / 1.35);
	if (dot(throughDir, throughDir) < 1e-6)
		throughDir = -V;
	vec3 behind = environment(throughDir, 1.0);

	// the liquid is lightly tinted by the wax colour
	vec3 liquidTint = mix(vec3(1.0), 0.35 + 0.65 * waxColour, 0.45);
	vec3 interior = behind * liquidTint;

	float waxVisible = 1.0 - smoothstep(0.0, 0.12, explodeAmount);
	if (waxVisible > 0.0)
	{
		// march in lamp space, starting from where this pixel is on the whole lamp
		vec3 ro = (invModel * vec4(restPos, 1.0)).xyz;
		vec3 camLocal = (invModel * vec4(cam.cameraPos, 1.0)).xyz;
		vec3 rd = normalize(ro - camLocal);

		// 2.5 is the longest path through the bottle, corner to corner
		cullSpheres(ro, rd, 2.5);

		float t = 0.0;
		float hitT = -1.0;
		for (int s = 0; s < MAX_STEPS; s++)
		{
			vec3 p = ro + rd * t;
			if (t > 0.06 && insideBottle(p) > 0.015)
				break; // out the far side of the bottle
			float d = waxDistance(p);
			if (d < 0.0015)
			{
				hitT = t;
				break;
			}
			t += clamp(d, 0.004, 0.08);
		}
		float path = hitT >= 0.0 ? hitT : t; // how much liquid the light passes through

		// the bulb sits in the base, just below the glass
		vec3 bulb = vec3(0.0, glassBottom - 0.15, 0.0);
		vec3 liquid;
		if (hitT >= 0.0)
		{
			vec3 p = ro + rd * hitT;
			vec3 n = waxNormal(p);
			vec3 toBulb = bulb - p;
			float bulbDist = length(toBulb);
			float wrap = clamp((dot(n, toBulb / bulbDist) + 0.6) / 1.6, 0.0, 1.0); // soft, as wax lets light through
			float bulbLight = wrap / (1.0 + 1.2 * bulbDist * bulbDist);
			float height = clamp((p.y - glassBottom) / glassHeight, 0.0, 1.0);

			// the glow: brightest near the heat at the bottom and in the middle of a blob
			float facing = max(dot(n, -rd), 0.0);
			float glow = lampOn * (0.45 + 0.55 * (1.0 - height)) * (0.55 + 0.45 * facing);
			float rim = pow(1.0 - facing, 3.0);

			vec3 waxLit = waxColour * (0.03 + 2.2 * bulbLight * lampOn + 1.1 * glow)
			            + mix(waxColour, vec3(1.0), 0.5) * rim * 0.35 * lampOn // light around the edges
			            + waxColour * moonColour * 0.4; // a hint of the room when off
			liquid = waxLit;
		}
		else
		{
			// No wax hit: we see the far side of the glass. The glowing pool lights
			// it from inside, and blobs in the way cast soft shadows on it.
			vec3 pFar = ro + rd * t;
			vec3 glowSource = vec3(poolCentre.x, glassBottom + 0.12, poolCentre.z);
			float glassGlow = 0.0;
			if (lampOn > 0.0)
			{
				float dist = length(pFar - glowSource);
				// the shadow ray goes a different way, so cull again for it
				cullSpheres(pFar, (glowSource - pFar) / dist, dist);
				glassGlow = lampOn * waxShadow(pFar, glowSource) * 0.9 / (1.0 + 2.5 * dist * dist);
			}
			liquid = behind + waxColour * glassGlow;
		}

		// the further light travels through the liquid, the more tinted it gets
		vec3 absorb = (1.0 - liquidTint) * 1.6;
		vec3 transmit = exp(-absorb * path);
		vec3 inscatter = waxColour * lampOn * 0.35 * (1.0 - exp(-1.5 * path));
		vec3 waxView = liquid * transmit + inscatter;

		interior = mix(interior, waxView, waxVisible);
	}

	// the glass surface

	// smudges make the glass more reflective and blur what it reflects
	float smudge = texture(smudgeTexture, TexCoords * vec2(2.0, 1.0)).r;
	float cosV = max(dot(N, V), 0.0);
	float F = 0.04 + 0.96 * pow(1.0 - cosV, 5.0); // Fresnel (Schlick)
	F = min(1.0, F + smudge * 0.10);

	vec3 R = reflect(-V, N);
	vec3 reflection = environment(R, smudge * 4.0);

	// a sharp highlight from the moonlit window, and lamp light caught in the smudges
	float moonSpec = pow(max(dot(R, -MOON_DIR), 0.0), 200.0) * (1.0 - smudge);
	vec3 glassLight = moonColour * moonSpec * 6.0 + lightColour * smudge * 0.04;

	// a broken shard is clear glass with a faint tint
	vec3 colour = mix(interior, reflection, F) + glassLight;
	if (shard)
		colour *= vec3(0.85, 0.92, 0.95);

	colour = 1.0 - exp(-colour * exposure);
	FragColour = vec4(pow(colour, vec3(1.0 / 2.2)), 1.0);
}
