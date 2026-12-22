#include <std_include.hpp>
#include <loader/module_loader.hpp>
#include "game/game.hpp"

#include "command.hpp"
#include "console.hpp"

#include <charconv>
#include <iphlpapi.h>
#include <string>

#pragma comment(lib, "iphlpapi.lib")

namespace
{
	constexpr unsigned short default_coop_port = 27016;

	struct net_port_info
	{
		unsigned short current{};
		bool has_latched_value{};
		int latched_value{};
	};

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

	bool read_net_port(net_port_info& port)
	{
		const auto* dvar = game::native::Dvar_FindVar
			? game::native::Dvar_FindVar("net_port")
			: nullptr;
		if (!dvar)
		{
			console::error("net_port is not registered; cannot inspect the co-op endpoint.\n");
			return false;
		}

		if (dvar->type != game::native::DVAR_TYPE_INT)
		{
			console::error("net_port has an unexpected dvar type (%d); cannot read it as a port.\n",
				static_cast<int>(dvar->type));
			return false;
		}

		const auto current_port = dvar->current.integer;
		if (current_port < 1 || current_port > 65535)
		{
			console::error("net_port has an invalid current value (%d); expected 1-65535.\n", current_port);
			return false;
		}

		port.current = static_cast<unsigned short>(current_port);
		port.has_latched_value = (dvar->flags & game::native::DVAR_LATCH) != 0
			&& dvar->latched.integer != current_port;
		port.latched_value = dvar->latched.integer;
		return true;
	}

	void print_net_port(const net_port_info& port)
	{
		console::info("net_port = %u (current configured value)\n", port.current);
		if (port.has_latched_value)
		{
			console::info("net_port latched value = %d (pending engine restart)\n", port.latched_value);
		}
	}

	void print_udp_binding_status(const unsigned short port)
	{
		// The UDP table can change between the size query and the actual read.
		// Retry a few times rather than reporting a transient buffer-size race.
		for (int attempt = 0; attempt < 3; ++attempt)
		{
			DWORD buffer_size = 0;
			const auto size_result = GetExtendedUdpTable(
				nullptr, &buffer_size, FALSE, AF_INET, UDP_TABLE_OWNER_PID, 0);

			if (size_result != ERROR_INSUFFICIENT_BUFFER && size_result != NO_ERROR)
			{
				console::error("Could not inspect IPv4 UDP endpoints (GetExtendedUdpTable error %lu).\n",
					size_result);
				return;
			}

			if (buffer_size == 0)
			{
				console::info("No IPv4 UDP endpoints are currently registered in the system table.\n");
				return;
			}

			std::vector<unsigned char> buffer(buffer_size);
			const auto read_result = GetExtendedUdpTable(
				buffer.data(), &buffer_size, FALSE, AF_INET, UDP_TABLE_OWNER_PID, 0);

			if (read_result == ERROR_INSUFFICIENT_BUFFER)
			{
				continue;
			}

			if (read_result != NO_ERROR)
			{
				console::error("Could not read IPv4 UDP endpoints (GetExtendedUdpTable error %lu).\n",
					read_result);
				return;
			}

			const auto* table = reinterpret_cast<const MIB_UDPTABLE_OWNER_PID*>(buffer.data());
			const auto process_id = GetCurrentProcessId();
			unsigned int matches = 0;

			for (DWORD i = 0; i < table->dwNumEntries; ++i)
			{
				const auto& row = table->table[i];
				const auto local_port = ntohs(static_cast<u_short>(row.dwLocalPort));
				if (row.dwOwningPid != process_id || local_port != port)
				{
					continue;
				}

				IN_ADDR local_address{};
				local_address.S_un.S_addr = row.dwLocalAddr;
				char address_text[INET_ADDRSTRLEN]{};
				const auto* formatted_address = InetNtopA(
					AF_INET, &local_address, address_text, sizeof(address_text));

				console::info("Found this process's UDP endpoint on %s:%u.\n",
					formatted_address ? formatted_address : "unknown", local_port);
				++matches;
			}

			if (matches == 0)
			{
				console::info("No IPv4 UDP endpoint owned by this process is bound to net_port %u.\n", port);
			}
			else
			{
				console::info("Found %u matching IPv4 UDP endpoint(s) owned by this process.\n", matches);
			}

			console::info("A bound UDP endpoint does not prove that Special Ops is accepting peers or that the host is reachable.\n");
			console::info("This check covers IPv4 endpoints only.\n");
			return;
		}

		console::error("The IPv4 UDP endpoint table kept changing; unable to complete the inspection.\n");
	}

	void print_coop_status()
	{
		net_port_info port{};
		if (!read_net_port(port)) return;

		print_net_port(port);
		print_udp_binding_status(port.current);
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

			net_port_info port{};
			if (read_net_port(port)) print_net_port(port);
		});

		command::add("coop_status", [](const command::params& params)
		{
			if (params.size() != 1)
			{
				console::info("Usage: coop_status\n");
				return;
			}

			print_coop_status();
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
			console::info("The following status check reports this process's local UDP binding; it does not validate a co-op session.\n");
			command::execute("startPrivateListen\ncoop_status");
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
				"startPrivateListen\ncoop_status\nconnect {} {}\n", params.get(1), port);
			command::execute(sequence);
		});

		console::info("Special Ops workflow wrappers registered (SP only); use coop_status to inspect the local UDP binding.\n");
	}
};

REGISTER_MODULE(coop)
