#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#include "utils/master_endpoint.hpp"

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

	void write_u32(std::vector<std::uint8_t>& out, const std::uint32_t value)
	{
		for (int i = 0; i < 4; i++)
		{
			out.push_back(static_cast<std::uint8_t>((value >> (i * 8)) & 0xFF));
		}
	}

	// movl $imm32, disp8(%ebp)
	void movl(std::vector<std::uint8_t>& out, const std::uint32_t value)
	{
		out.push_back(0xC7);
		out.push_back(0x45);
		out.push_back(0xD8);
		write_u32(out, value);
	}

	void push_imm(std::vector<std::uint8_t>& out, const std::uint32_t value)
	{
		out.push_back(0x68);
		write_u32(out, value);
	}

	// Builds a module image that mimics the engine's endpoint builder: two 16-byte blobs whose
	// XOR is an IP address, a port literal and the "%s:%hu" format string.
	struct fixture
	{
		std::vector<std::uint8_t> module;
		std::size_t code_offset{};
		std::size_t code_size{};
		std::uint32_t module_base{};
		std::string ip;
		unsigned port{};
	};

	fixture make_fixture(const std::string& ip, const unsigned port)
	{
		fixture result{};
		result.ip = ip;
		result.port = port;
		// The engine is a 32-bit image, so its absolute addresses are relative to an image base.
		result.module_base = 0x10000;

		std::string target = ip;
		target.push_back('\0');
		target.resize(16, '\0');

		std::vector<std::uint32_t> blob_a(4);
		const std::uint32_t blob_b[4] = {0x4C654F4Bu, 0x39556DCAu, 0x2F9CF60Cu, 0xD601088Fu};
		for (std::size_t i = 0; i < 4; i++)
		{
			std::uint32_t target_dword = 0;
			for (int byte = 0; byte < 4; byte++)
			{
				target_dword |= static_cast<std::uint32_t>(static_cast<std::uint8_t>(target[i * 4 + byte]))
				               << (byte * 8);
			}
			blob_a[i] = blob_b[i] ^ target_dword;
		}

		// The data section comes first so the format string has a known address.
		const std::size_t data_offset = 0x1000;
		result.module.resize(data_offset, 0x90);
		const auto format_offset = result.module.size();
		const char* format = "%s:%hu";
		result.module.insert(result.module.end(), format, format + std::strlen(format) + 1);

		result.code_offset = result.module.size();
		for (const auto value : blob_a)
		{
			movl(result.module, value);
		}
		for (const auto value : blob_b)
		{
			movl(result.module, value);
		}
		push_imm(result.module, port);
		const auto format_push = result.module.size();
		push_imm(result.module, 0);
		result.code_size = result.module.size() - result.code_offset;

		// The vector may have moved while it grew, so the format string address is patched in
		// once the image is complete.
		const auto format_address = static_cast<std::uint32_t>(result.module_base + format_offset);
		for (int i = 0; i < 4; i++)
		{
			result.module[format_push + 1 + i] = static_cast<std::uint8_t>((format_address >> (i * 8)) & 0xFF);
		}

		return result;
	}
}

int run_master_endpoint_tests()
{
	using master_endpoint::site;

	// The scanner finds the builder and reports the baked endpoint.
	{
		const auto fixture = make_fixture("204.216.214.159", 20810);
		site found{};
		CHECK(master_endpoint::find(fixture.module.data() + fixture.code_offset, fixture.code_size,
		                            fixture.module.data(), fixture.module.size(), fixture.module_base, found));
		CHECK(found.current_ip == "204.216.214.159");
		CHECK(found.current_port == 20810);

		// The replacement blobs make the XOR produce the requested address.
		const auto blobs = master_endpoint::replacement_blobs(found, "127.0.0.1");
		std::string xored;
		for (std::size_t d = 0; d < 4; d++)
		{
			for (int i = 0; i < 4; i++)
			{
				const auto a = (found.blob_a[d] >> (i * 8)) & 0xFF;
				const auto b = (blobs[d] >> (i * 8)) & 0xFF;
				xored.push_back(static_cast<char>(a ^ b));
			}
		}
		CHECK(xored.compare(0, 10, std::string("127.0.0.1\0", 10)) == 0);
	}

	// The stored blobs resolve to the baked endpoint, and to the replacement after patching.
	{
		const auto fixture = make_fixture("204.216.214.159", 20810);
		site found{};
		CHECK(master_endpoint::find(fixture.module.data() + fixture.code_offset, fixture.code_size,
		                            fixture.module.data(), fixture.module.size(), fixture.module_base, found));
		CHECK(master_endpoint::resolve_ip(found) == "204.216.214.159");

		const auto blobs = master_endpoint::replacement_blobs(found, "127.0.0.1");
		for (std::size_t i = 0; i < blobs.size(); i++)
		{
			found.blob_b[i] = blobs[i];
		}
		CHECK(master_endpoint::resolve_ip(found) == "127.0.0.1");
	}

	// A different baked endpoint is found too.
	{
		const auto fixture = make_fixture("10.0.0.7", 27960);
		site found{};
		CHECK(master_endpoint::find(fixture.module.data() + fixture.code_offset, fixture.code_size,
		                            fixture.module.data(), fixture.module.size(), fixture.module_base, found));
		CHECK(found.current_ip == "10.0.0.7");
		CHECK(found.current_port == 27960);
	}

	// An image without the builder is rejected.
	{
		std::vector<std::uint8_t> empty(64, 0x90);
		site found{};
		CHECK(!master_endpoint::find(empty.data(), empty.size(), empty.data(), empty.size(), 0x10000, found));
	}

	// Dotted quad validation includes numeric octet bounds, not just dotted shape.
	{
		CHECK(master_endpoint::is_dotted_quad("127.0.0.1"));
		CHECK(master_endpoint::is_dotted_quad("0.0.0.0"));
		CHECK(master_endpoint::is_dotted_quad("255.255.255.255"));
		CHECK(!master_endpoint::is_dotted_quad("127.0.0"));
		CHECK(!master_endpoint::is_dotted_quad("127.0.0.1.2"));
		CHECK(!master_endpoint::is_dotted_quad("localhost"));
		CHECK(!master_endpoint::is_dotted_quad(""));
		CHECK(!master_endpoint::is_dotted_quad("256.0.0.1"));
		CHECK(!master_endpoint::is_dotted_quad("1.2.3.999"));
		CHECK(!master_endpoint::is_dotted_quad("1.2.3.-1"));
		CHECK(!master_endpoint::is_dotted_quad("1.2.3.1000"));
		CHECK(!master_endpoint::is_dotted_quad("1..3.4"));
		CHECK(!master_endpoint::is_dotted_quad("1.2.3."));
	}

	if (failures == 0)
	{
		std::cout << "master_endpoint tests: all checks passed\n";
	}

	return failures == 0 ? 0 : 1;
}
