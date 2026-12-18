#include "master_server_protocol.hpp"
#include <cctype>
#include <cstring>
namespace
{
	void append_escaped(std::string& out, const std::string& value)
	{
		for (const char c : value) out.push_back(c == '\\' ? '/' : c);
	}
	void append_field(std::string& out, const std::string& key, const std::string& value)
	{
		out.push_back('\\'); append_escaped(out, key);
		out.push_back('\\'); append_escaped(out, value);
	}
	bool command_matches(const std::string& payload, const char* command)
	{
		const auto length = std::strlen(command);
		return payload.compare(0, length, command) == 0
			&& (payload.size() == length || payload[length] == ' ' || payload[length] == '\t');
	}
	bool is_trim_character(const char value)
	{
		return value == '\0' || std::isspace(static_cast<unsigned char>(value)) != 0;
	}
}
namespace master_server_protocol
{
	std::string info_string(const server_data& data,
		const std::vector<std::pair<std::string, std::string>>& key_values, const std::string& challenge)
	{
		std::string result;
		append_field(result, "gamename", data.product);
		append_field(result, "protocol", std::to_string(data.protocol_version));
		for (const auto& [key, value] : key_values) append_field(result, key, value);
		append_field(result, "hostname", data.description);
		append_field(result, "challenge", challenge);
		return result;
	}
	std::string heartbeat_packet()
	{
		std::string result(prefix, sizeof(prefix));
		result += "heartbeat";
		return result;
	}
	std::string info_response_packet(const server_data& data,
		const std::vector<std::pair<std::string, std::string>>& key_values, const std::string& challenge)
	{
		std::string result(prefix, sizeof(prefix));
		result += "infoResponse ";
		result += info_string(data, key_values, challenge);
		return result;
	}
	bool parse(const char* data, const int size, packet& out)
	{
		out = {};
		if (!data || size < static_cast<int>(sizeof(prefix)) + 1) return false;
		if (std::memcmp(data, prefix, sizeof(prefix)) != 0) return false;
		const std::string payload(data + sizeof(prefix), static_cast<std::size_t>(size) - sizeof(prefix));
		if (command_matches(payload, "getinfo"))
		{
			auto challenge = payload.substr(7);
			const auto start = challenge.find_first_not_of(" \t");
			challenge = start == std::string::npos ? std::string{} : challenge.substr(start);
			while (!challenge.empty() && is_trim_character(challenge.back())) challenge.pop_back();
			if (challenge.empty() || challenge.find_first_of(" \t\r\n") != std::string::npos) return false;
			out.type = packet_type::getinfo;
			out.challenge = std::move(challenge);
			return true;
		}
		if (command_matches(payload, "infoResponse"))
		{
			out.type = packet_type::info_response;
			return true;
		}
		return false;
	}
}
