// What the MCP server and build_all.js do with network projects of MSXgl. Only needs Node.
const fs = require("fs");
const path = require("path");
const { spawn } = require("child_process");

const ROOT = path.resolve(__dirname, "../..");
const DOCS = path.join(ROOT, "engine/doc/network");
const SRC = path.join(ROOT, "engine/src");
const HEADERS = ["network/net_room.h", "network/net.h", "network/net_irc.h", "network/net_lan.h", "network/net_link.h",
	"game/turn_clock.h", "game/text_log.h", "game/text_input.h", "game/menu.h"];
const TARGETS = {
	ROM_32K: { dir: "rom", ext: "rom", base: 0x4000, limit: 0xC000, ram: 0xF380 - 0x200, max: 32 },
	ROM_KONAMI_SCC: { dir: "konami", ext: "rom", base: 0x4000, limit: 0xC000, ram: 0xF380 - 0x200, max: 2048, mapped: true },
	ROM_YAMANOOTO: { dir: "yama", ext: "rom", base: 0x4000, limit: 0xC000, ram: 0xF380 - 0x200, max: 8192, mapped: true },
	DOS1: { dir: "dos", ext: "com", base: 0x0100, limit: 0x8800, ram: 0xD000 },
};
const FIRMWARE = "Where to get it: engine/doc/network/FIRMWARE.md";
const TOPICS = { overview: "README.md", howto: "HOWTO.md", protocol: "PROTOCOL.md", party: "PARTY.md", firmware: "FIRMWARE.md" };

function projectDir(name) {
	if (!/^[a-z0-9_]{1,8}$/.test(name || ""))
		throw new Error("The name of a project has 1 to 8 characters: lower case letters, digits and _");
	return path.join(ROOT, "projects", name);
}

function existing(name) {
	const dir = projectDir(name);
	if (!fs.existsSync(path.join(dir, "project_config.js")))
		throw new Error(`There is no project in ${dir}`);
	return dir;
}

function guide(topic) {
	if (!TOPICS[topic])
		throw new Error(`Topics: ${Object.keys(TOPICS).join(", ")}`);
	return fs.readFileSync(path.join(DOCS, TOPICS[topic]), "utf8");
}

// Declarations with their comments
function findAPI(query) {
	const words = (query || "").toLowerCase().split(/\s+/).filter(Boolean);
	const found = [];
	for (const file of HEADERS) {
		const blocks = fs.readFileSync(path.join(SRC, file), "utf8").split(/\n\s*\n/);
		for (const block of blocks)
			if (words.length && words.every(w => block.toLowerCase().includes(w)) && /[;{]|#define/.test(block))
				found.push(`// ${file}\n${block.trim()}`);
	}
	if (!found.length)
		return `Nothing with "${query}". Headers: ${HEADERS.join(", ")}`;
	const shown = found.slice(0, 25);
	return shown.join("\n\n") + (found.length > shown.length ? `\n\n(${found.length - shown.length} more: be more specific)` : "");
}

function create(project, title, id) {
	const dir = projectDir(project);
	if (fs.existsSync(dir))
		throw new Error(`${dir} already exists`);
	if (!/^[A-Za-z][A-Za-z0-9]{1,7}$/.test(id || ""))
		throw new Error("game_id has 2 to 8 letters and digits, starting with a letter. End it with the version of the rules: CHKR1");
	title = String(title || project).replace(/[^\x20-\x7E]|\\/g, "").slice(0, 40);
	const fill = s => s.replace(/@NAME@/g, title).replace(/@PROJECT@/g, project).replace(/@ID@/g, id.toUpperCase()).replace(/@APP@/g, id.slice(0, 2).toUpperCase());
	fs.mkdirSync(dir);
	for (const [from, to] of [["game.c", `${project}.c`], ["project_config.js", "project_config.js"]])
		fs.writeFileSync(path.join(dir, to), fill(fs.readFileSync(path.join(__dirname, "template", from), "utf8")));
	fs.copyFileSync(path.join(ROOT, "projects/nettac/msxgl_config.h"), path.join(dir, "msxgl_config.h"));
	return `Created ${dir}: ${project}.c, project_config.js and msxgl_config.h. It is a complete game: build it before changing it.\n` +
		`projects/* is ignored by git: add "!/projects/${project}" to .gitignore to keep it in the repository.`;
}

const YAMANOOTO_OFF = "main() must start with YAMANOOTO_ENABLE(FALSE): with the registers on, as MSXgl leaves them, the program in 7FFCh-7FFFh cannot be read and the MSX hangs";

function yamanootoOff(dir) {
	const code = fs.readdirSync(dir).filter(f => /\.c$/.test(f)).map(f => fs.readFileSync(path.join(dir, f), "utf8")).join("\n").replace(/\/\*[\s\S]*?\*\/|\/\/.*/g, "");
	return /\bmain\s*\([^)]*\)\s*\{\s*(#if[^\n]*\n\s*)?YAMANOOTO_ENABLE\s*\(\s*FALSE\s*\)/.test(code);
}

// Mistakes that compile, and only show on a real MSX or with two players
function check(project) {
	const dir = existing(project);
	const config = fs.readFileSync(path.join(dir, "project_config.js"), "utf8");
	const code = fs.readdirSync(dir).filter(f => /\.[ch]$/.test(f) && f !== "msxgl_config.h").map(f => fs.readFileSync(path.join(dir, f), "utf8")).join("\n")
		.replace(/\/\*[\s\S]*?\*\/|(^|[^:"])\/\/.*/g, "$1");
	const out = [];
	const need = (ok, text) => { if (!ok) out.push("- " + text); };
	const uses = m => config.includes(`"${m}"`);
	const has = re => re.test(code);
	const body = event => (code.match(new RegExp(`case\\s+${event}\\s*:([\\s\\S]*?)break;`)) || [, ""])[1];
	for (const m of ["network/net", "network/net_room", "game/turn_clock"])
		need(uses(m), `LibModules needs "${m}"`);
	need(uses("network/net_pico") || uses("network/net_unapi"), 'LibModules needs "network/net_pico" (UF2), "network/net_unapi" (UNAPI) or both');
	need(uses("network/net_irc") || /NETROOM_USE_IRC\s+FALSE/.test(fs.readFileSync(path.join(dir, "msxgl_config.h"), "utf8")), 'LibModules needs "network/net_irc", or NETROOM_USE_IRC FALSE');
	need(/ROMDelayBoot\s*=\s*true/.test(config), "ROMDelayBoot = true: otherwise a UNAPI in a higher slot has not started when the ROM runs");
	need(!/^\s*Target\s*=\s*"ROM_YAMANOOTO"/m.test(config) || yamanootoOff(dir), YAMANOOTO_OFF);
	need(/ForceRamAddr\s*=\s*0x[89A-Fa-f]/.test(config), "For MSX-DOS, ForceRamAddr = 0x8800: variables in page 1 disappear when the UNAPI is a ROM");
	need(has(/Net_Initialize\s*\(/), "Net_Initialize() is never called");
	need(has(/NetRoom_Update\s*\(/), "NetRoom_Update() must be called every frame, also inside menus");
	need(has(/Net_Shutdown\s*\(/), "Net_Shutdown() must be called before going back to MSX-DOS");
	need(has(/NetRoom_SetSnapshot\s*\(/), "NetRoom_SetSnapshot() is never called: observers see nothing and different boards are not noticed");
	for (const e of ["START", "MOVE"])
		need(has(new RegExp(`case\\s+NETROOM_EVENT_${e}\\b`)), `NETROOM_EVENT_${e} is not handled`);
	for (const e of ["START", "MOVE"])
		need(!body("NETROOM_EVENT_" + e) || /Snapshot/.test(body("NETROOM_EVENT_" + e)), `NETROOM_EVENT_${e} must end with NetRoom_SetSnapshot()`);
	need(has(/NETROOM_EVENT_SYNC/), "NETROOM_EVENT_SYNC is not handled: an observer who arrives late sees nothing");
	need(has(/NetRoom_End\s*\(/), "NetRoom_End() is never called: the game never ends by its rules, and there is no rematch");
	need(has(/NetRoom_AreObserversAllowed\s*\(/) || !has(/AllowObservers\s*=\s*(TRUE|[a-z])/), "Tell the players when the game can be watched: NetRoom_AreObserversAllowed()");
	need(!has(/"(ircs?:\/\/)?irc\.[a-z]+\.[a-z]+/), "A server is hard-coded: let the player change it, with NETIRC_DEFAULT_SERVER as the default");
	need(!has(/\b(NetIRC|NetLAN|Pico|Unapi)_(Open|Send|Update)\s*\(/), "Use NetRoom_*: the link modules do not guarantee delivery");
	return out.length ? `${out.length} to fix in ${project}:\n${out.join("\n")}` : `${project}: nothing found. This does not replace playing with two MSX.`;
}

// Build one target and check that it fits
function build(project, target) {
	const dir = existing(project), t = TARGETS[target];
	if (!t)
		return Promise.reject(new Error(`Targets: ${Object.keys(TARGETS).join(", ")}`));
	// Of a mapped ROM, the program is in the first segments and the others go in and out
	const main = fs.readFileSync(path.join(dir, "project_config.js"), "utf8").match(/^\s*ROMMainSegments\s*=\s*(\d+)/m);
	const limit = t.mapped && main && +main[1] ? Math.min(t.limit, t.base + main[1] * 0x2000) : t.limit;
	return new Promise((resolve, reject) => {
		const p = spawn(process.execPath, [path.join(ROOT, "engine/script/js/build.js"), `target=${target}`], { cwd: dir, stdio: ["ignore", "pipe", "pipe"] });
		let log = "";
		p.stdout.on("data", d => log += d);
		p.stderr.on("data", d => log += d);
		p.on("error", reject);
		p.on("close", code => {
			log = log.replace(/\x1b\[[0-9;]*m/g, "");
			const lines = log.split("\n").filter(l => /error|warning|undefined/i.test(l) && !/Skip /.test(l));
			const file = path.join(dir, "out", t.dir, `${project}.${t.ext}`), map = path.join(dir, "out", t.dir, `${project}.map`);
			if (code || !fs.existsSync(file) || !fs.existsSync(map))
				return reject(new Error(`${target} failed${code ? "" : ` (no ${file}: see OutDir in projects/nettac/project_config.js)`}\n${(lines.length ? lines : log.split("\n").slice(-30)).slice(0, 40).join("\n")}`));
			const area = {};
			for (const m of fs.readFileSync(map, "utf8").matchAll(/^\s+([0-9A-F]{8})\s+([sl])__(\w+)/gm))
				area[m[2] + m[3]] = parseInt(m[1], 16);
			const end = area.sINITIALIZER + area.lINITIALIZER, ram = Math.max(area.sDATA + area.lDATA, (area.sINITIALIZED || 0) + (area.lINITIALIZED || 0));
			const hex = n => n.toString(16).toUpperCase() + "h";
			// The tool cuts a ROM that is too big without an error
			if (end > limit)
				return reject(new Error(`${target}: the program ends at ${hex(end)}, ${end - limit} bytes after the limit (${hex(limit)})`));
			const segments = Object.keys(area).filter(k => t.mapped && /^lSEG\d+$/.test(k) && area[k]);
			for (const k of segments)
				if (area[k] > 0x2000)
					return reject(new Error(`${target}: segment ${k.slice(4)} has ${area[k]} bytes, ${area[k] - 0x2000} more than fit`));
			if (ram > t.ram)
				return reject(new Error(`${target}: the variables end at ${hex(ram)}, after ${hex(t.ram)}: too close to the stack and to the system`));
			// Until main() turns the registers of the Yamanooto off, they hide 7FFCh-7FFFh
			if (target === "ROM_YAMANOOTO") {
				const hides = (from, size) => from < 0x8000 && from + size > 0x7FFC;
				const main = parseInt((fs.readFileSync(map, "utf8").match(/^\s+([0-9A-F]{8})\s+_main\b/m) || [, "0"])[1], 16);
				if (!yamanootoOff(dir))
					return reject(new Error(`${target}: ${YAMANOOTO_OFF}`));
				if (hides(main, 16) || hides(area.sINITIALIZER, area.lINITIALIZER))
					return reject(new Error(`${target}: the start of main() or the initial values are in 7FFCh-7FFFh, hidden by the registers of the cartridge. Change the order of ProjModules or LibModules`));
			}
			resolve({ file, text: `${target}: ${file}\n  program ${hex(t.base)}-${hex(end)}, ${limit - end} bytes free; variables ${hex(area.sDATA)}-${hex(ram)}, ${t.ram - ram} bytes free` +
				(t.mapped ? `\n  ${fs.statSync(file).size / 1024} KB, other segments used: ${segments.length}` : "") +
				(lines.length ? "\n" + lines.slice(0, 20).join("\n") : "") });
		});
	});
}

// Firmware of the PicoVerse 2350, and FM-PAC BIOS if it is at hand. where: clone of its repository, or the file yamanooto.bin
function readFirmware(where) {
	if (!where)
		throw new Error(`Give the firmware (or set PICOVERSE): a clone of its repository, or the file yamanooto.bin. ${FIRMWARE}`);
	if (!fs.existsSync(where))
		throw new Error(`There is no ${where}. ${FIRMWARE}`);
	const isClone = fs.statSync(where).isDirectory(), base = path.join(where, "2350/software");
	// Older clones have it in the second place, where now is the official firmware
	const places = ["yamanooto-rede/pico", "yamanooto/pico/yamanooto"].map(p => path.join(base, p, "dist/yamanooto.bin"));
	const file = isClone ? places.find(p => fs.existsSync(p)) || places[0] : where;
	const bios = isClone ? path.join(base, "yamanooto/fmpac/FMPCCMFC.BIN") : path.join(path.dirname(where), "FMPCCMFC.BIN");
	if (!fs.existsSync(file))
		throw new Error(`There is no ${file}. ${FIRMWARE}`);
	const data = fs.readFileSync(file);
	if (!data.includes("yamanooto-rede") || !data.includes("PRIVMSG "))
		throw new Error(`${file} has no network with IRC: it takes yamanooto-rede 1.2 or newer, not the official firmware. ${FIRMWARE}`);
	return { data, bios: fs.existsSync(bios) ? fs.readFileSync(bios) : null };
}

// UF2 of the PicoVerse 2350: firmware, record of the ROM, ROM and FM-PAC BIOS.
// The cartridge is always a Yamanooto. It starts as Konami SCC with banks 0 to 3, which also serves a plain ROM
function uf2(rom, firmware, { name, target = "ROM_32K", fmpac = false }) {
	const t = TARGETS[target], data = fs.readFileSync(rom), kb = data.length / 1024;
	if (!t || !t.max)
		throw new Error(`An UF2 takes ${Object.keys(TARGETS).filter(k => TARGETS[k].max).join(", ")}`);
	if (data.toString("latin1", 0, 2) !== "AB")
		throw new Error(`${rom} does not start with AB: it is not a ROM for 4000h`);
	if (t.mapped ? kb % 8 || kb < 64 || kb > t.max : kb !== t.max)
		throw new Error(`${rom} has ${kb} KB: ${target} takes ${t.mapped ? `64 to ${t.max} KB, in steps of 8` : t.max + " KB"}`);
	const fw = readFirmware(firmware);
	if (fmpac && !fw.bios)
		throw new Error(`The FM-PAC BIOS (FMPCCMFC.BIN) is missing: put it beside yamanooto.bin. ${FIRMWARE}`);
	const record = Buffer.alloc(59);
	record.write(name.replace(/[^\x20-\x7E]/g, "").slice(0, 49), "latin1");
	record[50] = 0x41 | (fmpac ? 0x20 : 0);		// 40h: saves belong to the name of the game. 20h: expanded slot with the FM-PAC BIOS
	record.writeUInt32LE(data.length, 51);		// The other 4 bytes: 0 = network in ports 5Ch-5Dh
	const image = Buffer.concat([fw.data, record, data, fw.bios || Buffer.alloc(0)]), count = Math.ceil(image.length / 256), out = Buffer.alloc(count * 512);
	for (let i = 0; i < count; ++i) {
		[0x0A324655, 0x9E5D5157, 0x2000, 0x10000000 + i * 256, 256, i, count, 0xE48BFF59].forEach((v, k) => out.writeUInt32LE(v, i * 512 + k * 4));
		image.copy(out, i * 512 + 32, i * 256, (i + 1) * 256);
		out.writeUInt32LE(0x0AB16F30, i * 512 + 508);
	}
	return out;
}

// UF2 of a project already built
function makeUF2(project, target, firmware, fmpac) {
	const dir = existing(project), t = TARGETS[target];
	const rom = path.join(dir, "out", t ? t.dir : "", `${project}.rom`), out = path.join(dir, "out", `${project}.uf2`);
	if (t && !fs.existsSync(rom))
		throw new Error(`Build the target ${target} first`);
	fs.writeFileSync(out, uf2(rom, firmware, { name: project, target, fmpac }));
	return out;
}

const MODES = ["no clock", "whole game", "each move", "chess"], RESULTS = ["none", "side 0 won", "side 1 won", "draw"];
const TYPES = {
	M: f => { const [left, check, ...move] = f.split(" "); return `move "${move.join(" ")}", ${left} s left, checksum ${check}`; },
	C: f => `chat "${f}"`, R: () => "resigns", T: () => "ran out of time", K: () => "claims the victory: the other one ran out of time and is silent",
	O: () => "offers a draw", Y: () => "accepts the draw", N: () => "refuses the draw", G: () => "wants another game",
};

function decode(line) {
	const i = line.indexOf("MGL1 ");
	if (i < 0)
		return "Not a message of a room (no MGL1)";
	const target = (line.match(/PRIVMSG (\S+)/) || [])[1];
	const to = target ? (target[0] === "#" ? `to everybody in ${target}: ` : `only to ${target}: `) : "";
	const [verb, ...f] = line.slice(i + 5).trim().split(" ");
	switch (verb) {
		case "HI": return to + (f[0] === "W" ? "an observer arrived and asks for the game" : "a player arrived");
		case "BUSY": return to + `two others are playing; observers ${f[0] === "1" ? "allowed" : "not allowed"}`;
		case "OFFER": return to + `invitation to match ${f[0]}: who invites has waited ${f[1]} units and is side ${f[2]}; ${MODES[f[3]]}, ${f[4]} s + ${f[5]} s; observers ${f[6] === "1" ? "allowed" : "not allowed"}`;
		case "OK": return to + `accepts match ${f[0]}`;
		case "D": {
			const type = (f[3] || "")[0], rest = f.slice(3).join(" ").slice(1);
			return to + `match ${f[0]}, side ${f[1]}, message ${f[2]}: ${TYPES[type] ? TYPES[type](rest) : "unknown type " + type}`;
		}
		case "A": return to + `match ${f[0]}: got message ${f[1]}`;
		case "S": return to + `state of match ${f[0]}: ${f[1]} x ${f[2]}, ${MODES[f[3]]}, ${f[4]} s and ${f[5]} s left (${f[6]} s + ${f[7]} s), last messages ${f[8]} and ${f[9]}, side ${f[10]} to move, result ${RESULTS[f[11]]}, ${f[12]} observers, snapshot "${f[13]}"`;
		case "N": return to + `${f[0]} observers`;
		default: return to + "unknown message " + verb;
	}
}

module.exports = { ROOT, TARGETS, TOPICS, guide, findAPI, create, check, build, uf2, makeUF2, decode };
