#pragma once
#include <string>
#include <GL\glew.h>

class Texture
{
public:
	Texture();
	void init(const std::string& fileName);
	void Bind(unsigned int unit); // bind upto 32 textures
	static void controlledBind(GLuint unit, GLuint handle); // any texture by handle, 2D or cubemap
	~Texture();

	Texture(const Texture&) = delete; // owns a GL texture, a copy would delete it twice
	Texture& operator=(const Texture&) = delete;

private:
	GLuint textureHandler;
};
