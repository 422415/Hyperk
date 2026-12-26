from __future__ import annotations

import json
import re
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "data"
DEMO = ROOT / "demo"


DEMO_CONFIG = {
    "ssid": "Theater WiFi",
    "architecture": "ESP32",
    "board": "esp32-wled-esp32-ota-quinled-rgbw",
    "version": "demo",
    "segments": [{"data": 2, "clock": 0, "startIndex": 0}],
    "segmentSupported": 0,
    "apMode": False,
    "type": 3,
    "rgbwOrder": 1,
    "numLeds": 1,
    "relay-gpio": -1,
    "relay-inverted": False,
    "brightness": 255,
    "r": 255,
    "g": 255,
    "b": 0,
    "standbyOff": False,
    "analogCalibrationEnabled": False,
    "addonBrightness": True,
    "phaseSpread": False,
    "senderLock": False,
    "standbyFadeMs": 0,
    "networkRollback": False,
    "passwordSet": False,
    "storage": "Offline demo. Changes last until you leave this page.",
    "effect": 0,
    "deviceName": "hyperk-demo",
    "extraMdnsTag": "wled",
    "ethernetEnabled": False,
    "calGain": 255,
    "calRed": 176,
    "calGreen": 176,
    "calBlue": 112,
    "outputRed": 255,
    "outputGreen": 255,
    "outputBlue": 255,
    "outputWhite": 255,
    "outputWarmWhite": 0,
    "outputColdWhite": 255,
    "outputRedToGreen": 0,
    "outputRedToBlue": 0,
    "outputGreenToRed": 0,
    "outputGreenToBlue": 0,
    "outputBlueToRed": 0,
    "outputBlueToGreen": 0,
    "analogGamma": 2.2,
    "analogDither": True,
    "cctNeutralThreshold": 24,
    "cctNeutralFeather": 16,
    "cctWarmKelvin": 3000,
    "cctColdKelvin": 6500,
    "cctTargetKelvin": 6500,
    "rgbToWhiteConversion": False,
}


MOCK_SCRIPT = r"""
<script>
(() => {
  const demoConfig = __DEMO_CONFIG__;
  let demoUntil = 0, demoMode = 1, demoPeriod = 3000;
  let profile = {red:1,green:1,blue:1,whiteLevel:1,warmFraction:0,whiteMix:0,warmTrim:1,coolTrim:1,
    precision:false,fadeMs:0,compensate:false,matrixEnabled:false,onset:[0,0,0,0,0],matrix:[1,0,0,0,1,0,0,0,1]};
  navigator.sendBeacon = () => true;

  function jsonResponse(data, status = 200) {
    return new Response(JSON.stringify(data), {
      status,
      headers: { "Content-Type": "application/json" }
    });
  }

  function textResponse(data, status = 200) {
    return new Response(data, {
      status,
      headers: { "Content-Type": "text/plain" }
    });
  }

  function readPath(input) {
    const raw = typeof input === "string" ? input : (input && input.url) || "";
    try {
      return new URL(raw, window.location.href).pathname;
    }
    catch (_) {
      return raw;
    }
  }

  function isPath(path, target) {
    return path === target || path.endsWith(target);
  }

  function clamp(value) {
    const parsed = Number(value);
    if (!Number.isFinite(parsed)) return 0;
    return Math.max(0, Math.min(255, Math.round(parsed)));
  }

  function scaled(value, gain) {
    return clamp((Number(value || 0) * Number(gain || 0)) / 255);
  }

  async function paramsFromBody(init) {
    const body = init && init.body;
    if (body instanceof URLSearchParams) return body;
    if (typeof body === "string") return new URLSearchParams(body);
    return new URLSearchParams();
  }

  function formatChannelValues(values) {
    const [r, g, b, w] = values.map(clamp);
    return `R ${r} / G ${g} / B ${b} / W ${w}`;
  }

  function displayColor(values) {
    const [r, g, b, w] = values.map(clamp);
    return [clamp(r + w), clamp(g + w), clamp(b + w)];
  }

  function setSwatchColor(swatch, values) {
    const [r, g, b] = displayColor(values);
    swatch.style.background = `rgb(${r}, ${g}, ${b})`;
  }

  function updatePreview(title, values, requestedValues = null) {
    const referenceSwatch = document.getElementById("output-reference-swatch");
    const outputSwatch = document.getElementById("output-preview-swatch");
    const text = document.getElementById("output-preview-text");
    if (!referenceSwatch || !outputSwatch || !text) return;

    const [r, g, b, w] = values.map(clamp);
    const referenceValues = requestedValues || values;

    setSwatchColor(referenceSwatch, referenceValues);
    setSwatchColor(outputSwatch, [r, g, b, w]);
    text.innerHTML = "";

    const titleLine = document.createElement("div");
    titleLine.className = "output-preview-label";
    titleLine.textContent = title;
    text.appendChild(titleLine);

    const requestLine = document.createElement("div");
    requestLine.textContent = `Screen reference: ${formatChannelValues(referenceValues)}`;
    text.appendChild(requestLine);

    const outputLine = document.createElement("div");
    outputLine.className = "output-preview-output";
    outputLine.textContent = `After tuning: ${formatChannelValues([r, g, b, w])}`;
    text.appendChild(outputLine);
  }

  async function handleCorrectedPreview(init) {
    return jsonResponse({ status: "ok" });
  }

  async function handleRawPreview(init) {
    return jsonResponse({ status: "ok" });
  }

  async function handleSaveConfig(init) {
    const p = await paramsFromBody(init);
    p.forEach((value, key) => {
      if (typeof demoConfig[key] === "boolean") demoConfig[key] = value === "1";
      else if (Object.hasOwn(demoConfig, key)) {
        const numeric = Number(value);
        demoConfig[key] = Number.isFinite(numeric) && value.trim() !== "" ? numeric : value;
      }
    });
    if (p.get("adminPassword")) demoConfig.passwordSet = true;
    if (p.get("removePassword")==="1") demoConfig.passwordSet = false;
    return jsonResponse({ status: "saved" });
  }

  window.fetch = async (input, init = {}) => {
    const raw = typeof input === "string" ? input : (input && input.url) || "";
    const path = readPath(input);

    if (isPath(path, "/api/get_current_config")) {
      return jsonResponse({ config: demoConfig });
    }
    if (isPath(path, "/api/analog_demo_stop")) {
      demoUntil = 0;
      return jsonResponse({});
    }
    if (isPath(path, "/api/analog_demo")) {
      if (init.method === "POST") {
        const p = await paramsFromBody(init);
        demoMode = Number(p.get("mode"));
        demoPeriod = Number(p.get("periodMs"));
        demoUntil = Date.now() + 60000;
      }
      return jsonResponse({active:Date.now() < demoUntil, mode:demoMode, periodMs:demoPeriod});
    }
    if (isPath(path, "/api/analog_calibration")) {
      const p = await paramsFromBody(init);
      if (p.get("action") === "save") {
        profile = JSON.parse(p.get("profile"));
        demoConfig.analogCalibrationEnabled = true;
      }
      if (p.get("action") === "legacy") demoConfig.analogCalibrationEnabled = false;
      return jsonResponse({deviceName:demoConfig.deviceName, supported:true,
        enabled:demoConfig.analogCalibrationEnabled, profile});
    }
    if (isPath(path, "/api/test_corrected_color")) {
      return handleCorrectedPreview(init);
    }
    if (isPath(path, "/api/test_color")) {
      return handleRawPreview(init);
    }
    if (isPath(path, "/save_config")) {
      return handleSaveConfig(init);
    }
    if (isPath(path, "/save_wifi")) {
      return jsonResponse({ status: "reboot" });
    }
    if (isPath(path, "/api/wifi_scan")) {
      return jsonResponse([
        { ssid: "Theater WiFi", rssi: -44 },
        { ssid: "Basement Node", rssi: -52 },
        { ssid: "Middle Floor Node", rssi: -71 }
      ]);
    }
    if (isPath(path, "/api/stats")) {
      return jsonResponse({ VERSION: demoConfig.version, OTA: "Offline demo. No firmware was written.", OTA_PENDING: false });
    }
    if (isPath(path, "/ota")) {
      return textResponse("DEMO OTA OK");
    }
    if (isPath(path, "/api/factory_reset")) {
      return jsonResponse({ status: "reboot" });
    }
    if (raw.includes("api.github.com/repos/422415/Hyperk/releases")) {
      return jsonResponse([{
        tag_name: demoConfig.version,
        prerelease: false,
        assets: [{
          name: "OTA_Hyperk_" + demoConfig.version + "_" + demoConfig.board + ".bin",
          digest: "sha256:" + "a".repeat(64),
          browser_download_url: "https://example.invalid/demo.bin"
        }]
      }]);
    }
    if (raw.startsWith("https://raw.githubusercontent.com/422415/Hyperk/")) {
      return textResponse("demo firmware");
    }

    return textResponse("Not mocked", 404);
  };

  window.XMLHttpRequest = function DemoXMLHttpRequest() {
    const xhr = {
      upload: {},
      headers: {}
    };
    xhr.open = function(method, url) {
      this.method = method;
      this.url = url;
      this.status = 0;
      this.responseText = "";
    };
    xhr.setRequestHeader = function(name, value) {
      this.headers[name] = value;
    };
    xhr.send = function(body) {
      const total = body && body.size ? body.size : 100;
      setTimeout(() => {
        if (this.upload && typeof this.upload.onprogress === "function") {
          this.upload.onprogress({ lengthComputable: true, loaded: total, total });
        }
        this.status = 200;
        this.responseText = "DEMO OTA OK";
        if (typeof this.onload === "function") this.onload();
      }, 350);
    };
    return xhr;
  };
})();
</script>
"""


DEMO_HELPER_SCRIPT = r"""
<script>
(() => {
  const demoLoadedScripts = {};

  window.loadSubScript = function(scriptName, initFunName) {
    if (demoLoadedScripts[scriptName]) return;
    demoLoadedScripts[scriptName] = true;
    if (initFunName && typeof window[initFunName] === "function") {
      window[initFunName]();
    }
  };

  document.addEventListener("DOMContentLoaded", () => {
    const sections = document.querySelectorAll('form[action="/save_config"] details');
    const hardware = sections[0];
    const calibration = sections[1];
    setTimeout(() => {
      if (hardware && !hardware.open) {
        hardware.open = true;
      }
      if (calibration && !calibration.open) {
        calibration.open = true;
      }
      window.loadSubScript("gpio", "setupPinValidator");
      window.loadSubScript("calibration", "setupCalibration");
    }, 50);
  });
})();
</script>
"""

def style_tag(path: Path) -> str:
    return f"<style>\n{path.read_text(encoding='utf-8')}\n</style>"


def script_tag(path: Path) -> str:
    content = path.read_text(encoding="utf-8").replace("</script", "<\\/script")
    return f"<script>\n{content}\n</script>"


def main() -> None:
    version = (ROOT / "version").read_text(encoding="utf-8").strip()
    demo_config = dict(DEMO_CONFIG)
    demo_config["version"] = f"{version}-demo"
    html = (DATA / "settings.html").read_text(encoding="utf-8")

    html = re.sub(r'\s*<link rel="stylesheet" href="/css/[^"]+">\n?', "\n", html)
    html = re.sub(r'\s*<link id="favicon"[^>]+>\n?', "\n", html)

    inline_styles = "\n".join(
        style_tag(DATA / "css" / name)
        for name in ("pico.min.css", "style.css", "settings.css")
    )
    html = html.replace("</head>", f"{inline_styles}\n{MOCK_SCRIPT.replace('__DEMO_CONFIG__', json.dumps(demo_config))}\n</head>")

    inline_scripts = "\n".join(
        script_tag(DATA / name)
        for name in ("gpio.js", "calibration.js", "network.js", "wifi.js", "ota.js")
    )
    html = html.replace("</body>", f"{inline_scripts}\n{DEMO_HELPER_SCRIPT}\n</body>")
    html = html.replace("{{VERSION}}", version)
    html = html.replace('href="/analog-calibration.html"', 'href="calibration-demo.html"')
    html = re.sub(r'href="/(?:settings.html|stats.html)?"', 'href="settings-demo.html"', html)
    html = "\n".join(line.rstrip() for line in html.splitlines()) + "\n"

    DEMO.mkdir(exist_ok=True)
    (DEMO / "settings-demo.html").write_text(html, encoding="utf-8", newline="\n")
    print(f"Wrote {DEMO / 'settings-demo.html'}")

    guide = (DATA / "analog-calibration.html").read_text(encoding="utf-8")
    guide = re.sub(r'<link rel="stylesheet"[^>]*>', lambda _: style_tag(DATA / "css/analog-calibration.css"), guide)
    guide = re.sub(r'<script src=[^>]*></script>', '', guide)
    guide = guide.replace("</head>", MOCK_SCRIPT.replace("__DEMO_CONFIG__", json.dumps(demo_config)) + "</head>")
    guide = guide.replace("</body>", script_tag(DATA / "analog-calibration.js") + "</body>")
    guide = re.sub(r'href="/(?:settings.html)?"', 'href="settings-demo.html"', guide)
    guide = guide.replace('<details id="pairing"', '<details hidden id="pairing"')
    guide = guide.replace("<main>", "<main><p>Offline demo. No lamp is connected. Changes last until you leave this page.</p>")
    guide = "\n".join(line.rstrip() for line in guide.splitlines()) + "\n"
    (DEMO / "calibration-demo.html").write_text(guide, encoding="utf-8", newline="\n")
    print(f"Wrote {DEMO / 'calibration-demo.html'}")


if __name__ == "__main__":
    main()
