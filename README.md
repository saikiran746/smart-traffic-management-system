# Smart Traffic Management System (STMS)

STMS is a simulation-only full-stack academic project: a deterministic C++20 traffic simulator and REST API, a SQLite persistence layer, and a React + TypeScript operations dashboard with an Advanced Data Structures (ADS) Lab.

**Stack:** C++20 (CMake, cpp-httplib, SQLite) · React 18 + TypeScript + Vite · SQLite · Render (Docker backend) + Vercel (static frontend)

> **Safety boundary:** This is a classroom simulation. It does not connect to, control, or send commands to real traffic lights, road infrastructure, emergency services, or live vehicles, and it is not a certified traffic-control product.

## Deployment

Deployment configuration is included in the repository:

- Root [`render.yaml`](render.yaml) deploys the backend on Render as a Docker web service (`plan: free`) with health check `/health`.
- [`render.persistent.yaml`](render.persistent.yaml) is an optional paid-plan blueprint with a persistent disk at `/var/data`; it is **not active** and must only be used with explicit authorization.
- [`frontend/vercel.json`](frontend/vercel.json) configures the Vercel project at root directory `frontend` with SPA rewrites that exclude `/api/` and `/assets/`.
- [`.env.example`](.env.example) documents every runtime/build-time variable.

**Live deployment status, verified URLs (when available), and manual steps are tracked in [`IMPLEMENTATION_STATUS.md`](IMPLEMENTATION_STATUS.md). Deployment instructions are in [`DEPLOYMENT_GUIDE.md`](DEPLOYMENT_GUIDE.md).**

## Implemented features

- **Simulation engine:** deterministic fixed-tick engine with `GREEN → YELLOW → ALL_RED → GREEN` phase enforcement, per-approach queues, emergency priority, rolling metrics, and client-driven stepping (the UI owns the auto-run timer; each advance is one authoritative `POST .../step`).
- **Signal strategies:** `FIXED_TIME`, `ADAPTIVE`, and `EMERGENCY_PRIORITY`, plus a controlled comparison view for 2–4 runs.
- **Persistence:** normalized SQLite schema and seed applied idempotently, prepared statements, transactions, and run/event/metric/snapshot/ADS persistence.
- **ADS Lab:** 10 modules, 11 topics, and 36 compiled-in, allow-listed algorithms with schema-driven inputs, step traces, visualizers, complexity notes, and an embedded code explorer. No user-supplied C++ is ever compiled or executed.
- **Frontend routes:** `/`, `/dashboard`, `/simulator`, `/scenarios`, `/analytics/:runId`, `/compare`, `/ads-lab`, `/ads-lab/:topic`, `/code-explorer`.
- **Production hardening:** `PORT` binding support, exact-origin CORS validation, root `GET /health`, non-root Docker runtime, fail-closed startup config checks, and ignored env/database/build artifacts.

## Architecture

| Layer | Location | Responsibility |
|---|---|---|
| Frontend | `frontend/` | React 18, TypeScript, React Router, TanStack Query, custom CSS/SVG visualizations; built with Vite. |
| Backend API | `backend/` | C++20 REST API under `/api/v1`, cpp-httplib server, validation, CORS, request IDs, error envelopes. |
| Simulation + ADS | `backend/src/simulation`, `strategies`, `ads`, `services` | Deterministic engine, strategies, hand-written ADS structures, 36 allow-listed ADS handlers, embedded curated sources. |
| Persistence | `backend/src/persistence`, `database/` | SQLite schema/seed and repositories; shared connection guarded by a process-wide mutex in the HTTP layer. |
| Deployment | `backend/Dockerfile`, `render*.yaml`, `frontend/vercel.json` | Render Docker web service and Vercel static SPA build. |

## Repository layout

```text
backend/                  C++20 API, simulation engine, ADS implementations, Catch2 tests
  Dockerfile              Linux multi-stage build; runs the CTest suite during image build
database/                 schema.sql and seed.sql
frontend/                 React + TypeScript app, Vitest tests, vercel.json
diagrams/                 Mermaid architecture and ER diagrams
.env.example              Environment variable reference (no secrets)
render.yaml               Free-safe Render Blueprint (no disk)
render.persistent.yaml    Optional paid Render Blueprint with persistent disk
DEPLOYMENT_GUIDE.md       GitHub → Render → Vercel deployment and verification steps
IMPLEMENTATION_STATUS.md  Current status, test evidence, limitations and pending actions
API_CONTRACT.md           REST API reference
SECURITY_AND_LIMITATIONS.md  Safety, security guidance and project limitations
```

The remaining `MASTER_IMPLEMENTATION_SPEC.md`, `DEVELOPMENT_PLAN.md`, and related design documents are the original blueprint specification retained for reference.

## Local development

### Prerequisites

- C++20 compiler (tested with GCC 16.2 on Windows MSYS2 UCRT64 and GCC 13.3 on Ubuntu 24.04), CMake 3.20+, Ninja
- SQLite3 development headers and library (`libsqlite3-dev` on Debian/Ubuntu; `mingw-w64-ucrt-x86_64-sqlite3` on MSYS2 UCRT64)
- Node.js 20+ and npm
- Optional: Docker for building `backend/Dockerfile` locally

### Backend

**Windows (PowerShell, MSYS2 UCRT64):**

```powershell
$env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH
cmake -G Ninja -S backend -B backend/build_cmake `
  -DCMAKE_BUILD_TYPE=Release `
  -DSQLITE3_ROOT=C:/msys64/ucrt64
cmake --build backend/build_cmake
.\backend\build_cmake\stms_server.exe
```

**Linux (Debian/Ubuntu):**

```bash
sudo apt-get install -y build-essential cmake ninja-build libsqlite3-dev
cmake -G Ninja -S backend -B backend/build_cmake -DCMAKE_BUILD_TYPE=Release
cmake --build backend/build_cmake
./backend/build_cmake/stms_server
```

By default the server binds `127.0.0.1:8080`, applies `database/schema.sql` and `database/seed.sql` to `<repo>/data/stms.db`, serves `/api/v1`, and exposes `GET /health` at the root for platform health checks. Open a second terminal while the server runs.

### Frontend

```bash
cd frontend
npm ci
npm run dev
```

Open `http://localhost:5173`. Vite proxies `/api` to `http://127.0.0.1:8080`, so no CORS configuration is needed in local development. For a production build:

```bash
cd frontend
npm ci
npm run build
```

## Configuration

The backend reads process environment variables directly; it does **not** load `.env` files automatically. [`.env.example`](.env.example) is a reference for your shell or hosting dashboard.

| Variable | Default | Purpose |
|---|---|---|
| `STMS_API_HOST` | `127.0.0.1` (or `0.0.0.0` when only `PORT` is set) | Backend bind address. |
| `STMS_API_PORT` | `8080` | Listen port (1–65535). Takes precedence over `PORT`. |
| `PORT` | unset | Platform port (Render); used when `STMS_API_PORT` is unset. Setting `PORT` alone also selects `0.0.0.0`. |
| `STMS_FRONTEND_ORIGIN` | `http://localhost:5173` | The single exact browser origin allowed by CORS. Scheme + host + optional port only; no wildcard, comma list, path, or trailing slash. |
| `STMS_CORS_ORIGINS` | unset | Alias for `STMS_FRONTEND_ORIGIN` when it is unset; still accepts one origin only. |
| `STMS_DATABASE_PATH` | `<repo>/data/stms.db` | SQLite database file. |
| `STMS_DB_PATH` | unset | Alias for `STMS_DATABASE_PATH` when it is unset. |
| `STMS_SCHEMA_PATH` | `<repo>/database/schema.sql` | Schema file override. |
| `STMS_SEED_PATH` | same directory as schema | Seed file override. |
| `VITE_API_BASE_URL` | `/api/v1` | Frontend build-time API base. Accepts the backend origin (`https://backend.onrender.com`) or a full `.../api/v1` base; the client normalizes it without duplicating `/api/v1`. `VITE_*` values are public and embedded at build time. |

Invalid ports or CORS origins cause the backend to exit with status `2` before binding. In local frontend development, create `frontend/.env.local` or set the variable in your shell only if you need to override the default proxy path.

## Tests and verification

```powershell
# Backend (Windows)
$env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH
cmake --build backend/build_cmake
ctest --test-dir backend/build_cmake --output-on-failure

# Frontend
cd frontend
npm test
npm run build
```

Latest verified results are recorded in [`IMPLEMENTATION_STATUS.md`](IMPLEMENTATION_STATUS.md): 45 Catch2 test cases (5,448 assertions) on Windows and Linux, 11 Vitest tests, a successful Vite production build, a 115-check live HTTP smoke test, and a 16-check Linux production-configuration smoke test covering `PORT` binding, root `/health`, exact-origin CORS, and SQLite restart persistence.

## API and health checks

- API base: `/api/v1` (see [`API_CONTRACT.md`](API_CONTRACT.md))
- Platform liveness: `GET /health` → `{"status":"ok","api_version":"v1"}` (lightweight; does not expose paths or configuration)
- API health: `GET /api/v1/health` → `{"status":"ok","database":"ok","api_version":"v1"}`
- Unknown routes and validation failures return structured JSON error envelopes with request IDs.

## Known limitations

- **Render free plan has an ephemeral filesystem.** SQLite files under `/var/data` reset on every deploy, restart, or spin-down. Durable storage requires a paid Render instance with a persistent disk (see [`DEPLOYMENT_GUIDE.md`](DEPLOYMENT_GUIDE.md)); `render.persistent.yaml` is provided but not applied automatically.
- A restarted backend marks runs that were `RUNNING`/`PAUSED` as `INTERRUPTED`; their stored analytics/events remain available, but the in-memory engine state cannot be resumed.
- The API has no user accounts or authentication. CORS restricts browser origins, not non-browser callers; deploy only with synthetic classroom data.
- Only one exact frontend origin is allowed per backend instance. Vercel preview deployment URLs differ per deployment, so use the production origin unless you change the backend variable.
- Runs with more than 1,000 persisted events use `OFFSET`-based paging and are intended for classroom scale.

## Documentation

- [`DEPLOYMENT_GUIDE.md`](DEPLOYMENT_GUIDE.md) — GitHub, Render, Vercel, persistent-disk notes, and production verification.
- [`IMPLEMENTATION_STATUS.md`](IMPLEMENTATION_STATUS.md) — implementation/deployment status, evidence, dashboard actions, and deviations.
- [`API_CONTRACT.md`](API_CONTRACT.md) — endpoints, payloads, errors, and health checks.
- [`SECURITY_AND_LIMITATIONS.md`](SECURITY_AND_LIMITATIONS.md) — safety boundary, deployment security, and limitations.
- [`ADS_IMPLEMENTATION_MAP.md`](ADS_IMPLEMENTATION_MAP.md) — mapping of the 10 ADS modules to features and algorithms.
- [`DATABASE_DESIGN.md`](DATABASE_DESIGN.md), [`SIMULATION_ENGINE.md`](SIMULATION_ENGINE.md), [`SYSTEM_ARCHITECTURE.md`](SYSTEM_ARCHITECTURE.md) — design references.
