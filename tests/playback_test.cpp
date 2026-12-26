#include <cassert>
#include <iostream>
#include "WiFiUdp.h"
#include "driver/ledc.h"
#include "soc/ledc_struct.h"
#include "analog_calibration.h"
#include "analog_demo.h"
#include "leds.h"
#include "manager.h"
#include "udp_receiver.h"
#include "volatile_state.h"

AppConfig settings;
namespace Config { const AppConfig& cfg = settings; }
namespace Mdns { void endMDNS() {} }
bool rebooted = false;
void rebootDevice() { rebooted = true; }

uint32_t duty(unsigned channel) { return LEDC.channel_group[0].channel[channel].duty.duty; }
void send(void (*handler)(WiFiUDP&), std::vector<uint8_t> packet, uint32_t address = 1) {
    WiFiUDP udp{packet};
    udp.address = address;
    handler(udp);
    assert(!udp.parsePacket());
}
const std::vector<uint8_t> blue16 = {0x41,1,0x0c,1,0,0,0,0,0,6,0,0,0,0,255,255};
const std::vector<uint8_t> blue8  = {0x41,1,0x0b,1,0,0,0,0,0,3,0,0,255};

void checkPlayback(bool off) {
    settings.led.standbyOff = off;
    Leds::applyLedConfig();
    managerLoop();
    assert(duty(0) == (off ? 0u : 16380u));
    send(handleDDP, blue16);
    assert(duty(2) == 16380 && Volatile::state.live && Volatile::state.relayEnabled);
    const auto writes = relayWrites;
    managerScheduleApplyConfig();
    managerLoop();
    assert(Volatile::state.live && duty(2) == 16380 && relayWrites == writes);
    nowMs += 250;
    Volatile::updateBrightness(255);
    managerLoop();
    assert(Volatile::state.live && Volatile::state.relayEnabled);
    assert(duty(0) == 0 && duty(2) == 16380 && relayWrites == writes);
    send(handleDDP, blue16);
    assert(duty(2) == 65520);

    const auto frames = stats.renderedFrames;
    Volatile::updateBrightness(127);
    managerLoop();
    assert(stats.renderedFrames == frames && duty(2) == 65520 && relayWrites == writes);
    send(handleDDP, blue8);
    assert(duty(2) == 32760);
    // A packet can arrive ahead of the next manager loop.
    Volatile::updateBrightness(63);
    send(handleDDP, blue16);
    managerLoop();
    assert(duty(2) == 16380 && duty(0) == 0 && relayWrites == writes);

    nowMs += 6499;
    Volatile::updateBrightness(255);
    managerLoop();
    assert(Volatile::state.live && duty(2) == 16380);
    ++nowMs;
    managerLoop();
    assert(!Volatile::state.live && Volatile::state.brightness == 63);
    assert(Volatile::state.relayEnabled == !off && duty(2) == 0);
    assert(duty(0) == (off ? 0u : 16380u));
}

void checkAddon() {
    auto& led = settings.led;
    led.addonBrightness = true;
    led.standbyOff = true;
    Leds::applyLedConfig();
    managerLoop();
    assert(selectedTimer.duty_resolution == 12 && selectedTimer.freq_hz == 19531);
    auto partial = blue16;
    partial[0] = 0x40;
    send(handleDDP, partial);
    managerLoop();
    assert(!Volatile::state.live && Volatile::state.brightness == 63 && duty(2) == 0);
    send(handleDDP, blue16);
    assert(duty(2) == 65520 && Volatile::state.brightness == 255);
    Volatile::updateBrightness(0);
    send(handleDDP, blue16);
    assert(duty(2) == 0 && Volatile::state.brightness == 0);
    nowMs += 6500;
    managerLoop();
    assert(!Volatile::state.live && Volatile::state.brightness == 63);
    send(handleDDP, blue8);
    assert(duty(2) == 16380);

    led.analog.precision = true;
    led.analog.fadeMs = 16;
    Leds::applyLedConfig();
    managerLoop();
    assert(selectedTimer.duty_resolution == 13 && selectedTimer.freq_hz == 9765);
    assert(Volatile::state.live && duty(2) == 32764);
    nowMs += 6500;
    managerLoop();
    nowMs = UINT32_MAX - 4;
    send(handleDDP, blue16);
    auto red = blue16;
    red[10] = red[11] = 255;
    red[14] = red[15] = 0;
    send(handleDDP, red);
    assert(duty(0) == 0 && duty(2) == 131056);
    nowMs += 8;
    managerLoop();
    assert(duty(0) == 65529 && duty(2) == 65529);
    send(handleDDP, blue16);
    nowMs += 8;
    managerLoop();
    assert(duty(0) == 32764 && duty(2) > 98000);
    nowMs += 8;
    managerLoop();
    assert(duty(0) == 0 && duty(2) == 131056);
    Volatile::updateBrightness(0);
    send(handleDDP, red);
    assert(!duty(0) && !duty(2));

    AnalogCalibration::preview({}, 8, 0.1f, 0, 0, 0);
    managerLoop();
    assert(selectedTimer.duty_resolution == 12 && !duty(2) && Volatile::state.relayEnabled);
    const int writes = relayWrites;
    nowMs += 4000;
    managerLoop();
    assert(duty(2) == 1966);
    nowMs += 4000;
    managerLoop();
    assert(!duty(2) && relayWrites == writes);
    AnalogCalibration::stop();
    managerLoop();
    assert(selectedTimer.duty_resolution == 13 && !Volatile::state.relayEnabled);
    Leds::testAnalogLinear({1,2,3,4,5}, true);
    assert(duty(0)==2 && duty(1)==4 && duty(4)==10);
}

void checkReviewFixes() {
    auto& led = settings.led;
    led.analog = {};
    led.standbyOff = true;
    led.senderLock = true;
    led.standbyFadeMs = 600;
    led.numLeds = 2;
    led.phaseSpread = true;
    Leds::applyLedConfig();
    managerLoop();
    const int pins[] = {2,4,12,32,33};
    for (int i=0;i<5;++i) {
        assert(selectedChannels[i].gpio_num == pins[i]);
        assert(selectedChannels[i].hpoint == 4096*i/5);
    }
    auto bad = blue16;
    bad[9] = 7;
    send(handleDDP,bad);
    assert(!Volatile::state.live);
    auto partial = blue16;
    partial[0] = 0x40;
    send(handleDDP,partial);
    auto finish = blue16;
    finish[7] = 6;
    send(handleDDP,finish,2);
    assert(!Volatile::state.live);
    send(handleDDP,finish);
    assert(duty(2) == 65520 && Volatile::state.live);
    partial[1] = 15;
    finish[1] = 1;
    send(handleDDP,partial);
    Volatile::updateBrightness(0);
    managerLoop();
    assert(!duty(2) && Volatile::state.live);
    send(handleDDP,finish);
    assert(!duty(2));
    Volatile::updateBrightness(255);
    send(handleDDP,partial);
    finish[1] = 3;
    send(handleDDP,finish);
    assert(!duty(2)); // missed sequence
    finish[1] = 1;
    send(handleDDP,finish);
    assert(duty(2)==65520); // 15 -> 1
    partial[1] = 6;
    finish[1] = 7;
    send(handleDDP,partial);
    Volatile::updateBrightness(0);
    send(handleDDP,finish); // UDP runs before the manager
    assert(!duty(2));
    Volatile::updateBrightness(255);
    send(handleDDP,partial);
    send(handleDDP,finish);
    assert(duty(2)==65520);
    const uint32_t before = nowUs;
    Volatile::updatePowerOn(true);
    Volatile::updateBrightness(127);
    send(handleDDP,blue16);
    assert(Volatile::state.live && duty(2)==32760 && nowUs-before>=pendingMicros);
    send(handleDDP,blue16,2);
    assert(Volatile::state.senderIp==1);
    const std::vector<uint8_t> stop{'H','K','-','S','T','O','P','-','v','1'};
    send(handleDDP,stop,2);
    assert(Volatile::state.live);
    send(handleDDP,stop);
    managerLoop();
    assert(!Volatile::state.live && Volatile::state.relayEnabled);
    nowMs+=300;
    managerLoop();
    assert(duty(2)==16380);
    pendingMicros=100000;
    nowMs+=300;
    managerLoop();
    assert(duty(2)==16380 && Volatile::state.fadingToStandby);
    pendingMicros=103;
    ++nowMs;
    managerLoop();
    assert(!duty(2) && !Volatile::state.relayEnabled);
    send(handleDDP,blue16,2);
    assert(Volatile::state.senderIp==2 && duty(2)==65520);
    pendingMicros=100000;
    Volatile::updateBrightness(0);
    const uint32_t stalled=nowUs;
    send(handleDDP,blue16,2);
    assert(nowUs-stalled < 2600 && duty(2)==65520);
    pendingMicros=103;
    ++nowMs;
    Leds::checkDelayedRender(); // retry without another packet
    assert(!duty(2));
    managerScheduleDemo(2, 2000);
    managerLoop();
    nowMs+=1000;
    managerLoop();
    assert(duty(2)==1966);
    nowMs+=59000;
    managerLoop();
    assert(!AnalogDemo::active() && !duty(2));
    managerTestColor(255,0,0,0,0,0);
    managerLoop();
    assert(duty(0)==65520);
    nowMs+=15000;
    managerLoop();
    assert(!managerColorTestActive() && !duty(0));
    led.analogCalibrationEnabled=false;
    led.output.analogDither=false;
    led.phaseSpread=false;
    Leds::applyLedConfig();
    managerLoop();
    send(handleDDP,blue16);
    assert(selectedChannels[2].duty==4095 && !selectedChannels[2].hpoint);
}

int main() {
    auto& led = settings.led;
    led.type = LedType::ANALOG_RGBCCT;
    led.analogCalibrationEnabled = true;
    led.relay.gpio = 1;
    led.numLeds = 1;
    led.brightness = 63;
    assert(led.addonBrightness);
    led.addonBrightness = false;
    led.r = 255;
    led.g = led.b = 0;
    nowMs = 100;
    checkPlayback(true);
    nowMs = UINT32_MAX - 1000;
    checkPlayback(false); // stream timeout crosses the 32-bit clock rollover

    Volatile::updateBrightness(127);
    managerLoop();
    assert(duty(0) == 32760);
    send(handleDDP, blue16);
    Volatile::updateBrightness(255);
    Volatile::updateStaticColor(0,255,0);
    managerLoop();
    assert(!Volatile::state.live && duty(1) == 65520 && duty(2) == 0);
    send(handleDDP, blue8);
    Volatile::updatePowerOn(false);
    managerLoop();
    assert(!Volatile::state.live && !Volatile::state.relayEnabled && duty(2) == 0);

    send(handleDDP, blue16);
    AnalogDemo::start(1, 3000);
    nowMs += 1500;
    managerLoop();
    assert(duty(4) == 65520 && !Volatile::state.live);
    send(handleDDP, blue16);
    send(handleRealTime, {2,1,0,0,255});
    send(handleRAW, {0,0,255});
    assert(duty(2) == 0 && duty(4) == 65520 && !Volatile::state.live);
    AnalogDemo::stop();
    send(handleDDP, blue8);
    managerLoop();
    assert(duty(2) == 16380 && Volatile::state.live);

    AnalogCalibration::preview({}, 4, 0.5f, 0, 0, 0);
    managerLoop();
    Volatile::updateBrightness(255);
    send(handleDDP, blue16);
    managerLoop();
    assert(duty(1) == 32760 && duty(2) == 0);
    AnalogCalibration::stop();
    managerLoop();
    assert(duty(0) == 16380 && !Volatile::state.live);
    checkAddon();
    checkReviewFixes();
    nowMs = UINT32_MAX - 499;
    managerScheduleReboot(500);
    managerLoop();
    assert(!rebooted);
    nowMs += 500;
    managerLoop();
    assert(rebooted);
    std::cout << "Live brightness, standby, rollover, demo and preview passed\n";
}
