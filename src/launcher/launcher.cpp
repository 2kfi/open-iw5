#include <std_include.hpp>
#include <utils/nt.hpp>

#include <shlobj.h>
#include <commdlg.h>

#include <sstream>

#include "launcher.hpp"

#pragma comment(lib, "Shell32.lib")
#pragma comment(lib, "Comdlg32.lib")

namespace
{
	std::string json_string(const std::string& value)
	{
		static constexpr char hex[] = "0123456789abcdef";
		std::string result = "\"";

		for (const auto c : value)
		{
			const auto byte = static_cast<unsigned char>(c);
			switch (byte)
			{
			case '"': result += "\\\""; break;
			case '\\': result += "\\\\"; break;
			case '\b': result += "\\b"; break;
			case '\f': result += "\\f"; break;
			case '\n': result += "\\n"; break;
			case '\r': result += "\\r"; break;
			case '\t': result += "\\t"; break;
			case '<': result += "\\u003c"; break;
			default:
				if (byte < 0x20)
				{
					result += "\\u00";
					result.push_back(hex[(byte >> 4) & 0x0F]);
					result.push_back(hex[byte & 0x0F]);
				}
				else
				{
					result.push_back(c);
				}
				break;
			}
		}

		result.push_back('"');
		return result;
	}

	std::string dvars_to_text(const client_config::data& config)
	{
		std::string result;
		for (const auto& [name, value] : config.dvars)
		{
			if (!result.empty()) result += "\r\n";
			result += name + " = " + value;
		}
		return result;
	}

	std::string commands_to_text(const client_config::data& config)
	{
		std::string result;
		for (const auto& command : config.commands)
		{
			if (!result.empty()) result += "\r\n";
			result += command;
		}
		return result;
	}

	std::string browse_for_folder(HWND owner)
	{
		BROWSEINFOA browse{};
		browse.hwndOwner = owner;
		browse.lpszTitle = "Select your Modern Warfare 3 game folder";
		browse.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;

		const auto item = SHBrowseForFolderA(&browse);
		if (!item) return {};

		char path[MAX_PATH]{};
		const auto found = SHGetPathFromIDListA(item, path) != FALSE;
		CoTaskMemFree(item);
		return found ? std::string(path) : std::string{};
	}

	std::string browse_for_steam_api(HWND owner)
	{
		char path[MAX_PATH]{};
		OPENFILENAMEA dialog{};
		dialog.lStructSize = sizeof(dialog);
		dialog.hwndOwner = owner;
		dialog.lpstrFilter = "Steam API DLL (steam_api.dll)\0steam_api.dll\0DLL files (*.dll)\0*.dll\0All files (*.*)\0*.*\0\0";
		dialog.lpstrFile = path;
		dialog.nMaxFile = MAX_PATH;
		dialog.lpstrTitle = "Select an external Steam API DLL";
		dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

		return GetOpenFileNameA(&dialog) ? std::string(path) : std::string{};
	}
}

launcher::launcher(client_config::data& config) : config_(config)
{
	this->create_main_menu();
}

void launcher::create_main_menu()
{
	this->main_window_.register_callback("openUrl", [](html_frame::callback_params* params)
	{
		if (params->arguments.empty()) return;

		const auto param = params->arguments[0];
		if (!param.is_string()) return;

		const auto url = param.get_string();
		ShellExecuteA(nullptr, "open", url.data(), nullptr, nullptr, SW_SHOWNORMAL);
	});

	this->main_window_.register_callback("selectMode", [this](html_frame::callback_params* params)
	{
		if (params->arguments.empty()) return;

		const auto param = params->arguments[0];
		if (!param.is_number()) return;

		const auto number = param.get_number();
		if (number == singleplayer || number == multiplayer)
		{
			this->select_mode(static_cast<mode>(number));
		}
	});

	this->main_window_.register_callback("saveConfig", [this](html_frame::callback_params* params)
	{
		if (params->arguments.empty() || !params->arguments[0].is_string())
		{
			params->result.set_string("ERROR: No configuration data was supplied.");
			return;
		}

		std::string message;
		if (!client_config::save_from_launcher(this->config_, params->arguments[0].get_string(), message))
		{
			params->result.set_string("ERROR: " + message);
			return;
		}

		params->result.set_string(message);
	});

	this->main_window_.register_callback("browseFolder", [this]([[maybe_unused]] html_frame::callback_params* params)
	{
		params->result.set_string(browse_for_folder(this->main_window_));
	});

	this->main_window_.register_callback("browseSteamApi", [this]([[maybe_unused]] html_frame::callback_params* params)
	{
		params->result.set_string(browse_for_steam_api(this->main_window_));
	});

	this->main_window_.set_callback(
		[](window* window, const UINT message, const WPARAM w_param, const LPARAM l_param) -> LRESULT
		{
			if (message == WM_CLOSE)
			{
				window::close_all();
			}

			return DefWindowProcA(*window, message, w_param, l_param);
		});

	this->main_window_.create("Open-IW5", 750, 540);
	this->main_window_.load_html(load_content(MENU_MAIN, this->config_));
	this->main_window_.show();
}

launcher::mode launcher::run() const
{
	window::run();
	return this->mode_;
}

void launcher::select_mode(const mode mode)
{
	this->mode_ = mode;
	this->main_window_.close();
}

std::string launcher::config_to_json(const client_config::data& config)
{
	std::ostringstream json;
	json << "{";
	json << "\"mode\":" << json_string(client_config::mode_name(config.launch_mode)) << ",";
	json << "\"basepath\":" << json_string(config.paths.basepath) << ",";
	json << "\"game\":" << json_string(config.paths.game) << ",";
	json << "\"gametype\":" << json_string(config.gametype) << ",";
	json << "\"connect\":" << json_string(config.connect) << ",";
	json << "\"master\":" << json_string(config.master_endpoint) << ",";
	json << "\"steamApi\":" << json_string(config.steam_api_path) << ",";
	json << "\"dvars\":" << json_string(dvars_to_text(config)) << ",";
	json << "\"commands\":" << json_string(commands_to_text(config)) << ",";
	json << "\"configPath\":" << json_string(config.source);
	json << "}";
	return json.str();
}

std::string launcher::load_content(const int res, const client_config::data& config)
{
	const auto resource = FindResource(utils::nt::library(), MAKEINTRESOURCE(res), RT_RCDATA);
	if (!resource) return {};

	const auto handle = LoadResource(nullptr, resource);
	if (!handle) return {};

	std::string html(LPSTR(LockResource(handle)), SizeofResource(nullptr, resource));
	const std::string marker = "__IW5_CLIENT_CONFIG__";
	const auto position = html.find(marker);
	if (position != std::string::npos)
	{
		html.replace(position, marker.size(), config_to_json(config));
	}
	return html;
}
