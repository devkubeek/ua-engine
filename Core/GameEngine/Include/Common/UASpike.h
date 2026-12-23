#pragma once
// UA build: what a picture costs, part by part. Only with UA_SELFTEST set; otherwise it costs one test of a flag.
// [SPIKE] names a part that was long in a single picture, [COST] says every five seconds what a part takes on average.
#include <chrono>
#include <cstdio>
#include <cstdlib>

class UASpike
{
public:
	typedef std::chrono::steady_clock Clock;
	struct Tally { double ms = 0.0, worst = 0.0; int times = 0, things = 0; Clock::time_point since = Clock::now(); };

	/// long_: from how many ms on a single run is worth a line
	explicit UASpike(const char *name, double long_ = 3.0, Tally *tally = nullptr) : m_name(on() ? name : nullptr), m_long(long_), m_tally(tally)
	{
		if (m_name)
			m_start = Clock::now();
	}
	~UASpike() { stop(); }
	void stop()
	{
		if (!m_name)
			return;
		const Clock::time_point now = Clock::now();
		const double ms = std::chrono::duration<double, std::milli>(now - m_start).count();
		if (ms > m_long)
			fprintf(stderr, "[SPIKE] %s %.1f ms\n", m_name, ms);
		if (m_tally)
		{
			Tally &t = *m_tally;
			t.ms += ms;
			t.worst = ms > t.worst ? ms : t.worst;
			++t.times;
			if (std::chrono::duration<double>(now - t.since).count() > 5.0)
			{
				fprintf(stderr, "[COST] %s: %d times, %.2f ms on average, worst %.1f ms, %d things each\n", m_name, t.times, t.ms / t.times, t.worst, t.things / t.times);
				t = Tally();
			}
		}
		m_name = nullptr;
	}
	/// this part is over, the next one begins
	void next(const char *name, double long_, Tally *tally)
	{
		stop();
		m_name = on() ? name : nullptr;
		m_long = long_;
		m_tally = tally;
		if (m_name)
			m_start = Clock::now();
	}
	static bool on()
	{
		static const bool s_on = getenv("UA_SELFTEST") != nullptr;
		return s_on;
	}
private:
	const char *m_name;
	double m_long;
	Tally *m_tally;
	Clock::time_point m_start;
};
