#version 450

// Draws every ball in one call. Each copy reads its own matrix from a buffer,
// using gl_InstanceID to find it.
layout (location = 0) in vec3 VertexPosition;
layout (location = 1) in vec2 VertexTexCoord;
layout (location = 2) in vec3 VertexNormal;

layout (std140, binding = 0) uniform CameraBlock
{
	mat4 view;
	mat4 projection;
	vec3 cameraPos;
	float pad;
} cam;

// one mat4 per ball, matching a plain array of glm::mat4 in C++
layout (std430, binding = 2) readonly buffer Models
{
	mat4 model[];
};

out vec3 worldPos;
out vec3 worldNormal;
out vec2 texCoord;

void main()
{
	mat4 m = model[gl_InstanceID];
	vec4 wp = m * vec4(VertexPosition, 1.0);
	worldPos = wp.xyz;
	worldNormal = mat3(m) * VertexNormal;
	texCoord = VertexTexCoord;
	gl_Position = cam.projection * cam.view * wp;
}
