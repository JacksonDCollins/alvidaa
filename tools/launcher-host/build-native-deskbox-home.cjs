#!/usr/bin/env node
/* Build the Deskbox native Home candidate (deskbox-home) (Lane 3, operation-ui).
 *
 * Vendor-containing output stays private (firmware/ or /tmp/). The stock
 * sha256 pins the exact TV revision; the installer passes the model hash.
 * Default: the operation-ui launcher verified with this variant (43Q60QUV,
 * V0000.09.60L.Q0623; the same bundle as the 65a85qevs profile in models.json).
 */
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const { hash } = require('./native-trial.cjs');

const STOCK_HASH = '5c9e0aeaa2eb5653cc8fda0fab7690ed0bacefd2f3801c8f61be9e99c41720d3';
const PARTS = [
  'native-platform-75u8qtuk.js',
  'deskbox-home.js',
  'native-entry.js'
];

function build(stockFile, output, expect = STOCK_HASH) {
  const stock = fs.readFileSync(stockFile);
  assert.equal(hash(stock), expect, 'wrong operation-ui stock launcher revision');
  const candidate = '/* ALVIDAA_DESKBOX_NATIVE_HOME_V1 */\n' + stock + '\n;\n' +
    PARTS.map(file => fs.readFileSync(path.join(__dirname, file), 'utf8')).join('\n;\n');
  new vm.Script(candidate, { filename: 'deskbox-home-candidate.js' });
  if (output) {
    const target = path.resolve(output);
    const privateRoot = path.resolve(__dirname, '../../firmware') + path.sep;
    assert.ok(target.startsWith(privateRoot) || target.startsWith('/tmp/'),
      'vendor-containing output must stay private');
    fs.mkdirSync(path.dirname(target), { recursive: true });
    fs.writeFileSync(target, candidate, { mode: 0o600 });
    fs.chmodSync(target, 0o600);
  }
  return candidate;
}

if (require.main === module) {
  const [stock, output, expect] = process.argv.slice(2);
  assert.ok(stock && output,
    'Usage: build-native-deskbox-home.cjs private-stock.js private-output.js [expected-sha256]');
  const candidate = build(stock, output, expect || STOCK_HASH);
  const buf = Buffer.from(candidate);
  console.log('Built Deskbox native Home: ' + buf.length + ' bytes; sha256 ' + hash(buf));
}

module.exports = { build, PARTS, STOCK_HASH };
