import { McpServer } from "@modelcontextprotocol/server";
import { randomUUID } from "node:crypto";
import { execFileSync } from "node:child_process";
import { fileURLToPath } from "node:url";
import { z } from "zod";
import { VERSION } from "../version.js";

export function runWindow(args: string[]): string {
  return execFileSync(fileURLToPath(new URL("../../build/dd1-window", import.meta.url)), args,
    { encoding: "utf8", timeout: 8000, maxBuffer: 8 * 1024 * 1024 });
}

export class MacSession {
  private last?: { token: string; window: string; time: number };
  constructor(private run = runWindow, private now = Date.now) {}

  observe(focus = false) {
    return this.capture([focus ? "focus" : "frame"]);
  }

  combat(focus = false) {
    const frame = this.observe(focus);
    const meta = JSON.parse(frame.content[0].text!);
    const script = fileURLToPath(new URL("../../platform/macos/combat.py", import.meta.url));
    const observed = execFileSync(process.env.DD1_PYTHON || "python3", [script, meta.window.split("-")[0], String(Date.parse(meta.capturedAt)), meta.cursor ?? ""], {
      input: Buffer.from(frame.content[1].data!, "base64"), timeout: 10000, encoding: "utf8",
    });
    const state = { ...meta, ...JSON.parse(observed), sources: {
      frame: "capturedAt: actor rank, HP/stress OCR, unit HP OCR, rank by bar order, x in pixels, hpFraction, lit and selected slots, icon ID matching against installed files, highlightedEnemies",
      log: "log.atLocal: app.log phase, counted round and latest rank/class mapping",
      snapshot: "snapshot.raid/roster: last saved values only. candidateRanks use installed rules with saved skill level (default 0), not confirmed targets.",
    }};
    frame.content[0].text = JSON.stringify(state);
    return { ...frame, structuredContent: state };
  }

  act(token: string, kind: "hover" | "click", x: number, y: number) {
    const frame = this.last;
    if (!frame || token !== frame.token || this.now() - frame.time > 30000)
      throw new Error("Expired or stale frame. Observe again.");
    if (!(x > 0 && x < 1 && y > 0 && y < 1)) throw new Error("Outside game");
    return this.capture([kind, frame.window, String(x), String(y)]);
  }

  private capture(args: string[]) {
    this.last = undefined;
    const [window, data, cursor] = this.run(args).trim().split("\n");
    if (!window || !data?.startsWith("/9j/")) throw new Error("No JPEG frame");
    const token = randomUUID();
    this.last = { token, window, time: this.now() };
    return { content: [
      { type: "text" as const, text: JSON.stringify({ token, capturedAt: new Date(this.last.time), window, cursor }) },
      { type: "image" as const, mimeType: "image/jpeg", data },
    ] };
  }
}

export function createMacServer(session = new MacSession()) {
  const server = new McpServer({ name: "dd1-copilot-macos", version: VERSION });
  server.registerTool("dd1_observe", {
    description: "Capture the visible DD1 game window. Set focus to bring it forward. Inspect the image before acting.",
    inputSchema: z.object({ focus: z.boolean().default(false) }),
  }, ({ focus }) => session.observe(focus));
  server.registerTool("dd1_combat", {
    description: "Observe DD1 combat on macOS. Returns live image, actor, ranks, bar fractions, HUD OCR, lit skills and possible targets. Treat snapshots as background only. Check frame and re-observe uncertain or changing states before advising.",
    inputSchema: z.object({ focus: z.boolean().default(false) }),
  }, ({ focus }) => session.combat(focus));
  server.registerTool("dd1_pointer", {
    description: "Hover or left click in foreground DD1. Use the latest single-use token within 30s and normalized coordinates from top left. Returns a fresh image. Re-observe after transitions or errors before retrying. Only act as delegated.",
    inputSchema: z.object({ token: z.string(), kind: z.enum(["hover", "click"]),
      x: z.number().gt(0).lt(1), y: z.number().gt(0).lt(1) }),
    annotations: { destructiveHint: true, idempotentHint: false },
  }, ({ token, kind, x, y }) => session.act(token, kind, x, y));
  return server;
}
