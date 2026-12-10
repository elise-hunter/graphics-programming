#pragma once
#include <vector>
#include <string>
#include <GL\glew.h>
#include "Shader.h"
#include "Camera.h"

class Skybox
{
public:
	Skybox();
	~Skybox();
	Skybox(const Skybox&) = delete;
	Skybox& operator=(const Skybox&) = delete;

	void init(const std::vector<std::string>& faces);
	void draw(Camera* camera);
	void draw(const glm::mat4& view, const glm::mat4& projection);

	// right, left, top, bot, front, back .png in a folder (path ending in a separator)
	static std::vector<std::string> facesIn(const std::string& folder);

private:
	GLuint textureID;
	GLuint skyboxVAO;
	GLuint skyboxVBO;
	Shader shader;
};
