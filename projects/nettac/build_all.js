// Build a network game in its three formats, and check that it fits.
//   node build_all.js [project] [--firmware CLONE]     (project: folder in projects/; default: nettac)
// The UF2 needs the firmware of the PicoVerse 2350, in --firmware or in the variable PICOVERSE:
//   git clone -b yamanooto-rede https://github.com/djogopatrao/msx-picoverse-public.git
const fs = require("fs");
const path = require("path");
const m = require("../../tools/mcp/msxgl.js");

const args = process.argv.slice(2);
const i = args.indexOf("--firmware");
const firmware = i >= 0 ? args.splice(i, 2)[1] : process.env.PICOVERSE;
const project = args[0] || "nettac";
const out = path.join(m.ROOT, "projects", project, "out");

(async () => {
	const [rom, com] = await Promise.all([m.build(project, "ROM_32K"), m.build(project, "DOS1")]);
	console.log(rom.text + "\n" + com.text);
	fs.copyFileSync(rom.file, path.join(out, `${project}.rom`));
	fs.copyFileSync(com.file, path.join(out, `${project.toUpperCase()}.COM`));
	if (firmware) {
		fs.writeFileSync(path.join(out, `${project}.uf2`), m.uf2(rom.file, firmware, null, project));
		console.log(`UF2: ${path.join(out, `${project}.uf2`)}`);
	} else
		console.log("No UF2: give --firmware or set PICOVERSE");
})().catch(e => { console.error(e.message); process.exit(1); });
