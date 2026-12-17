/*
 * Sample 38: User-defined external preconditioner callback (26.51).
 *
 * Demonstrates registering prepare/apply callbacks via
 * xianzhikrylov_set_preconditioner() and driving them from BiCGStab or FGMRES
 * using JSON v2: "preconditioner": { "type": "external", "slot": 0 }.
 *
 * - Default build (no extra libraries required): wraps a caller-owned GPU
 *   ILU(0) preconditioner handle inside the callbacks so the sample builds and
 *   runs out of the box on both NVIDIA CUDA and Hygon DCU HIP.
 * - Optional LinglongAMG build: pass LINGLONGAMG_ROOT=/path/to/LinglongAMG to
 *   compile with -DUSE_LINGLONGAMG and run BiCGStab/FGMRES + LinglongAMG.
 */
#include "sample_common.h"
#include <stdio.h>

#ifdef USE_LINGLONGAMG
#include "linglongamg.h"
#endif

static int build_convdiff_3d(xk_matrix *m, int nx, int ny, int nz)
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
                double diag = 6.25;
                m->row[row] = nnz;
                if (iz > 0)      { m->col[nnz] = row - nx * ny; m->a[nnz++] = -1.05; }
                if (iy > 0)      { m->col[nnz] = row - nx;      m->a[nnz++] = -1.02; }
                if (ix > 0)      { m->col[nnz] = row - 1;       m->a[nnz++] = -1.10; }
                m->col[nnz] = row; m->a[nnz++] = diag;
                if (ix + 1 < nx) { m->col[nnz] = row + 1;       m->a[nnz++] = -0.90; }
                if (iy + 1 < ny) { m->col[nnz] = row + nx;      m->a[nnz++] = -0.98; }
                if (iz + 1 < nz) { m->col[nnz] = row + nx * ny; m->a[nnz++] = -0.95; }
            }
        }
    }
    m->row[n] = nnz;
    m->h.entries = (uint64_t)nnz;

    for (ix = 0; ix < n; ++ix) {
        double sum = 0.0;
        int32_t k;
        for (k = m->row[ix]; k < m->row[ix + 1]; ++k) {
            double x_true = 1.0 + 0.25 * sin((double)(m->col[k] % 97) * 0.1);
            sum += m->a[k] * x_true;
        }
        m->b[ix] = sum;
    }
    return 1;
}

#ifdef USE_LINGLONGAMG

typedef struct {
    xk_gpu_rt gpu;
    linglongamg_handle_t amg;
    linglongamg_csr_t *amg_mat;
    int *d_rp;
    int *d_ci;
    double *d_val;
    int nrows;
    int nnz;
    int prepare_calls;
    int apply_calls;
} ext_pc_ctx_t;

static xianzhikrylov_status_t ext_prepare_cb(
    void *context, const xianzhikrylov_pc_prepare_args_t *args)
{
    ext_pc_ctx_t *ctx = (ext_pc_ctx_t *)context;
    const xianzhikrylov_matrix_data_t *m = args->matrix;
    int nrows, nnz;
    if (!ctx || !m) return XIANZHIKRYLOV_INVALID_ARGUMENT;
    nrows = (int)m->rows;
    nnz = (int)m->entries;

    if ((args->prepare_flags & XIANZHIKRYLOV_PREPARE_STRUCTURE) || !ctx->d_rp) {
        if (ctx->amg_mat) { linglongamg_csr_destroy(ctx->amg_mat); ctx->amg_mat = NULL; }
        if (ctx->d_rp)  { ctx->gpu.gpu_free(ctx->d_rp);  ctx->d_rp = NULL; }
        if (ctx->d_ci)  { ctx->gpu.gpu_free(ctx->d_ci);  ctx->d_ci = NULL; }
        if (ctx->d_val) { ctx->gpu.gpu_free(ctx->d_val); ctx->d_val = NULL; }
        if (ctx->gpu.gpu_malloc((void **)&ctx->d_rp, (size_t)(nrows + 1) * sizeof(int)) != 0 ||
            ctx->gpu.gpu_malloc((void **)&ctx->d_ci, (size_t)nnz * sizeof(int)) != 0 ||
            ctx->gpu.gpu_malloc((void **)&ctx->d_val, (size_t)nnz * sizeof(double)) != 0)
            return XIANZHIKRYLOV_DEVICE_ERROR;
        if (!xk_gpu_h2d(&ctx->gpu, ctx->d_rp, m->row_offsets.data, (size_t)(nrows + 1) * sizeof(int)) ||
            !xk_gpu_h2d(&ctx->gpu, ctx->d_ci, m->column_indices.data, (size_t)nnz * sizeof(int)))
            return XIANZHIKRYLOV_DEVICE_ERROR;
        if (linglongamg_read_csr(&ctx->amg_mat, nrows, nrows, nnz,
                                 ctx->d_rp, ctx->d_ci, ctx->d_val) != LINGLONGAMG_STATUS_SUCCESS)
            return XIANZHIKRYLOV_STATE_ERROR;
        ctx->nrows = nrows;
        ctx->nnz = nnz;
    }
    if (args->prepare_flags & XIANZHIKRYLOV_PREPARE_NUMERIC) {
        if (!xk_gpu_h2d(&ctx->gpu, ctx->d_val, m->values.data, (size_t)nnz * sizeof(double)))
            return XIANZHIKRYLOV_DEVICE_ERROR;
        if (linglongamg_setup(ctx->amg, ctx->amg_mat) != LINGLONGAMG_STATUS_SUCCESS)
            return XIANZHIKRYLOV_STATE_ERROR;
    }
    ctx->prepare_calls++;
    /* Always return XIANZHIKRYLOV_SUCCESS (0) on completion. */
    return XIANZHIKRYLOV_SUCCESS;
}

static xianzhikrylov_status_t ext_apply_cb(
    void *context, const xianzhikrylov_pc_apply_args_t *args)
{
    ext_pc_ctx_t *ctx = (ext_pc_ctx_t *)context;
    linglongamg_vec_t r_vec, z_vec;
    linglongamg_status_t lst;
    if (!ctx || !ctx->amg || !args) return XIANZHIKRYLOV_INVALID_ARGUMENT;
    r_vec.n = (int)args->length;
    r_vec.val = (double *)(uintptr_t)args->input_r;
    z_vec.n = (int)args->length;
    z_vec.val = (double *)args->output_z;
    lst = linglongamg_solve(ctx->amg, &r_vec, &z_vec);
    ctx->apply_calls++;
    return lst == LINGLONGAMG_STATUS_SUCCESS
        ? XIANZHIKRYLOV_SUCCESS : XIANZHIKRYLOV_DEVICE_ERROR;
}

static int ext_ctx_init(ext_pc_ctx_t *ctx, int device_id, xianzhikrylov_matrix_t mat)
{
    const char *amg_cfg =
        "{\"solve\":{\"method\":\"amg\",\"max_iters\":1,\"zero_initial_guess\":true}}";
    (void)mat;
    memset(ctx, 0, sizeof(*ctx));
    if (!xk_gpu_rt_init(&ctx->gpu, device_id)) return 0;
    return linglongamg_create_from_config(&ctx->amg, amg_cfg) == LINGLONGAMG_STATUS_SUCCESS;
}

static void ext_ctx_destroy(ext_pc_ctx_t *ctx)
{
    if (!ctx) return;
    if (ctx->amg) linglongamg_destroy(ctx->amg);
    if (ctx->amg_mat) linglongamg_csr_destroy(ctx->amg_mat);
    if (ctx->d_rp) ctx->gpu.gpu_free(ctx->d_rp);
    if (ctx->d_ci) ctx->gpu.gpu_free(ctx->d_ci);
    if (ctx->d_val) ctx->gpu.gpu_free(ctx->d_val);
    xk_gpu_rt_close(&ctx->gpu);
    memset(ctx, 0, sizeof(*ctx));
}

#else /* Standalone mode: zero external library dependencies. */

typedef struct {
    xianzhikrylov_handle_t inner_handle;
    xianzhikrylov_matrix_t matrix;
    int prepare_calls;
    int apply_calls;
} ext_pc_ctx_t;

static xianzhikrylov_status_t ext_prepare_cb(
    void *context, const xianzhikrylov_pc_prepare_args_t *args)
{
    ext_pc_ctx_t *ctx = (ext_pc_ctx_t *)context;
    xianzhikrylov_status_t st;
    if (!ctx || !ctx->inner_handle || !args) return XIANZHIKRYLOV_INVALID_ARGUMENT;

    st = xianzhikrylov_set_stream(ctx->inner_handle, args->stream);
    if (st != XIANZHIKRYLOV_SUCCESS) return st;

    if (args->prepare_flags & XIANZHIKRYLOV_PREPARE_STRUCTURE) {
        st = xianzhikrylov_execute(
            ctx->inner_handle, XIANZHIKRYLOV_PHASE_ANALYSIS,
            ctx->matrix, NULL, NULL);
        if (st != XIANZHIKRYLOV_SUCCESS) return st;
    }
    if (args->prepare_flags & XIANZHIKRYLOV_PREPARE_NUMERIC) {
        st = xianzhikrylov_execute(
            ctx->inner_handle, XIANZHIKRYLOV_PHASE_NUMERIC_PREPARE,
            ctx->matrix, NULL, NULL);
        if (st != XIANZHIKRYLOV_SUCCESS) return st;
    }
    ctx->prepare_calls++;
    /* Return XIANZHIKRYLOV_SUCCESS (0); never return CONVERGED (1). */
    return XIANZHIKRYLOV_SUCCESS;
}

static xianzhikrylov_status_t ext_apply_cb(
    void *context, const xianzhikrylov_pc_apply_args_t *args)
{
    ext_pc_ctx_t *ctx = (ext_pc_ctx_t *)context;
    xianzhikrylov_vector_t r_vec = NULL, z_vec = NULL;
    xianzhikrylov_status_t st;
    if (!ctx || !ctx->inner_handle || !args) return XIANZHIKRYLOV_INVALID_ARGUMENT;

    st = xianzhikrylov_set_stream(ctx->inner_handle, args->stream);
    if (st != XIANZHIKRYLOV_SUCCESS) return st;

    st = xianzhikrylov_vector_create(
        &r_vec, args->length, (void *)(uintptr_t)args->input_r,
        (xianzhikrylov_value_type_t)args->value_type,
        (xianzhikrylov_memory_space_t)args->memory_space);
    if (st != XIANZHIKRYLOV_SUCCESS) return st;

    st = xianzhikrylov_vector_create(
        &z_vec, args->length, args->output_z,
        (xianzhikrylov_value_type_t)args->value_type,
        (xianzhikrylov_memory_space_t)args->memory_space);
    if (st != XIANZHIKRYLOV_SUCCESS) {
        (void)xianzhikrylov_vector_destroy(r_vec);
        return st;
    }

    st = xianzhikrylov_execute(
        ctx->inner_handle, XIANZHIKRYLOV_PHASE_APPLY_PRECONDITIONER,
        ctx->matrix, z_vec, r_vec);
    (void)xianzhikrylov_vector_destroy(z_vec);
    (void)xianzhikrylov_vector_destroy(r_vec);
    ctx->apply_calls++;
    /* Always return XIANZHIKRYLOV_SUCCESS (0) on valid preconditioner output. */
    return st;
}

static int ext_ctx_init(ext_pc_ctx_t *ctx, int device_id, xianzhikrylov_matrix_t mat)
{
    const char *inner_json =
        "{\"schema_version\":2,\"matrix_format\":\"csr\",\"block_size\":1,"
        "\"solver\":{\"method\":\"fgmres\",\"preconditioner\":\"ilu0\",\"level\":0}}";
    memset(ctx, 0, sizeof(*ctx));
    ctx->matrix = mat;
    if (xianzhikrylov_create(device_id, &ctx->inner_handle) != XIANZHIKRYLOV_SUCCESS)
        return 0;
    if (xianzhikrylov_config_set(
            ctx->inner_handle, XIANZHIKRYLOV_CONFIG_JSON, inner_json) != XIANZHIKRYLOV_SUCCESS) {
        (void)xianzhikrylov_destroy(ctx->inner_handle);
        ctx->inner_handle = NULL;
        return 0;
    }
    return 1;
}

static void ext_ctx_destroy(ext_pc_ctx_t *ctx)
{
    if (!ctx) return;
    if (ctx->inner_handle) {
        (void)xianzhikrylov_destroy(ctx->inner_handle);
        ctx->inner_handle = NULL;
    }
}

#endif

int main(int argc, char **argv)
{
    const char *config_path = argc > 2 ? argv[2] : "config.json";
    xk_matrix matrix = {0};
    xk_binding binding = {0};
    xk_solution solution = {0};
    ext_pc_ctx_t pc_ctx;
    int pc_ctx_ready = 0;
    xianzhikrylov_handle_t outer_handle = NULL;
    xianzhikrylov_preconditioner_desc_t pc_desc;
    xianzhikrylov_status_t status = XIANZHIKRYLOV_STATE_ERROR;
    int rc = 1;

    if (!build_convdiff_3d(&matrix, 24, 24, 24)) goto done;
    if (!xk_binding_make(&binding, &matrix, XIANZHIKRYLOV_CSR, 1)) goto done;
    if (!xk_solution_init(&solution, &matrix)) goto done;

    if (!ext_ctx_init(&pc_ctx, 0, binding.matrix_object)) {
        fprintf(stderr, "Failed to initialize external preconditioner context\n");
        goto done;
    }
    pc_ctx_ready = 1;

    status = xianzhikrylov_create(0, &outer_handle);
    if (status != XIANZHIKRYLOV_SUCCESS) goto done;

    memset(&pc_desc, 0, sizeof(pc_desc));
    pc_desc.abi_version = XIANZHIKRYLOV_PRECONDITIONER_ABI_VERSION;
    pc_desc.struct_size = sizeof(pc_desc);
    pc_desc.flags = XIANZHIKRYLOV_PC_VARIABLE;
    pc_desc.slot = 0;
    pc_desc.context = &pc_ctx;
    pc_desc.prepare = ext_prepare_cb;
    pc_desc.apply = ext_apply_cb;

    status = xianzhikrylov_set_preconditioner(outer_handle, &pc_desc);
    if (status != XIANZHIKRYLOV_SUCCESS) goto done;

    status = xianzhikrylov_config_set(
        outer_handle, XIANZHIKRYLOV_CONFIG_FILE, config_path);
    if (status != XIANZHIKRYLOV_SUCCESS) goto done;

    status = xianzhikrylov_execute(
        outer_handle, XIANZHIKRYLOV_PHASE_ANALYSIS,
        binding.matrix_object, NULL, NULL);
    if (status != XIANZHIKRYLOV_SUCCESS) goto done;

    status = xianzhikrylov_execute(
        outer_handle, XIANZHIKRYLOV_PHASE_NUMERIC_PREPARE,
        binding.matrix_object, NULL, NULL);
    if (status != XIANZHIKRYLOV_SUCCESS) goto done;

    status = xianzhikrylov_execute(
        outer_handle, XIANZHIKRYLOV_PHASE_SOLVE,
        binding.matrix_object, solution.vector_object, binding.rhs_object);
    if (status != XIANZHIKRYLOV_CONVERGED) goto done;

    status = xianzhikrylov_print_info(outer_handle);
    if (status != XIANZHIKRYLOV_SUCCESS) goto done;
    printf("External preconditioner callbacks: prepare_calls=%d apply_calls=%d\n",
           pc_ctx.prepare_calls, pc_ctx.apply_calls);

    if (!xk_verify(&matrix, &solution, 1e-7L)) goto done;
    rc = 0;

done:
    if (rc) fprintf(stderr, "38_external_preconditioner failed, status=%d\n", (int)status);
    /* Destroy XianzhiKrylov handle before freeing caller-owned preconditioner state. */
    if (outer_handle && xianzhikrylov_destroy(outer_handle) != XIANZHIKRYLOV_SUCCESS)
        rc = 1;
    if (pc_ctx_ready) ext_ctx_destroy(&pc_ctx);
    xk_solution_free(&solution);
    xk_binding_free(&binding);
    xk_matrix_free(&matrix);
    return rc;
}
