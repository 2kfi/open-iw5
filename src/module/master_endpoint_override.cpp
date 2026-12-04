#include <std_include.hpp>
#include <loader/loader.hpp>
#include <loader/module.hpp>
#include <utils/hook.hpp>
#include <utils/master_endpoint.hpp>
#include <utils/nt.hpp>

#include <ws2tcpip.h>

#include <cstdlib>

#include <module/console.hpp>

namespace
{
	// Splits "host:port" and resolves the host to an IPv4 address. The engine bakes an IP literal
	// into its endpoint builder, so a hostname has to be resolved before the patch is applied.
	bool resolve_endpoint(const std::string& endpoint, std::string& ip, unsigned& port)
	{
		const auto separator = endpoint.rfind(':');
		if (separator == std::string::npos || separator == 0 || separator + 1 == endpoint.size())
		{
			return false;
		}

		const auto host = endpoint.substr(0, separator);
		port = static_cast<unsigned>(std::strtoul(endpoint.substr(separator + 1).c_str(), nullptr, 10));
		if (port < 1 || port > 65535) return false;

		if (master_endpoint::is_dotted_quad(host))
		{
			ip = host;
			return true;
		}

		addrinfo hints{};
		hints.ai_family = AF_INET;
		hints.ai_socktype = SOCK_DGRAM;

		addrinfo* result = nullptr;
		if (getaddrinfo(host.c_str(), nullptr, &hints, &result) != 0 || !result)
		{
			return false;
		}

		char buffer[INET_ADDRSTRLEN]{};
		const auto address = reinterpret_cast<sockaddr_in*>(result->ai_addr);
		inet_ntop(AF_INET, &address->sin_addr, buffer, sizeof(buffer));
		ip = buffer;

		freeaddrinfo(result);
		return master_endpoint::is_dotted_quad(ip);
	}
}

namespace master_endpoint_override
{
	// Points the engine's master-server lookup at another endpoint.
	//
	// The engine builds "204.216.214.159:20810" from two XORed 16-byte blobs and a port literal.
	// The blobs and the port are rewritten in memory so the engine resolves the configured
	// endpoint instead. Returns false when nothing was changed.
	bool apply(const std::string& endpoint)
	{
		if (endpoint.empty()) return false;

		std::string ip;
		unsigned port = 0;
		if (!resolve_endpoint(endpoint, ip, port))
		{
			console::error("Unable to resolve master endpoint '%s'\n", endpoint.c_str());
			return false;
		}

		const utils::nt::library self;
		auto module = reinterpret_cast<std::uint8_t*>(self.get_ptr());
		const auto optional_header = self.get_optional_header();
		const auto module_size = optional_header->SizeOfImage;
		const auto module_base = optional_header->ImageBase;

		for (const auto& [start, end] : loader::engine_code_ranges())
		{
			master_endpoint::site site;
			if (!master_endpoint::find(module + start, end - start, module, module_size, module_base, site))
			{
				continue;
			}

			const auto blobs = master_endpoint::replacement_blobs(site, ip);
			for (std::size_t i = 0; i < blobs.size(); i++)
			{
				utils::hook::set<std::uint32_t>(module + start + site.blob_offsets[4 + i], blobs[i]);
				site.blob_b[i] = blobs[i];
			}

			utils::hook::set<std::uint32_t>(module + start + site.port_offset, port);
			console::info("Master endpoint overridden: %s:%u -> %s:%u\n", site.current_ip.c_str(),
			              site.current_port, master_endpoint::resolve_ip(site).c_str(), port);
			return true;
		}

		console::error("Unable to find the master endpoint builder in the loaded engine\n");
		return false;
	}
}
