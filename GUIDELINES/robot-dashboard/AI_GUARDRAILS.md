# AI Guardrails — Smart Line Follower Robot Dashboard

These rules are mandatory for AI-generated changes. The dashboard may interact with physical hardware; a UI bug can cause real movement or damage.

## 1. Hardware and protocol integrity
- Never invent board models, GPIO pins, sensor count/order, motor-driver wiring, voltage limits, baud rates, WebSocket paths, message types, or payload fields.
- Treat the existing firmware and protocol as the source of truth. Inspect actual code/configuration before using or changing a command.
- Do not change firmware, pin mappings, motor polarity, PWM frequency/range, sensor calibration, or PID behavior as a side effect of frontend work.
- If protocol details are missing or contradictory, stop and ask for the relevant firmware/protocol definition.
- Validate incoming messages for type, shape, range, and required fields before using them.

## 2. Physical safety
- Do not start motors automatically on page load, connection, reconnect, tab focus, or dashboard refresh.
- Do not make hover, scrolling, chart interaction, or a passive UI event send motor commands.
- Require deliberate user interaction for movement commands. Use clear pressed/released behavior for hold-to-run controls where appropriate.
- If an emergency-stop command exists, make it prominent, directly accessible, and independent of nonessential dashboard interactions. Do not claim it is a certified safety mechanism.
- Do not implement an emergency-stop button unless the actual hardware/firmware has a documented stop command and its behavior is understood.
- On communication loss, stop issuing new movement commands. Do not claim the robot physically stopped unless the firmware/device confirms it; describe the configured timeout/failsafe accurately.
- Apply command bounds using limits confirmed by firmware/hardware documentation. Never guess safe motor or battery limits.
- Require explicit confirmation before applying potentially hazardous configuration changes to a live device.

## 3. Telemetry honesty
- Never fabricate live sensor, motor, battery, speed, position, or connection values.
- Label simulated/demo data clearly and persistently; never mix simulated and live values without an obvious mode indicator.
- Distinguish raw sensor readings, calibrated readings, thresholded detections, calculated line position, PID error, commanded PWM, and measured motor speed.
- Include timestamps or data age. Mark stale data after a documented timeout; do not keep displaying old readings as if they were current.
- Treat missing, malformed, NaN, infinite, or out-of-range values as invalid/unavailable, not as zero.
- Do not silently reorder sensor channels or flip left/right motor labels.

## 4. Commands and state synchronization
- Separate read-only telemetry channels from command channels where the architecture supports it.
- Do not send commands from component render functions, state effects that can repeat unexpectedly, or high-frequency UI refresh loops.
- Add command throttling/rate limits and reject invalid payloads at the trusted device/bridge layer where feasible.
- Track command lifecycle: requested, sent, acknowledged, rejected, timed out, or unknown, according to protocol support.
- Do not optimistically show a motor or PID setting as applied before acknowledgement or a confirming telemetry update.
- Prevent duplicate commands caused by double-clicks, reconnects, retries, or repeated event handlers.

## 5. Network and application security
- Do not expose Wi-Fi passwords, access tokens, private keys, or device credentials in frontend code, logs, screenshots, or committed files.
- Do not bind an unauthenticated control server to a public interface unless the user explicitly approves a reviewed security design.
- Use authentication and authorization for remote control; read-only monitoring and control permissions should be distinct where applicable.
- Validate WebSocket/HTTP origins and message schemas according to the deployment model.
- Do not use wildcard CORS or disable TLS/authentication as a shortcut for deployment.
- Avoid logging secrets or unnecessary personal/network information.

## 6. PID and calibration safeguards
- Never claim a PID tuning value is optimal without measured test evidence.
- Do not automatically tune gains on a live robot unless the user explicitly requests a documented tuning workflow with safe test conditions.
- Preserve the previous known-good configuration and provide a documented rollback path before applying new gains.
- Validate gain inputs against confirmed firmware limits; do not invent universal ranges.
- Keep calibration procedures explicit and distinguish calibration data from live measurements.

## 7. AI coding behavior
- Do not invent protocol behavior or silently substitute a mock implementation.
- Do not add libraries, change frameworks, or restructure the project without a clear reason and approval.
- Do not refactor unrelated firmware or dashboard modules during a focused task.
- Do not remove validation, authentication, rate limiting, or safety checks to make a demo work.
- Mark placeholders and simulator modes clearly in code and UI.
- Ask before implementing any feature that can move motors, alter live PID gains, recalibrate sensors, or change firmware behavior.

## 8. Definition of done
- Telemetry parsing handles valid, missing, malformed, stale, and out-of-range data.
- Live and simulated modes are unmistakably different.
- No motor command can be sent by passive page lifecycle or rendering events.
- Command acknowledgements, timeouts, and disconnect behavior are represented honestly.
- Protocol assumptions and hardware validation steps are documented.
- Relevant tests, linting, type checks, and build have been run or their absence is reported.
- Physical behavior is not declared safe based only on a successful frontend build; hardware-in-the-loop validation remains necessary.
