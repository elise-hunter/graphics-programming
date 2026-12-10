#pragma once

#include <glm/glm.hpp>
#include <glm/gtx/transform.hpp>

// Week 7: per-frame camera data for every shader. Matches CameraBlock (std140, binding 0).
struct CameraData
{
	glm::mat4 view; // offset   0
	glm::mat4 projection; // offset  64
	glm::vec3 position; // offset 128
	float pad; // offset 140
};
static_assert(sizeof(CameraData) == 144, "CameraData does not match std140 CameraBlock");

struct Camera
{
public:
	void initCamera(const glm::vec3& startPos, float fov, float aspect, float nearClip, float farClip)
	{
		pos = startPos;
		forward = glm::vec3(0.0f, 0.0f, 1.0f);
		up = glm::vec3(0.0f, 1.0f, 0.0f);
		projection = glm::perspective(fov, aspect, nearClip, farClip);
	}

	// move without changing the lens; call setLook after to aim it again
	void setPos(const glm::vec3& newPos)
	{
		pos = newPos;
	}

	// what the camera UBO holds, ready for glNamedBufferSubData
	CameraData getBufferData() const
	{
		CameraData data;
		data.view = getView();
		data.projection = getProjection();
		data.position = pos;
		data.pad = 0.0f;
		return data;
	}

	void setLook(const glm::vec3& target)
	{
		forward = glm::normalize(target - pos);
	}

	glm::mat4 getProjection() const
	{
		return projection;
	}

	glm::mat4 getView() const
	{
		return glm::lookAt(pos, pos + forward, up);
	}

private:
	glm::mat4 projection;
	glm::vec3 pos;
	glm::vec3 forward;
	glm::vec3 up;
};
