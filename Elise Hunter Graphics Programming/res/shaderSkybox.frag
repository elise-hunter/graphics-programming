#version 330 core

// Looks up the sky colour in the cubemap, in the direction of this pixel.
out vec4 FragColor;

in vec3 TexCoords;

uniform samplerCube skybox;

void main()
{
    FragColor = texture(skybox, TexCoords);
}
