#pragma once
// The pure part of the HTTP(S) client (platform/NetFetch.cpp does the sockets):
// the URL and its redirect targets, the response head's status and header lines,
// and the request text. Pure C++, no Arduino: unit tested natively in test/test_net.
//
// The client only speaks HTTP/1.x GET with a close-delimited or Content-Length
// body. Anything it cannot read (a chunked body, a relative redirect, a line it
// needs over kMaxHeadLine) is refused here, not guessed at.
#include <cstddef>
#include <cstdint>
#include <string>

namespace tgc {
namespace http {

// The status line and the headers the client reads (Content-Length, Location,
// Transfer-Encoding) are bounded by kMaxHeadLine; any other header line is
// skipped whatever its length, bounded only by the whole head. Measured on
// GitHub's release redirect (2026-12-11): a 4,204-byte Content-Security-Policy
// line, a 920-byte signed Location, 5,738 bytes in all.
constexpr size_t kMaxHeadLine = 4 * 1024;    // a line the client reads
constexpr size_t kMaxHeadBytes = 16 * 1024;  // the whole response head

// A parsed http:// or https:// URL.
struct Url {
    bool https = false;
    std::string host;        // without the brackets of an IPv6 literal
    uint16_t port = 80;
    std::string target;      // path and query, from '/' (a fragment is dropped)
    std::string origin;      // "scheme://authority" as written, the base of "/..." redirects
    std::string hostHeader;  // the Host header: brackets for IPv6, the port when not the default
};

// Parses a whole http:// or https:// URL. No user information ('@' refused), a
// port 1..65535 when given, a non-empty host. False for anything else.
bool parseUrl(const std::string& s, Url* u);

// Where a redirect's Location leads from `base`: an absolute http(s) URL, a
// "//host/path" one (the base's scheme), or an absolute path ("/x", the base's
// origin). A relative path ("x", "../x") is refused: nothing the client talks to
// sends one, and resolving it would mean normalising dot segments. A target on
// the other scheme is refused too (an https request never leaves TLS, an http one
// never enters it).
bool redirectTarget(const Url& base, const std::string& location, Url* out);

// The status codes the client follows: 301, 302, 303, 307, 308. (300 has no
// single target; 304 has no body to follow to.)
bool isRedirect(int code);

// What the response head says that the body reader needs.
struct Head {
    int code = 0;
    long size = -1;              // Content-Length, -1 when none
    std::string location;        // Location, as sent
    bool transferCoded = false;  // a Transfer-Encoding other than identity: not read
};

enum class HeadError : uint8_t {
    Ok,
    BadStatusLine,  // not "HTTP/1.x NNN" (the reason phrase is optional)
    BadHeader,      // a Content-Length that is not a plain number up to 2^31 - 1
    LineTooLong,    // the status line or a header the client reads over kMaxHeadLine
};

// Parses the response head `text`: the status line and the header lines, up to
// the blank line (or the end of `text`). LF and CRLF line ends are both read.
// Header names are case-insensitive and the value's surrounding blanks are
// dropped; lines without a colon and headers the client does not read are
// skipped, whatever their length; a repeated header keeps its last value. A
// Transfer-Encoding other than "identity" sets transferCoded.
HeadError parseHead(const std::string& text, Head* h);

// The request text for a GET of `u`: HTTP/1.0 (no Accept-Encoding) or HTTP/1.1
// (Accept-Encoding: identity), always Connection: close, ending with the blank line.
std::string buildGetRequest(const Url& u, bool http10);

}  // namespace http
}  // namespace tgc
