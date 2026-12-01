# Feature Scope — Smart Line Follower Robot Dashboard

Treat this as a planning checklist. Implement only features supported by the actual robot, firmware, and communication protocol.

## Monitoring
- [ ] Device identity and firmware version
- [ ] Connection status and last-message age
- [ ] Live sensor array visualization
- [ ] Raw and calibrated sensor values
- [ ] Line position and tracking error (if computed by firmware or a documented dashboard algorithm)
- [ ] Left/right motor command telemetry
- [ ] Measured motor speed (only if sensors provide it)
- [ ] Battery/voltage telemetry (only if measured and reported)
- [ ] Event and diagnostic log

## Tuning and configuration
- [ ] PID gain display
- [ ] PID gain update (only with documented command/acknowledgement protocol)
- [ ] Sensor threshold/calibration workflow
- [ ] Motor speed limit configuration
- [ ] Save/load configuration (with clear distinction between local and device-persisted settings)
- [ ] Restore previous known-good configuration

## Control (optional; requires explicit hardware support)
- [ ] Start/stop tracking
- [ ] Manual motor test with bounded commands
- [ ] Device-supported emergency stop
- [ ] Command acknowledgement and timeout feedback
- [ ] Automatic command inhibition on disconnect

## Simulation and diagnostics
- [ ] Clearly labeled simulator mode
- [ ] Recorded telemetry playback
- [ ] Protocol/payload inspector
- [ ] Export logs for debugging

## Questions to resolve before implementation
- What exact microcontroller and firmware version are used?
- What sensor model, channel count, order, polarity, and calibration range are used?
- What motor driver and motor command range are configured?
- What communication transport and message schema are used?
- Does the firmware acknowledge commands? What is the timeout behavior?
- Is there a hardware/firmware failsafe on communication loss?
- Which controls are read-only, and which can move the robot or alter configuration?
- Is the dashboard local-only or remotely accessible?

## Acceptance criteria template
For each feature, document:
1. Whether it is read-only or can affect hardware.
2. Source of truth (firmware, bridge/server, or dashboard calculation).
3. Message schema and validation rules.
4. Units, ranges, timestamps, and stale-data policy.
5. Disconnect, timeout, and error behavior.
6. Safety review and hardware test procedure, if applicable.
7. Automated tests and measurable acceptance criteria.
