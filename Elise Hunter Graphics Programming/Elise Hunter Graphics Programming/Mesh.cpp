#include "Mesh.h"
#include <vector>
#include <cstddef> // offsetof

// Attribute index is what the shader sees (layout location 0, 1, 2).
// Binding slot 0 is the one vertex buffer every attribute reads from.
static const GLuint VERTEX_BINDING_SLOT = 0;

void Mesh::initModel(const IndexedModel& model)
{
	// Task 1: zip the three separate vectors into one interleaved array.
	std::vector<Vertex> vertices(model.positions.size());
	for (unsigned int i = 0; i < vertices.size(); i++)
	{
		vertices[i].position = model.positions[i];
		vertices[i].texCoord = model.texCoords[i];
		vertices[i].normal = model.normals[i];
	}

	init(vertices.data(), (unsigned int)vertices.size(), model.indices.data(), (unsigned int)model.indices.size());
}

void Mesh::init(const Vertex* vertices, unsigned int numVertices, const unsigned int* indices, unsigned int numIndices)
{
	drawCount = numIndices;

	// Immutable storage, flags 0: the mesh never changes after this call,
	// so nothing is allowed to write to it. The driver can place it in the
	// fastest memory it has.
	glCreateBuffers(1, &vbo);
	glNamedBufferStorage(vbo, numVertices * sizeof(Vertex), vertices, 0);

	glCreateBuffers(1, &ebo);
	glNamedBufferStorage(ebo, numIndices * sizeof(unsigned int), indices, 0);

	// DSA vertex array. No glBindVertexArray, every call names the VAO.
	glCreateVertexArrays(1, &vao);
	glVertexArrayVertexBuffer(vao, VERTEX_BINDING_SLOT, vbo, 0, sizeof(Vertex));
	glVertexArrayElementBuffer(vao, ebo);

	struct Attrib { GLuint index; GLint count; GLuint offset; };
	const Attrib attribs[] = {
		{ 0, 3, offsetof(Vertex, position) },
		{ 1, 2, offsetof(Vertex, texCoord) },
		{ 2, 3, offsetof(Vertex, normal) },
	};

	for (const Attrib& a : attribs)
	{
		glEnableVertexArrayAttrib(vao, a.index);
		glVertexArrayAttribFormat(vao, a.index, a.count, GL_FLOAT, GL_FALSE, a.offset);
		glVertexArrayAttribBinding(vao, a.index, VERTEX_BINDING_SLOT);
	}
}

Mesh::Mesh()
{
	drawCount = 0;
	vao = 0;
	vbo = 0;
	ebo = 0;
}

void Mesh::loadModel(const std::string& filename)
{
	initModel(OBJModel(filename).ToIndexedModel());
}

Mesh::~Mesh()
{
	glDeleteVertexArrays(1, &vao);
	glDeleteBuffers(1, &vbo);
	glDeleteBuffers(1, &ebo);
}

void Mesh::draw()
{
	glBindVertexArray(vao);
	glDrawElements(GL_TRIANGLES, drawCount, GL_UNSIGNED_INT, 0);
	glBindVertexArray(0);
}

// Week 8 task 2. Same VAO, same indices, instanceCount runs of the vertex
// shader per vertex. gl_InstanceID in the shader counts 0 to instanceCount-1.
void Mesh::drawIndirect(GLuint indirectBuffer)
{
	glBindVertexArray(vao);
	glBindBuffer(GL_DRAW_INDIRECT_BUFFER, indirectBuffer);
	glDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_INT, nullptr); // offset 0 into the buffer
	glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
	glBindVertexArray(0);
}

void Mesh::drawInstanced(unsigned int instanceCount)
{
	glBindVertexArray(vao);
	glDrawElementsInstanced(GL_TRIANGLES, drawCount, GL_UNSIGNED_INT, 0, instanceCount);
	glBindVertexArray(0);
}
