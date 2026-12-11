// Native tests for the Wi-Fi portal's pure helpers (src/portal): the Wi-Fi QR
// payload, the QR version, the page language and the deck-list language, the
// request guard (Host/Origin/Referer) and the URL the page may download from.
#include <unity.h>

#include <cstring>
#include <string>

#include "portal/PortalGuard.h"
#include "portal/PortalLogic.h"
#include "portal/PortalText.h"

using namespace tgc;

void setUp() {}
void tearDown() {}

void test_wifi_qr_escape() {
    TEST_ASSERT_EQUAL_STRING("Tamagotcho-A1B2", wifiQrEscape("Tamagotcho-A1B2").c_str());
    TEST_ASSERT_EQUAL_STRING("", wifiQrEscape("").c_str());
    // Every reserved character gets one backslash, in place.
    TEST_ASSERT_EQUAL_STRING("a\\;b\\,c\\:d\\\"e\\\\f", wifiQrEscape("a;b,c:d\"e\\f").c_str());
    TEST_ASSERT_EQUAL_STRING("\\;\\;", wifiQrEscape(";;").c_str());
    // Spaces, UTF-8 and other punctuation pass through unchanged.
    TEST_ASSERT_EQUAL_STRING("Café Wi-Fi 5G!", wifiQrEscape("Café Wi-Fi 5G!").c_str());
}

void test_wifi_qr_payload() {
    TEST_ASSERT_EQUAL_STRING("WIFI:T:nopass;S:Tamagotcho-A1B2;;",
                             wifiQrOpenNetwork("Tamagotcho-A1B2").c_str());
    TEST_ASSERT_EQUAL_STRING("WIFI:T:nopass;S:my\\;net\\:5;;", wifiQrOpenNetwork("my;net:5").c_str());
}

void test_qr_version() {
    TEST_ASSERT_EQUAL(1, qrVersionForBytes(0));
    TEST_ASSERT_EQUAL(1, qrVersionForBytes(17));
    TEST_ASSERT_EQUAL(2, qrVersionForBytes(18));
    // The device's texts: the AP join string (33 bytes since the SSID is
    // "Tamagotcho-XXXX": one byte over version 2) and the URLs.
    TEST_ASSERT_EQUAL(3, qrVersionForBytes(std::string("WIFI:T:nopass;S:Tamagotcho-A1B2;;").size()));
    TEST_ASSERT_EQUAL(29, qrModules(3));
    TEST_ASSERT_EQUAL(2, qrVersionForBytes(std::string("http://192.168.4.1/").size()));
    TEST_ASSERT_EQUAL(2, qrVersionForBytes(std::string("http://192.168.100.200/").size()));
    TEST_ASSERT_EQUAL(3, qrVersionForBytes(33));
    TEST_ASSERT_EQUAL(10, qrVersionForBytes(271));
    TEST_ASSERT_EQUAL(0, qrVersionForBytes(272));
    TEST_ASSERT_EQUAL(25, qrModules(2));
    TEST_ASSERT_EQUAL(21, qrModules(1));
}

void test_preferred_language() {
    TEST_ASSERT_EQUAL_STRING("es-ES", preferredLanguage("es-ES,es;q=0.9,en;q=0.8").c_str());
    TEST_ASSERT_EQUAL_STRING("en", preferredLanguage("fr;q=0.5, en;q=0.9").c_str());
    // q defaults to 1; the first entry wins a tie.
    TEST_ASSERT_EQUAL_STRING("de", preferredLanguage("fr;q=0.5, en;q=0.9 ,de").c_str());
    TEST_ASSERT_EQUAL_STRING("fr", preferredLanguage("fr, en").c_str());
    // "*", q=0 and malformed entries are skipped.
    TEST_ASSERT_EQUAL_STRING("en", preferredLanguage("*, es;q=0, en;q=0.1").c_str());
    TEST_ASSERT_EQUAL_STRING("en", preferredLanguage("es;q=2, en;q=0.2").c_str());
    TEST_ASSERT_EQUAL_STRING("en", preferredLanguage("e<s, en;q=0.3").c_str());
    TEST_ASSERT_EQUAL_STRING("", preferredLanguage("").c_str());
    TEST_ASSERT_EQUAL_STRING("", preferredLanguage(nullptr).c_str());
    TEST_ASSERT_EQUAL_STRING("", preferredLanguage("*").c_str());
    TEST_ASSERT_EQUAL_STRING("", preferredLanguage(",,;q=1").c_str());
    // Over-long tags are refused rather than cut.
    TEST_ASSERT_EQUAL_STRING("en", preferredLanguage("x-abcdefghijklmnop, en;q=0.5").c_str());
    // q with three decimals, upper-case Q and extra parameters.
    TEST_ASSERT_EQUAL_STRING("pt", preferredLanguage("en;q=0.001, pt;Q=0.002;x=y").c_str());
}

void test_page_lang() {
    // The device's own language wins.
    TEST_ASSERT_EQUAL_STRING("es", portalPageLang("es", "en", "en-US"));
    TEST_ASSERT_EQUAL_STRING("en", portalPageLang("en", "es", "es-ES"));
    TEST_ASSERT_EQUAL_STRING("en", portalPageLang("xx", nullptr, "es"));
    // No device language: the hint, then the browser.
    TEST_ASSERT_EQUAL_STRING("es", portalPageLang("", "es-MX", "en"));
    TEST_ASSERT_EQUAL_STRING("en", portalPageLang("", "EN", "es"));
    TEST_ASSERT_EQUAL_STRING("es", portalPageLang("", "fr", "fr-FR,es;q=0.7,en;q=0.5"));
    TEST_ASSERT_EQUAL_STRING("es", portalPageLang(nullptr, nullptr, "es-419"));
    TEST_ASSERT_EQUAL_STRING("en", portalPageLang("", "", "de-DE,en-GB;q=0.8,es;q=0.6"));
    // "est" (Estonian) only starts like "es"; nothing usable -> English.
    TEST_ASSERT_EQUAL_STRING("en", portalPageLang("", "", "est, de"));
    TEST_ASSERT_EQUAL_STRING("en", portalPageLang(nullptr, nullptr, nullptr));
}

void test_catalog_order_lang() {
    TEST_ASSERT_EQUAL_STRING("es", catalogOrderLang("es", "en", "fr").c_str());
    TEST_ASSERT_EQUAL_STRING("en", catalogOrderLang("", "en", "fr").c_str());
    TEST_ASSERT_EQUAL_STRING("fr-FR", catalogOrderLang("", "", "fr-FR,es;q=0.5").c_str());
    TEST_ASSERT_EQUAL_STRING("", catalogOrderLang(nullptr, nullptr, nullptr).c_str());
}

void test_rssi_quality() {
    TEST_ASSERT_EQUAL(3, rssiQuality(-40));
    TEST_ASSERT_EQUAL(3, rssiQuality(-55));
    TEST_ASSERT_EQUAL(2, rssiQuality(-56));
    TEST_ASSERT_EQUAL(2, rssiQuality(-67));
    TEST_ASSERT_EQUAL(1, rssiQuality(-68));
    TEST_ASSERT_EQUAL(1, rssiQuality(-75));
    TEST_ASSERT_EQUAL(0, rssiQuality(-76));
    TEST_ASSERT_EQUAL(0, rssiQuality(-100));
}

// The Host header must name the device's own address: that is what stops DNS
// rebinding (a page makes its own name resolve here, then reads the JSON or the
// progress). Setup mode answers to the access point's address only; home mode
// to the station IP and the mDNS name.
void test_portal_host_allowed() {
    static const char* const kSetup[] = {"192.168.4.1"};
    static const char* const kHome[] = {"192.168.1.50", "tamagotcho.local"};
    TEST_ASSERT_TRUE(portalHostAllowed("192.168.4.1", kSetup, 1));
    TEST_ASSERT_TRUE(portalHostAllowed("192.168.4.1:80", kSetup, 1));
    // No Host header at all is an HTTP/1.0 client (curl --http1.0), not a page.
    TEST_ASSERT_TRUE(portalHostAllowed("", kSetup, 1));
    TEST_ASSERT_TRUE(portalHostAllowed(nullptr, kSetup, 1));
    TEST_ASSERT_FALSE(portalHostAllowed("192.168.4.1:8080", kSetup, 1));
    TEST_ASSERT_FALSE(portalHostAllowed("evil.example", kSetup, 1));
    TEST_ASSERT_FALSE(portalHostAllowed("192.168.4.1.evil.example", kSetup, 1));
    TEST_ASSERT_FALSE(portalHostAllowed("192.168.4.10", kSetup, 1));
    TEST_ASSERT_FALSE(portalHostAllowed("evil.example/192.168.4.1", kSetup, 1));
    // Home mode: the station IP, and the mDNS name in any case, with a port of
    // 80 and a trailing dot (a fully qualified name).
    TEST_ASSERT_TRUE(portalHostAllowed("192.168.1.50", kHome, 2));
    TEST_ASSERT_TRUE(portalHostAllowed("TAMAGOTCHO.local", kHome, 2));
    TEST_ASSERT_TRUE(portalHostAllowed("tamagotcho.local.", kHome, 2));
    TEST_ASSERT_TRUE(portalHostAllowed("tamagotcho.local:80", kHome, 2));
    TEST_ASSERT_TRUE(portalHostAllowed("192.168.1.50:80", kHome, 2));
    TEST_ASSERT_FALSE(portalHostAllowed("tamagotcho.local:81", kHome, 2));
    TEST_ASSERT_FALSE(portalHostAllowed("192.168.1.51", kHome, 2));
    TEST_ASSERT_FALSE(portalHostAllowed("tamagotcho.local.evil.example", kHome, 2));
    // A stale mDNS name while mDNS is off: the caller passes setup's list.
    TEST_ASSERT_FALSE(portalHostAllowed("tamagotcho.local", kSetup, 1));
}

// Everything that changes something is a POST, and a browser sends the Origin
// of the page that made it: only this portal's own page may.
void test_portal_origin_allowed() {
    static const char* const kHome[] = {"192.168.1.50", "tamagotcho.local"};
    // The page's own forms and its POST /time script.
    TEST_ASSERT_TRUE(portalOriginAllowed("http://192.168.1.50", nullptr, kHome, 2));
    TEST_ASSERT_TRUE(portalOriginAllowed("http://192.168.1.50:80", nullptr, kHome, 2));
    TEST_ASSERT_TRUE(portalOriginAllowed("http://Tamagotcho.local", "http://x/", kHome, 2));
    // Another site, a sandboxed page, or a scheme the portal does not serve.
    TEST_ASSERT_FALSE(portalOriginAllowed("http://evil.example", nullptr, kHome, 2));
    TEST_ASSERT_FALSE(portalOriginAllowed("null", nullptr, kHome, 2));
    TEST_ASSERT_FALSE(portalOriginAllowed("https://192.168.1.50", nullptr, kHome, 2));
    TEST_ASSERT_FALSE(portalOriginAllowed("http://192.168.1.50.evil.example", nullptr, kHome, 2));
    TEST_ASSERT_FALSE(portalOriginAllowed("http://evil.example/192.168.1.50", nullptr, kHome, 2));
    TEST_ASSERT_FALSE(portalOriginAllowed("http://u:p@192.168.1.50", nullptr, kHome, 2));
    // No Origin (an older browser): the Referer's host decides, path ignored.
    TEST_ASSERT_TRUE(portalOriginAllowed(nullptr, "http://192.168.1.50/", kHome, 2));
    TEST_ASSERT_TRUE(portalOriginAllowed("", "http://tamagotcho.local/#adv", kHome, 2));
    TEST_ASSERT_FALSE(portalOriginAllowed(nullptr, "http://evil.example/x", kHome, 2));
    TEST_ASSERT_FALSE(portalOriginAllowed("", "https://192.168.1.50/", kHome, 2));
    // With both, the Origin is the browser's answer and must match.
    TEST_ASSERT_FALSE(portalOriginAllowed("http://evil.example", "http://192.168.1.50/", kHome, 2));
    // Neither: curl, an old browser, or a script that gains nothing by lying.
    TEST_ASSERT_TRUE(portalOriginAllowed(nullptr, nullptr, kHome, 2));
    TEST_ASSERT_TRUE(portalOriginAllowed("", "", kHome, 2));
}

// The URL of "download from a URL" is split here, so no decoded CR or LF (the
// form's %0d%0a) can reach the HTTP client's request line.
void test_parse_portal_url() {
    PortalUrl u;
    TEST_ASSERT_TRUE(parsePortalUrl("http://192.168.1.10/n5-en.tgc", &u));
    TEST_ASSERT_EQUAL_STRING("192.168.1.10", u.host.c_str());
    TEST_ASSERT_EQUAL(80, u.port);
    TEST_ASSERT_EQUAL_STRING("/n5-en.tgc", u.path.c_str());
    TEST_ASSERT_EQUAL_STRING("n5-en.tgc", u.name.c_str());
    TEST_ASSERT_TRUE(parsePortalUrl("http://example.com:8080/a/b.TGC", &u));
    TEST_ASSERT_EQUAL(8080, u.port);
    TEST_ASSERT_EQUAL_STRING("b.TGC.tgc", u.name.c_str());  // ".tgc" is the only suffix
    TEST_ASSERT_TRUE(parsePortalUrl("http://example.com:8080/a/b.tgc?x=1#y", &u));
    TEST_ASSERT_EQUAL(8080, u.port);
    TEST_ASSERT_EQUAL_STRING("/a/b.tgc", u.path.c_str());
    TEST_ASSERT_EQUAL_STRING("b.tgc", u.name.c_str());
    // No path, an empty last segment and a name without ".tgc".
    TEST_ASSERT_TRUE(parsePortalUrl("http://example.com", &u));
    TEST_ASSERT_EQUAL_STRING("/", u.path.c_str());
    TEST_ASSERT_EQUAL_STRING("download.tgc", u.name.c_str());
    TEST_ASSERT_TRUE(parsePortalUrl("http://example.com/decks/", &u));
    TEST_ASSERT_EQUAL_STRING("download.tgc", u.name.c_str());
    TEST_ASSERT_TRUE(parsePortalUrl("http://example.com/decks/n5", &u));
    TEST_ASSERT_EQUAL_STRING("n5.tgc", u.name.c_str());
    // Another scheme, no host, userinfo, a bad port.
    TEST_ASSERT_FALSE(parsePortalUrl("https://example.com/n5.tgc", &u));
    TEST_ASSERT_FALSE(parsePortalUrl("ftp://example.com/n5.tgc", &u));
    TEST_ASSERT_FALSE(parsePortalUrl("http:///n5.tgc", &u));
    TEST_ASSERT_FALSE(parsePortalUrl("http://user@example.com/n5.tgc", &u));
    TEST_ASSERT_FALSE(parsePortalUrl("http://user:pw@example.com/n5.tgc", &u));
    TEST_ASSERT_FALSE(parsePortalUrl("http://example.com:0/n5.tgc", &u));
    TEST_ASSERT_FALSE(parsePortalUrl("http://example.com:/n5.tgc", &u));
    TEST_ASSERT_FALSE(parsePortalUrl("http://example.com:65536/n5.tgc", &u));
    TEST_ASSERT_FALSE(parsePortalUrl("http://example.com:8x/n5.tgc", &u));
    // The review's request-line injection: the form decodes %0d%0a before the
    // portal sees it, and the decoded CR and LF are refused (isHttpUrl). Left
    // encoded, the bytes reach HTTPClient as the escapes, not as a request line.
    TEST_ASSERT_FALSE(parsePortalUrl(
        "http://192.168.1.1/x\r\nX-Evil: 1\r\n\r\nPOST /apply HTTP/1.1\r\nHost: r\r\n\r\n/z.tgc", &u));
    TEST_ASSERT_TRUE(parsePortalUrl(
        "http://192.168.1.1/x%0d%0aX-Evil:%201%0d%0a%0d%0aPOST%20/apply%20HTTP/1.1%0d%0aHost:%20"
        "r%0d%0a%0d%0a/z.tgc",
        &u));
    TEST_ASSERT_EQUAL_STRING("z.tgc", u.name.c_str());
    TEST_ASSERT_FALSE(parsePortalUrl("http://example.com/a b.tgc", &u));
    TEST_ASSERT_FALSE(parsePortalUrl("http://example.com/a\tb.tgc", &u));
    TEST_ASSERT_FALSE(parsePortalUrl("http://example.com/a\x7f" "b.tgc", &u));
    TEST_ASSERT_FALSE(parsePortalUrl("http://exa mple.com/n5.tgc", &u));
    // The file-name rule is shared with the deck list (an upload may not hide).
    TEST_ASSERT_FALSE(parsePortalUrl("http://example.com/.hidden.tgc", &u));
    TEST_ASSERT_FALSE(parsePortalUrl("http://example.com/a..b.tgc", &u));
    TEST_ASSERT_FALSE(parsePortalUrl("http://example.com/.tgc", &u));
    // The remote server's path is its own business: only the name is ours.
    TEST_ASSERT_TRUE(parsePortalUrl("http://example.com/a/b/../../x.tgc", &u));
    TEST_ASSERT_EQUAL_STRING("x.tgc", u.name.c_str());
    TEST_ASSERT_FALSE(parsePortalUrl("http://example.com/" + std::string(60, 'a') + ".tgc", &u));
    TEST_ASSERT_FALSE(parsePortalUrl("", &u));
    TEST_ASSERT_FALSE(parsePortalUrl("http://example.com/n5.tgc", nullptr));
}

// Every page string exists in both tables and the Spanish one translates all
// of them (a string left out of makeSpanish() would show English on a Spanish
// page). The table is a plain struct of string pointers, so walk it as one.
void test_page_text_complete() {
    static_assert(sizeof(PortalText) % sizeof(const char*) == 0, "PortalText holds only strings");
    constexpr size_t n = sizeof(PortalText) / sizeof(const char*);
    const PortalText& en = portalText("en");
    const PortalText& es = portalText("es");
    TEST_ASSERT_TRUE(&en != &es);
    TEST_ASSERT_TRUE(&portalText(nullptr) == &en);
    TEST_ASSERT_TRUE(&portalText("fr") == &en);
    const char* const* a = reinterpret_cast<const char* const*>(&en);
    const char* const* b = reinterpret_cast<const char* const*>(&es);
    for (size_t i = 0; i < n; ++i) {
        TEST_ASSERT_NOT_NULL(a[i]);
        TEST_ASSERT_NOT_NULL(b[i]);
        if (std::strcmp(a[i], b[i]) == 0) {
            char msg[160];
            snprintf(msg, sizeof msg, "untranslated string %u: \"%s\"", (unsigned)i, a[i]);
            TEST_FAIL_MESSAGE(msg);
        }
    }
    TEST_ASSERT_EQUAL_STRING("es", es.htmlLang);
    TEST_ASSERT_EQUAL_STRING("Guardar", es.save);
}

static int countConversions(const char* f) {
    int n = 0;
    for (const char* p = std::strchr(f, '%'); p; p = std::strchr(p + 2, '%')) {
        if (p[1] == '%') continue;
        ++n;
        if (p[1] == '\0') break;
    }
    return n;
}

// The footer's templates take exactly the arguments pageFooter() passes (the
// version; the six credits), in every language: a missing or extra "%s"
// would read garbage.
void test_page_footer_formats() {
    for (const char* lang : {"en", "es"}) {
        const PortalText& t = portalText(lang);
        TEST_ASSERT_EQUAL(1, countConversions(t.footVersionFmt));
        TEST_ASSERT_NOT_NULL(std::strstr(t.footVersionFmt, "%s"));
        TEST_ASSERT_EQUAL(6, countConversions(t.footDecksFmt));
        int s = 0;
        for (const char* p = std::strstr(t.footDecksFmt, "%s"); p; p = std::strstr(p + 2, "%s")) ++s;
        TEST_ASSERT_EQUAL(6, s);
    }
}

// The delete notices take what handleDelete()'s notice passes: the deck name,
// then (once its progress went) the number of kanji forgotten, in that order.
void test_page_delete_formats() {
    for (const char* lang : {"en", "es"}) {
        const PortalText& t = portalText(lang);
        TEST_ASSERT_EQUAL(1, countConversions(t.deletedFmt));
        TEST_ASSERT_NOT_NULL(std::strstr(t.deletedFmt, "%s"));
        TEST_ASSERT_EQUAL(2, countConversions(t.deletedProgressFmt));
        const char* name = std::strstr(t.deletedProgressFmt, "%s");
        const char* count = std::strstr(t.deletedProgressFmt, "%u");
        TEST_ASSERT_NOT_NULL(name);
        TEST_ASSERT_NOT_NULL(count);
        TEST_ASSERT_TRUE(name < count);
        TEST_ASSERT_EQUAL(0, countConversions(t.deleteConfirm));  // a plain JS confirm()
    }
}

// Advanced > Device firmware (docs/ota.md §3.8) takes what appendFirmware()
// passes: the version, then the build environment; the newer version; the
// default manifest URL. The notices are plain text.
void test_page_firmware_formats() {
    for (const char* lang : {"en", "es"}) {
        const PortalText& t = portalText(lang);
        TEST_ASSERT_EQUAL(2, countConversions(t.fwRunningFmt));
        const char* first = std::strstr(t.fwRunningFmt, "%s");
        TEST_ASSERT_NOT_NULL(first);
        TEST_ASSERT_NOT_NULL(std::strstr(first + 2, "%s"));
        TEST_ASSERT_EQUAL(1, countConversions(t.fwAvailableFmt));
        TEST_ASSERT_NOT_NULL(std::strstr(t.fwAvailableFmt, "%s"));
        TEST_ASSERT_EQUAL(1, countConversions(t.fwUrlDefaultFmt));
        TEST_ASSERT_NOT_NULL(std::strstr(t.fwUrlDefaultFmt, "%s"));
        for (const char* plain : {t.fwNoOta, t.fwUrlSaved, t.fwUrlBad, t.fwTitle})
            TEST_ASSERT_EQUAL(0, countConversions(plain));
    }
}

// The microSD card's lines (docs/microsd.md §3.7) take what the page passes:
// the card's free space ("28.1 GB"); its free space and size, in that order.
// The rest are plain text.
void test_page_card_formats() {
    for (const char* lang : {"en", "es"}) {
        const PortalText& t = portalText(lang);
        TEST_ASSERT_EQUAL(1, countConversions(t.cardFreeFmt));
        TEST_ASSERT_NOT_NULL(std::strstr(t.cardFreeFmt, "%s"));
        TEST_ASSERT_EQUAL(2, countConversions(t.cardSpaceFmt));
        const char* first = std::strstr(t.cardSpaceFmt, "%s");
        TEST_ASSERT_NOT_NULL(first);
        TEST_ASSERT_NOT_NULL(std::strstr(first + 2, "%s"));
        for (const char* plain : {t.cardUnreadable, t.cardRemoved, t.placeCard, t.placeDevice,
                                  t.progressCardNote})
            TEST_ASSERT_EQUAL(0, countConversions(plain));
    }
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_wifi_qr_escape);
    RUN_TEST(test_wifi_qr_payload);
    RUN_TEST(test_qr_version);
    RUN_TEST(test_preferred_language);
    RUN_TEST(test_page_lang);
    RUN_TEST(test_catalog_order_lang);
    RUN_TEST(test_rssi_quality);
    RUN_TEST(test_portal_host_allowed);
    RUN_TEST(test_portal_origin_allowed);
    RUN_TEST(test_parse_portal_url);
    RUN_TEST(test_page_text_complete);
    RUN_TEST(test_page_footer_formats);
    RUN_TEST(test_page_card_formats);
    RUN_TEST(test_page_delete_formats);
    RUN_TEST(test_page_firmware_formats);
    return UNITY_END();
}
