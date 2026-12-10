#version 450

// Lifts a flat grid into hills using the height map from terrain.comp.
// Its outputs match what object.frag expects, so that shader is reused.

layout (location = 0) in vec3 VertexPosition; // flat, y = 0
layout (location = 1) in vec2 VertexTexCoord; // where to look in the height map
layout (location = 2) in vec3 VertexNormal; // not used: worked out below

layout (std140, binding = 0) uniform CameraBlock
{
	mat4 view;
	mat4 projection;
	vec3 cameraPos;
	float pad;
} cam;

layout (binding = 1) uniform sampler2D heightMap; // HEIGHT_TEXTURE_UNIT in MainGame.cpp

const float TERRAIN_SIZE = 400.0; // world units per side, same as MainGame.cpp
const float MIN_HEIGHT = -15.0; // below the box floor at y = 0
const float MAX_HEIGHT = -3.0;

out vec3 worldPos;
out vec3 worldNormal;
out vec2 texCoord;

// height in world units at one pixel, clamped to the map's edge
float heightAt(ivec2 pixel)
{
	ivec2 last = textureSize(heightMap, 0) - 1;
	return mix(MIN_HEIGHT, MAX_HEIGHT, texelFetch(heightMap, clamp(pixel, ivec2(0), last), 0).r);
}

void main()
{
	ivec2 size = textureSize(heightMap, 0);
	ivec2 pixel = ivec2(VertexTexCoord * vec2(size - 1) + 0.5);

	vec3 p = VertexPosition;
	p.y = heightAt(pixel);

	// the heights on either side show which way the ground slopes
	float texelWorld = TERRAIN_SIZE / float(size.x - 1);
	float left  = heightAt(pixel - ivec2(1, 0));
	float right = heightAt(pixel + ivec2(1, 0));
	float down  = heightAt(pixel - ivec2(0, 1));
	float up    = heightAt(pixel + ivec2(0, 1));

	worldPos = p;
	worldNormal = normalize(vec3(left - right, 2.0 * texelWorld, down - up));
	texCoord = VertexTexCoord;
	gl_Position = cam.projection * cam.view * vec4(p, 1.0);
}
