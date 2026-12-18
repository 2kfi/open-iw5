#include <std_include.hpp>
#include <loader/module_loader.hpp>
#include "game/game.hpp"

#include "command.hpp"
#include "console.hpp"

#include <charconv>
#include <string>

namespace
{
	constexpr unsigned short default_coop_port = 27016;

	bool parse_port(const char* text, unsigned short& port)
	{
		if (!text || !*text) return false;

		unsigned int value = 0;
		const auto end = text + std::strlen(text);
		const auto result = std::from_chars(text, end, value);
		if (result.ec != std::errc{} || result.ptr != end || value == 0 || value > 65535)
		{
			return false;
		}

		port = static_cast<unsigned short>(value);
		return true;
	}

	bool is_ipv4_address(const char* text)
	{
		if (!text || !*text) return false;

		IN_ADDR address{};
		return InetPtonA(AF_INET, text, &address) == 1;
	}
}

class coop final : public module
{
public:
	void post_load() override
	{
		if (!game::is_sp()) return;

		// The SP engine already registers its native connect <ip> [port] command.
		// Do not shadow it with another Cmd_AddCommandInternal handler.

		command::add("coop_listen", [](const command::params& params)
		{
			if (params.size() != 1)
			{
				console::info("Usage: coop_listen\n");
				console::info("Host a Private Online Match, select a mission, then run coop_listen.\n");
				return;
			}

			console::info("Queueing the Special Ops private-listen command...\n");
			command::execute("startPrivateListen");
		});

		command::add("coop_join", [](const command::params& params)
		{
			if (params.size() < 2 || params.size() > 3)
			{
				console::info("Usage: coop_join <host-ipv4> [port=27016]\n");
				return;
			}

			if (!is_ipv4_address(params.get(1)))
			{
				console::error("coop_join requires a numeric IPv4 address\n");
				return;
			}

			auto port = default_coop_port;
			if (params.size() == 3 && !parse_port(params.get(2), port))
			{
				console::error("Invalid co-op port '%s' (expected 1-65535)\n", params.get(2));
				return;
			}

			const auto sequence = std::format(
				"startPrivateListen\nconnect {} {}\n", params.get(1), port);
			console::info("Queueing the Special Ops listen/connect sequence for %s:%u...\n",
				params.get(1), port);
			command::execute(sequence);
		});

		console::info("Special Ops workflow helpers registered (SP only)\n");
	}
};

REGISTER_MODULE(coop)
