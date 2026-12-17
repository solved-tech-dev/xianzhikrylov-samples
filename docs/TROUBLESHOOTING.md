# Troubleshooting

The complete API and configuration reference is in
[XianzhiKrylov_Manual_26.51_EN.pdf](XianzhiKrylov_Manual_26.51_EN.pdf)
([中文手册](XianzhiKrylov_Manual_26.51_CN.pdf)).

## Does the package work on this machine?

Check these items in the package README:

| Item | What to check |
| --- | --- |
| CPU | The package supports your CPU architecture, for example `x86_64`. |
| Linux C library | The package supports your glibc version, or includes a compatible runtime. |
| GPU | The package lists your GPU model and compiled GPU target. |
| GPU platform | The package is built for the installed GPU and its required vendor toolkit/runtime. |
| Runtime environment | The installed toolkit/runtime matches the selected package. |

GPU driver installation and driver selection are outside this repository. Use
the driver supplied by the target system or cluster provider.

Check the C library version:

```bash
getconf GNU_LIBC_VERSION
```

## `cc` or `make` is missing

Check the required build tools:

```bash
cc --version
make --version
```

On Ubuntu or Debian, install the basic build tools with:

```bash
sudo apt update
sudo apt install build-essential
```

Use the same kind of package command on other Linux systems.

## `XianzhiKrylovAPI.h: No such file or directory`

The build cannot find the package root. Check that the directory contains
`include/` and `lib/`. Place the package under
`libraries/<package-name>/`, or select it with:

```bash
make LIBRARY_ROOT="/path/to/package"
make run LIBRARY_ROOT="/path/to/package"
```

## `Missing library: lib/libXianzhiKrylov.so`

The package is missing files, or `LIBRARY_ROOT` points to the wrong directory:

```bash
ls -l "$LIBRARY_ROOT/lib/libXianzhiKrylov.so"
```

## `cannot open shared object file`

The system cannot find a shared library. First list the dependencies of the
sample:

```bash
ldd ./sample
```

Look for `not found`. The missing file can be the XianzhiKrylov library, a GPU
runtime library, or another indirect dependency.

For a vendor runtime library, add its directory:

```bash
export GPU_RUNTIME_LIB_DIR="/path/to/vendor/runtime/lib"
make run GPU_RUNTIME_LIB_DIR="$GPU_RUNTIME_LIB_DIR"
```

Do not copy a `.so` file from a package built for another vendor.

## `GLIBC_2.xx not found`

The library was built for a newer C library than the host provides. Packages
that contain `compat/run` include the matching runtime and the sample `make run`
commands select it automatically.

If you launch a custom executable while using such a package:

```bash
source /path/to/toolkit/env.sh
./libraries/<package-name>/compat/run ./your-program
```

For an MPI application, wrap every application rank:

```bash
mpiexec -n N ./libraries/<package-name>/compat/run ./your-program
```

The runner must start each process that loads XianzhiKrylov. It cannot change
glibc in a process that is already running. If the package does not provide a
compatible runner, use a package built for the host glibc baseline.

The toolkit setup remains necessary because XianzhiKrylov loads the GPU vendor
libraries from the installed toolkit.

## `config_set status=11` or `LICENSE_ERROR`

The license check failed. Check:

- the key is in a location supported by the selected SDK. See [license placement](../README.md#library-package-and-license);
- the package and license were downloaded from
  <https://store.solved-tech.com/>;
- the license is still valid;
- the license was issued for this machine and GPU;
- the package matches the license.

## The package does not match the GPU

Download the library package built for the target GPU and its required vendor
toolkit/runtime from <https://store.solved-tech.com/>. Use the package provided
for the target GPU.

## Cannot find the matrix file

Use the repository's `matrices/` directory, or pass a real matrix path and the
sample configuration:

```bash
./sample /path/to/matrix.csrpat config.json
```

## `execute status=2`

The solver used all allowed iterations. First test the setup with
`17_fgmres_ilu0`. For another matrix, change the method, preconditioner,
restart length, or iteration limit in `config.json`.

## Changes to the source do not appear

Run a clean rebuild:

```bash
make clean
make
```

## Staged calls and data updates

For staged calls, pass `NULL` vectors during `ANALYSIS` and `NUMERIC_PREPARE`.
After changing only `b`, call `SOLVE`. After changing matrix values with
unchanged sparsity, call `NUMERIC_PREPARE` then `SOLVE`. After changing
sparsity, repeat `ANALYSIS` and `NUMERIC_PREPARE` (and recreate descriptors if
dimensions, addresses, or layouts change). See
[`37_cg_jacobi_staged`](../37_cg_jacobi_staged/README.md).

## `execute` returns 12 (`XIANZHIKRYLOV_CALLBACK_ERROR`)

An external preconditioner callback registered via
`xianzhikrylov_set_preconditioner()` returned an unexpected status code. Both
`prepare` and `apply` **must return `XIANZHIKRYLOV_SUCCESS` (0)** on valid
completion — never pass through an inner solver's `XIANZHIKRYLOV_CONVERGED` (1).
Call `xianzhikrylov_print_info(handle)` to inspect the original callback return
code. See [`38_external_preconditioner`](../38_external_preconditioner/README.md).

## `execute` returns 5 (`XIANZHIKRYLOV_UNSUPPORTED`) with external preconditioner

- In 26.51, legacy internal `dlopen` via `"extended_solver": {"provider": "linglongamg", ...}`
  is disabled. Register callbacks via `xianzhikrylov_set_preconditioner()` instead.
- When pairing an external preconditioner with `bicgstab`, `gmres`, `cg` (`pcg`),
  `gcr`, or slots `1..7`, use the JSON object form
  `"preconditioner": {"type": "external", "slot": 0}` rather than the string
  shorthand `"external"` (which targets slot 0 for `fgmres` and `fcg` only).

## `execute` returns 13 (`TIMEOUT`) or 14 (`CANCELLED`)

- `13` (`XIANZHIKRYLOV_TIMEOUT`): the solve exceeded `"solver.max_wall_seconds"`.
  Increase or omit the timeout, or inspect convergence behavior.
- `14` (`XIANZHIKRYLOV_CANCELLED`): the solve was stopped cooperatively by
  `xianzhikrylov_request_cancel()` or a non-zero return from
  `xianzhikrylov_set_progress_callback()`. See
  [`41_stream_async_and_control`](../41_stream_async_and_control/README.md).
