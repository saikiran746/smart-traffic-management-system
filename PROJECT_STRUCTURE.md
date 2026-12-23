# Recommended Repository Structure

```text
smart-traffic-management-system/
├── AGENTS.md                         # Link or copy of CLI_AGENT_INSTRUCTIONS.md
├── README.md
├── IMPLEMENTATION_STATUS.md
├── .gitignore
├── .env.example
├── docs/
│   ├── MASTER_IMPLEMENTATION_SPEC.md
│   ├── PROJECT_SCOPE_AND_REQUIREMENTS.md
│   ├── SYSTEM_ARCHITECTURE.md
│   ├── SIMULATION_ENGINE.md
│   ├── DATABASE_DESIGN.md
│   ├── API_CONTRACT.md
│   ├── ADS_IMPLEMENTATION_MAP.md
│   ├── FRONTEND_SPEC.md
│   ├── DEVELOPMENT_PLAN.md
│   ├── TESTING_AND_ACCEPTANCE.md
│   └── SECURITY_AND_LIMITATIONS.md
├── database/
│   ├── schema.sql
│   ├── seed.sql
│   └── migrations/
├── backend/
│   ├── CMakeLists.txt
│   ├── CMakePresets.json
│   ├── vcpkg.json                   # Optional if using vcpkg
│   ├── include/stms/
│   │   ├── domain/
│   │   ├── simulation/
│   │   ├── strategies/
│   │   ├── ads/
│   │   │   ├── hashing/
│   │   │   ├── linked_lists/
│   │   │   ├── stacks/
│   │   │   ├── queues/
│   │   │   ├── trees/
│   │   │   └── heaps/
│   │   ├── persistence/
│   │   ├── services/
│   │   └── api/
│   ├── src/
│   │   ├── simulation/
│   │   ├── strategies/
│   │   ├── ads/
│   │   ├── persistence/
│   │   ├── services/
│   │   └── api/
│   ├── tests/
│   └── data/.gitkeep
├── frontend/
│   ├── package.json
│   ├── index.html
│   ├── src/
│   │   ├── app/
│   │   ├── features/
│   │   │   ├── dashboard/
│   │   │   ├── scenarios/
│   │   │   ├── simulator/
│   │   │   ├── analytics/
│   │   │   ├── compare/
│   │   │   └── ads-lab/
│   │   ├── shared/
│   │   │   ├── api/
│   │   │   ├── components/
│   │   │   ├── hooks/
│   │   │   └── types/
│   │   └── styles/
│   └── tests/
├── scripts/
│   ├── init-db.*
│   └── dev.*
└── diagrams/
    ├── architecture.mmd
    └── erd.mmd
```

The CLI agent may adapt exact paths to its conventions, but it must preserve the architectural boundaries and update this diagram if it changes them. Keep SQL schema under the repository root `database/` and ensure backend startup can locate it through a configurable path.

## Implemented layout

The delivered application keeps the blueprint's architectural boundaries while flattening the documentation into the repository root and organising the frontend by layer (`api`, `lib`, `components`, `ads`, `pages`, `test`):

```text
.
├── README.md, IMPLEMENTATION_STATUS.md, .gitignore, .env.example
├── API_CONTRACT.md (contract + documented deviations), *.md (blueprint docs)
├── database/schema.sql, database/seed.sql
├── diagrams/architecture.mmd, diagrams/erd.mmd
├── backend/
│   ├── CMakeLists.txt, cmake/EmbedSources.cmake, third_party/ (httplib, json, catch)
│   ├── include/stms/{ads,api,domain,persistence,services,simulation,strategies,util}/
│   ├── src/{api,domain,persistence,services,simulation,strategies}/ + main.cpp
│   └── tests/{test_main,test_ads,test_engine,test_persistence,test_ads_lab,test_api}.cpp
└── frontend/
    ├── package.json, tsconfig.json, vite.config.ts, index.html
    └── src/
        ├── api/{client,types}.ts, lib/{format,labels}.ts, styles.css
        ├── components/ (AppShell, PageHeader, Badges, States, ScenarioCard,
        │                SimulationConfigForm, NetworkCanvas, SimulationControls,
        │                EventTimeline, IntersectionInspector, MetricChart,
        │                RunComparisonTable)
        ├── ads/ (ModuleCard, OperationPanel, ExecutionStepper, TraceVisualizer,
        │          ComplexityPanel, CodeViewer)
        ├── pages/ (Overview, Dashboard, Scenarios, Simulator, Analytics,
        │           Compare, Adslab, CodeExplorer)
        ├── test/{setup,helpers,app.test}.tsx
        ├── App.tsx, main.tsx
```

Build outputs (`backend/build_cmake/`, `frontend/dist/`, `data/stms.db`) are excluded by `.gitignore`.

