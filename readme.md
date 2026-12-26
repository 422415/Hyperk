# Hyperk

## QuinLED theater-lighting development fork

This checkout targets **QuinLED An-Penta-Plus with analog RGB+CCT strips**. The development build is `0.0.5-quinled.4-alpha1`. The revision skips to `.4` because the updater in `.3-alpha1` cannot distinguish another alpha or a stable build of `.3`. Fresh installations use one analog color zone. Existing hardware, calibration and network settings carry over.

For a published alpha, open Settings, choose **Include Pre-releases**, then **Check** and **Install Update**. For manual web updates use the asset beginning with `OTA_`. The `factory.bin` image is for initial USB flashing. **Light calibration** shows whether the guided profile is active. Previously saved guided profiles stay active without recalibration.

Owner clarification (October 30, 2026): calibration will be done **by eye**. The installation uses two An-Penta-Plus controllers; the Dig-Unos are retired. Strip length is estimated at **about 6 feet (1.8 m) per lamp**, pending an on-site check. Treat this length as provisional, not as a verified electrical-load measurement. The guided visual workflow below is the intended calibration method.

Open **Light calibration** from Settings (device path `/analog-calibration.html`). The guide checks the five emitters, balances RGB neutral, compares the white pair against that reference, then tests the combined output and a 16-bit shadow ramp. Adjustments are temporary until **Save calibration & finish**. Stop/discard restores normal operation; incoming UDP color is ignored during a preview, with a 15-second expiry if the page disconnects. Calibration saving changes only the analog profile, leaving Ethernet, Wi-Fi, and standby settings intact.

Saving the guide activates the analog color engine. It decodes the AnimeJaNai addon's gamma-2.2 RGB16 input once, extracts shared white and applies emitter trims in linear light, and quantizes the final channels to PWM. Default PWM remains **19,531 Hz at native 12-bit resolution**. The ESP32’s four fractional duty bits provide finer average brightness. Older non-guided calibrations keep the earlier mixing behavior until the guide is saved.

**Playback brightness** belongs in Theater Lighting, including each lamp’s balance. In Settings, **16-bit RGB playback brightness** defaults to **AnimeJaNai controls playback**. On a new analog RGB16 DDP stream, the first complete frame at offset zero starts with a 255/255 controller multiplier. A zero multiplier stays black until raised. Choose **Start at the controller brightness** if your sender expects the old behavior. Brightness-only commands during playback take effect on the next packet. After 6.5 seconds without video the controller restores the saved standby brightness and color or standby-off setting.

### Checking both lamps by eye

Use the same projector and room settings on both sides. Keep an existing guided profile as a baseline. **Saved** and **Draft** compare the same test with different profiles. Editing a trim returns to Draft. Saving always writes the draft for this lamp.

1. Check each raw channel. To check the darkest levels, start at zero, increase one step at a time and record the first level you can repeatedly see on the wall. Recording a level leaves correction off.
2. Balance RGB against neutral gray. Check 0.25%, 0.5% and 3% as well as your usual brightness. The test controls are temporary. For a 25% playback test on a lamp with 50% balance, enter 25% and 0.50 to get 12.5%.
3. Alternate between RGB and the white pair, adjust warm share and brightness, then trim warm and cool separately if needed. Sweep white share to look for a tint or brightness change. Leave playback white share at zero if the whites cannot be matched.
4. Compare the Theater Lighting neutral, warm and cool references, skin tones and dark scenes. Run the shadow ramp and fade the selected scene. Stop to return to standby, discard to restore the saved profile, or save to activate your changes. Test actual playback on both lamps.

### Experimental settings

All four are **off by default**, including after upgrading from an older guided profile. Change one at a time in step 4.

- **13-bit PWM** uses 9,765 Hz. Listen for noise, inspect dim fades and recheck first-visible levels after changing frequency.
- **Playback interpolation** blends consecutive frames over 10–20 ms. It can add lag. Evaluate it with live video after saving.
- **Recorded shadow levels** lift nonzero channel values, tapering to no correction by 5%. Leave off unless repeatable measurements improve the ramp.
- **Measured RGB correction** applies a 3 × 3 linear-light matrix before white extraction. Leave it at identity and disabled for calibration by eye. A visual match cannot establish measured accuracy or an exact color temperature.

Settings are verified before replacing the previous configuration. If a save is interrupted, the controller can recover the last working copy on boot. Factory reset removes both copies.

This fork keeps its editable base and adopts the periodic Wi-Fi recovery check from [upstream 0.0.6](https://github.com/awawa-dev/Hyperk/releases/tag/0.0.6). An ESP32 station retries a lost connection every 10 seconds. Setup AP mode and active Ethernet are excluded. The color design follows [linear-light mixing](https://www.w3.org/TR/css-color/#interpolation-space), [emitter output correction](https://esphome.io/components/light/rgbww/#color-correction), and the [An-Penta-Plus PWM limits](https://quinled.info/quinled-an-penta-plus-capabilities/).

Native regression checks (also in CI):

```sh
g++ -std=c++17 -Wall -Wextra -Werror -Iinclude tests/analog_color_test.cpp -o analog-color-test
./analog-color-test
g++ -std=c++17 -Wall -Wextra -Werror -pthread -Itests/fakes -Iinclude tests/analog_calibration_test.cpp src/analog_calibration.cpp -o analog-calibration-test
./analog-calibration-test
node tests/ota_test.cjs
```

The [build workflow](.github/workflows/build.yml) also runs playback and storage tests with simulated hardware and the build's ArduinoJson dependency. Physical testing is still needed for actual output, power interruption and wireless recovery.

Branch pushes and manual runs build and test only. Publishing requires a new tag matching the `version` file exactly. Each release uses a fresh version. The workflow marks alpha, beta and RC builds as prereleases.

## Upstream project reference

The installer and general documentation below describe upstream Hyperk, not this custom calibration build.

Hyperk is a minimalist, high-performance uni-platform WiFi LED driver for ESP8266, ESP32 (S2, S3, C2, C3, C5, C6), Raspberry Pi Pico W (RP2040, RP2350). Designed as a lightweight and streamlined component that avoids unnecessary complexity, it delivers low‑latency performance and integrates smoothly with platforms such as HyperHDR, while offering essential home‑automation capabilities through a clean, modern codebase.

## Installation

The firmware can be flashed directly from your browser:
**[hyperk.hyperhdr.org](https://hyperk.hyperhdr.org)**

> [!TIP]
> Once installed, you can also perform OTA updates directly through the local **Web GUI**.

---

## Supported Hardware

- **Espressif:** ESP8266, ESP32, ESP32-S2, ESP32-S3, ESP32-C2, ESP32-C3, ESP32-C5, ESP32-C6, WT32-ETH01
   - Initial support for custom boards: GLEDOPTO, DOMRAEM, Athom/IoTorero  
   
- **Raspberry Pi Pico W:** RP2040, RP2350

Support for multi-segment (board-dependent) and power-relay control.

## Supported LED Types

- **NeoPixel RGB:** WS2812b and compatible.
- **NeoPixel RGBW:** SK6812 (includes white channel calibration known from HyperSerial).
- **DotStar SPI:** APA102 and high-speed clocked LEDs.

## Manual

👉 [https://wiki.hyperhdr.eu/Hyperk](https://wiki.hyperhdr.eu/Hyperk)

## Integration

- **HyperHDR:** Dedicated Hyperk driver (>v22beta1). Also works via its native `DDP`, `udpraw`, and `WLED` drivers.
- **Home Assistant:** Automatic discovery with support for power on/off, color, and brightness control.

|      HyperHDR      |   Home Assistant   |
|--------------------|--------------------|
| [![1](https://github.com/user-attachments/assets/ab252845-50da-4985-96be-d1da7bfd522d)](https://github.com/user-attachments/assets/ab252845-50da-4985-96be-d1da7bfd522d) | [![2a](https://github.com/user-attachments/assets/b3097b11-249a-4a66-9cff-bcdd70f28e87)](https://github.com/user-attachments/assets/b3097b11-249a-4a66-9cff-bcdd70f28e87) |


## Network Services

| Service | Port | Protocol / Description |
| :--- | :--- | :--- |
| Web GUI | 80 | Device configuration |
| UDP DDP | 4048 | DDP listener |
| UDP RealTime | 21324 | Real-time stream listener |
| UDP Raw RGB | 5568 | Raw color stream listener |
  
<small>This fork restores the saved standby color or standby-off setting 6.5s after stream loss.</small>

---
*Developed for performance. Optimized for HyperHDR. [Privacy & Technical Note](https://awawa-dev.github.io/hyperk/privacy.html)*
