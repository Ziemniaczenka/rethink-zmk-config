// Copyright (c) 2026 Ziemniaczenka
// SPDX-License-Identifier: MIT
//
// Tests docs/flash/smp.mjs against a stand-in for MCUboot's serial recovery
// (boot_serial.c): node scripts/test_flash_page.mjs [image.signed.bin]

import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import {
    Bootloader, CHUNK, FrameDecoder, SLOT_SIZE, cborDecode, checkImage, crc16, encodeFrame,
} from '../docs/flash/smp.mjs';

function testImage(size) {
    const image = new Uint8Array(size);
    for (let i = 0; i < size; i++) image[i] = (i * 31 + (i >> 8)) & 0xff;
    const v = new DataView(image.buffer);
    v.setUint32(0, 0x96f3b83d, true);
    v.setUint16(8, 0x800, true);
    v.setUint32(12, size - 0x800 - 200, true);
    image.set([1, 2, 3, 0], 20);
    return image;
}

// Writes in 16-byte units like the nRF54L's RRAM; faults(n) may return
// 'lost' (no answer), 'deaf' (packet not received) or 'garbled' for packet n
class FakeMcuboot {
    slot = null;
    off = 0;
    resets = 0;
    packets = 0;
    #in = new FrameDecoder();

    constructor(send, faults = () => null) {
        this.send = send;
        this.faults = faults;
    }

    write(bytes) {
        let start = 0;
        let lines = 0;
        for (let i = 0; i < bytes.length; i++) {
            if (bytes[i] === 0x0a) {
                assert(i + 1 - start <= 128, 'line longer than MCUboot takes');
                assert.equal((i - start - 2) % 4, 0, 'line not whole base64');
                start = i + 1;
                lines++;
            }
        }
        assert(lines <= 8, 'more lines than MCUboot has buffers');
        for (const p of this.#in.push(bytes)) this.#handle(p);
    }

    #handle(p) {
        const fault = this.faults(this.packets++);
        if (fault === 'deaf') return;
        const r = { rc: 0 };
        const req = cborDecode(p.payload);
        if (p.group === 0 && p.id === 5) {
            this.resets++;
        } else {
            assert.equal(p.group, 1);
            assert.equal(p.id, 1);
            assert.equal(p.op, 2);
            if (req.off === 0) {
                this.slot = new Uint8Array(req.len);
                this.off = 0;
            }
            if (req.off === this.off) {
                let n = req.data.length;
                if (this.off + n < this.slot.length) n -= n % 16;
                this.slot.set(req.data.slice(0, n), this.off);
                this.off += n;
            }
            r.off = this.off;
        }
        // An indefinite map, as zcbor writes it
        const payload = [0xbf];
        for (const [k, v] of Object.entries(r)) {
            payload.push(0x60 | k.length, ...Buffer.from(k), 0x1a, v >>> 24, (v >> 16) & 255, (v >> 8) & 255, v & 255);
        }
        payload.push(0xff);
        const out = encodeFrame({ op: p.op + 1, group: p.group, id: p.id, seq: p.seq, payload: Uint8Array.from(payload) });
        if (fault === 'lost') return;
        if (fault === 'garbled') out[10] ^= 1;
        // In odd pieces, after a log line
        setTimeout(() => {
            this.send(Buffer.from('I: log line\n'));
            for (let i = 0; i < out.length; i += 7) this.send(out.slice(i, i + 7));
        });
    }
}

async function flash(image, faults) {
    let boot;
    const mcuboot = new FakeMcuboot((b) => boot.receive(b), faults);
    boot = new Bootloader(async (b) => mcuboot.write(b));
    let last = 0;
    await boot.upload(image, (done) => { last = done; });
    await boot.reset();
    assert.deepEqual(mcuboot.slot, image);
    assert.equal(last, image.length);
    assert(mcuboot.resets >= 1);
    return mcuboot;
}

const tests = {
    'CRC-16/XMODEM check value': () => assert.equal(crc16(Buffer.from('123456789')), 0x31c3),
    'uploads and restarts': async () => {
        const m = await flash(testImage(20 * CHUNK));
        assert.equal(m.packets, 21);
    },
    'a size that is no multiple of anything': () => flash(testImage(7 * CHUNK + 345)),
    'lost, garbled and unheard packets': () =>
        flash(testImage(10 * CHUNK + 5), (n) => ({ 0: 'deaf', 3: 'lost', 6: 'garbled', 9: 'deaf' })[n]),
    'gives up on a silent bootloader': () =>
        assert.rejects(flash(testImage(8 * CHUNK), (n) => (n > 4 ? 'deaf' : null)), /doesn't answer/),
    'refuses other files': () => {
        assert.throws(() => checkImage(new Uint8Array(5000)), /not a signed/);
        assert.throws(() => checkImage(new Uint8Array(10)), /too short/);
        assert.throws(() => checkImage(testImage(9000).slice(0, 6000)), /incomplete/);
        assert.throws(() => checkImage(testImage(SLOT_SIZE + 1)), /doesn't fit/);
        assert.equal(checkImage(testImage(9000)), '1.2.3');
    },
};
if (process.argv[2]) {
    const image = new Uint8Array(readFileSync(process.argv[2]));
    tests[`a real image, version ${checkImage(image)}`] = () => flash(image);
}

// All at once: most of the time goes to waiting for timeouts
const results = await Promise.allSettled(Object.values(tests).map(async (t) => t()));
results.forEach((r, i) => {
    console.log(`${r.status === 'fulfilled' ? 'ok  ' : 'FAIL'} ${Object.keys(tests)[i]}`);
    if (r.reason) console.log(r.reason);
});
process.exitCode = results.some((r) => r.reason) ? 1 : 0;
