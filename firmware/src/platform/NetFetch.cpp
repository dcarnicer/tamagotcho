// HTTP(S) downloads; see NetFetch.h. Arduino/ESP32 only.
//
// The request is written and its response head read here, not by HTTPClient:
// HTTPClient reads each header line with no bound on its length or the time
// (its timeout restarts on every line) and follows redirects inside the call,
// so no deadline could reach it. The body is read from the same connection.
#include "platform/NetFetch.h"

#include "net/HttpHead.h"

#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <esp_heap_caps.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <new>
#include <string>

#include "pack/PackReader.h"
#include "platform/FsPackSource.h"
#include "platform/RootCerts.h"
#include "platform/Sha256.h"
#include "platform/Storage.h"

// The TLS handshake (certificate parsing, RSA/ECDSA verification) runs on the
// Arduino loop task, whose default 8 KB stack leaves little margin under the
// app's own call chain. 16 KB costs 8 KB of internal RAM for the whole run.
SET_LOOP_TASK_STACK_SIZE(16 * 1024);

namespace tgc {

namespace {

constexpr int32_t kConnectMs = 10000;         // TCP connect, and the TLS socket's timeout
constexpr uint32_t kTlsHandshakeMaxS = 15;    // the whole TLS handshake
constexpr uint32_t kRequestMs = 30000;        // connect, redirects and the response head (fetchToSink)
constexpr uint32_t kTextIdleMs = 10000;       // fetchText: no data for this long -> Stalled
constexpr int kHttpOk = 200;
constexpr uint8_t kMaxRedirects = 5;          // hops followed for one request
// Internal RAM kept free beyond a text buffer's growth (the TLS state, the
// lwIP buffers): std::string::reserve() aborts on a failed allocation here.
constexpr size_t kTextHeapMarginBytes = 4096;

// WiFiClientSecure as in this core (Arduino-ESP32 4.0.0; the same code was in
// 3.3.12 and 2.0.17), minus a close(0).
// stop_ssl_socket() ends by zeroing the whole context, socket number included,
// so the socket reads 0, not -1, after a stop. Every request stops its client
// more than once (the redirect hop, the end of the request, then the client's
// own destructor), and the second stop() saw socket 0 >= 0 and called close(0):
// the first time that closed stdin, from then on whatever file had taken
// descriptor 0 -- after a download, the reloaded deck, so the next request
// left it unreadable (docs/decisions.md, 2026-10-21). An lwIP socket is never
// 0 here (sockets start at LWIP_SOCKET_OFFSET, 48), so 0 means "none".
class TlsClient : public WiFiClientSecure {
public:
    ~TlsClient() override { forgetZeroSocket(); }
    void stop() override {
        forgetZeroSocket();
        WiFiClientSecure::stop();
        forgetZeroSocket();
    }

private:
    void forgetZeroSocket() {
        if (sslclient && sslclient->socket == 0) sslclient->socket = -1;
    }
};

// A millis() instant. The comparison survives the 49-day wrap of millis().
struct Deadline {
    uint32_t at = 0;
    static Deadline in(uint32_t ms) {
        Deadline d;
        d.at = millis() + ms;
        return d;
    }
    bool passed() const { return static_cast<int32_t>(millis() - at) >= 0; }
    uint32_t leftMs() const { return passed() ? 0 : at - millis(); }
};

// One request's transport: a plain client, or a TLS client that verifies the
// server against kRootCaPem. Declare it before the connection that uses it, so
// the connection is destroyed (and stopped) first.
class Transport {
public:
    // A new client for one hop. The TLS handshake may take up to what is left of
    // the request's budget (at least a second, at most kTlsHandshakeMaxS).
    WiFiClient* open(bool https, uint32_t leftMs) {
        if (https) {
            tls_.reset(new (std::nothrow) TlsClient);
            if (!tls_) return nullptr;
            tls_->setCACert(kRootCaPem);
            const uint32_t s = std::min(std::max<uint32_t>((leftMs + 999) / 1000, 1), kTlsHandshakeMaxS);
            tls_->setHandshakeTimeout(s);
            return tls_.get();
        }
        plain_.reset(new (std::nothrow) WiFiClient);
        return plain_.get();
    }
    // mbedTLS error of the last TLS attempt, 0 if none. WiFiClientSecure also
    // records -1 for a socket failure/timeout and the socket number on success;
    // neither is a TLS error.
    int tlsError() {
        if (!tls_) return 0;
        char buf[2];
        const int e = tls_->lastError(buf, sizeof buf);
        return e < -1 ? e : 0;
    }

private:
    std::unique_ptr<TlsClient> tls_;
    std::unique_ptr<WiFiClient> plain_;
};

// The caller's cancel poll while the request is in flight. It is the progress
// callback called with done = 0 (netProgress() polls the buttons and redraws, and
// a press cancels), at most every kPollMs, so a press works while the head is
// read. A false answer cancels.
constexpr uint32_t kPollMs = 100;

struct Poll {
    FetchProgressFn fn = nullptr;
    void* ctx = nullptr;
    size_t total = 0;
    bool polled = false;
    uint32_t lastMs = 0;

    bool cancelled() {
        if (!fn) return false;
        const uint32_t now = millis();
        if (polled && now - lastMs < kPollMs) return false;
        polled = true;
        lastMs = now;
        return !fn(0, total, ctx);
    }
};

// Reads the response head: the bytes up to and including its blank line, at most
// http::kMaxHeadBytes. Stalled when the deadline passes or the connection ends
// first, Cancelled when the poll says so.
FetchStatus readHeadText(WiFiClient& c, Deadline end, Poll& poll, std::string* text) {
    text->clear();
    for (;;) {
        if (end.passed()) return FetchStatus::Stalled;
        if (poll.cancelled()) return FetchStatus::Cancelled;
        const int avail = c.available();
        if (avail < 0) return FetchStatus::Stalled;
        if (avail == 0) {
            if (!c.connected()) return FetchStatus::Stalled;
            delay(1);
            continue;
        }
        const int ch = c.read();
        if (ch < 0) return FetchStatus::Stalled;
        text->push_back(static_cast<char>(ch));
        if (text->size() > http::kMaxHeadBytes) return FetchStatus::BadResponse;
        // The head ends with a blank line: LF LF, or LF CR LF.
        const size_t n = text->size();
        if (ch == '\n' && n >= 2 &&
            ((*text)[n - 2] == '\n' || (n >= 3 && (*text)[n - 2] == '\r' && (*text)[n - 3] == '\n')))
            return FetchStatus::Ok;
    }
}

// An open request: the transport, the connection the body is read from, and
// what the response head said. `code` and `tlsError` are kept for the caller's
// result whatever happened.
struct Exchange {
    Transport transport;
    WiFiClient* client = nullptr;
    int code = 0;
    int tlsError = 0;
    long size = -1;
};

void closeExchange(Exchange* ex) {
    if (ex->client) ex->client->stop();
}

// Connects to `start`, sends the GET and reads the response head, following
// redirects (at most kMaxRedirects, each hop with the same scheme as the first
// URL: http::redirectTarget()). Everything, the redirects included, must finish
// before `end`, and `poll` may cancel it. Ok leaves `ex->client` open at the body
// of a 200 answer, `ex->size` its length.
FetchStatus openGet(const String& start, bool http10, Deadline end, Poll& poll, Exchange* ex) {
    http::Url url;
    if (!http::parseUrl(std::string(start.c_str()), &url)) return FetchStatus::BadUrl;
    for (uint8_t hop = 0;; ++hop) {
        if (end.passed()) return FetchStatus::Stalled;
        if (poll.cancelled()) return FetchStatus::Cancelled;
        if (ex->client) ex->client->stop();
        ex->client = ex->transport.open(url.https, end.leftMs());
        if (!ex->client) return FetchStatus::NoMemory;
        if (url.https) logNetHeap("before TLS");
        const uint32_t left = end.leftMs();
        const int32_t connectMs = static_cast<int32_t>(std::max<uint32_t>(1, std::min<uint32_t>(kConnectMs, left)));
        if (!ex->client->connect(url.host.c_str(), url.port, connectMs)) {
            ex->tlsError = ex->transport.tlsError();
            return ex->tlsError ? FetchStatus::Tls : FetchStatus::Connect;
        }
        if (url.https) logNetHeap("after TLS connect");

        const std::string req = http::buildGetRequest(url, http10);
        if (ex->client->write(reinterpret_cast<const uint8_t*>(req.data()), req.size()) != req.size())
            return FetchStatus::Connect;

        std::string text;
        FetchStatus st = readHeadText(*ex->client, end, poll, &text);
        if (st != FetchStatus::Ok) return st;
        http::Head h;
        if (http::parseHead(text, &h) != http::HeadError::Ok) return FetchStatus::BadResponse;
        ex->code = h.code;
        if (http::isRedirect(h.code) && !h.location.empty()) {
            if (hop >= kMaxRedirects) return FetchStatus::BadResponse;
            http::Url next;
            if (!http::redirectTarget(url, h.location, &next)) return FetchStatus::BadUrl;
            url = next;
            continue;
        }
        if (h.code != kHttpOk) return FetchStatus::Http;
        // A chunked (or otherwise coded) body is not decoded: the stream is read raw.
        if (h.transferCoded) return FetchStatus::BadResponse;
        ex->size = h.size;
        return FetchStatus::Ok;
    }
}

// Reserves room in `s` for `need` bytes (at most `cap`, the caller's limit,
// doubling the capacity up to it), only when the largest free block of internal
// RAM can hold it with a margin. std::string::reserve() calls abort() on a failed
// allocation under -fno-exceptions, so the check comes first.
bool reserveText(std::string* s, size_t need, size_t cap) {
    if (need <= s->capacity()) return true;
    const size_t want = std::max(need, std::min(2 * s->capacity(), cap));
    if (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) < want + kTextHeapMarginBytes)
        return false;
    s->reserve(want);
    return true;
}

// Streams the response body to `sink(const uint8_t*, size_t) -> FetchStatus`
// until the announced length (`remaining` >= 0) or, without one (-1), until the
// server closes. `end` bounds the whole body. A body cut short of its announced
// length is Stalled, not a short file. An unsized body ends on a clean close only
// as far as the connection API tells: a dropped link also reads as a close, so
// callers that take unsized bodies check the format's own end (fetchText()).
template <typename Sink>
FetchStatus readBody(WiFiClient& c, long remaining, uint32_t idleMs, Deadline end, Sink&& sink) {
    const bool sized = remaining >= 0;
    uint8_t buf[1024];
    uint32_t lastData = millis();
    while (!sized || remaining > 0) {
        if (end.passed()) return FetchStatus::Stalled;
        const int avail = c.available();
        if (avail < 0) return FetchStatus::Stalled;
        if (avail == 0) {
            if (!c.connected()) break;
            if (millis() - lastData > idleMs) return FetchStatus::Stalled;
            delay(1);
            continue;
        }
        size_t want = std::min<size_t>(static_cast<size_t>(avail), sizeof buf);
        if (sized) want = std::min<size_t>(want, static_cast<size_t>(remaining));
        const int r = c.read(buf, want);
        if (r <= 0) return FetchStatus::Stalled;
        lastData = millis();
        const FetchStatus s = sink(buf, static_cast<size_t>(r));
        if (s != FetchStatus::Ok) return s;
        if (sized) remaining -= r;
    }
    return (sized && remaining > 0) ? FetchStatus::Stalled : FetchStatus::Ok;
}

}  // namespace

void logNetHeap(const char* what) {
    Serial.printf("[net] %s: internal heap %u free, %u largest, %u min since boot; psram %u free\n",
                  what, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                  (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                  (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                  (unsigned)ESP.getFreePsram());
}

namespace {

// A pack download's body: the temp file `tmp`, within the free space (the
// destination's reserve kept) and the caller's cap. The caller checks the
// file's size and removes the temp on any failure.
class PackFileSink : public FetchSink {
public:
    PackFileSink(const String& tmp, size_t freeBytes, size_t reserve, size_t maxBytes)
        : tmp_(tmp), free_(freeBytes), reserve_(reserve), max_(maxBytes) {}
    FetchStatus begin(int announced) override {
        if (announced > 0 && static_cast<size_t>(announced) > max_) return FetchStatus::TooLarge;
        if (announced > 0 && static_cast<size_t>(announced) + reserve_ > free_)
            return FetchStatus::NoSpace;
        file_ = storage::openFile(tmp_, "w");
        return file_ ? FetchStatus::Ok : FetchStatus::WriteFailed;
    }
    FetchStatus write(const uint8_t* p, size_t n) override {
        if (written_ + n + reserve_ > free_) return FetchStatus::NoSpace;
        if (written_ + n > max_) return FetchStatus::TooLarge;
        // A pulled card fails here like a full filesystem (docs/microsd.md §3.5).
        if (file_.write(p, n) != n) return FetchStatus::WriteFailed;
        written_ += n;
        return FetchStatus::Ok;
    }
    void close() {
        if (file_) file_.close();
    }

private:
    String tmp_;
    size_t free_;
    size_t reserve_;
    size_t max_;
    size_t written_ = 0;
    File file_;
};

}  // namespace

FetchResult fetchToSink(const FetchBodyRequest& req, FetchSink& sink) {
    FetchResult res;
    Exchange ex;
    Poll poll{req.progress, req.progressCtx, req.expectBytes};
    FetchStatus st = openGet(req.url, req.http10, Deadline::in(kRequestMs), poll, &ex);
    res.httpCode = ex.code;
    res.tlsError = ex.tlsError;
    if (st != FetchStatus::Ok) {
        res.status = st;
        closeExchange(&ex);
        return res;
    }
    const long remaining = ex.size;
    if (remaining > 0 && req.expectBytes && static_cast<uint32_t>(remaining) != req.expectBytes)
        st = FetchStatus::SizeMismatch;
    else
        st = sink.begin(static_cast<int>(remaining));
    if (st != FetchStatus::Ok) {
        res.status = st;
        closeExchange(&ex);
        return res;
    }
    res.bodyStarted = true;
    const size_t total = req.expectBytes ? req.expectBytes : (remaining > 0 ? remaining : 0);

    std::unique_ptr<Sha256> sha;
    if (req.expectSha256) sha.reset(new (std::nothrow) Sha256);
    size_t written = 0;
    if (req.expectSha256 && !sha) st = FetchStatus::WriteFailed;  // out of memory
    if (st == FetchStatus::Ok && req.progress && !req.progress(0, total, req.progressCtx))
        st = FetchStatus::Cancelled;
    if (st == FetchStatus::Ok) {
        st = readBody(*ex.client, remaining, req.idleTimeoutMs, Deadline::in(req.totalTimeoutMs),
                      [&](const uint8_t* p, size_t n) {
                          const FetchStatus s = sink.write(p, n);
                          if (s != FetchStatus::Ok) return s;
                          if (sha) sha->update(p, n);
                          written += n;
                          if (req.progress && !req.progress(written, total, req.progressCtx))
                              return FetchStatus::Cancelled;
                          return FetchStatus::Ok;
                      });
    }
    closeExchange(&ex);
    res.bytes = written;

    // The body must match the expected size and digest exactly.
    if (st == FetchStatus::Ok && req.expectBytes && written != req.expectBytes)
        st = FetchStatus::SizeMismatch;
    if (st == FetchStatus::Ok && sha) {
        uint8_t digest[32];
        if (!sha->finish(digest) || std::memcmp(digest, req.expectSha256, sizeof digest) != 0)
            st = FetchStatus::HashMismatch;
    }
    res.status = st;
    return res;
}

FetchResult fetchPackFile(const PackFetchRequest& req, DeckPlace place) {
    FetchResult res;
    const bool https = req.url.startsWith("https://");
    if ((!https && !req.url.startsWith("http://")) || (https && !req.allowHttps) ||
        req.fileName.isEmpty()) {
        res.status = FetchStatus::BadUrl;
        return res;
    }
    const String dst = storage::deckPathFor(place, req.fileName);
    const String tmp = storage::deckPathFor(place, kFetchTmpName);
    storage::makeDecksDir(place);
    // Discard a temp left by an interrupted run before measuring the space, or
    // its size would count against this download.
    storage::removeIfExists(tmp);

    // Space first, before any network traffic: the reserve must stay free, and
    // a catalog size that cannot fit is refused without downloading it.
    const size_t freeB = storage::freeBytes(place);
    const size_t reserve = static_cast<size_t>(reserveFor(place));
    if (freeB < reserve) {
        res.status = FetchStatus::NoSpace;
        return res;
    }
    if (req.expectBytes > req.maxBytes) {
        res.status = FetchStatus::TooLarge;
        return res;
    }
    if (req.expectBytes && req.expectBytes + reserve > freeB) {
        res.status = FetchStatus::NoSpace;
        return res;
    }

    FetchBodyRequest body;
    body.url = req.url;
    body.expectBytes = req.expectBytes;
    body.expectSha256 = req.expectSha256;
    body.idleTimeoutMs = req.idleTimeoutMs;
    body.totalTimeoutMs = req.totalTimeoutMs;
    body.http10 = req.http10;
    body.progress = req.progress;
    body.progressCtx = req.progressCtx;
    PackFileSink sink(tmp, freeB, reserve, req.maxBytes);
    res = fetchToSink(body, sink);
    sink.close();

    // The file must hold what arrived: the last bytes are written at close, where
    // a full card fails without an error the sink saw (docs/microsd.md §3.5).
    FetchStatus st = res.status;
    if (st == FetchStatus::Ok && storage::fileSize(tmp) != static_cast<long>(res.bytes))
        st = FetchStatus::WriteFailed;
    // Integrity (fetchToSink: size and digest) before structure: then any
    // download must look like a pack.
    if (st == FetchStatus::Ok && (res.bytes < 4 || !validatePackFile(tmp)))
        st = FetchStatus::InvalidPack;
    if (st != FetchStatus::Ok) {
        if (res.bodyStarted) storage::removeIfExists(tmp);
        res.status = st;
        return res;
    }

    // The validated temp replaces the destination in one step (storage::
    // replaceFile(): LittleFS renames over it, the card keeps the old copy until
    // the new one is in place).
    bool changed = false;
    if (!storage::replaceFile(tmp, dst, &changed)) {
        storage::removeIfExists(tmp);
        res.status = FetchStatus::RenameFailed;
        res.packsChanged = changed;
        return res;
    }
    // The new copy is the one to list: one of the same name in the other place
    // (a deck the card had no room for, or one fetched while it was out) goes.
    storage::removeOtherCopy(dst);
    res.packsChanged = true;
    return res;
}

FetchResult fetchText(const String& url, size_t maxBytes, uint32_t timeoutMs, std::string* out) {
    FetchResult res;
    out->clear();
    if (!url.startsWith("http://") && !url.startsWith("https://")) {
        res.status = FetchStatus::BadUrl;
        return res;
    }
    // One budget for the whole request: connect, redirects, head and body.
    const Deadline end = Deadline::in(timeoutMs);
    Exchange ex;
    Poll poll;
    FetchStatus st = openGet(url, /*http10=*/true, end, poll, &ex);
    res.httpCode = ex.code;
    res.tlsError = ex.tlsError;
    if (st == FetchStatus::Ok && ex.size >= 0 && static_cast<size_t>(ex.size) > maxBytes)
        st = FetchStatus::TooLarge;
    if (st == FetchStatus::Ok && ex.size > 0 &&
        !reserveText(out, static_cast<size_t>(ex.size), maxBytes))
        st = FetchStatus::NoMemory;
    if (st == FetchStatus::Ok) {
        res.bodyStarted = true;
        st = readBody(*ex.client, ex.size, kTextIdleMs, end, [&](const uint8_t* p, size_t n) {
            if (out->size() + n > maxBytes) return FetchStatus::TooLarge;
            if (!reserveText(out, out->size() + n, maxBytes)) return FetchStatus::NoMemory;
            out->append(reinterpret_cast<const char*>(p), n);
            return FetchStatus::Ok;
        });
    }
    // Without a length, a body that ends mid-line was cut (a dropped link reads
    // as a close). The catalog and the manifest end every line with LF
    // (tools/pack-builder catalog.py, tools/release/firmware_manifest.py).
    if (st == FetchStatus::Ok && ex.size < 0 && (out->empty() || out->back() != '\n'))
        st = FetchStatus::Stalled;
    closeExchange(&ex);
    res.bytes = out->size();
    if (st != FetchStatus::Ok) out->clear();
    res.status = st;
    return res;
}

CatalogFetch fetchCatalog(const String& url) {
    CatalogFetch c;
    std::string text;
    c.fetch = fetchText(url, kCatalogMaxBytes, kCatalogTimeoutMs, &text);
    Serial.printf("[net] catalog %s: %s (http %d, tls %d, %u bytes)\n", url.c_str(),
                  fetchStatusString(c.fetch.status), c.fetch.httpCode, c.fetch.tlsError,
                  (unsigned)c.fetch.bytes);
    if (c.fetch.status != FetchStatus::Ok) return c;
    c.parse = parseCatalog(text.data(), text.size(), url.c_str());
    Serial.printf("[net] catalog: %s, %u decks, %u skipped%s\n", catalogErrorString(c.parse.error),
                  (unsigned)c.parse.entries.size(), (unsigned)c.parse.skipped,
                  c.parse.truncated ? ", truncated" : "");
    return c;
}

bool validatePackFile(const String& path) {
    File f = storage::openFile(path, "r");
    if (!f) return false;
    uint8_t magic[4] = {0, 0, 0, 0};
    const size_t n = f.read(magic, sizeof magic);
    f.close();
    if (n != sizeof magic || std::memcmp(magic, "TNGC", 4) != 0) return false;

    // Structural probe (the whole validation of open(), in the memory mode the
    // app opens packs in, so no PSRAM is needed); freed again before we return.
    auto src = std::make_unique<FsPackSource>(storage::openFile(path, "r"));
    if (!src->ok()) return false;
    PackReader probe;
    const PackError e = probe.open(*src, psramAllocator(), packMemory());
    if (e != PackError::Ok) Serial.printf("[wifi] pack probe failed: %s\n", packErrorString(e));
    return e == PackError::Ok;
}

const char* fetchStatusString(FetchStatus s) {
    switch (s) {
        case FetchStatus::Ok: return "ok";
        case FetchStatus::BadUrl: return "bad URL";
        case FetchStatus::NoSpace: return "no space";
        case FetchStatus::TooLarge: return "too large";
        case FetchStatus::Connect: return "cannot connect";
        case FetchStatus::Tls: return "TLS error";
        case FetchStatus::Http: return "HTTP error";
        case FetchStatus::WriteFailed: return "write failed";
        case FetchStatus::Stalled: return "stalled";
        case FetchStatus::Cancelled: return "cancelled";
        case FetchStatus::SizeMismatch: return "size mismatch";
        case FetchStatus::HashMismatch: return "sha256 mismatch";
        case FetchStatus::InvalidPack: return "not a valid pack";
        case FetchStatus::RenameFailed: return "rename failed";
        case FetchStatus::NoMemory: return "out of memory";
        case FetchStatus::BadResponse: return "unexpected response";
        case FetchStatus::NoSlot: return "no update slot";
        case FetchStatus::BadImage: return "image rejected";
    }
    return "?";
}

}  // namespace tgc
