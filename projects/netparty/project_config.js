//  Rooms of the local network: a lobby, and 3 cursors in real time with chat and music
//  node ../../engine/script/js/build.js        ->  out/netparty.com, for MSX-DOS 2 on MSX1 and MSX2

ProjName = "netparty";
ProjModules = [ ProjName, "sound" ];
LibModules = [ "system", "bios", "vdp", "input", "memory", "dos", "dos_app", "arkos/akm_player", "game/dual_video", "game/text_input",
	"network/net", "network/net_unapi", "network/net_party" ];
AddSources = [ "song.asm" ];

Machine = "12";						// MSX1, and what the MSX2 has more
Target = "DOS2";

// What the timer interrupt uses. The variables come after them
DOSHighModules = [ "sound", "song", "akm_player" ];

AppSignature = true;
AppCompany = "DP";
AppID = "NP";
CompileSkipOld = true;
Verbose = true;
Optim = "Size";
