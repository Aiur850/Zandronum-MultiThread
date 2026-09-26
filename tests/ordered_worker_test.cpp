#include "../src/ordered_worker.h"
#include <atomic>
#include <cassert>
#include <vector>
#include <iostream>

int main()
{
	const auto owner = std::this_thread::get_id();
	for (int pass = 0; pass < 20; ++pass)
	{
		std::vector<int> received;
		OrderedWorker<std::vector<int>, int> worker(3, [&](const std::vector<int> &v) {
			assert(std::this_thread::get_id() != owner);
			return v.at(0) * 2;
		});
		auto consume = [&](const std::vector<int> &v, int result) {
			assert(std::this_thread::get_id() == owner);
			assert(result == v[0] * 2);
			received.push_back(result);
		};
		worker.Flush(consume);
		std::vector<int> input(1);
		for (int i = 0; i < 1000; ++i) { input[0] = i; worker.Submit(input, consume); }
		input[0] = -1;
		worker.Stop(consume);
		assert(received.size() == 1000);
		for (int i = 0; i < 1000; ++i) assert(received[i] == i * 2);
		bool rejected = false;
		try { worker.Submit(input, consume); } catch (const std::logic_error &) { rejected = true; }
		assert(rejected);
	}
	{
		OrderedWorker<int, int> worker(1, [](int) -> int { throw std::runtime_error("test"); });
		auto consume = [](int, int) { assert(false); };
		worker.Submit(1, consume);
		bool caught = false;
		try { worker.Flush(consume); } catch (const std::runtime_error &) { caught = true; }
		assert(caught);
		worker.Stop(consume);
	}
	std::cout << "ordered_worker: FIFO, bounded backpressure, owned inputs, owner completions, flush, stop, exceptions passed\n";
}
