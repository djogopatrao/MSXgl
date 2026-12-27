//*****************************************************************************
// PROJECT CONFIG OVERWRITE
//*****************************************************************************

//-- Same options as the project (target=ROM_32K or target=DOS1)
require("../nettac/project_config.js");

ProjName = "s_nettac";
ProjModules = [ ProjName ];

//-- Off, as in the project: the same bytes as nettac.rom
CheckVersion = false;
AddROMSignature = false;

//-- The library is built with other options than in the other samples: keep the files apart
OutDir = OutDir.replace("./out/", "./out/s_nettac/");
require("fs").mkdirSync(OutDir, { recursive: true });

//-- Makes msxgl_config.h use the one of projects/nettac
CompileOpt = "-DSAMPLE_NETTAC";
