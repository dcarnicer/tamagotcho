#pragma once
// Streaming SHA-256 for the firmware: download checks (platform/NetFetch.cpp),
// installed deck files (platform/PackHash.h) and card copies
// (platform/Storage.cpp). Arduino-ESP32 4 / ESP-IDF 6 ship mbedTLS 4, whose
// public crypto API is PSA; the old mbedtls_sha256_* functions are private
// there. The PSA driver runs on the ESP32-S3's SHA accelerator.
// Arduino/ESP32 only; not part of the native build.
#include <psa/crypto.h>
#include <stddef.h>
#include <stdint.h>

namespace tgc {

class Sha256 {
public:
    // psa_crypto_init() is idempotent; calling it here keeps the class usable
    // whether or not the framework already initialised PSA at boot.
    Sha256() {
        ok_ = psa_crypto_init() == PSA_SUCCESS &&
              psa_hash_setup(&op_, PSA_ALG_SHA_256) == PSA_SUCCESS;
    }
    ~Sha256() { psa_hash_abort(&op_); }
    Sha256(const Sha256&) = delete;
    Sha256& operator=(const Sha256&) = delete;

    // Each step returns false once any step has failed; finish() then fails
    // too, so a caller never compares an unwritten digest.
    bool update(const uint8_t* p, size_t n) {
        if (ok_ && n) ok_ = psa_hash_update(&op_, p, n) == PSA_SUCCESS;
        return ok_;
    }
    bool finish(uint8_t out[32]) {
        size_t len = 0;
        if (ok_) ok_ = psa_hash_finish(&op_, out, 32, &len) == PSA_SUCCESS && len == 32;
        return ok_;
    }
    bool ok() const { return ok_; }

private:
    psa_hash_operation_t op_ = PSA_HASH_OPERATION_INIT;
    bool ok_ = false;
};

}  // namespace tgc
