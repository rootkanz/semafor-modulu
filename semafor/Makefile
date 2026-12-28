CFLAGS = -Wall -Wextra -g -pthread
ORNEKLER = ornek1_sayac ornek2_uretici_tuketici ornek3_filozoflar ornek4_surecler \
           ornek5_filozoflar_masa ornek6_banker

all: $(ORNEKLER)

%: %.c semafor.c semafor.h
	gcc $(CFLAGS) $< semafor.c -o $@

test: test.c semafor.c semafor.h
	gcc $(CFLAGS) test.c semafor.c -o test
	./test

clean:
	rm -f $(ORNEKLER) test

.PHONY: all test clean
