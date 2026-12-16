//*****************************************************************************
// PROJECT CONFIG OVERWRITE
//*****************************************************************************

//-- Target MSX machine version (string)
Machine = "1";

//-- Target program format (string)
// MSX-DOS 2: Mnemo_FlushAll / the standard persistence module need BDOS
// file calls, so this sample needs an MSX-DOS 2 target - it can't run as a
// plain ROM/BASIC program as shipped.
Target = "DOS2";

//-- List of library modules to build (array)
LibModules = [ "mnemosyne/rammapper", "mnemosyne/mnemosyne", "mnemosyne/mnemosyne_persist", "math", ...LibModules ];

//-- Add mapped-RAM extension (boolean)
EmulRAM = true;

//-- Application ID. Can be 2 character string or 16-bits integer (0~65535)
AppID = "MX";
