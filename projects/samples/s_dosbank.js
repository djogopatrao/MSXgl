//*****************************************************************************
// s_dosbank: MSX-DOS 2 program with code banks in page 1 (see dos_bank.h)
//*****************************************************************************

Machine = "2";

Target = "DOS2";

LibModules = [ "dos", "dos_mapper", "dos_bank", ...LibModules ];

AddSources = [ "dosbank/s_dosbank_b1.c", "dosbank/s_dosbank_b2.c" ];

CompileOpt = "-Idosbank";

DOSCodeBanks = 2;

// Variables in page 3: page 0 stays for code (and holds the BIOS during DOS calls)
ForceRamAddr = 0xC000;

AppID = "DB";
