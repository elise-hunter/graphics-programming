#include "GpuTimers.h"

GpuTimers::GpuTimers()
{
	sectionCount = 0;
	frame = 0;
	for (int f = 0; f < 2; f++)
		for (int s = 0; s < MAX_SECTIONS; s++)
		{
			queries[f][s] = 0;
			started[f][s] = false;
		}
	reset();
}

GpuTimers::~GpuTimers()
{
	if (sectionCount > 0)
	{
		glDeleteQueries(sectionCount, queries[0]);
		glDeleteQueries(sectionCount, queries[1]);
	}
}

void GpuTimers::init(int sections)
{
	sectionCount = sections < MAX_SECTIONS ? sections : MAX_SECTIONS;
	glCreateQueries(GL_TIME_ELAPSED, sectionCount, queries[0]);
	glCreateQueries(GL_TIME_ELAPSED, sectionCount, queries[1]);
}

void GpuTimers::begin(int section)
{
	glBeginQuery(GL_TIME_ELAPSED, queries[frame & 1][section]);
	started[frame & 1][section] = true;
}

void GpuTimers::end()
{
	glEndQuery(GL_TIME_ELAPSED);
}

void GpuTimers::endFrame()
{
	// last frame's queries: the GPU has had a whole frame to finish them
	const int previous = (frame + 1) & 1;
	if (frame > 0)
	{
		for (int s = 0; s < sectionCount; s++)
		{
			if (!started[previous][s])
				continue;
			GLuint64 ns = 0;
			glGetQueryObjectui64v(queries[previous][s], GL_QUERY_RESULT, &ns);
			totalsMs[s] += ns / 1.0e6;
			started[previous][s] = false;
		}
		timedFrames++;
	}
	frame++;
}

double GpuTimers::averageMs(int section) const
{
	return timedFrames > 0 ? totalsMs[section] / timedFrames : 0.0;
}

double GpuTimers::totalAverageMs() const
{
	double total = 0.0;
	for (int s = 0; s < sectionCount; s++)
		total += averageMs(s);
	return total;
}

void GpuTimers::reset()
{
	for (int s = 0; s < MAX_SECTIONS; s++)
		totalsMs[s] = 0.0;
	timedFrames = 0;
}
