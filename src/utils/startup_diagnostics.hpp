#pragma once

namespace startup_diagnostics
{
	// Installs an early unhandled-exception filter and creates local diagnostic paths.
	void initialize();

	// Records the current startup phase and refreshes the unhandled-exception filter.
	void set_stage(const char* stage);
	void set_mode(const char* mode);

	// Appends a durable line to logs/open-iw5-startup.log.
	void write(const char* message);
}
