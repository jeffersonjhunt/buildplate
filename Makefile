# STAX's build, card, run and test, by the OO-2 SDK. After oocs's examples/starter.
#
#   make OO2SDK=~/oo2-sdk/oo2-sdk-0.2.0-linux-arm64   (or export OO2SDK once; docs/BUILD.md)
#   make            build/STAX.816, its map and labels
#   make app        build/STAX.APP: the bundle, the game as it ships
#   make card       build/STAX.img: a test card, the SDK's OODOS card and a volume, STAX:, with the bundle on it
#   make run        boot that card in the emulator
#   make test       the game's and engine's tests, headless
#   make sidtest    the songs, every frame, on a 6502 here (make test plays parts of them on the card)
#   make clean
#
# Every target but staxtest, sidtest and clean draws the assets first; they and the songs need tools/requirements.txt
# (Pillow and NumPy; pyresidfp only for rendering the songs).

OO2SDK ?= $(error set OO2SDK to the SDK's folder, the one holding bin/ and README.txt; docs/BUILD.md)

NAME   := STAX
SRC    := src/stax.c src/engine.c src/input.c src/sound.c src/files.c src/settings.c src/menu.c \
          render/screen.c render/draw.c \
          engine/pieces.c engine/rng.c engine/board.c engine/srs.c engine/game.c
# The headers the sheet's tool writes; the engine's tests need none of them, nor the tool.
GENHDR := src/sheet.h src/sprpal.h src/sfx.h
ENGHDR := $(filter-out $(GENHDR),stax.h $(wildcard src/*.h engine/*.h))
HDR    := $(ENGHDR) $(GENHDR) $(wildcard render/*.h)
CFLAGS := -t oodos -O --warnings-as-errors -I. -Isrc -Irender
B      := build
APP    := $(B)/$(NAME).APP

TESTS  := test/stax.test test/play.test test/job.test test/engine.test test/sid.test test/sfx.test test/held.test \
          test/set.test test/menu.test test/keep.test test/pad.test
ENGINE := 1

# STAXTEST: the engine test program, built from the engine's sources and test/staxtest.c.
STAXTEST_SRC := test/staxtest.c engine/pieces.c engine/rng.c engine/board.c \
                engine/srs.c engine/game.c src/engine.c

all: $(B)/$(NAME).816

# A step that fails leaves nothing behind for the next make to take as done.
.DELETE_ON_ERROR:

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

# STAX-P: STAX-S with the keys F1 to F12 made into gamepad 0's buttons, as oo2-test has no gamepad (test/pad.test).
$(B)/STAX-P.816: $(SRC) test/padkeys.c $(HDR) | $(B)
	$(OO2SDK)/bin/cl65 $(CFLAGS) -DSTAX_SEED=12345u -Din_open=pad_in_open -Din_read=pad_in_read -o $@ \
		$(SRC) test/padkeys.c os.lib

app: $(APP)/COMMAND.816

card: $(B)/$(NAME).img

# STAXTEST on the card: cl65 build, no os.lib needed (no OODOS calls, printf is in the runtime).
$(B)/STAXTEST.816: $(STAXTEST_SRC) $(ENGHDR) | $(B)
	$(OO2SDK)/bin/cl65 $(CFLAGS) -m $(B)/STAXTEST.map -Ln $(B)/STAXTEST.lbl -o $@ $(STAXTEST_SRC) os.lib

# STAXSID: the songs on the card's own 6510 and SIDs, against the registers the tracker wrote (test/sid.test).
$(B)/STAXSID.816: test/staxsid.c | $(B)
	$(OO2SDK)/bin/cl65 $(CFLAGS) -m $(B)/STAXSID.map -Ln $(B)/STAXSID.lbl -o $@ test/staxsid.c os.lib

# STAXSFX: the effects on the card, by the game's own sound.c (test/sfx.test).
# How long each effect is: the .wav files' names, and their samples (after a 44-byte head).
$(B)/sfxwavs.h: $(wildcard audio/sfx/*.wav) | $(B)
	for f in $^; do echo "{ \"$$(basename $$f .wav)\", $$(($$(wc -c < $$f) - 44)) },"; done > $@

$(B)/STAXSFX.816: test/staxsfx.c src/sound.c src/files.c $(B)/sfxwavs.h $(HDR) | $(B)
	$(OO2SDK)/bin/cl65 $(CFLAGS) -I$(B) -m $(B)/STAXSFX.map -Ln $(B)/STAXSFX.lbl -o $@ \
		test/staxsfx.c src/sound.c src/files.c os.lib

# STAXHOLD: holds the sound card, so that the game can't have it (test/held.test).
$(B)/STAXHOLD.816: test/staxhold.c | $(B)
	$(OO2SDK)/bin/cl65 $(CFLAGS) -o $@ test/staxhold.c os.lib

# STAXSET: the settings' and the high score's files on the card, by the game's own settings.c (test/set.test).
$(B)/STAXSET.816: test/staxset.c src/settings.c src/files.c $(HDR) | $(B)
	$(OO2SDK)/bin/cl65 $(CFLAGS) -m $(B)/STAXSET.map -Ln $(B)/STAXSET.lbl -o $@ \
		test/staxset.c src/settings.c src/files.c os.lib

# STAXTEST natively, for fast iteration during development.
$(B)/staxtest: $(STAXTEST_SRC) $(ENGHDR) | $(B)
	gcc -O2 -I. -Isrc -o $@ $(STAXTEST_SRC)

# The keys in test/job.test that clear job 1's ten lines, worked out by the engine itself.
jobplan: | $(B)
	gcc -O2 -I. -Isrc -o $(B)/jobplan tools/jobplan.c engine/*.c src/engine.c
	$(B)/jobplan

# Every frame of every song, run on a 6502 here and compared with the tracker's.
$(B)/sidtest: test/sidtest.c | $(B)
	gcc -O2 -o $@ test/sidtest.c

sidtest: $(B)/sidtest $(B)/sid.stamp
	$(B)/sidtest $(patsubst %.SID,%,$(wildcard $(B)/sid/*.SID))

staxtest: $(B)/staxtest
	$(B)/staxtest

# STAX.APP, the game as it ships: one bundle, the program and everything it loads. To install it, copy it whole to a
# folder, or to SYSTEM:/System/Commands to run it from anywhere.
# It is emptied first, so that it holds nothing the game no longer has; the program goes in last, and stands for it.
DATA   := $(B)/$(NAME).UI $(B)/$(NAME).FNT $(B)/$(NAME).SPR $(B)/$(NAME).SFX
$(APP)/COMMAND.816: $(B)/$(NAME).816 $(DATA) $(B)/screens.stamp $(B)/sid.stamp
	mkdir -p $(APP)
	rm -f $(APP)/*
	cp $(DATA) $(B)/scr/*.SCR $(B)/sid/*.SID $(APP)/
	cp $(B)/$(NAME).816 $@

# The test card: the SDK's OODOS card with a volume of our own, STAX:, big enough for the game and what is still to
# come. It holds the bundle, the test programs beside it (they use its files), and two broken bundles: in BARE
# one without the effects, the jobs' pictures and the songs, but for half of job 1's picture and a song that jams, and
# in NOUI one without its data. The card starts in STAX:. (mkfs.oofs makes the volume afresh each time.)
VOLSIZE   := 32M
TESTPROGS := $(B)/STAX-T.816 $(B)/STAX-S.816 $(B)/STAX-P.816 $(B)/STAXTEST.816 $(B)/STAXSID.816 $(B)/STAXSFX.816 $(B)/STAXHOLD.816 $(B)/STAXSET.816
OOFS       = $(OO2SDK)/bin/oofs $(B)/$(NAME).OOF
$(B)/$(NAME).OOF: $(APP)/COMMAND.816 $(TESTPROGS)
	mkdir -p $(B)/bare/$(NAME).APP $(B)/noui/$(NAME).APP
	rm -f $(B)/bare/$(NAME).APP/* $(B)/noui/$(NAME).APP/*
	cp $(APP)/COMMAND.816 $(APP)/$(NAME).UI $(APP)/$(NAME).FNT $(APP)/$(NAME).SPR $(APP)/TITLE.SCR $(B)/bare/$(NAME).APP/
	head -c 300000 $(APP)/BG01.SCR > $(B)/bare/$(NAME).APP/BG01.SCR
	cp $(B)/sid/regs/JAM.SID $(B)/bare/$(NAME).APP/JOB01.SID
	cp $(APP)/COMMAND.816 $(B)/noui/$(NAME).APP/
	$(OO2SDK)/bin/mkfs.oofs -q -s $(VOLSIZE) -L $(NAME) $@
	$(OOFS) cp -r $(APP) :$(NAME).APP
	$(OOFS) flags $(NAME).APP +bundle
	$(OOFS) mkdir BARE
	$(OOFS) cp -r $(B)/bare/$(NAME).APP :BARE/$(NAME).APP
	$(OOFS) flags BARE/$(NAME).APP +bundle
	$(OOFS) mkdir NOUI
	$(OOFS) cp -r $(B)/noui/$(NAME).APP :NOUI/$(NAME).APP
	$(OOFS) flags NOUI/$(NAME).APP +bundle
	$(OOFS) cp -r $(B)/sid/regs :SIDREGS
	for p in $(TESTPROGS); do $(OOFS) cp $$p :$$(basename $$p) && $(OOFS) settype $$(basename $$p) X816 || exit 1; done

$(B)/$(NAME).img: $(B)/$(NAME).OOF
	$(OO2SDK)/bin/oo2-mkcard --file $(NAME).OOF=$(B)/$(NAME).OOF --run "MOUNT $(NAME): $(NAME).OOF" --run "$(NAME):" $@

# The full screens: the title, the job cards and the backdrops.
$(B)/screens.stamp: tools/mkscreens.py tools/mkreference.py tools/stax_backdrops.py tools/ooe_mock640.py \
                    tools/ooe_mock.py $(wildcard art/backdrops/*.png art/livery/*.png) | $(B)
	python3 tools/mkscreens.py
	touch $@

# The songs: a .sid each, and what their tests compare them with.
$(B)/sid.stamp: tools/mksid.py tools/sidtrack.py tools/stax_album.py tools/stax_music.py player/player.s \
                player/player.cfg | $(B)
	OO2SDK=$(OO2SDK) python3 tools/mksid.py
	touch $@

# The assets and the headers that go with them: the UI sheet, the font, the sprites, and where each thing is. One run
# of tools/mkuisheet.py writes them all, so they hang on one stamp; the programs wait for it, through the headers.
$(B)/assets.stamp: tools/mkuisheet.py tools/ooe_mock640.py tools/ooe_mock.py $(wildcard art/livery/*.png) | $(B)
	python3 tools/mkuisheet.py
	touch $@

$(B)/$(NAME).UI $(B)/$(NAME).FNT $(B)/$(NAME).SPR src/sheet.h src/sprpal.h: $(B)/assets.stamp
	@test -s $@ || python3 tools/mkuisheet.py
	@touch $@

# The effects' bank, and their numbers.
$(B)/bank.stamp: tools/mkbank.py tools/stax_sfx.py $(wildcard audio/sfx/*.wav) | $(B)
	python3 tools/mkbank.py
	touch $@

$(B)/$(NAME).SFX src/sfx.h: $(B)/bank.stamp
	@test -s $@ || python3 tools/mkbank.py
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

.PHONY: all app card jobplan sidtest run test clean
