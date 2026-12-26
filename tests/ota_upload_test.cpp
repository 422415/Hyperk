#include <cassert>
#include <iostream>
#include <Update.h>
#include <esp_ota_ops.h>
#include "ota.h"
#include "web_server.h"
#include "manager.h"

int reboots=0;
bool managerRebootPending() { return reboots != 0; }
void managerScheduleReboot(uint32_t) { ++reboots; }
bool authorizeSettings(AsyncWebServerRequest* r,bool challenge) {
    if (!r->authorized && challenge) r->code=401;
    return r->authorized;
}

int main() {
    AsyncWebServer server;
    otaUpdateHandler(server);
    uint8_t data[4]={0xe9,1,2,3};
    using Request=AsyncWebServerRequest;
    auto upload=[&](Request& r) { server.upload(&r,"",0,data,4,true); server.complete(&r); };
    otaCheckBoot(true);
    assert(rollbacks == 1 && !confirmations);
    otaCheckLoop(false);
    nowMs += 30001;
    otaCheckLoop(false);
    assert(!confirmations); // Failed rollback must not automatically accept broken settings.
    otaCheckBoot(false);
    otaCheckLoop(true);
    nowMs += 31000;
    otaCheckLoop(true);
    Request pending;
    upload(pending);
    assert(otaPending() && pending.code==409 && !Update.installs);
    bootSlot = 2;
    assert(!otaConfirmRunning() && !confirmations);
    bootSlot = 1;
    assert(otaConfirmRunning() && confirmations==1); // Intentional settings restart
    otaCheckBoot(false);
    nowMs = UINT32_MAX - 5000;
    otaCheckLoop(false);
    nowMs += 29999;
    otaCheckLoop(false);
    assert(otaPending() && confirmations==1);
    ++nowMs;
    otaCheckLoop(false);
    assert(!otaPending() && confirmations==2);
    Request empty, denied, refused, wrong, badWrite, badEnd, interrupted, other, good;
    server.complete(&empty);
    assert(empty.code==400 && !otaBusy());
    denied.authorized=false;
    upload(denied);
    assert(denied.code==401 && !otaBusy());
    Update.refuse=true;
    upload(refused);
    Update.refuse=false;
    assert(refused.code==400 && !otaBusy());
    wrong.headers["hyperk-ota-sha256"].text=String(64,'b');
    upload(wrong);
    Update.failWrite=true;
    upload(badWrite);
    Update.failWrite=false;
    Update.failEnd=true;
    upload(badEnd);
    Update.failEnd=false;
    assert(wrong.code==400 && badWrite.code==400 && badEnd.code==400 && !otaBusy());
    server.upload(&interrupted,"",0,data,2,false);
    upload(other);
    assert(other.code==409 && otaBusy() && Update.isRunning());
    interrupted.disconnect();
    assert(!otaBusy() && !Update.isRunning() && !reboots && !Update.installs);
    good.headers["hyperk-ota-sha256"].text=String(64,'A');
    server.upload(&good,"",0,data,2,false);
    server.upload(&good,"",2,data+2,2,true);
    assert(reboots==1 && otaBusy() && !otaConfirmRunning());
    Request overlap, after;
    upload(overlap);
    assert(overlap.code==409 && Update.installs==1);
    server.complete(&good);
    good.disconnect();
    upload(after);
    assert(good.code==200 && after.code==409 && Update.installs==1 && reboots==1 && otaBusy());
    assert(confirmations==2);
    std::cout << "OTA pending verification, rollback, interruption, overlap, digest and retry passed\n";
}
