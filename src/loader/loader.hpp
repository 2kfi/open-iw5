#pragma once
#include <utils/nt.hpp>
#include <launcher/launcher.hpp>

#include <utility>
#include <vector>

class loader final
{
public:
	explicit loader(launcher::mode mode);

	FARPROC load(const utils::nt::library& module) const;

	void set_import_resolver(const std::function<FARPROC(const std::string&, const std::string&)>& resolver);

	// Relative virtual address ranges of the executable sections of the engine that was loaded
	// into this process. The engine image is mapped into this executable, so the absolute address
	// of a range is the module base plus its start.
	static const std::vector<std::pair<std::size_t, std::size_t>>& engine_code_ranges();

private:
	launcher::mode mode_;
	std::function<FARPROC(const std::string&, const std::string&)> import_resolver_;

	static void load_section(const utils::nt::library& target, const utils::nt::library& source,
	                         IMAGE_SECTION_HEADER* section);
	void load_sections(const utils::nt::library& target, const utils::nt::library& source) const;
	void load_imports(const utils::nt::library& target, const utils::nt::library& source) const;
};
