#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "log.hpp"

namespace zonetool::timing
{
	using clock = std::chrono::steady_clock;

	class scoped_timer
	{
	public:
		explicit scoped_timer(const char* label, const bool log_on_exit = false)
			: label_(label)
			, start_(clock::now())
			, log_on_exit_(log_on_exit)
		{
		}

		~scoped_timer()
		{
			if (this->log_on_exit_ && this->label_)
			{
				ZONETOOL_INFO("timing: %s %.2fs", this->label_, this->elapsed_seconds());
			}
		}

		scoped_timer(const scoped_timer&) = delete;
		scoped_timer& operator=(const scoped_timer&) = delete;

		std::uint64_t elapsed_ns() const
		{
			return static_cast<std::uint64_t>(
				std::chrono::duration_cast<std::chrono::nanoseconds>(clock::now() - this->start_).count());
		}

		double elapsed_seconds() const
		{
			return static_cast<double>(this->elapsed_ns()) / 1'000'000'000.0;
		}

	private:
		const char* label_;
		clock::time_point start_;
		bool log_on_exit_;
	};

	struct bucket_stat
	{
		std::uint64_t ns = 0;
		std::uint64_t count = 0;
	};

	class accumulator
	{
	public:
		void add(const std::string_view key, const std::uint64_t ns, const std::uint64_t count = 1)
		{
			std::lock_guard lock(this->mutex_);
			auto& entry = this->buckets_[std::string(key)];
			entry.ns += ns;
			entry.count += count;
		}

		void add_count(const std::string_view key, const std::uint64_t count = 1)
		{
			std::lock_guard lock(this->mutex_);
			auto& entry = this->buckets_[std::string(key)];
			entry.count += count;
		}

		void print_summary(const char* title) const
		{
			std::vector<std::pair<std::string, bucket_stat>> entries;
			{
				std::lock_guard lock(this->mutex_);
				if (this->buckets_.empty())
				{
					return;
				}
				entries.assign(this->buckets_.begin(), this->buckets_.end());
			}

			std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b)
			{
				if (a.second.ns != b.second.ns)
				{
					return a.second.ns > b.second.ns;
				}
				return a.second.count > b.second.count;
			});

			std::uint64_t total_ns = 0;
			for (const auto& [name, stat] : entries)
			{
				total_ns += stat.ns;
			}

			ZONETOOL_INFO("=== %s (total %.2fs) ===", title, static_cast<double>(total_ns) / 1e9);
			for (const auto& [name, stat] : entries)
			{
				if (stat.ns > 0)
				{
					ZONETOOL_INFO("  %-36s %8.2fs  (%llu calls)",
						name.c_str(),
						static_cast<double>(stat.ns) / 1e9,
						static_cast<unsigned long long>(stat.count));
				}
				else
				{
					ZONETOOL_INFO("  %-36s %8s   (%llu)",
						name.c_str(),
						"-",
						static_cast<unsigned long long>(stat.count));
				}
			}
		}

		void reset()
		{
			std::lock_guard lock(this->mutex_);
			this->buckets_.clear();
		}

	private:
		mutable std::mutex mutex_;
		std::unordered_map<std::string, bucket_stat> buckets_;
	};

	class scoped_bucket
	{
	public:
		scoped_bucket(accumulator& acc, const std::string_view key)
			: acc_(acc)
			, key_(key)
			, start_(clock::now())
		{
		}

		~scoped_bucket()
		{
			const auto ns = static_cast<std::uint64_t>(
				std::chrono::duration_cast<std::chrono::nanoseconds>(clock::now() - this->start_).count());
			this->acc_.add(this->key_, ns, 1);
		}

		scoped_bucket(const scoped_bucket&) = delete;
		scoped_bucket& operator=(const scoped_bucket&) = delete;

	private:
		accumulator& acc_;
		std::string_view key_;
		clock::time_point start_;
	};
}
