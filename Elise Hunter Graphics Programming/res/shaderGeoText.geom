#version 450

// Shader 1: the exploding lamp, built from the lab's exploding shader.
// The lamp breaks into chunks instead of single triangles. Every triangle in a
// chunk moves the same way: outwards, up in an arc, and spinning, so the chunk
// stays in one piece. explodeAmount comes from the C++: 0 is whole, 1 is fully in pieces.
// The cracks are smooth curves, not the stair-steps of whole triangles: a triangle
// a crack runs through is sent once for each chunk its corners are in, and the
// fragment shader keeps only the pixels on that copy's side of the crack.

layout (triangles) in;
layout (triangle_strip, max_vertices = 9) out; // up to one copy per corner's chunk

layout (std140, binding = 0) uniform CameraBlock
{
	mat4 view;
	mat4 projection;
	vec3 cameraPos;
	float pad;
} cam;

in VS_OUT {
    vec2 texCoords;
    vec3 localPos; // position on the lamp itself: chunks are cut here so they move with the lamp
    vec3 worldNormal;
} gs_in[];

out vec2 TexCoords;
out vec3 worldPos; // where the piece is now
out vec3 restPos; // where it is when the lamp is whole (the glass raymarches from here)
out vec3 worldNormal;
out vec3 lampPos; // position on the lamp itself, for the fragment shader's chunkOf()
flat out vec2 chunk; // which chunk this copy belongs to; x < 0 means whole, draw every pixel

uniform float explodeAmount; // 0 .. 1, from LampController
uniform mat4 model; // lamp space to world

const float PI = 3.14159265;
const float SECTORS = 7.0; // chunks around the lamp
const float BAND_HEIGHT = 0.42; // height of one chunk

// push a point along a direction by the explode amount
vec4 explode(vec4 position, vec3 normal)
{
    float magnitude = 1.6;
    vec3 direction = normal * explodeAmount * magnitude;
    return position + vec4(direction, 0.0);
}

// the triangle's face normal, pointing outwards
vec3 GetNormal()
{
   vec3 a = vec3(gl_in[0].gl_Position) - vec3(gl_in[1].gl_Position);
   vec3 b = vec3(gl_in[2].gl_Position) - vec3(gl_in[1].gl_Position);
   return normalize(cross(b, a));
}

float hash(float n)
{
	return fract(sin(n * 12.9898) * 43758.5453);
}

// rotation by angle around a unit axis (Rodrigues' formula)
mat3 rotation(vec3 axis, float angle)
{
	float c = cos(angle), s = sin(angle), t = 1.0 - c;
	return mat3(
		t * axis.x * axis.x + c,          t * axis.x * axis.y + s * axis.z, t * axis.x * axis.z - s * axis.y,
		t * axis.x * axis.y - s * axis.z, t * axis.y * axis.y + c,          t * axis.y * axis.z + s * axis.x,
		t * axis.x * axis.z + s * axis.y, t * axis.y * axis.z - s * axis.x, t * axis.z * axis.z + c);
}

// Which chunk a point on the lamp is in: a slice around the lamp and a band up it.
// The sine terms make the cuts wavy, so they look like cracks.
// Keep in step with chunkOf() in lamp_metal.frag and lamp_glass.frag.
vec2 chunkOf(vec3 p)
{
	float angle = atan(p.z, p.x); // -PI .. PI
	float sector = floor((angle + PI) / (2.0 * PI) * SECTORS + 0.35 * sin(p.y * 11.0));
	float band = floor(p.y / BAND_HEIGHT + 0.3 * sin(angle * 5.0 + p.y * 3.0));
	return vec2(mod(sector, SECTORS), band);
}

// send the triangle as part of chunk k, moved and spun the way that chunk flies
void emitAsChunk(vec2 k, bool clip)
{
	float sector = k.x, band = k.y;
	float id = sector * 37.0 + band * 11.0;
	float h1 = hash(id);
	float h2 = hash(id + 17.3);
	float h3 = hash(id + 41.7);
	float e = explodeAmount;

	// the chunk's middle, and the way it flies
	float mid = (sector + 0.5) / SECTORS * 2.0 * PI - PI;
	vec3 out2d = vec3(cos(mid), 0.0, sin(mid));
	vec3 pivot = (model * vec4(out2d * 0.4 + vec3(0.0, (band + 0.5) * BAND_HEIGHT, 0.0), 1.0)).xyz;
	vec3 up = normalize(mat3(model) * vec3(0.0, 1.0, 0.0));

	// Flat parts (the base's bottom, the cap's top) fly along their own normal.
	// Curved parts fly outwards from the middle of the lamp.
	vec3 normal = GetNormal();
	vec3 dir;
	if (abs(dot(normal, up)) > 0.95)
		dir = normal;
	else
		dir = normalize(mat3(model) * (out2d + vec3(0.0, 0.25 + 0.6 * h3, 0.0)));
	dir *= 0.45 + 0.7 * h1; // each chunk flies its own distance

	// up in an arc, then down a little at the end, spinning as it goes
	vec3 arc = up * (sin(e * PI * 0.9) * (0.25 + 0.5 * h2) - 0.25 * e * e);
	vec3 spinAxis = normalize(cross(dir, up) + up * 0.3 * (h2 - 0.5) + vec3(1e-3, 0.0, 0.0));
	mat3 spin = rotation(spinAxis, e * (1.2 + 2.8 * h2) * (h1 > 0.5 ? 1.0 : -1.0));
	float shrink = 1.0 - 0.12 * e; // opens a small gap along every crack

	for (int i = 0; i < 3; i++)
	{
		vec3 turned = pivot + spin * (gl_in[i].gl_Position.xyz - pivot) * shrink;
		vec4 moved = explode(vec4(turned, 1.0), dir) + vec4(arc, 0.0);
		worldPos = moved.xyz;
		restPos = gl_in[i].gl_Position.xyz;
		worldNormal = spin * gs_in[i].worldNormal;
		TexCoords = gs_in[i].texCoords;
		lampPos = gs_in[i].localPos;
		chunk = clip ? k : vec2(-1.0);
		gl_Position = cam.projection * cam.view * moved;
		EmitVertex();
	}
	EndPrimitive();
}

void main()
{
	vec2 k0 = chunkOf(gs_in[0].localPos);
	vec2 k1 = chunkOf(gs_in[1].localPos);
	vec2 k2 = chunkOf(gs_in[2].localPos);

	// whole, or nowhere near a crack: one copy, every pixel drawn
	if (explodeAmount <= 0.0 || (k0 == k1 && k1 == k2))
	{
		emitAsChunk(k0, false);
		return;
	}

	// on a crack: one copy per chunk, each clipped to its side
	emitAsChunk(k0, true);
	if (k1 != k0)
		emitAsChunk(k1, true);
	if (k2 != k0 && k2 != k1)
		emitAsChunk(k2, true);
}
