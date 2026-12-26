#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#define PIO_ENV_NAME "esp32-test"
#define CONFIG_APP_ROLLBACK_ENABLE 1
inline uint32_t nowMs = 0;
inline uint32_t millis() { return nowMs; }
struct String : std::string {
    using std::string::string;
    String(const std::string& s) : std::string(s) {}
    explicit String(long n) : std::string(std::to_string(n)) {}
    long toInt() const { return std::strtol(c_str(), nullptr, 10); }
    void toLowerCase() { for (auto& c : *this) c = char(std::tolower((unsigned char)c)); }
    bool startsWith(const String& s) const { return find(s) == 0; }
    bool endsWith(const String& s) const { return size() >= s.size() && compare(size()-s.size(), s.size(), s)==0; }
    bool equalsIgnoreCase(String s) const { String copy(*this); copy.toLowerCase(); s.toLowerCase(); return copy == s; }
};
