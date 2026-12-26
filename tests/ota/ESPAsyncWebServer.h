#pragma once
#include <Arduino.h>
#include <functional>
#include <map>
constexpr int HTTP_POST=2;
struct AsyncWebServerResponse { void addHeader(const char*,const char*) {} };
struct Header { String text; const String& value() const { return text; } };
struct AsyncWebServerRequest {
    bool authorized = true;
    int code = 0;
    AsyncWebServerResponse reply;
    std::function<void()> disconnect;
    std::map<String,bool> attrs;
    std::map<String,Header> headers{
        {"hyperk-ota-firmware-size", {"4"}},
        {"hyperk-ota-firmware-name", {"OTA_Hyperk_test_" PIO_ENV_NAME ".bin"}}
    };
    const Header* getHeader(const String& key) const { return headers.count(key) ? &headers.at(key) : nullptr; }
    void setAttribute(const String& k,bool v) { attrs[k]=v; }
    bool hasAttribute(const String& k) const { return attrs.count(k)>0; }
    bool getAttribute(const String& k,bool d) const { return hasAttribute(k) ? attrs.at(k) : d; }
    void onDisconnect(std::function<void()> fn) { disconnect=fn; }
    AsyncWebServerResponse* beginResponse(int c,const char*,const char*) { code=c; return &reply; }
    void send(AsyncWebServerResponse*) {}
};
struct AsyncWebServer {
    void (*complete)(AsyncWebServerRequest*)=nullptr;
    void (*upload)(AsyncWebServerRequest*,String,size_t,uint8_t*,size_t,bool)=nullptr;
    void on(const char*,int,decltype(complete) done,decltype(upload) recv) { complete=done; upload=recv; }
};
