#include "Shader.h"
#include <iostream>
#include <fstream>
#include <glm\gtc\type_ptr.hpp>

Shader::Shader()
{
	shaderID = 0;
	for (unsigned int i = 0; i < MAX_STAGES; i++)
		shaders[i] = 0;
}

void Shader::init(const std::string& vertFile, const std::string& fragFile)
{
	shaderID = glCreateProgram();
	shaders[0] = CreateShader(vertFile, GL_VERTEX_SHADER);
	shaders[1] = CreateShader(fragFile, GL_FRAGMENT_SHADER);
	link(vertFile + " + " + fragFile);
}

void Shader::init(const std::string& vertFile, const std::string& geomFile, const std::string& fragFile)
{
	shaderID = glCreateProgram();
	shaders[0] = CreateShader(vertFile, GL_VERTEX_SHADER);
	shaders[1] = CreateShader(geomFile, GL_GEOMETRY_SHADER);
	shaders[2] = CreateShader(fragFile, GL_FRAGMENT_SHADER);
	link(vertFile + " + " + geomFile + " + " + fragFile);
}

// a compute program has one stage and no vertex attributes to bind
void Shader::initCompute(const std::string& compFile)
{
	shaderID = glCreateProgram();
	shaders[0] = CreateShader(compFile, GL_COMPUTE_SHADER);
	link(compFile);
}

void Shader::link(const std::string& programLabel)
{
	label = programLabel;
	for (unsigned int i = 0; i < MAX_STAGES; i++)
		if (shaders[i] != 0)
			glAttachShader(shaderID, shaders[i]);

	glLinkProgram(shaderID);
	if (CheckShaderError(shaderID, GL_LINK_STATUS, true, "Error: linking failed for " + label))
	{
		glValidateProgram(shaderID);
		CheckShaderError(shaderID, GL_VALIDATE_STATUS, true, "Error: program not valid: " + label);
	}
}

Shader::~Shader()
{
	for (unsigned int i = 0; i < MAX_STAGES; i++)
	{
		if (shaders[i] == 0)
			continue;
		glDetachShader(shaderID, shaders[i]);
		glDeleteShader(shaders[i]);
	}
	glDeleteProgram(shaderID);
}

void Shader::Bind()
{
	glUseProgram(shaderID);
}

// Looked up once per name. A name the linker removed (unused in the shader) gives -1:
// say so once, then glProgramUniform ignores location -1 silently.
GLint Shader::uniformLocation(const std::string& name)
{
	auto found = locations.find(name);
	if (found != locations.end())
		return found->second;

	GLint loc = glGetUniformLocation(shaderID, name.c_str());
	if (loc == -1)
		std::cerr << "Uniform '" << name << "' not found (or optimised out) in " << label << std::endl;
	locations[name] = loc;
	return loc;
}

void Shader::setFloat(const std::string& name, float value)
{
	glProgramUniform1f(shaderID, uniformLocation(name), value);
}

void Shader::setInt(const std::string& name, int value)
{
	glProgramUniform1i(shaderID, uniformLocation(name), value);
}

// arrays: name is the array's name without [0]; GL fills from element 0
void Shader::setFloatArray(const std::string& name, const float* values, int count)
{
	glProgramUniform1fv(shaderID, uniformLocation(name), count, values);
}

void Shader::setVec4Array(const std::string& name, const glm::vec4* values, int count)
{
	glProgramUniform4fv(shaderID, uniformLocation(name), count, glm::value_ptr(values[0]));
}

void Shader::setVec2(const std::string& name, const glm::vec2& value)
{
	glProgramUniform2fv(shaderID, uniformLocation(name), 1, glm::value_ptr(value));
}

void Shader::setVec3(const std::string& name, const glm::vec3& value)
{
	glProgramUniform3fv(shaderID, uniformLocation(name), 1, glm::value_ptr(value));
}

void Shader::setMat4(const std::string& name, const glm::mat4& mat)
{
	glProgramUniformMatrix4fv(shaderID, uniformLocation(name), 1, GL_FALSE, glm::value_ptr(mat));
}

void Shader::setSampler(const std::string& name, GLuint unit)
{
	glProgramUniform1i(shaderID, uniformLocation(name), (GLint)unit);
}

GLuint Shader::CreateShader(const std::string& fileName, unsigned int type)
{
	const std::string text = LoadShader(fileName);
	GLuint shader = glCreateShader(type);

	if (shader == 0)
		std::cerr << "Error: shader creation failed, type " << type << std::endl;

	const GLchar* stringSource[1] = { text.c_str() };
	GLint lengths[1] = { (GLint)text.length() };

	glShaderSource(shader, 1, stringSource, lengths);
	glCompileShader(shader);

	CheckShaderError(shader, GL_COMPILE_STATUS, false, "Error compiling " + fileName);

	return shader;
}

std::string Shader::LoadShader(const std::string& fileName)
{
	std::ifstream file(fileName);

	std::string output;
	std::string line;

	if (file.is_open())
	{
		while (std::getline(file, line))
			output.append(line + "\n");
	}
	else
	{
		std::cerr << "Unable to load shader: " << fileName << std::endl;
	}

	return output;
}

// true when the step succeeded. On failure prints the driver's log.
bool Shader::CheckShaderError(GLuint shader, GLuint flag, bool isProgram, const std::string& errorMessage)
{
	GLint success = 0;
	GLchar error[2048] = { 0 };

	if (isProgram)
		glGetProgramiv(shader, flag, &success);
	else
		glGetShaderiv(shader, flag, &success);

	if (success == GL_FALSE)
	{
		if (isProgram)
			glGetProgramInfoLog(shader, sizeof(error), NULL, error);
		else
			glGetShaderInfoLog(shader, sizeof(error), NULL, error);

		std::cerr << errorMessage << ":\n" << error << std::endl;
		return false;
	}
	return true;
}
