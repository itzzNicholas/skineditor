// Discord Rich Presence: the wire format of the local IPC protocol (no sockets here, so it is testable).
#pragma once
#include <cstdint>
#include <string>

namespace sk {

struct PresenceInfo {
    std::string details;      // first line, e.g. "Editing My Skin"
    std::string state;        // second line, e.g. "128x128 | Classic arms"
    std::string largeText;    // tooltip of the big image
    std::string buttonLabel;  // optional link button
    std::string buttonUrl;
    int64_t startUnix = 0;    // when the editing started (Discord shows the elapsed time)
    bool clear = false;       // remove the presence
    bool operator==(const PresenceInfo& o) const {
        return details == o.details && state == o.state && largeText == o.largeText && buttonLabel == o.buttonLabel &&
               buttonUrl == o.buttonUrl && startUnix == o.startUnix && clear == o.clear;
    }
};

enum DiscordOp : int { kDiscordHandshake = 0, kDiscordFrame = 1, kDiscordClose = 2, kDiscordPing = 3, kDiscordPong = 4 };

// [op: int32 LE][length: int32 LE][json]
std::string discordFrame(int op, const std::string& json);
bool discordParseHeader(const uint8_t* hdr8, int& op, int& len);
std::string discordHandshakeJson(const std::string& clientId);
std::string discordActivityJson(const PresenceInfo& p, int pid, const std::string& nonce);
// Discord wants 2..128 characters per line: trims (on a UTF-8 boundary) and pads.
std::string discordClampText(const std::string& s, size_t maxBytes = 120);

}  // namespace sk
