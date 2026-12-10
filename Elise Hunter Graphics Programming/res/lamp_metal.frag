#version 450

// Shader 2 on the base and cap: shiny brushed metal that reflects the room.
// It mixes the lamp-on and lamp-off pictures of the room, and the brushed
// metal texture makes the reflection blurrier along the streaks.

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

// fixed texture units, matching the C++
layout (binding = 0) uniform samplerCube cubeOn;
layout (binding = 1) uniform samplerCube cubeOff;
layout (binding = 2) uniform sampler2D metalTexture;
uniform float lampOn; // 0 off, 1 on
uniform vec3 lightPos;
uniform vec3 lightColour;
uniform float exposure;

const vec3 METAL_TINT = vec3(0.85, 0.80, 0.72); // warm, slightly brassy chrome

// the room seen in direction dir, mixed between lamp off and lamp on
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
	if (!gl_FrontFacing)
		N = -N;
	vec3 V = normalize(cam.cameraPos - worldPos);
	vec3 R = reflect(-V, N);

	// darker streaks are rougher, so they blur the reflection more
	float brushed = texture(metalTexture, TexCoords * vec2(3.0, 1.0)).r;
	float blur = mix(3.5, 1.0, brushed);

	vec3 env = environment(R, blur);

	// Reflections pointing down show the bright wooden table, which looked wrong
	// on metal. Blur them more, take out most of the colour and darken them a bit.
	float down = smoothstep(0.05, -0.5, R.y);
	if (down > 0.0)
	{
		vec3 rough = environment(R, blur + 3.5 * down);
		float grey = dot(rough, vec3(0.299, 0.587, 0.114));
		rough = mix(rough, vec3(grey), 0.8) * 0.85;
		env = mix(env, rough, down);
	}

	// Fresnel (Schlick): the metal's colour head-on, closer to white at steep angles
	vec3 F0 = METAL_TINT * brushed;
	vec3 F = F0 + (1.0 - F0) * pow(1.0 - max(dot(N, V), 0.0), 5.0);

	// a highlight from the glowing wax
	vec3 toLight = lightPos - worldPos;
	float dist2 = dot(toLight, toLight);
	vec3 H = normalize(toLight * inversesqrt(dist2) + V);
	float spec = pow(max(dot(N, H), 0.0), mix(20.0, 90.0, brushed)) / (1.0 + 0.035 * dist2);

	vec3 colour = env * F + lightColour * spec * F0;

	colour = 1.0 - exp(-colour * exposure);
	FragColour = vec4(pow(colour, vec3(1.0 / 2.2)), 1.0);
}
