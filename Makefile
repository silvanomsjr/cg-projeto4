CC = gcc
CFLAGS = -O2 -Wall -Wextra -std=c11
LIBS = -lglfw -lGL -lm -ldl -lpthread -lasound

visualizer: main.c fft.h miniaudio.h
	$(CC) $(CFLAGS) main.c -o visualizer $(LIBS)

clean:
	rm -f visualizer
