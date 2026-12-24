# Host unit tests for the platform-independent AP core (components/esl_core).
#   make            build and run, then read the drawn barcodes back (test_barcode_decode.py),
#                   and the same_as tests (sameas/) with a registry of their own
#   make SAN=1      with AddressSanitizer + UndefinedBehaviorSanitizer
#   make openapi    check docs/openapi.yaml against the code (openapi/check_openapi.py)
#   make vectors    write the protocol test vectors in shared/test-vectors/ again (vectors/README.md);
#                   make (test) checks that the committed files are what the code writes
#   make clean

CC      ?= cc
CORE    := ../components/esl_core
COPROC  := ../components/esl_coproc
CFLAGS  := -std=c11 -Wall -Wextra -Wpedantic -Werror -g -O1 -I$(CORE)/include -I$(COPROC)/include -I../../shared -I../../tag/src
ifeq ($(SAN),1)
CFLAGS  += -fsanitize=address,undefined -fno-omit-frame-pointer
LDFLAGS += -fsanitize=address,undefined
endif

TAG_SRCS := ../../tag/src/font.c ../../tag/src/barcode.c $(wildcard ../../tag/fonts/font_*.c)
SRCS := $(wildcard $(CORE)/*.c) $(wildcard $(COPROC)/*.c) $(wildcard *.c) $(TAG_SRCS)
BIN  := build/esl_tests

.PHONY: all test sameas openapi vectors vectors-check clean
all: test

$(BIN): $(SRCS) $(wildcard $(CORE)/include/*.h) $(wildcard $(CORE)/*.h) $(wildcard $(COPROC)/include/*.h) ../../shared/proto.h tinytest.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SRCS) $(LDFLAGS) -o $@

test: $(BIN) sameas vectors-check
	@mkdir -p build/barcodes
	ESL_TEST_OUT=build/barcodes ./$(BIN)
	ESL_TEST_OUT=build/barcodes python3 test_barcode_decode.py

# One layout file for several models (#181): the core built with sameas/models_gen.h, which
# has models that share a file, in place of shared/models_gen.h (whose guard it takes)
SAMEAS := build/esl_tests_sameas
$(SAMEAS): $(wildcard $(CORE)/*.c) $(wildcard $(COPROC)/*.c) $(wildcard sameas/*) $(wildcard $(CORE)/include/*.h) $(wildcard $(CORE)/*.h) ../../shared/proto.h tinytest.h
	@mkdir -p build
	$(CC) $(CFLAGS) -include sameas/models_gen.h $(wildcard $(CORE)/*.c) $(wildcard $(COPROC)/*.c) sameas/test_sameas.c $(TAG_SRCS) $(LDFLAGS) -o $@

sameas: $(SAMEAS)
	./$(SAMEAS)

build/api_host: $(wildcard $(CORE)/*.c) openapi/api_host.c $(wildcard $(CORE)/include/*.h) $(wildcard $(CORE)/*.h) ../../shared/proto.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(wildcard $(CORE)/*.c) $(TAG_SRCS) openapi/api_host.c $(LDFLAGS) -o $@

# Test vectors for other implementations of a tag protocol (vectors/README.md)
VECTORS := ../../shared/test-vectors
GEN_GICISKY := build/gen_gicisky
$(GEN_GICISKY): vectors/gen_gicisky.c vectors/sha256.c vectors/sha256.h $(CORE)/esl_gicisky.c $(CORE)/include/esl_gicisky.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Ivectors vectors/gen_gicisky.c vectors/sha256.c $(CORE)/esl_gicisky.c $(LDFLAGS) -o $@

vectors: $(GEN_GICISKY)
	@mkdir -p $(VECTORS)
	./$(GEN_GICISKY) $(VECTORS)/gicisky-29-bwry.json
	python3 vectors/check_gicisky.py $(VECTORS)/gicisky-29-bwry.json

vectors-check: $(GEN_GICISKY)
	./$(GEN_GICISKY) build/gicisky-29-bwry.json
	@cmp -s build/gicisky-29-bwry.json $(VECTORS)/gicisky-29-bwry.json || \
		{ echo "shared/test-vectors/gicisky-29-bwry.json is not what esl_gicisky.c writes: run make -C ap/test vectors (vectors/README.md)"; exit 1; }
	python3 vectors/check_gicisky.py $(VECTORS)/gicisky-29-bwry.json

openapi:
	python3 openapi/check_openapi.py

clean:
	rm -rf build
