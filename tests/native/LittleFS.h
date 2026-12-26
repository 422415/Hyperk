#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>

// In-memory files let the tests interrupt either write or rename.
struct File {
    std::string* data;
    size_t limit, position = 0;
    explicit operator bool() const { return data != nullptr; }
    size_t size() const { return data->size(); }
    int read() { return position < size() ? (unsigned char)data->at(position++) : -1; }
    size_t readBytes(char* buf, size_t n) {
        n = std::min(size() - position, n);
        std::memcpy(buf, data->data() + position, n);
        position += n;
        return n;
    }
    size_t write(const uint8_t* buf, size_t n) {
        n = std::min(limit - size(), n);
        data->append(reinterpret_cast<const char*>(buf), n);
        return n;
    }
    size_t write(uint8_t c) { return write(&c, 1); }
    void flush() {}
    void close() {}
};
struct TestFS {
    std::map<std::string, std::string> files;
    size_t writeLimit = SIZE_MAX;
    std::string failRename;
    bool mountOk = true;
    int formats = 0;
    bool begin() { return mountOk; }
    bool format() { ++formats; mountOk=true; files.clear(); return true; }
    bool exists(const char* path) { return files.count(path) != 0; }
    bool remove(const char* path) { return files.erase(path) != 0; }
    File open(const char* path, const char* mode) {
        if (*mode == 'w') files[path].clear();
        return {exists(path) ? &files.at(path) : nullptr, writeLimit};
    }
    bool rename(const char* from, const char* to) {
        if (!exists(from) || from == failRename) return false;
        files[to] = files.at(from);
        return remove(from);
    }
};
inline TestFS LittleFS;
