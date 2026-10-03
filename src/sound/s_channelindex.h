#ifndef SOUND_CHANNEL_INDEX_H
#define SOUND_CHANNEL_INDEX_H

#include <unordered_map>
#include <cassert>

// A subsequence of the global newest-first channel list. unordered_map keeps
// references to its elements stable across rehashes, including our head links.
// No iterator or map reference is retained across sound-renderer calls.
template<class Key, class Channel, Channel *Channel::*Next, Channel **Channel::*Prev>
class TOrderedSoundChannels
{
public:
	Channel *First(Key key) const
	{
		auto it = Heads.find(key);
		return it == Heads.end() ? nullptr : it->second;
	}

	void Add(Key key, Channel *chan)
	{
		assert(chan->*Prev == nullptr);
		Channel **link = &Heads[key];
		// Newly allocated channels go straight to the head. Relinked channels
		// retain their original global position, even when the target has sounds.
		while (*link != nullptr && (*link)->ChannelOrder > chan->ChannelOrder)
			link = &((*link)->*Next);
		chan->*Next = *link;
		chan->*Prev = link;
		if (*link != nullptr) (*link)->*Prev = &(chan->*Next);
		*link = chan;
	}

	void Remove(Key key, Channel *chan)
	{
		if (chan->*Prev == nullptr) return;
		*(chan->*Prev) = chan->*Next;
		if (chan->*Next != nullptr) (chan->*Next)->*Prev = chan->*Prev;
		chan->*Next = nullptr;
		chan->*Prev = nullptr;
		auto it = Heads.find(key);
		assert(it != Heads.end());
		if (it->second == nullptr) Heads.erase(it);
	}

private:
	std::unordered_map<Key, Channel *> Heads;
};

#endif
