# AI Guardrails — Restaurant Management System

These rules are mandatory for AI-generated changes.

## 1. Protect data and money
- Never calculate prices, discounts, tax, tips, or totals only in the browser/client. The trusted server-side layer must validate and calculate financially consequential values.
- Use decimal-safe money handling (integer minor units or a suitable decimal type); do not use binary floating-point arithmetic for currency totals.
- Never trust client-submitted prices, roles, user IDs, payment status, stock quantities, or order totals.
- Do not mark an order as paid because the UI button was clicked. Require verified payment-provider confirmation or an explicitly documented manual-payment workflow.
- Prevent duplicate order creation and duplicate payment processing with appropriate idempotency or duplicate-submission protection.
- Preserve transaction boundaries for operations that update orders, payments, and inventory together.

## 2. Authentication and authorization
- Enforce authorization on the server for every protected operation; hiding a button is not authorization.
- Apply least privilege by role. Do not assume every staff member can view reports, edit menu prices, refund payments, or manage users.
- Do not hardcode credentials, API keys, database passwords, JWT secrets, or payment secrets in source code or frontend bundles.
- Do not weaken authentication, session handling, password policy, or access checks to make a demo work.

## 3. Order and inventory integrity
- Model order status transitions explicitly. Reject invalid transitions on the server.
- Do not silently delete paid, completed, or historically relevant orders. Use a documented cancellation, void, or correction flow with an audit record.
- Record who performed important actions and when, where auditability is required.
- Validate stock adjustments and units. Do not infer recipe consumption or automatic stock deduction rules unless specified.
- Handle concurrent edits and repeated requests without losing updates or creating duplicate records.

## 4. Privacy and payment safety
- Collect only information needed for the workflow.
- Do not log passwords, access tokens, full payment-card data, secrets, or unnecessary customer personal information.
- Never store raw card numbers or CVV. Use a compliant payment provider's hosted/tokenized flow where card payments are supported.
- Escape or safely render user-generated content to prevent injection and cross-site scripting.
- Validate and sanitize input on the server; use parameterized database queries.

## 5. Reliability and failure handling
- Treat network failures, printer failures, payment timeouts, and API errors as normal conditions that need explicit UI states.
- Do not show success until the server or external service confirms the operation.
- For uncertain payment outcomes, show a pending/verification state and reconcile before retrying a charge.
- Do not swallow exceptions or return fabricated success responses.
- Do not use mock data in production paths. Clearly label seeded/demo data.

## 6. Database and API changes
- Inspect existing schema and API contracts before changing them.
- Do not drop, rename, or overwrite columns/tables or run destructive migrations without explicit approval and a backup/rollback plan.
- Make migrations reversible where practical and document data backfills.
- Validate request payloads and return consistent, non-sensitive errors.
- Avoid exposing internal stack traces, SQL errors, or secrets to clients.

## 7. AI coding behavior
- Do not invent requirements, business policies, integrations, or credentials.
- Ask before implementing ambiguous tax, service-charge, refund, discount, inventory, or payment rules.
- Do not replace the project's framework, architecture, styling system, or state-management approach without approval.
- Do not add packages without explaining why the existing stack is insufficient.
- Do not refactor unrelated files while implementing a feature.
- Do not remove tests or disable lint/security checks to get a passing build.
- Clearly label any mock API, fake payment flow, simulated printer, or placeholder data.

## 8. Definition of done
- Critical calculations and authorization are tested.
- Invalid inputs and invalid state transitions are rejected.
- Loading, empty, error, and success states are implemented.
- No secrets or sensitive customer/payment data are exposed.
- Relevant tests, linting, type checks, and build have been run or their absence is reported.
