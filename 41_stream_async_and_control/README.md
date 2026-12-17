# Inline JSON, Custom Stream Async Solve & Run Control (26.51)

## Purpose

This sample demonstrates the 26.51 runtime-control and observability APIs in one
self-contained C program:

1. **Inline JSON configuration**: passes a JSON string directly via
   `xianzhikrylov_config_set(..., XIANZHIKRYLOV_CONFIG_JSON, ...)` with
   `"solver.precision": "auto"` and `"solver.max_wall_seconds": 30.0`.
2. **Custom GPU stream & async execution**: binds a caller-owned CUDA/HIP stream
   via `xianzhikrylov_set_stream()`, launches
   `XIANZHIKRYLOV_PHASE_SOLVE | XIANZHIKRYLOV_PHASE_ASYNC`, and waits via
   `XIANZHIKRYLOV_PHASE_WAIT`.
3. **Structured telemetry**: reads iterations, effective precision, per-phase
   timings, true residual, and per-RHS `xianzhikrylov_column_info_t` via
   `xianzhikrylov_get_solve_info()`.
4. **Progress & cancellation**: monitors residual checkpoints with
   `xianzhikrylov_set_progress_callback()` and demonstrates cooperative
   cancellation (`xianzhikrylov_request_cancel()` -> `XIANZHIKRYLOV_CANCELLED`).

## Build and Run

```bash
make LIBRARY_ROOT=/path/to/XianzhiKrylov
make run LIBRARY_ROOT=/path/to/XianzhiKrylov
```

See the [repository overview](../README.md), [product manual](../docs/XianzhiKrylov_Manual_26.51_EN.pdf), and [troubleshooting guide](../docs/TROUBLESHOOTING.md).
