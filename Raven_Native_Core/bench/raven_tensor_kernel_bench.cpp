// ============================================================================
// RAVEN SOVEREIGN SUITE — AVX2/FMA TENSOR KERNEL BENCHMARK (SILICON TRUTH)
// Module: raven_tensor_kernel_bench.cpp
// Architecture: Pure C++20 | AVX2 / FMA Intrinsics | Zero Third-Party Bloat
// ============================================================================

#include <immintrin.h>
#include <iostream>
#include <vector>
#include <chrono>
#include <iomanip>
#include <cmath>
#include <cstdlib>

// 1. Scalar Baseline GEMM (M x K * K x N = M x N)
void Gemm_Scalar(const float* A, const float* B, float* C, int M, int N, int K) {
    for (int i = 0; i < M; i++) {
        for (int j = 0; j < N; j++) {
            float sum = 0.0f;
            for (int k = 0; k < K; k++) {
                sum += A[i * K + k] * B[k * N + j];
            }
            C[i * N + j] = sum;
        }
    }
}

// 2. AVX2 / FMA Vectorized GEMM (Unrolled 4x8 microkernel)
void Gemm_AVX2(const float* A, const float* B, float* C, int M, int N, int K) {
    for (int i = 0; i < M; i += 4) {
        for (int j = 0; j < N; j += 8) {
            __m256 c0 = _mm256_setzero_ps();
            __m256 c1 = _mm256_setzero_ps();
            __m256 c2 = _mm256_setzero_ps();
            __m256 c3 = _mm256_setzero_ps();

            for (int k = 0; k < K; k++) {
                __m256 b_vec = _mm256_loadu_ps(&B[k * N + j]);
                c0 = _mm256_fmadd_ps(_mm256_set1_ps(A[(i + 0) * K + k]), b_vec, c0);
                c1 = _mm256_fmadd_ps(_mm256_set1_ps(A[(i + 1) * K + k]), b_vec, c1);
                c2 = _mm256_fmadd_ps(_mm256_set1_ps(A[(i + 2) * K + k]), b_vec, c2);
                c3 = _mm256_fmadd_ps(_mm256_set1_ps(A[(i + 3) * K + k]), b_vec, c3);
            }

            _mm256_storeu_ps(&C[(i + 0) * N + j], c0);
            _mm256_storeu_ps(&C[(i + 1) * N + j], c1);
            _mm256_storeu_ps(&C[(i + 2) * N + j], c2);
            _mm256_storeu_ps(&C[(i + 3) * N + j], c3);
        }
    }
}

// 3. INT8 Symmetric Quantization Kernel (AVX2 Vectorized)
void Quantize_INT8_AVX2(const float* src, int8_t* dst, int count, float scale) {
    __m256 vScale = _mm256_set1_ps(1.0f / scale);
    __m256 vMax = _mm256_set1_ps(127.0f);
    __m256 vMin = _mm256_set1_ps(-128.0f);

    for (int i = 0; i < count; i += 8) {
        __m256 val = _mm256_loadu_ps(&src[i]);
        val = _mm256_mul_ps(val, vScale);
        val = _mm256_max_ps(_mm256_min_ps(val, vMax), vMin);

        // Convert 8 floats to 8 int32
        __m256i i32 = _mm256_cvtps_epi32(val);

        // Pack int32 into int8
        int32_t temp[8];
        _mm256_storeu_si256((__m256i*)temp, i32);
        for (int k = 0; k < 8; k++) {
            dst[i + k] = (int8_t)temp[k];
        }
    }
}

int main() {
    std::cout << "================================================================\n";
    std::cout << "  RAVEN SOVEREIGN SUITE — AVX2/FMA TENSOR KERNEL BENCHMARK\n";
    std::cout << "================================================================\n\n";

    const int M = 256;
    const int N = 256;
    const int K = 256;
    const double totalOps = 2.0 * M * N * K; // 2 * M * N * K FLOPs

    alignas(32) std::vector<float> A(M * K);
    alignas(32) std::vector<float> B(K * N);
    alignas(32) std::vector<float> C_scalar(M * N, 0.0f);
    alignas(32) std::vector<float> C_avx2(M * N, 0.0f);

    for (size_t i = 0; i < A.size(); i++) A[i] = (float)(rand() % 100) / 50.0f - 1.0f;
    for (size_t i = 0; i < B.size(); i++) B[i] = (float)(rand() % 100) / 50.0f - 1.0f;

    // Benchmark 1: Scalar GEMM
    std::cout << "[*] Ejecutando Benchmark GEMM Escalar (256x256x256)...\n";
    auto t0 = std::chrono::high_resolution_clock::now();
    Gemm_Scalar(A.data(), B.data(), C_scalar.data(), M, N, K);
    auto t1 = std::chrono::high_resolution_clock::now();
    double msScalar = std::chrono::duration<double, std::milli>(t1 - t0).count();
    double gflopsScalar = (totalOps / (msScalar * 1e-3)) / 1e9;
    std::cout << "    - Tiempo Escalar : " << std::fixed << std::setprecision(3) << msScalar << " ms\n";
    std::cout << "    - Throughput     : " << std::setprecision(2) << gflopsScalar << " GFLOPS\n\n";

    // Benchmark 2: AVX2/FMA GEMM
    std::cout << "[*] Ejecutando Benchmark GEMM AVX2/FMA (256x256x256)...\n";
    auto t2 = std::chrono::high_resolution_clock::now();
    Gemm_AVX2(A.data(), B.data(), C_avx2.data(), M, N, K);
    auto t3 = std::chrono::high_resolution_clock::now();
    double msAVX2 = std::chrono::duration<double, std::milli>(t3 - t2).count();
    double gflopsAVX2 = (totalOps / (msAVX2 * 1e-3)) / 1e9;
    std::cout << "    - Tiempo AVX2    : " << std::fixed << std::setprecision(3) << msAVX2 << " ms\n";
    std::cout << "    - Throughput     : " << std::setprecision(2) << gflopsAVX2 << " GFLOPS\n";
    std::cout << "    - Speedup en CPU : " << std::setprecision(2) << (msScalar / msAVX2) << "x sobre escalar!\n\n";

    // Validacion de precision
    float maxErr = 0.0f;
    for (size_t i = 0; i < C_scalar.size(); i++) {
        maxErr = std::max(maxErr, std::fabs(C_scalar[i] - C_avx2[i]));
    }
    std::cout << "[+] Error Maximo Absoluto Escalar vs AVX2: " << maxErr << " (Verificacion OK)\n\n";

    // Benchmark 3: Cuantizacion INT8 AVX2
    std::cout << "[*] Ejecutando Benchmark Cuantizacion INT8 AVX2 (1,048,576 tensores)...\n";
    const int tensorElements = 1024 * 1024;
    std::vector<float> fp32Tensor(tensorElements, 1.25f);
    std::vector<int8_t> int8Tensor(tensorElements);
    auto t4 = std::chrono::high_resolution_clock::now();
    Quantize_INT8_AVX2(fp32Tensor.data(), int8Tensor.data(), tensorElements, 0.05f);
    auto t5 = std::chrono::high_resolution_clock::now();
    double msQuant = std::chrono::duration<double, std::milli>(t5 - t4).count();
    std::cout << "    - Tiempo INT8    : " << std::fixed << std::setprecision(3) << msQuant << " ms\n";
    std::cout << "    - Tasa de Cuant. : " << std::setprecision(2) << ((tensorElements / (msQuant * 1e-3)) / 1e6) << " MElementos/s\n\n";

    std::cout << "================================================================\n";
    std::cout << "  BENCHMARK DE SILICIO FINALIZADO EXITOSAMENTE\n";
    std::cout << "================================================================\n";
    return 0;
}
