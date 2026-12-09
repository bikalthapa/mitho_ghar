# Mitho Ghar --- WebSocket Guide for Beginners

This guide explains the `server.php` WebSocket server that connects the
Mitho Ghar website/database to the ESP32-S3 waiter robot.

You do **not** need to understand every line of PHP before using it.
Start with the basic idea, learn the message format, then follow the
setup steps.

------------------------------------------------------------------------

## 1. What does this WebSocket server do?

Think of the server as a messenger between two things:

-   **Mitho Ghar website + MySQL database:** stores customer orders.
-   **ESP32-S3 waiter robot:** connects to the server and receives
    orders.

The PHP WebSocket server keeps a connection open with the robot. When an
order becomes `ready` in the database, the server sends a message to the
connected robot.

### The basic flow

1.  A customer places an order on the website.
2.  The order is saved in MySQL with a status such as `pending`.
3.  Restaurant staff prepare the order and change its status to `ready`.
4.  The WebSocket server checks the database approximately once per
    second.
5.  If it finds a ready order, it sends an `order_ready` message to the
    connected robot.
6.  The robot reads the table number and starts its delivery routine.
7.  After the robot has actually delivered the order, it sends
    `mark_served`.
8.  The server changes the order status from `ready` to `served`.

**Important:** WebSocket communication is real-time, but this PHP
program still checks MySQL every second. The connection to the robot is
WebSocket; the database check is polling.

------------------------------------------------------------------------

## 2. Important terms

  -----------------------------------------------------------------------
  Term                                Beginner-friendly meaning
  ----------------------------------- -----------------------------------
  Server                              A program that waits for
                                      connections and handles requests.

  Client                              A device or program that connects
                                      to the server. Here, the ESP32 is
                                      the client.

  WebSocket                           A connection that stays open so
                                      both sides can send messages.

  JSON                                A text format used to structure
                                      messages and data.

  Token                               A secret password used to
                                      authenticate the robot.

  Database                            The place where orders and their
                                      statuses are stored.

  Polling                             Checking repeatedly whether
                                      something has changed.

  Event                               A message describing something that
                                      happened, such as `order_ready`.

  Action                              A command asking the server to do
                                      something, such as `get_ready`.
  -----------------------------------------------------------------------

------------------------------------------------------------------------

## 3. Files and requirements

Your project should have a structure similar to this:

``` text
your-project/
├── config/
│   └── database.php
└── api/
    └── server.php
```

The exact folder names can be different. The important detail is this
line in `server.php`:

``` php
require_once __DIR__ . '/../config/database.php';
```

It means PHP expects `database.php` one directory above the WebSocket
folder, inside `config`.

### Requirements

-   PHP CLI (command-line PHP).
-   PHP MySQLi extension.
-   MySQL database containing the `orders` and `dining_tables` tables.
-   A computer/server that can run the PHP process continuously.
-   Network access between the ESP32 and the computer/server.

This script is a command-line program. It is **not** a normal PHP page
that you open in a browser.

------------------------------------------------------------------------

## 4. Database expectations

The server uses a database connection function named `db()` from
`config/database.php`.

It expects the database to contain:

### `orders` table

The code uses these columns:

-   `id` --- unique order ID.
-   `order_number` --- order reference, expected to look like `MG-`
    followed by 16 hexadecimal characters.
-   `table_id` --- identifies the dining table.
-   `status` --- order status, including `ready` and `served`.
-   `created_at` --- used to order ready orders.

### `dining_tables` table

The code uses:

-   `id` --- unique table ID.
-   `table_number` --- readable table name, for example `T05`.

The relationship is:

``` text
orders.table_id  →  dining_tables.id
```

The server joins these tables to find the table number for each order.

**Check your actual database:** if your table or column names are
different, update the SQL queries in `server.php` to match them.

------------------------------------------------------------------------

## 5. Start the WebSocket server

Open a terminal in the directory containing `server.php`.

### Step 1 --- Check PHP CLI

Run:

``` bash
php -v
```

If the command is not found, PHP CLI is not available in your terminal's
PATH. On Windows with XAMPP, you can run PHP using its full path, for
example:

``` powershell
C:\xampp\php\php.exe -v
```

### Step 2 --- Set a secret token

The token is like a password shared by the server and your robot. The
code requires at least 16 characters.

Linux/macOS:

``` bash
export BOT_TOKEN="replace-this-with-a-long-random-secret"
```

Windows PowerShell:

``` powershell
$env:BOT_TOKEN = "replace-this-with-a-long-random-secret"
```

Use your own long, random secret. Do not publish it in GitHub,
screenshots, or public documentation.

### Step 3 --- Start the server

Linux/macOS:

``` bash
php server.php
```

Windows PowerShell with XAMPP:

``` powershell
C:\xampp\php\php.exe server.php
```

You should see a message similar to:

``` text
[2026-12-09 10:00:00] Listening on 0.0.0.0:8080
```

Keep this terminal open. Closing it stops the WebSocket server.

### Optional server settings

The script supports these environment variables:

  ------------------------------------------------------------------------
  Variable                                   Default Meaning
  --------------------- ---------------------------- ---------------------
  `BOT_TOKEN`                             No default Required secret
                                                     token; at least 16
                                                     characters.

  `BOT_WS_HOST`                            `0.0.0.0` Network interface on
                                                     which the server
                                                     listens.

  `BOT_WS_PORT`                               `8080` TCP port used by the
                                                     WebSocket server.
  ------------------------------------------------------------------------

Example for PowerShell:

``` powershell
$env:BOT_TOKEN = "your-long-secret-token"
$env:BOT_WS_HOST = "0.0.0.0"
$env:BOT_WS_PORT = "8080"
C:\xampp\php\php.exe server.php
```

`0.0.0.0` means the server listens on all available network interfaces.
It is not the address the ESP32 should connect to. The ESP32 needs the
computer/server's reachable IP address.

------------------------------------------------------------------------

## 6. How the ESP32 connects

The connection format used by this server is:

``` text
ws://SERVER_IP:8080/?token=YOUR_SECRET_TOKEN
```

For example, if the computer running PHP has the local IP
`192.168.1.20`:

``` text
ws://192.168.1.20:8080/?token=your-long-secret-token
```

Replace both the IP address and token with your actual values.

### Find the server computer's local IP

On Windows, run:

``` powershell
ipconfig
```

Look for the IPv4 address of the network adapter connected to the same
network as the ESP32.

### Network checklist

-   The ESP32 and server computer must be able to reach each other.
-   Allow incoming TCP connections on port `8080` in the computer's
    firewall.
-   Make sure the router does not isolate Wi-Fi clients from each other.
-   Use the computer's LAN IP, not `0.0.0.0` and not `localhost`.

If the ESP32 is connected to a different network, a local IP such as
`192.168.1.20` will usually not be reachable. You would need a properly
secured public server or network tunnel.

------------------------------------------------------------------------

## 7. How messages work

Messages are JSON text. The ESP32 sends **actions** to ask the server to
do something. The server sends **events** to report a result or notify
the robot.

### A. Robot asks for ready orders

Robot sends:

``` json
{
  "action": "get_ready",
  "request_id": "req-001"
}
```

Server replies:

``` json
{
  "event": "ready_orders",
  "orders": [
    {
      "order_id": 12,
      "order_number": "MG-0123456789ABCDEF",
      "table_number": "T05"
    }
  ],
  "request_id": "req-001"
}
```

`request_id` is optional. If you include it, the server echoes it in the
reply so your robot can match a response to a request.

If there are no ready orders, the `orders` array will be empty:

``` json
{
  "event": "ready_orders",
  "orders": []
}
```

### B. Server announces a newly ready order

When the database contains a ready order that has not yet been announced
to that connection, the server sends:

``` json
{
  "event": "order_ready",
  "order_id": 12,
  "order_number": "MG-0123456789ABCDEF",
  "table_number": "T05"
}
```

The robot should read `table_number` and use its own table-navigation
logic to travel to that table.

The robot does not need to send `get_ready` every second to receive
these announcements. The server sends them automatically while the
WebSocket connection is open.

### C. Robot reports that an order was delivered

After the robot has completed delivery, it sends:

``` json
{
  "action": "mark_served",
  "order_id": 12,
  "request_id": "req-002"
}
```

Server success reply:

``` json
{
  "event": "served",
  "ok": true,
  "order_id": 12,
  "table_number": "T05",
  "request_id": "req-002"
}
```

If the order cannot be marked served, the server may reply:

``` json
{
  "event": "served",
  "ok": false,
  "order_id": 12,
  "message": "Order is 'pending', only 'ready' orders can be marked served."
}
```

The server only changes an order from `ready` to `served`. It does not
change an order that is still `pending`, already `served`, or in another
status.

You can also identify an order using `order_number`:

``` json
{
  "action": "mark_served",
  "order_number": "MG-0123456789ABCDEF"
}
```

Use either `order_id` or `order_number`.

**Robot rule:** send `mark_served` only after delivery is complete. Do
not send it just because the robot received the order or started moving.

### D. Ping and pong

Robot sends:

``` json
{
  "action": "ping"
}
```

Server replies:

``` json
{
  "event": "pong"
}
```

This is an application-level test message. The server also sends
WebSocket protocol-level ping frames periodically to check the
connection.

### E. Error response

If the robot sends an invalid action or malformed message, the server
can reply with:

``` json
{
  "event": "error",
  "message": "Unknown action."
}
```

The message must be valid JSON and include a string `action` field.

------------------------------------------------------------------------


## 8. WebSocket endpoint and Postman testing

This section is important when testing the server before connecting the ESP32.

### 8.1 What is the endpoint?

Your current PHP code exposes **one WebSocket connection endpoint**:

```text
ws://SERVER_IP:8080/
```

For example, if PHP is running on your computer and its LAN IP is `192.168.1.20`:

```text
ws://192.168.1.20:8080/
```

The server authenticates the client using a token. You can provide the token in either of these ways.

**Option A — token in the URL (the format used in the code comments):**

```text
ws://192.168.1.20:8080/?token=YOUR_LONG_SECRET_TOKEN
```

**Option B — token in a request header:**

```text
URL: ws://192.168.1.20:8080/
Header:
X-Bot-Token: YOUR_LONG_SECRET_TOKEN
```

The PHP code checks `X-Bot-Token` first. If that header is not provided, it checks the `token` query parameter.

Replace the example IP and token with your actual values. Do not share your real token or commit it to a public Git repository.

**Important distinction:** this server does not currently provide REST/HTTP endpoints such as `GET /api/orders` or `POST /api/served`. It provides one WebSocket endpoint. `get_ready`, `mark_served`, and `ping` are **JSON actions sent through that open WebSocket connection**, not separate URLs.

The code currently accepts a WebSocket handshake on a GET request and does not restrict the URL path to `/`. Use `/` as the documented/canonical path.

### 8.2 Prepare Postman

1. Start `server.php` in your terminal and leave it running.
2. Open Postman.
3. Create a new **WebSocket** request (not a normal HTTP request).
4. Enter the WebSocket URL, for example:

   ```text
   ws://192.168.1.20:8080/?token=YOUR_LONG_SECRET_TOKEN
   ```

5. Click **Connect**.
6. A successful connection should show as connected in Postman. Your PHP terminal should print something similar to:

   ```text
   [2026-12-09 10:00:00] Bot connected: 192.168.1.25:54321
   ```

7. Use the message composer to send the JSON examples below. Select/send them as text if Postman asks for a message type.

If you use the header method instead, keep the URL as `ws://192.168.1.20:8080/`, open the request's **Headers** section, and add `X-Bot-Token` with your secret as its value before connecting.

If Postman and PHP are running on the same computer, you can test with:

```text
ws://127.0.0.1:8080/?token=YOUR_LONG_SECRET_TOKEN
```

For an ESP32 on Wi-Fi, use the computer's LAN IP instead of `127.0.0.1`.

### 8.3 Test 1 — connection and automatic order notification

After Postman connects, the server immediately checks for existing ready orders and sends an `order_ready` event for each ready order it finds (up to the query limit).

Example message you may receive automatically:

```json
{
  "event": "order_ready",
  "order_id": 12,
  "order_number": "MG-0123456789ABCDEF",
  "table_number": "T05"
}
```

You do not need to send a message to trigger this initial check.

To test a newly ready order:

1. Keep Postman connected.
2. In your database/admin dashboard, change a test order's status to exactly `ready`.
3. Wait for the next database check (normally about one second).
4. Look for an `order_ready` message in Postman's received messages.

The order must match the database query and join described in the database section of this guide.

### 8.4 Test 2 — request all ready orders

Send this message from Postman:

```json
{
  "action": "get_ready",
  "request_id": "postman-get-ready-001"
}
```

Expected response shape:

```json
{
  "event": "ready_orders",
  "orders": [
    {
      "order_id": 12,
      "order_number": "MG-0123456789ABCDEF",
      "table_number": "T05"
    }
  ],
  "request_id": "postman-get-ready-001"
}
```

Your actual order values will be different. If there are no ready orders, the expected response is:

```json
{
  "event": "ready_orders",
  "orders": [],
  "request_id": "postman-get-ready-001"
}
```

This action only reads the database. It does not change order statuses.

### 8.5 Test 3 — ping the server

Send:

```json
{
  "action": "ping",
  "request_id": "postman-ping-001"
}
```

Expected response:

```json
{
  "event": "pong",
  "request_id": "postman-ping-001"
}
```

This confirms that Postman can send an application message and receive a reply.

### 8.6 Test 4 — mark a test order as served

**Warning: this test changes your database.** It changes the selected order's status from `ready` to `served`. Use a test order, not a real customer order.

First, use `get_ready` to find a ready order's numeric `order_id`. Then send:

```json
{
  "action": "mark_served",
  "order_id": 12,
  "request_id": "postman-served-001"
}
```

Replace `12` with the actual test order ID.

Expected success response:

```json
{
  "event": "served",
  "ok": true,
  "order_id": 12,
  "table_number": "T05",
  "request_id": "postman-served-001"
}
```

Then check the order in your database/admin dashboard. Its status should now be `served`.

You can also use the order reference instead of the numeric ID:

```json
{
  "action": "mark_served",
  "order_number": "MG-0123456789ABCDEF",
  "request_id": "postman-served-002"
}
```

Use either `order_id` or `order_number` in one request.

If the order does not exist, the server returns `ok: false` with `Order not found.` If the order exists but is not currently `ready`, it returns `ok: false` and explains that only ready orders can be marked served.

### 8.7 Test 5 — invalid action

Send:

```json
{
  "action": "something_invalid",
  "request_id": "postman-invalid-001"
}
```

Expected response:

```json
{
  "event": "error",
  "message": "Unknown action.",
  "request_id": "postman-invalid-001"
}
```

This verifies that the server rejects actions it does not support.

### 8.8 Test 6 — invalid JSON message

Send this text (it is intentionally not valid JSON):

```text
this is not json
```

Expected response:

```json
{
  "event": "error",
  "message": "Message must be JSON with an \"action\" field."
}
```

### 8.9 Test 7 — wrong token

1. Disconnect the current Postman connection.
2. Change the token in the URL to an incorrect value, or set an incorrect `X-Bot-Token` header.
3. Try to connect again.

Expected result:

- Postman should fail to establish the WebSocket connection (the server responds with `401 Unauthorized`).
- The PHP terminal should log a rejected connection due to a bad token.

After this test, restore the correct token.

### 8.10 Suggested Postman test order

| Test | What to do | Changes the database? |
|---|---|---|
| Connect | Connect with the correct URL and token. | No |
| Automatic notification | Set a test order to `ready` and watch for `order_ready`. | The status change is made by your test/admin action. |
| `get_ready` | Send the action and inspect the list. | No |
| `ping` | Send the action and check for `pong`. | No |
| Invalid action | Send an unsupported action. | No |
| Invalid JSON | Send plain text that is not JSON. | No |
| `mark_served` | Mark a ready test order served. | **Yes** |
| Wrong token | Reconnect with an incorrect token. | No |

### 8.11 What a successful end-to-end test looks like

A basic successful test should follow this sequence:

1. Postman connects to the WebSocket endpoint.
2. The PHP terminal logs `Bot connected`.
3. Postman receives `order_ready` after a test order becomes ready.
4. Postman sends `get_ready` and receives `ready_orders`.
5. Postman sends `ping` and receives `pong`.
6. Postman sends `mark_served` for a ready test order.
7. Postman receives `served` with `ok: true`.
8. The database shows that order's status as `served`.

If these steps work in Postman, the server-side WebSocket flow is behaving as expected. You can then implement the same connection URL and JSON message formats in the ESP32 firmware.

---

## 9. All supported actions and events

### Actions --- ESP32 to server

  -----------------------------------------------------------------------
  Action                  Purpose                 Important fields
  ----------------------- ----------------------- -----------------------
  `get_ready`             Request the current     Optional `request_id`
                          ready-order list.       

  `mark_served`           Mark a ready order as   `order_id` or
                          served.                 `order_number`

  `ping`                  Test the                Optional `request_id`
                          application-level       
                          connection.             
  -----------------------------------------------------------------------

### Events --- server to ESP32

  Event            Meaning
  ---------------- ---------------------------------------------------
  `order_ready`    A ready order is being announced.
  `ready_orders`   Response containing the ready-order list.
  `served`         Result of the `mark_served` action.
  `pong`           Reply to the `ping` action.
  `error`          Something went wrong with the message or request.

------------------------------------------------------------------------

## 10. What happens when the robot disconnects?

When the robot reconnects and successfully authenticates:

1.  The server accepts the WebSocket connection.
2.  It checks the database for ready orders.
3.  It sends the currently ready orders to the newly connected robot.
4.  It continues checking the database approximately once per second.

This is useful if the robot temporarily loses Wi-Fi. However, it is not
a complete delivery queue system. See the limitations in the next
section.

------------------------------------------------------------------------

## 11. Important limitations to understand

This is a useful starting point for a college project, but there are
some important design limitations.

### 1. More than one robot can receive the same order

The current server announces ready orders to every authenticated
connected client. It does not reserve an order for one robot.

If you connect two robots, both may receive the same order and attempt
delivery.

**For one robot:** this may be acceptable during initial testing.

**For multiple robots:** add an order-claiming mechanism, such as
`assigned_robot_id` and an atomic claim operation.

### 2. Reconnection can announce an order again

The server remembers announced order IDs only in memory for each
connection. If the robot disconnects and reconnects while an order is
still `ready`, the server can announce it again.

The robot should handle duplicate messages safely. For example, it
should not add the same `order_id` to its delivery queue twice.

### 3. The server does not know whether delivery physically succeeded

The server trusts the robot's `mark_served` action. It does not use a
sensor or camera to verify that the food was handed over.

Only send that action after your robot's delivery-complete condition is
met.

### 4. The database is polled once per second

`POLL_INTERVAL = 1.0` means the server checks MySQL approximately every
second. The notification delay can therefore be around one second or
more, depending on server load and network conditions.

### 5. This code uses plain `ws://`

`ws://` is not encrypted. The token is sent in the connection URL, so it
can be exposed through logs or network observation.

For a real deployment over the internet, use encrypted WebSockets
(`wss://`) through a properly configured TLS reverse proxy or a
WebSocket server that supports TLS. Avoid exposing this plain connection
directly to an untrusted network.

### 6. This is a basic custom WebSocket implementation

The file implements the WebSocket handshake and frame handling itself. A
production system should use a well-tested WebSocket library and a more
robust event loop, especially if you expect many clients or unreliable
networks.

------------------------------------------------------------------------

## 12. Understanding the important constants

Near the top of the PHP file:

``` php
const POLL_INTERVAL = 1.0;
const PING_INTERVAL = 20;
const IDLE_TIMEOUT  = 60;
const MAX_FRAME     = 65536;
const MAX_HEADERS   = 8192;
```

  -----------------------------------------------------------------------
  Constant                            Meaning
  ----------------------------------- -----------------------------------
  `POLL_INTERVAL`                     How often the server checks MySQL
                                      for ready orders.

  `PING_INTERVAL`                     How often the server sends a
                                      WebSocket ping frame.

  `IDLE_TIMEOUT`                      How long a client can go without
                                      sending data before it is
                                      disconnected.

  `MAX_FRAME`                         Maximum accepted incoming
                                      message/frame size in bytes.

  `MAX_HEADERS`                       Maximum size allowed for the
                                      initial HTTP handshake headers.
  -----------------------------------------------------------------------

Do not change these values until you understand why you need to change
them.

------------------------------------------------------------------------

## 13. Understanding the server's main parts

You do not need to memorize the PHP code. Use this map when you need to
find something.

  -----------------------------------------------------------------------
  PHP method                          What it does
  ----------------------------------- -----------------------------------
  `__construct()`                     Opens the TCP listening socket.

  `run()`                             Main loop: accepts clients, reads
                                      data, polls orders, and performs
                                      cleanup.

  `process()`                         Decides whether to perform the
                                      handshake or read WebSocket frames.

  `handshake()`                       Authenticates the token and
                                      establishes the WebSocket
                                      connection.

  `readFrames()`                      Reads and decodes messages sent by
                                      the ESP32.

  `handleMessage()`                   Finds the requested action and
                                      calls the correct handler.

  `markServed()`                      Changes a ready order to served.

  `db()`                              Gets the MySQL database connection.

  `fetchReadyOrders()`                Reads ready orders from MySQL.

  `pollReadyOrders()`                 Sends newly ready orders to
                                      connected robots.

  `housekeeping()`                    Disconnects idle clients and sends
                                      periodic ping frames.

  `sendJson()`                        Converts PHP data to JSON and sends
                                      it to a client.

  `frame()`                           Builds a WebSocket frame.

  `rawWrite()`                        Writes bytes to a client socket.

  `drop()`                            Closes and removes a client
                                      connection.

  `log()`                             Prints a timestamped message in the
                                      terminal.
  -----------------------------------------------------------------------

------------------------------------------------------------------------

## 14. Beginner testing checklist

Test the system in this order:

-   [ ] Confirm `php -v` works in the terminal.
-   [ ] Confirm `config/database.php` provides a working `db()`
    function.
-   [ ] Confirm the `orders` and `dining_tables` tables and columns
    match the SQL in the server.
-   [ ] Set `BOT_TOKEN` to a secret of at least 16 characters.
-   [ ] Start `server.php` and confirm it says it is listening.
-   [ ] Allow TCP port `8080` through the computer firewall.
-   [ ] Connect the ESP32 to the correct server IP and port.
-   [ ] Confirm the server terminal prints `Bot connected`.
-   [ ] Create or update a test order so its status becomes `ready`.
-   [ ] Confirm the ESP32 receives `order_ready` with the correct table
    number.
-   [ ] Test `get_ready` and confirm the response contains an `orders`
    array.
-   [ ] After a test delivery, send `mark_served`.
-   [ ] Confirm the order's database status becomes `served`.
-   [ ] Disconnect and reconnect the ESP32; confirm it receives any
    orders that are still ready.

For the first test, use a test order and keep the robot's motors
disabled. Verify the messages before allowing autonomous movement.

------------------------------------------------------------------------

## 15. Example ESP32-side logic

This is pseudocode, not a complete Arduino program. It shows the order
of operations:

``` cpp
// When WebSocket connects:
sendWebSocketMessage("{\"action\":\"get_ready\"}");

// Whenever a WebSocket message arrives:
parse the JSON message;

if (event == "order_ready") {
    read order_id;
    read table_number;

    if (this order is not already queued) {
        add the order to the robot's queue;
    }
}

if (event == "ready_orders") {
    read the orders array;
    add orders that are not already queued;
}

if (event == "served") {
    check the "ok" value;
    if (ok is true) {
        remove the completed order from the local queue;
    }
}

// After the robot has physically completed delivery:
send a JSON message containing:
// action = "mark_served"
// order_id = the delivered order's ID
```

The exact Arduino code depends on the WebSocket library you choose. The
important point is to parse the JSON `event` field and handle each event
separately.

------------------------------------------------------------------------

## 16. Quick troubleshooting

  -----------------------------------------------------------------------
  Problem                             Things to check
  ----------------------------------- -----------------------------------
  `Set a BOT_TOKEN...`                Set the `BOT_TOKEN` environment
                                      variable before starting PHP.

  `Cannot listen on ...`              The port may already be in use, or
                                      PHP may not have permission to bind
                                      to it.

  ESP32 cannot connect                Check server IP, port, Wi-Fi
                                      network, firewall, and router
                                      client isolation.

  `Rejected connection (bad token)`   The ESP32 token must exactly match
                                      the server token.

  Connected but no orders arrive      Check that the database status is
                                      exactly `ready` and that the SQL
                                      table/column names are correct.

  `Server error.`                     Check the PHP terminal output for
                                      the underlying database or PHP
                                      error.

  Order is not marked served          Confirm the order exists and its
                                      current status is `ready`.

  Order is delivered twice            Check for duplicate messages and
                                      ensure the ESP32 queue rejects
                                      duplicate `order_id` values.

  Connection drops after a while      Check Wi-Fi stability and whether
                                      the client responds to WebSocket
                                      ping frames.
  -----------------------------------------------------------------------

------------------------------------------------------------------------

## 17. Recommended next improvements

Before using the robot in a real restaurant, consider adding:

1.  **Robot identity:** give each robot a unique ID.
2.  **Order assignment:** atomically assign an order to one robot so
    multiple robots cannot take the same order.
3.  **Delivery states:** use clear states such as `pending`,
    `preparing`, `ready`, `assigned`, `delivering`, `served`, and
    `failed` if they fit your workflow.
4.  **Acknowledgements:** let the robot acknowledge that it accepted an
    order, separately from confirming delivery.
5.  **Reconnect handling:** reconnect automatically with a delay and
    prevent duplicate queue entries.
6.  **Secure transport:** use `wss://` with TLS for connections outside
    a trusted local test network.
7.  **Logs:** record order assignment, robot arrival, delivery
    completion, and failures.

Do not add all these features at once. First make one robot connect,
receive one ready order, and successfully report one completed delivery.

------------------------------------------------------------------------

## 18. Final summary

Remember these four points:

-   **WebSocket connects the robot to the PHP server and keeps the
    connection open.**
-   **The PHP server checks MySQL every second for orders with status
    `ready`.**
-   **The server sends `order_ready` to the robot when it finds a ready
    order.**
-   **The robot sends `mark_served` only after it completes delivery.**

That is the complete basic communication cycle for your Mitho Ghar
waiter robot.
