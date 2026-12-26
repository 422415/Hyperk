#pragma once
#include <cstring>
// Stand in for the library to check the bytes passed and the digest comparison.
struct mbedtls_sha256_context { size_t bytes; };
inline void mbedtls_sha256_init(mbedtls_sha256_context* c) { c->bytes=0; }
inline int mbedtls_sha256_starts(mbedtls_sha256_context*,int) { return 0; }
inline int mbedtls_sha256_update(mbedtls_sha256_context* c, const unsigned char*, size_t n) {
    c->bytes+=n;
    return 0;
}
inline int mbedtls_sha256_finish(mbedtls_sha256_context* c, unsigned char* bytes) {
    std::memset(bytes,0xaa,32);
    return c->bytes==4 ? 0 : -1;
}
inline void mbedtls_sha256_free(mbedtls_sha256_context*) {}
