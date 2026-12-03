#pragma once

// ============================================================================
// RAVEN TRANSFORMER V3 (FASE A3 — CAUSAL MICRO-TRANSFORMER PURE C++20 AVX2/FMA)
// Architecture: RoPE + RMSNorm + Multi-Head Causal Self-Attention + SwiGLU
//               Zero-Copy Mmap Inference | O(1) KV-Cache | Analytical Backprop
//               Pure ISO C++20 STL + AVX2/FMA | Zero External Dependencies
// ============================================================================

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <random>
#include <thread>
#include <vector>

#if defined(__AVX2__)
#include <immintrin.h>
#endif

namespace Raven::TransformerV3 {

static constexpr uint32_t RVT3_MAGIC   = 0x33545652U; // "RVT3"
static constexpr uint32_t RVT3_VERSION = 1U;

#pragma pack(push, 1)
struct RvTransformerV3Header {
    uint32_t magic{RVT3_MAGIC};
    uint32_t version{RVT3_VERSION};
    uint32_t vocab_size{4096U};
    uint32_t d_model{128U};
    uint32_t n_layers{2U};
    uint32_t n_heads{4U};
    uint32_t d_head{32U};
    uint32_t d_ff{256U};
    uint32_t max_ctx{256U};
    uint32_t n_domains{4U};
    float    rope_theta{10000.0f};
    float    rms_eps{1e-5f};
    float    out_temp{1.0f};
    float    mix_alpha{0.35f};
    float    bucket_lin_w[4]{0.30f, 0.16f, 0.08f, 0.04f};
    float    bucket_poe_b[4]{0.55f, 0.40f, 0.25f, 0.12f};
    uint64_t total_floats{0ULL};
    uint64_t checksum_fnv1a{0ULL};
};
#pragma pack(pop)

inline uint64_t fnv1a_bytes_t3(const uint8_t* data, size_t len) noexcept {
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < len; ++i) {
        h ^= static_cast<uint64_t>(data[i]);
        h *= 1099511628211ULL;
    }
    return h;
}

inline uint64_t compute_total_floats(const RvTransformerV3Header& cfg) noexcept {
    const uint64_t V = cfg.vocab_size;
    const uint64_t D = cfg.d_model;
    const uint64_t FF = cfg.d_ff;
    const uint64_t L = cfg.n_layers;
    const uint64_t per_layer = D + (4ULL * D * D) + D + (3ULL * FF * D);
    return (V * D) + (static_cast<uint64_t>(cfg.n_domains) * D) + (L * per_layer) + D + (V * D) + V;
}

inline float dot_avx2(const float* a, const float* b, size_t n) noexcept {
#if defined(__AVX2__)
    __m256 acc0 = _mm256_setzero_ps();
    __m256 acc1 = _mm256_setzero_ps();
    size_t i = 0;
    for (; i + 16U <= n; i += 16U) {
        acc0 = _mm256_fmadd_ps(_mm256_loadu_ps(a + i),      _mm256_loadu_ps(b + i),      acc0);
        acc1 = _mm256_fmadd_ps(_mm256_loadu_ps(a + i + 8U), _mm256_loadu_ps(b + i + 8U), acc1);
    }
    acc0 = _mm256_add_ps(acc0, acc1);
    for (; i + 8U <= n; i += 8U) {
        acc0 = _mm256_fmadd_ps(_mm256_loadu_ps(a + i), _mm256_loadu_ps(b + i), acc0);
    }
    alignas(32) float lanes[8]{};
    _mm256_storeu_ps(lanes, acc0);
    float sum = (lanes[0] + lanes[1]) + (lanes[2] + lanes[3]) + (lanes[4] + lanes[5]) + (lanes[6] + lanes[7]);
    for (; i < n; ++i) sum += a[i] * b[i];
    return sum;
#else
    float sum = 0.0f;
    for (size_t i = 0; i < n; ++i) sum += a[i] * b[i];
    return sum;
#endif
}

inline void axpy_avx2(float* dst, const float* src, float alpha, size_t n) noexcept {
#if defined(__AVX2__)
    const __m256 va = _mm256_set1_ps(alpha);
    size_t i = 0;
    for (; i + 8U <= n; i += 8U) {
        __m256 vd = _mm256_loadu_ps(dst + i);
        __m256 vs = _mm256_loadu_ps(src + i);
        _mm256_storeu_ps(dst + i, _mm256_fmadd_ps(va, vs, vd));
    }
    for (; i < n; ++i) dst[i] += alpha * src[i];
#else
    for (size_t i = 0; i < n; ++i) dst[i] += alpha * src[i];
#endif
}

// y[rows] = W[rows, cols] * x[cols]
inline void matvec_avx2(const float* W, const float* x, float* y, size_t rows, size_t cols) noexcept {
    for (size_t r = 0; r < rows; ++r) {
        y[r] = dot_avx2(W + r * cols, x, cols);
    }
}

// dx[cols] += W^T[cols, rows] * dy[rows]  and  dW[rows, cols] += dy[rows] * x^T[cols]
inline void matvec_backward(const float* W, const float* x, const float* dy,
                            float* dx, float* dW, size_t rows, size_t cols) noexcept {
    for (size_t r = 0; r < rows; ++r) {
        const float g = dy[r];
        if (g == 0.0f) continue;
        const float* wr = W + r * cols;
        if (dx) axpy_avx2(dx, wr, g, cols);
        if (dW) axpy_avx2(dW + r * cols, x, g, cols);
    }
}

inline void rmsnorm_forward(const float* x, const float* w, float* out, size_t d, float eps,
                            float* inv_rms_out = nullptr) noexcept {
    const float ss = dot_avx2(x, x, d);
    const float inv_rms = 1.0f / std::sqrt(ss / static_cast<float>(d) + eps);
    if (inv_rms_out) *inv_rms_out = inv_rms;
    for (size_t i = 0; i < d; ++i) {
        out[i] = (x[i] * inv_rms) * w[i];
    }
}

inline void rmsnorm_backward(const float* x, const float* w, float inv_rms,
                             const float* dout, float* dx, float* dw, size_t d) noexcept {
    float dot_xw_dout = 0.0f;
    for (size_t i = 0; i < d; ++i) {
        const float xhat = x[i] * inv_rms;
        if (dw) dw[i] += dout[i] * xhat;
        dot_xw_dout += (dout[i] * w[i]) * x[i];
    }
    const float coeff = (inv_rms * inv_rms * inv_rms) * dot_xw_dout / static_cast<float>(d);
    for (size_t i = 0; i < d; ++i) {
        dx[i] += (dout[i] * w[i]) * inv_rms - x[i] * coeff;
    }
}

// Rotary Positional Embedding (RoPE) — exact forward (+angle) and exact adjoint/backward (-angle)
inline void apply_rope_inplace(float* vec, size_t d_head, size_t pos, float theta, bool inverse = false) noexcept {
    const float sign = inverse ? -1.0f : 1.0f;
    const float p = static_cast<float>(pos);
    for (size_t i = 0; i + 1U < d_head; i += 2U) {
        const float freq = std::pow(theta, -static_cast<float>(i) / static_cast<float>(d_head));
        const float ang = sign * p * freq;
        const float c = std::cos(ang);
        const float s = std::sin(ang);
        const float x0 = vec[i];
        const float x1 = vec[i + 1U];
        vec[i]      = x0 * c - x1 * s;
        vec[i + 1U] = x0 * s + x1 * c;
    }
}

inline float sigmoid_f(float x) noexcept {
    const float xc = std::clamp(x, -30.0f, 30.0f);
    return 1.0f / (1.0f + std::exp(-xc));
}

struct LayerPointers {
    const float* rms_att{nullptr};
    const float* wq{nullptr};
    const float* wk{nullptr};
    const float* wv{nullptr};
    const float* wo{nullptr};
    const float* rms_ffn{nullptr};
    const float* w_gate{nullptr};
    const float* w_up{nullptr};
    const float* w_down{nullptr};
};

struct LayerMutPointers {
    float* rms_att{nullptr};
    float* wq{nullptr};
    float* wk{nullptr};
    float* wv{nullptr};
    float* wo{nullptr};
    float* rms_ffn{nullptr};
    float* w_gate{nullptr};
    float* w_up{nullptr};
    float* w_down{nullptr};
};

struct KvCache {
    uint32_t n_layers{0};
    uint32_t max_ctx{0};
    uint32_t d_model{0};
    std::vector<float> k; // [n_layers, max_ctx, d_model]
    std::vector<float> v; // [n_layers, max_ctx, d_model]

    void init(uint32_t L, uint32_t C, uint32_t D) {
        n_layers = L; max_ctx = C; d_model = D;
        const size_t sz = static_cast<size_t>(L) * C * D;
        k.assign(sz, 0.0f);
        v.assign(sz, 0.0f);
    }

    float* k_slot(uint32_t layer, uint32_t pos) noexcept {
        return k.data() + (static_cast<size_t>(layer) * max_ctx + pos) * d_model;
    }
    float* v_slot(uint32_t layer, uint32_t pos) noexcept {
        return v.data() + (static_cast<size_t>(layer) * max_ctx + pos) * d_model;
    }
    const float* k_slot(uint32_t layer, uint32_t pos) const noexcept {
        return k.data() + (static_cast<size_t>(layer) * max_ctx + pos) * d_model;
    }
    const float* v_slot(uint32_t layer, uint32_t pos) const noexcept {
        return v.data() + (static_cast<size_t>(layer) * max_ctx + pos) * d_model;
    }
};

// Zero-copy read-only inference view (works on mmap .bin OR owned std::vector<float>)
class TransformerV3View {
public:
    RvTransformerV3Header cfg{};
    const float* tok_emb{nullptr};
    const float* dom_emb{nullptr};
    std::vector<LayerPointers> layers;
    const float* rms_final{nullptr};
    const float* out_emb{nullptr};
    const float* out_bias{nullptr};
    bool loaded{false};

    bool bind_from_memory(const RvTransformerV3Header& hdr, const float* weights_base, size_t avail_floats) noexcept {
        loaded = false;
        if (hdr.magic != RVT3_MAGIC || hdr.version != RVT3_VERSION) return false;
        if (hdr.vocab_size < 257U || hdr.d_model == 0U || hdr.n_layers == 0U ||
            hdr.n_heads == 0U || hdr.d_head * hdr.n_heads != hdr.d_model ||
            hdr.d_ff == 0U || hdr.max_ctx < 16U || hdr.n_domains == 0U) {
            return false;
        }
        const uint64_t need = compute_total_floats(hdr);
        if (!weights_base || avail_floats < need) return false;

        cfg = hdr;
        const size_t V = hdr.vocab_size;
        const size_t D = hdr.d_model;
        const size_t FF = hdr.d_ff;
        const float* f = weights_base;

        tok_emb = f; f += V * D;
        dom_emb = f; f += static_cast<size_t>(hdr.n_domains) * D;
        layers.resize(hdr.n_layers);
        for (uint32_t l = 0; l < hdr.n_layers; ++l) {
            auto& lp = layers[l];
            lp.rms_att = f; f += D;
            lp.wq      = f; f += D * D;
            lp.wk      = f; f += D * D;
            lp.wv      = f; f += D * D;
            lp.wo      = f; f += D * D;
            lp.rms_ffn = f; f += D;
            lp.w_gate  = f; f += FF * D;
            lp.w_up    = f; f += FF * D;
            lp.w_down  = f; f += D * FF;
        }
        rms_final = f; f += D;
        out_emb   = f; f += V * D;
        out_bias  = f; f += V;
        loaded = true;
        return true;
    }

    // Incremental single-token causal forward step using KV-cache (O(L * (D^2 + pos*D)))
    void forward_step(uint16_t tok, uint32_t pos, uint32_t domain_idx, KvCache& kv, float* out_hidden) const noexcept {
        const size_t V = cfg.vocab_size;
        const size_t D = cfg.d_model;
        const size_t H = cfg.n_heads;
        const size_t DH = cfg.d_head;
        const size_t FF = cfg.d_ff;
        const uint32_t safe_tok = (tok < V) ? tok : 0U;
        const uint32_t safe_dom = (domain_idx < cfg.n_domains) ? domain_idx : 0U;
        const uint32_t clamped_pos = std::min(pos, cfg.max_ctx - 1U);

        std::vector<float> x(D), xn(D), q(D), att_out(D), proj(D), gate(FF), up(FF), ffn_mid(FF);
        std::vector<float> scores(static_cast<size_t>(clamped_pos) + 1U);

        const float* te = tok_emb + static_cast<size_t>(safe_tok) * D;
        const float* de = dom_emb + static_cast<size_t>(safe_dom) * D;
        for (size_t i = 0; i < D; ++i) x[i] = te[i] + 0.25f * de[i];

        const float inv_sqrt_dh = 1.0f / std::sqrt(static_cast<float>(DH));
        for (uint32_t l = 0; l < cfg.n_layers; ++l) {
            const auto& lp = layers[l];
            rmsnorm_forward(x.data(), lp.rms_att, xn.data(), D, cfg.rms_eps);

            float* k_cur = kv.k_slot(l, clamped_pos);
            float* v_cur = kv.v_slot(l, clamped_pos);
            matvec_avx2(lp.wq, xn.data(), q.data(), D, D);
            matvec_avx2(lp.wk, xn.data(), k_cur,    D, D);
            matvec_avx2(lp.wv, xn.data(), v_cur,    D, D);

            for (size_t h = 0; h < H; ++h) {
                apply_rope_inplace(q.data() + h * DH, DH, clamped_pos, cfg.rope_theta, false);
                apply_rope_inplace(k_cur    + h * DH, DH, clamped_pos, cfg.rope_theta, false);
            }

            std::fill(att_out.begin(), att_out.end(), 0.0f);
            for (size_t h = 0; h < H; ++h) {
                const float* qh = q.data() + h * DH;
                float max_s = -1e30f;
                for (uint32_t t = 0; t <= clamped_pos; ++t) {
                    const float* kh = kv.k_slot(l, t) + h * DH;
                    const float s = dot_avx2(qh, kh, DH) * inv_sqrt_dh;
                    scores[t] = s;
                    if (s > max_s) max_s = s;
                }
                float sum_e = 0.0f;
                for (uint32_t t = 0; t <= clamped_pos; ++t) {
                    const float e = std::exp(std::clamp(scores[t] - max_s, -40.0f, 0.0f));
                    scores[t] = e;
                    sum_e += e;
                }
                const float inv_e = (sum_e > 1e-12f) ? (1.0f / sum_e) : 1.0f;
                float* oh = att_out.data() + h * DH;
                for (uint32_t t = 0; t <= clamped_pos; ++t) {
                    const float w_att = scores[t] * inv_e;
                    const float* vh = kv.v_slot(l, t) + h * DH;
                    axpy_avx2(oh, vh, w_att, DH);
                }
            }

            matvec_avx2(lp.wo, att_out.data(), proj.data(), D, D);
            for (size_t i = 0; i < D; ++i) x[i] += proj[i];

            rmsnorm_forward(x.data(), lp.rms_ffn, xn.data(), D, cfg.rms_eps);
            matvec_avx2(lp.w_gate, xn.data(), gate.data(), FF, D);
            matvec_avx2(lp.w_up,   xn.data(), up.data(),   FF, D);
            for (size_t i = 0; i < FF; ++i) {
                ffn_mid[i] = (gate[i] * sigmoid_f(gate[i])) * up[i];
            }
            matvec_avx2(lp.w_down, ffn_mid.data(), proj.data(), D, FF);
            for (size_t i = 0; i < D; ++i) x[i] += proj[i];
        }

        rmsnorm_forward(x.data(), rms_final, out_hidden, D, cfg.rms_eps);
    }

    void hidden_to_probs(const float* hidden, float* out_probs, float temp_override = 0.0f) const noexcept {
        const size_t V = cfg.vocab_size;
        const size_t D = cfg.d_model;
        const float temp = (temp_override > 0.05f) ? temp_override : std::max(0.25f, cfg.out_temp);
        const float inv_t = 1.0f / temp;
        float max_z = -1e30f;
        for (size_t v = 0; v < V; ++v) {
            const float z = (dot_avx2(hidden, out_emb + v * D, D) + out_bias[v]) * inv_t;
            out_probs[v] = z;
            if (z > max_z) max_z = z;
        }
        float zsum = 0.0f;
        for (size_t v = 0; v < V; ++v) {
            const float e = std::exp(std::clamp(out_probs[v] - max_z, -45.0f, 0.0f));
            out_probs[v] = e;
            zsum += e;
        }
        const float inv_z = (zsum > 1e-12f) ? (1.0f / zsum) : 1.0f;
        for (size_t v = 0; v < V; ++v) {
            out_probs[v] = std::max(out_probs[v] * inv_z, 1e-12f);
        }
    }

    // Stateless causal evaluation over last min(ctx_len, max_ctx) tokens -> probability distribution over vocab
    bool eval_next_token_probs(const uint16_t* ctx_tokens,
                               size_t ctx_len,
                               uint32_t domain_idx,
                               float* out_probs,
                               float temp_override = 0.0f) const noexcept {
        if (!loaded || !ctx_tokens || ctx_len == 0U || !out_probs) return false;
        const size_t use_len = std::min<size_t>(ctx_len, cfg.max_ctx);
        const uint16_t* start = ctx_tokens + (ctx_len - use_len);

        KvCache kv;
        kv.init(cfg.n_layers, static_cast<uint32_t>(use_len), cfg.d_model);
        std::vector<float> h(cfg.d_model, 0.0f);
        for (size_t p = 0; p < use_len; ++p) {
            forward_step(start[p], static_cast<uint32_t>(p), domain_idx, kv, h.data());
        }
        hidden_to_probs(h.data(), out_probs, temp_override);
        return true;
    }

    // Exact full-vocab mean log-probability over targets[start_t .. T-1] conditioned on tokens[0 .. T-1]
    bool eval_sequence_avg_logprob(const uint16_t* tokens,
                                   const uint16_t* targets,
                                   size_t T,
                                   uint32_t domain_idx,
                                   double& out_avg_logp,
                                   size_t start_t = 0U,
                                   float temp_override = 1.0f) const noexcept {
        out_avg_logp = -20.0;
        if (!loaded || !tokens || !targets || T == 0U) return false;
        const size_t offset = (T > cfg.max_ctx) ? (T - cfg.max_ctx) : 0U;
        const size_t use_len = T - offset;
        const size_t eff_start = (start_t > offset) ? (start_t - offset) : 0U;
        if (eff_start >= use_len) return false;

        KvCache kv;
        kv.init(cfg.n_layers, static_cast<uint32_t>(use_len), cfg.d_model);
        std::vector<float> h(cfg.d_model, 0.0f);
        std::vector<float> probs(cfg.vocab_size, 0.0f);
        double sum_lp = 0.0;
        size_t cnt = 0U;
        for (size_t p = 0; p < use_len; ++p) {
            forward_step(tokens[offset + p], static_cast<uint32_t>(p), domain_idx, kv, h.data());
            if (p >= eff_start) {
                hidden_to_probs(h.data(), probs.data(), temp_override);
                const uint32_t yt = (targets[offset + p] < cfg.vocab_size) ? targets[offset + p] : 0U;
                sum_lp += std::log(std::max(static_cast<double>(probs[yt]), 1e-12));
                ++cnt;
            }
        }
        if (cnt == 0U) return false;
        out_avg_logp = sum_lp / static_cast<double>(cnt);
        return true;
    }
};

// Owned trainable model with exact analytical backpropagation + AdamW optimizer
struct TrainableTransformerV3 {
    RvTransformerV3Header cfg{};
    std::vector<float> weights;
    std::vector<float> m1; // AdamW 1st moment
    std::vector<float> m2; // AdamW 2nd moment
    uint64_t opt_step{0ULL};

    void init(const RvTransformerV3Header& c, uint64_t seed = 20261119ULL) {
        cfg = c;
        cfg.magic = RVT3_MAGIC;
        cfg.version = RVT3_VERSION;
        cfg.total_floats = compute_total_floats(cfg);
        weights.assign(static_cast<size_t>(cfg.total_floats), 0.0f);
        m1.assign(weights.size(), 0.0f);
        m2.assign(weights.size(), 0.0f);
        opt_step = 0ULL;

        std::mt19937_64 rng(seed);
        auto fill_n = [&](float* p, size_t n, float sd) {
            std::normal_distribution<float> nd(0.0f, sd);
            for (size_t i = 0; i < n; ++i) p[i] = nd(rng);
        };

        const size_t V = cfg.vocab_size;
        const size_t D = cfg.d_model;
        const size_t FF = cfg.d_ff;
        const float sd_emb = 0.04f;
        const float sd_lin = 1.0f / std::sqrt(static_cast<float>(D));
        const float sd_proj = sd_lin / std::sqrt(2.0f * static_cast<float>(cfg.n_layers));

        float* f = weights.data();
        fill_n(f, V * D, sd_emb); f += V * D;
        fill_n(f, static_cast<size_t>(cfg.n_domains) * D, sd_emb * 0.5f); f += static_cast<size_t>(cfg.n_domains) * D;
        for (uint32_t l = 0; l < cfg.n_layers; ++l) {
            std::fill(f, f + D, 1.0f); f += D; // rms_att
            fill_n(f, D * D, sd_lin);  f += D * D; // wq
            fill_n(f, D * D, sd_lin);  f += D * D; // wk
            fill_n(f, D * D, sd_lin);  f += D * D; // wv
            fill_n(f, D * D, sd_proj); f += D * D; // wo
            std::fill(f, f + D, 1.0f); f += D; // rms_ffn
            fill_n(f, FF * D, sd_lin);  f += FF * D; // w_gate
            fill_n(f, FF * D, sd_lin);  f += FF * D; // w_up
            fill_n(f, D * FF, sd_proj); f += D * FF; // w_down
        }
        std::fill(f, f + D, 1.0f); f += D; // rms_final
        fill_n(f, V * D, sd_emb);  f += V * D; // out_emb
        std::fill(f, f + V, 0.0f); f += V; // out_bias
    }

    TransformerV3View view() const noexcept {
        TransformerV3View v;
        (void)v.bind_from_memory(cfg, weights.data(), weights.size());
        return v;
    }

    void map_mut_pointers(std::vector<float>& buf,
                          float*& tok_emb, float*& dom_emb,
                          std::vector<LayerMutPointers>& layers,
                          float*& rms_final, float*& out_emb, float*& out_bias) const noexcept {
        const size_t V = cfg.vocab_size;
        const size_t D = cfg.d_model;
        const size_t FF = cfg.d_ff;
        float* f = buf.data();
        tok_emb = f; f += V * D;
        dom_emb = f; f += static_cast<size_t>(cfg.n_domains) * D;
        layers.resize(cfg.n_layers);
        for (uint32_t l = 0; l < cfg.n_layers; ++l) {
            auto& lp = layers[l];
            lp.rms_att = f; f += D;
            lp.wq      = f; f += D * D;
            lp.wk      = f; f += D * D;
            lp.wv      = f; f += D * D;
            lp.wo      = f; f += D * D;
            lp.rms_ffn = f; f += D;
            lp.w_gate  = f; f += FF * D;
            lp.w_up    = f; f += FF * D;
            lp.w_down  = f; f += D * FF;
        }
        rms_final = f; f += D;
        out_emb   = f; f += V * D;
        out_bias  = f; f += V;
    }

    // Exact analytical forward + backward pass over a causal sequence `tokens[0..T-1]` predicting `targets[0..T-1]`.
    // If `noise_lut` is provided and `n_neg > 0`, uses unbiased Sampled Softmax for ultra-fast CPU training;
    // otherwise computes exact full-vocabulary Cross-Entropy (used for exact gradient checking and small-vocab tests).
    double forward_backward_sequence(const uint16_t* tokens,
                                     const uint16_t* targets,
                                     size_t T,
                                     uint32_t domain_idx,
                                     std::vector<float>& grads,
                                     const std::vector<uint16_t>* noise_lut = nullptr,
                                     const std::vector<float>* noise_log_q = nullptr,
                                     uint32_t n_neg = 0U,
                                     uint64_t* rng_state = nullptr,
                                     float sample_weight = 1.0f,
                                     size_t loss_start_t = 0U) const {
        if (T == 0U || T > cfg.max_ctx) return 0.0;
        const size_t V = cfg.vocab_size;
        const size_t D = cfg.d_model;
        const size_t H = cfg.n_heads;
        const size_t DH = cfg.d_head;
        const size_t FF = cfg.d_ff;
        const size_t L = cfg.n_layers;
        const uint32_t safe_dom = (domain_idx < cfg.n_domains) ? domain_idx : 0U;

        const TransformerV3View vw = view();
        float *g_tok = nullptr, *g_dom = nullptr, *g_rmsf = nullptr, *g_oute = nullptr, *g_outb = nullptr;
        std::vector<LayerMutPointers> gl;
        map_mut_pointers(grads, g_tok, g_dom, gl, g_rmsf, g_oute, g_outb);

        // Activation caches per layer
        std::vector<std::vector<float>> x_in(L, std::vector<float>(T * D, 0.0f));
        std::vector<std::vector<float>> xn_att(L, std::vector<float>(T * D, 0.0f));
        std::vector<std::vector<float>> inv_rms_att(L, std::vector<float>(T, 0.0f));
        std::vector<std::vector<float>> Q(L, std::vector<float>(T * D, 0.0f));
        std::vector<std::vector<float>> K(L, std::vector<float>(T * D, 0.0f));
        std::vector<std::vector<float>> Vv(L, std::vector<float>(T * D, 0.0f));
        std::vector<std::vector<float>> att_p(L, std::vector<float>(H * T * T, 0.0f));
        std::vector<std::vector<float>> att_out(L, std::vector<float>(T * D, 0.0f));
        std::vector<std::vector<float>> x_mid(L, std::vector<float>(T * D, 0.0f));
        std::vector<std::vector<float>> xn_ffn(L, std::vector<float>(T * D, 0.0f));
        std::vector<std::vector<float>> inv_rms_ffn(L, std::vector<float>(T, 0.0f));
        std::vector<std::vector<float>> gate_pre(L, std::vector<float>(T * FF, 0.0f));
        std::vector<std::vector<float>> up_pre(L, std::vector<float>(T * FF, 0.0f));
        std::vector<std::vector<float>> ffn_mid(L, std::vector<float>(T * FF, 0.0f));

        std::vector<float> x_cur(T * D, 0.0f);
        const float* de = vw.dom_emb + static_cast<size_t>(safe_dom) * D;
        for (size_t t = 0; t < T; ++t) {
            const uint32_t tk = (tokens[t] < V) ? tokens[t] : 0U;
            const float* te = vw.tok_emb + static_cast<size_t>(tk) * D;
            for (size_t i = 0; i < D; ++i) x_cur[t * D + i] = te[i] + 0.25f * de[i];
        }

        const float inv_sqrt_dh = 1.0f / std::sqrt(static_cast<float>(DH));
        std::vector<float> tmp_d(D);
        for (size_t l = 0; l < L; ++l) {
            const auto& lp = vw.layers[l];
            x_in[l] = x_cur;
            for (size_t t = 0; t < T; ++t) {
                rmsnorm_forward(&x_in[l][t * D], lp.rms_att, &xn_att[l][t * D], D, cfg.rms_eps, &inv_rms_att[l][t]);
                matvec_avx2(lp.wq, &xn_att[l][t * D], &Q[l][t * D],  D, D);
                matvec_avx2(lp.wk, &xn_att[l][t * D], &K[l][t * D],  D, D);
                matvec_avx2(lp.wv, &xn_att[l][t * D], &Vv[l][t * D], D, D);
                for (size_t h = 0; h < H; ++h) {
                    apply_rope_inplace(&Q[l][t * D + h * DH], DH, t, cfg.rope_theta, false);
                    apply_rope_inplace(&K[l][t * D + h * DH], DH, t, cfg.rope_theta, false);
                }
            }

            for (size_t h = 0; h < H; ++h) {
                for (size_t t = 0; t < T; ++t) {
                    const float* qh = &Q[l][t * D + h * DH];
                    float* prow = &att_p[l][(h * T + t) * T];
                    float max_s = -1e30f;
                    for (size_t s = 0; s <= t; ++s) {
                        const float sc = dot_avx2(qh, &K[l][s * D + h * DH], DH) * inv_sqrt_dh;
                        prow[s] = sc;
                        if (sc > max_s) max_s = sc;
                    }
                    float sum_e = 0.0f;
                    for (size_t s = 0; s <= t; ++s) {
                        const float e = std::exp(std::clamp(prow[s] - max_s, -40.0f, 0.0f));
                        prow[s] = e;
                        sum_e += e;
                    }
                    const float inv_e = (sum_e > 1e-12f) ? (1.0f / sum_e) : 1.0f;
                    float* oh = &att_out[l][t * D + h * DH];
                    for (size_t s = 0; s <= t; ++s) {
                        prow[s] *= inv_e;
                        axpy_avx2(oh, &Vv[l][s * D + h * DH], prow[s], DH);
                    }
                }
            }

            for (size_t t = 0; t < T; ++t) {
                matvec_avx2(lp.wo, &att_out[l][t * D], tmp_d.data(), D, D);
                for (size_t i = 0; i < D; ++i) x_mid[l][t * D + i] = x_in[l][t * D + i] + tmp_d[i];

                rmsnorm_forward(&x_mid[l][t * D], lp.rms_ffn, &xn_ffn[l][t * D], D, cfg.rms_eps, &inv_rms_ffn[l][t]);
                matvec_avx2(lp.w_gate, &xn_ffn[l][t * D], &gate_pre[l][t * FF], FF, D);
                matvec_avx2(lp.w_up,   &xn_ffn[l][t * D], &up_pre[l][t * FF],   FF, D);
                for (size_t i = 0; i < FF; ++i) {
                    const float gv = gate_pre[l][t * FF + i];
                    ffn_mid[l][t * FF + i] = (gv * sigmoid_f(gv)) * up_pre[l][t * FF + i];
                }
                matvec_avx2(lp.w_down, &ffn_mid[l][t * FF], tmp_d.data(), D, FF);
                for (size_t i = 0; i < D; ++i) x_cur[t * D + i] = x_mid[l][t * D + i] + tmp_d[i];
            }
        }

        // Final RMSNorm + Output Head + Cross-Entropy / Contrastive DPO Loss
        std::vector<float> h_final(T * D, 0.0f);
        std::vector<float> inv_rms_final(T, 0.0f);
        std::vector<float> dh_final(T * D, 0.0f);
        const size_t active_T = (T > loss_start_t) ? (T - loss_start_t) : 1U;
        const float inv_T = sample_weight / static_cast<float>(active_T);
        double total_loss = 0.0;

        auto next_u64 = [&]() noexcept -> uint64_t {
            uint64_t x = (rng_state ? *rng_state : 0x9E3779B97F4A7C15ULL);
            x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
            if (rng_state) *rng_state = x;
            return x * 2685821657736338717ULL;
        };

        const bool use_sampled = (noise_lut != nullptr && !noise_lut->empty() &&
                                  noise_log_q != nullptr && noise_log_q->size() >= V && n_neg > 0U);
        std::vector<uint32_t> cand_ids;
        std::vector<float> cand_logits;
        if (use_sampled) {
            cand_ids.resize(1U + n_neg);
            cand_logits.resize(1U + n_neg);
        } else {
            cand_logits.resize(V);
        }

        for (size_t t = 0; t < T; ++t) {
            rmsnorm_forward(&x_cur[t * D], vw.rms_final, &h_final[t * D], D, cfg.rms_eps, &inv_rms_final[t]);
            if (t < loss_start_t || t >= loss_start_t + active_T) continue;
            const uint32_t y_true = (targets[t] < V) ? targets[t] : 0U;
            const float* ht = &h_final[t * D];
            float* dht = &dh_final[t * D];

            if (use_sampled) {
                const float log_k = std::log(static_cast<float>(n_neg));
                cand_ids[0] = y_true;
                for (uint32_t c = 0; c < n_neg; ++c) {
                    const uint32_t idx = static_cast<uint32_t>(next_u64() & (noise_lut->size() - 1U));
                    uint32_t neg = (*noise_lut)[idx];
                    if (neg == y_true) neg = (neg + 1U) % static_cast<uint32_t>(V);
                    cand_ids[1U + c] = neg;
                }
                float max_z = -1e30f;
                for (size_t c = 0; c < cand_ids.size(); ++c) {
                    const uint32_t id = cand_ids[c];
                    const float z = dot_avx2(ht, vw.out_emb + static_cast<size_t>(id) * D, D) + vw.out_bias[id]
                                    - ((*noise_log_q)[id] + log_k);
                    cand_logits[c] = z;
                    if (z > max_z) max_z = z;
                }
                float zsum = 0.0f;
                for (size_t c = 0; c < cand_ids.size(); ++c) {
                    const float e = std::exp(std::clamp(cand_logits[c] - max_z, -40.0f, 0.0f));
                    cand_logits[c] = e;
                    zsum += e;
                }
                const float inv_z = (zsum > 1e-12f) ? (1.0f / zsum) : 1.0f;
                const float p_pos = std::max(cand_logits[0] * inv_z, 1e-12f);
                total_loss += -std::log(p_pos);

                for (size_t c = 0; c < cand_ids.size(); ++c) {
                    const uint32_t id = cand_ids[c];
                    const float p = cand_logits[c] * inv_z;
                    const float dz = (p - (c == 0U ? 1.0f : 0.0f)) * inv_T;
                    g_outb[id] += dz;
                    axpy_avx2(dht, vw.out_emb + static_cast<size_t>(id) * D, dz, D);
                    axpy_avx2(g_oute + static_cast<size_t>(id) * D, ht, dz, D);
                }
            } else {
                float max_z = -1e30f;
                for (size_t v = 0; v < V; ++v) {
                    const float z = dot_avx2(ht, vw.out_emb + v * D, D) + vw.out_bias[v];
                    cand_logits[v] = z;
                    if (z > max_z) max_z = z;
                }
                float zsum = 0.0f;
                for (size_t v = 0; v < V; ++v) {
                    const float e = std::exp(std::clamp(cand_logits[v] - max_z, -40.0f, 0.0f));
                    cand_logits[v] = e;
                    zsum += e;
                }
                const float inv_z = (zsum > 1e-12f) ? (1.0f / zsum) : 1.0f;
                const float p_pos = std::max(cand_logits[y_true] * inv_z, 1e-12f);
                total_loss += -std::log(p_pos);

                for (size_t v = 0; v < V; ++v) {
                    const float p = cand_logits[v] * inv_z;
                    const float dz = (p - (v == y_true ? 1.0f : 0.0f)) * inv_T;
                    g_outb[v] += dz;
                    axpy_avx2(dht, vw.out_emb + v * D, dz, D);
                    axpy_avx2(g_oute + v * D, ht, dz, D);
                }
            }
        }

        // Backward through final RMSNorm
        std::vector<float> dx_cur(T * D, 0.0f);
        for (size_t t = 0; t < T; ++t) {
            rmsnorm_backward(&x_cur[t * D], vw.rms_final, inv_rms_final[t],
                             &dh_final[t * D], &dx_cur[t * D], g_rmsf, D);
        }

        // Backward through Transformer blocks (reverse order L-1 .. 0)
        std::vector<float> dffn_mid(FF), dgate(FF), dup(FF), dxn(D);
        std::vector<float> dQ(T * D), dK(T * D), dV(T * D), datt_out(T * D), dx_prev(T * D);
        std::vector<float> dP(T), dS(T);

        for (size_t l_rev = 0; l_rev < L; ++l_rev) {
            const size_t l = L - 1U - l_rev;
            const auto& lp = vw.layers[l];
            auto& glp = gl[l];

            // 1) FFN residual block backward
            std::vector<float> dx_mid = dx_cur; // residual branch
            for (size_t t = 0; t < T; ++t) {
                std::fill(dffn_mid.begin(), dffn_mid.end(), 0.0f);
                matvec_backward(lp.w_down, &ffn_mid[l][t * FF], &dx_cur[t * D], dffn_mid.data(), glp.w_down, D, FF);
                for (size_t i = 0; i < FF; ++i) {
                    const float gv = gate_pre[l][t * FF + i];
                    const float uv = up_pre[l][t * FF + i];
                    const float sg = sigmoid_f(gv);
                    const float silu = gv * sg;
                    const float dsilu = sg * (1.0f + gv * (1.0f - sg));
                    dgate[i] = dffn_mid[i] * uv * dsilu;
                    dup[i]   = dffn_mid[i] * silu;
                }
                std::fill(dxn.begin(), dxn.end(), 0.0f);
                matvec_backward(lp.w_gate, &xn_ffn[l][t * D], dgate.data(), dxn.data(), glp.w_gate, FF, D);
                matvec_backward(lp.w_up,   &xn_ffn[l][t * D], dup.data(),   dxn.data(), glp.w_up,   FF, D);
                rmsnorm_backward(&x_mid[l][t * D], lp.rms_ffn, inv_rms_ffn[l][t],
                                 dxn.data(), &dx_mid[t * D], glp.rms_ffn, D);
            }

            // 2) Attention residual block backward
            dx_prev = dx_mid; // residual branch
            std::fill(datt_out.begin(), datt_out.end(), 0.0f);
            for (size_t t = 0; t < T; ++t) {
                matvec_backward(lp.wo, &att_out[l][t * D], &dx_mid[t * D], &datt_out[t * D], glp.wo, D, D);
            }

            std::fill(dQ.begin(), dQ.end(), 0.0f);
            std::fill(dK.begin(), dK.end(), 0.0f);
            std::fill(dV.begin(), dV.end(), 0.0f);

            for (size_t h = 0; h < H; ++h) {
                for (size_t t = 0; t < T; ++t) {
                    const float* doh = &datt_out[t * D + h * DH];
                    const float* prow = &att_p[l][(h * T + t) * T];
                    float sum_p_dp = 0.0f;
                    for (size_t s = 0; s <= t; ++s) {
                        const float dp = dot_avx2(doh, &Vv[l][s * D + h * DH], DH);
                        dP[s] = dp;
                        sum_p_dp += prow[s] * dp;
                        axpy_avx2(&dV[s * D + h * DH], doh, prow[s], DH);
                    }
                    float* dqh = &dQ[t * D + h * DH];
                    const float* qh = &Q[l][t * D + h * DH];
                    for (size_t s = 0; s <= t; ++s) {
                        const float ds = prow[s] * (dP[s] - sum_p_dp) * inv_sqrt_dh;
                        axpy_avx2(dqh, &K[l][s * D + h * DH], ds, DH);
                        axpy_avx2(&dK[s * D + h * DH], qh, ds, DH);
                    }
                }
            }

            // Exact inverse RoPE + Q/K/V projections + RMSNorm backward
            for (size_t t = 0; t < T; ++t) {
                for (size_t h = 0; h < H; ++h) {
                    apply_rope_inplace(&dQ[t * D + h * DH], DH, t, cfg.rope_theta, true);
                    apply_rope_inplace(&dK[t * D + h * DH], DH, t, cfg.rope_theta, true);
                }
                std::fill(dxn.begin(), dxn.end(), 0.0f);
                matvec_backward(lp.wq, &xn_att[l][t * D], &dQ[t * D], dxn.data(), glp.wq, D, D);
                matvec_backward(lp.wk, &xn_att[l][t * D], &dK[t * D], dxn.data(), glp.wk, D, D);
                matvec_backward(lp.wv, &xn_att[l][t * D], &dV[t * D], dxn.data(), glp.wv, D, D);
                rmsnorm_backward(&x_in[l][t * D], lp.rms_att, inv_rms_att[l][t],
                                 dxn.data(), &dx_prev[t * D], glp.rms_att, D);
            }
            dx_cur.swap(dx_prev);
        }

        // Backward into token + domain embeddings
        float* g_de = g_dom + static_cast<size_t>(safe_dom) * D;
        for (size_t t = 0; t < T; ++t) {
            const uint32_t tk = (tokens[t] < V) ? tokens[t] : 0U;
            float* g_te = g_tok + static_cast<size_t>(tk) * D;
            const float* dxt = &dx_cur[t * D];
            for (size_t i = 0; i < D; ++i) {
                g_te[i] += dxt[i];
                g_de[i] += 0.25f * dxt[i];
            }
        }
        return total_loss / static_cast<double>(active_T);
    }

    void adamw_step(const std::vector<float>& grads, float lr, float weight_decay = 0.01f,
                    float beta1 = 0.9f, float beta2 = 0.999f, float eps = 1e-8f, float max_norm = 1.0f) {
        ++opt_step;
        double norm_sq = 0.0;
        for (size_t i = 0; i < grads.size(); ++i) norm_sq += static_cast<double>(grads[i]) * static_cast<double>(grads[i]);
        const double norm = std::sqrt(norm_sq);
        const float clip = (max_norm > 0.0f && norm > max_norm) ? static_cast<float>(max_norm / norm) : 1.0f;

        const float bc1 = 1.0f - std::pow(beta1, static_cast<float>(opt_step));
        const float bc2 = 1.0f - std::pow(beta2, static_cast<float>(opt_step));
        const float step_lr = lr / bc1;
        const float inv_bc2 = 1.0f / bc2;

        for (size_t i = 0; i < weights.size(); ++i) {
            const float g = grads[i] * clip;
            m1[i] = beta1 * m1[i] + (1.0f - beta1) * g;
            m2[i] = beta2 * m2[i] + (1.0f - beta2) * (g * g);
            const float v_hat = m2[i] * inv_bc2;
            weights[i] *= (1.0f - lr * weight_decay);
            weights[i] -= step_lr * (m1[i] / (std::sqrt(v_hat) + eps));
        }
    }
};

} // namespace Raven::TransformerV3
