# tam-keys: the Tamlinux Keybinding Explorer and Text Macro Manager.
# Plain Make; no other build system.
#
#   make            build build/tam-keys
#   make test       unit tests and headless tam-pane checks
#   make sanitize   build unit tests in build/sanitize with ASan and UBSan
#   make install    install to PREFIX (default $HOME/.local)
#   make uninstall  remove what install put there
#   make clean      remove build/

PREFIX ?= $(HOME)/.local
BINDIR ?= $(PREFIX)/bin
LIBTAM_PREFIX ?= $(HOME)/.local
ifneq ($(wildcard $(LIBTAM_PREFIX)/include/tam.h),)
LIBTAM_INC ?= $(LIBTAM_PREFIX)/include
else
LIBTAM_INC ?= ../libtam/include
endif
ifneq ($(wildcard $(LIBTAM_PREFIX)/lib/libtam.a),)
LIBTAM ?= $(LIBTAM_PREFIX)/lib/libtam.a
else
LIBTAM ?= ../libtam/build/libtam.a
endif
B ?= build

PKG_CONFIG ?= pkg-config
UI_PKGS = elementary ecore-wl2 wayland-client xkbcommon

VERSION := $(shell tr -d '[:space:]' < VERSION)
WAYLAND_SCANNER := $(shell $(PKG_CONFIG) --variable=wayland_scanner wayland-scanner)
WAYLAND_PROTOCOLS := $(shell $(PKG_CONFIG) --variable=pkgdatadir wayland-protocols)
INHIBIT_XML := $(WAYLAND_PROTOCOLS)/unstable/keyboard-shortcuts-inhibit/keyboard-shortcuts-inhibit-unstable-v1.xml
VIEWPORTER_XML := $(WAYLAND_PROTOCOLS)/stable/viewporter/viewporter.xml
FSCALE_XML := $(WAYLAND_PROTOCOLS)/staging/fractional-scale/fractional-scale-v1.xml

CFLAGS ?= -O2 -g
override CFLAGS += -std=c17 -Wall -Wextra -Wpedantic -Wshadow -Wvla \
	-D_POSIX_C_SOURCE=200809L -DTK_VERSION='"$(VERSION)"' \
	-Iinclude -Isrc -I$(B) -I$(LIBTAM_INC) \
	-ffile-prefix-map=$(CURDIR)=. -MMD -MP

UI_CFLAGS := $(shell $(PKG_CONFIG) --cflags $(UI_PKGS))
UI_LIBS := $(shell $(PKG_CONFIG) --libs $(UI_PKGS))

CORE_SRCS = src/json.c src/model.c src/catalog.c src/macros.c src/backend.c
CORE_OBJS = $(patsubst src/%.c,$(B)/%.o,$(CORE_SRCS))

PROTO_H = $(B)/keyboard-shortcuts-inhibit-unstable-v1-client-protocol.h
PROTO_C = $(B)/keyboard-shortcuts-inhibit-unstable-v1-client-protocol.c
PROTO_O = $(B)/keyboard-shortcuts-inhibit-unstable-v1-client-protocol.o

VP_H = $(B)/viewporter-client-protocol.h
VP_C = $(B)/viewporter-client-protocol.c
VP_O = $(B)/viewporter-client-protocol.o

FS_H = $(B)/fractional-scale-v1-client-protocol.h
FS_C = $(B)/fractional-scale-v1-client-protocol.c
FS_O = $(B)/fractional-scale-v1-client-protocol.o

UI_OBJS = $(B)/main.o $(B)/ui.o $(B)/inhibit.o $(B)/hidpi.o $(PROTO_O) $(VP_O) $(FS_O)

TEST_NAMES = test_json test_model test_catalog test_macros test_backend
TEST_BINS = $(addprefix $(B)/tests/,$(TEST_NAMES))
PPM_RUN = $(B)/tests/ppm_vrun

.PHONY: all test sanitize install uninstall clean

all: $(B)/tam-keys

$(PROTO_H): $(INHIBIT_XML)
	@mkdir -p $(@D)
	$(WAYLAND_SCANNER) client-header $< $@

$(PROTO_C): $(INHIBIT_XML)
	@mkdir -p $(@D)
	$(WAYLAND_SCANNER) private-code $< $@

$(PROTO_O): $(PROTO_C) $(PROTO_H)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Wno-pedantic -c -o $@ $<

$(VP_H): $(VIEWPORTER_XML)
	@mkdir -p $(@D)
	$(WAYLAND_SCANNER) client-header $< $@

$(VP_C): $(VIEWPORTER_XML)
	@mkdir -p $(@D)
	$(WAYLAND_SCANNER) private-code $< $@

$(VP_O): $(VP_C) $(VP_H)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Wno-pedantic -c -o $@ $<

$(FS_H): $(FSCALE_XML)
	@mkdir -p $(@D)
	$(WAYLAND_SCANNER) client-header $< $@

$(FS_C): $(FSCALE_XML)
	@mkdir -p $(@D)
	$(WAYLAND_SCANNER) private-code $< $@

$(FS_O): $(FS_C) $(FS_H)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Wno-pedantic -c -o $@ $<

$(B)/%.o: src/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c -o $@ $<

$(B)/main.o $(B)/ui.o $(B)/inhibit.o $(B)/hidpi.o: $(PROTO_H) $(VP_H) $(FS_H)
$(B)/main.o $(B)/ui.o $(B)/inhibit.o $(B)/hidpi.o: override CFLAGS += $(UI_CFLAGS) -Wno-pedantic

$(B)/tam-keys: $(CORE_OBJS) $(UI_OBJS) $(LIBTAM)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(CORE_OBJS) $(UI_OBJS) $(LIBTAM) $(UI_LIBS) -lm

$(PPM_RUN): tests/ppm_vrun.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $<

$(B)/tests/%: tests/%.c $(CORE_OBJS) $(LIBTAM)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $< $(CORE_OBJS) $(LIBTAM)

test: $(B)/tam-keys $(TEST_BINS) $(PPM_RUN)
	@for t in $(TEST_BINS); do echo "Running $$t..."; "$$t" || exit 1; done
	@sh tests/test_tam_pane_headless.sh "$(B)/tam-keys"
	@sh tests/test_hidpi_headless.sh "$(B)/tam-keys" "$(PPM_RUN)"

SAN = $(B)/sanitize
sanitize:
	$(MAKE) B=$(SAN) CFLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" \
		LDFLAGS="-fsanitize=address,undefined" \
		$(addprefix $(SAN)/tests/,$(TEST_NAMES))
	@for t in $(addprefix $(SAN)/tests/,$(TEST_NAMES)); do \
		echo "Running $$t..."; "$$t" || exit 1; \
	done

install: $(B)/tam-keys
	install -Dm755 $(B)/tam-keys $(DESTDIR)$(BINDIR)/tam-keys

uninstall:
	rm -f $(DESTDIR)$(BINDIR)/tam-keys

clean:
	rm -rf build

-include $(CORE_OBJS:.o=.d) $(UI_OBJS:.o=.d)
