// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │  ▄▄▄       ▄  ▄▄    ▄▄   ▄▄▄▄           ▄▄ 
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  ██▄▀ ██ █ ▄  ██   ▄██    ██  ▄█▀▄ ▄█▀▄ ██ 
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │  ██▄▀ ▀█▄█ ██ ▀█▄ ▀▄██    ██  ▀█▄▀ ▀█▄▀ ▀█▄
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  by Guillaume 'Aoineko' Blanchard under CC BY-SA license
//─────────────────────────────────────────────────────────────────────────────

//-- Node.js libraries
const fs = require('fs');
const path = require('path');

//-- MSXgl JS libraries
const util = require("./util.js"); 

//-- C compilations waiting for flush() when CompileJobs is not 1
const compileQueue = [];

// %~1 - expands %1 //oving any surrounding quotes (")
// %~f1 - expands %1 to a fully qualified path name
// %~d1 - expands %1 to a drive letter only
// %~p1 - expands %1 to a path only
// %~n1 - expands %1 to a file name only
// %~x1 - expands %1 to a file extension only
// %~s1 - expanded path contains short names only
// %~a1 - expands %1 to file attributes
// %~t1 - expands %1 to date/time of file
// %~z1 - expands %1 to size of file

// Wait for all asynch task for completion
module.exports.compile = function (file, size, seg)
{
	let filePath = path.parse(file).dir + "/"; // %~d1%~p1
	let fileName = path.parse(file).name; // %~n1
	let fileExt = path.parse(file).ext; // %~x1

	//-------------------------------------------------------------------------
	// Skip file if compiled data is newer than the source
	if (CompileSkipOld)
	{
		let dstFile = `${OutDir}${fileName}.rel`;
		if (fs.existsSync(dstFile))
		{
			let dateSrc = fs.statSync(file);
			let dateDst = fs.statSync(dstFile);
			if (dateDst.mtime >= dateSrc.mtime)
			{
				util.print(`Skip compiling ${fileName}${fileExt}`, PrintWarning);
				return;
			}
		}
	}

	//*************************************************************************
	//* COMPILE C SOURCE
	//*************************************************************************
	if (fileExt == ".c")
	{
		let AddOpt = CompileOpt;
		// if (Verbose)			AddOpt += " --verbose";
		if (Optim === "SPEED")	AddOpt += " --opt-code-speed";
		if (Optim === "SIZE")	AddOpt += " --opt-code-size";
		if (size !== undefined)	AddOpt += ` --code-size ${size}`;
		if (seg !== undefined)	AddOpt += ` --codeseg ${seg}`;
		if (Debug)				AddOpt += " --debug";
		if (AllowUndocumented)	AddOpt += " --allow-undocumented-instructions";
		if (AppSignature)		AddOpt += " -DAPPSIGN";
		let MaxAllocs = 3000;
		switch (CompileComplexity)
		{
			case "FAST":		MaxAllocs = 2000; break;
			case "DEFAULT":		MaxAllocs = 3000; break;
			case "OPTIMIZED":	MaxAllocs = 50000; break;
			case "ULTRA":		MaxAllocs = 200000; break;
			case "INSANE":		MaxAllocs = 10000000; break;
			default:			MaxAllocs = CompileComplexity; break;
		}
		if(MaxAllocs != 3000) // skip default value 
			AddOpt += ` --max-allocs-per-node ${MaxAllocs}`;
		// set AddOpt=!AddOpt! --constseg RODATA

		let SDCCParam = `-c -mz80 -DTARGET=TARGET_${Target} -DROM_SIZE=${ROMSize} -DMSX_VERSION=MSX_${Machine} -I${ProjDir} -I${LibDir}src -I${LibDir}content -I${ToolsDir} ${AddOpt} ${file} -o ${OutDir}`;

		// Add file to Compile database
		if (GenCompileDB)
			CompileDB.push({directory: `${ProjDir}`, command: `"${Compiler}" ${SDCCParam}`, file: `${file}`, output: `${OutDir}${fileName}.rel` });

		if (CompileJobs !== 1)
		{
			util.print(`Queue ${file} for SDCC C compiler`, PrintDetail);
			compileQueue.push({ file: file, cmd: `"${Compiler}" ${SDCCParam}` });
			return;
		}

		util.print(`Compiling ${file} using SDCC C compiler...`, PrintHighlight);
		let err = util.execSync(`"${Compiler}" ${SDCCParam}`);
		if(err)
		{
			util.print(`Compile error! Code: ${err}`, PrintError);
			process.exit(310);
		}

		// Generate dependencies list
		// err = util.execSync(`${Compiler} -M ${SDCCParam} > ${OutDir}${path.parse(file).name}.dep`);

		util.print(`Success`, PrintSuccess);
	}
	//*************************************************************************
	//* COMPILE ASSEMBLER SOURCE
	//*************************************************************************
	else if ((fileExt == ".s") || (fileExt == ".asm"))
	{
		let ASMParam = `-o -l -s -I${ProjDir} -I${OutDir} -I${LibDir}src ${file}`;

		util.print(`Compiling ${file} using SDASZ80 ASM compiler...`, PrintHighlight);

		let err = util.execSync(`"${Assembler}" ${ASMParam}`);
		if(err)
		{
			util.print(`Compile error! Code: ${err}`, PrintError);
			process.exit(320);
		}

		// Add file to Compile database
		if (GenCompileDB)
			CompileDB.push({directory: `${ProjDir}`, command: `"${Assembler}" ${ASMParam}`, file: `${file}`, output: `${OutDir}${fileName}.rel` });

		// Move symbols files to output directory
		fs.renameSync(`${filePath}${fileName}.rel`, `${OutDir}${fileName}.rel`)
		fs.renameSync(`${filePath}${fileName}.lst`, `${OutDir}${fileName}.lst`)
		fs.renameSync(`${filePath}${fileName}.sym`, `${OutDir}${fileName}.sym`)

		util.print(`Success`, PrintSuccess);
	}
	else
	{
		util.print(`Invalid file format '${fileExt}'!`, PrintError);
		process.exit(300);
	}
}
//-----------------------------------------------------------------------------
// Compile the queued C files, CompileJobs at a time (0 = one per CPU core), and
// wait for all of them. Exits on an error, after showing every file's messages
// in the queue's order.
module.exports.flush = function ()
{
	if (!compileQueue.length)
		return;
	let jobs = (CompileJobs > 0) ? CompileJobs : require('os').cpus().length;
	util.print(`Compiling ${compileQueue.length} C files using SDCC C compiler, ${jobs} at a time...`, PrintHighlight);
	const cp = require('child_process');
	const res = cp.spawnSync(process.execPath, [path.join(__dirname, 'compile_jobs.js'), String(jobs)],
		{ input: JSON.stringify(compileQueue.map(q => q.cmd)), maxBuffer: 256 * 1024 * 1024 });
	let results;
	try { results = JSON.parse(res.stdout.toString()); }
	catch (e)
	{
		util.print(`Parallel compilation failed: ${res.stderr ? res.stderr.toString() : e.message}`, PrintError);
		process.exit(310);
	}
	let failed = 0;
	for (let i = 0; i < compileQueue.length; i++)
	{
		const r = results[i];
		util.print(`Execute: ${compileQueue[i].cmd}`, PrintDetail);
		if (r.out.trim())
			console.log(r.out.trimEnd());
		if (r.code)
		{
			util.print(`Compile error in ${compileQueue[i].file}! Code: ${r.code}`, PrintError);
			failed = r.code;
		}
		else
			util.print(`${compileQueue[i].file}: success`, PrintSuccess);
	}
	compileQueue.length = 0;
	if (failed)
		process.exit(310);
}
