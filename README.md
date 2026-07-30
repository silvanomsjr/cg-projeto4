# Visualizer de Música em C + OpenGL

Visualizador de espectro de áudio (tipo equalizador de barras) usando apenas
C e OpenGL. Captura áudio real do sistema, calcula a FFT e desenha as barras
na tela em tempo real.

## Como funciona (pipeline)

```
microfone/áudio do sistema (miniaudio)
        │
        ▼
buffer circular (thread de áudio, protegido por mutex)
        │
        ▼
janela de Hann + FFT própria (fft.h)
        │
        ▼
agrupamento em N barras (escala logarítmica)
        │
        ▼
OpenGL desenha retângulos (main.c, glBegin/glEnd)
```

## Arquivos

- `main.c` — loop principal: captura/decodificação de áudio, chamada da FFT, renderização
- `fft.h` — implementação própria da FFT (Cooley-Tukey radix-2), sem
  dependências externas como FFTW
- `miniaudio.h` — biblioteca single-header para captura de áudio
  (https://github.com/mackron/miniaudio), já incluída no projeto
- `Makefile` — build

## Dependências de sistema

No Ubuntu/Debian:

```bash
sudo apt install build-essential libglfw3-dev libgl1-mesa-dev libasound2-dev
```

(No Windows/macOS, troque `-lasound` no Makefile pelo backend de áudio nativo
que a miniaudio já detecta sozinha — nesses sistemas nem precisa dessa flag,
o ALSA é específico de Linux.)

## Compilar

```bash
make
```

## Rodar — dois modos

**1. Tocando um arquivo de música** (o que você pediu): passe o caminho do
arquivo como argumento. O programa decodifica, toca no alto-falante e
visualiza exatamente o que está sendo reproduzido:

```bash
./visualizer caminho/para/musica.mp3
```

Formatos suportados nativamente pelo miniaudio (sem libs extras): **WAV,
MP3 e FLAC**. Ao chegar no fim do arquivo, ele volta pro início automaticamente
(loop contínuo).

**2. Microfone** (comportamento original, sem argumentos):

```bash
./visualizer
```

> Nota: em muitas distros Linux, se você quiser visualizar o som que está
> tocando nos alto-falantes de outro programa (não um arquivo tocado por
> este visualizer), precisa selecionar um dispositivo de "monitor"
> (loopback) do PulseAudio/PipeWire como fonte padrão de captura — isso é
> configuração do sistema, não do código.

## Pra onde evoluir a partir daqui

1. **Trocar modo imediato por shaders** — `glBegin/glEnd` é OpenGL antigo
   (deprecated no core profile). O próximo passo natural é migrar pra VBOs +
   vertex/fragment shaders (GLSL), usando GLAD pra carregar OpenGL moderno.
2. **Suportar OGG/Vorbis** — o miniaudio não decodifica OGG por padrão; dá
   pra plugar um decoder extra (ex: stb_vorbis) via sistema de extensões dele.
3. **Barra de progresso / pause / seek** — hoje o arquivo só toca em loop.
   Dá pra usar `ma_decoder_get_cursor_in_pcm_frames` / `seek` pra mostrar
   progresso e permitir pular pra qualquer ponto da música (tecla ou clique).
4. **Efeitos visuais** — passar `glfwGetTime()` como uniform pro shader
   pra criar pulsação de cor, partículas, ondas 3D reagindo ao grave/agudo.
5. **Trocar barras por waveform** — desenhar `local_samples[]` diretamente
   como uma linha (GL_LINE_STRIP) é mais simples que a FFT e já dá um efeito
   legal complementar.
6. **Beat detection** — detectar picos de energia nas frequências graves
   pra disparar eventos (ex: flash de tela, zoom) sincronizados com a batida.
