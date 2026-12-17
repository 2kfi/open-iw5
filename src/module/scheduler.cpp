#include <std_include.hpp>
#include <loader/module_loader.hpp>
#include "game/game.hpp"

#include <utils/hook.hpp>
#include <utils/thread.hpp>
#include <utils/concurrency.hpp>
#include <utils/startup_diagnostics.hpp>

#include "scheduler.hpp"
#include <atomic>
#include <chrono>

namespace
{
	constexpr bool cond_continue = false;
	constexpr bool cond_end = true;

	struct task
	{
		std::function<bool()> handler{};
		std::chrono::milliseconds interval{};
		std::chrono::high_resolution_clock::time_point last_call{};
	};

	using task_list = std::vector<task>;

	class task_pipeline
	{
	public:
		void add(task&& task)
		{
			new_callbacks_.access([&task](task_list& tasks)
			{
				tasks.emplace_back(std::move(task));
			});
		}

		void execute()
		{
			callbacks_.access([&](task_list& tasks)
			{
				this->merge_callbacks();

				for (auto i = tasks.begin(); i != tasks.end();)
				{
					const auto now = std::chrono::high_resolution_clock::now();
					const auto diff = now - i->last_call;

					if (diff < i->interval)
					{
						++i;
						continue;
					}

					i->last_call = now;

					const auto res = i->handler();
					if (res == cond_end)
					{
						i = tasks.erase(i);
					}
					else
					{
						++i;
					}
				}
			});
		}

	private:
		utils::concurrency::container<task_list> new_callbacks_;
		utils::concurrency::container<task_list, std::recursive_mutex> callbacks_;

		void merge_callbacks()
		{
			callbacks_.access([&](task_list& tasks)
			{
				new_callbacks_.access([&](task_list& new_tasks)
				{
					tasks.insert(tasks.end(), std::move_iterator<task_list::iterator>(new_tasks.begin()), std::move_iterator<task_list::iterator>(new_tasks.end()));
					new_tasks = {};
				});
			});
		}
	};

	std::atomic_bool kill{false};
	std::thread thread;
	task_pipeline pipelines[scheduler::pipeline::count];

	const char* pipeline_name(const scheduler::pipeline type)
	{
		switch (type)
		{
		case scheduler::pipeline::async: return "async";
		case scheduler::pipeline::renderer: return "renderer";
		case scheduler::pipeline::server: return "server";
		case scheduler::pipeline::main: return "main";
		default: return "unknown";
		}
	}

	void report_slow_pipeline(const scheduler::pipeline type,
		const std::chrono::steady_clock::duration elapsed)
	{
		const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count();
		const auto threshold_ms = (type == scheduler::pipeline::main || type == scheduler::pipeline::renderer)
			? 50LL : 100LL;
		if (elapsed_ms < threshold_ms) return;

		static std::atomic<ULONGLONG> last_reports[scheduler::pipeline::count]{};
		const auto index = static_cast<std::size_t>(type);
		const auto now = GetTickCount64();
		auto previous = last_reports[index].load(std::memory_order_relaxed);
		if (now - previous < 5000 || !last_reports[index].compare_exchange_strong(
			previous, now, std::memory_order_relaxed))
		{
			return;
		}

		char message[192]{};
		sprintf_s(message, "Performance diagnostic: %s pipeline took %lld ms",
			pipeline_name(type), static_cast<long long>(elapsed_ms));
		startup_diagnostics::write(message);
	}
}

void scheduler::execute(const pipeline type)
{
	assert(type >= 0 && type < pipeline::count);
	pipelines[type].execute();
}

void scheduler::r_end_frame_stub()
{
	const auto start = std::chrono::steady_clock::now();
	utils::hook::invoke<void>(SELECT_VALUE(0x4193D0, 0x67F840));
	execute(pipeline::renderer);
	report_slow_pipeline(pipeline::renderer, std::chrono::steady_clock::now() - start);
}

void scheduler::g_glass_update_stub()
{
	const auto start = std::chrono::steady_clock::now();
	utils::hook::invoke<void>(SELECT_VALUE(0x4E3730, 0x505BB0));
	execute(pipeline::server);
	report_slow_pipeline(pipeline::server, std::chrono::steady_clock::now() - start);
}

void scheduler::main_frame_stub()
{
	const auto start = std::chrono::steady_clock::now();
	utils::hook::invoke<void>(SELECT_VALUE(0x458600, 0x556470));
	execute(pipeline::main);
	report_slow_pipeline(pipeline::main, std::chrono::steady_clock::now() - start);
}

void scheduler::schedule(const std::function<bool()>& callback, const pipeline type,
	const std::chrono::milliseconds delay)
{
	assert(type >= 0 && type < pipeline::count);

	task task;
	task.handler = callback;
	task.interval = delay;
	task.last_call = std::chrono::high_resolution_clock::now();

	pipelines[type].add(std::move(task));
}

void scheduler::loop(const std::function<void()>& callback, const pipeline type,
	const std::chrono::milliseconds delay)
{
	schedule([callback]()
	{
		callback();
		return cond_continue;
	}, type, delay);
}

void scheduler::once(const std::function<void()>& callback, const pipeline type,
	const std::chrono::milliseconds delay)
{
	schedule([callback]
	{
		callback();
		return cond_end;
	}, type, delay);
}

void scheduler::post_start()
{
	kill.store(false, std::memory_order_release);
	startup_diagnostics::write("Scheduler: starting asynchronous worker");
	thread = utils::thread::create_named_thread("Async Scheduler", []()
	{
		startup_diagnostics::write("Scheduler worker entered");
		while (!kill.load(std::memory_order_acquire))
		{
			const auto start = std::chrono::steady_clock::now();
			execute(pipeline::async);
			report_slow_pipeline(pipeline::async, std::chrono::steady_clock::now() - start);
			std::this_thread::sleep_for(10ms);
		}
		startup_diagnostics::write("Scheduler worker leaving");
	});
	startup_diagnostics::write("Scheduler: asynchronous worker created");
}

void scheduler::post_load()
{
	utils::hook(SELECT_VALUE(0x44C7DB, 0x55688E), main_frame_stub, HOOK_CALL).install()->quick();

	utils::hook(SELECT_VALUE(0x57F7F8, 0x4978E2), r_end_frame_stub, HOOK_CALL).install()->quick();

	// Hook a function inside G_RunFrame. Fixes TLS issues
	utils::hook(SELECT_VALUE(0x52EFBC, 0x50CEC6), g_glass_update_stub, HOOK_CALL).install()->quick();
}

void scheduler::pre_destroy()
{
	startup_diagnostics::write("Scheduler teardown: stop requested");
	kill.store(true, std::memory_order_release);
	if (thread.joinable())
	{
		startup_diagnostics::write("Scheduler teardown: joining asynchronous worker");
		thread.join();
		startup_diagnostics::write("Scheduler teardown: asynchronous worker joined");
	}
	else
	{
		startup_diagnostics::write("Scheduler teardown: worker was not joinable");
	}
}

REGISTER_MODULE(scheduler);
