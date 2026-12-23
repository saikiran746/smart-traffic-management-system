# Security, Safety Boundary and Limitations

## 1. Simulation-only boundary

This project is for education and demonstration. It must not:
- Connect to or control real traffic signals.
- Send instructions to road infrastructure or signal cabinets.
- Connect to emergency dispatch systems or vehicle control systems.
- Claim that the simplified strategies are safe or suitable for deployment on public roads.

Show a visible notice in the UI: **“Simulation only — not connected to real traffic infrastructure.”**

## 2. Request and application security
- Validate request bodies, numeric ranges, enums and array lengths.
- Restrict CORS to the configured frontend origin: exactly one scheme+host(+port) origin, never `*`, a comma-separated list, or an origin with a path. `STMS_FRONTEND_ORIGIN` defaults to `http://localhost:5173`; production must set it to the exact Vercel Production origin.
- Remember that CORS is a browser-side control, not authentication. Non-browser clients can still call a public backend; the API has no user accounts or authorization, so deploy it only with synthetic classroom data.
- Use prepared SQL statements.
- Set request body and response limits.
- Do not expose filesystem paths, environment variables or stack traces to the browser. `GET /health` intentionally returns only `status` and `api_version`.
- Do not compile or execute arbitrary code submitted by users. ADS demos must be precompiled and allow-listed.
- Avoid shell command construction from API input.
- Keep local database files out of public static directories and out of version control (`.gitignore`, `.dockerignore`).
- Treat `VITE_*` variables as public build-time values; never place secrets in them or in committed `.env` files.

## 3. Data privacy
The MVP should use synthetic vehicle IDs and generated traffic. Do not store real number plates, precise person locations, camera images, personal identity details or real emergency data.

## 4. Model limitations
- The road network is simplified and uses predefined routes.
- Vehicle movement and queue behaviour are abstracted.
- Signal strategies are educational heuristics, not certified engineering controls.
- Vehicle priority scores are demonstration parameters, not legal classifications.
- Congestion score is a project-defined metric, not a recognized public standard.
- Results should be interpreted only within the model and its assumptions.

## 5. Future integrations
Any future proposal to ingest real traffic data should be read-only, anonymized and separately reviewed. Any idea to control physical infrastructure is outside this project scope and must not be implemented as an extension of the academic MVP.

## 6. Deployment security and data durability

- **HTTPS:** Render and Vercel provide HTTPS on their default domains. Both the frontend origin and backend API URL configured in production should use `https://`; do not mix an HTTPS frontend with an HTTP API (mixed-content blocking).
- **Single allowed origin:** production sets `STMS_FRONTEND_ORIGIN` to the exact Vercel Production origin. Vercel Preview deployments use different origins and are not allowed by default. `STMS_CORS_ORIGINS` is only a single-origin alias; wildcard or comma-separated values cause startup failure (exit status `2`).
- **Non-root container:** `backend/Dockerfile` creates the `stms` system user (UID 10001) and runs the server as that user. Schema and seed files are read from `/app/database/`; the SQLite file and journal live under `/var/data` (overridable with `STMS_DATABASE_PATH`).
- **Startup fail-closed behavior:** invalid ports, invalid CORS origins, or missing schema/seed files stop the process before it binds. No permissive CORS fallback is used.
- **No secrets in the repository or image:** `.env`, `.env.*` (except `.env.example`), databases, logs, binaries, and build outputs are ignored by Git; `.dockerignore` limits the build context to source and runtime assets.
- **Render Free storage is ephemeral:** without an authorized paid persistent disk, `/var/data/stms.db` is lost on every deploy, restart, or spin-down. This is a data-durability limitation, not just a cost detail. A persistent disk requires a paid Render instance and explicit authorization; `render.persistent.yaml` is provided but not applied automatically.
- **No backups, HA, or concurrency scaling:** SQLite on a single Render instance is appropriate for a classroom demo, not multi-instance production traffic. The HTTP layer serializes access through one connection and a mutex; do not scale the service to multiple instances sharing one SQLite file.
- **No authentication, rate limiting, or audit logging:** anyone who can reach the public backend URL can create simulations and run allow-listed ADS samples. CORS does not prevent this. Add an authenticated gateway and rate limiting before exposing the service beyond a classroom/demo context.
