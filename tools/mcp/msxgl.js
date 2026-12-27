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
	ROM_32K: { dir: "rom", ext: "rom", base: 0x4000, limit: 0xC000, ram: 0xF380 - 0x200 },
	DOS1: { dir: "dos", ext: "com", base: 0x0100, limit: 0x8800, ram: 0xD000 },
};
const TOPICS = { overview: "README.md", howto: "HOWTO.md", protocol: "PROTOCOL.md" };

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
				return reject(new Error(`${target} failed\n${(lines.length ? lines : log.split("\n").slice(-30)).slice(0, 40).join("\n")}`));
			const area = {};
			for (const m of fs.readFileSync(map, "utf8").matchAll(/^\s+([0-9A-F]{8})\s+([sl])__(\w+)/gm))
				area[m[2] + m[3]] = parseInt(m[1], 16);
			const end = area.sINITIALIZER + area.lINITIALIZER, ram = Math.max(area.sDATA + area.lDATA, (area.sINITIALIZED || 0) + (area.lINITIALIZED || 0));
			const hex = n => n.toString(16).toUpperCase() + "h";
			// The tool cuts a ROM that is too big without an error
			if (end > t.limit)
				return reject(new Error(`${target}: the program ends at ${hex(end)}, ${end - t.limit} bytes after the limit (${hex(t.limit)})`));
			if (ram > t.ram)
				return reject(new Error(`${target}: the variables end at ${hex(ram)}, after ${hex(t.ram)}: too close to the stack and to the system`));
			resolve({ file, text: `${target}: ${file}\n  program ${hex(t.base)}-${hex(end)}, ${t.limit - end} bytes free; variables ${hex(area.sDATA)}-${hex(ram)}, ${t.ram - ram} bytes free` +
				(lines.length ? "\n" + lines.slice(0, 20).join("\n") : "") });
		});
	});
}

// UF2 of the PicoVerse 2350: firmware, record of the ROM, ROM and FM-PAC BIOS
function uf2(rom, firmware, fmpac, name) {
	if (!firmware)
		throw new Error("Give the clone of the firmware (or set PICOVERSE): git clone -b yamanooto-rede https://github.com/djogopatrao/msx-picoverse-public.git");
	const base = path.join(firmware, "2350/software/yamanooto");
	const isClone = fs.existsSync(base);
	const fw = fs.readFileSync(isClone ? path.join(base, "pico/yamanooto/dist/yamanooto.bin") : firmware);
	const pac = fs.readFileSync(fmpac || path.join(base, "fmpac/FMPCCMFC.BIN")), data = fs.readFileSync(rom);
	if (!fw.includes("yamanooto-rede") || !fw.includes("PRIVMSG "))
		throw new Error("This firmware has no IRC: use yamanooto-rede 1.2 or newer");
	if (data.length !== 32768 || data.toString("latin1", 0, 2) !== "AB")
		throw new Error("Only plain ROMs of 32 KB");
	const record = Buffer.alloc(59);
	record.write(name.replace(/[^\x20-\x7E]/g, "").slice(0, 49), "latin1");
	record[50] = 0x41;							// As a Yamanooto cartridge. The ROM must not write in 4000h-BFFFh
	record.writeUInt32LE(data.length, 51);
	const image = Buffer.concat([fw, record, data, pac]), count = Math.ceil(image.length / 256), out = Buffer.alloc(count * 512);
	for (let i = 0; i < count; ++i) {
		[0x0A324655, 0x9E5D5157, 0x2000, 0x10000000 + i * 256, 256, i, count, 0xE48BFF59].forEach((v, k) => out.writeUInt32LE(v, i * 512 + k * 4));
		image.copy(out, i * 512 + 32, i * 256, (i + 1) * 256);
		out.writeUInt32LE(0x0AB16F30, i * 512 + 508);
	}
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

module.exports = { ROOT, TARGETS, TOPICS, guide, findAPI, create, check, build, uf2, decode };
