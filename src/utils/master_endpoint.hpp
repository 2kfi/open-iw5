#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

// Locates the master-server endpoint builder inside an IW5 engine image.
//
// The engine does not store the master endpoint as text. It stores two 16-byte blobs as 32-bit
// immediates, XORs them at runtime and formats the result with "%s:%hu" and a port literal. This
// scanner finds that code without hardcoding an address, so it works against any engine build.
//
// No Windows headers on purpose: the scanner is unit tested on any host.
namespace master_endpoint
{
	struct site
	{
		// Byte offsets (relative to the scanned image) of the eight 32-bit immediates that make up
		// the two XOR blobs: the first four are blob A, the last four are blob B.
		std::array<std::size_t, 8> blob_offsets{};
		// Blob A as it is currently stored, needed to compute a replacement for blob B.
		std::array<std::uint32_t, 4> blob_a{};
		// Blob B as it is currently stored.
		std::array<std::uint32_t, 4> blob_b{};
		// Byte offset of the 32-bit port immediate (the operand of `push $port`).
		std::size_t port_offset{};
		std::string current_ip{};
		unsigned current_port{};
	};

	// The address the builder produces from the stored blobs, that is blob A XOR blob B.
	[[nodiscard]] std::string resolve_ip(const site& found);

	// Scans an in-memory image for the master endpoint builder.
	// `image`/`size` is the range to scan (the engine's executable sections).
	// `module`/`module_size` is the whole mapped image and `module_base` its image base; they are
	// used to resolve and verify the "%s:%hu" format string that the builder passes to the
	// engine's address parser.
	bool find(const std::uint8_t* image, std::size_t size, const std::uint8_t* module,
	         std::size_t module_size, std::uint32_t module_base, site& out);

	// Computes the four immediates to store in blob B so that blob A XOR blob B equals `ip`.
	// The IP must be a dotted quad, for example "127.0.0.1".
	std::array<std::uint32_t, 4> replacement_blobs(const site& found, const std::string& ip);

	// True for a dotted quad such as "127.0.0.1".
	bool is_dotted_quad(const std::string& text);
}
