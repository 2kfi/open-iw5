#include <std_include.hpp>
#include <utils/nt.hpp>
#include <utils/io.hpp>
#include <utils/cryptography.hpp>
#include <utils/string.hpp>
#include <utils/compression.hpp>

#include <cstring>
#include <filesystem>

#include "binary_loader.hpp"
#include "utils/startup_diagnostics.hpp"

#define DEDI_HASH "F271C305117B79242E254E9F64BD5AA2993CAC8E57975243EBD44CD576418D20"

namespace binary_loader
{
	std::string load_resource(const int id)
	{
		const auto res = FindResource(::utils::nt::library(), MAKEINTRESOURCE(id), RT_RCDATA);
		if (!res) return {};

		const auto handle = LoadResource(nullptr, res);
		if (!handle) return {};

		return std::string(LPSTR(LockResource(handle)), SizeofResource(nullptr, res));
	}

	std::string load_delta(const launcher::mode mode)
	{
		if (mode == launcher::mode::singleplayer)
		{
			return load_resource(BINARY_SP);
		}

		if (mode == launcher::mode::multiplayer)
		{
			return load_resource(BINARY_MP);
		}

		return {};
	}

	std::string load_base(const bool verify = true)
	{
		startup_diagnostics::set_stage("binary_read_base_executable");
		const utils::nt::library self;
		const auto executable_directory = self.get_folder();
		if (executable_directory.empty())
		{
			throw std::runtime_error("Unable to determine the executable directory.");
		}

		const auto base_executable_path = (std::filesystem::path{executable_directory} / "iw5mp_server.exe").string();
		startup_diagnostics::write(utils::string::va("Base executable path: %s", base_executable_path.c_str()));

		std::string data;
		if (!utils::io::read_file(base_executable_path, &data))
		{
			throw std::runtime_error("Unable to load base executable: " + base_executable_path);
		}

		const auto actual_hash = utils::cryptography::sha256::compute(data, true);
		if (verify && actual_hash != DEDI_HASH)
		{
			startup_diagnostics::write(utils::string::va(
				"Base executable SHA-256 mismatch: actual=%s expected=%s", actual_hash.c_str(), DEDI_HASH));
			throw std::runtime_error("Your iw5mp_server.exe is incompatible with this client.");
		}

		startup_diagnostics::write(utils::string::va(
			"Base executable loaded: %zu bytes, SHA-256=%s", data.size(), actual_hash.c_str()));
		return data;
	}

	std::string compress_with_match_score(const std::string& data, const std::string& base, int match_score)
	{
		const auto new_data = reinterpret_cast<const unsigned char*>(data.data());
		const auto old_data = reinterpret_cast<const unsigned char*>(base.data());

		std::vector<unsigned char> diff;
		create_diff(new_data, new_data + data.size(), old_data, old_data + base.size(), diff, match_score);

		const unsigned long long size = data.size();

		std::string result(reinterpret_cast<char*>(diff.data()), diff.size());
		result.append(reinterpret_cast<const char*>(&size), sizeof(size));
		result = utils::compression::zstd::compress(result);

		return result;
	}

	void create_for_file(const std::string& file, const std::string& base)
	{
		std::string data;
		std::string result;
		std::vector<std::string> results;

		if (!utils::io::read_file(file, &data))
		{
			throw std::runtime_error(utils::string::va("Unable to load file %s!", file.data()));
		}

		{
			std::mutex mutex;
			std::vector<std::thread> threads;

			for (auto i = 0; i <= 9; ++i)
			{
				threads.emplace_back([&mutex, &results, &data, &base, i]()
				{
					const auto result = compress_with_match_score(data, base, i);

					std::lock_guard _(mutex);
					results.push_back(result);
				});
			}

			for (auto& t : threads)
			{
				if (t.joinable())
				{
					t.join();
				}
			}
		}

		for (const auto& current_result : results)
		{
			if (result.empty() || current_result.size() < result.size())
			{
				result = current_result;
			}
		}

		utils::io::write_file(file + ".diff", result);
	}

	void create()
	{
		const auto base = load_base(false);

		utils::io::write_file("hash.txt", utils::cryptography::sha256::compute(base, true));

		create_for_file("iw5sp.exe", base);
		create_for_file("iw5mp.exe", base);
	}

	std::string build_binary(const std::string& base, const std::string& diff)
	{
		startup_diagnostics::set_stage("binary_apply_embedded_delta");
		if (diff.size() < sizeof(unsigned long long))
		{
			throw std::runtime_error("Embedded engine delta is truncated.");
		}

		unsigned long long output_size = 0;
		std::memcpy(&output_size, diff.data() + diff.size() - sizeof(output_size), sizeof(output_size));
		if (output_size == 0 || output_size > BINARY_PAYLOAD_SIZE)
		{
			throw std::runtime_error("Embedded engine delta has an invalid output size.");
		}

		startup_diagnostics::write(utils::string::va(
			"Applying embedded delta: base=%zu bytes, delta=%zu bytes, output=%llu bytes",
			base.size(), diff.size(), output_size));

		std::string binary;
		binary.resize(static_cast<size_t>(output_size));

		const auto new_data = reinterpret_cast<unsigned char*>(binary.data());
		const auto old_data = reinterpret_cast<const unsigned char*>(base.data());
		const auto diff_data = reinterpret_cast<const unsigned char*>(diff.data());

		if (patch(new_data, new_data + binary.size(), old_data, old_data + base.size(), diff_data,
		          diff_data + diff.size() - sizeof(output_size)) == hpatch_FALSE || binary.empty())
		{
			throw std::runtime_error("Unable to create binary from patch!");
		}

		startup_diagnostics::write(utils::string::va("Engine binary reconstructed: %zu bytes", binary.size()));
		return binary;
	}

	std::string load(const launcher::mode mode)
	{
		startup_diagnostics::set_stage("binary_load_base_executable");
		const auto base = load_base();

		startup_diagnostics::set_stage(mode == launcher::mode::singleplayer
			? "binary_load_embedded_sp_delta" : "binary_load_embedded_mp_delta");
		auto delta = load_delta(mode);
		if (delta.empty())
		{
			throw std::runtime_error("Embedded engine delta resource is missing.");
		}
		startup_diagnostics::write(utils::string::va("Compressed engine delta: %zu bytes", delta.size()));

		startup_diagnostics::set_stage("binary_decompress_embedded_delta");
		delta = utils::compression::zstd::decompress(delta);
		if (delta.empty())
		{
			throw std::runtime_error("Embedded engine delta decompressed to an empty buffer.");
		}
		startup_diagnostics::write(utils::string::va("Decompressed engine delta: %zu bytes", delta.size()));

		return build_binary(base, delta);
	}

}
