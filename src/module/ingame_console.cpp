#include <std_include.hpp>
#include <loader/module_loader.hpp>

#include "game/game.hpp"
#include "command.hpp"

#include <utils/hook.hpp>
#include <utils/startup_diagnostics.hpp>

#include <string>
#include <utility>

namespace
{
	// Retail MW3 MP already has the native IW console. It is gated as a remote
	// console, prefills the field with "rcon ", and routes Enter to RCon_SendCommand.
	// These addresses are in the reconstructed MP client image (server base + MP delta).
	constexpr DWORD remote_console_gate = 0x48D45C;
	constexpr DWORD monkeytoy_console_gate = 0x48D1C6;
	constexpr DWORD rcon_send_call = 0x48CFD9;

	// The game's "rcon " literal is at 0x7F39B4; point the three field initializers
	// at the terminating NUL so the native console starts with an empty command line.
	constexpr DWORD empty_console_prefix = 0x7F39B9;
	constexpr DWORD console_prefix_initializers[] = {
		0x486141,
		0x486725,
		0x486764,
	};

	void __cdecl execute_line([[maybe_unused]] const int local_client_num, const char* text)
	{
		if (!text || !*text) return;

		std::string line(text);

		// Accept familiar /command and backslash-command forms as well as plain commands.
		while (!line.empty() && (line.front() == '/' || line.front() == '\\\\'))
		{
			line.erase(line.begin());
		}

		if (line.empty()) return;

		// Uses the same engine command buffer as startup configuration and client commands.
		command::execute(std::move(line));
	}
}

class mp_ingame_console final : public module
{
public:
	void post_load() override
	{
		if (!game::is_mp()) return;

		// CL_KeyEvent's console-open path normally requires sv_allowClientConsole and
		// cl_enableRCon. Skip that remote-console policy check so the native local
		// console can open with the regular grave / tilde key.
		utils::hook(remote_console_gate, 0x48D47Bu, HOOK_JUMP).install()->quick();

		// monkeytoy also blocks the retail console; skip that restriction as well.
		utils::hook(monkeytoy_console_gate, 0x48D207u, HOOK_JUMP).install()->quick();

		// Remove the built-in "rcon " prefix at each native console-field initializer.
		for (const auto address : console_prefix_initializers)
		{
			utils::hook::set<DWORD>(address, empty_console_prefix);
		}

		// The native Enter handler normally sends the line to RCon_SendCommand.
		// Redirect only that call to Open-IW5's local engine command buffer.
		utils::hook(rcon_send_call, &execute_line, HOOK_CALL).install()->quick();

		startup_diagnostics::write(
			"Native MP console enabled: local command execution; engine renderer, keyboard field, and Shift+tilde mode retained");
	}
};

REGISTER_MODULE(mp_ingame_console)
