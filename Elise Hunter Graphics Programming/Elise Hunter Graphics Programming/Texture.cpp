#include "Texture.h"
#include "stb_image.h"
#include <cassert>
#include <iostream>
#include <vector>
#include <cstring>

Texture::Texture()
{
	textureHandler = 0;
}

void Texture::init(const std::string& fileName)
{
	int width, height, numComponents;
	unsigned char* imageData = stbi_load(fileName.c_str(), &width, &height, &numComponents, 4); // forced to RGBA

	if (imageData == nullptr)
	{
		std::cerr << "texture load failed: " << fileName << std::endl;
		return;
	}

	// image files store the top row first, OpenGL wants the bottom row first (v = 0).
	// This stb_image version has no flip option, so flip the rows here.
	const size_t rowBytes = (size_t)width * 4;
	std::vector<unsigned char> flipped(rowBytes * height);
	for (int y = 0; y < height; y++)
		std::memcpy(&flipped[(size_t)(height - 1 - y) * rowBytes], imageData + (size_t)y * rowBytes, rowBytes);

	glGenTextures(1, &textureHandler);
	glBindTexture(GL_TEXTURE_2D, textureHandler);

	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

	// trilinear for minification: mipmaps stop shimmer on small, far or angled surfaces
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, flipped.data());
	glGenerateMipmap(GL_TEXTURE_2D);

	stbi_image_free(imageData);
}

Texture::~Texture()
{
	glDeleteTextures(1, &textureHandler);
}

void Texture::Bind(unsigned int unit)
{
	controlledBind(unit, textureHandler);
}

void Texture::controlledBind(GLuint unit, GLuint handle)
{
	assert(unit <= 31); // one of the 32 texture units
	glBindTextureUnit(unit, handle); // puts the texture on that unit whatever its type (2D, cubemap)
}
