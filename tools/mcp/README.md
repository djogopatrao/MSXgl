# MCP server for network games

Helps AI agents to add network play to MSXgl games: documents, search in the API, a new project from a template, checks, build and UF2. The list of tools is in [AGENTS.md](../../AGENTS.md).

It is a local server (stdio) without dependencies. Clients that read `.mcp.json`, such as Claude Code, find it when they are opened in this folder. For others:

```json
{ "mcpServers": { "msxgl-network": { "command": "<this repository>/tools/build/Node/node", "args": ["<this repository>/tools/mcp/server.js"] } } }
```

The Node of the repository is for Linux and Windows; elsewhere use your own, 18 or newer. `make_uf2` needs the PicoVerse firmware, a clone or the file `yamanooto.bin`, in its parameter or in the variable `PICOVERSE`: [where to get it](../../engine/doc/network/FIRMWARE.md).

It only writes in `projects/<name>` of this repository, and does not use the network.
