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

	void print_net_port()
	{
		const auto* dvar = game::native::Dvar_FindVar
			? game::native::Dvar_FindVar("net_port")
			: nullptr;
		if (!dvar)
		{
			console::error("net_port is not registered; cannot report the configured co-op port.\n");
			return;
		}

		if (dvar->type != game::native::DVAR_TYPE_INT)
		{
			console::error("net_port has an unexpected dvar type (%d); cannot read it as a port.\n",
				static_cast<int>(dvar->type));
			return;
		}

		const auto current_port = dvar->current.integer;
		if (current_port < 1 || current_port > 65535)
		{
			console::error("net_port has an invalid current value (%d); expected 1-65535.\n", current_port);
			return;
		}

		console::info("net_port = %d (current configured value)\n", current_port);
		if ((dvar->flags & game::native::DVAR_LATCH) != 0 && dvar->latched.integer != current_port)
		{
			console::info("net_port latched value = %d (pending engine restart)\n",
				dvar->latched.integer);
		}

		console::info("This reports the dvar value; it does not verify that a UDP listener is bound.\n");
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

		command::add("coop_port", [](const command::params& params)
		{
			if (params.size() != 1)
			{
				console::info("Usage: coop_port\n");
				return;
			}

			print_net_port();
		});

		command::add("coop_listen", [](const command::params& params)
		{
			if (params.size() != 1)
			{
				console::info("Usage: coop_listen\n");
				console::info("Enter the Private Online Match lobby and select a mission first.\n");
				return;
			}

			console::info("Queueing the reference startPrivateListen command...\n");
			console::info("This wrapper does not implement the private-listen/party component itself.\n");
			// Print net_port after the listen command has had a chance to run.
			command::execute("startPrivateListen\ncoop_port");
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

			console::info("Targeting host %s on UDP port %u. Confirm this matches the host's coop_port output.\n",
				params.get(1), port);
			console::info("The host must already have a working Special Ops private listener.\n");

			const auto sequence = std::format(
				"startPrivateListen\nconnect {} {}\n", params.get(1), port);
			command::execute(sequence);
		});

		console::info("Special Ops workflow wrappers registered (SP only); use coop_port to report net_port.\n");
	}
};

REGISTER_MODULE(coop)
