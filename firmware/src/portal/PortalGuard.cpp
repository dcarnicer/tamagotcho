// Who the Wi-Fi portal answers, and what its page may fetch; see PortalGuard.h.
#include "portal/PortalGuard.h"

#include <cstring>
#include <utility>

#include "catalog/Catalog.h"
#include "storage/DeckFiles.h"

namespace tgc {

namespace {

char lowerAscii(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

// One Host value against one allowed name: the port may only be ":80", a
// trailing '.' (a fully qualified name) is the same name, and the letters are
// compared without regard to ASCII case.
bool hostMatches(const char* host, size_t n, const char* allowed) {
    if (!allowed) return false;
    size_t colon = n;
    for (size_t i = 0; i < n; ++i) {
        if (host[i] == ':') {
            colon = i;
            break;
        }
    }
    if (colon < n) {
        if (n - colon - 1 != 2 || host[colon + 1] != '8' || host[colon + 2] != '0') return false;
        n = colon;
    }
    while (n > 0 && host[n - 1] == '.') --n;
    if (n == 0 || std::strlen(allowed) != n) return false;
    for (size_t i = 0; i < n; ++i)
        if (lowerAscii(host[i]) != lowerAscii(allowed[i])) return false;
    return true;
}

}  // namespace

bool portalHostAllowed(const char* host, const char* const* allowed, size_t count) {
    if (!host || !*host) return true;  // HTTP/1.0 without Host: curl, not a browser
    const size_t n = std::strlen(host);
    for (size_t i = 0; i < count; ++i)
        if (hostMatches(host, n, allowed[i])) return true;
    return false;
}

bool portalOriginAllowed(const char* origin, const char* referer, const char* const* allowed,
                         size_t count) {
    const char* v = (origin && *origin) ? origin : ((referer && *referer) ? referer : nullptr);
    if (!v) return true;  // neither header: curl, an old browser, or a hostile script
    if (std::strcmp(v, "null") == 0) return false;  // a sandboxed or opaque origin
    if (std::strncmp(v, "http://", 7) != 0) return false;
    const char* h = v + 7;
    size_t n = 0;
    while (h[n] && h[n] != '/' && h[n] != '?' && h[n] != '#') ++n;
    if (n == 0 || std::memchr(h, '@', n) != nullptr) return false;  // no host, or userinfo
    for (size_t i = 0; i < count; ++i)
        if (hostMatches(h, n, allowed[i])) return true;
    return false;
}

bool parsePortalUrl(const std::string& url, PortalUrl* out) {
    if (!out || !isHttpUrl(url)) return false;  // also refuses CR, LF, spaces and 0x7F
    // Plain http only (docs/decisions.md): https:// to an arbitrary LAN host is
    // untested on this flash and memory budget, and isHttpUrl() accepts both.
    if (url.compare(0, 7, "http://") != 0) return false;
    PortalUrl u;
    const std::string rest = url.substr(7);  // past "http://"
    const size_t end = rest.find_first_of("/?#");
    const std::string hostPort = end == std::string::npos ? rest : rest.substr(0, end);
    std::string path = end == std::string::npos ? std::string("/") : rest.substr(end);
    if (hostPort.empty() || hostPort.find('@') != std::string::npos) return false;
    const size_t colon = hostPort.find(':');
    if (colon == std::string::npos) {
        u.host = hostPort;
    } else {
        u.host = hostPort.substr(0, colon);
        const std::string digits = hostPort.substr(colon + 1);
        if (digits.empty() || digits.size() > 5) return false;
        unsigned port = 0;
        for (const char c : digits) {
            if (c < '0' || c > '9') return false;
            port = port * 10u + static_cast<unsigned>(c - '0');
        }
        if (port == 0 || port > 65535u) return false;
        u.port = static_cast<uint16_t>(port);
    }
    if (u.host.empty()) return false;
    const size_t cut = path.find_first_of("?#");
    if (cut != std::string::npos) path.resize(cut);
    u.path = path;
    const size_t lastSlash = path.rfind('/');
    std::string name = lastSlash == std::string::npos ? path : path.substr(lastSlash + 1);
    if (name.empty()) name = "download.tgc";
    if (name.size() < 4 || name.compare(name.size() - 4, 4, ".tgc") != 0) name += ".tgc";
    if (!deckFileNameIsSafe(name)) return false;  // hidden, "..", or not a deck name
    u.name = std::move(name);
    *out = std::move(u);
    return true;
}

}  // namespace tgc
