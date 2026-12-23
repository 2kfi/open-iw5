#include "client_config.hpp"

#include <cstddef>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace client_config
{
	namespace
	{
		std::string trim(const std::string& value)
		{
			const auto first = value.find_first_not_of(" \t\r\n");
			if (first == std::string::npos)
			{
				return {};
			}

			const auto last = value.find_last_not_of(" \t\r\n");
			return value.substr(first, last - first + 1);
		}

		std::string lower(std::string value)
		{
			std::transform(value.begin(), value.end(), value.begin(), [](const unsigned char c)
			{
				return static_cast<char>(std::tolower(c));
			});
			return value;
		}

		// Removes a trailing comment only when it is outside quotes and preceded by whitespace.
		// This keeps values like "a;b" intact.
		std::string strip_comment(const std::string& value)
		{
			bool quoted = false;
			for (std::size_t i = 0; i < value.size(); ++i)
			{
				const auto c = value[i];
				if (c == '"')
				{
					quoted = !quoted;
				}
				else if (!quoted && (c == ';' || c == '#') && i > 0 &&
					std::isspace(static_cast<unsigned char>(value[i - 1])))
				{
					return trim(value.substr(0, i));
				}
			}

			return trim(value);
		}

		std::string unquote(const std::string& value)
		{
			if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
			{
				return value.substr(1, value.size() - 2);
			}

			return value;
		}

		void warn(data& config, const std::size_t line, std::string message)
		{
			config.warnings.push_back({line, std::move(message)});
		}

		std::string normalize_separators(std::string value)
		{
			std::replace(value.begin(), value.end(), '\\', '/');
			return value;
		}

		bool valid_game_path(const std::string& value)
		{
			const auto game = normalize_separators(value);
			if (game.empty())
			{
				return true;
			}

			if (game.front() == '/' || game.find(':') != std::string::npos)
			{
				return false;
			}

			std::size_t start = 0;
			while (start <= game.size())
			{
				const auto end = game.find('/', start);
				const auto component = end == std::string::npos
					? game.substr(start)
					: game.substr(start, end - start);
				if (component == ".." || component == ".")
				{
					return false;
				}
				if (end == std::string::npos)
				{
					break;
				}
				start = end + 1;
			}

			return true;
		}

		std::string resolve_basepath(const std::string& value, const std::string& directory)
		{
			if (directory.empty())
			{
				return value;
			}

			std::filesystem::path path{value};
			if (!path.is_absolute())
			{
				path = std::filesystem::path{directory} / path;
			}

			return path.lexically_normal().make_preferred().string();
		}

		bool is_startup_path_dvar(const std::string& name)
		{
			return name == "fs_basepath" || name == "fs_game" || name == "fs_homepath";
		}

		mode parse_mode(const std::string& value, const std::size_t line, data& config)
		{
			const auto normalized = lower(trim(value));
			if (normalized == "ask")
			{
				return mode::ask;
			}
			if (normalized == "multiplayer" || normalized == "mp")
			{
				return mode::multiplayer;
			}
			if (normalized == "singleplayer" || normalized == "sp")
			{
				return mode::singleplayer;
			}

			warn(config, line, "invalid mode '" + value + "' (expected ask, multiplayer or singleplayer)");
			return mode::ask;
		}

		bool valid_hostname(const std::string& value)
		{
			if (value.empty() || value.size() > 255) return false;

			return std::all_of(value.begin(), value.end(), [](const unsigned char c)
			{
				return std::isalnum(c) || c == '.' || c == '-' || c == '_';
			});
		}

		// Gametype names are plain identifiers, for example "so_survival" or "campaign".
		bool valid_gametype(const std::string& value)
		{
			if (value.empty() || value.size() > 64) return false;

			return std::all_of(value.begin(), value.end(), [](const unsigned char c)
			{
				return std::isalnum(c) || c == '_';
			});
		}

		// "ip", "ip:port" or "ip port". The engine's connect command takes the address and the
		// port as separate arguments.
		bool valid_connect(const std::string& value)
		{
			auto host = value;
			auto port = std::string{};

			const auto colon = host.find(':');
			if (colon != std::string::npos)
			{
				port = host.substr(colon + 1);
				host = host.substr(0, colon);
			}
			else
			{
				const auto space = host.find(' ');
				if (space != std::string::npos)
				{
					port = host.substr(space + 1);
					host = host.substr(0, space);
				}
			}

			if (!valid_hostname(host)) return false;
			if (port.empty()) return true;

			if (!std::all_of(port.begin(), port.end(), [](const unsigned char c)
			{
				return std::isdigit(c);
			}))
			{
				return false;
			}

			const auto number = std::strtoul(port.c_str(), nullptr, 10);
			return number >= 1 && number <= 65535;
		}

		// Accepts "host:port" where host is an IPv4 address or a hostname and port is 1..65535.
		bool valid_endpoint(const std::string& value)
		{
			const auto separator = value.rfind(':');
			if (separator == std::string::npos || separator == 0 || separator + 1 == value.size())
			{
				return false;
			}

			const auto host = value.substr(0, separator);
			const auto port = value.substr(separator + 1);
			if (!std::all_of(port.begin(), port.end(), [](const unsigned char c)
			{
				return std::isdigit(c);
			}))
			{
				return false;
			}

			const auto number = std::strtoul(port.c_str(), nullptr, 10);
			if (number < 1 || number > 65535) return false;

			return valid_hostname(host);
		}
	}

	const char* mode_name(const mode value)
	{
		switch (value)
		{
		case mode::multiplayer:
			return "multiplayer";
		case mode::singleplayer:
			return "singleplayer";
		default:
			return "ask";
		}
	}

	std::uint32_t sapie_app_id_for_mode(const mode value)
	{
		switch (value)
		{
		case mode::singleplayer:
			return 42680;
		case mode::multiplayer:
			return 42690;
		default:
			return 0;
		}
	}

	bool valid_dvar_name(const std::string& name)
	{
		if (name.empty())
		{
			return false;
		}

		return std::all_of(name.begin(), name.end(), [](const unsigned char c)
		{
			return std::isalnum(c) || c == '_';
		});
	}

	bool equivalent_path(const std::string& left, const std::string& right)
	{
		if (left.empty() || right.empty())
		{
			return left.empty() && right.empty();
		}

		const auto normalize = [](std::string value)
		{
			std::replace(value.begin(), value.end(), '\\', '/');
			value = std::filesystem::path(value).lexically_normal().generic_string();

			// A trailing separator does not change the directory being named.
			while (value.size() > 1 && value.back() == '/')
			{
				value.pop_back();
			}

			return lower(std::move(value));
		};

		return normalize(left) == normalize(right);
	}

	std::string resolve_config_path(const std::string& value, const std::string& executable_directory)
	{
		if (value.empty())
		{
			return {};
		}

		auto path = std::filesystem::path{value};
		if (executable_directory.empty() || path.is_absolute() || path.has_root_name() || path.has_root_directory())
		{
			return path.lexically_normal().make_preferred().string();
		}

		return (std::filesystem::path{executable_directory} / path).lexically_normal().make_preferred().string();
	}

	bool path_config::empty() const
	{
		return this->basepath.empty() && this->game.empty();
	}

	const std::string* data::find_dvar(const std::string& name) const
	{
		for (const auto& [key, value] : this->dvars)
		{
			if (key == name)
			{
				return &value;
			}
		}

		return nullptr;
	}

	std::vector<std::string> data::build_dvar_commands() const
	{
		std::vector<std::string> lines;
		lines.reserve(this->dvars.size());

		for (const auto& [name, value] : this->dvars)
		{
			std::string escaped;
			escaped.reserve(value.size());
			for (const auto c : value)
			{
				if (c == '"' || c == '\\')
				{
					escaped.push_back('\\');
				}
				escaped.push_back(c);
			}

			lines.push_back("seta " + name + " \"" + escaped + "\"");
		}

		return lines;
	}

	std::string data::build_connect_command() const
	{
		if (this->connect.empty()) return {};

		// The engine's connect command takes the address and the port as separate arguments.
		auto host = this->connect;
		auto port = std::string{};

		const auto colon = host.find(':');
		if (colon != std::string::npos)
		{
			port = host.substr(colon + 1);
			host = host.substr(0, colon);
		}
		else
		{
			const auto space = host.find(' ');
			if (space != std::string::npos)
			{
				port = host.substr(space + 1);
				host = host.substr(0, space);
			}
		}

		if (port.empty()) return "connect " + host;
		return "connect " + host + " " + port;
	}

	data parse(const std::string& text, const std::string& directory)
	{
		enum class section
		{
			none,
			client,
			paths,
			master,
			steam,
			dvars,
			commands,
			unknown,
		};

		data config{};
		std::istringstream stream{text};
		std::string line;
		auto current = section::none;
		auto current_name = std::string{};
		std::size_t number = 0;

		while (std::getline(stream, line))
		{
			++number;

			if (!line.empty() && line.back() == '\r')
			{
				line.pop_back();
			}

			const auto trimmed = trim(line);
			if (trimmed.empty() || trimmed[0] == ';' || trimmed[0] == '#')
			{
				continue;
			}

			if (trimmed.front() == '[' && trimmed.back() == ']')
			{
				current_name = lower(trim(trimmed.substr(1, trimmed.size() - 2)));
				if (current_name == "client")
				{
					current = section::client;
				}
				else if (current_name == "paths")
				{
					current = section::paths;
				}
				else if (current_name == "master")
				{
					current = section::master;
				}
				else if (current_name == "steam")
				{
					current = section::steam;
				}
				else if (current_name == "dvars")
				{
					current = section::dvars;
				}
				else if (current_name == "commands")
				{
					current = section::commands;
				}
				else
				{
					current = section::unknown;
					warn(config, number, "unknown section '[" + current_name + "]' ignored");
				}

				continue;
			}

			if (current == section::unknown || current == section::none)
			{
				if (current == section::none)
				{
					warn(config, number, "value outside a section ignored: " + trimmed);
				}
				continue;
			}

			if (current == section::commands)
			{
				const auto command = strip_comment(trimmed);
				if (!command.empty())
				{
					config.commands.push_back(command);
				}
				continue;
			}

			const auto separator = trimmed.find('=');
			if (separator == std::string::npos)
			{
				warn(config, number, "expected 'key = value' in [" + current_name + "]");
				continue;
			}

			const auto key = trim(trimmed.substr(0, separator));
			const auto value = unquote(strip_comment(trimmed.substr(separator + 1)));

			if (current == section::client)
			{
				if (lower(key) == "mode")
				{
					config.launch_mode = parse_mode(value, number, config);
				}
				else if (lower(key) == "gametype")
				{
					if (value.empty())
					{
						config.gametype.clear();
					}
					else if (!valid_gametype(value))
					{
						warn(config, number, "invalid gametype '" + value
							+ "' (expected a name such as so_survival or campaign)");
					}
					else
					{
						config.gametype = value;
					}
				}
				else if (lower(key) == "connect")
				{
					if (value.empty())
					{
						config.connect.clear();
					}
					else if (!valid_connect(value))
					{
						warn(config, number, "invalid connect address '" + value
							+ "' (expected an address such as 192.168.1.10 or 192.168.1.10:27015)");
					}
					else
					{
						config.connect = value;
					}
				}
				else
				{
					warn(config, number, "unknown [client] key '" + key + "'");
				}
				continue;
			}

			if (current == section::paths)
			{
				const auto normalized_key = lower(key);
				if (normalized_key == "basepath" || normalized_key == "fs_basepath")
				{
					if (value.find('"') != std::string::npos)
					{
						warn(config, number, "invalid basepath: quote not allowed");
					}
					else if (value.empty())
					{
						config.paths.basepath.clear();
					}
					else
					{
						config.paths.basepath = resolve_basepath(value, directory);
					}
				}
				else if (normalized_key == "game" || normalized_key == "fs_game")
				{
					if (!valid_game_path(value))
					{
						warn(config, number, "invalid game '" + value
							+ "' (expected a relative folder such as mods/example)");
					}
					else
					{
						config.paths.game = normalize_separators(value);
					}
				}
				else
				{
					warn(config, number, "unknown [paths] key '" + key + "'");
				}
				continue;
			}

			if (current == section::master)
			{
				if (lower(key) == "endpoint")
				{
					if (value.empty())
					{
						config.master_endpoint.clear();
					}
					else if (!valid_endpoint(value))
					{
						warn(config, number, "invalid master endpoint '" + value
							+ "' (expected host:port, for example 127.0.0.1:20810)");
					}
					else
					{
						config.master_endpoint = value;
					}
				}
				else
				{
					warn(config, number, "unknown [master] key '" + key + "'");
				}
				continue;
			}

			if (current == section::steam)
			{
				if (lower(key) == "api")
				{
					if (value.empty())
					{
						config.steam_api_path.clear();
					}
					else if (trimmed.substr(separator + 1).find('"') != std::string::npos)
					{
						warn(config, number, "invalid steam api path: quote not allowed");
					}
					else
					{
						config.steam_api_path = resolve_basepath(value, directory);
					}
				}
				else
				{
					warn(config, number, "unknown [steam] key '" + key + "'");
				}
				continue;
			}

			if (!valid_dvar_name(key))
			{
				warn(config, number, "invalid dvar name '" + key + "'");
				continue;
			}

			if (is_startup_path_dvar(key))
			{
				warn(config, number, "'" + key + "' is applied too late from [dvars]; use [paths] instead");
			}

			auto existing = std::find_if(config.dvars.begin(), config.dvars.end(),
				[&key](const auto& entry) { return entry.first == key; });
			if (existing != config.dvars.end())
			{
				warn(config, number, "duplicate dvar '" + key + "', last value wins");
				existing->second = value;
			}
			else
			{
				config.dvars.emplace_back(key, value);
			}
		}

		return config;
	}

	data load(const std::string& path)
	{
		std::ifstream file{path, std::ios::binary};
		if (!file)
		{
			return {};
		}

		std::ostringstream contents;
		contents << file.rdbuf();

		auto directory = std::filesystem::path{path}.parent_path().string();
		if (directory.empty())
		{
			directory = std::filesystem::current_path().string();
		}

		auto config = parse(contents.str(), directory);
		config.loaded = true;
		config.source = path;
		return config;
	}

	std::string quote_argument(const std::string& value)
	{
		std::string result = "\"";
		std::size_t backslashes = 0;
		for (const auto c : value)
		{
			if (c == '\\')
			{
				++backslashes;
				result.push_back(c);
			}
			else if (c == '"')
			{
				result.append(backslashes, '\\');
				result += "\\\"";
				backslashes = 0;
			}
			else
			{
				backslashes = 0;
				result.push_back(c);
			}
		}
		result.append(backslashes, '\\');
		result += '"';
		return result;
	}
}
