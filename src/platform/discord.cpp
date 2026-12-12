#include "discord.h"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
#endif

namespace sk {

namespace {

using Clock = std::chrono::steady_clock;

// One connection to the Discord IPC endpoint.
class Pipe {
public:
    ~Pipe() { close(); }
    bool isOpen() const {
#ifdef _WIN32
        return h_ != INVALID_HANDLE_VALUE;
#else
        return fd_ >= 0;
#endif
    }

    bool open() {
        close();
#ifdef _WIN32
        for (int i = 0; i < 10; i++) {
            std::string name = "\\\\?\\pipe\\discord-ipc-" + std::to_string(i);
            HANDLE h = CreateFileA(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            if (h != INVALID_HANDLE_VALUE) {
                h_ = h;
                return true;
            }
        }
        return false;
#else
        std::vector<std::string> bases;
        for (const char* v : {"XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP"})
            if (const char* e = std::getenv(v)) bases.push_back(e);
        bases.push_back("/tmp");
        const char* subs[] = {"", "/snap.discord", "/app/com.discordapp.Discord", "/app/com.discordapp.DiscordCanary"};
        for (const std::string& b : bases)
            for (const char* sub : subs)
                for (int i = 0; i < 10; i++) {
                    std::string path = b + sub + "/discord-ipc-" + std::to_string(i);
                    sockaddr_un addr;
                    std::memset(&addr, 0, sizeof addr);
                    addr.sun_family = AF_UNIX;
                    if (path.size() >= sizeof addr.sun_path) continue;
                    std::memcpy(addr.sun_path, path.c_str(), path.size() + 1);
                    int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
                    if (fd < 0) continue;
                    if (::connect(fd, (sockaddr*)&addr, sizeof addr) == 0) {
                        fd_ = fd;
                        return true;
                    }
                    ::close(fd);
                }
        return false;
#endif
    }

    void close() {
#ifdef _WIN32
        if (h_ != INVALID_HANDLE_VALUE) CloseHandle(h_);
        h_ = INVALID_HANDLE_VALUE;
#else
        if (fd_ >= 0) ::close(fd_);
        fd_ = -1;
#endif
    }

    bool writeAll(const std::string& data) {
#ifdef _WIN32
        DWORD done = 0;
        return WriteFile(h_, data.data(), (DWORD)data.size(), &done, nullptr) && done == data.size();
#else
        size_t off = 0;
        while (off < data.size()) {
            ssize_t n = ::send(fd_, data.data() + off, data.size() - off, MSG_NOSIGNAL);
            if (n <= 0) return false;
            off += (size_t)n;
        }
        return true;
#endif
    }

    // Reads exactly n bytes, waiting up to timeoutMs for the first one. Returns 1 ok, 0 nothing yet, -1 broken.
    int readExact(uint8_t* buf, size_t n, int timeoutMs) {
        size_t got = 0;
        auto until = Clock::now() + std::chrono::milliseconds(std::max(timeoutMs, 1));
        while (got < n) {
#ifdef _WIN32
            DWORD avail = 0;
            if (!PeekNamedPipe(h_, nullptr, 0, nullptr, &avail, nullptr)) return -1;
            if (avail == 0) {
                if (Clock::now() >= until) return got == 0 ? 0 : -1;
                Sleep(10);
                continue;
            }
            DWORD r = 0;
            if (!ReadFile(h_, buf + got, (DWORD)std::min<size_t>(avail, n - got), &r, nullptr) || r == 0) return -1;
            got += r;
#else
            int left = (int)std::chrono::duration_cast<std::chrono::milliseconds>(until - Clock::now()).count();
            pollfd p{fd_, POLLIN, 0};
            int pr = ::poll(&p, 1, std::max(left, 0));
            if (pr < 0) return -1;
            if (pr == 0) return got == 0 ? 0 : -1;
            ssize_t r = ::recv(fd_, buf + got, n - got, 0);
            if (r <= 0) return -1;
            got += (size_t)r;
#endif
        }
        return 1;
    }

    // Reads one frame. 1 = got one, 0 = nothing within the timeout, -1 = connection lost.
    int readFrame(int& op, std::string& json, int timeoutMs) {
        uint8_t hdr[8];
        int r = readExact(hdr, 8, timeoutMs);
        if (r <= 0) return r;
        int len = 0;
        if (!discordParseHeader(hdr, op, len)) return -1;
        json.assign((size_t)len, '\0');
        if (len > 0 && readExact((uint8_t*)&json[0], (size_t)len, 1000) != 1) return -1;
        return 1;
    }

private:
#ifdef _WIN32
    HANDLE h_ = INVALID_HANDLE_VALUE;
#else
    int fd_ = -1;
#endif
};

int currentPid() {
#ifdef _WIN32
    return (int)GetCurrentProcessId();
#else
    return (int)getpid();
#endif
}

}  // namespace

DiscordPresence::DiscordPresence() {
#ifndef _WIN32
    signal(SIGPIPE, SIG_IGN);
#endif
    th_ = std::thread([this] { run(); });
}

DiscordPresence::~DiscordPresence() {
    {
        std::lock_guard<std::mutex> lk(m_);
        stop_ = true;
    }
    cv_.notify_all();
    if (th_.joinable()) th_.join();
}

void DiscordPresence::configure(const std::string& clientId, bool enabled) {
    std::lock_guard<std::mutex> lk(m_);
    if (clientId_ == clientId && enabled_ == enabled) return;
    clientId_ = clientId;
    enabled_ = enabled;
    version_++;
    cv_.notify_all();
}

void DiscordPresence::update(const PresenceInfo& info) {
    std::lock_guard<std::mutex> lk(m_);
    if (haveWant_ && want_ == info) return;
    want_ = info;
    haveWant_ = true;
    version_++;
    cv_.notify_all();
}

void DiscordPresence::run() {
    Pipe pipe;
    std::string connectedId;      // client id of the open connection
    unsigned sentVersion = 0;
    int nonce = 0;
    auto nextTry = Clock::now();
    auto lastSend = Clock::now() - std::chrono::seconds(60);

    auto send = [&](const PresenceInfo& info) {
        PresenceInfo p = info;
        return pipe.writeAll(discordFrame(kDiscordFrame, discordActivityJson(p, currentPid(), std::to_string(++nonce))));
    };

    for (;;) {
        std::string id;
        bool enabled;
        PresenceInfo want;
        bool haveWant;
        unsigned version;
        {
            std::unique_lock<std::mutex> lk(m_);
            cv_.wait_for(lk, std::chrono::milliseconds(700), [&] { return stop_; });
            if (stop_) break;
            id = clientId_;
            enabled = enabled_;
            want = want_;
            haveWant = haveWant_;
            version = version_;
        }
        const bool wanted = enabled && !id.empty();
        if (pipe.isOpen() && (!wanted || id != connectedId)) {
            PresenceInfo c;
            c.clear = true;
            send(c);
            pipe.close();
            connected_ = false;
        }
        if (!wanted) continue;
        if (!pipe.isOpen()) {
            if (Clock::now() < nextTry) continue;
            nextTry = Clock::now() + std::chrono::seconds(15);
            if (!pipe.open()) continue;
            bool ok = pipe.writeAll(discordFrame(kDiscordHandshake, discordHandshakeJson(id)));
            int op = 0;
            std::string js;
            // the answer to the handshake is a READY event (or a CLOSE frame if the id is not valid)
            if (ok) {
                auto end = Clock::now() + std::chrono::seconds(3);
                ok = false;
                while (Clock::now() < end) {
                    int r = pipe.readFrame(op, js, 500);
                    if (r < 0) break;
                    if (r == 1) {
                        ok = op == kDiscordFrame;
                        break;
                    }
                }
            }
            if (!ok) {
                pipe.close();
                continue;
            }
            connectedId = id;
            connected_ = true;
            sentVersion = 0;
        }
        // answer pings, notice a closed connection
        for (int guard = 0; guard < 8; guard++) {
            int op = 0;
            std::string js;
            int r = pipe.readFrame(op, js, 0);
            if (r == 0) break;
            if (r < 0 || op == kDiscordClose) {
                pipe.close();
                connected_ = false;
                break;
            }
            if (op == kDiscordPing) pipe.writeAll(discordFrame(kDiscordPong, js));
        }
        if (!pipe.isOpen()) continue;
        if (haveWant && version != sentVersion && Clock::now() - lastSend >= std::chrono::seconds(4)) {
            if (send(want)) {
                sentVersion = version;
                lastSend = Clock::now();
            } else {
                pipe.close();
                connected_ = false;
            }
        }
    }
    if (pipe.isOpen()) {
        PresenceInfo c;
        c.clear = true;
        send(c);
    }
    connected_ = false;
}

}  // namespace sk
