#include "master_server_protocol.hpp"

#include <cstring>

namespace
{
	void append_escaped(std::string& out, const std::string& value)
	{
		for (const char c : value)
		{
			// Backslashes separate the fields, so they cannot appear inside a value.
			out.push_back(c == '\\' ? '/' : c);
		}
	}

	void append_field(std::string& out, const std::string& key, const std::string& value)
	{
		out.push_back('\\');
		append_escaped(out, key);
		out.push_back('\\');
		append_escaped(out, value);
	}
}

namespace master_server_protocol
{
	std::string info_string(const server_data& data,
	                        const std::vector<std::pair<std::string, std::string>>& key_values,
	                        const std::string& challenge)
	{
		std::string result;

		append_field(result, "gamename", data.product);
		append_field(result, "protocol", std::to_string(data.protocol_version));

		for (const auto& [key, value] : key_values)
		{
			append_field(result, key, value);
		}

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
	                                 const std::vector<std::pair<std::string, std::string>>& key_values,
	                                 const std::string& challenge)
	{
		std::string result(prefix, sizeof(prefix));
		result += "infoResponse ";
		result += info_string(data, key_values, challenge);
		return result;
	}

	bool parse(const char* data, const int size, packet& out)
	{
		if (!data || size < static_cast<int>(sizeof(prefix)) + 1) return false;
		if (std::memcmp(data, prefix, sizeof(prefix)) != 0) return false;

		const char* body = data + sizeof(prefix);
		const std::size_t length = static_cast<std::size_t>(size) - sizeof(prefix);

		const std::string payload(body, length);
		if (payload.rfind("getinfo", 0) == 0)
		{
			out.type = packet_type::getinfo;

			auto challenge = payload.substr(7);
			const auto start = challenge.find_first_not_of(" \t");
			challenge = start == std::string::npos ? std::string{} : challenge.substr(start);
			while (!challenge.empty() && (challenge.back() == '\0' || challenge.back() == ' '))
			{
				challenge.pop_back();
			}
			out.challenge = challenge;
			return true;
		}

		if (payload.rfind("infoResponse", 0) == 0)
		{
			out.type = packet_type::info_response;
			return true;
		}

		return false;
	}
}
