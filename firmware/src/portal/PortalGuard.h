#pragma once
// Who the Wi-Fi portal answers, and what its page may fetch: the Host and
// Origin/Referer checks every request passes before a handler runs, and the URL
// rule of "download from a URL". Pure C++, no Arduino: unit tested natively in
// test/test_portal. The portal itself is platform/WifiPortal (Arduino only).
//
// Why the checks. The page has no password, so it relies on the browser's own
// rules to keep other web pages out. Two of those rules need the server's help:
//   - Host: a page can make the browser resolve its own name to the device's
//     address (DNS rebinding) and then read /api/stats or /progress; the
//     browser sends the attacker's name as the Host, which is not an address
//     the portal answers, so the request is refused.
//   - Origin/Referer: a page can auto-submit a form to the device (delete a
//     deck, replace the saved Wi-Fi or the progress); the browser sends the
//     attacker's origin, which is not the page's own, so a state-changing POST
//     from another site is refused.
#include <cstddef>
#include <cstdint>
#include <string>

namespace tgc {

// True when the request's Host header (`host`, "" when it sent none) is one of
// `allowed`: an exact match without regard to ASCII case, with an optional
// ":80" port and an optional trailing '.' (a fully qualified name). No Host
// header at all is allowed (HTTP/1.0 clients such as `curl --http1.0`); any
// other name or port is refused.
bool portalHostAllowed(const char* host, const char* const* allowed, size_t count);

// True when a state-changing request (POST: every route that changes something
// is one) may run. With an Origin header it must be "http://<allowed host>":
// "null" (a sandboxed or opaque origin) is refused, as is another scheme and
// anything after the host. Without one, a Referer's host must match (its path
// is ignored). With neither header the request is allowed: curl and older
// browsers send none, and neither does a hostile script that skips the check to
// no benefit. `allowed` is the list portalHostAllowed() takes.
bool portalOriginAllowed(const char* origin, const char* referer, const char* const* allowed,
                         size_t count);

// What "download from a URL" needs from a URL, so nothing hostile reaches the
// HTTP client's request line.
struct PortalUrl {
    std::string host;  // "192.168.1.10" (no port)
    uint16_t port = 80;
    std::string path;  // begins with '/', without query or fragment
    std::string name;  // a safe deck file name ("my-deck.tgc")
};

// Splits a plain-http URL ("http://host[:port]/a/b.tgc?x#y") into its parts and
// a deck file name from the last path segment: "b.tgc"; a segment without
// ".tgc" gets it appended, and an empty one becomes "download.tgc". False for
// anything the portal must not fetch: another scheme (https:// is refused,
// docs/decisions.md), a byte at or below 0x20 or 0x7F anywhere (a decoded CR or
// LF would inject a request line, catalog/Catalog.h isHttpUrl), a userinfo '@'
// in the host, no host, a port outside 1..65535, or a last segment that is not
// a safe deck file name (storage/DeckFiles.h deckFileNameIsSafe). `out` is
// untouched on failure.
bool parsePortalUrl(const std::string& url, PortalUrl* out);

}  // namespace tgc
