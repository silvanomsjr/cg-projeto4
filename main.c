/*
 * visualizer.c - Visualizador de espectro de áudio em C + OpenGL
 *
 * Pipeline:
 *   1. miniaudio captura áudio (loopback/microfone) em um callback separado
 *   2. As amostras vão para um buffer circular simples protegido por mutex
 *   3. A cada frame, copiamos o buffer, aplicamos janela de Hann + FFT
 *   4. As magnitudes viram alturas de barras desenhadas com OpenGL (modo
 * imediato)
 *
 * Build: (make && ./visualizer)
 */

#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include "fft.h"

#include <GLFW/glfw3.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#define FFT_SIZE 1024 /* precisa ser potência de 2 */
#define NUM_BARS 64   /* quantas barras desenhamos (agrupando bins) */
#define SAMPLE_RATE 44100

/* ---- Estado global compartilhado entre thread de áudio e thread principal
 * ---- */
static float g_audio_buffer[FFT_SIZE];
static pthread_mutex_t g_audio_mutex = PTHREAD_MUTEX_INITIALIZER;

/* Suavização das barras entre frames (evita "tremedeira") */
static float g_bar_heights[NUM_BARS] = {0};

/* ---- Modo 1: captura ao vivo (microfone) ---- */
static void capture_callback(ma_device *device, void *output, const void *input,
                             ma_uint32 frame_count) {
  (void)output;
  const float *in = (const float *)input;
  ma_uint32 channels = device->capture.channels;

  pthread_mutex_lock(&g_audio_mutex);
  /* desloca o buffer antigo e insere as amostras novas no final (mono, pega
   * canal 0) */
  ma_uint32 n = frame_count < FFT_SIZE ? frame_count : FFT_SIZE;
  memmove(g_audio_buffer, g_audio_buffer + n, (FFT_SIZE - n) * sizeof(float));
  for (ma_uint32 i = 0; i < n; i++) {
    g_audio_buffer[FFT_SIZE - n + i] = in[i * channels];
  }
  pthread_mutex_unlock(&g_audio_mutex);
}

/* ---- Modo 2: tocar um arquivo de música e visualizar o que está sendo tocado
 * ---- O decoder é passado via device->pUserData. A cada bloco pedido pelo
 * device, lemos do decoder pro buffer de saída (isso é o que efetivamente toca
 * no alto-falante) e, ao mesmo tempo, copiamos essas mesmas amostras pro buffer
 * que alimenta a FFT.
 */
static void playback_callback(ma_device *device, void *output,
                              const void *input, ma_uint32 frame_count) {
  (void)input;
  ma_decoder *decoder = (ma_decoder *)device->pUserData;
  ma_uint32 channels = device->playback.channels;
  float *out = (float *)output;

  ma_uint64 framesRead = 0;
  ma_decoder_read_pcm_frames(decoder, out, frame_count, &framesRead);

  /* chegou ao fim do arquivo: volta pro início (loop) e completa o bloco */
  if (framesRead < frame_count) {
    ma_decoder_seek_to_pcm_frame(decoder, 0);
    ma_uint64 framesRead2 = 0;
    ma_decoder_read_pcm_frames(decoder, out + framesRead * channels,
                               frame_count - framesRead, &framesRead2);
    framesRead += framesRead2;
  }

  /* alimenta o buffer de visualização com o que acabou de ser enviado ao áudio
   */
  pthread_mutex_lock(&g_audio_mutex);
  ma_uint32 n = frame_count < FFT_SIZE ? frame_count : FFT_SIZE;
  memmove(g_audio_buffer, g_audio_buffer + n, (FFT_SIZE - n) * sizeof(float));
  for (ma_uint32 i = 0; i < n; i++) {
    g_audio_buffer[FFT_SIZE - n + i] = out[i * channels];
  }
  pthread_mutex_unlock(&g_audio_mutex);
}

/* ---- Desenha uma barra retangular usando OpenGL modo imediato ---- */
static void draw_bar(float x, float width, float height, float r, float g,
                     float b) {
  glColor3f(r, g, b);
  glBegin(GL_QUADS);
  glVertex2f(x, -1.0f);
  glVertex2f(x + width, -1.0f);
  glVertex2f(x + width, -1.0f + height);
  glVertex2f(x, -1.0f + height);
  glEnd();
}

int main(int argc, char **argv) {
  const char *audio_file = (argc > 1) ? argv[1] : NULL;

  /*  1. Inicializa áudio: arquivo (playback) ou microfone (captura) */
  ma_decoder decoder; /* só é usado no modo arquivo */
  ma_device device;
  ma_device_config config;

  if (audio_file) {
    ma_decoder_config decoder_config =
        ma_decoder_config_init(ma_format_f32, 2, SAMPLE_RATE);
    if (ma_decoder_init_file(audio_file, &decoder_config, &decoder) !=
        MA_SUCCESS) {
      fprintf(stderr, "Falha ao abrir arquivo de audio: %s\n", audio_file);
      fprintf(stderr, "Formatos suportados: WAV, MP3, FLAC\n");
      return 1;
    }

    config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_f32;
    config.playback.channels = 2;
    config.sampleRate = SAMPLE_RATE;
    config.dataCallback = playback_callback;
    config.pUserData = &decoder;
  } else {
    config = ma_device_config_init(ma_device_type_capture);
    config.capture.format = ma_format_f32;
    config.capture.channels = 2;
    config.sampleRate = SAMPLE_RATE;
    config.dataCallback = capture_callback;
  }

  if (ma_device_init(NULL, &config, &device) != MA_SUCCESS) {
    fprintf(stderr, "Falha ao inicializar dispositivo de audio\n");
    if (audio_file)
      ma_decoder_uninit(&decoder);
    return 1;
  }
  if (ma_device_start(&device) != MA_SUCCESS) {
    fprintf(stderr, "Falha ao iniciar audio\n");
    ma_device_uninit(&device);
    if (audio_file)
      ma_decoder_uninit(&decoder);
    return 1;
  }

  if (audio_file) {
    printf("Tocando: %s\n", audio_file);
  } else {
    printf("Capturando audio de: %s\n", device.capture.name);
    printf("(dica: passe um arquivo como argumento pra tocar uma musica: "
           "./visualizer musica.mp3)\n");
  }

  /* ---------- 2. Inicializa janela + contexto OpenGL ---------- */
  if (!glfwInit()) {
    fprintf(stderr, "Falha ao iniciar GLFW\n");
    return 1;
  }

  char window_title[512];
  if (audio_file) {
    snprintf(window_title, sizeof(window_title), "Visualizer C + OpenGL - %s",
             audio_file);
  } else {
    snprintf(window_title, sizeof(window_title),
             "Visualizer C + OpenGL - microfone");
  }
  GLFWwindow *window = glfwCreateWindow(1000, 500, window_title, NULL, NULL);
  if (!window) {
    fprintf(stderr, "Falha ao criar janela\n");
    glfwTerminate();
    return 1;
  }
  glfwMakeContextCurrent(window);
  glfwSwapInterval(1); /* v-sync */

  /*  3. Loop principal  */
  complex_t fft_buf[FFT_SIZE];
  float mags[FFT_SIZE / 2];
  float local_samples[FFT_SIZE];

  while (!glfwWindowShouldClose(window)) {
    /* copia amostras de forma thread-safe */
    pthread_mutex_lock(&g_audio_mutex);
    memcpy(local_samples, g_audio_buffer, sizeof(local_samples));
    pthread_mutex_unlock(&g_audio_mutex);

    /* aplica janela e roda a FFT */
    fft_apply_hann_window(local_samples, FFT_SIZE);
    for (int i = 0; i < FFT_SIZE; i++) {
      fft_buf[i].re = local_samples[i];
      fft_buf[i].im = 0.0f;
    }
    fft_compute(fft_buf, FFT_SIZE);
    fft_magnitudes(fft_buf, FFT_SIZE, mags);

    /* agrupa os bins de frequência em NUM_BARS barras (escala log,
       porque o ouvido humano percebe frequência de forma logarítmica) */
    int usable_bins = FFT_SIZE / 2;
    for (int bar = 0; bar < NUM_BARS; bar++) {
      float t0 = (float)bar / NUM_BARS;
      float t1 = (float)(bar + 1) / NUM_BARS;
      int bin_start = (int)(powf(t0, 2.0f) * usable_bins);
      int bin_end = (int)(powf(t1, 2.0f) * usable_bins);
      if (bin_end <= bin_start)
        bin_end = bin_start + 1;
      if (bin_end > usable_bins)
        bin_end = usable_bins;

      float sum = 0.0f;
      for (int i = bin_start; i < bin_end; i++)
        sum += mags[i];
      float avg = sum / (float)(bin_end - bin_start);

      float target = avg * 0.6f; /* fator de escala visual */
      if (target > 2.0f)
        target = 2.0f;

      /* suavização: interpola entre altura antiga e nova (evita tremedeira) */
      g_bar_heights[bar] = g_bar_heights[bar] * 0.75f + target * 0.25f;
    }

    /*  render  */
    int fb_w, fb_h;
    glfwGetFramebufferSize(window, &fb_w, &fb_h);
    glViewport(0, 0, fb_w, fb_h);
    glClearColor(0.05f, 0.05f, 0.08f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    float bar_width = 2.0f / NUM_BARS;
    for (int bar = 0; bar < NUM_BARS; bar++) {
      float x = -1.0f + bar * bar_width;
      float h = g_bar_heights[bar];
      /* cor varia com a altura: grave/fraco = azul, agudo/forte = vermelho */
      float r = h;
      float gcol = 0.4f + h * 0.3f;
      float b = 1.0f - h * 0.5f;
      draw_bar(x, bar_width * 0.9f, h, r, gcol, b);
    }

    glfwSwapBuffers(window);
    glfwPollEvents();
  }

  /*  4. Limpeza */
  ma_device_uninit(&device);
  if (audio_file)
    ma_decoder_uninit(&decoder);
  glfwDestroyWindow(window);
  glfwTerminate();
  return 0;
}
