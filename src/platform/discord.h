// Talks to the local Discord app (named pipe on Windows, unix socket elsewhere) from a background thread.
// If Discord is not running nothing happens; it keeps retrying quietly.
#pragma once
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>

#include "core/discord_rpc.h"

namespace sk {

class DiscordPresence {
public:
    DiscordPresence();
    ~DiscordPresence();
    DiscordPresence(const DiscordPresence&) = delete;
    DiscordPresence& operator=(const DiscordPresence&) = delete;

    // Application (client) ID from the Discord developer portal; empty or disabled = no presence.
    void configure(const std::string& clientId, bool enabled);
    void update(const PresenceInfo& info);  // cheap; identical updates are ignored
    bool connected() const { return connected_; }

private:
    void run();

    std::thread th_;
    std::mutex m_;
    std::condition_variable cv_;
    bool stop_ = false;
    std::string clientId_;
    bool enabled_ = false;
    PresenceInfo want_;
    bool haveWant_ = false;
    unsigned version_ = 0;
    std::atomic<bool> connected_{false};
};

}  // namespace sk
