# Deployment Guide — GitHub, Render and Vercel

This guide deploys the existing STMS application without changing its architecture:

| Component | Platform | Source / configuration |
|---|---|---|
| Source code | GitHub | `https://github.com/saikiran746/smart-traffic-management-system`, branch `main` |
| Backend API (Docker) | Render | `render.yaml` at repo root → `backend/Dockerfile` with build context `.` |
| Frontend (static SPA) | Vercel | Vercel project Root Directory `frontend`, using `frontend/vercel.json` |

> **Simulation only:** STMS is a classroom simulator. Do not use it to control real traffic equipment or store real personal/emergency data.

The current live deployment status (including anything still blocked on dashboard sign-in) is recorded in [`IMPLEMENTATION_STATUS.md`](IMPLEMENTATION_STATUS.md). Do not treat this guide as evidence that a live deployment already exists.

---

## 1. Prerequisites

- GitHub account with admin access to `saikiran746/smart-traffic-management-system`.
- Render account connected to GitHub (browser sign-in required; no Render CLI is needed).
- Vercel account connected to GitHub.
- The `main` branch pushed and building successfully locally (see [`README.md`](README.md)).

Recommended order: **Vercel first** (to obtain the production frontend origin), then **Render** (to obtain the backend URL and allow that exact frontend origin), then update Vercel with the backend URL and redeploy.

---

## 2. Deploy the frontend to Vercel first

### 2.1 Dashboard flow

1. Open <https://vercel.com/new> and import `saikiran746/smart-traffic-management-system`.
2. Set **Root Directory** to `frontend` (edit the default `./` setting). This matters: `package.json` and `vercel.json` live in `frontend/`, not the repo root.
3. Confirm the build settings (they match `frontend/vercel.json`):
   - Framework Preset: **Vite**
   - Install Command: `npm ci`
   - Build Command: `npm run build`
   - Output Directory: `dist`
4. You do not need `VITE_API_BASE_URL` for the very first build; it defaults to `/api/v1`. After Render is running you will add it and redeploy.
5. Click **Deploy**. When it finishes, copy the **Production** domain, for example `https://your-project.vercel.app`. Do not use a per-deployment Preview URL as the production origin.
6. The UI should load, but data requests will fail until the backend URL is configured in step 4.

`frontend/vercel.json` provides:

- SPA fallback rewrite `/((?!api/|assets/).*)` → `/index.html`, so React routes such as `/ads-lab`, `/compare`, and `/simulations/...` survive a hard refresh; `/api/` and `/assets/` are excluded.
- Long-lived immutable caching for hashed files under `/assets/`.
- Basic security headers (`X-Content-Type-Options: nosniff`, `Referrer-Policy: strict-origin-when-cross-origin`).
- `installCommand`, `buildCommand`, `outputDirectory`, and `framework` settings.

### 2.2 CLI alternative

Requires an authenticated Vercel CLI session (`npx vercel login`). Run from the frontend directory so the project root and `vercel.json` are correct:

```bash
cd frontend
npx vercel login
npx vercel          # links the project and creates a preview deployment
npx vercel --prod   # production deployment
```

Later, add the backend variable and redeploy:

```bash
npx vercel env add VITE_API_BASE_URL production
npx vercel --prod
```

`VITE_*` variables are **build-time and public**. Never put secrets in them. Changing `VITE_API_BASE_URL` requires a new Vercel build/redeploy.

---

## 3. Deploy the backend to Render

### 3.1 Blueprint flow (recommended)

The repo-root `render.yaml` is a free-plan-safe Render Blueprint. It creates one Docker web service, `stms-backend`, with:

- `runtime: docker`, `dockerfilePath: ./backend/Dockerfile`, `dockerContext: .`
- `plan: free`, region `oregon`, branch `main`
- `healthCheckPath: /health`
- `PORT=10000`, `STMS_API_HOST=0.0.0.0`, `STMS_DATABASE_PATH=/var/data/stms.db`
- `STMS_FRONTEND_ORIGIN` marked `sync: false` so Render prompts for it

Steps:

1. In the Render Dashboard choose **New + → Blueprint**.
2. Select the GitHub repository `saikiran746/smart-traffic-management-system` on `main`. Render reads `render.yaml` from the repo root.
3. When prompted for `STMS_FRONTEND_ORIGIN`, enter the **exact** Vercel Production origin from step 2, including `https://` and **without** a trailing slash, wildcard, comma-separated list, or path. Example: `https://your-project.vercel.app`.
4. Review the plan and confirm it is **Free**; do not add a disk or paid instance yet.
5. Apply the Blueprint and wait for the image build and deploy. The Docker build compiles `stms_core`, `stms_server`, and `stms_tests`, then runs `ctest`; a failing test fails the image build.
6. Copy the service URL from the Render dashboard, for example `https://stms-backend-xxxx.onrender.com`.

### 3.2 Manual Web Service flow (alternative)

If you prefer not to use the Blueprint:

1. **New + → Web Service**, connect the repository, branch `main`.
2. Runtime: **Docker**; Dockerfile path `backend/Dockerfile`; Docker build context `.` (repository root, **not** `backend/` — CMake needs `database/`). If the dashboard does not expose a separate context, the default repository root is correct.
3. Region: Oregon (or another supported region); Instance Type: **Free**.
4. Health Check Path: `/health`.
5. Environment variables:
   - `PORT` = `10000` (or leave Render's default; Render supplies `PORT` automatically)
   - `STMS_API_HOST` = `0.0.0.0`
   - `STMS_DATABASE_PATH` = `/var/data/stms.db`
   - `STMS_FRONTEND_ORIGIN` = exact Vercel Production origin
   - Do **not** set `STMS_API_PORT`; it takes precedence over `PORT` and is intended for local runs.
6. Create the service. Auto-deploy on `main` is on by default.

### 3.3 What the container does

`backend/Dockerfile` uses Debian Bookworm:

- **Build stage:** installs `cmake`, `g++`, `ninja-build`, `libsqlite3-dev`; copies the required backend sources and `database/`; configures with `-DSQLITE3_ROOT=/usr`; builds Release targets; runs `ctest --output-on-failure`.
- **Runtime stage:** installs only `ca-certificates`, `curl`, `libsqlite3-0`, and `libstdc++6`; creates user `stms` (UID 10001); copies the server binary and schema/seed into `/app`; sets `STMS_DATABASE_PATH=/var/data/stms.db`, schema/seed paths under `/app/database/`; runs as non-root user `stms`; exposes port `10000`; defines `HEALTHCHECK` against `http://127.0.0.1:${PORT}/health`.

The container starts with `STMS_FRONTEND_ORIGIN` set to a localhost placeholder in the image, but **Render's environment variable overrides it**. Setting the variable in Render is mandatory.

Local Docker verification (optional; requires a Docker daemon):

```bash
docker build -f backend/Dockerfile -t stms-backend:local .
docker run --rm -p 10000:10000 \
  -e STMS_FRONTEND_ORIGIN=http://localhost:5173 \
  -v stms-local-data:/var/data \
  stms-backend:local
# In another terminal:
curl http://127.0.0.1:10000/health
```

The volume is only needed if you want to inspect local data persistence; omit it for a disposable container.

### 3.4 Free-plan storage warning

On Render's **Free** plan the filesystem is **ephemeral**. `/var/data/stms.db` is writable while the container runs, but the database is lost on every deploy, manual restart, crash, or spin-down. When the service starts again, the schema and seed are re-applied and STMS returns to its initial seeded state. `GET /api/v1/health` only verifies the currently open database; it cannot detect lost historical data.

Do not claim durable SQLite persistence on Render's free plan. For a durable classroom demo either:

- Run the backend locally with a local `data/stms.db` for persistent experiments, or
- Use a paid Render instance with a persistent disk mounted at `/var/data` (next section), with explicit authorization for the charges.

---

## 4. Optional paid persistent disk (requires authorization)

`render.persistent.yaml` is an alternative Blueprint that includes:

```yaml
plan: 0.5c-512mb
disk:
  name: stms-data
  mountPath: /var/data
  sizeGB: 1
```

**It is not active and is not applied automatically.** Render persistent disks require a paid instance plan; they cannot be attached to a Free service. Confirm pricing/authorization in Render before changing plans.

Choose one of these authorized paths:

- **Dashboard:** open `stms-backend` → change the instance type to a paid plan → **Disks → Add Disk** (`stms-data`, mount path `/var/data`, size of your choice) → verify `STMS_DATABASE_PATH=/var/data/stms.db` → deploy/restart. The existing service creates `stms.db` on the mounted disk during startup.
- **Blueprint:** update/copy `render.persistent.yaml` over `render.yaml` only after reviewing the paid plan and disk size, then sync the Blueprint. Avoid running both definitions simultaneously.

After a restart with a disk attached, terminal runs and their events/metrics remain in SQLite; runs that were `RUNNING`/`PAUSED` at shutdown are marked `INTERRUPTED` by design because the in-memory engine state is not checkpointed. You remain responsible for disk backups and Render's disk pricing.

---

## 5. Connect the frontend and backend

1. **Vercel Production environment variable** (Project → Settings → Environment Variables):
   - Key: `VITE_API_BASE_URL`
   - Value: the Render backend origin, e.g. `https://stms-backend-xxxx.onrender.com` (the client appends `/api/v1`) **or** the full base `https://stms-backend-xxxx.onrender.com/api/v1`. Do not include a trailing slash.
   - Environment: **Production** (add Preview only if you understand the CORS limitation below).
   - Redeploy the Vercel project so the new value is embedded in the built bundle. Saving the variable alone does not rebuild existing static files.
2. **Render environment variable:** confirm `STMS_FRONTEND_ORIGIN` equals the exact Vercel Production origin. If you use a custom Vercel domain or change the project URL, update it and let Render redeploy/restart.
   - Only that one exact origin receives `Access-Control-Allow-Origin`. Wildcards, comma-separated lists, and paths are rejected at backend startup.
   - Vercel **Preview** deployments use different origins (and may be protected). They cannot call a backend configured for the production origin. Use the production frontend URL, or run a separate backend instance for preview origins. Do not weaken CORS to `*`.
3. **Cross-origin behavior:** the frontend calls the Render URL directly over HTTPS; Vercel does not proxy `/api` to Render. The `/api/` exclusion in `frontend/vercel.json` keeps API-looking paths out of the SPA fallback; this is intentional.
4. **Custom domains:** if you later attach custom domains, update both sides: frontend origin → `STMS_FRONTEND_ORIGIN` on Render, backend origin → `VITE_API_BASE_URL` on Vercel followed by a redeploy.

Changing environment variables on Render restarts/redeploys the Free service, which also clears its ephemeral SQLite file. That is expected.

---

## 6. Production verification

Replace the placeholder URLs with the actual dashboard URLs.

```bash
BACKEND=https://stms-backend-xxxx.onrender.com
FRONTEND=https://your-project.vercel.app

# 1. Root liveness probe used by Render and Docker HEALTHCHECK
curl -fsS "$BACKEND/health"
# Expected: {"status":"ok","api_version":"v1"}

# 2. API + database health
curl -fsS "$BACKEND/api/v1/health"
# Expected: status ok, database ok, api_version v1

# 3. Exact-origin CORS check (must be the frontend origin)
curl -sS -D - -o /dev/null -H "Origin: $FRONTEND" "$BACKEND/api/v1/health"
# Expected header: access-control-allow-origin: $FRONTEND

# 4. Disallowed origin must NOT receive an ACAO header
curl -sS -D - -o /dev/null -H "Origin: https://not-allowed.example" "$BACKEND/api/v1/health"
```

PowerShell equivalents:

```powershell
$Backend = "https://stms-backend-xxxx.onrender.com"
$Frontend = "https://your-project.vercel.app"
Invoke-RestMethod "$Backend/health"
Invoke-RestMethod "$Backend/api/v1/health"
(Invoke-WebRequest "$Backend/api/v1/health" -Headers @{ Origin = $Frontend }).Headers["Access-Control-Allow-Origin"]
```

Then verify in a browser:

1. Open `$FRONTEND` and confirm the Overview/Dashboard renders the seeded **Four-Way Demo Network** (scenario list comes from the backend).
2. Create a simulation on Dashboard/Simulator, start it, step/pause/resume, and confirm network state and events update.
3. Open `/ads-lab`, run at least one allow-listed sample, and confirm a trace and output render.
4. Hard-refresh a deep route such as `/ads-lab` or `/compare`; Vercel should serve the SPA (`index.html`), not a 404.
5. In browser DevTools → Network, confirm API requests go to `$BACKEND/api/v1/...` over HTTPS with no CORS or mixed-content errors.
6. Check response headers include an `X-Request-Id` and do not expose filesystem paths or stack traces.
7. **Storage expectation check:** create/stop a run, restart the backend, and list runs again. On the Free plan the run disappears (ephemeral filesystem). With an authorized persistent disk, the run remains, and any run that was `RUNNING`/`PAUSED` is shown as `INTERRUPTED`.

Record the verified URLs, timestamp, and results in `IMPLEMENTATION_STATUS.md`.

---

## 7. Troubleshooting

| Symptom | Likely cause | Fix |
|---|---|---|
| Frontend says "Cannot reach the STMS backend at https://.../api/v1" | `VITE_API_BASE_URL` unset/wrong, or backend is waking from a Free-plan spin-down | Wait for cold start and check `GET /health`; set `VITE_API_BASE_URL` in Vercel Production and **redeploy**. |
| Browser CORS error mentioning the frontend origin | `STMS_FRONTEND_ORIGIN` does not exactly match the browser origin (www, custom domain, http vs https, or a Preview URL) | Update `STMS_FRONTEND_ORIGIN` to the exact origin (no trailing slash, path, wildcard, or list) and let Render restart. |
| Requests to `/api/v1/...` hit the Vercel URL and return 404/HTML | `VITE_API_BASE_URL` was missing at build time, so the client defaulted to same-origin `/api/v1` | Set the variable and rebuild/redeploy on Vercel. |
| Render health check fails or deploy cannot bind a port | App bound loopback or wrong port, or `STMS_API_PORT` overrides `PORT` | Keep `STMS_API_HOST=0.0.0.0`, do not set `STMS_API_PORT`; the image defaults to `PORT=10000`. |
| Vercel build fails on `npm ci` or cannot find `package.json` | Root Directory is repo root instead of `frontend` | Set project Root Directory to `frontend` and redeploy. |
| Deep-link refresh returns 404 | `frontend/vercel.json` not picked up (wrong root directory) | Ensure root directory is `frontend`; it must be the directory Vercel treats as project root. |
| Data disappears after a redeploy/restart | Render Free filesystem is ephemeral | Expected; use local SQLite or an authorized paid instance + persistent disk. |
| Backend image build fails during tests | A Catch2 test failed in the Docker build stage | Run `cmake --build` and `ctest` locally with the same Linux toolchain and inspect Render build logs. |
| `GET /health` works but `/api/v1/health` reports database error | Disk mount/permissions or database path problem | Check `STMS_DATABASE_PATH`, disk mount `/var/data`, and Render logs; the container runs as non-root UID 10001. |

---

## 8. Rollback and operations

- **Vercel:** Deployments → select the previous successful deployment → **Promote to Production** (or roll back in Git and push).
- **Render:** service → Deploys → select a previous deploy → **Rollback**. Environment variables are managed separately from deploy history.
- **Git:** never force-push `main`; use a normal revert commit if needed.
- Keep `.env` files, credentials, SQLite databases, binaries, `node_modules`, `dist`, and build directories out of Git (already covered by `.gitignore` and `.dockerignore`).
- Free Render web services spin down after inactivity, so the first request after idle can be slow. This is a hosting limitation, not an API bug.

## 9. Security checklist before sharing the URL

- [ ] `STMS_FRONTEND_ORIGIN` is the exact production frontend origin, not `*`.
- [ ] No secrets are stored in `VITE_*` variables or committed env files.
- [ ] Only synthetic/demo data is entered; the API has no authentication or multi-user access control.
- [ ] Both URLs use HTTPS (provided by Render/Vercel default domains).
- [ ] `/health` returns only `status` and `api_version`; errors do not expose paths or stack traces.
- [ ] Docker runtime runs as non-root `stms` (UID 10001).
- [ ] Paid Render plan/disk was authorized before activation; it is not enabled by default.
