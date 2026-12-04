#pragma once

#include "html/html_window.hpp"
#include "utils/client_config.hpp"

class launcher final
{
public:
	enum mode
	{
		none,
		singleplayer,
		multiplayer,
	};

	explicit launcher(client_config::data& config);

	mode run() const;

private:
	mode mode_ = none;
	client_config::data& config_;

	html_window main_window_;

	void select_mode(mode mode);
	void create_main_menu();

	static std::string load_content(int res, const client_config::data& config);
	static std::string config_to_json(const client_config::data& config);
};
