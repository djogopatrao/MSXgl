// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │ ▄▄▄       ▄▄
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │ ██▄▀ ██ █ ██ ██ ▄█▀██
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │ ██▄▀ ▀█▄█ ██ ██ ▀█▄██
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  Memory of the MSX-DOS programs: modules at 8000h or above, and checks after the link
//─────────────────────────────────────────────────────────────────────────────
const fs = require("fs");
const path = require("path");
const util = require("./util.js");

const AREAS = { _CODE: "_HIGH", _RODATA: "_HIGH_RO" };
const HIGH = 0x8000;

const moduleOf = (rel) => path.parse(rel).name;

//-- Symbols of a map: areas (s__X, l__X) and globals
function readMap(file)
{
	let symbols = {};
	for (let m of fs.readFileSync(file, "latin1").matchAll(/^ +(?:[0-9A-F]+:)?([0-9A-F]{4,8}) +(\S+)/gm))
		if (!(m[2] in symbols))
			symbols[m[2]] = parseInt(m[1], 16);
	return symbols;
}

//-- Rename the areas of the modules in the list, and undo it in those that left it (their REL may not be compiled again)
module.exports.placeHigh = function (rels, modules)
{
	for (let name of modules)
		if (!rels.some(rel => moduleOf(rel) === name))
		{
			util.print(`DOSHighModules: there is no module ${name}!`, PrintError);
			process.exit(1);
		}
	for (let rel of rels)
	{
		if (!fs.existsSync(rel))
			continue;
		let text = fs.readFileSync(rel, "latin1"), after = text;
		for (let [low, high] of Object.entries(AREAS))
		{
			let [from, to] = modules.includes(moduleOf(rel)) ? [low, high] : [high, low];
			after = after.replace(new RegExp(`^A ${from} `, "m"), `A ${to} `);
		}
		if (after !== text)
			fs.writeFileSync(rel, after, "latin1");
	}
};

//-- After the first link: a small program needs empty space before the high modules
module.exports.needsPadding = function (map)
{
	return readMap(map).s__HIGH < HIGH;
};

//-- Return the errors of the layout
module.exports.check = function (map, rels, o)
{
	let s = readMap(map), errors = [];
	const hex = (n) => `${n.toString(16).toUpperCase().padStart(4, "0")}h`;
	const end = (area) => (s[`s_${area}`] || 0) + (s[`l_${area}`] || 0);
	const image = Math.max(...["_CODE", "_HOME", "_RODATA", "_INITIALIZER", "_GSINIT", "_GSFINAL", "_HIGH", "_HIGH_RO"].map(end));
	const top = Math.max(s.s__HEAP || 0, ...["_DATA", "_INITIALIZED", "_BSEG", "_BSS", "_HEAP"].map(end));

	if (o.ram && !o.banks && image > s.s__DATA)
		errors.push(`The program goes to ${hex(image)} and the variables start at ${hex(s.s__DATA)}: raise ForceRamAddr, or remove it (then they come after the program)!`);
	if (o.limit)
	{
		let free = o.limit - top - o.stack;
		util.print(`MSX-DOS memory: program to ${hex(image)}, variables to ${hex(top)}, stack ${o.stack}, limit ${hex(o.limit)}: ${free} bytes free`, PrintDetail);
		if (free < 0)
			errors.push(`The program passes DOSMemoryLimit by ${-free} bytes!`);
	}
	if (!o.high.length)
		return errors;

	if (s.s__DATA < HIGH)
		errors.push(`The variables start at ${hex(s.s__DATA)}: with DOSHighModules they must be at 8000h or above!`);
	for (let rel of rels.filter(r => o.high.includes(moduleOf(r))))
	{
		let text = fs.readFileSync(rel, "latin1"), name = moduleOf(rel);
		for (let m of text.matchAll(/^S (\S+) (Def|Ref)/gm))
		{
			let address = s[m[1]];
			if (m[1].startsWith(".") || address === undefined || address >= HIGH || o.allow.includes(m[1]) || o.allow.includes(m[1].slice(1)))
				continue;
			if (m[2] === "Def")
			{
				// Constants of the hardware are symbols too, but have no area
				let area = text.slice(0, m.index).match(/^A (\S+) /gm);
				if (area && area[area.length - 1].startsWith("A _"))
					errors.push(`DOSHighModules: ${m[1]} of ${name} is at ${hex(address)}!`);
			}
			else
				errors.push(`DOSHighModules: ${name} uses ${m[1]}, which is at ${hex(address)}! Put its module in the list, or the symbol in DOSHighAllow if the interrupt does not reach it`);
		}
	}
	return errors;
};
