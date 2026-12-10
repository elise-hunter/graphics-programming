#version 330 core

// The skybox cube. It is drawn around the camera and always at the far distance.
layout (location = 0) in vec3 aPos;

out vec3 TexCoords;

uniform mat4 projection;
uniform mat4 view; // has no position in it, so the sky never gets closer

void main()
{
    TexCoords = aPos;
    vec4 pos = projection * view * vec4(aPos, 1.0);
    gl_Position = pos.xyww; // z = w puts the sky at the very back
}
