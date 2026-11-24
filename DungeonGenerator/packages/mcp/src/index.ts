#!/usr/bin/env node
import { StdioServerTransport } from "@modelcontextprotocol/sdk/server/stdio.js";
import { createServer } from "./server.js";

// Files are read and written under this folder only. Stdout is the MCP channel, so never log to it.
const workspace = process.env.DUNGEON_WORKSPACE ?? process.cwd();

const server = createServer(workspace);
await server.connect(new StdioServerTransport());
