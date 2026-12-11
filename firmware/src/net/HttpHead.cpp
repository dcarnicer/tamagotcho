// The pure part of the HTTP(S) client; see HttpHead.h.
#include "net/HttpHead.h"

namespace tgc {
namespace http {

namespace {

std::string lowered(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}

// Blanks (space, tab) around a value.
std::string trimmed(const std::string& s) {
    const size_t b = s.find_first_not_of(" \t");
    if (b == std::string::npos) return std::string();
    const size_t e = s.find_last_not_of(" \t");
    return s.substr(b, e - b + 1);
}

// Digits only, at most 2^31 - 1. No sign, no blanks inside, no overflow.
bool parseLength(const std::string& v, long* out) {
    if (v.empty() || v.size() > 10) return false;
    long n = 0;
    for (char c : v) {
        if (c < '0' || c > '9') return false;
        n = n * 10 + (c - '0');
    }
    if (n > 0x7FFFFFFFL) return false;
    *out = n;
    return true;
}

bool parsePort(const std::string& text, uint32_t* out) {
    uint32_t port = 0;
    for (char c : text) {
        if (c < '0' || c > '9') return false;
        port = port * 10 + static_cast<uint32_t>(c - '0');
        if (port > 65535) return false;
    }
    if (port == 0) return false;
    *out = port;
    return true;
}

bool parseStatusLine(const std::string& line, int* code) {
    // "HTTP/1.x NNN" and optionally " reason"; the minor version is one digit.
    if (line.size() < 12 || line.compare(0, 7, "HTTP/1.") != 0) return false;
    if (line[7] < '0' || line[7] > '9' || line[8] != ' ') return false;
    for (size_t i = 9; i < 12; ++i)
        if (line[i] < '0' || line[i] > '9') return false;
    if (line.size() > 12 && line[12] != ' ') return false;
    *code = (line[9] - '0') * 100 + (line[10] - '0') * 10 + (line[11] - '0');
    return true;
}

// Applies one header line to `h`. Only the headers the client reads are bounded
// (kMaxHeadLine) and checked (a malformed Content-Length is BadHeader); any other
// line is skipped whatever its length (GitHub sends a CSP line over 4 KB).
HeadError applyHeader(const std::string& line, Head* h) {
    const size_t colon = line.find(':');
    if (colon == std::string::npos) return HeadError::Ok;
    const std::string name = lowered(trimmed(line.substr(0, colon)));
    const bool length = name == "content-length";
    const bool location = name == "location";
    const bool coding = name == "transfer-encoding";
    if (!length && !location && !coding) return HeadError::Ok;
    if (line.size() > kMaxHeadLine) return HeadError::LineTooLong;
    const std::string value = trimmed(line.substr(colon + 1));
    if (length) return parseLength(value, &h->size) ? HeadError::Ok : HeadError::BadHeader;
    if (location)
        h->location = value;
    else
        h->transferCoded = lowered(value) != "identity";
    return HeadError::Ok;
}

}  // namespace

bool parseUrl(const std::string& s, Url* u) {
    size_t schemeLen = 0;
    if (s.compare(0, 8, "https://") == 0) {
        u->https = true;
        schemeLen = 8;
    } else if (s.compare(0, 7, "http://") == 0) {
        u->https = false;
        schemeLen = 7;
    } else {
        return false;
    }
    const size_t pathAt = s.find_first_of("/?#", schemeLen);
    const std::string authority =
        s.substr(schemeLen, pathAt == std::string::npos ? std::string::npos : pathAt - schemeLen);
    std::string target = pathAt == std::string::npos ? std::string("/") : s.substr(pathAt);
    const size_t hash = target.find('#');
    if (hash != std::string::npos) target.erase(hash);
    if (target.empty() || target[0] != '/') target = "/" + target;
    if (authority.find('@') != std::string::npos) return false;

    std::string host = authority;
    std::string portText;
    bool hasPort = false;
    if (!authority.empty() && authority[0] == '[') {
        const size_t close = authority.find(']');
        if (close == std::string::npos) return false;
        host = authority.substr(1, close - 1);
        const std::string after = authority.substr(close + 1);
        if (!after.empty()) {
            if (after[0] != ':') return false;
            portText = after.substr(1);
            hasPort = true;
        }
    } else {
        const size_t colon = authority.rfind(':');
        if (colon != std::string::npos) {
            host = authority.substr(0, colon);
            portText = authority.substr(colon + 1);
            hasPort = true;
        }
    }
    if (host.empty()) return false;
    uint32_t port = u->https ? 443 : 80;
    if (hasPort && !parsePort(portText, &port)) return false;

    u->host = host;
    u->port = static_cast<uint16_t>(port);
    u->target = target;
    u->origin = std::string(u->https ? "https://" : "http://") + authority;
    u->hostHeader = host.find(':') != std::string::npos ? "[" + host + "]" : host;
    if (port != (u->https ? 443u : 80u)) u->hostHeader += ":" + std::to_string(port);
    return true;
}

bool redirectTarget(const Url& base, const std::string& location, Url* out) {
    bool ok = false;
    if (location.compare(0, 7, "http://") == 0 || location.compare(0, 8, "https://") == 0)
        ok = parseUrl(location, out);
    else if (location.compare(0, 2, "//") == 0)
        ok = parseUrl(std::string(base.https ? "https:" : "http:") + location, out);
    else if (!location.empty() && location[0] == '/')
        ok = parseUrl(base.origin + location, out);
    if (!ok) return false;
    return out->https == base.https;
}

bool isRedirect(int code) {
    return code == 301 || code == 302 || code == 303 || code == 307 || code == 308;
}

HeadError parseHead(const std::string& text, Head* h) {
    size_t pos = 0;
    bool first = true;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        const size_t end = nl == std::string::npos ? text.size() : nl;
        std::string line = text.substr(pos, end - pos);
        pos = nl == std::string::npos ? text.size() : nl + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (first) {
            first = false;
            if (line.size() > kMaxHeadLine) return HeadError::LineTooLong;
            if (!parseStatusLine(line, &h->code)) return HeadError::BadStatusLine;
            continue;
        }
        if (line.empty()) break;  // the blank line ends the head
        const HeadError e = applyHeader(line, h);
        if (e != HeadError::Ok) return e;
    }
    return first ? HeadError::BadStatusLine : HeadError::Ok;
}

std::string buildGetRequest(const Url& u, bool http10) {
    std::string req = "GET " + u.target + " HTTP/" + (http10 ? "1.0" : "1.1") + "\r\n";
    req += "Host: " + u.hostHeader + "\r\n";
    req += "User-Agent: Tamagotcho\r\n";
    req += "Connection: close\r\n";
    if (!http10) req += "Accept-Encoding: identity\r\n";
    req += "\r\n";
    return req;
}

}  // namespace http
}  // namespace tgc
