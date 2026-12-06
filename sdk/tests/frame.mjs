/**
 *    Name:         frame.mjs
 *    Description:  htmlsaturn's side of the SDK's frame checks: boots a disc image in htmlsaturn's headless
 *                  harness, runs it N frames with the input steps given, writes the frame as a PNG and, with
 *                  --dump, the chips' memories: sound RAM, the SCSP's registers and its slots as htmlsaturn
 *                  decodes them too (#84). The check of the frame is not here: sdk/tests/framecheck.py does it
 *                  for both emulators (#154), and the native chevoz_headless takes the same arguments.
 *    Version:      0.5.0
 *    Created:      17-11-2026
 *    Modified:     22-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Usage: node sdk/tests/frame.mjs <htmlsaturn-dir> <disc.cue> <frames> <bios file> --png <out.png> [--input <file.json>] [--dump <dir>]
 *    Exit: 0 the frame written, 1 no frame (no video, or VDP1's compose failed: a FAIL line says which), 2 a
 *    usage or load error.
 */

import { readFileSync, writeFileSync, mkdirSync } from "fs";
import { join, basename } from "path";
import { pathToFileURL } from "url";
import { deflateSync } from "zlib";

// The PNG writer of htmlsaturn's diag/vc-boot.mjs.
function crc32(buf)
{
	let c = ~0 >>> 0;
	for(let i = 0; i < buf.length; i++) { c ^= buf[i]; for(let k = 0; k < 8; k++) c = (c >>> 1) ^ (0xEDB88320 & -(c & 1)); }
	return (~c) >>> 0;
}
function chunk(type, data)
{
	const len = Buffer.alloc(4); len.writeUInt32BE(data.length >>> 0, 0);
	const cd = Buffer.concat([Buffer.from(type), data]);
	const crc = Buffer.alloc(4); crc.writeUInt32BE(crc32(cd), 0);
	return Buffer.concat([len, cd, crc]);
}
function png(w, h, rgba)
{
	const ihdr = Buffer.alloc(13);
	ihdr.writeUInt32BE(w, 0); ihdr.writeUInt32BE(h, 4); ihdr[8] = 8; ihdr[9] = 6;
	const raw = Buffer.alloc((w * 4 + 1) * h);
	for(let y = 0; y < h; y++) { raw[y * (w * 4 + 1)] = 0; for(let x = 0; x < w * 4; x++) raw[y * (w * 4 + 1) + 1 + x] = rgba[y * w * 4 + x]; }
	return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk("IHDR", ihdr), chunk("IDAT", deflateSync(raw)), chunk("IEND", Buffer.alloc(0))]);
}


// The one read of the chips' memories: #109's test reuses it through --dump, so the field names and
// the byte order live here alone. htmlsaturn's bus keeps each as a Uint8Array in the Saturn's own
// big-endian order, so they go out as they are, and Buffer.from(array) copies, so the files are the
// state at this frame and not a view that keeps changing under them.
function readMemories(bus)
{
	return {
		"vdp1-vram": Buffer.from(bus.vdp1Vram),
		"vdp2-vram": Buffer.from(bus.vdp2Vram),
		"cram": Buffer.from(bus.cram),
		"vdp2-regs": Buffer.from(bus.vdp2Regs),
		// #84: what the SCSP plays from, and its registers as the program wrote them.
		"sound-ram": Buffer.from(bus.soundRam),
		"scsp-regs": Buffer.from(bus.scspRam)
	};
}

// The SCSP's slots as htmlsaturn's engine decoded the registers and is playing them (scsp.js, _newSlot), in
// its own units (the addresses and the phase counter in fixed point, scsp.js's SCSP_FREQ_LB), so a test reads
// what the emulator does with the registers and not only the words the program wrote (#84). Null when the
// harness runs without the engine.
function readSlots(bus)
{
	const engine = bus.scspEngine;
	if(!engine) return null;
	return engine.slots.map(s => ({ num: s.num, key: s.key, pcm8b: s.pcm8b, lpctl: s.lpctl, sa: s.sa,
		lsa: s.lsa, lea: s.lea, fsft: s.fsft, finc: s.finc, fcnt: s.fcnt, ecurp: s.ecurp, ecnt: s.ecnt }));
}

function usage(message)
{
	if(message) console.error("frame.mjs: " + message);
	console.error("usage: node sdk/tests/frame.mjs <htmlsaturn-dir> <disc.cue> <frames> <bios file> --png <out.png> [--input <file.json>] [--dump <dir>]");
	process.exit(2);
}

const args = process.argv.slice(2);
const positional = [];
let pngArg = null;
let inputArg = null;
let dumpArg = null;
for(let i = 0; i < args.length; i++)
{
	if(args[i] === "--png") { if(i + 1 >= args.length) usage("--png needs a value"); pngArg = args[++i]; }
	// A sample that reads controllers needs the emulator's SMPC to report a given peripheral and its
	// buttons, and htmlsaturn takes them from its bus fields (peripheral1, pad1a, pad1b, an1x, an1y, an1r,
	// an1l, wheel1...). The steps go by frame so the BIOS boots with nothing pressed (#36). framecheck.py
	// has already checked the file's shape; whether each key is a bus field of its type is the emulator's.
	else if(args[i] === "--input") { if(i + 1 >= args.length) usage("--input needs a value"); inputArg = args[++i]; }
	// The dump is the chips' memories at the last frame, for a test that wants to look at them without
	// booting the disc again (#109).
	else if(args[i] === "--dump") { if(i + 1 >= args.length) usage("--dump needs a value"); dumpArg = args[++i]; }
	else positional.push(args[i]);
}
if(positional.length !== 4 || !pngArg) usage();
const [htmlsaturnDir, discCue, framesArg, biosPath] = positional;
if(!/^\d+$/.test(framesArg) || parseInt(framesArg, 10) < 1) usage("<frames> must be a positive integer");
const frames = parseInt(framesArg, 10);

let mod, inputSteps = null;
try
{
	if(inputArg) inputSteps = JSON.parse(readFileSync(inputArg, "utf8"));
	mod = await import(pathToFileURL(join(htmlsaturnDir, "headless.mjs")).href);
	mod.applyBios(basename(biosPath), new Uint8Array(readFileSync(biosPath)));
	mod.loadDiscFromCue(discCue);
	if(inputSteps)
	{
		for(let i = 0; i < inputSteps.length; i++)
		{
			const s = inputSteps[i];
			for(const key of Object.keys(s.set))
			{
				if(!(key in mod.bus)) throw new Error(inputArg + ": step " + i + " sets " + key + ": not a bus field");
				if(typeof s.set[key] !== typeof mod.bus[key]) throw new Error(inputArg + ": step " + i + " sets " + key + ": expected " + typeof mod.bus[key] + ", got " + typeof s.set[key]);
			}
		}
	}
}
catch(e) { usage(e.message); }

const { vdp1, vdp2, runFrame } = mod;
for(let f = 0; f < frames; f++)
{
	if(inputSteps)
	{
		for(const s of inputSteps)
		{
			if(s.frame === f)
			{
				for(const key of Object.keys(s.set)) mod.bus[key] = s.set[key];
				console.log("input: frame " + f + ", set " + Object.entries(s.set).map(([k, v]) => k + "=" + v).join(" "));
			}
		}
	}
	runFrame();
}

// The dump goes out whatever the frame gives: it is the state the program left the chips in at the
// last frame, which is what #109 reads, and a failing test (no video included) is exactly when it is wanted.
if(dumpArg)
{
	mkdirSync(dumpArg, { recursive: true });
	const memories = readMemories(mod.bus);
	const names = Object.keys(memories);
	for(const name of names) writeFileSync(join(dumpArg, name + ".bin"), memories[name]);
	const slots = readSlots(mod.bus);
	if(slots) writeFileSync(join(dumpArg, "scsp-slots.json"), JSON.stringify(slots, null, 1));
	console.log("dump " + dumpArg + ": " + names.map(n => n + ".bin").join(" ") + (slots ? " scsp-slots.json" : ""));
}

// The frame as htmlsaturn's page shows it (index.html, drawTv): VDP2's layers, then VDP1's framebuffer
// composed by priority, and every sprite pixel compose() leaves opaque (alpha not 0) put over the VDP2
// frame. compose() writes the sprite layer into vdp1.fb, not into vdp2.fb: diag/vc-boot.mjs, where this
// came from, skips that last step, and until #119 no sprite reached this frame.
const cfg = vdp2.configFromRegisters();
if(!cfg) { console.log("FAIL no video configured after " + frames + " frames"); process.exit(1); }
vdp2.render(cfg);
let sprites;
try { sprites = vdp1.compose(vdp2.priorities, vdp2.fb, vdp2.shadowOk); }
catch(e) { console.log("FAIL VDP1 compose: " + e.message); process.exit(1); }
// Byte by byte, RGBA, so the machine's endianness doesn't matter; the VDP2 frame keeps its own alpha,
// as the page does.
for(let i = 0, n = Math.min(sprites.length, vdp2.fb.length); i < n; i += 4)
{
	if(sprites[i + 3] === 0) continue;
	vdp2.fb[i] = sprites[i]; vdp2.fb[i + 1] = sprites[i + 1]; vdp2.fb[i + 2] = sprites[i + 2];
}
writeFileSync(pngArg, png(vdp2.width, vdp2.height, vdp2.fb));
process.exit(0);
