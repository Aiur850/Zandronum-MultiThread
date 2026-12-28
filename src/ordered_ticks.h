#pragma once

#include "basictypes.h"
#include <algorithm>
#include <vector>
#include <memory>
#include "render_workers.h"

struct FState;

// One actor may reuse a verified sequence for several tics. Only numeric
// values cross the worker boundary. No GC references or live state changes.
namespace OrderedTicks
{
	constexpr unsigned Width = 128;
	constexpr unsigned Horizon = 8;
	constexpr unsigned Limit = 16384;
	constexpr unsigned SlotMask = Limit - 1;
	constexpr unsigned Planned = 1u << 31;
	constexpr unsigned Local = 1u << 30;
	constexpr unsigned Flight = 1u << 29;

	struct Frame
	{
		fixed_t scale, alpha;
		int tics;
	};

	struct Program
	{
		double delta;
		fixed_t fade;
		int duration;
		bool resize;

		bool Matches(const Frame &expected, int tics, fixed_t alpha, fixed_t scale) const
		{
			return expected.tics == tics && expected.alpha == alpha && (!resize || expected.scale == scale);
		}

		bool Next(const Frame &in, Frame &out) const
		{
			if (in.tics > 1)
			{
				out = {in.scale, in.alpha, in.tics - 1};
				return true;
			}
			if (in.tics != 1 || in.alpha <= fade || fade <= 0) return false;
			fixed_t scale = in.scale;
			if (resize)
			{
				const double value = (double(scale) / FRACUNIT + delta) * FRACUNIT;
				if (!(value >= FIXED_MIN && value <= FIXED_MAX)) return false;
				scale = fixed_t(value);
			}
			out = {scale, in.alpha - fade, duration};
			return true;
		}
	};

	// State identifiers are only compared on the game thread.
	struct StatePage
	{
		const FState *states[Width];
		Program programs[Width];
		Frame frames[Horizon+1][Width];
		unsigned char steps[Width];

		void Evaluate(unsigned n)
		{
			for (unsigned lane = 0; lane < n; ++lane)
			{
				unsigned k = 0;
				while (k < Horizon && programs[lane].Next(frames[k][lane], frames[k+1][lane]))
					++k;
				steps[lane] = k;
			}
		}
	};

	struct Motion
	{
		fixed_t z, velocity;

		bool Airborne(fixed_t floor, fixed_t ceiling, fixed_t height) const
		{
			return z > floor && height >= 0 && 1LL * z + height <= ceiling;
		}
	};

	struct FlightPage
	{
		fixed_t gravity[Width];
		Motion frames[Horizon+1][Width];
		unsigned char steps[Width];

		void Evaluate(unsigned n)
		{
			for (unsigned lane = 0; lane < n; ++lane)
			{
				unsigned k = 0;
				for (; k < Horizon; ++k)
				{
					const Motion in = frames[k][lane];
					const auto z = 1LL * in.z + in.velocity;
					const auto v = 1LL * in.velocity - gravity[lane];
					if (z < FIXED_MIN || z > FIXED_MAX || v < FIXED_MIN || v > FIXED_MAX) break;
					frames[k+1][lane] = {fixed_t(z), fixed_t(v)};
				}
				steps[lane] = k;
			}
		}
	};

	// A row is a hint, never an identity. Its owner must validate the
	// entire read set even after wraparound, cloning or a load game.
	template<class Page> class Timeline
	{
		struct Batch
		{
			std::vector<std::unique_ptr<Page>> pages;
			unsigned count = 0;
		};
		static constexpr unsigned Slots = Horizon + 1;
		Batch batches[Slots];
		unsigned cursor = 0;

	public:
		Page *Reserve(unsigned &hint, unsigned flags)
		{
			auto &batch = batches[cursor];
			if (batch.count == Limit) return nullptr;
			const unsigned page = batch.count / Width;
			if (page == batch.pages.size())
				batch.pages.emplace_back(std::make_unique<Page>());
			hint = Planned | flags | (cursor * Limit) | batch.count++;
			return batch.pages[page].get();
		}

		void Prepare(bool enabled)
		{
			if (!enabled)
			{
				for (auto &batch : batches) batch.count = 0;
				return;
			}
			auto &batch = batches[cursor];
			const unsigned count = batch.count;
			if (count)
			{
				const auto *pages = batch.pages.data();
				auto process = [=](size_t i)
				{
					pages[i]->Evaluate(std::min(Width, count - unsigned(i)*Width));
				};
				const unsigned jobs = (count + Width-1) / Width;
				if (jobs < 8)
					for (unsigned i = 0; i < jobs; ++i) process(i);
				else
					GetRenderWorkers().Run(jobs, process, RenderWorkers::Task::Movement);
			}
			cursor = (cursor + 1) % Slots;
			batches[cursor].count = 0;
		}

		const Page *Lookup(unsigned hint, unsigned &age) const
		{
			const unsigned batch = (hint & ~(Planned | Local | Flight)) / Limit;
			const unsigned row = hint & SlotMask;
			if (batch >= Slots || batch == cursor || row >= batches[batch].count) return nullptr;
			age = (cursor + Horizon - batch) % Slots;
			const auto *page = batches[batch].pages[row / Width].get();
			return age < page->steps[row % Width] ? page : nullptr;
		}
	};
}
