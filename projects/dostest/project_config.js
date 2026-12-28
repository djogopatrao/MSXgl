//  Program for tools/nettest/test_dos.py: timer interrupt and exit of dos_app
//  node ../../engine/script/js/build.js        ->  out/dostest.com

ProjName = "dostest";
ProjModules = [ ProjName ];
LibModules = [ "system", "bios", "dos", "dos_app", "memory", "network/net", "network/net_unapi" ];

Machine = "1";
Target = "DOS2";

DOSParseArg = true;
AppSignature = true;
AppCompany = "DP";
AppID = "DT";
CompileSkipOld = true;
Verbose = true;
Optim = "Size";

ProjModules.push("dostest_timer");
DOSHighModules = [ "dostest_timer" ];
