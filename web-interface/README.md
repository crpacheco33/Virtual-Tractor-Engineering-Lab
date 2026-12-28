# Web interface

React + TypeScript + Vite laboratory UI for the P3 Firefox MVP.

## Build

```bash
npm install
npm run build
```

The production files are written to `dist/`. `lab_runtime --serve` can host that directory on the same origin as the API.

## Development

Start the backend on port 8080, then:

```bash
npm run dev
```

Vite proxies `/snapshot`, `/health`, `/runs`, `/engine`, `/faults`, and `/ecu` to `http://127.0.0.1:8080`.

Displayed values come from backend records. The UI does not generate mock live telemetry.
