// Build a network game in its three formats, and check that it fits.
//   node build_all.js [project] [--rom TARGET] [--firmware WHERE] [--fmpac] [--no-com]
//     project           folder in projects/ (default: nettac)
//     --rom TARGET      ROM_32K (default), ROM_KONAMI_SCC or ROM_YAMANOOTO
//     --firmware WHERE  firmware of the PicoVerse 2350, for the UF2: clone of its repository or file yamanooto.bin.
//                       Default: variable PICOVERSE. Where to get it: engine/doc/network/FIRMWARE.md
//     --fmpac           UF2 with the FM-PAC BIOS, for games that look for it
//     --no-com          no .COM, for games whose code or data is in ROM segments
const fs = require("fs");
const path = require("path");
const m = require("../../tools/mcp/msxgl.js");

const args = process.argv.slice(2);
const option = (name, count) => { const i = args.indexOf(name); return i >= 0 ? args.splice(i, count) : []; };
const firmware = option("--firmware", 2)[1] || process.env.PICOVERSE;
const target = (option("--rom", 2)[1] || "ROM_32K").toUpperCase();
const fmpac = option("--fmpac", 1).length > 0, noCom = option("--no-com", 1).length > 0;
const project = args.shift() || "nettac";
const out = path.join(m.ROOT, "projects", project, "out");

(async () => {
	if (args.length || project.startsWith("-"))
		throw new Error(`Unknown option: ${[project, ...args].find(a => a.startsWith("-")) || args[0]}`);
	if (!m.TARGETS[target] || !m.TARGETS[target].max)
		throw new Error("--rom takes ROM_32K, ROM_KONAMI_SCC or ROM_YAMANOOTO");
	const [rom, com] = await Promise.all([m.build(project, target), noCom ? null : m.build(project, "DOS1")]);
	console.log(rom.text + (com ? "\n" + com.text : ""));
	fs.copyFileSync(rom.file, path.join(out, `${project}.rom`));
	if (com)
		fs.copyFileSync(com.file, path.join(out, `${project.toUpperCase()}.COM`));
	if (firmware)
		console.log(`UF2: ${m.makeUF2(project, target, firmware, fmpac)}`);
	else
		console.log("No UF2: give --firmware or set PICOVERSE (see engine/doc/network/FIRMWARE.md)");
})().catch(e => { console.error(e.message); process.exit(1); });
