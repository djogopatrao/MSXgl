#!/usr/bin/env node
// MCP server (stdio) that helps agents to add network play to MSXgl games. No dependencies.
const fs = require("fs");
const path = require("path");
const readline = require("readline");
const m = require("./msxgl.js");

const VERSIONS = ["2025-06-18", "2025-03-26", "2024-11-05"];
const text = description => ({ type: "string", description });
const project = text("Folder in projects/, up to 8 characters");
const tools = [
	{ name: "network_guide", description: "Documentation of the network modules. Read howto before adding network play to a game.", readOnly: true,
		props: { topic: { type: "string", enum: Object.keys(m.TOPICS) } }, required: ["topic"], run: a => m.guide(a.topic) },
	{ name: "find_api", description: "Search functions, events and options of the network, clock, text and menu modules, with their comments.", readOnly: true,
		props: { query: text("Words that must all appear, for example: observers") }, required: ["query"], run: a => m.findAPI(a.query) },
	{ name: "create_network_game", description: "Create a project with a small complete game: room, chat, clock, observers. It builds as .rom and .com.",
		props: { project, title: text("Title of the game"), game_id: text("2 to 8 letters and digits, ending with the version of the rules, such as CHKR1") }, required: ["project", "game_id"],
		run: a => m.create(a.project, a.title, a.game_id) },
	{ name: "check_project", description: "Find network mistakes that compile but fail on a real MSX or with two players.", readOnly: true,
		props: { project }, required: ["project"], run: a => m.check(a.project) },
	{ name: "build_project", description: "Build a project and check that the program and the variables fit.",
		props: { project, target: { type: "string", enum: Object.keys(m.TARGETS), description: "ROM_32K = plain .rom, DOS1 = .com. Bigger .rom: ROM_KONAMI_SCC (up to 2 MB) or ROM_YAMANOOTO (up to 8 MB)" } }, required: ["project", "target"],
		run: async a => (await m.build(a.project, a.target)).text },
	{ name: "make_uf2", description: "Pack the .rom already built of a project with the firmware of the PicoVerse 2350 cartridge. Where to get the firmware: network_guide(firmware).",
		props: { project, target: { type: "string", enum: Object.keys(m.TARGETS).filter(k => m.TARGETS[k].max), description: "Target of the .rom. Default: ROM_32K" },
			firmware: text("Clone of the firmware repository, or its file yamanooto.bin. Default: variable PICOVERSE"),
			fmpac: { type: "boolean", description: "Expanded slot with the FM-PAC BIOS, for games that look for it. Default: false" } }, required: ["project"],
		run: a => m.makeUF2(a.project, a.target || "ROM_32K", a.firmware || process.env.PICOVERSE, a.fmpac === true) },
	{ name: "decode_message", description: "Explain a message of a room, as seen in the IRC channel.", readOnly: true,
		props: { line: text("Line with MGL1") }, required: ["line"], run: a => m.decode(a.line) },
];

const send = o => process.stdout.write(JSON.stringify({ jsonrpc: "2.0", ...o }) + "\n");

async function call({ name, arguments: args = {} }) {
	const tool = tools.find(t => t.name === name);
	const missing = tool && tool.required.filter(k => typeof args[k] !== "string");
	try {
		if (!tool)
			throw new Error(`Unknown tool ${name}`);
		if (missing.length)
			throw new Error(`Missing: ${missing.join(", ")}`);
		return { content: [{ type: "text", text: String(await tool.run(args)) }] };
	} catch (e) {
		return { content: [{ type: "text", text: e.message }], isError: true };
	}
}

async function handle(line) {
	let q;
	try {
		q = JSON.parse(line);
	} catch {
		return send({ id: null, error: { code: -32700, message: "Parse error" } });
	}
	if (q.id === undefined)
		return;									// Notification
	switch (q.method) {
		case "initialize": {
			const asked = q.params && q.params.protocolVersion;
			return send({ id: q.id, result: { protocolVersion: VERSIONS.includes(asked) ? asked : VERSIONS[0], capabilities: { tools: {} },
				serverInfo: { name: "msxgl-network", version: "1.0.0" },
				instructions: "Network play for MSXgl games. Start with network_guide(howto); after changes run check_project and build_project for both targets." } });
		}
		case "ping": return send({ id: q.id, result: {} });
		case "tools/list": return send({ id: q.id, result: { tools: tools.map(t => ({ name: t.name, description: t.description,
			inputSchema: { type: "object", properties: t.props, required: t.required }, annotations: { readOnlyHint: !!t.readOnly, destructiveHint: false } })) } });
		case "tools/call": return send({ id: q.id, result: await call(q.params || {}) });
		default: return send({ id: q.id, error: { code: -32601, message: `Unknown method ${q.method}` } });
	}
}

readline.createInterface({ input: process.stdin }).on("line", l => l.trim() && handle(l));
