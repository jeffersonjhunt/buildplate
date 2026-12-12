# STAX's build, card, run and test, by the OO-2 SDK. After oocs's examples/starter.
#
#   make OO2SDK=~/oo2-sdk/oo2-sdk-0.1.0-linux-arm64   (or export OO2SDK once; docs/BUILD.md)
#   make            build/STAX.816, its map and labels
#   make card       build/stax.img: the SDK's OODOS card with STAX on it
#   make run        boot that card in the emulator
#   make test       the game's and engine's tests, headless
#   make clean

OO2SDK ?= $(error set OO2SDK to the SDK's folder, the one holding bin/ and README.txt; docs/BUILD.md)

NAME   := STAX
SRC    := src/stax.c src/engine.c src/input.c
CFLAGS := -t oodos -O --warnings-as-errors -Isrc
B      := build

TESTS  := test/stax.test
ENGINE := 0

all: $(B)/$(NAME).816

# cl65 finds the compiler, assembler and linker beside itself, and os.h, the libraries and oodos.cfg in the SDK's
# include/, lib/ and cfg/. --warnings-as-errors is the spec's "warnings as errors". -m writes the map, -Ln the
# labels (the debugger's --symbols).
$(B)/$(NAME).816: $(SRC) | $(B)
	$(OO2SDK)/bin/cl65 $(CFLAGS) -m $(B)/$(NAME).map -Ln $(B)/$(NAME).lbl -o $@ $(SRC) os.lib

card: $(B)/$(NAME).img

$(B)/$(NAME).img: $(B)/$(NAME).816
	$(OO2SDK)/bin/oo2-mkcard --command $(NAME)=$(B)/$(NAME).816 $@

run: $(B)/$(NAME).img
	$(OO2SDK)/bin/oo2-run $(B)/$(NAME).img

# The game's tests (each boots the card headless) and, from B3 on (ENGINE=1), the engine's.
test: $(B)/$(NAME).img
	@fail=0; \
	for t in $(TESTS); do \
		echo "oo2-test $$t"; \
		$(OO2SDK)/bin/oo2-test --transcript $(B)/$$(basename $$t .test).log $(B)/$(NAME).img $$t || fail=1; \
	done; \
	if [ "$(ENGINE)" = "1" ]; then \
		echo "oo2-test test/engine.test"; \
		$(OO2SDK)/bin/oo2-test --transcript $(B)/engine.log $(B)/$(NAME).img test/engine.test || fail=1; \
	fi; \
	exit $$fail

$(B):
	mkdir -p $(B)

clean:
	rm -rf $(B)

.PHONY: all card run test clean
