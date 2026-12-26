# Hyperk

## QuinLED theater-lighting development fork

This checkout targets **QuinLED An-Penta-Plus with analog RGB+CCT strips**. The development version is `0.0.5-quinled.4-alpha2`. The fork started with the open-source **upstream 0.0.4** code. The `0.0.5-quinled` prefix preserves update ordering for installed controllers. Fresh installations use one analog color zone. Existing hardware, calibration and network settings carry over.

For a published alpha, open Settings, choose **Include Pre-releases**, then **Check** and **Install Update**. For manual web updates use the asset beginning with `OTA_`. The `factory.bin` image is for initial USB flashing. A normal OTA upgrade keeps your settings and guided profiles.

The installation uses two An-Penta-Plus controllers. Strip length is estimated at **about 6 feet (1.8 m) per lamp**. Confirm actual length and load on site. Calibrate by eye against the projector.

Open **Light calibration** from Settings (device path `/analog-calibration.html`). The guide checks five emitters, balances RGB neutral, compares the white pair against that reference, then tests the combined output and a 16-bit shadow ramp. Adjustments are temporary until **Save calibration & finish**. Stop or Discard restores normal operation. Previews block UDP color for up to 15 seconds after the page disconnects. Raw and corrected channel checks expire after 15 seconds. Settings demos stop after one minute.

The guided engine decodes Theater Lighting’s gamma-2.2 RGB16 input once, extracts shared white, applies emitter trims in linear light and quantizes the final channels to PWM. Default PWM remains **19,531 Hz at native 12-bit resolution**. The ESP32’s four fractional duty bits provide finer average brightness. Legacy corrections remain visible in Settings until a guided profile is active.

**Recheck standby after the first guided save.** A brightness of 63 for a full primary can rise from roughly 5% to 25% of full output before trims. The saved number is unchanged. The guided engine applies the multiplier in linear light.

### Playback brightness

Theater Lighting applies playback brightness and each lamp’s balance. **AnimeJaNai controls playback** starts an analog RGB16 DDP stream with a controller multiplier of 255/255 on the first push. An explicit zero stays muted. **Start at the controller brightness** keeps the current multiplier, so both the addon and the controller dim the output.

Use [Theater Lighting 0.2.5-hyperk.1](https://github.com/422415/AnimeJaNai-Theater-Lighting/releases/tag/v0.2.5-hyperk.1) with this firmware. The separate 0.2.4 release and earlier versions can reset brightness to full. Setting live brightness to zero mutes immediately, including during a split frame. Other live adjustments apply with incoming data. Saving a fallback or choosing a different brightness mode preserves the current stream. The fallback applies in standby and the new mode takes effect on the next stream. Power-off or a static color ends the stream. The next frame can resume playback at full controller brightness, so use zero to keep a stream muted.

After 6.5 seconds without packets, the controller restores its saved standby settings. When enabled in Theater Lighting, **Signal standby when playback ends** sends a stop message to compatible controllers. A paused player may still send a held color. Stop or the end of that hold releases it. A missing stop packet leaves the normal timeout in effect.

### Checking both lamps by eye

Use the same projector and room settings on both sides. Keep an existing guided profile as a baseline. **Saved** and **Draft** compare the same test with different profiles. Editing a trim returns to Draft. Saving always writes the draft for this lamp.

1. Check each raw channel. To check the darkest levels, start at zero, increase one step at a time and record the first level you can repeatedly see on the wall. Recording a level leaves correction off.
2. Balance RGB against neutral gray. Check 0.25%, 0.5% and 3% as well as your usual brightness. The test controls are temporary. For a 25% playback test on a lamp with 50% balance, enter 25% and 0.50 to get 12.5%.
3. Alternate between RGB and the white pair, adjust warm share and brightness, then trim warm and cool separately if needed. Sweep white share to look for a tint or brightness change. Leave playback white share at zero if the whites cannot be matched.
4. Compare the Theater Lighting neutral, warm and cool references, skin tones and dark scenes. Run the shadow ramp and fade the selected scene. Stop to return to standby, discard to restore the saved profile, or save to activate your changes. Test actual playback on both lamps.

Use **Compare two lamps** to open the other controller by local address. Allow sync on that lamp and enable mirroring on the first. Stop on the first lamp stops both tests. Stop, Discard or Save on the second ends mirroring until you allow it again. Each lamp keeps its own profile and test balance. Raw measurements and saves stay independent. Export the current draft on each controller before making changes. Imports stay in the draft until saved. Switching to legacy retains the guided values for later use.

### Experimental settings

All four guided options start **off** for new and six-value profiles. Existing opt-ins are preserved. Change one at a time in step 4.

- **13-bit PWM** uses 9,765 Hz and lengthens pulses. Both modes use the same 16-bit input. Listen for noise, inspect dim fades and recheck first-visible levels after changing frequency.
- **Playback interpolation** blends consecutive frames over 10–40 ms. Try 28 ms at 36 updates per second. It can add lag. Evaluate it with live video after saving.
- **Recorded shadow levels** lift nonzero channel values, tapering to no correction by 5%. Leave off unless repeatable measurements improve the ramp.
- **Measured RGB correction** applies a 3 × 3 linear-light matrix before white extraction. Leave it at identity and disabled for calibration by eye. A visual match cannot establish measured accuracy or an exact color temperature.

In **Device settings**, the standby fade, sender lock and staggered PWM phases also start off. Try a 600 ms standby fade with a guided profile. Locking the sender accepts playback from one source IP until the stream ends. Leave phase staggering off unless you measure supply ripple.

### Recovery and updates

Settings and Stats show storage recovery, unreadable storage or a rejected calibration. Stats also shows the stream source, Wi-Fi retries and the ESP32 reset code. Saves are verified before replacing the previous configuration. If a save is interrupted, the controller can recover the last working copy on boot. Factory reset removes both copies. On a USB conversion with a nonempty, unreadable partition, back up existing data first. Factory Reset formats that partition when it cannot mount.

The optional local login protects settings, calibration, uploads and reset. Set a unique password and use the name `admin`. HTTP is unencrypted. The lighting API and UDP remain accessible to playback clients. Keep controllers on a trusted network. A forgotten password may require USB recovery.

The built-in updater checks the GitHub release asset’s SHA-256 against the uploaded bytes. For manual uploads, enter the digest from `SHA256SUMS` to enable the same check. Keep the page open while it checks which version restarted. **Stats** shows the firmware verification state. On bootloaders with rollback support, a new image normally waits for 30 seconds of operation after startup before confirming. The controller defers another upload during that check and through a scheduled reboot. A successful user-requested restart confirms the current image first. If existing settings and their backup are both unreadable, a pending image attempts rollback. Missing settings on first install are initialized normally.

**Before a downgrade**, export each lamp’s guided profile. Alpha1 can read active profiles saved by this build, with playback interpolation capped at 20 ms. Saving in alpha1 can discard longer timings and inactive guided profiles. Keep the exports for reimport after upgrading. In alpha2, ordinary settings saves preserve a rejected profile until you explicitly save a replacement or reset the controller.

Standby renders before network setup. Look for **Hyperk-Setup-XXXXXX**, ending in six digits or letters from the lamp’s Wi-Fi address. If a configured network is unavailable at boot, the lamp retries by restarting after three idle minutes. Opening Settings, submitting changes or uploading firmware postpones that retry. A phone staying connected, automatic scans and Stats polling do not. An unconfigured controller stays in setup. Experimental network rollback stays off by default. When enabled on a compatible bootloader, failed network startup can revert a pending update during a prolonged router outage.

This fork keeps its editable base and adopts the periodic Wi-Fi recovery check from [upstream 0.0.6](https://github.com/awawa-dev/Hyperk/releases/tag/0.0.6). An ESP32 station retries a lost connection every 10 seconds. Setup AP mode and active Ethernet are excluded. The color design follows [linear-light mixing](https://www.w3.org/TR/css-color/#interpolation-space), [emitter output correction](https://esphome.io/components/light/rgbww/#color-correction), and the [An-Penta-Plus PWM limits](https://quinled.info/quinled-an-penta-plus-capabilities/).

### Native regression checks

```sh
g++ -std=c++17 -Wall -Wextra -Werror -Iinclude tests/analog_color_test.cpp -o analog-color-test
./analog-color-test
g++ -std=c++17 -Wall -Wextra -Werror -pthread -Itests/fakes -Iinclude tests/analog_calibration_test.cpp src/analog_calibration.cpp -o analog-calibration-test
./analog-calibration-test
node tests/ota_test.cjs
```

The [build workflow](.github/workflows/build.yml) also checks the hybrid renderer, UDP playback, OTA requests and settings recovery with simulated hardware and the build’s ArduinoJson dependency. Regenerate the [offline Settings](demo/settings-demo.html) and [calibration](demo/calibration-demo.html) demos with `python tools/build_ui_demo.py`.

Before calling a build stable, verify one lamp first. Check router recovery, the next update after an interrupted transfer, and settings after restarting. Compare both lamps at playback brightness and at the first visible level of each emitter. A scope or light meter is needed to characterize short pulses, repeated writes and low-light response in both PWM modes. Check noise, flicker, voltage drop and heat on the actual strips before enabling experiments.

Branch pushes and manual runs build and test only. Publishing requires a new tag matching the `version` file exactly. Each release uses a fresh version. The workflow marks alpha, beta and RC builds as prereleases. A retry verifies the existing mirror against the same commit and its checksums, then resumes any incomplete draft. Published binaries are never replaced.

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
