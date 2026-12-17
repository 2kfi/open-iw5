#include <std_include.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "client_config.hpp"
#include <loader/module.hpp>
#include <module/console.hpp>
#include "game/game.hpp"

#include <utils/nt.hpp>

namespace client_config
{
	namespace
	{
		constexpr auto PATHS_FORWARDED_ENV = "IW5_CLIENT_PATHS_FORWARDED";

		std::string short_path(const std::string& value)
		{
			if (value.empty())
			{
				return value;
			}

			char buffer[MAX_PATH]{};
			const auto length = GetShortPathNameA(value.c_str(), buffer, MAX_PATH);
			if (length == 0 || length >= MAX_PATH)
			{
				return value;
			}

			return std::string(buffer, length);
		}

		std::string build_startup_arguments(const data& config)
		{
			std::string arguments;
			if (!config.paths.basepath.empty())
			{
				arguments += " +set fs_basepath " + quote_argument(short_path(config.paths.basepath));
			}
			if (!config.paths.game.empty())
			{
				arguments += " +set fs_game " + quote_argument(config.paths.game);
			}
			if (!config.gametype.empty())
			{
				arguments += " +set g_gametype " + quote_argument(config.gametype);
			}
			return arguments;
		}

		bool paths_already_forwarded()
		{
			return std::getenv(PATHS_FORWARDED_ENV) != nullptr;
		}

		std::string narrow(const std::wstring& wide)
		{
			if (wide.empty())
			{
				return {};
			}

			const auto required = WideCharToMultiByte(CP_ACP, 0, wide.data(),
				static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
			if (required <= 0)
			{
				std::string result;
				result.reserve(wide.size());
				for (const auto c : wide)
				{
					result.push_back(static_cast<char>(c));
				}
				return result;
			}

			std::string result(static_cast<std::size_t>(required), '\0');
			WideCharToMultiByte(CP_ACP, 0, wide.data(), static_cast<int>(wide.size()),
				result.data(), required, nullptr, nullptr);
			return result;
		}

		std::string flag_value(const std::string& name)
		{
			int count = 0;
			const auto argv = CommandLineToArgvW(GetCommandLineW(), &count);
			if (!argv)
			{
				return {};
			}

			std::string result;
			for (auto i = 1; i < count; ++i)
			{
				const std::string arg = narrow(argv[i]);

				const auto prefix = "-" + name;
				if (arg == prefix && i + 1 < count)
				{
					result = narrow(argv[i + 1]);
					break;
				}

				if (arg.size() > prefix.size() + 1 && arg.compare(0, prefix.size(), prefix) == 0
					&& arg[prefix.size()] == '=')
				{
					result = arg.substr(prefix.size() + 1);
					break;
				}
			}

			LocalFree(argv);
			return result;
		}
	}

	std::string default_path()
	{
		const utils::nt::library self;
		return self.get_folder() + "\\iw5-client.ini";
	}

	data load_for_process()
	{
		const auto explicit_path = flag_value("config");
		const auto path = explicit_path.empty() ? default_path() : explicit_path;

		const utils::nt::library self;
		auto config = load(path);
		// Default the game's filesystem root to the folder the client runs from when
		// the user did not configure one, so the engine can find its data files.
		if (config.paths.basepath.empty())
		{
			config.paths.basepath = self.get_folder();
		}
		config.source = path;
		if (!config.loaded && !explicit_path.empty())
		{
			console::warn("Config file not found: %s", path.c_str());
		}

		for (const auto& warning : config.warnings)
		{
			console::warn("%s:%zu: %s", path.c_str(), warning.line, warning.message.c_str());
		}

		if (config.loaded)
		{
			console::info("Loaded client config %s (mode: %s, %zu dvars, %zu commands)", path.c_str(),
			             mode_name(config.launch_mode), config.dvars.size(), config.commands.size());
		}

		return config;
	}

	bool save_from_launcher(data& config, const std::string& contents, std::string& error)
	{
		const auto path = config.source.empty() ? default_path() : config.source;
		auto directory = std::filesystem::path{path}.parent_path().string();
		if (directory.empty())
		{
			directory = std::filesystem::current_path().string();
		}
		auto updated = parse(contents, directory);

		if (!updated.warnings.empty())
		{
			error = "The configuration has errors:";
			for (const auto& warning : updated.warnings)
			{
				error += "\nLine " + std::to_string(warning.line) + ": " + warning.message;
			}
			return false;
		}

		std::error_code ec;
		if (!directory.empty())
		{
			std::filesystem::create_directories(directory, ec);
			if (ec)
			{
				error = "Unable to create the configuration directory: " + ec.message();
				return false;
			}
		}

		const auto temporary_path = path + ".tmp";
		std::ofstream file(temporary_path, std::ios::binary | std::ios::trunc);
		if (!file)
		{
			error = "Unable to write the configuration file: " + path;
			return false;
		}

		file.write(contents.data(), static_cast<std::streamsize>(contents.size()));
		file.flush();
		if (!file)
		{
			file.close();
			DeleteFileA(temporary_path.c_str());
			error = "Unable to finish writing the configuration file: " + path;
			return false;
		}
		file.close();

		if (!MoveFileExA(temporary_path.c_str(), path.c_str(),
		                 MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
		{
			const auto code = GetLastError();
			DeleteFileA(temporary_path.c_str());
			error = "Unable to replace the configuration file: " + path + " (error "
				+ std::to_string(code) + ")";
			return false;
		}

		updated.loaded = true;
		updated.source = path;
		config = std::move(updated);
		error = "Settings saved to " + path;
		console::info("%s", error.c_str());
		return true;
	}

	bool relaunch_for_startup(const data& config, const std::string& mode_flag)
	{
		const utils::nt::library self;

		// Forwarding is only needed for values the engine cannot derive on its own. When the
		// basepath is the client's own folder (the default) and there is no game/gametype, the
		// engine already starts in that directory, so relaunching only risks a crash.
		const bool has_extra_paths = !config.paths.game.empty() || !config.gametype.empty() ||
			(!config.paths.basepath.empty() && !equivalent_path(config.paths.basepath, self.get_folder()));
		if (!has_extra_paths || paths_already_forwarded())
		{
			return false;
		}
		std::string command_line = GetCommandLineA();
		command_line += build_startup_arguments(config);
		if (!mode_flag.empty())
		{
			command_line += " " + mode_flag;
		}

		// Mark the child so it does not restart again. The OS environment block is what
		// CreateProcess inherits when lpEnvironment is null, and the C runtime's own table
		// is kept in sync so std::getenv observes the marker in this process too.
		SetEnvironmentVariableA(PATHS_FORWARDED_ENV, "1");
		static std::string env_marker = std::string(PATHS_FORWARDED_ENV) + "=1";
		_putenv(env_marker.c_str());

		console::info("Restarting client to forward startup settings: %s", command_line.c_str());

		std::vector<char> buffer(command_line.begin(), command_line.end());
		buffer.push_back('\0');

		STARTUPINFOA startup_info{};
		PROCESS_INFORMATION process_info{};
		startup_info.cb = sizeof(startup_info);

		// Inherit the parent's working directory so the engine's relative
		// "iw5mp_server.exe" lookup and any relative config paths behave the same
		// way in the child as they did in the parent.
		const auto created = CreateProcessA(self.get_path().c_str(), buffer.data(), nullptr, nullptr,
		                                    FALSE, 0, nullptr, nullptr, &startup_info, &process_info);
		if (!created)
		{
			SetEnvironmentVariableA(PATHS_FORWARDED_ENV, nullptr);
			static std::string env_cleared = std::string(PATHS_FORWARDED_ENV) + "=";
			_putenv(env_cleared.c_str());
			throw std::runtime_error("Unable to restart the client with [paths]: error "
				+ std::to_string(GetLastError()));
		}

		console::info("Restarted client process id %lu", process_info.dwProcessId);

		if (process_info.hThread && process_info.hThread != INVALID_HANDLE_VALUE)
		{
			CloseHandle(process_info.hThread);
		}
		if (process_info.hProcess && process_info.hProcess != INVALID_HANDLE_VALUE)
		{
			CloseHandle(process_info.hProcess);
		}

		return true;
	}

	void apply(const data& config)
	{
		auto queued = 0;

		for (const auto& line : config.build_dvar_commands())
		{
			game::native::Cbuf_AddText(game::native::LOCAL_CLIENT_0, (line + "\n").c_str());
			++queued;
		}

		for (const auto& line : config.commands)
		{
			game::native::Cbuf_AddText(game::native::LOCAL_CLIENT_0, (line + "\n").c_str());
			++queued;
		}

		const auto connect = config.build_connect_command();
		if (!connect.empty())
		{
			game::native::Cbuf_AddText(game::native::LOCAL_CLIENT_0, (connect + "\n").c_str());
			++queued;
		}

		if (queued > 0)
		{
			console::info("Queued %d config command(s)", queued);
		}
	}
}
