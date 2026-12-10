#pragma once
#include <GL\glew.h>

// GPU time spent on a few passes of a frame (the lamp's room, metal and glass; the
// Week 9 lab's compute and draw), from
// GL_TIME_ELAPSED queries. Each pass has two queries, used on alternate frames:
// a frame's results are read one frame later, when the GPU has finished with them,
// so reading never makes the CPU wait for the GPU. Times are averaged until reset.
class GpuTimers
{
public:
	static const int MAX_SECTIONS = 4;

	GpuTimers();
	~GpuTimers();
	GpuTimers(const GpuTimers&) = delete;
	GpuTimers& operator=(const GpuTimers&) = delete;

	void init(int sections);
	void begin(int section); // passes cannot overlap: end one before the next begins
	void end();
	void endFrame(); // after the frame's last pass: collect the previous frame

	double averageMs(int section) const;
	double totalAverageMs() const;   // all sections together
	int framesTimed() const { return timedFrames; }
	void reset();

private:
	GLuint queries[2][MAX_SECTIONS];
	bool started[2][MAX_SECTIONS]; // a pass that never ran this frame has nothing to read
	int sectionCount;
	unsigned int frame;
	double totalsMs[MAX_SECTIONS];
	int timedFrames;
};
