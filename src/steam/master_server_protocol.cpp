#include "master_server_protocol.hpp"

#include <cstring>

namespace
{
	void append_escaped(std::string& out, const std::string& value)
	{
		for (const char c : value)
		{
			// Backslashes separate fields; control bytes can terminate or split an info string.
			if (c == '\\')
			{
				out.push_back('/');
			}
			else if (static_cast<unsigned char>(c) < 0x20 || static_cast<unsigned char>(c) == 0x7F)
			{
				out.push_back(' ');
			}
			else
			{
				out.push_back(c);
			}
		}
	}

	void append_field(std::string& out, const std::string& key, const std::string& value)
	{
		out.push_back('\\');
		append_escaped(out, key);
		out.push_back('\\');
		append_escaped(out, value);
	}

	bool is_separator(const char value)
	{
		return value == ' ' || value == '\t' || value == '\r' || value == '\n' || value == '\0';
	}

	bool is_whitespace(const char value)
	{
		return value == ' ' || value == '\t' || value == '\r' || value == '\n';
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
		out = packet{};
		if (!data || size < static_cast<int>(sizeof(prefix)) + 1) return false;
		if (std::memcmp(data, prefix, sizeof(prefix)) != 0) return false;

		const std::string payload(data + sizeof(prefix), static_cast<std::size_t>(size) - sizeof(prefix));

		std::size_t command_end = 0;
		while (command_end < payload.size() && !is_separator(payload[command_end]))
		{
			++command_end;
		}

		const auto command = payload.substr(0, command_end);
		if (command == "getinfo")
		{
			auto challenge_start = command_end;
			while (challenge_start < payload.size() && is_whitespace(payload[challenge_start]))
			{
				++challenge_start;
			}

			if (challenge_start >= payload.size() || payload[challenge_start] == '\0') return false;

			auto challenge_end = challenge_start;
			while (challenge_end < payload.size() && !is_separator(payload[challenge_end]))
			{
				++challenge_end;
			}

			if (challenge_end == challenge_start) return false;

			// Whitespace may trail a challenge. A NUL terminates the packet text, so ignore
			// any bytes after it (some master implementations pad the datagram buffer).
			if (challenge_end < payload.size() && payload[challenge_end] != '\0')
			{
				for (auto i = challenge_end; i < payload.size(); ++i)
				{
					if (!is_whitespace(payload[i])) return false;
				}
			}

			out.type = packet_type::getinfo;
			out.challenge = payload.substr(challenge_start, challenge_end - challenge_start);
			return true;
		}

		if (command == "infoResponse")
		{
			out.type = packet_type::info_response;
			return true;
		}

		return false;
	}
}
