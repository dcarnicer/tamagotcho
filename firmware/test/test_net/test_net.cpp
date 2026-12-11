// Native tests for the pure HTTP client (src/net/HttpHead: docs/ota.md, the
// network paragraph). The socket side is platform/NetFetch, checked on the device.
#include <unity.h>

#include <string>

#include "net/HttpHead.h"

using namespace tgc::http;

void setUp() {}
void tearDown() {}

static Url must(const char* s) {
    Url u;
    TEST_ASSERT_TRUE_MESSAGE(parseUrl(s, &u), s);
    return u;
}

void test_parse_url_basics() {
    Url u = must("https://example.com/decks/n5-en.tgc");
    TEST_ASSERT_TRUE(u.https);
    TEST_ASSERT_EQUAL_STRING("example.com", u.host.c_str());
    TEST_ASSERT_EQUAL(443, u.port);
    TEST_ASSERT_EQUAL_STRING("/decks/n5-en.tgc", u.target.c_str());
    TEST_ASSERT_EQUAL_STRING("https://example.com", u.origin.c_str());
    TEST_ASSERT_EQUAL_STRING("example.com", u.hostHeader.c_str());

    u = must("http://192.168.4.1");  // no path: "/"
    TEST_ASSERT_FALSE(u.https);
    TEST_ASSERT_EQUAL(80, u.port);
    TEST_ASSERT_EQUAL_STRING("/", u.target.c_str());
    TEST_ASSERT_EQUAL_STRING("192.168.4.1", u.hostHeader.c_str());

    u = must("https://host.example/a?x=1#frag");  // the fragment is not sent
    TEST_ASSERT_EQUAL_STRING("/a?x=1", u.target.c_str());
}

void test_parse_url_port_and_ipv6() {
    Url u = must("http://example.com:8080/x");
    TEST_ASSERT_EQUAL(8080, u.port);
    TEST_ASSERT_EQUAL_STRING("example.com:8080", u.hostHeader.c_str());

    u = must("https://example.com:443/x");  // the default port, written out
    TEST_ASSERT_EQUAL(443, u.port);
    TEST_ASSERT_EQUAL_STRING("example.com", u.hostHeader.c_str());

    u = must("http://[2001:db8::1]:8000/");
    TEST_ASSERT_EQUAL_STRING("2001:db8::1", u.host.c_str());
    TEST_ASSERT_EQUAL(8000, u.port);
    TEST_ASSERT_EQUAL_STRING("[2001:db8::1]:8000", u.hostHeader.c_str());

    u = must("http://[2001:db8::1]/");
    TEST_ASSERT_EQUAL_STRING("[2001:db8::1]", u.hostHeader.c_str());
}

void test_parse_url_refuses() {
    Url u;
    TEST_ASSERT_FALSE(parseUrl("ftp://example.com/x", &u));
    TEST_ASSERT_FALSE(parseUrl("example.com/x", &u));
    TEST_ASSERT_FALSE(parseUrl("https:///x", &u));
    TEST_ASSERT_FALSE(parseUrl("https://user:pw@example.com/", &u));
    TEST_ASSERT_FALSE(parseUrl("http://example.com:0/", &u));
    TEST_ASSERT_FALSE(parseUrl("http://example.com:65536/", &u));
    TEST_ASSERT_FALSE(parseUrl("http://example.com:80x/", &u));
    TEST_ASSERT_FALSE(parseUrl("http://example.com:/", &u));
    TEST_ASSERT_FALSE(parseUrl("http://[::1/", &u));
}

// GitHub's release downloads: the release URL answers 302 with an absolute https
// Location on its asset host, the query (signed, %-escaped, with '&' and '=')
// must reach the next request unchanged.
void test_github_release_redirect_survives() {
    const Url base = must("https://github.com/dcarnicer/tamagotcho/releases/download/v0.10.0/tamagotcho-sticks3.bin");
    const std::string loc =
        "https://release-assets.githubusercontent.com/github-production-release-asset/123456/"
        "7890?sp=r&sv=2018-11-09&sr=b&spr=https&se=2026-12-11T10%3A00%3A00Z"
        "&rscd=attachment%3B+filename%3Dtamagotcho-sticks3.bin"
        "&X-Amz-Algorithm=AWS4-HMAC-SHA256&X-Amz-Credential=AKIA%2F20261211%2Fus-east-1%2Fs3%2Faws4_request"
        "&X-Amz-Signature=ab%3Dcd&response-content-type=application%2Foctet-stream";
    Url next;
    TEST_ASSERT_TRUE(redirectTarget(base, loc, &next));
    TEST_ASSERT_EQUAL_STRING("release-assets.githubusercontent.com", next.host.c_str());
    TEST_ASSERT_TRUE(next.https);
    const std::string wanted = loc.substr(std::string("https://release-assets.githubusercontent.com").size());
    TEST_ASSERT_EQUAL_STRING(wanted.c_str(), next.target.c_str());
    // The next request line carries the target byte for byte.
    const std::string req = buildGetRequest(next, /*http10=*/true);
    TEST_ASSERT_EQUAL(0, req.find("GET " + wanted + " HTTP/1.0\r\n"));

    // The same for the objects host, with '&' inside a value and no port.
    Url next2;
    TEST_ASSERT_TRUE(redirectTarget(base,
        "https://objects.githubusercontent.com/github-production-release-asset/1/x?a=1&b=2%26c", &next2));
    TEST_ASSERT_EQUAL_STRING("/github-production-release-asset/1/x?a=1&b=2%26c", next2.target.c_str());
}

void test_redirect_forms() {
    const Url base = must("https://example.com/dir/sub/file.tgc");
    Url out;
    // "/path": the base's origin
    TEST_ASSERT_TRUE(redirectTarget(base, "/other/x.tgc?q=1", &out));
    TEST_ASSERT_EQUAL_STRING("example.com", out.host.c_str());
    TEST_ASSERT_EQUAL_STRING("/other/x.tgc?q=1", out.target.c_str());
    // "//host/path": the base's scheme
    TEST_ASSERT_TRUE(redirectTarget(base, "//cdn.example.net/a/b", &out));
    TEST_ASSERT_EQUAL_STRING("cdn.example.net", out.host.c_str());
    TEST_ASSERT_TRUE(out.https);
    TEST_ASSERT_EQUAL_STRING("/a/b", out.target.c_str());
    // A Location with a port keeps it.
    TEST_ASSERT_TRUE(redirectTarget(base, "https://example.com:8443/p", &out));
    TEST_ASSERT_EQUAL(8443, out.port);
    TEST_ASSERT_EQUAL_STRING("example.com:8443", out.hostHeader.c_str());
    // A relative path (no leading slash) is refused: not resolved, not guessed.
    TEST_ASSERT_FALSE(redirectTarget(base, "other.tgc", &out));
    TEST_ASSERT_FALSE(redirectTarget(base, "../other.tgc", &out));
    TEST_ASSERT_FALSE(redirectTarget(base, "", &out));
}

void test_redirect_refuses_scheme_change() {
    const Url https = must("https://example.com/a");
    Url out;
    TEST_ASSERT_FALSE(redirectTarget(https, "http://example.com/b", &out));
    TEST_ASSERT_TRUE(redirectTarget(https, "//example.com/b", &out));  // the base scheme
    TEST_ASSERT_FALSE(redirectTarget(must("http://192.168.4.1/a"), "https://example.com/b", &out));
    TEST_ASSERT_TRUE(redirectTarget(must("http://192.168.4.1/a"), "http://192.168.4.1/b", &out));
}

void test_redirect_codes() {
    TEST_ASSERT_TRUE(isRedirect(301));
    TEST_ASSERT_TRUE(isRedirect(302));
    TEST_ASSERT_TRUE(isRedirect(303));
    TEST_ASSERT_TRUE(isRedirect(307));
    TEST_ASSERT_TRUE(isRedirect(308));
    TEST_ASSERT_FALSE(isRedirect(300));
    TEST_ASSERT_FALSE(isRedirect(304));
    TEST_ASSERT_FALSE(isRedirect(200));
    TEST_ASSERT_FALSE(isRedirect(404));
}

void test_head_status_lines() {
    Head h;
    TEST_ASSERT_EQUAL(static_cast<int>(HeadError::Ok), static_cast<int>(parseHead("HTTP/1.1 200 OK\r\n\r\n", &h)));
    TEST_ASSERT_EQUAL(200, h.code);

    h = Head();
    TEST_ASSERT_EQUAL(static_cast<int>(HeadError::Ok), static_cast<int>(parseHead("HTTP/1.1 200\r\n\r\n", &h)));
    TEST_ASSERT_EQUAL(200, h.code);

    h = Head();
    TEST_ASSERT_EQUAL(static_cast<int>(HeadError::Ok), static_cast<int>(parseHead("HTTP/1.0 404 Not Found\n\n", &h)));
    TEST_ASSERT_EQUAL(404, h.code);

    h = Head();
    TEST_ASSERT_EQUAL(static_cast<int>(HeadError::BadStatusLine), static_cast<int>(parseHead("SSH-2.0 x\r\n\r\n", &h)));
    TEST_ASSERT_EQUAL(static_cast<int>(HeadError::BadStatusLine), static_cast<int>(parseHead("HTTP/1.1 20\r\n\r\n", &h)));
    TEST_ASSERT_EQUAL(static_cast<int>(HeadError::BadStatusLine), static_cast<int>(parseHead("HTTP/1.1 2000\r\n\r\n", &h)));
    TEST_ASSERT_EQUAL(static_cast<int>(HeadError::BadStatusLine), static_cast<int>(parseHead("", &h)));
}

void test_head_headers_any_case_and_blanks() {
    Head h;
    const std::string text =
        "HTTP/1.1 302 Found\r\n"
        "LOCATION :   https://example.com/next  \r\n"
        "content-LENGTH:\t42 \r\n"
        "X-Other: ignored\r\n"
        "no colon here\r\n"
        "\r\n"
        "body-not-read";
    TEST_ASSERT_EQUAL(static_cast<int>(HeadError::Ok), static_cast<int>(parseHead(text, &h)));
    TEST_ASSERT_EQUAL(302, h.code);
    TEST_ASSERT_EQUAL_STRING("https://example.com/next", h.location.c_str());
    TEST_ASSERT_EQUAL(42, h.size);
    TEST_ASSERT_FALSE(h.transferCoded);
}

void test_head_unsized_http10() {
    Head h;
    TEST_ASSERT_EQUAL(static_cast<int>(HeadError::Ok),
                      static_cast<int>(parseHead("HTTP/1.0 200 OK\r\nServer: x\r\n\r\n", &h)));
    TEST_ASSERT_EQUAL(200, h.code);
    TEST_ASSERT_EQUAL(-1, h.size);  // no Content-Length: read to the close
}

void test_head_content_length_refused_when_bad() {
    const char* bad[] = {"junk", "-1", "+5", "12abc", "", "99999999999", "2147483648", "1 2"};
    for (const char* v : bad) {
        Head h;
        const std::string text = std::string("HTTP/1.1 200 OK\r\nContent-Length: ") + v + "\r\n\r\n";
        TEST_ASSERT_EQUAL_MESSAGE(static_cast<int>(HeadError::BadHeader), static_cast<int>(parseHead(text, &h)), v);
    }
    Head h;
    TEST_ASSERT_EQUAL(static_cast<int>(HeadError::Ok),
                      static_cast<int>(parseHead("HTTP/1.1 200 OK\r\nContent-Length: 2147483647\r\n\r\n", &h)));
    TEST_ASSERT_EQUAL(2147483647L, h.size);
}

void test_head_transfer_encoding() {
    Head h;
    TEST_ASSERT_EQUAL(static_cast<int>(HeadError::Ok),
                      static_cast<int>(parseHead("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n", &h)));
    TEST_ASSERT_TRUE(h.transferCoded);

    h = Head();
    TEST_ASSERT_EQUAL(static_cast<int>(HeadError::Ok),
                      static_cast<int>(parseHead("HTTP/1.1 200 OK\r\ntransfer-encoding: Identity\r\n\r\n", &h)));
    TEST_ASSERT_FALSE(h.transferCoded);

    h = Head();
    parseHead("HTTP/1.1 200 OK\r\nTransfer-Encoding: gzip, chunked\r\n\r\n", &h);
    TEST_ASSERT_TRUE(h.transferCoded);
}

void test_head_lf_only_and_long_lines() {
    Head h;
    TEST_ASSERT_EQUAL(static_cast<int>(HeadError::Ok),
                      static_cast<int>(parseHead("HTTP/1.1 301 Moved\nLocation: /x\nContent-Length: 0\n\n", &h)));
    TEST_ASSERT_EQUAL(301, h.code);
    TEST_ASSERT_EQUAL_STRING("/x", h.location.c_str());
    TEST_ASSERT_EQUAL(0, h.size);

    // A header the client reads is bounded: one byte over the limit is refused,
    // exactly the limit is fine.
    const std::string longLocation = "Location: /" + std::string(kMaxHeadLine - 10, 'a');
    h = Head();
    TEST_ASSERT_EQUAL(static_cast<int>(HeadError::LineTooLong),
                      static_cast<int>(parseHead("HTTP/1.1 302 Found\r\n" + longLocation + "\r\n\r\n", &h)));
    const std::string okLocation = "Location: /" + std::string(kMaxHeadLine - 11, 'a');
    h = Head();
    TEST_ASSERT_EQUAL(static_cast<int>(HeadError::Ok),
                      static_cast<int>(parseHead("HTTP/1.1 302 Found\r\n" + okLocation + "\r\n\r\n", &h)));
    TEST_ASSERT_EQUAL(kMaxHeadLine - 10, h.location.size());

    // So is the status line.
    h = Head();
    TEST_ASSERT_EQUAL(static_cast<int>(HeadError::LineTooLong),
                      static_cast<int>(parseHead("HTTP/1.1 200 " + std::string(kMaxHeadLine, 'K') + "\r\n\r\n", &h)));

    // Any other header is skipped whatever its length.
    const std::string longLine = "X-Long: " + std::string(2 * kMaxHeadLine, 'a');
    h = Head();
    TEST_ASSERT_EQUAL(static_cast<int>(HeadError::Ok),
                      static_cast<int>(parseHead("HTTP/1.1 200 OK\r\n" + longLine + "\r\nContent-Length: 7\r\n\r\n", &h)));
    TEST_ASSERT_EQUAL(7, h.size);
}

// The shape of GitHub's release redirect, measured 2026-12-11 (the head the
// first version of this client refused on the device): a 4,204-byte
// Content-Security-Policy line and a 920-byte signed Location, 5,738 bytes.
void test_head_github_release_redirect() {
    const std::string location = "https://release-assets.githubusercontent.com/github-production-release-asset/1?" +
                                 std::string(920 - 79, 'q');
    const std::string text = "HTTP/1.1 302 Found\r\n"
                             "Date: Fri, 11 Dec 2026 21:07:45 GMT\r\n"
                             "Content-Type: text/html; charset=utf-8\r\n"
                             "Location: " + location + "\r\n"
                             "Cache-Control: no-cache\r\n"
                             "Content-Security-Policy: default-src 'none'; " + std::string(4204 - 45, 'c') + "\r\n"
                             "Server: github.com\r\n"
                             "Content-Length: 0\r\n"
                             "\r\n";
    TEST_ASSERT_TRUE(text.size() < kMaxHeadBytes / 2);  // room for GitHub's head to grow
    Head h;
    TEST_ASSERT_EQUAL(static_cast<int>(HeadError::Ok), static_cast<int>(parseHead(text, &h)));
    TEST_ASSERT_EQUAL(302, h.code);
    TEST_ASSERT_EQUAL_STRING(location.c_str(), h.location.c_str());
    TEST_ASSERT_EQUAL(0, h.size);
}

void test_head_stops_at_blank_line() {
    Head h;
    // Anything after the blank line is the body, not headers.
    TEST_ASSERT_EQUAL(static_cast<int>(HeadError::Ok),
                      static_cast<int>(parseHead("HTTP/1.1 200 OK\r\n\r\nContent-Length: junk\r\n", &h)));
    TEST_ASSERT_EQUAL(-1, h.size);
}

void test_request_http10_and_11() {
    const Url port = must("http://example.com:8080/n5.tgc?x=1");
    TEST_ASSERT_EQUAL_STRING(
        "GET /n5.tgc?x=1 HTTP/1.0\r\nHost: example.com:8080\r\nUser-Agent: Tamagotcho\r\n"
        "Connection: close\r\n\r\n",
        buildGetRequest(port, /*http10=*/true).c_str());

    const Url tls = must("https://example.com/a");
    TEST_ASSERT_EQUAL_STRING(
        "GET /a HTTP/1.1\r\nHost: example.com\r\nUser-Agent: Tamagotcho\r\n"
        "Connection: close\r\nAccept-Encoding: identity\r\n\r\n",
        buildGetRequest(tls, /*http10=*/false).c_str());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_parse_url_basics);
    RUN_TEST(test_parse_url_port_and_ipv6);
    RUN_TEST(test_parse_url_refuses);
    RUN_TEST(test_github_release_redirect_survives);
    RUN_TEST(test_redirect_forms);
    RUN_TEST(test_redirect_refuses_scheme_change);
    RUN_TEST(test_redirect_codes);
    RUN_TEST(test_head_status_lines);
    RUN_TEST(test_head_headers_any_case_and_blanks);
    RUN_TEST(test_head_unsized_http10);
    RUN_TEST(test_head_content_length_refused_when_bad);
    RUN_TEST(test_head_transfer_encoding);
    RUN_TEST(test_head_lf_only_and_long_lines);
    RUN_TEST(test_head_github_release_redirect);
    RUN_TEST(test_head_stops_at_blank_line);
    RUN_TEST(test_request_http10_and_11);
    return UNITY_END();
}
