#include "play_profile.h"
#include "actor_profile.h"
#include "m_random.h"
/*
** dthinker.cpp
** Implements the base class for almost anything in a level that might think
**
**---------------------------------------------------------------------------
** Copyright 1998-2006 Randy Heit
** All rights reserved.
**
** Redistribution and use in source and binary forms, with or without
** modification, are permitted provided that the following conditions
** are met:
**
** 1. Redistributions of source code must retain the above copyright
**    notice, this list of conditions and the following disclaimer.
** 2. Redistributions in binary form must reproduce the above copyright
**    notice, this list of conditions and the following disclaimer in the
**    documentation and/or other materials provided with the distribution.
** 3. The name of the author may not be used to endorse or promote products
**    derived from this software without specific prior written permission.
**
** THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
** IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
** OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
** IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
** INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
** NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
** DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
** THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
** (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
** THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
**---------------------------------------------------------------------------
**
*/

// [BB] network.h has to be included before stats.h under Linux.
// The reason should be investigated.
#include "network.h"

#include "dthinker.h"
#include "stats.h"
#include "p_local.h"
#include "collision_grid.h"
#include "visual_steps.h"
#include "statnums.h"
#include "i_system.h"
#include "doomerrors.h"
#include "farchive.h"
// [BB] New #includes.
#include "cl_demo.h"
#include "doomstat.h"
#include "m_argv.h"
#include "sv_commands.h"
#include <chrono>
#include <algorithm>
#include <vector>

// A local execution policy, never sent to other peers or writable from ACS.
CVAR(Bool, mt_ordered_simulation, true, CVAR_NOSETBYACS)

// Explicit opt-in benchmark only. Never changes an ordinary game session.
CVAR(Int, mt_bench_tics, 0, CVAR_NOSETBYACS)
CVAR(Int, mt_bench_warmup, 0, CVAR_NOSETBYACS)
CVAR(Bool, mt_bench_aggro, false, CVAR_NOSETBYACS)
CVAR(Bool, mt_bench_profile, false, CVAR_NOSETBYACS)
CVAR(Bool, mt_bench_verify, false, CVAR_NOSETBYACS)
static std::vector<double> BenchSamples;
static unsigned BenchMonsters, BenchTargeted;
static int BenchRemaining = 0;

static bool BeginThinkBenchmark()
{
	if (mt_bench_tics <= 0 && BenchRemaining == 0) return false;
	static bool reported = false;
	if (mt_bench_tics > 0 && !reported)
	{
		reported = true;
		Printf("MTBENCH pending enabled=%d netstate=%ld gamestate=%d\n", Args->CheckParm("-mtbench") != 0, long(NETWORK_GetState()), int(gamestate));
	}
	if (!Args->CheckParm("-mtbench") || NETWORK_InClientMode() || gamestate != GS_LEVEL)
		return false;
	if (BenchRemaining == 0 && mt_bench_tics > 0)
	{
		if (level.time < mt_bench_warmup) return false;
		AActor *target = nullptr;
		for (int i = 0; i < MAXPLAYERS; ++i)
			if (playeringame[i] && !players[i].bSpectating && players[i].mo && players[i].mo->health > 0)
			{
				target = players[i].mo;
				break;
			}
		if (mt_bench_aggro && !target) return false; // Wait for a live benchmark player.
		unsigned living = 0, activated = 0;
		if (mt_bench_aggro)
		{
			target->player->cheats |= CF_GODMODE;
			TThinkerIterator<AActor> it;
			while (AActor *actor = it.Next())
			{
				if (!(actor->flags3 & MF3_ISMONSTER) || actor->health <= 0) continue;
				++living;
				if (!actor->SeeState) continue;
				actor->flags2 &= ~MF2_DORMANT;
				actor->flags &= ~MF_AMBUSH;
				actor->target = target;
				actor->LastHeard = target;
				actor->reactiontime = 0;
				// No actions here: activation must not mutate the iterator's list.
				actor->SetState(actor->SeeState, true);
				if (NETWORK_GetState() == NETSTATE_SERVER)
					SERVERCOMMANDS_SetThingState(actor, STATE_SEE);
				++activated;
			}
		}
		BenchRemaining = std::min<int>(mt_bench_tics, 21000);
		mt_bench_tics = 0;
		for (auto &value : ActorProfile::calls) value = 0;
		for (auto &value : ActorProfile::nanos) value = 0;
		ActorProfile::hashEntries = ActorProfile::hashOverflow = ActorProfile::hashProbes = 0;
		BenchSamples.clear();
		BenchSamples.reserve(BenchRemaining);
		Printf("MTBENCH start tics=%d living=%u activated=%u missing=%u\n", BenchRemaining, living, activated, living-activated);
	}
	BenchMonsters = BenchTargeted = 0;
	return BenchRemaining > 0;
}

static void EndThinkBenchmark(double milliseconds)
{
	if (mt_bench_verify)
	{
		uint64_t hash = 14695981039346656037ull;
		auto add = [&](uint32_t value) { hash = (hash ^ value) * 1099511628211ull; };
		TThinkerIterator<AActor> it;
		unsigned actors = 0;
		while (AActor *a = it.Next())
		{
			if (!(a->flags3 & MF3_ISMONSTER)) continue;
			++actors;
			add(a->x); add(a->y); add(a->z); add(a->velx); add(a->vely); add(a->velz);
			add(a->angle); add(a->health); add(a->tics); add(a->sprite); add(a->frame);
			add(a->flags); add(a->flags2); add(a->flags3); add(a->movedir); add(a->movecount);
			add(a->target ? a->target->x : 0); add(a->target ? a->target->y : 0);
		}
		Printf("MTBENCH state remaining=%d actors=%u hash=%016llx rng=%08x\n", BenchRemaining, actors,
			(unsigned long long)hash, FRandom::StaticSumSeeds());
	}
	BenchSamples.push_back(milliseconds);
	if (BenchRemaining % 35 == 0)
		Printf("MTBENCH sample remaining=%d think_ms=%.3f monsters_ticked=%u targeted=%u\n", BenchRemaining, milliseconds, BenchMonsters, BenchTargeted);
	if (--BenchRemaining == 0)
	{
		Printf("MTBENCH profile collision_calls=%llu collision_ms=%.3f sight_calls=%llu sight_ms=%.3f hash_entries=%llu hash_overflow=%llu hash_probes=%llu\n",
			(unsigned long long)ActorProfile::calls[0], ActorProfile::nanos[0]/1e6,
			(unsigned long long)ActorProfile::calls[1], ActorProfile::nanos[1]/1e6,
			(unsigned long long)ActorProfile::hashEntries, (unsigned long long)ActorProfile::hashOverflow, (unsigned long long)ActorProfile::hashProbes);
		Printf("MTBENCH commands calls=%llu encode_ms=%.3f\n", (unsigned long long)ActorProfile::calls[2], ActorProfile::nanos[2]/1e6);
		Printf("MTBENCH spatial checked_links=%llu reference_ms=%.3f\n", (unsigned long long)ActorProfile::calls[3], ActorProfile::nanos[3]/1e6);
		double total = 0;
		for (double sample : BenchSamples) total += sample;
		std::sort(BenchSamples.begin(), BenchSamples.end());
		Printf("MTBENCH done samples=%u mean_ms=%.3f p95_ms=%.3f max_ms=%.3f\n", unsigned(BenchSamples.size()), total/BenchSamples.size(), BenchSamples[BenchSamples.size()*95/100], BenchSamples.back());
	}
}


static cycle_t ThinkCycles;

IMPLEMENT_CLASS (DThinker)

DThinker *NextToThink;
static DThinker *NextToPrefetch;

// Non-owning, in thinker iteration order. Only used on the simulation thread
// between RunThinkers and P_RunEffects. Bound the work done on every unlink.
static constexpr unsigned MaxEffectActors = 64;
static TArray<AActor *> EffectActors;
static int LastEffectStat;
static bool EffectScanRequired = true;

void DThinker::RequireEffectScan()
{
	EffectScanRequired = true;
}

const TArray<AActor *> *DThinker::GetEffectActors()
{
	if (EffectScanRequired) return nullptr;
	// Special processing between the two passes can spawn more thinkers.
	for (int stat = STAT_FIRST_THINKING; stat <= MAX_STATNUM; ++stat)
		if (FreshThinkers[stat].GetHead()) return nullptr;
	return &EffectActors;
}

// ACS ThingCount reads all eligibility fields on every call. Only cache
// exact class membership on the simulation thread. The result is a count,
// so the order of fresh vs regular matches within this snapshot is immaterial.
struct FActorMatches
{
	const PClass *type = nullptr;
	std::vector<AActor *> actors;
};
static FActorMatches ActorMatches[64];
static bool HaveActorMatches;

// Repeated ACS counts during mass deaths often look for a class that isn't
// present. Keep only the prefix known to contain no matches for the most
// recent class. Fresh thinkers are appended, so the suffix stays live.
static const PClass *FreshCheckType;
static DThinker *CheckedThrough[MAX_STATNUM + 1];

static FActorMatches &MatchesFor(const PClass *type)
{
	return ActorMatches[unsigned(type->TypeName.GetIndex()) % countof(ActorMatches)];
}

static void ClearActorMatches()
{
	FreshCheckType = nullptr;
	for (auto &entry : ActorMatches)
	{
		entry.type = nullptr;
		entry.actors.clear();
	}
	HaveActorMatches = false;
}

void DThinker::CollectExactActors(const PClass *type, TArray<AActor *> &out)
{
	assert(type && type->IsDescendantOf(RUNTIME_CLASS(AActor)));
	auto &entry = MatchesFor(type);
	if (entry.type != type)
	{
		entry.type = nullptr;
		entry.actors.clear();
		for (int stat = STAT_FIRST_THINKING; stat <= MAX_STATNUM; ++stat)
		{
			auto &list = Thinkers[stat];
			for (auto *it = list.GetHead(); it && it != list.Sentinel; it = it->NextThinker)
				if (it->IsA(type)) entry.actors.push_back(static_cast<AActor *>(it));
		}
		entry.type = type;
		HaveActorMatches = true;
	}
	for (auto *actor : entry.actors) out.Push(actor);
	// Construction links thinkers before their final class is known. Inspect
	// them here, at query time. Never skip a match, even if currently dead.
	if (FreshCheckType != type)
	{
		for (auto &cursor : CheckedThrough) cursor = nullptr;
		FreshCheckType = type;
	}
	for (int stat = STAT_FIRST_THINKING; stat <= MAX_STATNUM; ++stat)
	{
		auto &list = FreshThinkers[stat];
		auto &cursor = CheckedThrough[stat];
		auto *it = cursor ? cursor->NextThinker : list.GetHead();
		bool found = false;
		for (; it && it != list.Sentinel; it = it->NextThinker)
		{
			if (it->IsA(type))
			{
				found = true;
				out.Push(static_cast<AActor *>(it));
			}
			else if (!found)
				cursor = it;
		}
	}
}

// The normal thinker lists contain fully constructed objects. Cache only
// destination membership and order, never mutable sector or tag information.
static std::vector<AActor *> TeleportDests[MAX_STATNUM+1];
static const PClass *TeleportDestType;

void DThinker::CollectTeleportDests(TArray<AActor *> &out)
{
	const PClass *type = PClass::FindClass(NAME_TeleportDest);
	if (!type) return;
	if (TeleportDestType != type)
	{
		for (int stat = STAT_FIRST_THINKING; stat <= MAX_STATNUM; ++stat)
		{
			auto &dests = TeleportDests[stat];
			dests.clear();
			auto &list = Thinkers[stat];
			for (DThinker *it = list.GetHead(); it && it != list.Sentinel; it = it->NextThinker)
				if (it->IsKindOf(type)) dests.push_back(static_cast<AActor *>(it));
		}
		TeleportDestType = type;
	}
	for (int stat = STAT_FIRST_THINKING; stat <= MAX_STATNUM; ++stat)
	{
		for (auto *dest : TeleportDests[stat])
			out.Push(dest);
		// New thinkers join their fresh list from the base constructor.
		// Their runtime class is resolved only after construction.
		auto &list = FreshThinkers[stat];
		for (DThinker *it = list.GetHead(); it && it != list.Sentinel; it = it->NextThinker)
			if (it->IsKindOf(type)) out.Push(static_cast<AActor *>(it));
	}
}

FThinkerList DThinker::Thinkers[MAX_STATNUM+2];
FThinkerList DThinker::FreshThinkers[MAX_STATNUM+1];
bool DThinker::bSerialOverride = false;

void FThinkerList::AddTail(DThinker *thinker)
{
	assert(thinker->PrevThinker == NULL && thinker->NextThinker == NULL);
	assert(!(thinker->ObjectFlags & OF_EuthanizeMe));
	if (Sentinel == NULL)
	{
		Sentinel = new DThinker(DThinker::NO_LINK);
		Sentinel->ObjectFlags |= OF_Sentinel;
		Sentinel->NextThinker = Sentinel;
		Sentinel->PrevThinker = Sentinel;
		GC::WriteBarrier(Sentinel);
	}
	DThinker *tail = Sentinel->PrevThinker;
	assert(tail->NextThinker == Sentinel);
	thinker->PrevThinker = tail;
	thinker->NextThinker = Sentinel;
	tail->NextThinker = thinker;
	Sentinel->PrevThinker = thinker;
	GC::WriteBarrier(thinker, tail);
	GC::WriteBarrier(thinker, Sentinel);
	GC::WriteBarrier(tail, thinker);
	GC::WriteBarrier(Sentinel, thinker);
}

DThinker *FThinkerList::GetHead() const
{
	if (Sentinel == NULL || Sentinel->NextThinker == Sentinel)
	{
		return NULL;
	}
	assert(Sentinel->NextThinker->PrevThinker == Sentinel);
	return Sentinel->NextThinker;
}

DThinker *FThinkerList::GetTail() const
{
	if (Sentinel == NULL || Sentinel->PrevThinker == Sentinel)
	{
		return NULL;
	}
	return Sentinel->PrevThinker;
}

bool FThinkerList::IsEmpty() const
{
	return Sentinel == NULL || Sentinel->NextThinker == NULL;
}

void DThinker::SaveList(FArchive &arc, DThinker *node)
{
	if (node != NULL)
	{
		while (!(node->ObjectFlags & OF_Sentinel))
		{
			assert(node->NextThinker != NULL && !(node->NextThinker->ObjectFlags & OF_EuthanizeMe));
			arc << node;
			node = node->NextThinker;
		}
	}
}

void DThinker::SerializeAll(FArchive &arc, bool hubLoad)
{
	DThinker *thinker;
	BYTE stat;
	int statcount;
	int i;

	// Save lists of thinkers, but not by storing the first one and letting
	// the archiver catch the rest. (Which leads to buttloads of recursion
	// and makes the file larger.) Instead, we explicitly save each thinker
	// in sequence. When restoring an archive, we also have to maintain
	// the thinker lists here instead of relying on the archiver to do it
	// for us.

	if (arc.IsStoring())
	{
		for (statcount = i = 0; i <= MAX_STATNUM; i++)
		{
			statcount += (!Thinkers[i].IsEmpty() || !FreshThinkers[i].IsEmpty());
		}
		arc << statcount;
		for (i = 0; i <= MAX_STATNUM; i++)
		{
			if (!Thinkers[i].IsEmpty() || !FreshThinkers[i].IsEmpty())
			{
				stat = i;
				arc << stat;
				SaveList(arc, Thinkers[i].GetHead());
				SaveList(arc, FreshThinkers[i].GetHead());
				thinker = NULL;
				arc << thinker;		// Save a final NULL for this list
			}
		}
	}
	else
	{
		if (hubLoad)
			DestroyMostThinkers();
		else
			DestroyAllThinkers();

		// Prevent the constructor from inserting thinkers into a list.
		bSerialOverride = true;

		try
		{
			arc << statcount;
			while (statcount > 0)
			{
				arc << stat << thinker;
				while (thinker != NULL)
				{
					// This may be a player stored in their ancillary list. Remove
					// them first before inserting them into the new list.
					if (thinker->NextThinker != NULL)
					{
						thinker->Remove();
					}
					// Thinkers with the OF_JustSpawned flag set go in the FreshThinkers
					// list. Anything else goes in the regular Thinkers list.
					if (thinker->ObjectFlags & OF_EuthanizeMe)
					{
						// This thinker was destroyed during the loading process. Do
						// not link it in to any list.
					}
					else if (thinker->ObjectFlags & OF_JustSpawned)
					{
						FreshThinkers[stat].AddTail(thinker);
					}
					else
					{
						Thinkers[stat].AddTail(thinker);
						if (HaveActorMatches) ClearActorMatches();
						TeleportDestType = nullptr;
					}
					RequireEffectScan();
					arc << thinker;
				}
				statcount--;
			}
		}
		catch (class CDoomError &)
		{
			bSerialOverride = false;
			DestroyAllThinkers();
			throw;
		}
		bSerialOverride = false;
	}
}

DThinker::DThinker (int statnum) throw()
{
	NextThinker = NULL;
	PrevThinker = NULL;
	if (bSerialOverride)
	{ // The serializer will insert us into the right list
		return;
	}

	ObjectFlags |= OF_JustSpawned;
	if ((unsigned)statnum > MAX_STATNUM)
	{
		statnum = MAX_STATNUM;
	}
	FreshThinkers[statnum].AddTail (this);
}

DThinker::DThinker(no_link_type foo) throw()
{
	foo;	// Avoid unused argument warnings.
}

DThinker::~DThinker ()
{
	assert(NextThinker == NULL && PrevThinker == NULL);
}

void DThinker::Destroy ()
{
	assert((NextThinker != NULL && PrevThinker != NULL) ||
		   (NextThinker == NULL && PrevThinker == NULL));
	if (NextThinker != NULL)
	{
		Remove();
	}
	Super::Destroy();
}

void DThinker::Remove()
{
	// Invalidate before destruction or a move, even if the effect was cleared.
	if (!EffectScanRequired)
	{
		for (unsigned i = 0; i < EffectActors.Size(); ++i)
			if (EffectActors[i] == this)
			{
				EffectActors[i] = nullptr;
				break;
			}
	}

	// A removed endpoint must never survive a promotion, stat change or GC.
	if (FreshCheckType)
	{
		for (auto &cursor : CheckedThrough)
			if (cursor == this)
			{
				cursor = (PrevThinker->ObjectFlags & OF_Sentinel) ? nullptr : PrevThinker;
				break;
			}
	}

	// Removal also precedes a promotion from the fresh list or a stat change.
	if (HaveActorMatches)
	{
		const PClass *type = PeekClass();
		auto &entry = MatchesFor(type);
		if (entry.type == type) entry.type = nullptr;
	}
	if (TeleportDestType && IsKindOf(TeleportDestType))
		TeleportDestType = nullptr;
	if (this == NextToPrefetch)
		NextToPrefetch = NextThinker;
	if (this == NextToThink)
	{
		NextToThink = NextThinker;
	}
	DThinker *prev = PrevThinker;
	DThinker *next = NextThinker;
	assert(prev != NULL && next != NULL);
	assert((ObjectFlags & OF_Sentinel) || (prev != this && next != this));
	assert(prev->NextThinker == this);
	assert(next->PrevThinker == this);
	prev->NextThinker = next;
	next->PrevThinker = prev;
	GC::WriteBarrier(prev, next);
	GC::WriteBarrier(next, prev);
	NextThinker = NULL;
	PrevThinker = NULL;
}

void DThinker::PostBeginPlay ()
{
}

DThinker *DThinker::FirstThinker (int statnum)
{
	DThinker *node;

	if ((unsigned)statnum > MAX_STATNUM)
	{
		statnum = MAX_STATNUM;
	}
	node = Thinkers[statnum].GetHead();
	if (node == NULL)
	{
		node = FreshThinkers[statnum].GetHead();
		if (node == NULL)
		{
			return NULL;
		}
	}
	return node;
}

void DThinker::ChangeStatNum (int statnum)
{
	FThinkerList *list;

	// This thinker should already be in a list; verify that.
	assert(NextThinker != NULL && PrevThinker != NULL);

	if ((unsigned)statnum > MAX_STATNUM)
	{
		statnum = MAX_STATNUM;
	}
	Remove();
	if ((ObjectFlags & OF_JustSpawned) && statnum >= STAT_FIRST_THINKING)
	{
		list = &FreshThinkers[statnum];
	}
	else
	{
		list = &Thinkers[statnum];
	}
	list->AddTail(this);
	if (list == &Thinkers[statnum] && statnum >= STAT_FIRST_THINKING)
		RequireEffectScan();
}

// Mark the first thinker of each list
void DThinker::MarkRoots()
{
	for (int i = 0; i <= MAX_STATNUM; ++i)
	{
		GC::Mark(Thinkers[i].Sentinel);
		GC::Mark(FreshThinkers[i].Sentinel);
	}
	GC::Mark(Thinkers[MAX_STATNUM+1].Sentinel);
}

// Destroy every thinker
void DThinker::DestroyAllThinkers ()
{
	RequireEffectScan();
	ClearActorMatches();
	TeleportDestType = nullptr;
	int i;

	for (i = 0; i <= MAX_STATNUM; i++)
	{
		if (i != STAT_TRAVELLING)
		{
			DestroyThinkersInList (Thinkers[i]);
			DestroyThinkersInList (FreshThinkers[i]);
		}
	}
	DestroyThinkersInList (Thinkers[MAX_STATNUM+1]);
	GC::FullGC();
}

// Destroy all thinkers except for player-controlled actors
// Players are simply removed from the list of thinkers and
// will be added back after serialization is complete.
void DThinker::DestroyMostThinkers ()
{
	RequireEffectScan();
	ClearActorMatches();
	TeleportDestType = nullptr;
	int i;

	for (i = 0; i <= MAX_STATNUM; i++)
	{
		if (i != STAT_TRAVELLING)
		{
			DestroyMostThinkersInList (Thinkers[i], i);
			DestroyMostThinkersInList (FreshThinkers[i], i);
		}
	}
	GC::FullGC();
}

void DThinker::DestroyThinkersInList (FThinkerList &list)
{
	if (list.Sentinel != NULL)
	{
		for (DThinker *node = list.Sentinel->NextThinker; node != list.Sentinel; node = list.Sentinel->NextThinker)
		{
			assert(node != NULL);
			node->Destroy();
		}
		list.Sentinel->Destroy();
		list.Sentinel = NULL;
	}
}

void DThinker::DestroyMostThinkersInList (FThinkerList &list, int stat)
{
	if (stat != STAT_PLAYER)
	{
		DestroyThinkersInList (list);
	}
	else if (list.Sentinel != NULL)
	{ // If it's a voodoo doll, destroy it. Otherwise, simply remove
	  // it from the list. G_FinishTravel() will find it later from
	  // a players[].mo link and destroy it then, after copying various
	  // information to a new player.
		for (DThinker *probe = list.Sentinel->NextThinker; probe != list.Sentinel; probe = list.Sentinel->NextThinker)
		{
			if (!probe->IsKindOf(RUNTIME_CLASS(APlayerPawn)) ||		// <- should not happen
				static_cast<AActor *>(probe)->player == NULL ||
				static_cast<AActor *>(probe)->player->mo != probe)
			{
				probe->Destroy();
			}
			else
			{
				probe->Remove();
				// Technically, this doesn't need to be in any list now, since
				// it's only going to be found later and destroyed before ever
				// needing to tick again, but by moving it to a separate list,
				// I can keep my debug assertions that all thinkers are either
				// euthanizing or in a list.
				Thinkers[MAX_STATNUM+1].AddTail(probe);
			}
		}
	}
}

void DThinker::RunThinkers ()
{
	PlayProfile::Scope profileThinkers(PlayProfile::Thinkers);
	int i, count;
	const bool benchmark = BeginThinkBenchmark();
	ActorProfile::enabled = benchmark && mt_bench_profile;
	const auto started = benchmark ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};

	ThinkCycles.Reset();

	ThinkCycles.Clock();
	P_PrepareMoves();
	P_PrepareVisualSteps();
	P_PrepareFlight(mt_ordered_simulation);

	FreshCheckType = nullptr;
	EffectActors.Clear();
	LastEffectStat = STAT_FIRST_THINKING;
	EffectScanRequired = NETWORK_GetState() == NETSTATE_SERVER;

	// Tick every thinker left from last time
	for (i = STAT_FIRST_THINKING; i <= MAX_STATNUM; ++i)
	{
		TickThinkers (&Thinkers[i], NULL);
	}

	// Keep ticking the fresh thinkers until there are no new ones.
	do
	{
		count = 0;
		for (i = STAT_FIRST_THINKING; i <= MAX_STATNUM; ++i)
		{
			count += TickThinkers (&FreshThinkers[i], &Thinkers[i]);
		}
	} while (count != 0);
	FreshCheckType = nullptr;

	ThinkCycles.Unclock();
	ActorProfile::enabled = false;
	if (benchmark) EndThinkBenchmark(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now()-started).count());
}

int DThinker::TickThinkers (FThinkerList *list, FThinkerList *dest)
{
	int count = 0;
	DThinker *node = list->GetHead();

	if (node == NULL)
	{
		return 0;
	}

#if defined(__clang__) || defined(__GNUC__)
	// Keep a second, non-owning cursor a few actors ahead of the ticker.
	// Remove advances it before unlinking. Never tick from this cursor.
	auto warm = [&]()
	{
		DThinker *future = NextToPrefetch;
		NextToPrefetch = future->NextThinker;
		__builtin_prefetch(NextToPrefetch);
		if (future->IsKindOf(RUNTIME_CLASS(AActor)))
		{
			auto *a = static_cast<AActor *>(future);
			// Warm movement and state data without reading through actor pointers.
			__builtin_prefetch(&a->x);
			__builtin_prefetch(&a->effects);
			__builtin_prefetch(&a->floorz);
			__builtin_prefetch(&a->velx);
			__builtin_prefetch(&a->waterlevel);
			__builtin_prefetch(&a->flags6);
			__builtin_prefetch(&a->flags);
			__builtin_prefetch(&a->player);
			__builtin_prefetch(&a->Inventory);
			__builtin_prefetch(&a->PrevX);
		}
	};
	NextToPrefetch = node;
	for (int i = 0; i < 8 && NextToPrefetch != list->Sentinel; ++i)
		warm();
#endif
	while (node != list->Sentinel)
	{
#if defined(__clang__) || defined(__GNUC__)
		if (NextToPrefetch != list->Sentinel)
			warm();
#endif
		++count;
		NextToThink = node->NextThinker;
#if defined(__clang__) || defined(__GNUC__)
		// The earlier pass warms actor fields. Once they are available,
		// request the next actor's linked data without following any links.
		if (NextToThink != list->Sentinel && NextToThink->IsKindOf(RUNTIME_CLASS(AActor)))
		{
			auto *next = static_cast<AActor *>(NextToThink);
			__builtin_prefetch(next->touching_sectorlist);
			__builtin_prefetch(next->BlockNode);
			__builtin_prefetch(next->Sector);
			__builtin_prefetch(next->state);
		}
#endif
		if (dest != NULL)
		{
			if (!(node->ObjectFlags & OF_JustSpawned))
				I_Error("There is a thinker in the fresh list that has already ticked.\n");
			node->Remove();
			dest->AddTail(node);
		}

		// Capture after promotion, before callbacks can move or destroy the actor.
		// Fresh passes can revisit earlier stats. Fall back to the iterator if
		// that would change particle order, or if effects are dense.
		if (!EffectScanRequired && node->IsKindOf(RUNTIME_CLASS(AActor)) &&
			static_cast<AActor *>(node)->effects)
		{
			const int stat = int((dest ? dest : list) - Thinkers);
			if (stat < LastEffectStat || EffectActors.Size() == MaxEffectActors)
				RequireEffectScan();
			else
			{
				EffectActors.Push(static_cast<AActor *>(node));
				LastEffectStat = stat;
			}
		}

		// Leave OF_JustSpawned set until after Tick() so the ticker can check it.
		if (node->ObjectFlags & OF_JustSpawned)
			node->PostBeginPlay();

		if (!(node->ObjectFlags & OF_EuthanizeMe))
		{ // Only tick thinkers not scheduled for destruction
			// [BC] Don't tick the consoleplayer's actor in client
			// mode, because that's done in the main prediction function
			if (!NETWORK_InClientMode() || node != players[consoleplayer].mo)
			{
				if (BenchRemaining > 0 && node->IsKindOf(RUNTIME_CLASS(AActor)))
				{
					AActor *actor = static_cast<AActor *>(node);
					if ((actor->flags3 & MF3_ISMONSTER) && actor->health > 0)
					{
						++BenchMonsters;
						if (actor->target && actor->target->health > 0) ++BenchTargeted;
					}
				}
				PlayProfile::Scope profileClass(PlayProfile::ThinkerClass, true);
				if (profileClass) profileClass.Label(node->GetClass()->TypeName.GetChars());
				node->Tick();
			}
			node->ObjectFlags &= ~OF_JustSpawned;
			GC::CheckGC();
		}
		node = NextToThink;
	}
	NextToPrefetch = nullptr;
	return count;
}

void DThinker::Tick ()
{
}

size_t DThinker::PropagateMark()
{
	assert(NextThinker != NULL && !(NextThinker->ObjectFlags & OF_EuthanizeMe));
	assert(PrevThinker != NULL && !(PrevThinker->ObjectFlags & OF_EuthanizeMe));
	GC::Mark(NextThinker);
	GC::Mark(PrevThinker);
	return Super::PropagateMark();
}

FThinkerIterator::FThinkerIterator (const PClass *type, int statnum)
{
	if ((unsigned)statnum > MAX_STATNUM)
	{
		m_Stat = STAT_FIRST_THINKING;
		m_SearchStats = true;
	}
	else
	{
		m_Stat = statnum;
		m_SearchStats = false;
	}
	m_ParentType = type;
	m_CurrThinker = DThinker::Thinkers[m_Stat].GetHead();
	m_SearchingFresh = false;
}

FThinkerIterator::FThinkerIterator (const PClass *type, int statnum, DThinker *prev)
{
	if ((unsigned)statnum > MAX_STATNUM)
	{
		m_Stat = STAT_FIRST_THINKING;
		m_SearchStats = true;
	}
	else
	{
		m_Stat = statnum;
		m_SearchStats = false;
	}
	m_ParentType = type;
	if (prev == NULL || (prev->NextThinker->ObjectFlags & OF_Sentinel))
	{
		Reinit();
	}
	else
	{
		m_CurrThinker = prev->NextThinker;
		m_SearchingFresh = false;
	}
}

void FThinkerIterator::Reinit ()
{
	m_CurrThinker = DThinker::Thinkers[m_Stat].GetHead();
	m_SearchingFresh = false;
}

DThinker *FThinkerIterator::Next ()
{
	if (m_ParentType == NULL)
	{
		return NULL;
	}
	do
	{
		do
		{
			if (m_CurrThinker != NULL)
			{
				while (!(m_CurrThinker->ObjectFlags & OF_Sentinel))
				{
					DThinker *thinker = m_CurrThinker;
					m_CurrThinker = thinker->NextThinker;
					if (thinker->IsKindOf(m_ParentType))
					{
						return thinker;
					}
				}
			}
			if ((m_SearchingFresh = !m_SearchingFresh))
			{
				m_CurrThinker = DThinker::FreshThinkers[m_Stat].GetHead();
			}
		} while (m_SearchingFresh);
		if (m_SearchStats)
		{
			m_Stat++;
			if (m_Stat > MAX_STATNUM)
			{
				m_Stat = STAT_FIRST_THINKING;
			}
		}
		m_CurrThinker = DThinker::Thinkers[m_Stat].GetHead();
		m_SearchingFresh = false;
	} while (m_SearchStats && m_Stat != STAT_FIRST_THINKING);
	return NULL;
}

ADD_STAT (think)
{
	FString out;
	out.Format ("Think time = %04.1f ms", ThinkCycles.TimeMS());
	return out;
}
