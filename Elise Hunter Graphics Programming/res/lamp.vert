#version 450

// Lamp parts (base, glass, cap). Moves each vertex into the world, then
// shaderGeoText.geom moves the pieces apart and projects them to the screen.

layout (location = 0) in vec3 VertexPosition;
layout (location = 1) in vec2 VertexTexCoord;
layout (location = 2) in vec3 VertexNormal;

uniform mat4 model;

out VS_OUT
{
	vec2 texCoords;
	vec3 localPos; // position on the lamp itself, used to cut it into chunks
	vec3 worldNormal;
} vs_out;

void main()
{
	vec4 wp = model * vec4(VertexPosition, 1.0);
	vs_out.texCoords = VertexTexCoord;
	vs_out.localPos = VertexPosition;
	vs_out.worldNormal = mat3(model) * VertexNormal; // fine because the model only moves and turns
	gl_Position = wp; // world space, not screen space: the geometry shader needs it this way
}
