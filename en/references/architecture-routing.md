# Repository ownership and architecture routing

This index follows [Ecosystem Architecture §4](../../docs/tai-lieu-kien-tuc-he-thong/cirnetlab-architecture-en.md).
Use it to find the relevant owner, then verify the live contract, selected
artifacts and availability in that checkout. The table records target ownership
and integration paths. The table keys follow the pinned Ecosystem snapshot. The
historical `cirnet-project` key routes to the official
[Project Manager repository](https://github.com/cirnetlab/cirnet-project-manager).
Verify implementation in the
[product evidence](../docs/toolkit-verification.md#lab-first-product-evidence).

Every row uses `ecosystem`. The six core Lab-First repositories also use
`lab-first`. `fpga` applies to Lab board implementation. Select further overlays
when the task crosses one of those boundaries. Arrows show the direction of
the API call, data or artifact exchange between direct participants. See the
[architecture policy](../policies/architecture.md) for controlling scope.

## Applications

| Repository | Architecture | Bounded context | Owned interfaces and artifacts | Direct exchanges | Protected boundary |
| --- | --- | --- | --- | --- | --- |
| `cirnet_web` | `ecosystem` | Public site | Static site, approved content, labeled demos | Approved publishers → public readers | Keep private learner data, instructor answers, secrets and Lab controls outside the site. |
| `cirnet-interface` | `ecosystem`, `lab-first` | Primary Lab workbench | Project Explorer, Graphics 2D/3D, schematic, CircuitGraph, simulation and instrument panels | Project and domain applications ↔ Lab via contracts; Remote executes Lab | Graph owns connectivity; Remote/Hardware authorize; no duplicate engines. |
| `cirnet-cad` | `ecosystem` | Mechanical design | Geometry, joints, dimensions, mass and revisioned models | CAD → EngineeringProject → Lab/Robotics | No motion-safety authority; retain mechanical ownership. |
| `cirnet-graphics-2d` | `ecosystem` | Shared 2D rendering | Rendering library, version and fixtures | Lab/CAD and compatible apps consume package | No connectivity or source geometry ownership. |
| `cirnet-graphics-3d` | `ecosystem` | Shared 3D rendering | Scene/render library, version and fixtures | Lab/CAD and compatible apps consume package | No connectivity or mechanical design ownership. |
| `cirnet-schematic` | `ecosystem` | Shared schematic editor | Versioned editor components, typed APIs | Lab consumes schematic via contracts | No electrical safety authority or duplicate circuit semantics. |
| `cirnet-models-library` | `ecosystem` | Engineering model library | Catalog, models, license, revision and provenance | Model packages → Lab/CAD/NHSPICE and compatible consumers | No unaccepted capability claims. |
| `cirnet-ide` | `ecosystem` | Source editing and device workflow UI | Editor, LSP/debug UI, terminal, serial monitor, typed commands | Blocks or Project → IDE → Toolchains and Devices | Call pinned build and authorized device adapters. Toolchains owns compiler setup. |
| `cirnet-blocks` | `ecosystem` | Drag-and-drop block-based coding | Editor, AST/IR, type checks, optional source export, diagnostic maps | Blocks ↔ Project/IDE/Toolchains through APIs | No self-granted flash or privileged execution. |
| `cirnet-analyze` | `ecosystem` | Analysis experience | Notebooks, plots, reproducible jobs and derived measurements | Remote, Simulator or IoT plus Numerics → Analyze → Project | Preserve raw evidence, units and provenance. Numerics owns reusable kernels. |
| `cirnet-learn` | `ecosystem` | Learning experience | Coursework, feedback and progress UI | LMS → Learn, with links to Project and Lab | LMS owns gradebook, rubrics and academic decisions. Enforce allowed disclosure. |
| `cirnet-desktop` | `ecosystem` | Application/package/update manager | Manifest, dependencies, signature/hash, staging, rollback, scoped native bridge | Desktop installs/opens Lab and apps; Extensions supplies package contracts | No self-granted native/physical authority or duplicate engines. |
| `cirnet-app` | `ecosystem` | Mobile and tablet experience | Mobile client, notifications, scoped offline cache | LMS, Project and IoT → App | Confirm mobile capabilities. Device actions and safety stay with owners. |

## Platform and education

| Repository | Architecture | Bounded context | Owned interfaces and artifacts | Direct exchanges | Protected boundary |
| --- | --- | --- | --- | --- | --- |
| `cirnet-platform` | `ecosystem` | Shared identity and tenant context | IAM and tenant APIs, OIDC sessions, scoped claims, audit context | Platform → Project, LMS, Remote and other domains after tested cutover | Domain owners authorize resources, leases, grades and physical actions. |
| `cirnet-contracts` | `ecosystem`, `lab-first` | Canonical shared cross-repo contracts | Versioned schemas, DTOs, API/RPC/NCAP descriptors, Rust/TS SDKs, conformance fixtures | Domain owners → Contracts → Interface, Remote, Hardware and other pinned consumers | Domain owners retain business semantics. Generate SDKs from canonical schemas. |
| `cirnet-project` | `ecosystem` | `cirnet-project-manager` owns EngineeringProject and document lifecycle | Project commands, logical tree, lifecycle revision and artifact references | Applications → Project Manager → Format-Project | Producers own raw artifacts and their access. Server persistence and authorization remain with the current service owner. |
| `cirnet-format-project` | `ecosystem` | Portable project serialization | Manifest, document codecs, resource graph, transactions, recovery, package integrity and migration | Project Manager and standalone format consumers → Format-Project | Validate bounded paths, sizes and integrity. Keep Format-Project independent of Project Manager and domain engines. |
| `cirnet-database` | `ecosystem` | Data infrastructure operations | Provisioning, migration runner, retention, tested recovery procedures | Database → Remote, LMS, Project and other data owners | Domains retain business schemas and migrations. Secure backups and recovery. |
| `cirnet-lms` | `ecosystem` | Authoritative academic lifecycle | Courses, enrollment, assignments, submissions, rubrics, gradebook APIs and events | Project and Remote supply references → LMS → Learn and instructors | Scope records and disclosure by class and tenant. Remote retains Lab controls and captures. |

## Lab, simulation and instruments

| Repository | Architecture | Bounded context | Owned interfaces and artifacts | Direct exchanges | Protected boundary |
| --- | --- | --- | --- | --- | --- |
| `cirnet-remote` | `ecosystem`, `lab-first` | Lab control plane | Authorized API/WS, experiments, planning, leases, operation events, capture metadata, Lab release set | Interface → Remote → Hardware. Remote → authorized clients. | Check Lab action, lease and disclosure. Hardware owns drivers, LMS owns grades, Platform owns global identity after cutover. |
| `cirnet-hardware` | `ecosystem`, `lab-first` | Virtual and Physical HardwareStation | Private Rust RPC, worker supervision, capabilities, safe Stop, station protection and transport | Remote → Hardware → selected simulation worker or FPGA. Hardware → Remote status and capture. | Keep station RPC private and enforce local protection. Confirm safe state or quarantine. |
| `cirnet-embedded-hardware` | `ecosystem`, `lab-first`, `fpga` | Lab station RTL and board operation | Protected routing, timing, trigger/capture, SDRAM/CDC, ICD, bitstreams and timing/HIL artifacts | Hardware driver ↔ FPGA. FPGA supplies verified board artifacts. | Preserve trusted Lab control, local protections and infrastructure-only routes. Web APIs, IAM and scheduling belong elsewhere. |
| `cirnet-nhspice` | `ecosystem`, `lab-first` | Target electronics simulation owner | ngspice/XSPICE, native worker/adapter, Digital/Analog/Mixed-Signal, model/license/provenance | Hardware supervises pinned worker; Remote selects release set; Contracts owns public schemas | Keep old-worker compatibility and rollback until Lab-First §7.2 gates pass; no physical authority. |

## Developer tools, computing and extensions

| Repository | Architecture | Bounded context | Owned interfaces and artifacts | Direct exchanges | Protected boundary |
| --- | --- | --- | --- | --- | --- |
| `cirnet-cli` | `ecosystem` | Command-line experience | Versioned commands and binary | CLI → Project, Toolchains, Devices and Lab APIs as applicable | Delegate to domain APIs. Calling a command gives no device or Lab authority. |
| `cirnet-toolchains` | `ecosystem` | Pinned build environments | Compiler/SDK registry, build adapters/specs, manifests, outputs and logs | IDE and CLI with source and Devices profile → Toolchains → build artifacts | Bound and isolate untrusted builds. Separate device authorization for flashing. |
| `cirnet-devices` | `ecosystem` | Target type, board profiles and adapters | Board catalog, pin/power capabilities, upload/debug adapters | Devices profiles → Toolchains. IDE and CLI → Devices operations. | Check target and action permissions. IoT owns fleet instances. Remote owns Lab leases and Hardware owns station protection. |
| `cirnet-numerics` | `ecosystem` | General scientific kernels | Library APIs, linear algebra, FFT, statistics, ODE, precision and benchmarks | Numerics → Analyze, Robotics and compatible jobs | Analyze owns the experience and NHSPICE owns target electronic circuit semantics. Preserve units and precision. |
| `cirnet-integrations` | `ecosystem` | External-provider adapters | Versioned LMS, Git, EDA and data connectors, compatibility fixtures | External providers ↔ Integrations ↔ matching CIRNET domain | Scope connector credentials and synchronization. Internal domain owners retain authority. |
| `cirnet-extensions` | `ecosystem` | Extension host contract and lifecycle | SDK/ABI, manifests, package validation, trust, capability and sandbox policy | Extension publishers → Extensions → supported host apps | Enforce explicit permissions and isolation. Protected services retain approval. |

## Advanced engineering domains

| Repository | Architecture | Bounded context | Owned interfaces and artifacts | Direct exchanges | Protected boundary |
| --- | --- | --- | --- | --- | --- |
| `cirnet-robotics` | `ecosystem` | Robot modeling and control | Models, kinematics, motion/control and experiment contracts, simulation adapters | Numerics and Devices → Robotics → Lab or authorized targets | Require independent motion safety. Numerics owns common kernels and Toolchains owns builds. |
| `cirnet-iot` | `ecosystem` | Managed device instances and fleets | Provisioning, credential lifecycle, twins, telemetry, command APIs and alerts | Enrolled devices ↔ IoT → authorized App and Analyze clients | Tenant scope and credentials gate commands. Devices owns the catalog and Hardware owns protected Lab stations. |
| `cirnet-silicon` | `ecosystem` | Educational ASIC workflows | RTL-to-ASIC, synthesis/STA/EDA/PDK workflows and verified design artifacts | Project and pinned Toolchains → Silicon → Analyze or LMS references | Protect PDK licenses and sign-off evidence. FPGA owns Lab controller RTL. |
| `cirnet-ai` | `ecosystem` | Shared AI Agent runtime and MCP | Model adapters, MCP Host/Clients, tool discovery, audit | Domain-owned MCP tool adapters ↔ AI through authorized APIs | No self-granted grade, flash, power, routing or safety authority. |

Ecosystem §3 also assigns organization duties to `cirnet-rules` for shared agent
guidance, distribution and canonical architecture, `about-cirnetlab` for independent archives,
and `.github` for GitHub organization configuration and
automation metadata. Product APIs and physical approvals remain with their
product owners.

The future `cirnet-cad` repository owns the parametric CAD model, editable
geometry, CAD codec and the SolidCraft interoperability boundary. Project
assembly references models for placement. Project Format 1.0 carries CAD
as opaque native assets. CAD domain codecs are supplied by their owner
through an adapter.

For CAD model authoring and asset preflight, use the shared
[CAD engineering rule](../rules/cad-engineering.md). Interface owns its
Three.js asset contract and product acceptance. Use the
[engineering workspace UI rule](../rules/engineering-workspace-ui.md)
for interactive selection, editing and persistence in the workbench.
