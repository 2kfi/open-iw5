#include <std_include.hpp>
#include <loader/module_loader.hpp>

#include "game/game.hpp"

#include <utils/hook.hpp>
#include <utils/startup_diagnostics.hpp>

namespace
{
	// These are the two native MP input guards patched by iw5-mod's
	// mp_ingame_console::post_load implementation.
	constexpr DWORD console_input_guard_a = 0x48D466;
	constexpr DWORD console_input_guard_b = 0x48D475;
	constexpr std::size_t console_input_guard_length = 6;
}

class mp_ingame_console final : public module
{
public:
	void post_load() override
	{
		// The addresses above belong to the reconstructed MP client image.
		// module_loader::post_load runs after load_binary() and game::initialize(),
		// so the engine image is mapped before these patches are applied.
		if (!game::is_mp()) return;

		startup_diagnostics::write("Native MP console: applying the two reference guard patches only; input and render hooks are pending");

		utils::hook::nop(console_input_guard_a, console_input_guard_length);
		utils::hook::nop(console_input_guard_b, console_input_guard_length);

		startup_diagnostics::write(
			"Native MP console guard patches applied; this is an incomplete port and does not yet provide console input or Shift+tilde support");
	}
};

REGISTER_MODULE(mp_ingame_console)
