#include "master_endpoint.hpp"

#include <cstring>
#include <vector>

namespace
{
	constexpr std::uint8_t MOVL_IMM_DISP8_EBP[] = {0xC7, 0x45}; // movl $imm32, disp8(%ebp)
	constexpr std::uint8_t PUSH_IMM32 = 0x68;
	constexpr std::size_t MAX_BLOB_SPAN = 128;
	constexpr std::size_t MAX_PORT_SEARCH = 128;
	constexpr const char* FORMAT_STRING = "%s:%hu";

	std::uint32_t read_u32(const std::uint8_t* data)
	{
		return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8)
		       | (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
	}

	void append_blob(std::string& out, const std::uint32_t value)
	{
		for (int i = 0; i < 4; i++)
		{
			out.push_back(static_cast<char>((value >> (i * 8)) & 0xFF));
		}
	}

	bool format_at(const std::uint8_t* module, const std::size_t module_size, const std::uint32_t module_base,
	               const std::uint32_t address)
	{
		if (!module || address < module_base) return false;
		const auto offset = static_cast<std::size_t>(address - module_base);
		if (offset > module_size || std::strlen(FORMAT_STRING) + 1 > module_size - offset) return false;
		return std::memcmp(module + offset, FORMAT_STRING, std::strlen(FORMAT_STRING) + 1) == 0;
	}
}

namespace master_endpoint
{
	bool is_dotted_quad(const std::string& text)
	{
		std::size_t parts = 1;
		std::size_t digits = 0;
		unsigned octet = 0;
		for (const char c : text)
		{
			if (c == '.')
			{
				if (digits == 0 || digits > 3 || octet > 255 || parts >= 4) return false;
				++parts;
				digits = 0;
				octet = 0;
				continue;
			}
			if (c < '0' || c > '9') return false;
			if (++digits > 3) return false;
			octet = octet * 10 + static_cast<unsigned>(c - '0');
			if (octet > 255) return false;
		}
		return parts == 4 && digits > 0 && digits <= 3 && octet <= 255;
	}
	bool find(const std::uint8_t* image, const std::size_t size, const std::uint8_t* module,
	          const std::size_t module_size, const std::uint32_t module_base, site& out)
	{
		if (!image || size < 16) return false;

		struct movl_site
		{
			std::size_t offset{};   // offset of the immediate
			std::uint32_t value{};
		};

		std::vector<movl_site> movl;
		for (std::size_t i = 0; i + 6 <= size; i++)
		{
			if (image[i] == MOVL_IMM_DISP8_EBP[0] && image[i + 1] == MOVL_IMM_DISP8_EBP[1])
			{
				movl.push_back({i + 3, read_u32(image + i + 3)});
			}
		}

		for (std::size_t index = 0; index + 8 <= movl.size(); index++)
		{
			if (movl[index + 7].offset - movl[index].offset > MAX_BLOB_SPAN) continue;

			std::string blob_a;
			std::string blob_b;
			for (std::size_t i = 0; i < 4; i++)
			{
				append_blob(blob_a, movl[index + i].value);
				append_blob(blob_b, movl[index + i + 4].value);
			}

			std::string xored;
			for (std::size_t i = 0; i < blob_a.size(); i++)
			{
				xored.push_back(static_cast<char>(blob_a[i] ^ blob_b[i]));
			}
			if (xored.empty() || xored.back() != '\0') continue;

			const auto terminator = xored.find('\0');
			if (terminator == std::string::npos) continue;

			const auto ip = xored.substr(0, terminator);
			if (!is_dotted_quad(ip)) continue;

			// The port is pushed after the blobs, then the format string.
			std::size_t port_offset = 0;
			unsigned port = 0;
			std::uint32_t format_address = 0;
			for (std::size_t i = movl[index + 7].offset + 4;
			     i + 5 <= size && i < movl[index + 7].offset + 4 + MAX_PORT_SEARCH; i++)
			{
				if (image[i] != PUSH_IMM32) continue;
				const auto value = read_u32(image + i + 1);
				if (port_offset == 0)
				{
					if (value < 1 || value > 65535) continue;
					port_offset = i + 1;
					port = value;
					continue;
				}
				format_address = value;
				break;
			}
			if (port_offset == 0 || format_address == 0) continue;
			if (!format_at(module, module_size, module_base, format_address)) continue;

			out = site{};
			for (std::size_t i = 0; i < 8; i++)
			{
				out.blob_offsets[i] = movl[index + i].offset;
			}
			for (std::size_t i = 0; i < 4; i++)
			{
				out.blob_a[i] = movl[index + i].value;
				out.blob_b[i] = movl[index + i + 4].value;
			}
			out.port_offset = port_offset;
			out.current_ip = ip;
			out.current_port = port;
			return true;
		}

		return false;
	}

	std::string resolve_ip(const site& found)
	{
		std::string blob_a;
		std::string blob_b;
		for (const auto value : found.blob_a)
		{
			append_blob(blob_a, value);
		}
		for (const auto value : found.blob_b)
		{
			append_blob(blob_b, value);
		}

		std::string result;
		for (std::size_t i = 0; i < blob_a.size(); i++)
		{
			result.push_back(static_cast<char>(blob_a[i] ^ blob_b[i]));
		}

		const auto terminator = result.find('\0');
		return terminator == std::string::npos ? result : result.substr(0, terminator);
	}

	std::array<std::uint32_t, 4> replacement_blobs(const site& found, const std::string& ip)
	{
		std::array<std::uint32_t, 4> result{};

		std::string blob_a;
		for (const auto value : found.blob_a)
		{
			append_blob(blob_a, value);
		}

		std::string target = ip;
		target.push_back('\0');
		target.resize(16, '\0');

		for (std::size_t d = 0; d < 4; d++)
		{
			std::uint32_t value = 0;
			for (std::size_t byte = 0; byte < 4; byte++)
			{
				const auto xored = static_cast<std::uint8_t>(blob_a[d * 4 + byte]
				                                            ^ static_cast<std::uint8_t>(target[d * 4 + byte]));
				value |= static_cast<std::uint32_t>(xored) << (byte * 8);
			}
			result[d] = value;
		}

		return result;
	}
}
