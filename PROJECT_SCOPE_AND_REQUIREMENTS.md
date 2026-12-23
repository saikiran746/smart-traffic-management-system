# Project Scope and Requirements

## Project title
**Smart Traffic Management System (STMS)**

## Abstract
The Smart Traffic Management System is a browser-based educational simulation of traffic flow at connected intersections. It models vehicle arrivals, lane queues, traffic-signal phases and vehicle movement. Users can compare Fixed-Time, Adaptive and Emergency-Priority signal strategies, inspect traffic metrics and visualize how different decisions affect waiting time and throughput. A C++ backend implements the simulation and the Advanced Data Structures used by the system. A React frontend provides the interactive road network, controls, dashboards and ADS learning demonstrations. The project is intended for academic learning and experimentation, not for controlling real traffic infrastructure.

## Problem statement
Traffic congestion and waiting at road intersections can be affected by how signal phases are scheduled and how vehicle demand is handled. A fixed schedule does not respond to changing simulated demand, and emergency-priority scheduling introduces a prioritization problem. Students studying Advanced Data Structures also need a concrete application in which queues, priority queues, heaps, hashing, linked lists, trees and window-based analytics can be understood.

STMS addresses this educational need by providing a deterministic traffic simulation, explainable signal strategies, analytics and visual demonstrations of the C++ data structures that support the model.

## Objectives
1. Design a small configurable road network.
2. Simulate vehicle arrivals, queues, signal phases and intersection passage.
3. Compare fixed-time, adaptive and emergency-priority strategies.
4. Track and visualize waiting time, queue length, throughput and congestion.
5. Implement selected ADS structures manually in C++.
6. Demonstrate all syllabus topics through engine use or a clearly labelled ADS Lab.
7. Provide a user-friendly React interface for demonstration and learning.

## Scope

### Included in MVP
- Local sample road network with intersections and roads.
- Vehicle generation with deterministic random seed.
- Vehicle types and configurable priority scores.
- Lane queues and signal phases.
- Three explainable traffic signal strategies.
- Simulation create/start/pause/resume/step/stop.
- Network visualization and event feed.
- Run metrics, history and strategy comparison.
- SQLite persistence.
- ADS Lab with topic catalogue, C++ execution and visualization traces.
- Documentation, automated tests and local setup instructions.

### Deferred / optional
- User authentication and multi-user access.
- Editing arbitrary road networks through a visual editor.
- Live traffic feeds, GPS, cameras or IoT sensors.
- AI/ML prediction.
- Route optimization and shortest-path algorithms.
- Real-time deployment or connection to signal controllers.
- Cloud deployment and multi-tenant database.

## Functional requirements
See FR-01 to FR-10 in `MASTER_IMPLEMENTATION_SPEC.md`. The short version is: configure a scenario, create and operate a simulation, view network state and events, inspect analytics, compare runs, and use ADS Lab to run C++ data structure demos.

## Non-functional requirements
- Deterministic simulation for reproducibility.
- Safe and explicit simulation-only boundary.
- Modular, testable C++ core.
- Responsive and accessible frontend.
- SQLite persistence with constraints and indexes.
- Validated REST API and structured errors.
- Explainable algorithm decisions and documented metrics.

## Stakeholders and benefits
| Stakeholder | Benefit |
|---|---|
| Students | Connect theory, C++ code, execution and visualization |
| Faculty | Demonstrate data structures with a practical scenario |
| Project team | Build a testable full-stack project with clear architecture |
| Evaluators | Inspect implementation, algorithms, test evidence and metrics |

## Success measures
- A complete simulation lifecycle works end-to-end.
- All three strategies can be run on the same sample scenario.
- Metrics are calculated consistently and stored.
- The UI reflects backend state and trace events.
- The core syllabus topics are represented with correct C++ implementations and tests.
- A student can explain why each engine-integrated data structure is used and distinguish ADS Lab exercises from the traffic engine.
