const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const board = 'esp32-wled-esp32-ota-quinled-rgbw';
const version = n => '0.0.5-quinled.' + n;
const file = n => 'OTA_Hyperk_' + version(n) + '_' + board + '.bin';
const release = n => ({tag_name: version(n), prerelease: /alpha|beta|rc/.test(n), assets: [{name: file(n), digest:'sha256:'+'a'.repeat(64)}]});
const elements = {};
const context = vm.createContext({
    window: {}, cfgBoardArchitecture: board, cfgDeviceArchitecture: 'ESP32',
    document: {getElementById: id => elements[id] ??= {style: {}}},
    fetch: async () => ({ok: true, json: async () => releases})
});
vm.runInContext(fs.readFileSync('data/ota.js', 'utf8'), context);

let releases;
async function check(installed, available, channel, expected, direction) {
    releases = available.map(release);
    context.cfgDeviceVersion = version(installed);
    context.document.getElementById('ota_channel').value = channel;
    await context.checkFirmwareUpdates();
    assert.equal(vm.runInContext('remoteV', context), version(expected));
    assert.equal(vm.runInContext('updateCase', context), direction);
    const button = elements.install_update_btn;
    assert.equal(button.style.display, direction ? 'block' : 'none');
    if (direction) {
        assert.equal(button.innerText, direction < 0 ? 'Install Update' : 'Downgrade Firmware');
        assert.ok(vm.runInContext('otaFirmwareUrl', context).endsWith('/' + version(expected) + '/' + file(expected)));
        assert.equal(vm.runInContext('otaDigest', context),'a'.repeat(64));
    }
}

(async () => {
    await check('3-alpha1', ['3-alpha2'], 'testing', '3-alpha2', -1);
    await check('3-alpha1', ['3-alpha2', '3'], 'stable', '3', -1);
    await check('3-alpha2', ['3-alpha2', '3-alpha10'], 'testing', '3-alpha10', -1);
    await check('3-rc1', ['3-beta2', '3', '3-rc1'], 'testing', '3', -1);
    await check('3-alpha1', ['4-alpha1', '2'], 'stable', '2', 1);
    await check('4-alpha1', ['4-alpha1', '2'], 'testing', '4-alpha1', 0);
    assert.match(context.uploadPrompt('Install?', version('3')), /Export/);
    context.settingsForm = {querySelectorAll: () => []};
    context.setTimeout = resolve => resolve();
    context.AbortSignal = AbortSignal;
    const expected = version('4-alpha2'), status = {};
    const boots = [
        {VERSION:expected,OTA_PENDING:true},
        {VERSION:version('4-alpha1')},
        {VERSION:expected,OTA_PENDING:false,OTA:'Confirmed'}
    ];
    context.fetch = async () => ({ok:true, json:async () => boots.shift()});
    await context.verifyRestart(expected,status);
    assert.match(status.innerText, /rolled back/);
    await context.verifyRestart(expected,status);
    assert.match(status.innerText, /alpha2.*Confirmed/);
    console.log('OTA release selection, downgrade warning, verification and rollback detection passed');
})().catch(error => { console.error(error); process.exitCode = 1; });
