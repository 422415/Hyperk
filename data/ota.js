// ota.js
let otaFirmwareUrl = "";
let otaSelectedFirmware = "";
let otaDigest = "";
let localV = "";
let remoteV = "";
let updateCase = null;
let isUpdating = false;
let resolveConfirm;
const releasesApiUrl = "https://api.github.com/repos/422415/Hyperk/releases";
const firmwareDownloadBaseUrl = "https://raw.githubusercontent.com/422415/Hyperk/firmware-downloads/releases";

function customConfirm(msg) {
    const modal = document.getElementById('confirm-modal');
    document.getElementById('confirm-msg').innerText = msg;
    modal.showModal();

    return new Promise((resolve) => {
        resolveConfirm = resolve;
    });
}

window.onbeforeunload = function() {
    if (isUpdating) return "Update in progress. Do not close this page!";
};

function closeConfirm(result) {
    const modal = document.getElementById('confirm-modal');
    modal.close();
    resolveConfirm(result);
}

function normalizeOtaFirmwareName(fileName) {
    return (fileName || "").replace(/\s+\(\d+\)(?=\.bin$)/i, "");
}

function firmwareNameMatchesBoard(fileName, boardName) {
    const lowerFileName = normalizeOtaFirmwareName(fileName).toLowerCase();
    const arch = (boardName || "").toLowerCase();
    return !arch || lowerFileName.indexOf(`${arch}.`) >= 0;
}

function buildFirmwareDownloadUrl(version, fileName) {
    return `${firmwareDownloadBaseUrl}/${encodeURIComponent(version)}/${encodeURIComponent(fileName)}`;
}

function uploadPrompt(message, expected) {
    if (expected && compareVersions(cfgDeviceVersion, expected) <= 0) return message;
    return message + ' Export this lamp’s guided profile first. Earlier firmware can discard saved calibration, especially when using legacy corrections.';
}

async function verifyRestart(expected, status, lostResponse = false) {
    // Keep this page alive even if the old firmware comes back after a failed boot.
    status.innerText = lostResponse ? 'Upload response lost. Checking the running version…' :
        'Upload accepted. Waiting for the controller to restart…';
    document.getElementById('ota_progress').style.display = 'none';
    document.getElementById('reload-after-ota').hidden = false;
    settingsForm.querySelectorAll('input, select, button').forEach(el => { el.disabled = true; });
    document.getElementById('reload-after-ota').disabled = false;
    let running;
    for (const delay of [3000, 5000, 8000, 12000, 15000, 15000, 15000, 15000]) {
        await new Promise(resolve => setTimeout(resolve, delay));
        let stats;
        try {
            const res = await fetch('/api/stats', {cache:'no-store',signal:AbortSignal.timeout(4000)});
            if (!res.ok) continue;
            stats = await res.json();
        } catch { continue; } // Controller may still be booting or connecting to Wi-Fi.
        if (!stats?.VERSION) continue;
        running = stats.VERSION;
        if (expected && expected !== running) {
            status.innerText = `Expected ${expected}, but ${running} is running. The update may have failed or rolled back.`;
            return;
        }
        status.innerText = `Running ${running}. ${stats.OTA || 'Check Stats for startup details.'}`;
        if (!stats.OTA_PENDING) return;
    }
    status.innerText = running ? `Running ${running}. Startup verification is still pending. Check Stats.` :
        'Could not confirm the installed version. Reconnect to the lamp and check Stats before retrying.';
}

// The QuinLED revision belongs to the base version. Only a trailing
// alpha/beta/rc marks a prerelease of that revision.
function compareVersions(a, b) {
    const parse = version => {
        const match = /-(alpha|beta|rc)\.?(\d*)$/i.exec(version);
        return match
            ? [version.slice(0, match.index), match[1].toLowerCase(), Number(match[2])]
            : [version, 'stable', 0];
    };
    const [baseA, stageA, numberA] = parse(a);
    const [baseB, stageB, numberB] = parse(b);
    return Math.sign(baseA.localeCompare(baseB, 'en', {numeric: true}) ||
        stageA.localeCompare(stageB, 'en') || numberA - numberB);
}

async function checkFirmwareUpdates() {
    const statusArea = document.getElementById('ota_status_area');
    const statusText = document.getElementById('ota_status_text');
    const installBtn = document.getElementById('install_update_btn');
    const progress = document.getElementById('ota_progress');
    const channel = document.getElementById('ota_channel').value;
    
    if (!cfgBoardArchitecture) {
        statusText.innerText = "❌ Error: Unknown build architecture. Cannot check for updates.";
        return;
    }

    statusArea.style.display = 'block';
    progress.style.display = 'none';
    statusText.innerText = "Fetching releases...";
    installBtn.style.display = 'none';

    let releases;
    try {
        let res = await fetch(releasesApiUrl);
        if (!res.ok) throw new Error(`GitHub API status: ${res.status}`);
        console.log("Fetched release metadata from GitHub.");
        releases = await res.json();
    } 
    catch (err) {
        console.warn("Release fetch failed, retrying...", err);
        try {
            let res = await fetch(releasesApiUrl);
            if (!res.ok) throw new Error(`GitHub API status: ${res.status}`);
            releases = await res.json();
        } catch (e) {
            statusText.innerText = "❌ Failed to fetch releases.";
            return;
        }
    }

    const allowPreRelease = (channel === 'testing');
    const validReleases = releases.filter(r => !r.draft && (allowPreRelease || !r.prerelease));
    
    if (validReleases.length === 0) {
        statusText.innerText = "No suitable releases found on this channel.";
        return;
    }

    const latest = validReleases.reduce((a, b) => compareVersions(a.tag_name, b.tag_name) >= 0 ? a : b);
    
    let archSuffix = cfgBoardArchitecture.toLowerCase();

    const expectedSuffix = `_${archSuffix}.bin`;
    const asset = latest.assets.find(a => a.name.startsWith("OTA_") && a.name.endsWith(expectedSuffix));

    if (!asset) {
        statusText.innerHTML = `❌ No firmware for <strong>${cfgDeviceArchitecture}</strong> (${archSuffix}) in release ${latest.tag_name}.<br><small>Looking for: *${expectedSuffix}</small>`;
        return;
    } else {
        otaSelectedFirmware = asset.name;
        otaDigest = (asset.digest || '').replace(/^sha256:/i, '');
        console.log(`ℹ️ Using firmware: ${otaSelectedFirmware}`);
    }          

    localV = typeof cfgDeviceVersion !== 'undefined' ? cfgDeviceVersion : "";
    if (!localV || localV === "0.0.0") {
        statusText.innerText = "Cannot determine the installed version.";
        return;
    }
    remoteV = latest.tag_name;
    updateCase = compareVersions(localV, remoteV);

    if (updateCase === 0) {
        statusText.innerHTML = `✔️ Up to date (<strong>${remoteV}</strong>)`;
        installBtn.style.display = 'none';
        statusArea.style.borderColor = "var(--pico-form-element-border-color)"; // Powrót do standardu
        return;
    }

    statusArea.style.display = 'block';
    statusArea.style.borderColor = "#eab308"; 

    installBtn.style.display = 'block';
    installBtn.style.backgroundColor = "#eab308";
    installBtn.style.borderColor = "#eab308";
    installBtn.style.color = "#111";

    if (updateCase > 0) {
        statusText.innerHTML = `⚠️ Available: <strong class="yperk">${remoteV}</strong><br><small class="yperk">Warning: This is a downgrade!</small>`;
        installBtn.innerText = "Downgrade Firmware";
    } else {
        statusText.innerHTML = `🆕 New update available:<br><strong style="color: var(--pico-primary-background);">${remoteV}</strong>`;
        installBtn.innerText = "Install Update";
    }

    otaFirmwareUrl = buildFirmwareDownloadUrl(latest.tag_name, asset.name);
};   

async function startOtaUpdate() {
    if (!otaFirmwareUrl || !localV || !remoteV || updateCase === null) return;

    const confirmed = await customConfirm(uploadPrompt(`Install Hyperk ${remoteV} over ${localV}?`, remoteV));
    if (!confirmed) return;

    isUpdating = true;
    
    const statusText = document.getElementById('ota_status_text');
    const progress = document.getElementById('ota_progress');
    const installBtn = document.getElementById('install_update_btn');
    const checkBtn = document.getElementById('check_update_btn');
    const saveConfigBtn = document.querySelector('form[action="/save_config"] button[type="submit"]');

    if (saveConfigBtn) saveConfigBtn.disabled = true;

    installBtn.style.display = 'none';
    checkBtn.disabled = true;
    progress.style.display = 'block';
    progress.value = 0;
    statusText.innerText = "Downloading firmware...";

    try {
        if (!/^[a-f0-9]{64}$/i.test(otaDigest)) throw new Error("No release digest available. Use a verified manual upload.");
        const res = await fetch(otaFirmwareUrl);
        if (!res.ok) throw new Error(`Download error: ${res.status} ${res.statusText}`);
        const blob = await res.blob();
        console.log(`ℹ️ Firmware size: ${blob.size} "bytes`);

        statusText.innerText = "Uploading to device... DO NOT REBOOT.";

        const formData = new FormData();
        formData.append("update", blob, "firmware.bin");

        const xhr = new XMLHttpRequest();
        xhr.open("POST", "/ota", true);
        xhr.setRequestHeader("hyperk-ota-firmware-size", blob.size);
        xhr.setRequestHeader("hyperk-ota-firmware-name", otaSelectedFirmware);
        xhr.setRequestHeader("hyperk-ota-sha256", otaDigest);

        xhr.upload.onprogress = (e) => {
            if (e.lengthComputable) {
                const percent = Math.round((e.loaded / e.total) * 100);
                progress.value = percent;
                statusText.innerText = `Flashing: ${percent}%`;
            }
        };

        xhr.onload = () => {
            isUpdating = false;
            if (xhr.status === 200) {
                return verifyRestart(remoteV, statusText);
            } else {
                statusText.innerText = `❌ Flash failed: ${xhr.responseText || xhr.statusText}`;
                progress.style.display = 'none';                
            }
            checkBtn.disabled = false;
             if (saveConfigBtn) saveConfigBtn.disabled = !configLoaded;
        };

        xhr.onerror = () => {
            isUpdating = false;
            if (progress.value === 100) return verifyRestart(remoteV, statusText, true);
            statusText.innerText = "❌ Network error during upload. Device might have rebooted unexpectedly.";
            progress.style.display = 'none';
            checkBtn.disabled = false;
            if (saveConfigBtn) saveConfigBtn.disabled = !configLoaded;
        };

        xhr.send(formData);

    } catch (err) {
        isUpdating = false;
        statusText.innerText = `❌ Error: ${err.message}`;
        progress.style.display = 'none';
        checkBtn.disabled = false;
        if (saveConfigBtn) saveConfigBtn.disabled = !configLoaded;
    }    
};

async function startManualOtaUpload() {
    const fileInput = document.getElementById('manual_ota_file');
    const uploadBtn = document.getElementById('manual_ota_btn');
    const statusArea = document.getElementById('ota_status_area');
    const statusText = document.getElementById('ota_status_text');
    const progress = document.getElementById('ota_progress');
    const installBtn = document.getElementById('install_update_btn');
    const checkBtn = document.getElementById('check_update_btn');
    const saveConfigBtn = document.querySelector('form[action="/save_config"] button[type="submit"]');

    if (!fileInput || !fileInput.files || fileInput.files.length === 0) {
        statusArea.style.display = 'block';
        progress.style.display = 'none';
        installBtn.style.display = 'none';
        statusText.innerText = "Select a firmware .bin file first.";
        return;
    }

    const file = fileInput.files[0];
    const fileName = file.name || "";
    const otaFirmwareName = normalizeOtaFirmwareName(fileName);
    const lowerFileName = otaFirmwareName.toLowerCase();

    statusArea.style.display = 'block';
    statusArea.style.borderColor = "#eab308";
    progress.style.display = 'none';
    installBtn.style.display = 'none';

    if (!lowerFileName.startsWith("ota_hyperk_") || !lowerFileName.endsWith(".bin")) {
        statusText.innerText = "Pick an OTA_Hyperk .bin file, not a factory, bootloader, or partitions file.";
        return;
    }

    if (!firmwareNameMatchesBoard(fileName, cfgBoardArchitecture)) {
        statusText.innerText = `Wrong firmware for this controller. Expected a file for ${cfgBoardArchitecture}.`;
        return;
    }

    const digest = document.getElementById('ota-digest').value.trim();
    if (digest && !/^[a-f0-9]{64}$/i.test(digest)) {
        statusText.innerText = "Enter a 64-character SHA-256 value or clear the optional field.";
        return;
    }
    const suffix = '_' + cfgBoardArchitecture + '.bin';
    const expected = lowerFileName.endsWith(suffix.toLowerCase()) ?
        otaFirmwareName.slice('OTA_Hyperk_'.length, -suffix.length) : '';
    const confirmed = await customConfirm(uploadPrompt(`Upload and flash ${fileName}?`, expected));
    if (!confirmed) return;

    isUpdating = true;

    if (saveConfigBtn) saveConfigBtn.disabled = true;
    if (checkBtn) checkBtn.disabled = true;
    if (uploadBtn) uploadBtn.disabled = true;

    progress.style.display = 'block';
    progress.value = 0;
    statusText.innerText = "Uploading to device... DO NOT REBOOT.";

    const formData = new FormData();
    formData.append("update", file, "firmware.bin");

    const xhr = new XMLHttpRequest();
    xhr.open("POST", "/ota", true);
    xhr.setRequestHeader("hyperk-ota-firmware-size", file.size);
    xhr.setRequestHeader("hyperk-ota-firmware-name", otaFirmwareName);
    if (digest) xhr.setRequestHeader("hyperk-ota-sha256", digest);

    xhr.upload.onprogress = (e) => {
        if (e.lengthComputable) {
            const percent = Math.round((e.loaded / e.total) * 100);
            progress.value = percent;
            statusText.innerText = `Flashing: ${percent}%`;
        }
    };

    xhr.onload = () => {
        isUpdating = false;
        if (xhr.status === 200) {
            return verifyRestart(expected, statusText);
        } else {
            statusText.innerText = `Flash failed: ${xhr.responseText || xhr.statusText}`;
            progress.style.display = 'none';
        }
        if (checkBtn) checkBtn.disabled = false;
        if (uploadBtn) uploadBtn.disabled = false;
        if (saveConfigBtn) saveConfigBtn.disabled = !configLoaded;
    };

    xhr.onerror = () => {
        isUpdating = false;
        if (progress.value === 100) return verifyRestart(expected, statusText, true);
        statusText.innerText = "Network error during upload. Device might have rebooted unexpectedly.";
        progress.style.display = 'none';
        if (checkBtn) checkBtn.disabled = false;
        if (uploadBtn) uploadBtn.disabled = false;
        if (saveConfigBtn) saveConfigBtn.disabled = !configLoaded;
    };

    xhr.send(formData);
}

async function startFactoryReset() {
    const confirmed = await customConfirm("Factory reset Hyperk and wipe all saved settings?");
    if (!confirmed) return;

    isUpdating = true;
    const statusArea = document.getElementById('ota_status_area');
    const statusText = document.getElementById('ota_status_text');
    const resetStatus = document.getElementById('factory_reset_status');
    const progress = document.getElementById('ota_progress');
    const installBtn = document.getElementById('install_update_btn');
    const checkBtn = document.getElementById('check_update_btn');
    const resetBtn = document.getElementById('factory_reset_btn');

    if (statusArea) statusArea.style.display = 'block';
    if (progress) progress.style.display = 'none';
    if (installBtn) installBtn.style.display = 'none';
    if (checkBtn) checkBtn.disabled = true;
    if (resetBtn) resetBtn.disabled = true;
    if (statusText) statusText.innerText = "Wiping settings...";
    if (resetStatus) {
        resetStatus.style.display = 'block';
        resetStatus.innerText = "Wiping settings...";
    }

    try {
        const res = await fetch('/api/factory_reset', { method: 'POST' });
        if (!res.ok) throw new Error(`Reset failed: ${res.status}`);
        if (statusText) statusText.innerText = "Factory reset complete. Rebooting...";
        if (resetStatus) resetStatus.innerText = "Factory reset complete. Rebooting...";
        showToast(true);
    }
    catch (err) {
        isUpdating = false;
        if (statusText) statusText.innerText = `Factory reset failed: ${err.message}`;
        if (resetStatus) resetStatus.innerText = `Factory reset failed: ${err.message}`;
        if (checkBtn) checkBtn.disabled = false;
        if (resetBtn) resetBtn.disabled = false;
    }
}
