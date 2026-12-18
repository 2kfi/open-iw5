#pragma once

#include <chrono>

namespace steam
{
	class master_heartbeat_schedule final
	{
	public:
		using clock = std::chrono::steady_clock;
		using time_point = clock::time_point;

		[[nodiscard]] bool due(const time_point now, const std::chrono::seconds interval) const noexcept
		{
			return !has_sent_ || now - last_sent_ >= interval;
		}

		void mark_sent(const time_point when) noexcept
		{
			last_sent_ = when;
			has_sent_ = true;
		}

		void reset() noexcept
		{
			last_sent_ = {};
			has_sent_ = false;
		}

	private:
		time_point last_sent_{};
		bool has_sent_{false};
	};
}
