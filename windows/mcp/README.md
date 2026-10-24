# Compositor MCP companion

AI instructions, tools, examples and connection steps: [AI guide](../../docs/compositor-mcp-ai-guide.md). The same document is available as the MCP resource `compositor://guide`.

This is a local development integration. It preserves the WinForms/WebView2 production architecture and also supports the Electron compatibility host. It does not install an application or configure an AI client.

Requires Windows and Node.js 20+. From this directory, install the separate companion dependencies once with `npm ci --ignore-scripts`. After building the native development app with `npm run build:lite` in the parent directory, run:

```powershell
node launch.mjs --profile E:\Compositor\windows\validation\mcp-manual-profile
```

Use the printed command, arguments and environment in a local stdio MCP client. Keep the printed connection token private. Ordinary app startup does not enable automation. Explicitly choose an unused profile directory when another instance is running.

Tests: `npm test`. End-to-end: `node verify.mjs --folder=ABSOLUTE_EVIDENCE_PATH`, then `node verify.mjs --electron --folder=ABSOLUTE_EVIDENCE_PATH` serially. These use isolated profiles, self-created files and the official MCP client through stdio. They do not use global input or close user-owned app processes.
