# Durable independent session lab

Optional SQLite storage for the existing original loopback session API. The default in-memory service is unchanged. No FIFA/FUT protocol or external service integration.

The SQLite transaction preserves lab session ID, subject and expiry across restart. Authentication remains independently granted by the lab: tokens are process-local, old tokens fail after restart, and database rows do not contain bearer tokens. Owner isolation, scope checks, expiry and capacity of 64 active sessions are enforced. Expiry uses UTC epoch seconds and assumes a reasonable local system clock. This is not a production credential or identity system.

Run:
`python3 lab/test_sqlite_sessions.py -v`

On 2027-01-01, 5/5 tests passed in an isolated temporary directory: successful restart with new identity token, role/owner isolation and deletion, expiry after restart, concurrent capacity (64 successes/16 rate-limited), and actual loopback HTTPS across a server restart preserving 401/404/200/204 statuses. No external services, real account credentials or title code used. No real client connection claimed.
