#pragma once
#include <string>
#include <unordered_map>
#include <GL\glew.h>
#include <glm\glm.hpp>

// Loads, compiles and links a program from files, and sends values to its uniforms.
// One class for every program in the project: vertex + fragment, vertex + geometry +
// fragment, or a single compute stage.
class Shader
{
public:
	Shader();
	~Shader();
	Shader(const Shader&) = delete; // owns GL objects, a copy would delete them twice
	Shader& operator=(const Shader&) = delete;

	void init(const std::string& vertFile, const std::string& fragFile);
	void init(const std::string& vertFile, const std::string& geomFile, const std::string& fragFile);
	void initCompute(const std::string& compFile);
	void Bind(); // set the GPU to use this program

	GLuint getID() { return shaderID; }

	// One setter per uniform type. glProgramUniform sets the value on this program
	// whether or not it is bound, and the locations are looked up once and cached.
	void setFloat(const std::string& name, float value);
	void setInt(const std::string& name, int value);
	void setFloatArray(const std::string& name, const float* values, int count);
	void setVec4Array(const std::string& name, const glm::vec4* values, int count);
	void setVec2(const std::string& name, const glm::vec2& value);
	void setVec3(const std::string& name, const glm::vec3& value);
	void setMat4(const std::string& name, const glm::mat4& mat);
	// samplers: point the sampler uniform at a texture unit. Texture::Bind or
	// Texture::controlledBind puts the texture on that unit.
	void setSampler(const std::string& name, GLuint unit);

private:
	static const unsigned int MAX_STAGES = 3; // vertex, geometry, fragment (compute uses [0] only)

	void link(const std::string& label);
	std::string LoadShader(const std::string& fileName);
	bool CheckShaderError(GLuint shader, GLuint flag, bool isProgram, const std::string& errorMessage);
	GLuint CreateShader(const std::string& fileName, unsigned int type);
	GLint uniformLocation(const std::string& name);

	GLuint shaderID; // the shader program
	GLuint shaders[MAX_STAGES];
	std::string label; // file names, for error messages
	std::unordered_map<std::string, GLint> locations;
};
