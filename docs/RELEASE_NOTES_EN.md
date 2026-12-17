# XianzhiKrylov 26.51 Release Notes

NVIDIA GPU / Hygon DCU

## New features

- **User-defined external preconditioners**: added `xianzhikrylov_set_preconditioner` so FGMRES and FCG (as well as BiCGStab, GMRES, CG, and GCR via object form `{"type": "external", "slot": 0}`) can invoke custom preconditioners such as reservoir CPR or external AMG, and added JSON-configured field-split (`field_split`) and nested inner-outer (`krylov`) preconditioner composition.
- **Simplified configuration and matrix input**: support passing inline JSON configuration strings directly (`XIANZHIKRYLOV_CONFIG_JSON`); support 32-bit `int` row and column indices for BSR matrices with automatic diagonal block discovery and caching during structure analysis when `diagonal_positions` is omitted; added `xianzhikrylov_matrix_sort_rows` to sort column indices in each CSR or BSR row before solving.
- **New native BSR2/3/4/5 routes**: BiCGStab and restarted GMRES with block ILU(0) or block Jacobi; CG with block IC(0), block Jacobi, or point Jacobi; and FCG with block Jacobi or external preconditioners.
- **Stream binding, asynchronous execution, and runtime control**: bind a caller-owned CUDA/HIP stream via `xianzhikrylov_set_stream` and launch asynchronous execution in `xianzhikrylov_execute`; configure per-solve wall-clock timeout via `"solver.max_wall_seconds"`; cancel an in-flight solve from another thread via `xianzhikrylov_request_cancel`; observe residual progress during iteration via `xianzhikrylov_set_progress_callback`; and query iteration counts and per-phase timings via `xianzhikrylov_get_solve_info`.
- **Single-precision and mixed-precision modes**: selectable via `"solver.precision"` in JSON. On NVIDIA GPUs: `"auto"` (automatic mixed-precision preconditioner selection), `"precond_float"` (single-precision preconditioner with automatic FP64 fallback), and `"float"` (full single-precision solve). On Hygon DCUs: `"float"` (full single-precision solve) and BSR `"precond_float"` (single-precision preconditioner).

## Performance improvements

- Improved numeric preparation and solve performance for CSR with ILU(0) and BSR3/BSR4 with block ILU(0), while reducing GPU memory footprint.
- Optimized solve performance for CG, BiCGStab, GMRES, and FGMRES.
- Improved solve performance for batched real and complex multi-RHS systems and solves using external preconditioners.
