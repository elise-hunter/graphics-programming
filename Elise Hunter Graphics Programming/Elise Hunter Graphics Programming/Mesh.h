#pragma once
#include <glm\glm.hpp>
#include <GL\glew.h>
#include <string>
#include "obj_loader.h"

// Task 1: one interleaved vertex. Position, texcoord, normal, packed.
//   position  offset  0  (12 bytes)
//   texCoord  offset 12  ( 8 bytes)
//   normal    offset 20  (12 bytes)
//   stride 32
struct Vertex
{
	glm::vec3 position;
	glm::vec2 texCoord;
	glm::vec3 normal;
};
static_assert(sizeof(Vertex) == 32, "Vertex must be 32 bytes, check the layout");

class Mesh
{
public:
	Mesh();
	~Mesh();
	Mesh(const Mesh&) = delete; // owns GL buffers, a copy would delete them twice
	Mesh& operator=(const Mesh&) = delete;

	void draw();
	void drawInstanced(unsigned int instanceCount); // Week 8 task 2: every copy in one call
	// the instance count comes from a draw command in a GPU buffer (frustum culling in move.comp)
	void drawIndirect(GLuint indirectBuffer);
	unsigned int indexCount() const { return drawCount; }
	void init(const Vertex* vertices, unsigned int numVertices, const unsigned int* indices, unsigned int numIndices);
	void loadModel(const std::string& filename);
	void initModel(const IndexedModel& model);

private:
	GLuint vao; // DSA vertex array, describes the layout below
	GLuint vbo; // one buffer, every vertex interleaved
	GLuint ebo; // index buffer
	unsigned int drawCount; //how much of the vertexArrayObject do we want to draw
};
