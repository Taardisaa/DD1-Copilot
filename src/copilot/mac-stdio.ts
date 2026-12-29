import { serveStdio } from "@modelcontextprotocol/server/stdio";
import { createMacServer } from "./mac-server.js";
serveStdio(() => createMacServer(), { onerror(error) { console.error(error); } });
