CC = clang
CFLAGS = -O2 -std=c11 -D_CRT_SECURE_NO_WARNINGS -D_DLL -D_MT -ffp-contract=off -fno-vectorize -fno-slp-vectorize -mno-avx -mno-avx2 -mno-fma
LDFLAGS = -Wl,/nodefaultlib:libcmt,msvcrt.lib
SOURCES = main.c ai.c renju.c pvsearch.c threat.c

renju.exe: $(SOURCES) ai.h renju.h
	$(CC) $(CFLAGS) $(LDFLAGS) $(SOURCES) -o renju.exe
