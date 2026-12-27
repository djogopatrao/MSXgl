//  @NAME@ - build configuration
//  ROM (UNAPI or PicoVerse 2350) :  node ../../engine/script/js/build.js target=ROM_32K
//  COM (MSX-DOS 1 or 2, UNAPI)   :  node ../../engine/script/js/build.js target=DOS1
//  Everything, UF2 included      :  node ../nettac/build_all.js @PROJECT@

const target = (process.argv.find(arg => /^target=/i.test(arg)) || "target=ROM_32K").slice(7).toUpperCase();
const isDOS = target.startsWith("DOS");

ProjName = "@PROJECT@";
ProjModules = [ ProjName ];

LibModules = [ "system", "bios", "vdp", "print", "input", "memory", "string",
	"game/turn_clock", "game/text_log", "game/text_input",
	"network/net", "network/net_pico", "network/net_unapi", "network/net_irc", "network/net_lan", "network/net_room" ];
if (isDOS)
	LibModules.push("dos");

Machine = "1";
Target = "ROM_32K";

// Only for ROM_KONAMI_SCC (up to 2048) and ROM_YAMANOOTO (up to 8192), in KB
ROMSize = 128;

// The TCP/IP UNAPI of another slot must start before the game
ROMDelayBoot = true;

// The UNAPI may be a ROM in page 1: variables must stay out of it
if (isDOS)
	ForceRamAddr = 0x8800;

// Files of each target do not mix
OutDir = isDOS ? "./out/dos/" : `./out/${{ ROM_KONAMI_SCC: "konami", ROM_YAMANOOTO: "yama" }[target] || "rom"}/`;
require("fs").mkdirSync(OutDir, { recursive: true });

AppSignature = true;
AppCompany = "DP";
AppID = "@APP@";
CompileSkipOld = true;
Verbose = true;

// A 32 KB ROM: the network modules use about 15 KB
Optim = "Size";
