#pragma once
// Type-safe publish/subscribe. Main-thread only.
#include "vayu/core/Types.h"

#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace vayu {

class EventBus {
public:
    using ListenerId = u32;

    template <class E>
    ListenerId subscribe(std::function<void(const E&)> listener) {
        Channel<E>& ch = channel<E>();
        const ListenerId id = ++nextId_;
        ch.listeners.push_back({id, std::move(listener)});
        return id;
    }

    template <class E>
    void unsubscribe(ListenerId id) {
        Channel<E>& ch = channel<E>();
        for (usize i = 0; i < ch.listeners.size(); ++i) {
            if (ch.listeners[i].id == id) {
                ch.listeners.erase(ch.listeners.begin() + static_cast<std::ptrdiff_t>(i));
                return;
            }
        }
    }

    /// Delivers immediately to every current listener.
    template <class E>
    void publish(const E& event) {
        const auto snapshot = channel<E>().listeners;  // listeners may (un)subscribe while handling
        for (const auto& l : snapshot) l.fn(event);
    }

    /// Queues the event; it is delivered by the next flush().
    template <class E>
    void enqueue(E event) {
        channel<E>().queue.push_back(std::move(event));
    }

    void flush() {
        for (auto& ch : channels_) {
            if (ch) ch->flush();
        }
    }

private:
    struct ChannelBase {
        virtual ~ChannelBase() = default;
        virtual void flush() = 0;
    };

    template <class E>
    struct Channel final : ChannelBase {
        struct Listener {
            ListenerId id;
            std::function<void(const E&)> fn;
        };
        std::vector<Listener> listeners;
        std::vector<E> queue;

        void flush() override {
            std::vector<E> events;
            events.swap(queue);
            const auto snapshot = listeners;
            for (const E& e : events) {
                for (const auto& l : snapshot) l.fn(e);
            }
        }
    };

    static usize nextTypeIndex() {
        static usize counter = 0;
        return counter++;
    }

    template <class E>
    static usize typeIndex() {
        static const usize index = nextTypeIndex();
        return index;
    }

    template <class E>
    Channel<E>& channel() {
        const usize index = typeIndex<E>();
        if (index >= channels_.size()) channels_.resize(index + 1);
        if (!channels_[index]) channels_[index] = std::make_unique<Channel<E>>();
        return static_cast<Channel<E>&>(*channels_[index]);
    }

    std::vector<std::unique_ptr<ChannelBase>> channels_;
    ListenerId nextId_ = 0;
};

}  // namespace vayu
