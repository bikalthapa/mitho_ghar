# Mitho Ghar API Documentation

**API style:** REST-style JSON API  
**Backend:** PHP  
**Database:** MySQL / MySQLi  
**Authentication:** PHP sessions with CSRF protection  
**Base URL:** `https://your-domain.com/api/index.php`

> Replace the example domain with the actual URL where the API is deployed. This document describes the supplied PHP implementation; it does not imply that the endpoints have been independently tested.

---

## 1. Overview

The Mitho Ghar API supports the restaurant management system's customer ordering and administrative workflows.

| Resource | Purpose |
|---|---|
| `auth` | Check session, log in, and log out |
| `menu` | Retrieve publicly available menu items |
| `categories` | Read and manage menu categories |
| `menu_items` | Read and manage menu items |
| `dining_tables` | Read and manage dining tables |
| `orders` | Create customer orders and manage restaurant orders |
| `users` | Manage administrator and staff accounts |

All request and response bodies use JSON unless otherwise specified.

### Common headers

For JSON requests:

```http
Content-Type: application/json
Accept: application/json
```

For authenticated state-changing requests, also send:

```http
X-CSRF-Token: <csrf-token>
```

The browser must retain and send the PHP session cookie. For JavaScript `fetch`, use `credentials: "same-origin"` when the frontend and API share an origin, or `credentials: "include"` when using a configured cross-origin deployment.

---

## 2. Authentication and authorization

Authentication is session-based. The API does not use bearer tokens.

After a successful login, the server:
1. Regenerates the PHP session ID.
2. Stores the user's ID, name, username, and role in the session.
3. Generates a CSRF token and stores it in the session.
4. Returns the user details and CSRF token.

The session cookie is configured as `HttpOnly`, `SameSite=Lax`, and `Secure` when HTTPS is detected.

### Roles

| Role | Permissions |
|---|---|
| `admin` | Full administrative access, including users, categories, menu items, tables, and order deletion |
| `staff` | View and update restaurant orders |
| Unauthenticated customer | View public data, create orders, view permitted order history, and request cancellation of a pending order |

### Robot API

In direct mode, the ESP32 robot endpoints use a shared key, not a PHP session.
Set the same random value of at least 16 characters as `BOT_KEY` in
`config/database.php` and the `BOT_KEY` setting in the firmware.

The robot sends it in the `X-Bot-Key` header. HTTPS validates the server
certificate against the ISRG Root X1 CA bundled in the firmware for the
`mithoghar.free.je` certificate chain. A different HTTPS provider may require
updating that trust anchor. Plain HTTP sends the key without encryption, so
use it only on a trusted local network.

| Method | URL | Purpose |
|---|---|---|
| `POST` | `?resource=bot&action=heartbeat` | Record that the bot can reach the API |
| `GET` | `?resource=bot&action=next_ready` | Return the next ready order for tables T01-T04 |
| `POST` | `?resource=bot&action=served` | Mark a delivered ready order as served |

The firmware no longer sends the heartbeat. The endpoint remains available for
compatibility, but the admin-only `GET ?resource=bot_status` endpoint will report
the bot as disconnected once its last heartbeat is more than 60 seconds old.
This indicates recent API reachability, not the bot's physical or motor state.

In bridge mode, the ESP32 reports completion to the Cloudflare Worker. The
Worker then calls
`POST https://mithoghar.free.je/api/index.php?resource=worker_callback` with
`X-Bridge-Secret` and a JSON `order_id`. Configure the same `BRIDGE_SECRET` in
the PHP configuration and the Worker's `BRIDGE_SECRET` binding. The callback
idempotently changes a `ready` order to `served`; an order already marked
`served` is accepted. The Worker records successful synchronization so the
admin dashboard's manual sync remains available as a fallback.

Fresh installations create the `bot_status` table through `install.php`.
For an existing installation, apply `api/migrations/20261211_bot_status.sql`
to the configured database before using the admin status card.

The admin status response has this shape:

```json
{
  "data": {
    "connected": true,
    "last_seen": "2026-12-11T06:00:00Z",
    "age_seconds": 4
  }
}
```

### 2.1 Check current session

**GET** `?resource=auth`

No authentication required.

Example response when signed in:

```json
{
  "data": {
    "user": {
      "id": 1,
      "name": "Restaurant Admin",
      "username": "admin",
      "role": "admin"
    },
    "csrf_token": "session-csrf-token"
  }
}
```

When signed out:

```json
{
  "data": {
    "user": null,
    "csrf_token": null
  }
}
```

### 2.2 Log in

**POST** `?resource=auth&action=login`

Request body:

```json
{
  "username": "admin",
  "password": "your-password"
}
```

Success response (`200`):

```json
{
  "data": {
    "user": {
      "id": 1,
      "name": "Restaurant Admin",
      "username": "admin",
      "role": "admin"
    },
    "csrf_token": "session-csrf-token"
  }
}
```

Errors:
- `401` — Invalid username or password.
- `422` — Missing or invalid username/password.

### 2.3 Log out

**POST** `?resource=auth&action=logout`

Requires an authenticated session and CSRF token.

Headers:

```http
X-CSRF-Token: session-csrf-token
```

Success response (`200`):

```json
{
  "data": {
    "message": "Logged out."
  }
}
```

The server clears the session data and destroys the session.

---

## 3. Public menu

### 3.1 List available menu items

**GET** `?resource=menu`

Public endpoint. Returns only menu items whose `is_available` value is `1`.

Success response (`200`):

```json
{
  "data": [
    {
      "id": 1,
      "name": "Chicken Momo",
      "category": "Snacks",
      "description": "Steamed chicken dumplings",
      "image_path": "uploads/chicken-momo.jpg",
      "price": "180.00",
      "is_available": 1
    }
  ]
}
```

The `category` field is the category name from the categories table and can be `null` when an item has no matching category.

---

## 4. Categories

Reading categories is public. Creating, updating, and deleting categories requires the `admin` role and a valid CSRF token.

### 4.1 List categories

**GET** `?resource=categories`

Success response (`200`):

```json
{
  "data": [
    { "id": 1, "name": "Snacks" },
    { "id": 2, "name": "Main Course" }
  ]
}
```

### 4.2 Create category

**POST** `?resource=categories`

Request body:

```json
{
  "name": "Beverages"
}
```

Success response (`201`):

```json
{
  "data": {
    "id": 3,
    "name": "Beverages"
  }
}
```

Validation: `name` is required and must not exceed 100 characters.

### 4.3 Update category

**PUT** or **PATCH** `?resource=categories&id=3`

Request body:

```json
{
  "name": "Cold Beverages"
}
```

Success response (`200`):

```json
{
  "data": {
    "id": 3,
    "name": "Cold Beverages"
  }
}
```

### 4.4 Delete category

**DELETE** `?resource=categories&id=3`

Success response (`200`):

```json
{
  "data": {
    "deleted": true
  }
}
```

A database constraint may prevent deletion when the category is referenced by menu items. Such database constraint failures are returned as `422`.

---

## 5. Menu item management

All `menu_items` endpoints require an authenticated `admin` user. State-changing requests also require a CSRF token.

### 5.1 List menu items

**GET** `?resource=menu_items`

Returns all menu items, including unavailable items.

Success response (`200`):

```json
{
  "data": [
    {
      "id": 1,
      "category_id": 1,
      "category": "Snacks",
      "name": "Chicken Momo",
      "description": "Steamed chicken dumplings",
      "image_path": "uploads/chicken-momo.jpg",
      "price": "180.00",
      "is_available": 1
    }
  ]
}
```

### 5.2 Get one menu item

**GET** `?resource=menu_items&id=1`

Success response (`200`):

```json
{
  "data": {
    "id": 1,
    "category_id": 1,
    "name": "Chicken Momo",
    "description": "Steamed chicken dumplings",
    "image_path": "uploads/chicken-momo.jpg",
    "price": "180.00",
    "is_available": 1
  }
}
```

Returns `404` if the menu item does not exist.

### 5.3 Create menu item

**POST** `?resource=menu_items`

Request body:

```json
{
  "category_id": 1,
  "name": "Chicken Momo",
  "description": "Steamed chicken dumplings",
  "image_path": "uploads/chicken-momo.jpg",
  "price": 180,
  "is_available": 1
}
```

Success response (`201`):

```json
{
  "data": {
    "id": 5
  }
}
```

### 5.4 Update menu item

**PUT** or **PATCH** `?resource=menu_items&id=5`

The implementation expects the same complete set of fields as the create operation, even when the HTTP method is `PATCH`.

Request body:

```json
{
  "category_id": 1,
  "name": "Chicken Momo Special",
  "description": "Steamed chicken dumplings",
  "image_path": "uploads/chicken-momo.jpg",
  "price": 200,
  "is_available": 1
}
```

Success response (`200`):

```json
{
  "data": {
    "id": 5
  }
}
```

### 5.5 Delete menu item

**DELETE** `?resource=menu_items&id=5`

Success response (`200`):

```json
{
  "data": {
    "deleted": true
  }
}
```

A database constraint may prevent deleting a menu item already referenced by order items.

### Menu item validation

| Field | Rules |
|---|---|
| `name` | Required string; maximum 150 characters |
| `description` | Optional string; maximum 65,535 characters |
| `image_path` | Optional string; maximum 255 characters |
| `price` | Numeric; from `0` to `99,999,999.99` |
| `category_id` | Existing positive integer, empty string, or `null` |
| `is_available` | Boolean or `0`/`1`; defaults to `1` |

---

## 6. Dining tables

Reading dining tables is public. Creating, updating, and deleting tables requires the `admin` role and a valid CSRF token.

### 6.1 List dining tables

**GET** `?resource=dining_tables`

Success response (`200`):

```json
{
  "data": [
    { "id": 1, "table_number": "T01" },
    { "id": 2, "table_number": "T02" }
  ]
}
```

### 6.2 Create dining table

**POST** `?resource=dining_tables`

Request body:

```json
{
  "table_number": "T03"
}
```

Success response (`201`):

```json
{
  "data": {
    "id": 3,
    "table_number": "T03"
  }
}
```

The create endpoint uppercases the supplied table number. It does not automatically add the `T` prefix.

### 6.3 Update dining table

**PUT** or **PATCH** `?resource=dining_tables&id=3`

Request body:

```json
{
  "table_number": "T04"
}
```

Success response (`200`):

```json
{
  "data": {
    "id": 3,
    "table_number": "T04"
  }
}
```

### 6.4 Delete dining table

**DELETE** `?resource=dining_tables&id=3`

Success response (`200`):

```json
{
  "data": {
    "deleted": true
  }
}
```

### Table number format

Customer order endpoints normalize numeric table values:
- `"1"` becomes `"T01"`.
- `"2"` becomes `"T02"`.
- `"T10"` remains `"T10"`.

Accepted normalized format: `T` followed by 1–19 uppercase letters, digits, or hyphens. The dining-table create/update endpoints only uppercase the supplied value; they do not apply the same normalization or format validation.

---

## 7. Orders

Orders have both customer-facing and staff-facing operations.

### Order statuses

| Status | Meaning |
|---|---|
| `pending` | Order received and awaiting preparation |
| `preparing` | Kitchen is preparing the order |
| `ready` | Order is ready to be served |
| `served` | Order has been served |
| `cancelled` | Order has been cancelled |

### 7.1 Create customer order

**POST** `?resource=orders`

Public endpoint.

Request body:

```json
{
  "table_number": "T01",
  "notes": "Less spicy, please.",
  "items": [
    {
      "menu_item_id": 1,
      "quantity": 2
    },
    {
      "menu_item_id": 3,
      "quantity": 1
    }
  ]
}
```

Success response (`201`):

```json
{
  "data": {
    "id": 15,
    "order_number": "MG-A1B2C3D4E5F60718",
    "table_number": "T01",
    "total": "460.00",
    "status": "pending"
  }
}
```

Order creation behavior:
1. Validates the item list and quantities.
2. Normalizes and verifies the dining table number.
3. Fetches each requested menu item from the database and checks availability.
4. Calculates the total using database prices, not client-supplied prices.
5. Generates an order number in the format `MG-` plus 16 hexadecimal characters.
6. Inserts the order and order items in a database transaction.
7. Commits the transaction, or rolls it back if an error occurs.

Validation:
- `items` must contain 1–50 entries.
- Each `menu_item_id` must be a positive integer.
- Each quantity must be an integer from 1 to 99.
- Repeated menu item IDs are combined; the combined quantity cannot exceed 99.
- `table_number` is required.
- `notes` is optional and limited to 5,000 characters.
- Unavailable or nonexistent menu items are rejected.

### 7.2 List all orders

**GET** `?resource=orders`

Requires `admin` or `staff`.

Success response (`200`):

```json
{
  "data": [
    {
      "id": 15,
      "order_number": "MG-A1B2C3D4E5F60718",
      "table_id": 1,
      "table_number": "T01",
      "total": "460.00",
      "status": "pending",
      "notes": "Less spicy, please.",
      "created_at": "2026-12-08 12:00:00",
      "items": [
        {
          "id": 20,
          "menu_item_id": 1,
          "item_name": "Chicken Momo",
          "price": "180.00",
          "quantity": 2
        },
        {
          "id": 21,
          "menu_item_id": 3,
          "item_name": "Chowmein",
          "price": "100.00",
          "quantity": 1
        }
      ]
    }
  ]
}
```

Orders are sorted by `created_at` descending.

### 7.3 Get one order

**GET** `?resource=orders&id=15`

Requires `admin` or `staff`.

Returns one order with its items, using the same object structure as the list endpoint. Returns `404` if the order does not exist.

### 7.4 Update order status

**PATCH** or **PUT** `?resource=orders&id=15`

Requires `admin` or `staff`, plus a CSRF token.

Request body:

```json
{
  "status": "preparing"
}
```

Success response (`200`):

```json
{
  "data": {
    "id": 15,
    "status": "preparing"
  }
}
```

The API validates that the status is one of the five values listed above. The current implementation does not enforce a transition sequence; it permits changing between any valid statuses.

### 7.5 Cancel a customer order

**POST** `?resource=orders&action=cancel`

Public endpoint.

Request body:

```json
{
  "order_number": "MG-A1B2C3D4E5F60718",
  "table_number": "T01"
}
```

Success response (`200`):

```json
{
  "data": {
    "order_number": "MG-A1B2C3D4E5F60718",
    "status": "cancelled"
  }
}
```

The order number must match `MG-` followed by exactly 16 hexadecimal characters. The order must belong to the supplied table and have `pending` status.

Errors:
- `404` — No matching order for that table.
- `409` — The order is not pending or could no longer be cancelled.
- `422` — Invalid order number or table number.

### 7.6 Retrieve customer order history

**GET** `?resource=orders&action=history`

Public endpoint.

Query parameters:

| Parameter | Required | Description |
|---|---|---|
| `table_number` | Yes | Dining table number |
| `order_numbers` | Yes | Comma-separated order numbers; an empty value returns an empty list |

Example:

```http
GET /api/index.php?resource=orders&action=history&table_number=T01&order_numbers=MG-A1B2C3D4E5F60718,MG-1122334455667788
```

Success response (`200`):

```json
{
  "data": [
    {
      "id": 15,
      "order_number": "MG-A1B2C3D4E5F60718",
      "table_id": 1,
      "table_number": "T01",
      "total": "460.00",
      "status": "served",
      "notes": null,
      "created_at": "2026-12-08 12:00:00",
      "items": []
    }
  ]
}
```

The endpoint returns only matching orders belonging to the specified table. The request is limited to 50 unique order numbers.

### 7.7 Delete an order

**DELETE** `?resource=orders&id=15`

Requires `admin` and a valid CSRF token.

Success response (`200`):

```json
{
  "data": {
    "deleted": true
  }
}
```

This permanently deletes the order. Whether its order items are also deleted depends on the database foreign-key configuration.

---

## 8. User management

All user management endpoints require an authenticated `admin` user. State-changing requests require a valid CSRF token.

### 8.1 List users

**GET** `?resource=users`

Success response (`200`):

```json
{
  "data": [
    {
      "id": 1,
      "name": "Administrator",
      "username": "admin",
      "role": "admin",
      "created_at": "2026-12-01 10:00:00"
    }
  ]
}
```

Password hashes are not returned.

### 8.2 Get one user

**GET** `?resource=users&id=1`

Returns one user with the same fields as the list endpoint. Returns `404` if the user does not exist.

### 8.3 Create user

**POST** `?resource=users`

Request body:

```json
{
  "name": "Kitchen Staff",
  "username": "kitchen01",
  "password": "securepassword123",
  "role": "staff"
}
```

`role` is optional and defaults to `staff`.

Success response (`201`):

```json
{
  "data": {
    "id": 2
  }
}
```

Validation:
- `name`: required, maximum 100 characters.
- `username`: required, maximum 50 characters.
- `password`: required, minimum 8 characters.
- `role`: `admin` or `staff`.

Passwords are stored using PHP `password_hash()`.

### 8.4 Update user

**PUT** or **PATCH** `?resource=users&id=2`

Request body:

```json
{
  "name": "Kitchen Manager",
  "username": "kitchen01",
  "password": "",
  "role": "staff"
}
```

The `name`, `username`, and `role` fields are required. An empty password leaves the existing password unchanged. A non-empty password must contain at least 8 characters.

Success response (`200`):

```json
{
  "data": {
    "id": 2
  }
}
```

The last administrator cannot be changed to a staff account.

### 8.5 Delete user

**DELETE** `?resource=users&id=2`

Success response (`200`):

```json
{
  "data": {
    "deleted": true
  }
}
```

Restrictions:
- An administrator cannot delete their own currently signed-in account.
- The last administrator cannot be deleted.

---

## 9. CSRF protection and browser integration

Obtain the CSRF token from the login response or `GET ?resource=auth`. Include it in the `X-CSRF-Token` header for protected state-changing requests.

Example JavaScript:

```javascript
const response = await fetch("/api/index.php?resource=categories", {
  method: "POST",
  credentials: "same-origin",
  headers: {
    "Content-Type": "application/json",
    "Accept": "application/json",
    "X-CSRF-Token": csrfToken
  },
  body: JSON.stringify({
    name: "Beverages"
  })
});

const result = await response.json();

if (!response.ok) {
  throw new Error(result.error?.message ?? "Request failed");
}
```

For cross-origin frontend deployments, configure the server's CORS policy and credentials deliberately. Do not use wildcard `Access-Control-Allow-Origin` with credentialed requests.

---

## 10. Response format and HTTP status codes

### Success

Successful responses use a `data` property:

```json
{
  "data": {
    "message": "Operation successful"
  }
}
```

### Error

Errors use an `error.message` property:

```json
{
  "error": {
    "message": "Invalid request."
  }
}
```

### Status codes

| HTTP status | Meaning |
|---|---|
| `200 OK` | Request completed successfully |
| `201 Created` | Resource created successfully |
| `400 Bad Request` | Invalid JSON or malformed request |
| `401 Unauthorized` | Authentication required or invalid login credentials |
| `403 Forbidden` | Permission denied or invalid/missing CSRF token |
| `404 Not Found` | Unknown resource or record not found |
| `405 Method Not Allowed` | Unsupported method for a recognized resource |
| `409 Conflict` | Duplicate unique value or conflicting operation |
| `422 Unprocessable Content` | Input validation or database constraint error |
| `500 Internal Server Error` | Unexpected server or database error |

---

## 11. Validation reference

| Field | Validation |
|---|---|
| Category `name` | Required string, max 100 characters |
| Menu item `name` | Required string, max 150 characters |
| Menu item `description` | Optional string, max 65,535 characters |
| Menu item `image_path` | Optional string, max 255 characters |
| Menu item `price` | Numeric, 0–99,999,999.99 |
| Menu item `category_id` | Existing positive integer or `null` |
| Menu item `is_available` | Boolean or `0`/`1`; defaults to `1` |
| Table number in customer order operations | Normalized to uppercase; numeric values 1–2 digits receive a `T` prefix and two-digit padding |
| Order number | `MG-` plus 16 hexadecimal characters |
| Order `items` | Array containing 1–50 entries |
| Order item `menu_item_id` | Positive integer |
| Order item `quantity` | Integer from 1 to 99; combined quantity per menu item max 99 |
| Order `notes` | Optional string, max 5,000 characters |
| User `name` | Required string, max 100 characters |
| User `username` | Required string, max 50 characters |
| User `password` | Minimum 8 characters when creating or changing |
| User `role` | `admin` or `staff` |

---

## 12. Authorization matrix

| Endpoint / operation | Customer | Staff | Admin |
|---|:---:|:---:|:---:|
| Check authentication | Yes | Yes | Yes |
| Log in | Yes | Yes | Yes |
| Log out | Signed-in user | Yes | Yes |
| View public menu | Yes | Yes | Yes |
| View categories | Yes | Yes | Yes |
| Manage categories | No | No | Yes |
| Manage menu items | No | No | Yes |
| View dining tables | Yes | Yes | Yes |
| Manage dining tables | No | No | Yes |
| Create customer order | Yes | Yes | Yes |
| View orders | No | Yes | Yes |
| Update order status | No | Yes | Yes |
| Cancel own-table pending order by order number | Yes | Yes | Yes |
| Delete orders | No | No | Yes |
| Manage users | No | No | Yes |

---

## 13. Security and implementation notes

The supplied implementation includes:
- Prepared MySQLi statements for parameterized database operations.
- Password hashing and verification.
- Session ID regeneration after login.
- HttpOnly session cookies and SameSite cookie policy.
- CSRF validation for protected administrative mutations.
- Role-based authorization.
- Input validation and structured error responses.
- Database transactions for order and order-item creation.
- No-store cache headers and `X-Content-Type-Options: nosniff`.

Before production deployment, consider the following improvements:

1. **Rate limiting:** Add limits for login attempts and public order creation.
2. **Order history privacy:** The current history endpoint relies on order numbers and table number, not a separate customer secret or authenticated customer identity. Consider an unguessable customer access token.
3. **Atomic cancellation:** Make the pending-status check and cancellation update atomic to avoid concurrent status changes.
4. **Order status transitions:** Enforce allowed transitions if the kitchen workflow requires them.
5. **CSRF for customer cancellation:** Add an appropriate request-verification mechanism for customer cancellation.
6. **HTTP method handling:** Explicitly return `405` for unsupported methods on each recognized resource.
7. **Database constraints:** Verify foreign-key behavior for deleting categories, menu items, tables, orders, and users.
8. **Production HTTPS:** Serve the API over HTTPS and verify secure session-cookie behavior behind any reverse proxy.
9. **Error logging:** Keep detailed exceptions in server logs and avoid returning internal database details to clients.

### Current scope limitation

The supplied PHP file does not implement WebSocket communication, robot movement commands, robot telemetry, or real-time notifications. These capabilities require a separate service or additional API functionality.

---

## 14. Quick endpoint reference

| Resource | Method | Query string | Access |
|---|---|---|---|
| Authentication | GET | `resource=auth` | Public |
| Login | POST | `resource=auth&action=login` | Public |
| Logout | POST | `resource=auth&action=logout` | Authenticated |
| Public menu | GET | `resource=menu` | Public |
| Categories | GET | `resource=categories` | Public |
| Categories | POST | `resource=categories` | Admin |
| Categories | PUT/PATCH/DELETE | `resource=categories&id={id}` | Admin |
| Menu items | GET | `resource=menu_items` or `resource=menu_items&id={id}` | Admin |
| Menu items | POST | `resource=menu_items` | Admin |
| Menu items | PUT/PATCH/DELETE | `resource=menu_items&id={id}` | Admin |
| Dining tables | GET | `resource=dining_tables` | Public |
| Dining tables | POST | `resource=dining_tables` | Admin |
| Dining tables | PUT/PATCH/DELETE | `resource=dining_tables&id={id}` | Admin |
| Orders | POST | `resource=orders` | Public |
| Orders | GET | `resource=orders` or `resource=orders&id={id}` | Admin/Staff |
| Orders | PUT/PATCH | `resource=orders&id={id}` | Admin/Staff |
| Orders | DELETE | `resource=orders&id={id}` | Admin |
| Customer history | GET | `resource=orders&action=history` | Public |
| Customer cancellation | POST | `resource=orders&action=cancel` | Public |
| Users | GET | `resource=users` or `resource=users&id={id}` | Admin |
| Users | POST | `resource=users` | Admin |
| Users | PUT/PATCH/DELETE | `resource=users&id={id}` | Admin |

---

**End of Mitho Ghar API Documentation**
