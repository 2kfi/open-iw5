#include <chrono>
#include <iostream>

#include "steam/master_server_heartbeat.hpp"

namespace
{
	int failures = 0;

	void check(const bool condition, const char* expression, const int line)
	{
		if (!condition)
		{
			++failures;
			std::cerr << "FAIL line " << line << ": " << expression << '\n';
		}
	}
}

#define CHECK(expr) check((expr), #expr, __LINE__)

int run_master_heartbeat_schedule_tests()
{
	using namespace std::chrono_literals;
	using schedule = steam::master_heartbeat_schedule;

	schedule heartbeat{};
	const auto start = schedule::time_point{} + 100s;
	const auto interval = 30s;

	// The first heartbeat is immediately due.
	CHECK(heartbeat.due(start, interval));

	// Sending a heartbeat starts the interval.
	heartbeat.mark_sent(start);
	CHECK(!heartbeat.due(start, interval));
	CHECK(!heartbeat.due(start + 29s, interval));

	// A retry becomes due at the exact configured interval.
	CHECK(heartbeat.due(start + 30s, interval));

	// A later configured interval is respected too.
	heartbeat.mark_sent(start + 30s);
	CHECK(!heartbeat.due(start + 34s, 5s));
	CHECK(heartbeat.due(start + 35s, 5s));

	// ForceHeartbeat clears the clock so the next poll sends immediately.
	heartbeat.reset();
	CHECK(heartbeat.due(start + 35s, interval));

	if (failures == 0)
	{
		std::cout << "master heartbeat schedule tests: all checks passed\n";
	}

	return failures == 0 ? 0 : 1;
}
