#pragma once

#include <string>
#include <utility>
#include <vector>

// Wire format of the DP (id Tech) master server protocol.
//
// Every packet starts with four 0xFF bytes. A game server registers with "heartbeat", the master
// answers "getinfo <challenge>" and the server completes the registration with
// "infoResponse <info string>". The info string is a sequence of "\key\value" pairs.
namespace master_server_protocol
{
	inline constexpr char prefix[4] = {'\xFF', '\xFF', '\xFF', '\xFF'};

	enum class packet_type
	{
		unknown,
		getinfo,
		info_response,
	};

	struct packet
	{
		packet_type type{packet_type::unknown};
		std::string challenge{};
	};

	struct server_data
	{
		unsigned short protocol_version{};
		bool dedicated{};
		std::string region{};
		std::string product{};   // gamename, for example "IW5"
		unsigned short max_clients{};
		bool password_protected{};
		std::string description{}; // hostname
	};

	// "\gamename\IW5\protocol\1\clients\2\bots\0\hostname\Name\challenge\<challenge>"
	std::string info_string(const server_data& data,
	                        const std::vector<std::pair<std::string, std::string>>& key_values,
	                        const std::string& challenge);

	std::string heartbeat_packet();
	std::string info_response_packet(const server_data& data,
	                                 const std::vector<std::pair<std::string, std::string>>& key_values,
	                                 const std::string& challenge);

	// Parses a packet received from a master server. Returns false for anything that is not a
	// DP packet this client understands.
	bool parse(const char* data, int size, packet& out);
}
