/*
 * Sample 41: Inline JSON configuration, custom stream asynchronous execution,
 * progress callback, cooperative cancellation, and structured telemetry (26.51).
 *
 * Demonstrates:
 *   - XIANZHIKRYLOV_CONFIG_JSON (no JSON file required on disk)
 *   - xianzhikrylov_set_stream() + PHASE_SOLVE | PHASE_ASYNC + PHASE_WAIT
 *   - xianzhikrylov_set_progress_callback() and xianzhikrylov_request_cancel()
 *   - solver.max_wall_seconds and solver.precision="auto"
 *   - xianzhikrylov_get_solve_info() with per-column xianzhikrylov_column_info_t
 */
#include "sample_common.h"
#include <stdio.h>

typedef struct {
    int calls;
    int cancel_after;
    xianzhikrylov_handle_t handle;
} progress_ctx_t;

static int on_progress(
    void *user_ctx, uint32_t iteration, double residual_norm, double rhs_norm)
{
    progress_ctx_t *ctx = (progress_ctx_t *)user_ctx;
    double rel = rhs_norm > 0.0 ? residual_norm / rhs_norm : residual_norm;
    ctx->calls++;
    printf("  [progress] iter=%u rel_res=%.3e\n", iteration, rel);
    if (ctx->cancel_after > 0 && ctx->calls >= ctx->cancel_after) {
        (void)xianzhikrylov_request_cancel(ctx->handle);
        return 1; /* Non-zero cancels at this checkpoint. */
    }
    return 0;
}

static int build_3d_csr(xk_matrix *m, int nx, int ny, int nz)
{
    int n = nx * ny * nz;
    int max_nnz = 7 * n;
    int ix, iy, iz, nnz = 0;

    memset(m, 0, sizeof(*m));
    m->h.rows = (uint64_t)n;
    m->h.rhs_count = 1;
    m->h.scalar = XIANZHIKRYLOV_FP64;
    m->row = (int32_t *)malloc((size_t)(n + 1) * sizeof(int32_t));
    m->col = (int32_t *)malloc((size_t)max_nnz * sizeof(int32_t));
    m->a = (double *)malloc((size_t)max_nnz * sizeof(double));
    m->b = (double *)malloc((size_t)n * sizeof(double));
    if (!m->row || !m->col || !m->a || !m->b) return 0;

    for (iz = 0; iz < nz; ++iz) {
        for (iy = 0; iy < ny; ++iy) {
            for (ix = 0; ix < nx; ++ix) {
                int row = (iz * ny + iy) * nx + ix;
                m->row[row] = nnz;
                if (iz > 0)      { m->col[nnz] = row - nx * ny; m->a[nnz++] = -1.0; }
                if (iy > 0)      { m->col[nnz] = row - nx;      m->a[nnz++] = -1.0; }
                if (ix > 0)      { m->col[nnz] = row - 1;       m->a[nnz++] = -1.05; }
                m->col[nnz] = row; m->a[nnz++] = 6.08;
                if (ix + 1 < nx) { m->col[nnz] = row + 1;       m->a[nnz++] = -0.95; }
                if (iy + 1 < ny) { m->col[nnz] = row + nx;      m->a[nnz++] = -1.0; }
                if (iz + 1 < nz) { m->col[nnz] = row + nx * ny; m->a[nnz++] = -1.0; }
            }
        }
    }
    m->row[n] = nnz;
    m->h.entries = (uint64_t)nnz;

    for (ix = 0; ix < n; ++ix) {
        double sum = 0.0;
        int32_t k;
        for (k = m->row[ix]; k < m->row[ix + 1]; ++k) {
            double x_true = 1.0 + 0.15 * sin((double)(m->col[k] % 71) * 0.1);
            sum += m->a[k] * x_true;
        }
        m->b[ix] = sum;
    }
    return 1;
}

int main(void)
{
    const char *solve_json =
        "{"
        "\"schema_version\":2,\"matrix_format\":\"csr\",\"block_size\":1,"
        "\"solver\":{"
          "\"method\":\"fgmres\",\"preconditioner\":\"ilu0\",\"level\":2,"
          "\"restart\":30,\"max_iterations\":500,\"relative_tolerance\":1e-8,"
          "\"initial_guess\":\"zero\",\"precision\":\"auto\","
          "\"max_wall_seconds\":30.0,\"check_interval\":5,"
          "\"verify_true_residual\":true"
        "}}";
    const char *cancel_json =
        "{"
        "\"schema_version\":2,\"matrix_format\":\"csr\",\"block_size\":1,"
        "\"solver\":{"
          "\"method\":\"bicgstab\",\"preconditioner\":\"jacobi\","
          "\"max_iterations\":5000,\"relative_tolerance\":1e-14,"
          "\"initial_guess\":\"zero\",\"check_interval\":1"
        "}}";

    xk_matrix matrix = {0};
    xk_binding binding = {0};
    xk_solution solution = {0};
    xk_gpu_rt gpu = {0};
    int gpu_ready = 0;
    void *stream = NULL;
    xianzhikrylov_handle_t handle = NULL, cancel_handle = NULL;
    xianzhikrylov_solve_info_t info;
    xianzhikrylov_column_info_t col_info;
    progress_ctx_t cb_ctx = {0};
    xianzhikrylov_status_t st = XIANZHIKRYLOV_STATE_ERROR;
    int rc = 1;

    if (!build_3d_csr(&matrix, 28, 28, 28)) goto done;
    if (!xk_binding_make(&binding, &matrix, XIANZHIKRYLOV_CSR, 1)) goto done;
    if (!xk_solution_init(&solution, &matrix)) goto done;
    if (!xk_gpu_rt_init(&gpu, 0)) goto done;
    gpu_ready = 1;
    if (gpu.stream_create(&stream) != 0) goto done;

    /* Part 1: Async solve on custom stream with inline JSON + progress + get_solve_info. */
    if ((st = xianzhikrylov_create(0, &handle)) != XIANZHIKRYLOV_SUCCESS) goto done;
    if ((st = xianzhikrylov_set_stream(handle, stream)) != XIANZHIKRYLOV_SUCCESS) goto done;
    if ((st = xianzhikrylov_config_set(handle, XIANZHIKRYLOV_CONFIG_JSON, solve_json)) != XIANZHIKRYLOV_SUCCESS) goto done;

    cb_ctx.calls = 0;
    cb_ctx.cancel_after = 0;
    cb_ctx.handle = handle;
    if ((st = xianzhikrylov_set_progress_callback(handle, on_progress, &cb_ctx, 5)) != XIANZHIKRYLOV_SUCCESS) goto done;

    if ((st = xianzhikrylov_execute(handle, XIANZHIKRYLOV_PHASE_ANALYSIS, binding.matrix_object, NULL, NULL)) != XIANZHIKRYLOV_SUCCESS) goto done;
    if ((st = xianzhikrylov_execute(handle, XIANZHIKRYLOV_PHASE_NUMERIC_PREPARE, binding.matrix_object, NULL, NULL)) != XIANZHIKRYLOV_SUCCESS) goto done;

    /* Launch SOLVE asynchronously, then wait for completion. */
    st = xianzhikrylov_execute(
        handle,
        (xianzhikrylov_phase_t)(XIANZHIKRYLOV_PHASE_SOLVE | XIANZHIKRYLOV_PHASE_ASYNC),
        binding.matrix_object, solution.vector_object, binding.rhs_object);
    if (st != XIANZHIKRYLOV_SUCCESS) goto done;

    st = xianzhikrylov_execute(handle, XIANZHIKRYLOV_PHASE_WAIT, NULL, NULL, NULL);
    if (st != XIANZHIKRYLOV_CONVERGED) goto done;

    memset(&col_info, 0, sizeof(col_info));
    col_info.abi_version = XIANZHIKRYLOV_COLUMN_INFO_ABI_VERSION;
    col_info.struct_size = sizeof(col_info);
    memset(&info, 0, sizeof(info));
    info.abi_version = XIANZHIKRYLOV_SOLVE_INFO_ABI_VERSION;
    info.struct_size = sizeof(info);
    info.columns_capacity = 1;
    info.columns = &col_info;
    if ((st = xianzhikrylov_get_solve_info(handle, &info)) != XIANZHIKRYLOV_SUCCESS) goto done;

    printf("Async solve (%s stream): converged=%u iters=%u eff_prec=%u "
           "analysis=%.4fs prepare=%.4fs solve=%.4fs true_res=%.3e col0_iters=%u\n",
           gpu.backend, info.converged, info.iterations, info.effective_precision,
           info.analysis_seconds, info.prepare_seconds, info.solve_seconds,
           info.final_true_residual, col_info.iterations);
    if (!info.converged || info.columns_total != 1 || !col_info.converged) goto done;
    if (!xk_verify(&matrix, &solution, 1e-7L)) goto done;

    /* Part 2: Cooperative cancellation via progress callback / request_cancel(). */
    memset(solution.x, 0, (size_t)matrix.h.rows * sizeof(double));
    if ((st = xianzhikrylov_create(0, &cancel_handle)) != XIANZHIKRYLOV_SUCCESS) goto done;
    if ((st = xianzhikrylov_config_set(cancel_handle, XIANZHIKRYLOV_CONFIG_JSON, cancel_json)) != XIANZHIKRYLOV_SUCCESS) goto done;
    cb_ctx.calls = 0;
    cb_ctx.cancel_after = 1;
    cb_ctx.handle = cancel_handle;
    if ((st = xianzhikrylov_set_progress_callback(cancel_handle, on_progress, &cb_ctx, 1)) != XIANZHIKRYLOV_SUCCESS) goto done;

    st = xianzhikrylov_execute(
        cancel_handle, XIANZHIKRYLOV_PHASE_ALL,
        binding.matrix_object, solution.vector_object, binding.rhs_object);
    if (st != XIANZHIKRYLOV_CANCELLED) {
        fprintf(stderr, "Expected XIANZHIKRYLOV_CANCELLED (14), got %d\n", (int)st);
        goto done;
    }
    printf("Cancellation check: returned XIANZHIKRYLOV_CANCELLED (14) after %d callback(s) PASS\n",
           cb_ctx.calls);
    rc = 0;

done:
    if (rc) fprintf(stderr, "41_stream_async_and_control failed, status=%d\n", (int)st);
    if (cancel_handle && xianzhikrylov_destroy(cancel_handle) != XIANZHIKRYLOV_SUCCESS) rc = 1;
    if (handle) {
        (void)xianzhikrylov_set_stream(handle, NULL);
        if (xianzhikrylov_destroy(handle) != XIANZHIKRYLOV_SUCCESS) rc = 1;
    }
    if (gpu_ready) {
        if (stream) gpu.stream_destroy(stream);
        xk_gpu_rt_close(&gpu);
    }
    xk_solution_free(&solution);
    xk_binding_free(&binding);
    xk_matrix_free(&matrix);
    return rc;
}
