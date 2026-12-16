# STAX's build, card, run and test, by the OO-2 SDK. After oocs's examples/starter.
#
#   make OO2SDK=~/oo2-sdk/oo2-sdk-0.1.0-linux-arm64   (or export OO2SDK once; docs/BUILD.md)
#   make            build/STAX.816, its map and labels
#   make card       build/stax.img: the SDK's OODOS card with STAX on it
#   make run        boot that card in the emulator
#   make test       the game's and engine's tests, headless
#   make clean
#
# Every target but staxtest and clean draws the assets first, which needs tools/requirements.txt (Pillow).

OO2SDK ?= $(error set OO2SDK to the SDK's folder, the one holding bin/ and README.txt; docs/BUILD.md)

NAME   := STAX
SRC    := src/stax.c src/engine.c src/input.c render/screen.c render/draw.c \
          engine/pieces.c engine/rng.c engine/board.c engine/srs.c engine/game.c
# The headers the sheet's tool writes; the engine's tests need none of them, nor the tool.
GENHDR := src/sheet.h src/sprpal.h
ENGHDR := $(filter-out $(GENHDR),stax.h $(wildcard src/*.h engine/*.h))
HDR    := $(ENGHDR) $(GENHDR) $(wildcard render/*.h)
CFLAGS := -t oodos -O --warnings-as-errors -I. -Isrc -Irender
B      := build

TESTS  := test/stax.test test/play.test test/engine.test
ENGINE := 1

# STAXTEST: the engine test program, built from the engine's sources and test/staxtest.c.
STAXTEST_SRC := test/staxtest.c engine/pieces.c engine/rng.c engine/board.c \
                engine/srs.c engine/game.c src/engine.c

all: $(B)/$(NAME).816

# cl65 finds the compiler, assembler and linker beside itself, and os.h, the libraries and oodos.cfg in the SDK's
# include/, lib/ and cfg/. --warnings-as-errors is the spec's "warnings as errors". -m writes the map, -Ln the
# labels (the debugger's --symbols).
$(B)/$(NAME).816: $(SRC) $(HDR) | $(B)
	$(OO2SDK)/bin/cl65 $(CFLAGS) -m $(B)/$(NAME).map -Ln $(B)/$(NAME).lbl -o $@ $(SRC) os.lib

# STAX-T: the same sources built with -DSTAX_T, so its main always runs the -T replay. The emulator's usb/--run
# do not pass a command line to proc_args, so the -T is selected by which binary runs, not by an argument.
$(B)/STAX-T.816: $(SRC) $(HDR) | $(B)
	$(OO2SDK)/bin/cl65 $(CFLAGS) -DSTAX_T -m $(B)/STAX-T.map -Ln $(B)/STAX-T.lbl -o $@ $(SRC) os.lib

# STAX-S: the game with a fixed seed, so a test knows which pieces come (test/play.test).
$(B)/STAX-S.816: $(SRC) $(HDR) | $(B)
	$(OO2SDK)/bin/cl65 $(CFLAGS) -DSTAX_SEED=12345u -m $(B)/STAX-S.map -Ln $(B)/STAX-S.lbl -o $@ $(SRC) os.lib

card: $(B)/$(NAME).img

# STAXTEST on the card: cl65 build, no os.lib needed (no OODOS calls, printf is in the runtime).
$(B)/STAXTEST.816: $(STAXTEST_SRC) $(ENGHDR) | $(B)
	$(OO2SDK)/bin/cl65 $(CFLAGS) -m $(B)/STAXTEST.map -Ln $(B)/STAXTEST.lbl -o $@ $(STAXTEST_SRC) os.lib

# STAXTEST natively, for fast iteration during development.
$(B)/staxtest: $(STAXTEST_SRC) $(ENGHDR) | $(B)
	gcc -O2 -I. -Isrc -o $@ $(STAXTEST_SRC)

staxtest: $(B)/staxtest
	$(B)/staxtest

$(B)/$(NAME).img: $(B)/$(NAME).816 $(B)/STAX-T.816 $(B)/STAX-S.816 $(B)/STAXTEST.816 $(B)/$(NAME).UI $(B)/$(NAME).FNT $(B)/$(NAME).SPR
	$(OO2SDK)/bin/oo2-mkcard --command $(NAME)=$(B)/$(NAME).816 \
		--command STAX-T=$(B)/STAX-T.816 \
		--command STAX-S=$(B)/STAX-S.816 \
		--command STAXTEST=$(B)/STAXTEST.816 \
		--put $(NAME).UI=$(B)/$(NAME).UI \
		--put $(NAME).FNT=$(B)/$(NAME).FNT \
		--put $(NAME).SPR=$(B)/$(NAME).SPR $@

# The assets and the headers that go with them: the UI sheet, the font, the sprites, and where each thing is. One run
# of tools/mkuisheet.py writes them all, so they hang on one stamp; the programs wait for it, through the headers.
$(B)/assets.stamp: tools/mkuisheet.py tools/ooe_mock640.py tools/ooe_mock.py $(wildcard art/livery/*.png) | $(B)
	python3 tools/mkuisheet.py
	touch $@

$(B)/$(NAME).UI $(B)/$(NAME).FNT $(B)/$(NAME).SPR $(GENHDR): $(B)/assets.stamp
	@test -s $@ || python3 tools/mkuisheet.py
	@touch $@

run: $(B)/$(NAME).img
	$(OO2SDK)/bin/oo2-run $(B)/$(NAME).img

# The game's and engine's tests, each boots the card headless.
test: $(B)/$(NAME).img
	@fail=0; \
	for t in $(TESTS); do \
		echo "oo2-test $$t"; \
		$(OO2SDK)/bin/oo2-test --transcript $(B)/$$(basename $$t .test).log $(B)/$(NAME).img $$t || fail=1; \
	done; \
	exit $$fail

$(B):
	mkdir -p $(B)

clean:
	rm -rf $(B)

.PHONY: all card run test clean
