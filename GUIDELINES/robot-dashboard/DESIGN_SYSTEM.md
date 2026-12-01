# Design System — Industrial Robotics Control

## Visual personality
Technical, precise, calm, and trustworthy. Favor information density with strong hierarchy. Avoid decorative sci-fi effects that obscure readings or imply capabilities the robot does not have.

## Color tokens
Suggested starting values; validate contrast and status meaning in the actual interface.

| Token | Suggested value | Use |
|---|---|---|
| `color-bg` | `#10151B` | Main background |
| `color-surface` | `#19212A` | Panels and cards |
| `color-surface-raised` | `#222D38` | Dialogs and elevated panels |
| `color-text` | `#E8EEF3` | Primary text |
| `color-text-muted` | `#9AA8B5` | Supporting text |
| `color-primary` | `#35C6D8` | Focus, selection, key actions |
| `color-success` | `#65C98A` | Connected/healthy/confirmed |
| `color-warning` | `#E7B45A` | Stale data, caution, limits |
| `color-danger` | `#F06B68` | Faults, stop, critical errors |
| `color-border` | `#34414D` | Panel boundaries and dividers |
| `color-grid` | `#2A3540` | Chart grids and plotting guides |

Do not use green to mean connected if the device has not actually confirmed a connection. Pair all status colors with text or icons.

## Typography and numbers
- Use a readable sans-serif for navigation and explanations.
- Use a monospaced font for telemetry, coordinates, raw payloads, pin identifiers, and debug output.
- Use tabular numerals for changing values to reduce visual jitter.
- Always show units, such as `ms`, `cm`, `V`, `A`, or encoder counts, when applicable.
- Do not imply precision beyond the sensor or calculation's actual precision.

## Layout
- Use a stable top-level status/header area for device identity, connection state, transport, and last update time.
- Group panels by purpose: overview, line sensors, motors, PID/control, communication, and logs.
- Use consistent panel spacing, restrained borders, and modest corner radii.
- Keep the most important live readings visible without requiring scrolling on the primary monitoring screen.
- Make the emergency stop control distinct from normal actions if a supported stop mechanism exists.

## Recommended dashboard areas
### Device and connection
Show selected device, connection method, connected/disconnected state, reconnecting state, and last successful message timestamp. A connected socket alone must not be presented as proof that the robot is moving or healthy.

### Sensor array
- Render the actual number and physical order of sensors from project configuration.
- Label sensor indices and identify the configured left-to-right order.
- Display raw and calibrated values separately when both exist.
- Make line detection thresholds and polarity explicit (for example, black-high or black-low).
- Represent missing or invalid readings as unavailable, not zero.

### Motor telemetry and controls
- Show left/right motor command and measured speed separately if both are available.
- Label units and command range (for example, PWM range) from the actual firmware configuration.
- Require deliberate interaction for movement commands; avoid accidental activation on hover or page load.
- Show command pending, acknowledged, rejected, and timed-out states where the protocol supports them.

### PID and tuning
- Label `Kp`, `Ki`, and `Kd` and show the units/scale or firmware interpretation where known.
- Distinguish configured gains from live gains.
- Make reset/default actions explicit and confirm changes before applying them to live hardware when appropriate.
- Display error, integral, derivative, and output only when those signals are actually available.

### Charts and logs
- Include axis labels, units, time window, and legend.
- Handle missing samples and reconnect gaps honestly.
- Avoid smoothing that hides oscillation or control instability; if smoothing is used, label it.
- Provide bounded log history and a clear indication when older entries are discarded.

## Interaction states
Design for live, paused, disconnected, reconnecting, stale, invalid, faulted, and simulation states as applicable. Do not collapse these into a single generic inactive state.

## Accessibility and operation
- Maintain strong contrast and visible focus indicators.
- Use keyboard-accessible controls and meaningful accessible names.
- Use large targets for controls that may be used near a moving robot.
- Never rely on color alone for faults or connection state.
