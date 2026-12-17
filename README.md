# XianzhiKrylov Samples

## Overview

XianzhiKrylov solves sparse linear systems with GPU Krylov methods. Packages
from different GPU vendors (NVIDIA CUDA, Hygon DCU HIP, and others) use the
same C API. This repository provides independent C11 samples that build with
plain `gcc` and GNU Make — no `nvcc` or `hipcc` is required.

You can download library packages and licenses from
<https://store.solved-tech.com/>.

## Recommended Starting Templates (Common Use Cases)

If you are integrating XianzhiKrylov 26.51 into your application, start by
copying one of these templates:

| Scenario | Recommended Sample | Key APIs / JSON Features |
| --- | --- | --- |
| General nonsymmetric CSR solve | [17_fgmres_ilu0](17_fgmres_ilu0/README.md) | `FGMRES` + `ILU(0)`, host CSR `int32` |
| External preconditioner (**LinglongAMG** / **CPR**) | [38_external_preconditioner](38_external_preconditioner/README.md) | `xianzhikrylov_set_preconditioner()`, `{"type": "external", "slot": 0}` (`BiCGStab` / `FGMRES`), optional `-DUSE_LINGLONGAMG` |
| **BSR3** (32-bit `int`, auto diagonal) & standalone PC apply | [39_standalone_preconditioner_apply](39_standalone_preconditioner_apply/README.md) | `BSR3` `INDEX_I32` without `diagonal_positions`, `PHASE_APPLY_PRECONDITIONER` |
| GPU device-resident arrays & unsorted CSR rows | [40_device_sort_and_zero_copy](40_device_sort_and_zero_copy/README.md) | `XIANZHIKRYLOV_DEVICE` zero-copy solve, GPU `xianzhikrylov_matrix_sort_rows()` |
| Inline JSON, custom stream async, progress/cancel & telemetry | [41_stream_async_and_control](41_stream_async_and_control/README.md) | `XIANZHIKRYLOV_CONFIG_JSON`, `set_stream`, `PHASE_ASYNC`/`PHASE_WAIT`, `get_solve_info`, `request_cancel` |
| Coupled multi-physics `field_split` & single precision | [42_field_split_and_precision](42_field_split_and_precision/README.md) | `field_split`, `xianzhikrylov_set_field_map()`, `"solver.precision": "float"` |
| Multiple RHS & factor reuse | [36_multiple_rhs_reuse](36_multiple_rhs_reuse/README.md) | `xianzhikrylov_multiple_vector_create()`, staged `SOLVE` reuse |
| Staged RHS / coefficient / sparsity updates | [37_cg_jacobi_staged](37_cg_jacobi_staged/README.md) | `ANALYSIS` -> `NUMERIC_PREPARE` -> `SOLVE` update rules |

## Quick Start

### Requirements

- a downloaded XianzhiKrylov package and its license;
- a Linux machine supported by the selected package;
- the GPU and the toolkit/runtime required by the selected package;
- a C compiler (`gcc`) and GNU Make.

Check the system C library before choosing a package:

```bash
getconf GNU_LIBC_VERSION
```

The package name states its minimum glibc version. Packages with a `compat/`
directory also include a compatible C runtime, which `make run` uses
automatically when the host glibc is older than the library requirement.

### Library Package and License

Download a package and license from <https://store.solved-tech.com/>. Extract
the package into `libraries/` (or point `LIBRARY_ROOT` to an existing
extracted directory):

```text
libraries/
└── <package-name>/
    ├── include/
    ├── lib/
    └── ...
```

With XianzhiKrylov 26.51, place your downloaded `.key` license in one of these
locations:

- `~/.solved-tech/xianzhikrylov/*.key` (recommended per-user installation, keep the downloaded filename);
- `/etc/solved-tech/xianzhikrylov/*.key` (system-wide installation by administrator);
- `license.key` or `licenses/*.key` in the extracted SDK root (compatibility).

Per-user installation example:

```bash
install -d -m 700 "$HOME/.solved-tech/xianzhikrylov"
install -m 600 YOUR_LICENSE.key "$HOME/.solved-tech/xianzhikrylov/YOUR_LICENSE.key"
```

### Build and Run

```bash
cd xianzhikrylov-samples
make -C 17_fgmres_ilu0
make -C 17_fgmres_ilu0 run
```

If the package is extracted outside `libraries/`:

```bash
make -C 38_external_preconditioner LIBRARY_ROOT=/path/to/XianzhiKrylov
make -C 38_external_preconditioner run LIBRARY_ROOT=/path/to/XianzhiKrylov
```

Build or clean every sample from the repository root:

```bash
make
make clean
```

## JSON Configuration

New configurations use `schema_version: 2`: select `solver.method`,
`solver.preconditioner`, and optional fields such as `solver.level`,
`solver.precision` (`double`, `auto`, `precond_float`, `float`),
`solver.max_wall_seconds`, and `solver.verify_true_residual`. Existing
`schema_version: 1` files remain compatible.

- **ILU(0) Levels**: `L0` favors preconditioner accuracy, `L1`/`L2` favor GPU
  parallel speed. For CSR (`fgmres`, `gmres`, `bicgstab`, `gcr`) and BSR2/3/4/5
  with `ilu0`, omitting `solver.level` defaults to `L2` (CSR `bicg` supports
  `L0` only).
- **Default tolerance**: omitting `solver.relative_tolerance` defaults to `1e-6`.
- **External & composed preconditioners**: use
  `"preconditioner": {"type": "external", "slot": 0}` for external callbacks
  registered via `xianzhikrylov_set_preconditioner()`,
  `"type": "field_split"` for coupled physical fields, or `"type": "krylov"`
  for nested inner-outer preconditioning.

### Converting JSON configurations for CUDA 26.44 or 26.45

The older CUDA 26.44 and 26.45 SDKs read JSON v1. Convert a supported FP64 v2
configuration with Python 3:

```bash
python3 tools/convert_json_v2_to_v1.py 26_bsr4_fgmres_ilu0/config.json \
  --target 26.44 -o bsr4-v1.json
make -C 26_bsr4_fgmres_ilu0 run CONFIG_FILE=../bsr4-v1.json \
  LIBRARY_ROOT=/path/to/extracted-26.44-package
```

## Repository Layout

```text
xianzhikrylov-samples/
├── README.md
├── Makefile                             # Build or clean every sample
├── common.mk                            # Shared build, link, run, and clean rules
│
├── common/
│   └── sample_common.h                  # Shared I/O, verification, and C11 GPU runtime helpers
│
├── libraries/
│   └── README.md                        # Library package and license placement
│
├── matrices/
│   ├── README.md                        # Matrix file descriptions
│   ├── PATTERN_FORMAT.md                # Sparse pattern format
│   └── *.csrpat
│
├── docs/
│   ├── XianzhiKrylov_Manual_26.51_CN.pdf # Chinese user manual (26.51)
│   ├── XianzhiKrylov_Manual_26.51_EN.pdf # English user manual (26.51)
│   ├── RELEASE_NOTES_CN.md              # Chinese release notes (26.51)
│   ├── RELEASE_NOTES_EN.md              # English release notes (26.51)
│   └── TROUBLESHOOTING.md               # Common build and runtime problems
│
├── 01_cg/ .. 37_cg_jacobi_staged/       # Classic format, method, precision, multi-RHS & staged samples
└── 38_external_preconditioner/ .. 42_field_split_and_precision/
                                         # 26.51 integration templates
```

## Complete Samples List

| Sample name | Method / Feature | Matrix format | Precision |
| --- | --- | --- | --- |
| [01_cg](01_cg/README.md) | cg | CSR | FP64 |
| [02_bicg](02_bicg/README.md) | bicg | CSR | FP64 |
| [03_bicgstab](03_bicgstab/README.md) | bicgstab | CSR | FP64 |
| [04_gmres](04_gmres/README.md) | gmres | CSR | FP64 |
| [05_fgmres](05_fgmres/README.md) | fgmres | CSR | FP64 |
| [06_gcr](06_gcr/README.md) | gcr | CSR | FP64 |
| [07_pcg_jacobi](07_pcg_jacobi/README.md) | pcg / jacobi | CSR | FP64 |
| [08_fcg_jacobi](08_fcg_jacobi/README.md) | fcg / jacobi | CSR | FP64 |
| [09_bicg_jacobi](09_bicg_jacobi/README.md) | bicg / jacobi | CSR | FP64 |
| [10_bicgstab_jacobi](10_bicgstab_jacobi/README.md) | bicgstab / jacobi | CSR | FP64 |
| [11_gmres_jacobi](11_gmres_jacobi/README.md) | gmres / jacobi | CSR | FP64 |
| [12_fgmres_jacobi](12_fgmres_jacobi/README.md) | fgmres / jacobi | CSR | FP64 |
| [13_gcr_jacobi](13_gcr_jacobi/README.md) | gcr / jacobi | CSR | FP64 |
| [14_bicg_ilu0](14_bicg_ilu0/README.md) | bicg / ilu0 | CSR | FP64 |
| [15_bicgstab_ilu0](15_bicgstab_ilu0/README.md) | bicgstab / ilu0 | CSR | FP64 |
| [16_gmres_ilu0](16_gmres_ilu0/README.md) | gmres / ilu0 | CSR | FP64 |
| [17_fgmres_ilu0](17_fgmres_ilu0/README.md) | fgmres / ilu0 | CSR | FP64 |
| [18_gcr_ilu0](18_gcr_ilu0/README.md) | gcr / ilu0 | CSR | FP64 |
| [19_pcg_ic0](19_pcg_ic0/README.md) | pcg / ic0 | CSR | FP64 |
| [20_fcg_ic0](20_fcg_ic0/README.md) | fcg / ic0 | CSR | FP64 |
| [21_gmres_ic0](21_gmres_ic0/README.md) | gmres / ic0 | CSR | FP64 |
| [22_fgmres_ic0](22_fgmres_ic0/README.md) | fgmres / ic0 | CSR | FP64 |
| [23_bicgstab_ic0](23_bicgstab_ic0/README.md) | bicgstab / ic0 | CSR | FP64 |
| [24_bicg_ic0](24_bicg_ic0/README.md) | bicg / ic0 | CSR | FP64 |
| [25_gcr_ic0](25_gcr_ic0/README.md) | gcr / ic0 | CSR | FP64 |
| [26_bsr4_fgmres_ilu0](26_bsr4_fgmres_ilu0/README.md) | fgmres / ilu0 | BSR4 | FP64 |
| [27_bsr4_fgmres_jacobi](27_bsr4_fgmres_jacobi/README.md) | fgmres / block_jacobi | BSR4 | FP64 |
| [28_bsr4_fgmres_dilu](28_bsr4_fgmres_dilu/README.md) | fgmres / multicolor_block_dilu | BSR4 | FP64 |
| [29_msr_bicgstab_jacobi](29_msr_bicgstab_jacobi/README.md) | bicgstab / jacobi | MSR | FP64 |
| [30_ldu_pcg_dic](30_ldu_pcg_dic/README.md) | pcg / dic | LDU | FP64 |
| [31_ldu_bicgstab_dilu](31_ldu_bicgstab_dilu/README.md) | bicgstab / dilu | LDU | FP64 |
| [32_complex_fgmres](32_complex_fgmres/README.md) | fgmres | CSR | complex FP64* |
| [33_float_fgmres_jacobi](33_float_fgmres_jacobi/README.md) | fgmres / jacobi | CSR | FP32* |
| [34_float_complex_fgmres](34_float_complex_fgmres/README.md) | fgmres | CSR | complex FP32* |
| [35_dd_fgmres](35_dd_fgmres/README.md) | fgmres | CSR | Double-Double* |
| [36_multiple_rhs_reuse](36_multiple_rhs_reuse/README.md) | fgmres / ilu0 (3 RHS + reuse) | CSR | FP64 |
| [37_cg_jacobi_staged](37_cg_jacobi_staged/README.md) | cg / jacobi (staged updates) | CSR | FP64 |
| [38_external_preconditioner](38_external_preconditioner/README.md) | bicgstab / fgmres + external PC callback (LinglongAMG template) | CSR | FP64 |
| [39_standalone_preconditioner_apply](39_standalone_preconditioner_apply/README.md) | `PHASE_APPLY_PRECONDITIONER` + `BSR3` `int32` auto-diagonal | BSR3 | FP64 |
| [40_device_sort_and_zero_copy](40_device_sort_and_zero_copy/README.md) | `XIANZHIKRYLOV_DEVICE` zero-copy + GPU `matrix_sort_rows` | CSR (GPU) | FP64 |
| [41_stream_async_and_control](41_stream_async_and_control/README.md) | `CONFIG_JSON`, `set_stream`, `PHASE_ASYNC`/`WAIT`, `get_solve_info`, cancel | CSR | FP64 / auto |
| [42_field_split_and_precision](42_field_split_and_precision/README.md) | `field_split` (`interleaved` & `set_field_map`) + `precision="float"` | CSR | FP64 / float |

*FP32 uses `float`; FP64 uses `double`. Complex numbers have a real and an
imaginary part. Double-Double uses high and low `double` arrays.

## Documentation & Release Notes

- User Manuals (26.51): [Chinese PDF](docs/XianzhiKrylov_Manual_26.51_CN.pdf) |
  [English PDF](docs/XianzhiKrylov_Manual_26.51_EN.pdf) |
  [Online Chinese Manual](https://solved-tech.com/resources/xianzhikrylov-user-manual.pdf)
- Release Notes (26.51): [Chinese](docs/RELEASE_NOTES_CN.md) |
  [English](docs/RELEASE_NOTES_EN.md)
- Matrix Data: [matrices/README.md](matrices/README.md) |
  [matrices/PATTERN_FORMAT.md](matrices/PATTERN_FORMAT.md)
- Troubleshooting: [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md)

## Output and Verification

A successful solve prints status, iteration count, method information,
residual, RHS norm, and preparation/solve timing. Each sample computes the
original-system residual independently:

```text
XianzhiKrylov status=1 converged=1 iterations=<n> method=<method> residual=<r> rhs_norm=<b> relative_residual=<ratio> prepare_solve_seconds=<time>
analysis_seconds=<time> numeric_prepare_seconds=<time> solve_seconds=<time>
Independent residual RHS 1: relative_l2=<value> absmax=<value> PASS
```

API status `1` (`XIANZHIKRYLOV_CONVERGED`) means the solver reported
convergence. `PASS` and exit code `0` confirm that the independent residual
check also passed.
