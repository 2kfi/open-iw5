#include "std_include.hpp"
#include "launcher/launcher.hpp"
#include "loader/loader.hpp"
#include "loader/module_loader.hpp"
#include "game/game.hpp"
#include "steam/steam.hpp"
#include "utils/string.hpp"
#include "utils/flags.hpp"
#include "utils/client_config.hpp"
#include "utils/nt.hpp"
#include "utils/startup_diagnostics.hpp"

#include "module/master_endpoint_override.hpp"
#include "module/console.hpp"

//#define GENERATE_DIFFS

#ifdef GENERATE_DIFFS
#include "loader/binary_loader.hpp"
#endif

DECLSPEC_NORETURN void WINAPI exit_hook(const int code)
{
	startup_diagnostics::set_stage("exit_process_hook");
	startup_diagnostics::write(utils::string::va("ExitProcess hook entered (code=%d)", code));
	module_loader::pre_destroy();
	startup_diagnostics::write("ExitProcess hook: module teardown returned; calling CRT exit");
	exit(code);
}

void verify_tls()
{
	const utils::nt::library self;
	const auto self_tls = reinterpret_cast<PIMAGE_TLS_DIRECTORY>(self.get_ptr()
		+ self.get_optional_header()->DataDirectory[IMAGE_DIRECTORY_ENTRY_TLS].VirtualAddress);

	const auto ref = DWORD(&tls_data);
	const auto tls_index = *reinterpret_cast<DWORD*>(self_tls->AddressOfIndex);
	const auto tls_vector = *reinterpret_cast<DWORD*>(__readfsdword(0x2C) + 4 * tls_index);
	const auto offset = ref - tls_vector;

	if (offset != 0 && offset != 8) // Actually 8 is bad, but I think msvc places custom stuff before
	{
		throw std::runtime_error(utils::string::va("TLS payload is at offset 0x%X, but should be at 0!",
		                                           offset));
	}
}

launcher::mode detect_mode_from_arguments()
{
	if (utils::flags::has_flag("multiplayer"))
	{
		return launcher::mode::multiplayer;
	}

	if (utils::flags::has_flag("singleplayer"))
	{
		return launcher::mode::singleplayer;
	}

	// The HTML launcher must remain available so its Settings tab can edit startup values.
	return launcher::mode::none;
}

FARPROC load_binary(const launcher::mode mode, const utils::nt::library& external_steam_api)
{
	loader loader(mode);
	utils::nt::library self;

	loader.set_import_resolver([self, external_steam_api](const std::string& module, const std::string& function) -> FARPROC
	{
		if (module == "steam_api.dll")
		{
			// An external steam_api.dll (SAPIE's, for example) takes precedence over the built-in
			// implementation, so the engine talks to that library instead.
			if (external_steam_api)
			{
				const auto proc = external_steam_api.get_proc<FARPROC>(function);
				if (proc) return proc;
			}

			return self.get_proc<FARPROC>(function);
		}
		else if (function == "ExitProcess")
		{
			return FARPROC(exit_hook);
		}

		return FARPROC(module_loader::load_import(module, function));
	});

	return loader.load(self);
}

void enable_dpi_awareness()
{
	const utils::nt::library user32{"user32.dll"};
	const auto set_dpi = user32
		                     ? user32.get_proc<BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT)>("SetProcessDpiAwarenessContext")
		                     : nullptr;
	if (set_dpi)
	{
		set_dpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	}
}

int main()
{
	startup_diagnostics::initialize();
	startup_diagnostics::set_stage("main");

	FARPROC entry_point;
	enable_dpi_awareness();

	std::srand(static_cast<std::uint32_t>(time(nullptr)) ^ ~(GetTickCount() * GetCurrentProcessId()));

	{
		auto premature_shutdown = true;
		const auto _ = gsl::finally([&premature_shutdown]()
		{
			if (premature_shutdown)
			{
				module_loader::pre_destroy();
			}
		});

		try
		{
			startup_diagnostics::set_stage("set_startup_directory");
			const utils::nt::library self;
			const auto executable_directory = self.get_folder();
			if (executable_directory.empty())
			{
				throw std::runtime_error("Unable to determine the executable directory.");
			}
			if (!SetCurrentDirectoryA(executable_directory.c_str()))
			{
				const auto error_code = GetLastError();
				throw std::runtime_error("Unable to set the working directory to the executable directory (error "
					+ std::to_string(error_code) + "): " + executable_directory);
			}
			startup_diagnostics::write(utils::string::va(
				"Working directory set to executable directory: %s", executable_directory.c_str()));

#ifdef GENERATE_DIFFS
			binary_loader::create();
			return 0;
#endif

			startup_diagnostics::set_stage("verify_tls");
			verify_tls();

			startup_diagnostics::set_stage("module_post_start");
			if (!module_loader::post_start()) return 0;

			startup_diagnostics::set_stage("load_config");
			auto config = client_config::load_for_process();
			console::info("Startup: config loaded (mode=%s, basepath=%s, game=%s, gametype=%s)",
			              client_config::mode_name(config.launch_mode), config.paths.basepath.c_str(),
			              config.paths.game.c_str(), config.gametype.c_str());

			auto mode = detect_mode_from_arguments();
			startup_diagnostics::set_mode(mode == launcher::mode::singleplayer ? "singleplayer"
				: mode == launcher::mode::multiplayer ? "multiplayer" : "launcher");
			startup_diagnostics::write(utils::string::va("Detected mode flag: %d", static_cast<int>(mode)));
			console::info("Startup: detected mode flag = %d", static_cast<int>(mode));
			if (mode == launcher::mode::none)
			{
				startup_diagnostics::set_stage("launcher_ui");
				// Show the HTML launcher before forwarding startup-only values so edits made in
				// its Settings tab are the values that reach the engine's filesystem init.
				launcher launcher(config);
				mode = launcher.run();
				startup_diagnostics::set_mode(mode == launcher::mode::singleplayer ? "singleplayer"
					: mode == launcher::mode::multiplayer ? "multiplayer" : "launcher_closed");
				startup_diagnostics::write(utils::string::va("Launcher returned mode: %d", static_cast<int>(mode)));
				console::info("Startup: launcher returned mode %d", static_cast<int>(mode));
				if (mode == launcher::mode::none) return 0;
			}

			// The engine reads filesystem paths before the command buffer is drained. Forward
			// the just-saved settings and the selected mode together in one guarded restart.
			startup_diagnostics::set_stage("startup_relaunch");
			const auto mode_flag = mode == launcher::mode::singleplayer ? "-singleplayer" : "-multiplayer";
			console::info("Startup: attempting relaunch with %s", mode_flag);
			if (client_config::relaunch_for_startup(config, mode_flag))
			{
				console::info("Startup: relaunch started child process; exiting parent");
				return 0;
			}
			console::info("Startup: no relaunch needed (paths/gametype empty or already forwarded)");

			// SAPIE reads this process-scoped override before steam_appid.txt. Set it only after
			// open-iw5 has resolved the user's mode, and before the external DLL can initialize.
			if (!config.steam_api_path.empty())
			{
				const auto sapie_mode = mode == launcher::mode::singleplayer
					? client_config::mode::singleplayer
					: client_config::mode::multiplayer;
				const auto app_id = client_config::sapie_app_id_for_mode(sapie_mode);
				if (app_id == 0)
				{
					throw std::runtime_error("Cannot configure SAPIE integration without a selected game mode.");
				}
				const auto app_id_text = std::to_string(app_id);
				if (!SetEnvironmentVariableA("SAPIE_APP_ID", app_id_text.c_str()))
				{
					throw std::runtime_error("Unable to pass the selected MW3 App ID to SAPIE.");
				}
				startup_diagnostics::write(utils::string::va("SAPIE mode App ID set to %u", app_id));
			}

			// Load an optional external Steam API only after launcher edits have been saved.
			startup_diagnostics::set_stage("load_external_steam_api");
			utils::nt::library external_steam_api;
			if (!config.steam_api_path.empty())
			{
				external_steam_api = utils::nt::library::load(config.steam_api_path);
				if (!external_steam_api)
				{
					throw std::runtime_error(utils::string::va("Unable to load steam api '%s'",
					                                           config.steam_api_path.c_str()));
				}
			}

			startup_diagnostics::set_stage("binary_reconstruction_and_mapping");
			console::info("Startup: loading engine binary for mode %d", static_cast<int>(mode));
			entry_point = load_binary(mode, external_steam_api);
			if (!entry_point)
			{
				console::error("Startup: failed to load engine binary");
			}
			else
			{
				console::info("Startup: engine binary loaded");
			}
			if (!entry_point)
			{
				throw std::runtime_error("Unable to load binary into memory");
			}

			// Master-server discovery and dedicated-server registration are multiplayer-only.
			if (mode == launcher::mode::multiplayer)
			{
				startup_diagnostics::set_stage("multiplayer_master_endpoint_setup");
				// The engine is in memory now, so its master-server endpoint can be redirected.
				master_endpoint_override::apply(config.master_endpoint);

				// The Steam master-server interface is what a dedicated server registers with.
				// Point it at the same endpoint so a server run by this client shows up in our master.
				if (!config.master_endpoint.empty())
				{
					const auto updater = steam::SteamMasterServerUpdater();
					if (!updater || !updater->AddMasterServer(config.master_endpoint.c_str()))
					{
						console::error("Unable to configure dedicated-server master endpoint '%s'\n",
							config.master_endpoint.c_str());
					}
					else
					{
						console::info("Dedicated-server registration master set to %s\n",
							config.master_endpoint.c_str());
					}
				}
			}

			startup_diagnostics::set_stage("game_initialize");
			console::info("Startup: calling game::initialize");
			game::initialize(mode);
			console::info("Startup: game::initialize returned");
			startup_diagnostics::set_stage("module_post_load");
			if (!module_loader::post_load()) return 0;

			startup_diagnostics::set_stage("pre_config_status_log");
			startup_diagnostics::write("Before config status console message");
			console::info("Startup: applying config commands");

			startup_diagnostics::set_stage("apply_config_commands");
			startup_diagnostics::write(utils::string::va(
				"Applying config: %zu dvars, %zu commands, connect=%s", config.dvars.size(),
				config.commands.size(), config.connect.empty() ? "no" : "yes"));
			client_config::apply(config);
			startup_diagnostics::write("client_config::apply returned");

			startup_diagnostics::set_stage("post_config_status_log");
			console::info("Startup: config applied; entering engine");

			premature_shutdown = false;
		}
		catch (std::exception& e)
		{
			startup_diagnostics::write(utils::string::va("C++ startup exception: %s", e.what()));
			MessageBoxA(nullptr, e.what(), "ERROR", MB_ICONERROR);
			return 1;
		}
	}

	startup_diagnostics::set_stage("engine_entry_point");
	startup_diagnostics::write("Calling engine entry point");
	const auto exit_code = entry_point();
	startup_diagnostics::write(utils::string::va("Engine entry point returned (code=%d)", exit_code));
	startup_diagnostics::set_stage("engine_entry_point_returned");
	return exit_code;
}

int APIENTRY WinMain(HINSTANCE, HINSTANCE, PSTR, int) { return main(); }
