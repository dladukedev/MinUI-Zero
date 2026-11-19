###########################################################

ifeq (,$(PLATFORM))
PLATFORM=$(UNION_PLATFORM)
endif

ifeq (,$(PLATFORM))
$(error please specify PLATFORM, eg. PLATFORM=tg5040 make)
endif

###########################################################

REQUIRES_EVTEST=other/evtest
REQUIRES_JSTEST=other/jstest
REQUIRES_UNZIP60=other/unzip60
EVTEST_HASH=b8343ec1124da18bdabcc04809a8731b9e39295d
JSTEST_HASH=b6703ebf04c839fc47f9e490b68c4d5d885f32f9
UNZIP60_HASH=f6389e3aafc0fc0d31209f7f2a33c4392f92342a
EVTEST_PIN=$(REQUIRES_EVTEST)/.minui-zero-$(EVTEST_HASH)
JSTEST_PIN=$(REQUIRES_JSTEST)/.minui-zero-$(JSTEST_HASH)
UNZIP60_PIN=$(REQUIRES_UNZIP60)/.minui-zero-$(UNZIP60_HASH)
.PHONY: $(EVTEST_PIN) $(JSTEST_PIN) $(UNZIP60_PIN)

all: readmes
	cd show && make

early: $(EVTEST_PIN) $(JSTEST_PIN) $(UNZIP60_PIN)
	mkdir -p other
	cd $(REQUIRES_EVTEST) && $(CROSS_COMPILE)gcc -o evtest evtest.c
	cd $(REQUIRES_JSTEST) && $(CROSS_COMPILE)gcc -o jstest jstest.c
	cd $(REQUIRES_UNZIP60) && make -f unix/Makefile.trimuismart unzip

clean:
	cd show && make clean
	cd $(REQUIRES_UNZIP60) && make -f unix/Makefile.trimuismart clean

###########################################################

$(REQUIRES_EVTEST):
	git clone https://github.com/freedesktop-unofficial-mirror/evtest.git $(REQUIRES_EVTEST)

$(REQUIRES_JSTEST):
	git clone https://github.com/datrh/joyutils.git $(REQUIRES_JSTEST)

# Runs every build, like the other pins: the checkout must be exactly the pinned commit plus our patch (its
# changed lines, compared as text). Anything else (a fresh tree, a new patch, a stray local edit in this
# ignored dir) resets it and touches the marker, which rebuilds the binary; a matching tree touches nothing,
# so nothing rebuilds. A separate verify target cannot do this: make has already read the marker's time
# (Codex review, 2026-10-05). Shallow fetch: the full busybox history is large and only this commit is built.
	@want="$$(grep -E '^[-+]' other/patches/busybox-ftpd.patch | grep -vE '^(\+\+\+|---) ')"; \
	have="$$(git -C $(REQUIRES_BUSYBOX) diff HEAD 2>/dev/null | grep -E '^[-+]' | grep -vE '^(\+\+\+|---) ')"; \
	head="$$(git -C $(REQUIRES_BUSYBOX) rev-parse HEAD 2>/dev/null)"; \
	$(STAMP_OK); \
		{ [ ! -f $(BUSYBOX_BIN) ] || stamp_ok $(REQUIRES_BUSYBOX) $(BUSYBOX_BIN) "other/patches/busybox-ftpd.patch other/patches/busybox-ftpd.config"; }; then exit 0; fi; \
	echo "busybox: (re)pinning $(BUSYBOX_HASH) + patch"; set -e; \
	[ -d $(REQUIRES_BUSYBOX)/.git ] || (mkdir -p $(REQUIRES_BUSYBOX) && cd $(REQUIRES_BUSYBOX) && git init -q && git remote add origin https://github.com/mirror/busybox.git); \
	cd $(REQUIRES_BUSYBOX); \
	git cat-file -e $(BUSYBOX_HASH)^{commit} 2>/dev/null || git fetch -q --depth 1 origin $(BUSYBOX_HASH); \
	git checkout -q -f --detach $(BUSYBOX_HASH); git clean -qfdx; \
	git apply ../patches/busybox-ftpd.patch; \
FORCE:
$(REQUIRES_UNZIP60):
	git clone https://github.com/shauninman/unzip60.git $(REQUIRES_UNZIP60)

$(EVTEST_PIN): $(REQUIRES_EVTEST)
	cd $(REQUIRES_EVTEST) && (git cat-file -e $(EVTEST_HASH)^{commit} || git fetch origin $(EVTEST_HASH))
	cd $(REQUIRES_EVTEST) && git checkout --detach $(EVTEST_HASH)
	cd $(REQUIRES_EVTEST) && git diff --quiet && git diff --cached --quiet
	touch $(EVTEST_PIN)
$(JSTEST_PIN): $(REQUIRES_JSTEST)
	cd $(REQUIRES_JSTEST) && (git cat-file -e $(JSTEST_HASH)^{commit} || git fetch origin $(JSTEST_HASH))
	cd $(REQUIRES_JSTEST) && git checkout --detach $(JSTEST_HASH)
	cd $(REQUIRES_JSTEST) && git diff --quiet && git diff --cached --quiet
	touch $(JSTEST_PIN)
$(UNZIP60_PIN): $(REQUIRES_UNZIP60)
	cd $(REQUIRES_UNZIP60) && (git cat-file -e $(UNZIP60_HASH)^{commit} || git fetch origin $(UNZIP60_HASH))
	cd $(REQUIRES_UNZIP60) && git checkout --detach $(UNZIP60_HASH)
	cd $(REQUIRES_UNZIP60) && git diff --quiet && git diff --cached --quiet
	touch $(UNZIP60_PIN)

include ../all/readmes/makefile
