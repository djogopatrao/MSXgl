// ____________________________
// ██▀▀█▀▀██▀▀▀▀▀▀▀█▀▀█        │
// ██  ▀  █▄  ▀██▄ ▀ ▄█ ▄▀▀ █  │  Parallel compile helper
// █  █ █  ▀▀  ▄█  █  █ ▀▄█ █▄ │
// ▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀▀────────┘
//  by Guillaume 'Aoineko' Blanchard under CC BY-SA license
//─────────────────────────────────────────────────────────────────────────────
// Run by compiler.js flush(): reads a JSON array of shell commands on stdin, runs
// them with at most argv[2] at a time, and writes on stdout a JSON array of
// { code, out } in the same order (out: the command's stdout and stderr).
const cp = require('child_process');

const jobs = Math.max(1, parseInt(process.argv[2], 10) || 1);
let input = '';
process.stdin.on('data', d => input += d);
process.stdin.on('end', () =>
{
	const cmds = JSON.parse(input);
	const results = new Array(cmds.length);
	let next = 0, running = 0;
	const start = () =>
	{
		while ((running < jobs) && (next < cmds.length))
		{
			const i = next++;
			let out = '';
			running++;
			const child = cp.spawn(cmds[i], { shell: true });
			child.stdout.on('data', d => out += d);
			child.stderr.on('data', d => out += d);
			child.on('close', code =>
			{
				results[i] = { code: (code === null) ? 1 : code, out: out };
				running--;
				if ((next === cmds.length) && (running === 0))
					process.stdout.write(JSON.stringify(results));
				else
					start();
			});
		}
	};
	if (cmds.length)
		start();
	else
		process.stdout.write('[]');
});
