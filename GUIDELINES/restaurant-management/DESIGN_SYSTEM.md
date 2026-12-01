# Design System — Modern Hospitality

## Visual personality
Warm, contemporary, trustworthy, and efficient. The interface should feel like a well-designed hospitality product, not a generic admin template or a restaurant marketing website.

## Color tokens
Treat these as starting tokens; check contrast in the actual implementation.

| Token | Suggested value | Use |
|---|---|---|
| `color-bg` | `#F7F5F0` | Main application background |
| `color-surface` | `#FFFFFF` | Cards, dialogs, panels |
| `color-surface-muted` | `#F0EDE6` | Secondary surfaces and table headers |
| `color-text` | `#242522` | Primary text |
| `color-text-muted` | `#74746D` | Supporting text |
| `color-primary` | `#B9573F` | Primary actions and selected states |
| `color-primary-hover` | `#98452F` | Hover/pressed state |
| `color-border` | `#E5E0D7` | Dividers and subtle outlines |
| `color-success` | `#27845B` | Paid, completed, available |
| `color-warning` | `#B7791F` | Pending, attention needed |
| `color-danger` | `#C3423F` | Failed, cancelled, destructive |
| `color-info` | `#3977A8` | Informational states |

Do not rely on color alone to communicate status. Pair colors with text and, where useful, icons.

## Typography
- Use a highly readable sans-serif family already available in the project.
- Use tabular numerals for prices, quantities, totals, and timestamps.
- Establish a clear hierarchy: page title, section title, field label, supporting text.
- Keep labels concise and avoid tiny text in POS and kitchen views.

## Layout and components
- Use a consistent spacing scale and alignment grid.
- Prefer restrained corner radii and subtle elevation; avoid oversized pill-shaped cards.
- Use dense, scannable tables for reports and inventory, with clear row actions.
- Use large, touch-friendly controls for POS and tablet workflows.
- Keep primary actions in predictable locations.
- Use dialogs for focused tasks, not as containers for entire workflows.
- Keep navigation labels explicit: Dashboard, Orders, Tables, Menu, Kitchen, Inventory, Staff, Reports, Settings (adapt to actual scope).

## Key screens
### POS / New order
- Menu categories and item search should be easy to reach.
- Show selected items, quantity controls, modifiers, subtotal, discounts, tax, and total in a persistent order summary.
- Make table, takeaway, and delivery context explicit if those order types exist.
- Prevent accidental duplicate submissions and clearly show whether an order was saved.

### Kitchen display
- Make order age and priority easy to scan.
- Separate new, preparing, ready, and completed states only if those states exist in the product workflow.
- Use high contrast and large touch targets; minimize decorative elements.

### Dashboard and reports
- Put actionable operational metrics first.
- Label date ranges, units, and comparison periods.
- Distinguish live values from historical or cached values.
- Avoid charts that do not help a user make a decision.

### Inventory
- Make units explicit (for example, kg, L, pieces).
- Distinguish on-hand, reserved, and low-stock quantities if supported by the data model.
- Confirm stock adjustments and preserve an audit trail where required.

## Interaction states
Every data-driven component must account for loading, empty, error, success, disabled, and permission-denied states where relevant. Forms need inline validation and must preserve user input after recoverable errors.

## Responsive behavior
- Support the actual target devices, especially the POS terminal/tablet sizes used by staff.
- On narrow screens, prioritize the active task and move secondary details behind clear navigation or disclosure.
- Do not simply shrink desktop tables until they become unreadable; provide an intentional compact or card layout.

## Accessibility
- Maintain readable contrast and visible keyboard focus.
- Use semantic controls and labels.
- Support keyboard navigation for core workflows.
- Provide accessible names for icon-only actions.
- Do not use color as the only indicator of order or payment state.
