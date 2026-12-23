#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

// Configuration for the open-iw5 client.
//
// The parser in client_config.cpp is deliberately free of Windows headers so it can be unit
// tested on any host. Path discovery, flag parsing and applying values to the game live in
// client_config_win.cpp and are only compiled into the client.
namespace client_config
{
	enum class mode
	{
		ask,
		multiplayer,
		singleplayer,
	};

	struct diagnostic
	{
		std::size_t line{};
		std::string message{};
	};

	// Startup-only filesystem locations. The engine reads fs_basepath and fs_game while it
	// initializes its filesystem, before the command buffer from [dvars] is executed, so these
	// are forwarded on the engine command line instead of being queued as commands.
	struct path_config
	{
		std::string basepath{};
		std::string game{};

		[[nodiscard]] bool empty() const;
	};
	struct data
	{
		mode launch_mode{mode::ask};
		path_config paths{};
		// Gametype the client starts with, for example "so_survival" or "campaign". The engine
		// reads the "g_gametype" dvar when it loads a map, so this is a startup setting.
		std::string gametype{};
		// Address the client connects to after startup, as "ip" or "ip:port". The engine has a
		// console "connect" command, which is what this queues.
		std::string connect{};
		std::vector<std::pair<std::string, std::string>> dvars{};
		std::vector<std::string> commands{};
		// Master-server endpoint override as "host:port". Empty means the engine's own baked
		// endpoint is used.
		std::string master_endpoint{};
		// Path to an external steam_api.dll, for example SAPIE's. Empty means the built-in
		// implementation is used.
		std::string steam_api_path{};
		std::vector<diagnostic> warnings{};
		std::string source{};
		bool loaded{false};

		[[nodiscard]] const std::string* find_dvar(const std::string& name) const;
		[[nodiscard]] std::vector<std::string> build_dvar_commands() const;
		// The engine command that connects to [client] connect, empty when it is not set.
		[[nodiscard]] std::string build_connect_command() const;
	};

	// Pure parser. Never throws; malformed input becomes a warning. `directory` is used to
	// resolve a relative [paths] basepath and is empty when the text has no file context.
	data parse(const std::string& text, const std::string& directory = {});

	// Reads and parses a file. A missing file yields an empty, not-loaded config.
	data load(const std::string& path);

	[[nodiscard]] const char* mode_name(mode value);
	// App ID for SAPIE's external API after the launcher's mode selector has completed.
	[[nodiscard]] std::uint32_t sapie_app_id_for_mode(mode value);
	[[nodiscard]] bool valid_dvar_name(const std::string& name);
	// Compares filesystem paths using Windows-style separator and case-insensitive semantics.
	[[nodiscard]] bool equivalent_path(const std::string& left, const std::string& right);
	// Resolves a relative config path against the executable directory; rooted paths stay rooted.
	[[nodiscard]] std::string resolve_config_path(const std::string& value, const std::string& executable_directory);

	// Quotes one engine command-line argument following CommandLineToArgvW rules.
	// Exposed for testing.
	[[nodiscard]] std::string quote_argument(const std::string& value);

#ifdef _WIN32
	// Path next to the client executable, or overridden with -config=<path> / -config <path>.
	[[nodiscard]] std::string default_path();
	[[nodiscard]] data load_for_process();

	// Queues dvar and command lines into the engine command buffer.
	void apply(const data& config);

	// When [paths] or a gametype is set, restarts the host once with `+set fs_basepath/fs_game`
	// and `+set g_gametype`, because the engine parses those before the filesystem is initialized
	// and before the command buffer is drained. Returns true if a child was started; the caller
	// must then exit. Returns false when there is nothing to forward or the child already has it.
	bool relaunch_for_startup(const data& config, const std::string& mode_flag);

	// Persists launcher-edited settings and replaces the in-memory configuration only when
	// the complete INI payload passes the same validation as startup configuration.
	bool save_from_launcher(data& config, const std::string& contents, std::string& error);
#endif
}
