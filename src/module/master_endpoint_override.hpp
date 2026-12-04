#pragma once

#include <string>

namespace master_endpoint_override
{
	// Points the engine's master-server lookup at another endpoint.
	//
	// The engine builds "204.216.214.159:20810" from two XORed 16-byte blobs and a port literal.
	// The blobs and the port are rewritten in memory so the engine resolves the configured
	// endpoint instead. Returns false when nothing was changed.
	bool apply(const std::string& endpoint);
}
