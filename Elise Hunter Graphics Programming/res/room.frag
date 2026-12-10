#version 450

// The room around the lamp, all made in code: striped wallpaper, a skirting
// board, a plank floor, a window frame and a walnut table. Lit by the lamp,
// a little moonlight through the window, and some ambient light.
// Also used to draw the room into the lamp's reflection cubemaps.

in vec3 worldPos;
in vec3 worldNormal;
in vec2 texCoord;

out vec4 FragColour;

layout (std140, binding = 0) uniform CameraBlock
{
	mat4 view;
	mat4 projection;
	vec3 cameraPos;
	float pad;
} cam;

uniform int material; // 0 room, 1 table
uniform vec3 lightPos; // the lamp's glass
uniform vec3 lightColour; // already scaled by brightness and on/off
uniform vec3 ambient;
uniform vec3 moonColour;
uniform float exposure;
uniform int toneMap; // 1 on screen, 0 into the cubemaps

uniform vec3 roomMin;

// the coloured pool of light the lamp throws on the table
uniform float time;
uniform vec3 poolCentre; // the lamp's base on the table top
uniform vec3 poolColour; // 0 when the lamp is off

const float BASE_RADIUS = 0.64; // the lamp's foot, from LampGeometry::buildBase

const vec3 MOON_DIR = normalize(vec3(0.25, -0.45, 1.0)); // shining in from the window wall

float hash(vec2 p)
{
	return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float noise(vec2 x)
{
	vec2 i = floor(x), f = fract(x);
	vec2 u = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash(i), hash(i + vec2(1, 0)), u.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), u.x), u.y);
}

// wood: rings bent by noise along the grain
vec3 wood(vec2 p, vec3 light, vec3 dark)
{
	float grain = sin(p.y * 18.0 + noise(p * vec2(0.6, 3.0)) * 6.0) * 0.5 + 0.5;
	grain = pow(grain, 3.0);
	return mix(light, dark, grain * 0.7 + noise(p * 4.0) * 0.3);
}

// 0 outside the window, 1 on the glass, 2 on the frame
float windowMask(vec3 p, out vec2 local)
{
	local = vec2(p.x / 4.5, (p.y - 5.5) / 3.2); // window in the middle of the back wall
	if (abs(local.x) > 1.0 || abs(local.y) > 1.0)
		return 0.0;
	vec2 bars = abs(local);
	if (bars.x > 0.93 || bars.y > 0.9 || abs(local.x) < 0.025 || abs(local.y) < 0.03)
		return 2.0;
	return 1.0;
}

// How bright the lamp's pool of light is here. Dark right under the base,
// fading further out, with a slight ripple as if seen through moving liquid.
float lightPool(vec3 p)
{
	float r = length(p.xz - poolCentre.xz);
	float shade = smoothstep(BASE_RADIUS * 0.95, BASE_RADIUS * 1.25, r); // the base's own shadow
	float fall = 1.0 / (1.0 + pow(r / 1.2, 3.0));
	vec2 drift = vec2(time * 0.07, -time * 0.05);
	float caustic = 0.8 + 0.4 * noise((p.xz - poolCentre.xz) * 2.5 + drift) * noise((p.xz - poolCentre.xz) * 1.3 - drift);
	return shade * fall * caustic;
}

void main()
{
	vec3 N = normalize(worldNormal);
	vec3 albedo;
	float shine = 0.0;

	if (material == 1)
	{
		// walnut table, kept plain so the light pool stands out
		vec3 grain = wood(worldPos.xz * vec2(0.12, 0.5), vec3(0.30, 0.16, 0.08), vec3(0.20, 0.10, 0.05));
		albedo = mix(vec3(0.25, 0.13, 0.065), grain, 0.35);
		shine = 0.35;
	}
	else if (N.y > 0.5)
	{
		// floor planks, each with its own shade and offset
		float plank = floor(worldPos.z / 1.6);
		float along = worldPos.x + hash(vec2(plank, 3.0)) * 7.0;
		float seam = step(0.97, fract(worldPos.z / 1.6)) + step(0.995, fract(along / 9.0));
		vec3 grain = wood(vec2(along * 0.1, worldPos.z * 0.5 + plank), vec3(0.40, 0.25, 0.14), vec3(0.30, 0.18, 0.09));
		albedo = mix(vec3(0.36, 0.22, 0.12), grain, 0.3);
		albedo *= 0.88 + 0.24 * hash(vec2(plank, floor(along / 9.0)));
		albedo *= 1.0 - 0.5 * clamp(seam, 0.0, 1.0);
		shine = 0.25;
	}
	else if (N.y < -0.5)
	{
		albedo = vec3(0.55, 0.53, 0.50); // ceiling
	}
	else
	{
		// walls: stripes along whichever wall this is
		float along = abs(N.x) > 0.5 ? worldPos.z : worldPos.x;
		float stripe = step(0.5, fract(along / 1.3));
		albedo = mix(vec3(0.20, 0.30, 0.29), vec3(0.26, 0.36, 0.34), stripe);
		// skirting board
		if (worldPos.y < roomMin.y + 0.9)
		{
			albedo = vec3(0.70, 0.68, 0.62);
			shine = 0.3;
		}

		// window on the back wall: a white frame, and a hole where the glass is
		// so the skybox drawn behind it shows through
		if (N.z > 0.5)
		{
			vec2 local;
			float w = windowMask(worldPos, local);
			if (w == 2.0)
				albedo = vec3(0.75, 0.74, 0.70);
			else if (w == 1.0)
				discard;
		}
	}

	// the colours above are gamma-encoded; lighting needs them linear
	albedo = pow(albedo, vec3(2.2));

	// the lamp as a point light that fades with distance
	vec3 toLight = lightPos - worldPos;
	float dist2 = dot(toLight, toLight);
	vec3 L = toLight * inversesqrt(dist2);
	float lamp = max(dot(N, L), 0.0) / (1.0 + 0.035 * dist2);

	// shiny highlight from the lamp (Blinn-Phong)
	vec3 V = normalize(cam.cameraPos - worldPos);
	vec3 H = normalize(L + V);
	float spec = shine * pow(max(dot(N, H), 0.0), 40.0) * step(0.0, dot(N, L));

	float moon = max(dot(N, -MOON_DIR), 0.0);

	vec3 colour = albedo * (ambient + lightColour * lamp + moonColour * moon)
	            + lightColour * spec / (1.0 + 0.035 * dist2);

	// the pool of light, on the table top only
	bool tableTop = material == 1 && N.y > 0.5 && abs(worldPos.y - poolCentre.y) < 0.02;
	if (tableTop)
		colour += albedo * poolColour * lightPool(worldPos);

	if (toneMap == 1)
	{
		colour = 1.0 - exp(-colour * exposure);
		colour = pow(colour, vec3(1.0 / 2.2));
	}
	FragColour = vec4(colour, 1.0);
}
