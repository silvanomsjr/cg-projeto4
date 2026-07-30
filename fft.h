/*
 * fft.h - FFT radix-2 (Cooley-Tukey)
 * N precisa ser potência de 2.
 */
#ifndef FFT_H
#define FFT_H

#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct {
  float re;
  float im;
} complex_t;

/* Bit-reversal in-place, necessário para o algoritmo iterativo */
static void fft_bit_reverse(complex_t *buf, int n) {
  int j = 0;
  for (int i = 0; i < n - 1; i++) {
    if (i < j) {
      complex_t tmp = buf[i];
      buf[i] = buf[j];
      buf[j] = tmp;
    }
    int m = n >> 1;
    while (m >= 1 && j >= m) {
      j -= m;
      m >>= 1;
    }
    j += m;
  }
}

/* FFT iterativa in-place. buf deve ter tamanho n (potência de 2). */
static void fft_compute(complex_t *buf, int n) {
  fft_bit_reverse(buf, n);

  for (int len = 2; len <= n; len <<= 1) {
    float ang = -2.0f * (float)M_PI / (float)len;
    complex_t wlen = {cosf(ang), sinf(ang)};
    for (int i = 0; i < n; i += len) {
      complex_t w = {1.0f, 0.0f};
      for (int k = 0; k < len / 2; k++) {
        complex_t u = buf[i + k];
        complex_t v;
        v.re = buf[i + k + len / 2].re * w.re - buf[i + k + len / 2].im * w.im;
        v.im = buf[i + k + len / 2].re * w.im + buf[i + k + len / 2].im * w.re;

        buf[i + k].re = u.re + v.re;
        buf[i + k].im = u.im + v.im;
        buf[i + k + len / 2].re = u.re - v.re;
        buf[i + k + len / 2].im = u.im - v.im;

        float new_w_re = w.re * wlen.re - w.im * wlen.im;
        float new_w_im = w.re * wlen.im + w.im * wlen.re;
        w.re = new_w_re;
        w.im = new_w_im;
      }
    }
  }
}

/* Janela de Hann - reduz "vazamento espectral" (spectral leakage) */
static void fft_apply_hann_window(float *samples, int n) {
  for (int i = 0; i < n; i++) {
    float mult = 0.5f * (1.0f - cosf(2.0f * (float)M_PI * i / (float)(n - 1)));
    samples[i] *= mult;
  }
}

/* Calcula magnitude (em escala log, mais parecida com percepção humana) por bin
 */
static void fft_magnitudes(const complex_t *buf, int n, float *out_mags) {
  int half = n / 2; /* só metade dos bins é útil (simetria do sinal real) */
  for (int i = 0; i < half; i++) {
    float mag = sqrtf(buf[i].re * buf[i].re + buf[i].im * buf[i].im);
    /* normaliza e aplica log para comprimir a faixa dinâmica */
    out_mags[i] = log10f(1.0f + mag);
  }
}

#endif /* FFT_H */
