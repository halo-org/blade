CC ?= cc
ISA = ../isa_x86_64
ENC = ../enc_elf64
MODEL = $(ISA)/x86.c $(ISA)/linux.c $(ISA)/binary32.c $(ISA)/native.S
SRC = roundtrip.c $(MODEL)
HEADERS = generate.h $(ISA)/x86.h $(ISA)/decode.h $(ENC)/x64.h $(ENC)/simd.h
FLAGS = -std=gnu11 -Wall -Wextra -Werror -no-pie -I$(ISA) -I$(ENC)
N ?= 131072

.PHONY: test bench sanitize clean
test bench: forms.bin roundtrip.bin
	./forms.bin
	./roundtrip.bin $(N)

forms.bin: forms.c $(filter %.c,$(MODEL)) $(ISA)/x86.h $(ENC)/x64.h $(ENC)/simd.h
	$(CC) $(FLAGS) -O3 $(filter %.c,$^) -o $@

roundtrip.bin: $(SRC) $(HEADERS)
	$(CC) $(FLAGS) -O3 $(SRC) -o $@

san.bin: $(SRC) $(HEADERS)
	$(CC) $(FLAGS) -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all $(SRC) -o $@

sanitize: san.bin
	./san.bin $(N)

clean:
	rm -f forms.bin roundtrip.bin san.bin
