#pragma once
// HTTP(S) downloads shared by the Wi-Fi features: the portal's "download from a
// URL" (plain http:// over the device's own access point) and "Get decks"
// (https:// over the home Wi-Fi, see HomeWifi.h). Arduino/ESP32 only; not part
// of the native build.
//
// Packs are written the same atomic way everywhere: the body streams into the
// temp `.fetch.tmp` next to the destination (the card's decks folder while a
// card is mounted, else /packs: platform/Storage.h writePlace()), is checked
// (size and SHA-256 when a catalog gave them, the "TNGC" magic and a
// PackReader probe), and only then renamed over the destination; a copy of
// the same name in the other place goes then. Any failure removes the temp and
// nothing else, so a bad or interrupted download never destroys the pack it
// was replacing.
//
// HTTPS verifies the server against the small root-CA set in RootCerts.h
// (never setInsecure()); redirects are followed (GitHub release assets redirect
// to another host), at most five hops, each with the same scheme as the request.
// The request (connect, redirects, response head) has a wall-clock budget of its
// own, so a server that trickles its headers cannot hold the device.
//
// The body loop -- the request, the timeouts, the size and SHA-256 checks while
// it streams, the progress and the cancel -- is fetchToSink(), which writes into
// a FetchSink: the pack temp file here, or the firmware update slot
// (platform/Ota.h).
#include <Arduino.h>

#include <cstdint>
#include <string>

#include "catalog/Catalog.h"
#include "storage/DeckFiles.h"

namespace tgc {

// Free space every pack writer leaves on LittleFS, so a pack can never fill it
// completely (the SRS state file and the temps need room too). The card keeps
// its own reserve (storage/DeckFiles.h reserveFor()).
constexpr size_t kPackFsReserveBytes = kDeviceReserveBytes;

// Every pack download streams into kFetchTmpName (storage/DeckFiles.h) in the
// destination's folder before it is checked and renamed. Hidden name, so the
// pack listers skip it. One left by a power cut mid-download (or a pulled
// card) is removed at boot, when the card mounts and before the next download.

enum class FetchStatus : uint8_t {
    Ok,
    BadUrl,        // not http(s)://, https:// where it is not allowed, or no file name
    NoSpace,       // the body (plus the reserve) does not fit the free space
    TooLarge,      // larger than the caller's cap
    Connect,       // DNS/TCP failure or timeout before any HTTP answer
    Tls,           // TLS handshake or certificate verification failed (see tlsError)
    Http,          // the server answered with a status other than 200
    WriteFailed,   // cannot create or write the temp file
    Stalled,       // no data for the idle timeout, the total budget ran out, or the
                   // connection closed before the announced length (or, without one,
                   // before the text body's last line feed)
    Cancelled,     // the progress callback asked to stop
    SizeMismatch,  // the body length differs from the expected size
    HashMismatch,  // the SHA-256 differs from the expected digest
    InvalidPack,   // not a pack (magic or PackReader probe failed)
    RenameFailed,  // the validated temp could not replace the destination
    NoMemory,      // a buffer of the body's size could not be allocated
    BadResponse,   // the response head or body is not one this client reads: a
                   // redirect loop, a chunked body, an over-long header line
    NoSlot,        // firmware: no update slot (not our partition layout, platform/Ota.h)
    BadImage,      // firmware: the update library refused the image (magic, verification)
};

struct FetchResult {
    FetchStatus status = FetchStatus::Ok;
    int httpCode = 0;       // HTTP status, a negative HTTPClient error, or 0 before the request
    int tlsError = 0;       // mbedTLS error code when status == Tls
    size_t bytes = 0;       // body bytes received
    bool bodyStarted = false;   // the sink took the body (the temp file was opened, the
                                // update slot begun): the body was being written
    bool packsChanged = false;  // the decks changed: success, or the destination was
                                // moved away and could not be put back (FAT, see
                                // storage::replaceFile())
};

// Called after every received chunk (and once with done = 0 before the body).
// `total` is the expected size, or 0 when unknown. Return false to cancel.
using FetchProgressFn = bool (*)(size_t done, size_t total, void* ctx);

struct PackFetchRequest {
    String url;
    String fileName;            // the deck's file name ("<name>.tgc"), already sanitised
    bool allowHttps = false;
    size_t maxBytes = 5u * 1024u * 1024u;
    uint32_t expectBytes = 0;               // exact size from a catalog; 0 = unknown
    const uint8_t* expectSha256 = nullptr;  // 32-byte digest from a catalog; nullptr = unchecked
    uint32_t idleTimeoutMs = 5000;          // no data for this long -> Stalled
    uint32_t totalTimeoutMs = 60000;        // whole body budget -> Stalled (the
                                            // request head has its own budget)
    // Send HTTP/1.0 so the server cannot answer with a chunked body (the stream
    // is read raw). Off for the portal (unchanged requests), on for Get decks.
    bool http10 = false;
    FetchProgressFn progress = nullptr;
    void* progressCtx = nullptr;
};

// Blocking download of `req.url` into <req.fileName> in `place` (the card's
// decks folder or /packs: the callers pass storage::writePlace()). Needs a
// network (station or access point) to be up already.
FetchResult fetchPackFile(const PackFetchRequest& req, DeckPlace place);

// Where fetchToSink() writes a body. begin() is called once the server answered
// 200 and its announced length (Content-Length, or -1 when it sent none) matched
// the expected size, before the first byte; write() takes every chunk in order.
// A status other than Ok from either stops the download with that status.
class FetchSink {
public:
    virtual ~FetchSink() = default;
    virtual FetchStatus begin(int announced) = 0;
    virtual FetchStatus write(const uint8_t* data, size_t n) = 0;
};

// The part of a download that does not depend on where the body goes.
struct FetchBodyRequest {
    String url;                             // http:// or https:// (the caller's policy)
    uint32_t expectBytes = 0;               // exact size; 0 = unknown
    const uint8_t* expectSha256 = nullptr;  // 32-byte digest; nullptr = unchecked
    uint32_t idleTimeoutMs = 5000;          // no data for this long -> Stalled
    uint32_t totalTimeoutMs = 60000;        // whole body budget -> Stalled
    bool http10 = false;                    // see PackFetchRequest::http10
    FetchProgressFn progress = nullptr;
    void* progressCtx = nullptr;
};

// Blocking GET of `req.url` (redirects followed, HTTPS against RootCerts.h)
// streamed into `sink`: an announced length other than `expectBytes` is refused
// before the body, progress() is called before it and after every chunk, and
// once it is in, its length and SHA-256 are checked against `expectBytes` and
// `expectSha256`. Ok only when everything matched, so the sink then holds
// exactly the expected body; on any failure the caller discards what the sink
// has (`bodyStarted` says whether it began).
FetchResult fetchToSink(const FetchBodyRequest& req, FetchSink& sink);

// Blocking GET of a small text resource (the deck catalog, the firmware
// manifest) into `out`, at most `maxBytes`; http:// or https://, HTTP/1.0,
// redirects followed. `timeoutMs` bounds the whole request. A body without a
// Content-Length must end with a line feed, as both formats do; one that does
// not is Stalled (a dropped link also reads as a close).
FetchResult fetchText(const String& url, size_t maxBytes, uint32_t timeoutMs, std::string* out);

// The deck catalog is a few KB; anything larger is not a catalog.
constexpr size_t kCatalogMaxBytes = 32u * 1024u;
constexpr uint32_t kCatalogTimeoutMs = 30000;

struct CatalogFetch {
    FetchResult fetch;   // status Ok: the body arrived and `parse` holds the result
    CatalogParse parse;  // only meaningful when fetch.status == Ok
};

// Blocking GET (fetchText) and parse of the deck catalog at `url`, logged over
// serial. Shared by the device's Get decks screen, its network test and the
// portal page in home mode; each maps the failures to its own words.
CatalogFetch fetchCatalog(const String& url);

// First 4 bytes are "TNGC" and a PackReader probe opens it (packMemory()).
// `path` is a deck path, in either place.
bool validatePackFile(const String& path);

// One "[net] <what>: internal heap ..." line (free, largest block, minimum since
// boot; free PSRAM), as around every TLS connection.
void logNetHeap(const char* what);

const char* fetchStatusString(FetchStatus s);

}  // namespace tgc
