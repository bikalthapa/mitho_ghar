# Feature Scope — Restaurant Management System

Use this as a planning checklist, not as permission to invent features. Confirm which modules are in scope.

## Possible modules
- [ ] Authentication and role-based access
- [ ] Dashboard with operational summaries
- [ ] Menu categories, items, variants, and modifiers
- [ ] Table and seating management
- [ ] POS order creation and editing
- [ ] Dine-in, takeaway, and delivery order types (only those required)
- [ ] Kitchen order display and preparation workflow
- [ ] Payments, receipts, refunds, and voids (according to confirmed policy)
- [ ] Inventory and stock adjustments
- [ ] Staff management and permissions
- [ ] Sales, item, and shift reports
- [ ] Restaurant settings and audit history

## Workflow questions to resolve
- What order types are supported?
- What are the exact order states and who can move an order between them?
- How are taxes, service charges, discounts, tips, and rounding calculated?
- Which payment methods and providers are actually integrated?
- When is inventory reduced: order placement, payment, or completion?
- Which roles can cancel, refund, discount, edit prices, or view reports?
- Is the system single-branch or multi-branch?

## Acceptance criteria template
For each feature, document:
1. User role and goal.
2. Preconditions and permissions.
3. Main success path.
4. Validation and failure paths.
5. Data/API changes.
6. Audit and security implications.
7. Tests and measurable acceptance criteria.
