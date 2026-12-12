#include "discord_rpc.h"

#include "json.h"

namespace sk {

std::string discordFrame(int op, const std::string& json) {
    std::string out(8, '\0');
    uint32_t o = (uint32_t)op, l = (uint32_t)json.size();
    for (int i = 0; i < 4; i++) {
        out[i] = (char)((o >> (8 * i)) & 0xff);
        out[4 + i] = (char)((l >> (8 * i)) & 0xff);
    }
    return out + json;
}

bool discordParseHeader(const uint8_t* h, int& op, int& len) {
    uint32_t o = 0, l = 0;
    for (int i = 0; i < 4; i++) {
        o |= (uint32_t)h[i] << (8 * i);
        l |= (uint32_t)h[4 + i] << (8 * i);
    }
    if (o > 10 || l > (1u << 20)) return false;
    op = (int)o;
    len = (int)l;
    return true;
}

std::string discordHandshakeJson(const std::string& clientId) {
    Json j = Json::object();
    j.set("v", 1);
    j.set("client_id", clientId);
    return j.dump();
}

std::string discordClampText(const std::string& s, size_t maxBytes) {
    std::string t = s;
    if (t.size() > maxBytes) {
        size_t cut = maxBytes;
        while (cut > 0 && ((unsigned char)t[cut] & 0xC0) == 0x80) cut--;  // never split a UTF-8 character
        t = t.substr(0, cut);
    }
    while (t.size() < 2) t += ' ';
    return t;
}

std::string discordActivityJson(const PresenceInfo& p, int pid, const std::string& nonce) {
    Json args = Json::object();
    args.set("pid", pid);
    if (!p.clear) {
        Json a = Json::object();
        if (!p.details.empty()) a.set("details", discordClampText(p.details));
        if (!p.state.empty()) a.set("state", discordClampText(p.state));
        if (p.startUnix > 0) {
            Json ts = Json::object();
            ts.set("start", (double)p.startUnix);
            a.set("timestamps", ts);
        }
        if (!p.largeText.empty()) {
            Json as = Json::object();
            as.set("large_text", discordClampText(p.largeText));
            a.set("assets", as);
        }
        if (!p.buttonLabel.empty() && !p.buttonUrl.empty()) {
            Json b = Json::object();
            b.set("label", discordClampText(p.buttonLabel, 30));
            b.set("url", p.buttonUrl);
            Json arr = Json::array();
            arr.push(b);
            a.set("buttons", arr);
        }
        args.set("activity", a);
    }
    Json root = Json::object();
    root.set("cmd", "SET_ACTIVITY");
    root.set("args", args);
    root.set("nonce", nonce);
    return root.dump();
}

}  // namespace sk
