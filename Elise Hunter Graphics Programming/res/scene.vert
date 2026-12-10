#version 450

// The room and the table. They don't explode, so no geometry shader.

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

out vec3 worldPos;
out vec3 worldNormal;
out vec2 texCoord;

void main()
{
	worldPos = VertexPosition; // the room is built in world space already
	worldNormal = VertexNormal;
	texCoord = VertexTexCoord;
	gl_Position = cam.projection * cam.view * vec4(worldPos, 1.0);
}
