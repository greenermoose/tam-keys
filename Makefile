# tam-keys: the Tamlinux Keybinding Explorer and Text Macro Manager.
# Plain Make; no other build system.
#
#   make            build the Ta interface in build/atom/tam-keys
#   make UI=efl     build the legacy EFL interface in build/tam-keys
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
UI ?= Ta
ifeq ($(UI),Ta)
UI_SUBDIR = /atom
else ifeq ($(UI),efl)
UI_SUBDIR =
else
$(error Unsupported UI "$(UI)"; use efl or Ta)
endif
OUT = $(B)$(UI_SUBDIR)

VERSION := $(shell tr -d '[:space:]' < VERSION)
CFLAGS ?= -O2 -g
override CFLAGS += -std=c17 -Wall -Wextra -Wpedantic -Wshadow -Wvla \
	-D_POSIX_C_SOURCE=200809L -DTK_VERSION='"$(VERSION)"' \
	-Iinclude -Isrc -I$(OUT) -I$(LIBTAM_INC) \
	-ffile-prefix-map=$(CURDIR)=. -MMD -MP

CORE_SRCS = src/json.c src/model.c src/catalog.c src/macros.c src/backend.c
CORE_OBJS = $(patsubst src/%.c,$(OUT)/%.o,$(CORE_SRCS))

ifeq ($(UI),Ta)
TAM_MACRO ?= $(or $(abspath $(wildcard ../tamlinux/src/commands/tam-macro/tam-macro)),tam-macro)
ATOM_DIR ?= ../tam-atom
ATOM_BUILD ?= $(ATOM_DIR)/build
ATOM_PREFIX ?= $(HOME)/.local
ATOM_LIB ?= $(if $(wildcard $(ATOM_DIR)/build/libatom.a),$(ATOM_DIR)/build/libatom.a,$(if $(wildcard $(ATOM_PREFIX)/lib/libatom.a),$(ATOM_PREFIX)/lib/libatom.a,$(ATOM_DIR)/build/libatom.a))
ATOM_FROM_SIBLING := $(filter $(ATOM_DIR)/build/libatom.a,$(ATOM_LIB))
ATOM_INCLUDE ?= $(if $(ATOM_FROM_SIBLING),$(ATOM_DIR)/include,$(ATOM_PREFIX)/include)
ATOM_VERSION_H ?= $(if $(ATOM_FROM_SIBLING),$(ATOM_BUILD)/include/atom/version.h,$(ATOM_PREFIX)/include/atom/version.h)
ATOM_INC_FLAGS = -I$(ATOM_INCLUDE) $(if $(ATOM_FROM_SIBLING),-I$(ATOM_BUILD)/include)
UI_OBJS = $(OUT)/main.o $(OUT)/ui_atom.o
UI_LIBS = $(ATOM_LIB)
UI_DEPS = $(ATOM_LIB)
else
PKG_CONFIG ?= pkg-config
UI_PKGS = elementary ecore-wl2 wayland-client xkbcommon

WAYLAND_SCANNER := $(shell $(PKG_CONFIG) --variable=wayland_scanner wayland-scanner)
WAYLAND_PROTOCOLS := $(shell $(PKG_CONFIG) --variable=pkgdatadir wayland-protocols)
INHIBIT_XML := $(WAYLAND_PROTOCOLS)/unstable/keyboard-shortcuts-inhibit/keyboard-shortcuts-inhibit-unstable-v1.xml
VIEWPORTER_XML := $(WAYLAND_PROTOCOLS)/stable/viewporter/viewporter.xml
FSCALE_XML := $(WAYLAND_PROTOCOLS)/staging/fractional-scale/fractional-scale-v1.xml

UI_CFLAGS := $(shell $(PKG_CONFIG) --cflags $(UI_PKGS))
UI_LIBS := $(shell $(PKG_CONFIG) --libs $(UI_PKGS))

PROTO_H = $(OUT)/keyboard-shortcuts-inhibit-unstable-v1-client-protocol.h
PROTO_C = $(OUT)/keyboard-shortcuts-inhibit-unstable-v1-client-protocol.c
PROTO_O = $(OUT)/keyboard-shortcuts-inhibit-unstable-v1-client-protocol.o

VP_H = $(OUT)/viewporter-client-protocol.h
VP_C = $(OUT)/viewporter-client-protocol.c
VP_O = $(OUT)/viewporter-client-protocol.o

FS_H = $(OUT)/fractional-scale-v1-client-protocol.h
FS_C = $(OUT)/fractional-scale-v1-client-protocol.c
FS_O = $(OUT)/fractional-scale-v1-client-protocol.o

UI_OBJS = $(OUT)/main.o $(OUT)/ui.o $(OUT)/inhibit.o $(OUT)/hidpi.o $(PROTO_O) $(VP_O) $(FS_O)

endif

TEST_NAMES = test_json test_model test_catalog test_macros test_backend
TEST_BINS = $(addprefix $(OUT)/tests/,$(TEST_NAMES))
PPM_RUN = $(OUT)/tests/ppm_vrun

.PHONY: all test sanitize install uninstall clean ensure-atom

all: $(OUT)/tam-keys

ifeq ($(UI),Ta)
# Always rebuild sibling tam-atom before linking so a newer scroller.c cannot
# hide behind a stale libatom.a (Availability thumb-drag regression). When
# building against an installed ATOM_PREFIX (e.g. source-install), skip it.
ifneq ($(ATOM_FROM_SIBLING),)
ensure-atom:
	$(MAKE) -C $(ATOM_DIR)

$(ATOM_LIB) $(ATOM_VERSION_H): ensure-atom
	@:
else
ensure-atom:
	@:
endif

$(OUT)/ui_atom.o: $(ATOM_VERSION_H)
$(OUT)/ui_atom.o: override CFLAGS += $(ATOM_INC_FLAGS)
else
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

$(OUT)/ui.o $(OUT)/inhibit.o $(OUT)/hidpi.o: $(PROTO_H) $(VP_H) $(FS_H)
$(OUT)/ui.o $(OUT)/inhibit.o $(OUT)/hidpi.o: override CFLAGS += $(UI_CFLAGS) -Wno-pedantic
endif

$(OUT)/%.o: src/%.c VERSION Makefile
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c -o $@ $<

$(OUT)/tam-keys: $(CORE_OBJS) $(UI_OBJS) $(UI_DEPS) $(LIBTAM) Makefile $(if $(filter Ta,$(UI)),ensure-atom)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(CORE_OBJS) $(UI_OBJS) $(UI_LIBS) $(LIBTAM) -lm

$(PPM_RUN): tests/ppm_vrun.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $<

$(OUT)/tests/%: tests/%.c $(CORE_OBJS) $(LIBTAM)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $< $(CORE_OBJS) $(LIBTAM)

ifeq ($(UI),Ta)
$(OUT)/tests/test_atom_workflows: tests/test_atom_workflows.c src/ui_atom.c $(CORE_OBJS) $(ATOM_LIB) $(ATOM_VERSION_H) $(LIBTAM) Makefile
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(ATOM_INC_FLAGS) $(LDFLAGS) \
		-o $@ $< $(CORE_OBJS) $(ATOM_LIB) $(LIBTAM) -lm

test: $(OUT)/tam-keys $(TEST_BINS) $(OUT)/tests/test_atom_workflows
	@sh tests/test_atom_workflows.sh "$(OUT)/tests/test_atom_workflows" \
		"$(TAM_MACRO)"
	@for t in $(TEST_BINS); do echo "Running $$t..."; "$$t" || exit 1; done
	@sh tests/test_atom_headless.sh "$(OUT)/tam-keys"
else
test: $(OUT)/tam-keys $(TEST_BINS) $(PPM_RUN)
	@for t in $(TEST_BINS); do echo "Running $$t..."; "$$t" || exit 1; done
	@sh tests/test_tam_pane_headless.sh "$(OUT)/tam-keys"
	@sh tests/test_hidpi_headless.sh "$(OUT)/tam-keys" "$(PPM_RUN)"

endif

SAN = $(B)/sanitize
sanitize:
	$(MAKE) B=$(SAN) CFLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" \
		LDFLAGS="-fsanitize=address,undefined" \
		$(addprefix $(SAN)$(UI_SUBDIR)/tests/,$(TEST_NAMES))
	@for t in $(addprefix $(SAN)$(UI_SUBDIR)/tests/,$(TEST_NAMES)); do \
		echo "Running $$t..."; "$$t" || exit 1; \
	done

install: $(OUT)/tam-keys
	install -Dm755 $(OUT)/tam-keys $(DESTDIR)$(BINDIR)/tam-keys

uninstall:
	rm -f $(DESTDIR)$(BINDIR)/tam-keys

clean:
	rm -rf build

-include $(CORE_OBJS:.o=.d) $(UI_OBJS:.o=.d)
