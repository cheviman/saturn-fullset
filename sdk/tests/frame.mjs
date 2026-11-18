/**
 *    Name:         frame.mjs
 *    Description:  Boots a disc image in htmlsaturn's headless harness, runs it N frames, writes the
 *                  frame as a PNG and checks regions of it against the colours the program draws.
 *    Version:      0.2.0
 *    Created:      17-11-2026
 *    Modified:     18-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Usage: node sdk/tests/frame.mjs <htmlsaturn-dir> <disc.cue> <expected.json> [out.png] [--bios us|eur|jp|<path>] [--scale N] [--input <file.json>]
 *    Exit: 0 every region matches, 1 a region differs or there is no video, 2 a usage or load error.
 *
 *    The expected colours come from the program's own source (what it asks the chips to draw), never
 *    from a frame that was looked at: a test written against observed behaviour fossilizes the bug.
 */

import { readFileSync, writeFileSync } from "fs";
import { join, basename, dirname } from "path";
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

function usage(message)
{
	if(message) console.error("frame.mjs: " + message);
	console.error("usage: node sdk/tests/frame.mjs <htmlsaturn-dir> <disc.cue> <expected.json> [out.png] [--bios us|eur|jp|<path>] [--scale N] [--input <file.json>]");
	process.exit(2);
}

const args = process.argv.slice(2);
const positional = [];
let biosArg = "us";
let scaleArg = null;
let inputArg = null;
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
	else positional.push(args[i]);
}
if(positional.length < 3 || positional.length > 4) usage();
const [htmlsaturnDir, discCue, expectedPath] = positional;

let expected, mod, inputSteps;
try
{
	expected = JSON.parse(readFileSync(expectedPath, "utf8"));
	if(!Number.isInteger(expected.frames) || expected.frames < 1) throw new Error(expectedPath + ": 'frames' must be a positive integer");
	if(!Array.isArray(expected.regions) || expected.regions.length === 0) throw new Error(expectedPath + ": 'regions' must be a non-empty list");
	for(const r of expected.regions)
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

// The frame as vc-boot.mjs renders it: VDP2's layers, then VDP1's framebuffer composed by priority.
const cfg = vdp2.configFromRegisters();
if(!cfg) { console.log("FAIL no video configured after " + expected.frames + " frames"); process.exit(1); }
vdp2.render(cfg);
try { vdp1.compose(vdp2.priorities, vdp2.fb, vdp2.shadowOk); }
catch(e) { console.log("FAIL VDP1 compose: " + e.message); process.exit(1); }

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
for(const r of expected.regions)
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
