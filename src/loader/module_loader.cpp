#include <std_include.hpp>
#include "module_loader.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <utils/startup_diagnostics.hpp>
#include <utils/string.hpp>

std::vector<std::unique_ptr<module>>* module_loader::modules_ = nullptr;

void module_loader::register_module(std::unique_ptr<module>&& module_)
{
	if (!modules_)
	{
		modules_ = new std::vector<std::unique_ptr<module>>();
		atexit(destroy_modules);
	}

	modules_->push_back(std::move(module_));
}

bool module_loader::post_start()
{
	static auto handled = false;
	if (handled || !modules_) return true;
	handled = true;

	try
	{
		for (const auto& module_ : *modules_)
		{
			module_->post_start();
		}
	}
	catch (premature_shutdown_trigger&)
	{
		return false;
	}

	return true;
}

bool module_loader::post_load()
{
	static auto handled = false;
	if (handled || !modules_) return true;
	handled = true;

	struct callback_timing
	{
		std::string name;
		long long elapsed_ms;
	};

	const auto total_start = std::chrono::steady_clock::now();
	const auto module_count = modules_->size();
	std::vector<callback_timing> callback_timings;
	callback_timings.reserve(module_count);

	const auto write_timing_summary = [&callback_timings]()
	{
		std::sort(callback_timings.begin(), callback_timings.end(),
			[](const callback_timing& left, const callback_timing& right)
			{
				return left.elapsed_ms > right.elapsed_ms;
			});

		const auto count = std::min<std::size_t>(callback_timings.size(), 5);
		for (std::size_t i = 0; i < count; ++i)
		{
			const auto& timing = callback_timings[i];
			startup_diagnostics::write(utils::string::va(
				"Module post-load slowest #%zu: %s (%lld ms)",
				i + 1, timing.name.c_str(), timing.elapsed_ms));
		}
	};

	startup_diagnostics::write(utils::string::va(
		"Module post-load started (%zu modules)", module_count));

	try
	{
		for (std::size_t i = 0; i < module_count; ++i)
		{
			const auto& module_ = (*modules_)[i];
			const std::string module_name = typeid(*module_).name();
			const auto start = std::chrono::steady_clock::now();

			try
			{
				module_->post_load();
			}
			catch (...)
			{
				const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
					std::chrono::steady_clock::now() - start).count();
				callback_timings.push_back({module_name, elapsed});
				startup_diagnostics::write(utils::string::va(
					"Module post-load callback %zu/%zu (%s) threw after %lld ms",
					i + 1, module_count, module_name.c_str(), static_cast<long long>(elapsed)));
				throw;
			}

			const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
				std::chrono::steady_clock::now() - start).count();
			callback_timings.push_back({module_name, elapsed});
		}
	}
	catch (premature_shutdown_trigger&)
	{
		const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
			std::chrono::steady_clock::now() - total_start).count();
		write_timing_summary();
		startup_diagnostics::write(utils::string::va(
			"Module post-load interrupted after %lld ms", static_cast<long long>(elapsed)));
		return false;
	}

	const auto total_elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::steady_clock::now() - total_start).count();
	write_timing_summary();
	startup_diagnostics::write(utils::string::va(
		"Module post-load completed (%zu modules, total=%lld ms)",
		module_count, static_cast<long long>(total_elapsed)));
	return true;
}
void module_loader::pre_destroy()
{
	static std::atomic_bool handled{false};
	if (handled.exchange(true, std::memory_order_acq_rel))
	{
		startup_diagnostics::write("Module teardown requested more than once; skipping duplicate request");
		return;
	}

	if (!modules_)
	{
		startup_diagnostics::write("Module teardown skipped: no modules registered");
		return;
	}

	const auto module_count = modules_->size();
	startup_diagnostics::write(utils::string::va("Module teardown started (%zu modules)", module_count));

	for (std::size_t i = 0; i < module_count; ++i)
	{
		const auto start = std::chrono::steady_clock::now();
		startup_diagnostics::write(utils::string::va("Module teardown callback %zu/%zu started", i + 1, module_count));
		(*modules_)[i]->pre_destroy();
		const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
			std::chrono::steady_clock::now() - start);
		startup_diagnostics::write(utils::string::va(
			"Module teardown callback %zu/%zu completed (%lld ms)",
			i + 1, module_count, static_cast<long long>(elapsed.count())));
	}

	startup_diagnostics::write("Module teardown completed");
}

void* module_loader::load_import(const std::string& module, const std::string& function)
{
	void* function_ptr = nullptr;

	for (const auto& module_ : *modules_)
	{
		const auto module_function_ptr = module_->load_import(module, function);
		if (module_function_ptr)
		{
			function_ptr = module_function_ptr;
		}
	}

	return function_ptr;
}

void module_loader::destroy_modules()
{
	startup_diagnostics::write("Module registry destruction entered");
	pre_destroy();

	if (!modules_) return;

	delete modules_;
	modules_ = nullptr;
	startup_diagnostics::write("Module registry destruction completed");
}

void module_loader::trigger_premature_shutdown()
{
	throw premature_shutdown_trigger();
}
