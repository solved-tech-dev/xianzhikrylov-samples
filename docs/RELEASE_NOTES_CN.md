XianzhiKrylov 26.51
NVIDIA GPU、海光 DCU·平台更新

新增特性

· 支持调用用户自己的外部预条件器。新增xianzhikrylov_set_preconditioner，可在FGMRES、FCG求解过程中调用油藏CPR、外部AMG等自定义预条件，也支持在JSON中按物理量分块或内外层嵌套组合预条件。

· 简化配置与矩阵输入：支持直接传入JSON配置字符串；支持BSR矩阵直接使用32位int行列索引，未传入对角块位置时由库在结构分析阶段自动查找并缓存复用；新增xianzhikrylov_matrix_sort_rows用于在求解前对CSR、BSR矩阵每行列号排序。

· BSR2/3/4/5新增：BiCGStab和重启GMRES可搭配块ILU(0)或块Jacobi，CG可搭配块IC(0)、块Jacobi或点Jacobi，FCG可搭配块Jacobi或外部预条件器。

· 支持通过xianzhikrylov_set_stream绑定用户自己的CUDA流并在xianzhikrylov_execute中发起异步求解；支持通过JSON中的"solver.max_wall_seconds"设置单次求解超时时间，通过xianzhikrylov_request_cancel从其他线程中途停止求解，通过xianzhikrylov_set_progress_callback在迭代过程中实时获取残差进度，以及通过xianzhikrylov_get_solve_info查询迭代步数与各阶段耗时。

· 新增单精度及混合精度模式，可通过JSON中的"solver.precision"选择：NVIDIA平台支持"auto"自动判断是否启用混精预条件、"precond_float"启用单精预条件、"float"启用全程单精求解；海光平台支持"float"全程单精求解，以及BSR的"precond_float"单精预条件。

改进性能

· 提升CSR搭配ILU(0)及BSR3、BSR4搭配块ILU(0)的数值准备和求解性能，降低显存占用。

· 优化CG、BiCGStab、GMRES和FGMRES的求解性能。

· 提升多右端项实数与复数方程组批量求解以及搭配外部预条件器时的求解性能。
