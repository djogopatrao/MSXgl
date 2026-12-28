//  Time of the UDP calls of a TCP/IP UNAPI, to know what fits in one step of a real-time game
//  node ../../engine/script/js/build.js        ->  out/netbench.com, for MSX-DOS 1 or 2

ProjName = "netbench";
ProjModules = [ ProjName ];
LibModules = [ "system", "bios", "dos", "memory", "network/net", "network/net_unapi" ];

Machine = "1";
Target = "DOS2";

// The UNAPI may be a ROM in page 1: variables must stay out of it
ForceRamAddr = 0x8000;

DOSParseArg = false;
AppSignature = true;
AppCompany = "DP";
AppID = "NB";
CompileSkipOld = true;
Verbose = true;
Optim = "Size";
