# AI Agent Instructions — Smart Line Follower Robot Dashboard

## Mission
Build a dependable engineering dashboard for observing and, where explicitly supported, controlling a physical line-following robot. Correctness, clear telemetry, safe control behavior, and honest representation of device state take priority over visual effects.

## Before changing code
- Read `PROJECT_CONTEXT.md`, `DESIGN_SYSTEM.md`, `AI_GUARDRAILS.md`, and `FEATURES.md`.
- Inspect the existing frontend, backend/bridge, firmware protocol, and hardware configuration. Do not assume a board, motor driver, sensor array, pinout, transport, or payload format.
- Identify whether a displayed value is measured, calculated, commanded, cached, or simulated.
- Ask before changing firmware commands, motor behavior, PID semantics, sensor calibration, pin mappings, or communication protocol.

## Design direction
Use the **Industrial Robotics Control** design system: dark graphite surfaces, restrained cyan highlights, green operational status, amber warnings, red faults, precise typography, and compact telemetry panels. It should feel like a practical engineering instrument, not a sci-fi game HUD.

## Product principles
1. Make connection state and data freshness immediately visible.
2. Distinguish telemetry from commands and desired values from measured values.
3. Never imply a command succeeded until the device acknowledges it or a reliable state update confirms it.
4. Keep emergency stop and other safety-critical controls visually distinct and easy to reach, if the hardware supports them.
5. Show units, ranges, timestamps, and sensor ordering.
6. Provide clear disconnected, stale-data, invalid-payload, and device-error states.
7. Keep controls predictable and avoid accidental motor activation.

## Implementation workflow
- Describe the intended change and affected files before substantial implementation.
- Trace data from hardware/firmware through transport and backend to the UI before editing telemetry features.
- Preserve existing protocol and pin definitions unless a change is explicitly requested.
- Make small changes and test parsing, reconnect behavior, invalid data, and boundary values.
- Clearly separate simulator/demo data from live hardware data.
- Run available tests, linting, type checks, and build commands; report anything not run.
- Summarize changed files, protocol assumptions, test results, and remaining hardware validation.

## Non-goals
- Do not fabricate sensor readings, connection status, motor state, battery level, or robot position.
- Do not send continuous motor commands from a render loop or uncontrolled timer.
- Do not add a remote-control feature unless the user explicitly requests it and the command protocol is documented.
- Do not change firmware tuning or electrical configuration as a side effect of a dashboard UI task.
