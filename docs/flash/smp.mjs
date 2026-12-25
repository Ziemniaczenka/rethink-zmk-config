// Copyright (c) 2026 Ziemniaczenka
// SPDX-License-Identifier: MIT
//
// MCUboot's USB serial recovery from JavaScript: SMP requests (CBOR) in the
// console framing of MCUboot's boot_serial.c. No page code here, so
// scripts/test_flash_page.mjs can run it in Node.

const PKT_START = [0x06, 0x09];
const PKT_CONT = [0x04, 0x14];
// Base64 characters a line: a multiple of 4, as MCUboot decodes each line by
// itself, under its 128-byte line buffers
const LINE_CHARS = 124;
// Six lines a packet: MCUboot has eight line buffers by default
export const CHUNK = 512;

const OP_WRITE = 2;
const GROUP_OS = 0;
const GROUP_IMAGE = 1;
const ID_RESET = 5;
const ID_UPLOAD = 1;

const IMAGE_MAGIC = 0x96f3b83d;
// Framework's MCUboot layout: slot0_partition
export const SLOT_SIZE = 934 * 1024;

// CRC-16/XMODEM
export function crc16(bytes) {
    let crc = 0;
    for (const b of bytes) {
        crc ^= b << 8;
        for (let i = 0; i < 8; i++) {
            crc = (crc & 0x8000 ? (crc << 1) ^ 0x1021 : crc << 1) & 0xffff;
        }
    }
    return crc;
}

function cborHead(major, n) {
    const m = major << 5;
    if (n < 24) return [m | n];
    if (n < 0x100) return [m | 24, n];
    if (n < 0x10000) return [m | 25, n >> 8, n & 0xff];
    return [m | 26, (n >>> 24) & 0xff, (n >>> 16) & 0xff, (n >>> 8) & 0xff, n & 0xff];
}

// A map of unsigned integers and Uint8Arrays
export function cborEncode(map) {
    const out = cborHead(5, Object.keys(map).length);
    for (const [key, value] of Object.entries(map)) {
        out.push(...cborHead(3, key.length), ...new TextEncoder().encode(key));
        if (value instanceof Uint8Array) {
            out.push(...cborHead(2, value.length), ...value);
        } else {
            out.push(...cborHead(0, value));
        }
    }
    return Uint8Array.from(out);
}

export function cborDecode(bytes) {
    let at = 0;
    const next = () => {
        if (at >= bytes.length) throw new Error('CBOR ends early');
        return bytes[at++];
    };
    const item = () => {
        const first = next();
        const major = first >> 5;
        const info = first & 31;
        const indefinite = info === 31;
        let n = info;
        if (info >= 24 && info <= 27) {
            n = 0;
            for (let i = 0; i < 1 << (info - 24); i++) n = n * 256 + next();
        }
        switch (major) {
            case 0:
                return n;
            case 1:
                return -1 - n;
            case 2:
            case 3: {
                if (indefinite || at + n > bytes.length) throw new Error('Bad CBOR string');
                const s = bytes.slice(at, at + n);
                at += n;
                return major === 2 ? s : new TextDecoder().decode(s);
            }
            case 4:
            case 5: {
                const list = [];
                const count = major === 5 ? 2 * n : n;
                while (indefinite ? bytes[at] !== 0xff : list.length < count) list.push(item());
                if (indefinite) at++;
                if (major === 4) return list;
                const map = {};
                for (let i = 0; i < list.length; i += 2) map[list[i]] = list[i + 1];
                return map;
            }
            case 7:
                return { 20: false, 21: true }[info] ?? null;
            default:
                throw new Error('Unexpected CBOR');
        }
    };
    return item();
}

export function encodeFrame({ op, group, id, seq, payload }) {
    const len = 8 + payload.length;
    const raw = new Uint8Array(2 + len + 2);
    const view = new DataView(raw.buffer);
    view.setUint16(0, len + 2);
    view.setUint8(2, op);
    view.setUint16(4, payload.length);
    view.setUint16(6, group);
    view.setUint8(8, seq);
    view.setUint8(9, id);
    raw.set(payload, 10);
    view.setUint16(2 + len, crc16(raw.subarray(2, 2 + len)));

    const text = btoa(String.fromCharCode(...raw));
    const out = [];
    for (let i = 0; i < text.length; i += LINE_CHARS) {
        out.push(...(i === 0 ? PKT_START : PKT_CONT));
        for (const c of text.slice(i, i + LINE_CHARS)) out.push(c.charCodeAt(0));
        out.push(0x0a);
    }
    return Uint8Array.from(out);
}

// Feed it bytes as they come; returns the packets completed by them. Anything
// else on the port (log lines) is skipped.
export class FrameDecoder {
    #line = [];
    #raw = null;

    push(bytes) {
        const packets = [];
        for (const b of bytes) {
            if (b !== 0x0a) {
                if (this.#line.length < 4096) this.#line.push(b);
                continue;
            }
            const packet = this.#endLine(this.#line);
            this.#line = [];
            if (packet) packets.push(packet);
        }
        return packets;
    }

    #endLine(line) {
        const starts = (mark) => line[0] === mark[0] && line[1] === mark[1];
        if (starts(PKT_START)) {
            this.#raw = [];
        } else if (!starts(PKT_CONT) || !this.#raw) {
            return null;
        }
        try {
            const text = String.fromCharCode(...line.slice(2)).trim();
            for (const c of atob(text)) this.#raw.push(c.charCodeAt(0));
        } catch {
            this.#raw = null;
            return null;
        }
        const raw = this.#raw;
        if (raw.length < 2) return null;
        const len = (raw[0] << 8) | raw[1];
        if (raw.length < 2 + len) return null;
        this.#raw = null;
        // The CRC over data and CRC is 0
        if (raw.length !== 2 + len || len < 10 || crc16(raw.slice(2)) !== 0) return null;
        const p = Uint8Array.from(raw.slice(2, len));
        return {
            op: p[0],
            group: (p[4] << 8) | p[5],
            seq: p[6],
            id: p[7],
            payload: p.slice(8),
        };
    }
}

// Version and size of a signed MCUboot image; throws if it isn't one that fits
export function checkImage(image) {
    if (image.length < 32) throw new Error('This file is too short for a firmware image.');
    const view = new DataView(image.buffer, image.byteOffset, image.byteLength);
    if (view.getUint32(0, true) !== IMAGE_MAGIC) {
        throw new Error('This is not a signed firmware image (.signed.bin).');
    }
    const header = view.getUint16(8, true);
    const body = view.getUint32(12, true);
    if (header + body >= image.length) throw new Error('The file is incomplete: download it again.');
    if (image.length > SLOT_SIZE) throw new Error("This image doesn't fit the keyboard.");
    return `${image[20]}.${image[21]}.${view.getUint16(22, true)}`;
}

// The bootloader behind write(bytes), its answers through receive(bytes)
export class Bootloader {
    #write;
    #decoder = new FrameDecoder();
    #seq = 0;
    #waiting = null;

    constructor(write) {
        this.#write = write;
    }

    receive(bytes) {
        for (const p of this.#decoder.push(bytes)) {
            // A late answer to an earlier try has another number
            if (this.#waiting && p.seq === this.#waiting.seq) this.#waiting.done(p);
        }
    }

    async #once(group, id, map, timeout) {
        const seq = this.#seq;
        this.#seq = (this.#seq + 1) & 0xff;
        let timer;
        const answer = new Promise((resolve, reject) => {
            this.#waiting = { seq, done: resolve };
            timer = setTimeout(() => reject(new Error('timeout')), timeout);
        });
        // Rejected before it is awaited, if the write fails or takes too long
        answer.catch(() => {});
        try {
            await this.#write(encodeFrame({ op: OP_WRITE, group, id, seq, payload: cborEncode(map) }));
            return cborDecode((await answer).payload);
        } finally {
            clearTimeout(timer);
            this.#waiting = null;
        }
    }

    async #request(group, id, map, timeout, tries) {
        for (let left = tries; ; left--) {
            try {
                return await this.#once(group, id, map, timeout);
            } catch (e) {
                if (e.message !== 'timeout') throw e;
                if (left <= 1) throw new Error("The bootloader doesn't answer.");
            }
        }
    }

    // progress(bytes done, bytes in all)
    async upload(image, progress = () => {}) {
        checkImage(image);
        let off = 0;
        let stuck = 0;
        while (off < image.length) {
            const map = { off, data: image.slice(off, off + CHUNK) };
            if (off === 0) map.len = image.length;
            // The first one may erase the whole slot
            const r = await this.#request(GROUP_IMAGE, ID_UPLOAD, map, off === 0 ? 15000 : 3000, 4);
            if (r.rc) throw new Error(`The bootloader refused the image (error ${r.rc}).`);
            if (!Number.isInteger(r.off) || r.off < 0 || r.off > image.length) {
                throw new Error('The bootloader gave an answer that makes no sense.');
            }
            // It says where to go on, which may be earlier after a lost answer
            stuck = r.off > off ? 0 : stuck + 1;
            if (stuck > 5) throw new Error('The upload is stuck.');
            off = r.off;
            progress(off, image.length);
        }
    }

    async reset() {
        const r = await this.#request(GROUP_OS, ID_RESET, {}, 3000, 2);
        if (r.rc) throw new Error(`The keyboard didn't restart (error ${r.rc}).`);
    }
}
