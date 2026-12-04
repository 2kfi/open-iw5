#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#include "steam/master_server_protocol.hpp"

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

#define CHECK(expr) check((expr), #expr, __LINE__)
}

int run_master_server_protocol_tests()
{
	using namespace master_server_protocol;

	server_data data{};
	data.protocol_version = 1;
	data.dedicated = true;
	data.product = "IW5";
	data.description = "REA Test Server";

	std::vector<std::pair<std::string, std::string>> key_values{{"clients", "2"}, {"bots", "0"}};

	// The heartbeat packet is the DP prefix followed by the command.
	{
		const auto packet = heartbeat_packet();
		CHECK(packet.size() == 4 + 9);
		CHECK(packet.compare(0, 4, "\xff\xff\xff\xff") == 0);
		CHECK(packet.compare(4, 9, "heartbeat") == 0);
	}

	// The info string carries the fields the master server expects.
	{
		const auto info = info_string(data, key_values, "abc123");
		CHECK(info == "\\gamename\\IW5\\protocol\\1\\clients\\2\\bots\\0\\hostname\\REA Test Server"
		              "\\challenge\\abc123");
	}

	// The info response packet wraps the info string.
	{
		const auto packet = info_response_packet(data, key_values, "abc123");
		CHECK(packet.compare(0, 4, "\xff\xff\xff\xff") == 0);
		CHECK(packet.compare(4, 13, "infoResponse ") == 0);
		CHECK(packet.find("\\challenge\\abc123") != std::string::npos);
	}

	// A master "getinfo" packet is parsed into the challenge.
	{
		const std::string wire = std::string("\xff\xff\xff\xff", 4) + "getinfo abc123";
		packet parsed{};
		CHECK(parse(wire.c_str(), static_cast<int>(wire.size()), parsed));
		CHECK(parsed.type == packet_type::getinfo);
		CHECK(parsed.challenge == "abc123");
	}

	// Trailing NULs and spaces are stripped from the challenge.
	{
		std::string wire = std::string("\xff\xff\xff\xff", 4) + "getinfo deadbeef\0 ";
		packet parsed{};
		CHECK(parse(wire.c_str(), static_cast<int>(wire.size()), parsed));
		CHECK(parsed.challenge == "deadbeef");
	}

	// Garbage is rejected.
	{
		packet parsed{};
		const std::string wire = "not a dp packet";
		CHECK(!parse(wire.c_str(), static_cast<int>(wire.size()), parsed));
		CHECK(!parse(nullptr, 0, parsed));
		CHECK(!parse("\xff\xff", 2, parsed));
	}

	// Backslashes in values cannot break the field structure.
	{
		server_data hostile = data;
		hostile.description = "bad\\name";
		const auto info = info_string(hostile, key_values, "x");
		CHECK(info.find("\\hostname\\bad/name") != std::string::npos);
	}

	if (failures == 0)
	{
		std::cout << "master_server_protocol tests: all checks passed\n";
	}

	return failures == 0 ? 0 : 1;
}
