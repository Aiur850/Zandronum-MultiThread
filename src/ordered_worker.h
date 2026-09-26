#pragma once

#include <condition_variable>
#include <exception>
#include <functional>
#include <list>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>

// Single submitting/collecting thread, one execution thread. Inputs and outputs
// are owned values. Capacity includes queued, executing AND completed jobs.
// Completion callbacks run only on the owner, outside the queue lock.
template<class Input, class Output> class OrderedWorker
{
	struct Item
	{
		explicit Item(Input value) : input(std::move(value)) {}
		Input input;
		Output output{};
		std::exception_ptr error;
	};
	std::function<Output(const Input &)> execute;
	const size_t capacity;
	const std::thread::id owner = std::this_thread::get_id();
	std::mutex mutex;
	std::condition_variable changed;
	std::list<Item> pending, completed;
	size_t outstanding = 0;
	bool stopping = false;
	std::thread thread;

	void CheckOwner() const
	{
		if (std::this_thread::get_id() != owner)
			throw std::logic_error("OrderedWorker called outside its owner thread");
	}
	void Run()
	{
		std::list<Item> current;
		for (;;)
		{
			{
				std::unique_lock<std::mutex> lock(mutex);
				changed.wait(lock, [&] { return stopping || !pending.empty(); });
				if (pending.empty()) return;
				current.splice(current.end(), pending, pending.begin());
			}
			try { current.front().output = execute(current.front().input); }
			catch (...) { current.front().error = std::current_exception(); }
			{
				std::lock_guard<std::mutex> lock(mutex);
				completed.splice(completed.end(), current);
			}
			changed.notify_all();
		}
	}
	void Join() noexcept
	{
		{
			std::lock_guard<std::mutex> lock(mutex);
			stopping = true;
		}
		changed.notify_all();
		if (thread.joinable()) thread.join();
	}
public:
	OrderedWorker(size_t limit, std::function<Output(const Input &)> operation)
		: execute(std::move(operation)), capacity(limit)
	{
		if (!capacity) throw std::invalid_argument("OrderedWorker needs nonzero capacity");
		thread = std::thread([this] { Run(); });
	}
	~OrderedWorker() { Join(); }
	OrderedWorker(const OrderedWorker &) = delete;
	OrderedWorker &operator=(const OrderedWorker &) = delete;

	template<class Consume> bool Collect(Consume consume, bool wait = false)
	{
		CheckOwner();
		std::list<Item> ready;
		{
			std::unique_lock<std::mutex> lock(mutex);
			if (wait) changed.wait(lock, [&] { return !completed.empty() || outstanding == 0; });
			if (completed.empty()) return false;
			ready.splice(ready.end(), completed, completed.begin());
			--outstanding;
		}
		if (ready.front().error) std::rethrow_exception(ready.front().error);
		consume(ready.front().input, ready.front().output);
		return true;
	}
	template<class Consume> void Submit(Input input, Consume consume)
	{
		CheckOwner();
		for (;;)
		{
			{
				std::lock_guard<std::mutex> lock(mutex);
				if (stopping) throw std::logic_error("OrderedWorker is stopped");
				if (outstanding < capacity)
				{
					pending.emplace_back(std::move(input));
					++outstanding;
					break;
				}
			}
			Collect(consume, true); // Backpressure; never silently drop a job.
		}
		changed.notify_one();
	}
	template<class Consume> void Flush(Consume consume)
	{
		while (Collect(consume, true)) {}
	}
	template<class Consume> void Stop(Consume consume)
	{
		CheckOwner();
		Join();
		Flush(consume);
	}
};
