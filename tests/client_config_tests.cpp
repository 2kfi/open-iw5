#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

#include "utils/client_config.hpp"

namespace
{
	int failures = 0;

	void check(const bool condition, const char* expression, const int line)
	{
		if (!condition)
		{
			++failures;
			std::cerr << "FAIL line " << line << ": " << expression << '\n';
		}
	}
}

#define CHECK(expr) check((expr), #expr, __LINE__)

int run_client_config_tests()
{
	using client_config::mode;

	// Empty input.
	{
		const auto config = client_config::parse("");
		CHECK(config.launch_mode == mode::ask);
		CHECK(config.dvars.empty());
		CHECK(config.commands.empty());
		CHECK(config.warnings.empty());
	}

	// Modes, case insensitive, with aliases.
	{
		CHECK(client_config::parse("[client]\nmode = multiplayer").launch_mode == mode::multiplayer);
		CHECK(client_config::parse("[client]\nmode = MP").launch_mode == mode::multiplayer);
		CHECK(client_config::parse("[client]\nmode = singleplayer").launch_mode == mode::singleplayer);
		CHECK(client_config::parse("[client]\nmode = sp").launch_mode == mode::singleplayer);
		CHECK(client_config::parse("[client]\nmode = ask").launch_mode == mode::ask);

		const auto invalid = client_config::parse("[client]\nmode = cooperative");
		CHECK(invalid.launch_mode == mode::ask);
		CHECK(invalid.warnings.size() == 1);
		CHECK(invalid.warnings[0].line == 2);
	}

	// Comments, blank lines and CRLF.
	{
		const auto config = client_config::parse(
			"# leading comment\r\n"
			"; another comment\r\n"
			"\r\n"
			"[client]\r\n"
			"mode = multiplayer\r\n");
		CHECK(config.launch_mode == mode::multiplayer);
		CHECK(config.warnings.empty());
	}

	// Dvars: trimming, quoting, inline comments, duplicate last-wins.
	{
		const auto config = client_config::parse(
			"[dvars]\n"
			"net_port = 27015\n"
			"sv_hostname = \"mods/example\"   ; quoted value\n"
			"name = Player;One\n"
			"name = Player Two\n");
		CHECK(config.dvars.size() == 3);
		CHECK(config.find_dvar("net_port") && *config.find_dvar("net_port") == "27015");
		CHECK(config.find_dvar("sv_hostname") && *config.find_dvar("sv_hostname") == "mods/example");
		CHECK(config.find_dvar("name") && *config.find_dvar("name") == "Player Two");
		CHECK(config.warnings.size() == 1);
		CHECK(config.warnings[0].message.find("duplicate") != std::string::npos);
	}

	// Dvar validation.
	{
		const auto config = client_config::parse("[dvars]\nbad name = 1\n= 2\nok_name = 3\n");
		CHECK(config.dvars.size() == 1);
		CHECK(config.dvars[0].first == "ok_name");
		CHECK(config.warnings.size() == 2);
	}

	// Command lines are taken verbatim, minus trailing comments.
	{
		const auto config = client_config::parse(
			"[commands]\n"
			"seta sv_maxclients 18\n"
			"map_rotate  ; cycle\n"
			"   \n"
			"; comment only\n");
		CHECK(config.commands.size() == 2);
		CHECK(config.commands[0] == "seta sv_maxclients 18");
		CHECK(config.commands[1] == "map_rotate");
	}

	// Unknown sections and keys are reported, not fatal.
	{
		const auto config = client_config::parse(
			"[unknown]\n"
			"whatever = 1\n"
			"[client]\n"
			"colour = red\n");
		CHECK(config.dvars.empty());
		CHECK(config.warnings.size() == 2);
	}

	// Values outside a section are rejected.
	{
		const auto config = client_config::parse("orphan = 1\n");
		CHECK(config.warnings.size() == 1);
		CHECK(config.dvars.empty());
	}

	// Mixed-case section names, whitespace around assignments and comment handling.
	{
		const auto config = client_config::parse(
			"[CLIENT]\n"
			" MODE = MP \n"
			" GAMETYPE = so_survival \n"
			" CONNECT = 192.168.1.10:27015 \n");
		CHECK(config.launch_mode == mode::multiplayer);
		CHECK(config.gametype == "so_survival");
		CHECK(config.build_connect_command() == "connect 192.168.1.10 27015");
		CHECK(config.warnings.empty());
	}

	// Inline comment markers without preceding whitespace remain part of a value.
	{
		const auto config = client_config::parse(
			"[dvars]\n"
			"name = Player;One\n"
			"motd = hello#world\n"
			"note = hello ; comment\n");
		CHECK(config.find_dvar("name") && *config.find_dvar("name") == "Player;One");
		CHECK(config.find_dvar("motd") && *config.find_dvar("motd") == "hello#world");
		CHECK(config.find_dvar("note") && *config.find_dvar("note") == "hello");
		CHECK(config.warnings.empty());
	}

	// A traversal attempt does not replace the last valid relative game folder.
	{
		const auto config = client_config::parse("[paths]\ngame = mods/example\ngame = mods/../outside\n");
		CHECK(config.paths.game == "mods/example");
		CHECK(config.warnings.size() == 1);
	}

	// Hostnames and boundary ports are accepted; malformed ports are rejected.
	{
		const auto valid = client_config::parse("[client]\nconnect = game.example.invalid\nconnect = 192.168.1.10:65535\n");
		CHECK(valid.connect == "192.168.1.10:65535");
		CHECK(valid.warnings.empty());
		const auto invalid = client_config::parse(
			"[client]\nconnect = 192.168.1.10:abc\nconnect = 192.168.1.10:65536\nconnect = 192.168.1.10:0\n");
		CHECK(invalid.connect.empty());
		CHECK(invalid.warnings.size() == 3);
	}

	// Command generation escapes quotes and backslashes.
	{
		const auto config = client_config::parse("[dvars]\nname = a\"b\\c\n");
		const auto lines = config.build_dvar_commands();
		CHECK(lines.size() == 1);
		CHECK(lines[0] == "seta name \"a\\\"b\\\\c\"");
	}

	// Missing files are not an error and are reported as not loaded.
	{
		const auto config = client_config::load("/nonexistent/iw5-client.ini");
		CHECK(!config.loaded);
		CHECK(config.dvars.empty());
	}

	// Startup paths: relative basepath resolves against the config directory.
	{
		const auto config = client_config::parse(
			"[paths]\n"
			"basepath = game\n"
			"game = mods/mp_example\n",
			"/srv/mw3");
		CHECK(std::filesystem::path(config.paths.basepath) == std::filesystem::path("/srv/mw3/game"));
		CHECK(config.paths.game == "mods/mp_example");
	}

	// Relative command-line config paths are anchored to the executable directory.
#ifdef _WIN32
	{
		const auto resolved = client_config::resolve_config_path("config\\custom.ini", "D:\\Games\\MW3");
		CHECK(std::filesystem::path(resolved)
		      == (std::filesystem::path("D:\\Games\\MW3") / "config\\custom.ini").lexically_normal());
		const auto absolute = client_config::resolve_config_path("E:\\settings\\client.ini", "D:\\Games\\MW3");
		CHECK(std::filesystem::path(absolute) == std::filesystem::path("E:\\settings\\client.ini"));
	}
#else
	{
		const auto resolved = client_config::resolve_config_path("config/custom.ini", "/srv/mw3");
		CHECK(std::filesystem::path(resolved) == std::filesystem::path("/srv/mw3/config/custom.ini"));
		const auto absolute = client_config::resolve_config_path("/etc/open-iw5/client.ini", "/srv/mw3");
		CHECK(std::filesystem::path(absolute) == std::filesystem::path("/etc/open-iw5/client.ini"));
	}
#endif

	// Absolute basepaths are kept, aliases and quoted values are accepted.
	{
		const auto config = client_config::parse(
			"[paths]\n"
			"fs_basepath = \"C:\\MW3\"\n"
			"fs_game = \"mods\\mp_example\"\n");
		CHECK(config.paths.basepath == "C:\\MW3");
		CHECK(config.paths.game == "mods/mp_example");
		CHECK(config.warnings.empty());
	}

	// Invalid game folders are rejected; an empty game means the base game.
	{
		const auto config = client_config::parse(
			"[paths]\n"
			"game = ../outside\n"
			"game = /absolute\n"
			"game = C:/other\n");
		CHECK(config.paths.game.empty());
		CHECK(config.warnings.size() == 3);

		const auto cleared = client_config::parse("[paths]\ngame =\n");
		CHECK(cleared.paths.game.empty());
		CHECK(cleared.warnings.empty());
	}

	// Unknown [paths] keys warn, and fs_* in [dvars] is redirected to [paths].
	{
		const auto config = client_config::parse("[paths]\ncolour = red\n[dvars]\nfs_game = mods/x\n");
		CHECK(config.warnings.size() == 2);
		CHECK(config.paths.game.empty());
		CHECK(config.find_dvar("fs_game") != nullptr);
	}

	// The shipped example must parse without warnings.
	{
		const auto config = client_config::load("config/iw5-client.ini");
		CHECK(config.loaded);
		CHECK(config.warnings.empty());
	}

	// Valid names.
	{
		CHECK(client_config::valid_dvar_name("net_port"));
		CHECK(client_config::valid_dvar_name("sv_maxclients"));
		CHECK(!client_config::valid_dvar_name(""));
		CHECK(!client_config::valid_dvar_name("has space"));
		CHECK(!client_config::valid_dvar_name("has-dash"));
	}

	// Windows paths compare equal across separators, casing and trailing separators.
	{
		CHECK(client_config::equivalent_path(
			"D:\\Games\\Call of Duty - Modern Warfare 3",
			"d:/Games/Call of Duty - Modern Warfare 3/"));
		CHECK(client_config::equivalent_path("C:\\MW3", "c:/mw3"));
		CHECK(!client_config::equivalent_path("D:\\Games\\MW3", "D:\\Games\\Other"));
		CHECK(!client_config::equivalent_path("", "D:\\Games\\MW3"));
	}

	// Gametype.
	{
		const auto config = client_config::parse("[client]\ngametype = so_survival\n");
		CHECK(config.gametype == "so_survival");
		CHECK(config.warnings.empty());

		const auto campaign = client_config::parse("[client]\ngametype = campaign\n");
		CHECK(campaign.gametype == "campaign");

		const auto invalid = client_config::parse(
			"[client]\n"
			"gametype = so survival\n"
			"gametype = \n");
		CHECK(invalid.gametype.empty());
		CHECK(invalid.warnings.size() == 1);
	}

	// Connect address.
	{
		const auto config = client_config::parse("[client]\nconnect = 192.168.1.10\n");
		CHECK(config.connect == "192.168.1.10");
		CHECK(config.build_connect_command() == "connect 192.168.1.10");
		CHECK(config.warnings.empty());

		const auto with_port = client_config::parse("[client]\nconnect = 192.168.1.10:27015\n");
		CHECK(with_port.connect == "192.168.1.10:27015");
		CHECK(with_port.build_connect_command() == "connect 192.168.1.10 27015");

		const auto spaced = client_config::parse("[client]\nconnect = 192.168.1.10 27015\n");
		CHECK(spaced.build_connect_command() == "connect 192.168.1.10 27015");

		const auto invalid = client_config::parse(
			"[client]\n"
			"connect = 192.168.1.10:0\n"
			"connect = 192.168.1.10:70000\n"
			"connect = :27015\n");
		CHECK(invalid.connect.empty());
		CHECK(invalid.warnings.size() == 3);
	}

	// Master endpoint override.
	{
		const auto config = client_config::parse("[master]\nendpoint = 127.0.0.1:20810\n");
		CHECK(config.master_endpoint == "127.0.0.1:20810");
		CHECK(config.warnings.empty());

		const auto host = client_config::parse("[master]\nendpoint = master.example.invalid:27960\n");
		CHECK(host.master_endpoint == "master.example.invalid:27960");
		CHECK(host.warnings.empty());

		const auto invalid = client_config::parse(
			"[master]\n"
			"endpoint = 127.0.0.1\n"
			"endpoint = 127.0.0.1:\n"
			"endpoint = 127.0.0.1:0\n"
			"endpoint = 127.0.0.1:70000\n"
			"endpoint = :20810\n");
		CHECK(invalid.master_endpoint.empty());
		CHECK(invalid.warnings.size() == 5);

		const auto cleared = client_config::parse("[master]\nendpoint =\n");
		CHECK(cleared.master_endpoint.empty());
		CHECK(cleared.warnings.empty());
	}

	// External steam api path.
	{
		const auto config = client_config::parse("[steam]\napi = sapie/steam_api.dll\n", "/srv/client");
		CHECK(std::filesystem::path(config.steam_api_path)
		      == std::filesystem::path("/srv/client/sapie/steam_api.dll"));
		CHECK(config.warnings.empty());

		const auto absolute = client_config::parse("[steam]\napi = C:\\steam\\steam_api.dll\n");
		CHECK(absolute.steam_api_path == "C:\\steam\\steam_api.dll");
		CHECK(absolute.warnings.empty());

		const auto invalid = client_config::parse("[steam]\napi = \"quoted\"\n");
		CHECK(invalid.steam_api_path.empty());
		CHECK(invalid.warnings.size() == 1);

		const auto unknown = client_config::parse("[steam]\nnope = 1\n");
		CHECK(unknown.warnings.size() == 1);
	}

	// open-iw5 must pick the MW3 App ID from its own selected mode, not from a shared file.
	{
		CHECK(client_config::sapie_app_id_for_mode(client_config::mode::singleplayer) == 42680);
		CHECK(client_config::sapie_app_id_for_mode(client_config::mode::multiplayer) == 42690);
		CHECK(client_config::sapie_app_id_for_mode(client_config::mode::ask) == 0);
	}

	// Command-line quoting follows CommandLineToArgvW rules.
	{
		CHECK(client_config::quote_argument("") == "\"\"");
		CHECK(client_config::quote_argument("simple") == "\"simple\"");
		CHECK(client_config::quote_argument("C:\\MW3") == "\"C:\\MW3\"");
		CHECK(client_config::quote_argument("C:\\MW3\\") == "\"C:\\MW3\\\\\"");
		CHECK(client_config::quote_argument("a\"b") == "\"a\\\"b\"");
		CHECK(client_config::quote_argument("a\\\"b") == "\"a\\\\\\\"b\"");
	}

	if (failures == 0)
	{
		std::cout << "client_config tests: all checks passed\n";
	}

	return failures == 0 ? 0 : 1;
}
