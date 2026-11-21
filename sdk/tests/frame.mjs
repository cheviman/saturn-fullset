/**
 *    Name:         frame.mjs
 *    Description:  Boots a disc image in htmlsaturn's headless harness, runs it N frames, writes the
 *                  frame as a PNG and checks it against the colours the program draws: the whole frame
 *                  against a reference PNG (its pixels of alpha 0 left undecided, #120) and/or named
 *                  regions of it. --dump writes the chips' memories so another test can read them
 *                  without booting the disc again: sound RAM, the SCSP's registers and its slots as
 *                  htmlsaturn decodes them too (#84).
 *    Version:      0.4.1
 *    Created:      17-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Usage: node sdk/tests/frame.mjs <htmlsaturn-dir> <disc.cue> <expected.json> [out.png] [--bios us|eur|jp|<path>] [--scale N] [--input <file.json>] [--dump <dir>]
 *    Exit: 0 everything matches, 1 the frame or a region differs or there is no video, 2 a usage or load error.
 *
 *    The expected colours come from the program's own source (what it asks the chips to draw), never
 *    from a frame that was looked at: a test written against observed behaviour fossilizes the bug.
 */

import { readFileSync, writeFileSync, mkdirSync } from "fs";
import { join, basename, dirname } from "path";
import { pathToFileURL } from "url";
import { deflateSync, inflateSync } from "zlib";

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

// The PNG reader for the whole-frame comparison. zlib is a built-in and the format needs nothing else,
// so a reference frame costs no dependency; only what the writer above produces (8-bit, colour type 2
// or 6, no interlace, the five row filters) is accepted. Anything else is a usage error that names the
// file and what it has, because a reference the test cannot read is a broken test, not a bad frame.
function readPng(path)
{
	const buf = readFileSync(path);
	if(buf.length < 8 || buf.readUInt32BE(0) !== 0x89504E47 || buf.readUInt32BE(4) !== 0x0D0A1A0A)
		throw new Error(path + ": not a PNG (bad signature)");
	let w = 0, h = 0, colorType = -1, sawIhdr = false;
	const idat = [];
	for(let p = 8; p + 8 <= buf.length; )
	{
		const len = buf.readUInt32BE(p);
		const type = buf.toString("latin1", p + 4, p + 8);
		if(p + 12 + len > buf.length) throw new Error(path + ": truncated " + type + " chunk");
		const data = buf.subarray(p + 8, p + 8 + len);
		if(type === "IHDR")
		{
			if(len !== 13) throw new Error(path + ": IHDR is " + len + " bytes, expected 13");
			w = data.readUInt32BE(0);
			h = data.readUInt32BE(4);
			const depth = data[8];
			colorType = data[9];
			const interlace = data[12];
			if(depth !== 8) throw new Error(path + ": bit depth " + depth + ", only 8 is supported");
			if(colorType !== 2 && colorType !== 6) throw new Error(path + ": colour type " + colorType + ", only 2 (RGB) and 6 (RGBA) are supported");
			if(interlace !== 0) throw new Error(path + ": interlace " + interlace + ", only 0 (none) is supported");
			sawIhdr = true;
		}
		else if(type === "IDAT") idat.push(data);
		else if(type === "IEND") break;
		p += 12 + len;
	}
	if(!sawIhdr) throw new Error(path + ": no IHDR chunk");
	const channels = colorType === 6 ? 4 : 3;
	const stride = w * channels;
	const raw = inflateSync(Buffer.concat(idat));
	if(raw.length < (stride + 1) * h) throw new Error(path + ": " + raw.length + " bytes of pixel data, expected " + ((stride + 1) * h));
	const rgba = Buffer.alloc(w * h * 4);
	let prev = Buffer.alloc(stride);
	for(let y = 0; y < h; y++)
	{
		const filter = raw[y * (stride + 1)];
		if(filter > 4) throw new Error(path + ": row filter " + filter + " on row " + y + ", only 0-4 are defined");
		const line = raw.subarray(y * (stride + 1) + 1, y * (stride + 1) + 1 + stride);
		const cur = Buffer.alloc(stride);
		for(let i = 0; i < stride; i++)
		{
			const a = i >= channels ? cur[i - channels] : 0;	// the pixel to the left
			const b = prev[i];					// the pixel above
			const c = i >= channels ? prev[i - channels] : 0;	// the pixel up and to the left
			let v = line[i];
			if(filter === 1) v += a;
			else if(filter === 2) v += b;
			else if(filter === 3) v += (a + b) >> 1;
			else if(filter === 4)
			{
				const pa = Math.abs(b - c), pb = Math.abs(a - c), pc = Math.abs(a + b - 2 * c);
				v += pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
			}
			cur[i] = v & 0xFF;
		}
		for(let x = 0; x < w; x++)
		{
			rgba[(y * w + x) * 4] = cur[x * channels];
			rgba[(y * w + x) * 4 + 1] = cur[x * channels + 1];
			rgba[(y * w + x) * 4 + 2] = cur[x * channels + 2];
			rgba[(y * w + x) * 4 + 3] = channels === 4 ? cur[x * channels + 3] : 255;
		}
		prev = cur;
	}
	return { w, h, rgba };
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
	console.error("usage: node sdk/tests/frame.mjs <htmlsaturn-dir> <disc.cue> <expected.json> [out.png] [--bios us|eur|jp|<path>] [--scale N] [--input <file.json>] [--dump <dir>]");
	process.exit(2);
}

const args = process.argv.slice(2);
const positional = [];
let biosArg = "us";
let scaleArg = null;
let inputArg = null;
let dumpArg = null;
for(let i = 0; i < args.length; i++)
{
	if(args[i] === "--bios") { if(i + 1 >= args.length) usage("--bios needs a value"); biosArg = args[++i]; }
	else if(args[i] === "--scale")
	{
		if(i + 1 >= args.length) usage("--scale needs a value");
		const s = args[++i];
		if(!/^\d+$/.test(s)) usage("--scale must be an integer");
		const n = parseInt(s, 10);
		if(n < 2 || n > 8) usage("--scale must be between 2 and 8");
		scaleArg = n;
	}
	// A sample that reads controllers needs the emulator's SMPC to report a given peripheral and its
	// buttons, and htmlsaturn takes them from its bus fields (peripheral1, pad1a, pad1b, an1x, an1y, an1r,
	// an1l, wheel1...). The steps go by frame so the BIOS boots with nothing pressed (#36).
	else if(args[i] === "--input")
	{
		if(i + 1 >= args.length) usage("--input needs a value");
		inputArg = args[++i];
	}
	// The dump is the chips' memories at the last frame, for a test that wants to look at them without
	// booting the disc again (#109).
	else if(args[i] === "--dump")
	{
		if(i + 1 >= args.length) usage("--dump needs a value");
		dumpArg = args[++i];
	}
	else positional.push(args[i]);
}
if(positional.length < 3 || positional.length > 4) usage();
const [htmlsaturnDir, discCue, expectedPath] = positional;

let expected, mod, inputSteps, regions = [];
let expectedFrame = null, expectedPngPath = null;
try
{
	expected = JSON.parse(readFileSync(expectedPath, "utf8"));
	if(!Number.isInteger(expected.frames) || expected.frames < 1) throw new Error(expectedPath + ": 'frames' must be a positive integer");
	// A whole-frame reference PNG and named regions are both optional, but one of the two has to be there.
	const hasPng = "png" in expected;
	if(!hasPng && (!Array.isArray(expected.regions) || expected.regions.length === 0)) throw new Error(expectedPath + ": 'regions' must be a non-empty list");
	regions = Array.isArray(expected.regions) ? expected.regions : [];
	for(const r of regions)
	{
		if(!r.name) throw new Error(expectedPath + ": region missing 'name'");
		const hasRgb = "rgb555" in r;
		const hasAllowed = "allowed" in r;
		if(hasRgb === hasAllowed) throw new Error(expectedPath + ": region '" + r.name + "' must have either 'rgb555' or 'allowed'");
		if(hasAllowed)
		{
			if(!Array.isArray(r.allowed) || r.allowed.length === 0) throw new Error(expectedPath + ": region '" + r.name + "' 'allowed' must be a non-empty list");
			for(const c of r.allowed)
				if(!Array.isArray(c) || c.length !== 3) throw new Error(expectedPath + ": region '" + r.name + "' 'allowed' entries must be [r,g,b]");
			if("atLeast" in r)
			{
				const al = r.atLeast;
				if(!al || !Array.isArray(al.rgb555) || al.rgb555.length !== 3) throw new Error(expectedPath + ": region '" + r.name + "' 'atLeast.rgb555' must be [r,g,b]");
				if(!Number.isInteger(al.count) || al.count < 0) throw new Error(expectedPath + ": region '" + r.name + "' 'atLeast.count' must be a non-negative integer");
			}
		}
	}
	if(hasPng)
	{
		if(typeof expected.png !== "string" || expected.png.length === 0) throw new Error(expectedPath + ": 'png' must be a path");
		expectedPngPath = join(dirname(expectedPath), expected.png);
		expectedFrame = readPng(expectedPngPath);
	}
	if(inputArg)
	{
		inputSteps = JSON.parse(readFileSync(inputArg, "utf8"));
		if(!Array.isArray(inputSteps) || inputSteps.length === 0) throw new Error(inputArg + ": must be a non-empty list");
		for(let i = 0; i < inputSteps.length; i++)
		{
			const s = inputSteps[i];
			if(!Number.isInteger(s.frame) || s.frame < 0 || s.frame >= expected.frames) throw new Error(inputArg + ": step " + i + " 'frame' must be an integer between 0 and " + (expected.frames - 1));
			if(!s.set || typeof s.set !== "object" || Array.isArray(s.set) || Object.keys(s.set).length === 0) throw new Error(inputArg + ": step " + i + " 'set' must be a non-empty object");
		}
	}
	mod = await import(pathToFileURL(join(htmlsaturnDir, "headless.mjs")).href);
	const biosPath = ["us", "eur", "jp"].includes(biosArg) ? mod.resolveBios(biosArg) : biosArg;
	mod.applyBios(basename(biosPath), new Uint8Array(readFileSync(biosPath)));
	mod.loadDiscFromCue(discCue);
	if(inputArg && inputSteps)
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
for(let f = 0; f < expected.frames; f++)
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

// The dump goes out whatever the checks give: it is the state the program left the chips in at the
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
if(!cfg) { console.log("FAIL no video configured after " + expected.frames + " frames"); process.exit(1); }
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

const w = vdp2.width, h = vdp2.height, fb = vdp2.fb;
const vis = fb;

const outPng = positional[3] || join(dirname(discCue), basename(discCue, ".cue") + ".f" + expected.frames + ".png");
writeFileSync(outPng, png(w, h, vis));

let scaledPng = null;
if(scaleArg)
{
	const sw = w * scaleArg, sh = h * scaleArg;
	const scaledFb = Buffer.alloc(sw * sh * 4);
	for(let y = 0; y < h; y++)
		for(let x = 0; x < w; x++)
		{
			const src = (y * w + x) * 4;
			for(let dy = 0; dy < scaleArg; dy++)
				for(let dx = 0; dx < scaleArg; dx++)
				{
					const dst = ((y * scaleArg + dy) * sw + (x * scaleArg + dx)) * 4;
					scaledFb[dst] = vis[src];
					scaledFb[dst + 1] = vis[src + 1];
					scaledFb[dst + 2] = vis[src + 2];
					scaledFb[dst + 3] = vis[src + 3];
				}
		}
	scaledPng = outPng.replace(/\.png$/, ".x" + scaleArg + ".png");
	writeFileSync(scaledPng, png(sw, sh, scaledFb));
}

// Compared in 5 bits per channel (value >> 3): the program draws RGB1555, and how an emulator widens
// 5 bits to 8 (a shift, or the top bits repeated) must not decide the result.
let allOk = true;

// The whole-frame comparison runs first: a frame that differs anywhere is the bigger news, and the
// named regions then say where.
if(expectedFrame)
{
	if(expectedFrame.w !== w || expectedFrame.h !== h)
	{
		console.log("FAIL frame: " + expectedPngPath + " is " + expectedFrame.w + "x" + expectedFrame.h + ", the frame is " + w + "x" + h);
		allOk = false;
	}
	else
	{
		const ref = expectedFrame.rgba;
		let diff = 0, decided = 0;
		const first = [];
		for(let y = 0; y < h; y++)
			for(let x = 0; x < w; x++)
			{
				const i = (y * w + x) * 4;
				// A reference pixel of alpha 0 is one the rules leave undecided (a scaled sprite's edge,
				// #120): the regions say what is known there.
				if(ref[i + 3] === 0) continue;
				decided++;
				const got = [vis[i] >> 3, vis[i + 1] >> 3, vis[i + 2] >> 3];
				const want = [ref[i] >> 3, ref[i + 1] >> 3, ref[i + 2] >> 3];
				if(got[0] !== want[0] || got[1] !== want[1] || got[2] !== want[2])
				{
					if(first.length < 8) first.push("     (" + x + "," + y + ") = [" + got.join(",") + "], expected [" + want.join(",") + "]");
					diff++;
				}
			}
		const undecided = (decided < w * h) ? ", " + (w * h - decided) + " undecided" : "";
		if(diff === 0) console.log("ok   frame (" + expectedPngPath + undecided + ")");
		else
		{
			console.log("FAIL frame: " + diff + " of " + decided + " pixels differ from " + expectedPngPath + undecided);
			for(const line of first) console.log(line);
			allOk = false;
		}
	}
}

for(const r of regions)
{
	if(r.x < 0 || r.y < 0 || r.x + r.w > w || r.y + r.h > h)
	{
		console.log("FAIL " + r.name + ": region " + r.x + "," + r.y + " " + r.w + "x" + r.h + " outside the " + w + "x" + h + " frame");
		allOk = false;
		continue;
	}
	if("rgb555" in r)
	{
		let diff = 0, first = null;
		for(let y = r.y; y < r.y + r.h; y++)
			for(let x = r.x; x < r.x + r.w; x++)
			{
				const i = (y * w + x) * 4;
				const got = [vis[i] >> 3, vis[i + 1] >> 3, vis[i + 2] >> 3];
				if(got[0] !== r.rgb555[0] || got[1] !== r.rgb555[1] || got[2] !== r.rgb555[2])
				{
					if(!first) first = { x, y, got };
					diff++;
				}
			}
		if(diff === 0) console.log("ok   " + r.name);
		else
		{
			console.log("FAIL " + r.name + ": " + diff + " of " + (r.w * r.h) + " pixels differ; first at (" + first.x + "," + first.y + ") = [" +
				first.got.join(",") + "] (5-bit), expected [" + r.rgb555.join(",") + "]");
			allOk = false;
		}
	}
	else
	{
		const allowedSet = new Set();
		for(const c of r.allowed) allowedSet.add(c[0] + "," + c[1] + "," + c[2]);
		let outside = 0, firstOutside = null;
		let atLeastCount = 0;
		if("atLeast" in r)
		{
			const target = r.atLeast.rgb555;
			for(let y = r.y; y < r.y + r.h; y++)
				for(let x = r.x; x < r.x + r.w; x++)
				{
					const i = (y * w + x) * 4;
					if((vis[i] >> 3) === target[0] && (vis[i + 1] >> 3) === target[1] && (vis[i + 2] >> 3) === target[2]) atLeastCount++;
				}
		}
		for(let y = r.y; y < r.y + r.h; y++)
			for(let x = r.x; x < r.x + r.w; x++)
			{
				const i = (y * w + x) * 4;
				const got = [vis[i] >> 3, vis[i + 1] >> 3, vis[i + 2] >> 3];
				const key = got[0] + "," + got[1] + "," + got[2];
				if(!allowedSet.has(key))
				{
					if(!firstOutside) firstOutside = { x, y, got };
					outside++;
				}
			}
		const reasons = [];
		if(outside > 0) reasons.push(outside + " pixels outside the allowed colours; first at (" + firstOutside.x + "," + firstOutside.y + ") = [" + firstOutside.got.join(",") + "]");
		if("atLeast" in r && atLeastCount < r.atLeast.count) reasons.push(atLeastCount + " pixels of [" + r.atLeast.rgb555.join(",") + "], at least " + r.atLeast.count + " expected");
		if(reasons.length === 0) console.log("ok   " + r.name);
		else
		{
			console.log("FAIL " + r.name + ": " + reasons.join("; "));
			allOk = false;
		}
	}
}
let frameLine = "frame " + w + "x" + h + ", " + expected.frames + " frames, png " + outPng;
if(scaledPng) frameLine += ", scaled " + scaledPng;
console.log(frameLine);
process.exit(allOk ? 0 : 1);
