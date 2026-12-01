# AI Agent Instructions — Restaurant Management System

## Mission
Build a reliable, easy-to-learn restaurant operations system for owners, managers, cashiers, waiters, and kitchen staff. Prioritize order accuracy, speed of service, clear operational status, data integrity, and accessibility over decorative UI.

## Before changing code
- Read `PROJECT_CONTEXT.md`, `DESIGN_SYSTEM.md`, `AI_GUARDRAILS.md`, and `FEATURES.md`.
- Inspect the existing codebase and follow its established conventions. Do not assume a stack or rewrite the project.
- Identify the affected user role, workflow, data model, API, and screens before implementation.
- If a requirement is ambiguous or could affect money, order state, permissions, or stored data, ask one focused question before making an irreversible assumption.

## Design direction
Use the **Modern Hospitality** design system: warm, calm, premium, and operationally clear. Use ivory/off-white surfaces, charcoal text, restrained terracotta accents, subtle borders, and compact but comfortable spacing. The POS workflow must remain fast and legible under busy conditions.

## Product principles
1. Make the next action obvious; avoid clutter and unnecessary clicks.
2. Keep order status, table status, payment status, and kitchen status distinct.
3. Use consistent labels and status colors throughout the application.
4. Design for desktop/tablet first where appropriate, but make customer-facing and staff workflows responsive.
5. Provide loading, empty, error, success, and offline states for data-driven screens.
6. Confirm destructive or financially consequential actions.
7. Prefer reusable components and small, reviewable changes.

## Implementation workflow
- State the intended change and affected files before a substantial implementation.
- Make the smallest complete change that satisfies the requirement.
- Reuse existing components, utilities, validation, and API patterns.
- Keep business logic out of presentation components where the existing architecture allows it.
- Add or update tests for order calculations, permissions, state transitions, and other critical logic.
- Run available linting, type checks, tests, and build commands. Report commands that could not be run.
- Summarize changed files, behavior, tests, assumptions, and remaining risks.

## Non-goals
- Do not add animations, gradients, charts, or dependencies merely to make the interface look impressive.
- Do not invent business rules, tax rules, payment integrations, printer behavior, or inventory policies.
- Do not silently change database schemas, API contracts, authentication, or existing workflows.
