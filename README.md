# log_svc

Centralized Event Logging Service for **rz-gallery**.

## Architecture

### Bounded Context
The `log_svc` acts as the persistent storage for system-wide events and audit trails. Its boundaries include the ingestion of log data via HTTP and its long-term storage in PostgreSQL. It provides a historical record of system behavior (starts, stops, errors, audits).

### Interfaces
| Interface | Type | Description |
|-----------|------|-------------|
| `POST /api/v1/logs` | HTTP | Ingests a new log event (level, message, context, time). |
| `GET /health` | HTTP | Readiness and liveness check. |
| Database | SQL | PostgreSQL connection for log persistence. |

### Component Diagram
```mermaid
graph TD
    Services[Other Backend Services] -- HTTP POST /api/v1/logs --> LogSvc[Logging Service]
    LogSvc -- INSERT --> DB[(PostgreSQL)]
    DB -- Audit Trail --> Admin[System Administrator]
```

## Data Schema
Logs are stored in the `public.log_events` table with automatic timestamping and an optional JSON `context` field for structured metadata.

## Build
```bash
cmake -S . -B build
cmake --build build
```
