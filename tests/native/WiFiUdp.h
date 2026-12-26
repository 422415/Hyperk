#pragma once
#include <cstdint>
#include <vector>
#include <cstring>

struct WiFiUDP {
    std::vector<uint8_t> bytes;
    size_t cursor = 0;
    int parsePacket() const { return int(bytes.size() - cursor); }
    int read() { return bytes.at(cursor++); }
    int read(uint8_t* dst, int n) {
        std::memcpy(dst, bytes.data() + cursor, n);
        cursor += n;
        return n;
    }
    int remoteIP() { return 0; }
    int remotePort() { return 0; }
    void beginPacket(int, int) {}
    void write(uint8_t*, size_t) {}
    void endPacket() {}
};
