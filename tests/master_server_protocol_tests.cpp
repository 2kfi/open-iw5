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

	// Command tokens must be delimited; malformed or empty challenges are rejected.
	{
		packet parsed{};
		const auto make_wire = [](const std::string& body)
		{
			return std::string("\xff\xff\xff\xff", 4) + body;
		};
		const auto no_challenge = make_wire("getinfo");
		const auto empty_challenge = make_wire("getinfo ");
		const auto command_prefix = make_wire("getinfoXYZ");
		const auto extra_token = make_wire("getinfo first second");
		const auto bad_info_response = make_wire("infoResponseXYZ");
		CHECK(!parse(no_challenge.c_str(), static_cast<int>(no_challenge.size()), parsed));
		CHECK(!parse(empty_challenge.c_str(), static_cast<int>(empty_challenge.size()), parsed));
		CHECK(!parse(command_prefix.c_str(), static_cast<int>(command_prefix.size()), parsed));
		CHECK(!parse(extra_token.c_str(), static_cast<int>(extra_token.size()), parsed));
		CHECK(!parse(bad_info_response.c_str(), static_cast<int>(bad_info_response.size()), parsed));
		CHECK(parsed.type == packet_type::unknown);
		CHECK(parsed.challenge.empty());
	}

	// Tab-separated challenges and trailing packet whitespace are accepted.
	{
		const std::string wire = std::string("\xff\xff\xff\xff", 4) + "getinfo\tdeadbeef\r\n";
		packet parsed{};
		CHECK(parse(wire.c_str(), static_cast<int>(wire.size()), parsed));
		CHECK(parsed.type == packet_type::getinfo);
		CHECK(parsed.challenge == "deadbeef");
	}

	// NUL terminates the challenge even when the received datagram contains padding bytes.
	{
		std::string wire("\xff\xff\xff\xff", 4);
		wire += "getinfo\tdeadbeef";
		wire.push_back('\0');
		wire += "padding";

		packet parsed{};
		CHECK(parse(wire.data(), static_cast<int>(wire.size()), parsed));
		CHECK(parsed.type == packet_type::getinfo);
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

	// Backslashes and control bytes cannot break the info-string field structure.
	{
		server_data hostile = data;
		hostile.description = "bad\\name\nInjected";
		hostile.description.push_back('\0');
		hostile.description += "Trailing";

		const auto info = info_string(hostile, key_values, "challenge");
		CHECK(info.find("\\hostname\\bad/name Injected Trailing") != std::string::npos);
		CHECK(info.find('\n') == std::string::npos);
		CHECK(info.find('\0') == std::string::npos);

		auto hostile_fields = key_values;
		hostile_fields.emplace_back("custom\\key", "value\rnext");
		const auto safe = info_string(data, hostile_fields, "challenge");
		CHECK(safe.find("\\custom/key\\value next") != std::string::npos);
		CHECK(safe.find('\r') == std::string::npos);
	}

	if (failures == 0)
	{
		std::cout << "master_server_protocol tests: all checks passed\n";
	}

	return failures == 0 ? 0 : 1;
}
