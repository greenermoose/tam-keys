# tam-keys: the Tamlinux Keybinding Explorer and Text Macro Manager.
# Plain Make; no other build system.
#
#   make            build build/tam-keys (Ta / tam-atom interface)
#   make test       unit tests and headless tam-pane checks
#   make sanitize   build unit tests in build/sanitize with ASan and UBSan
#   make install    install to PREFIX (default $HOME/.local)
#   make uninstall  remove what install put there
#   make clean      remove build/

LUA ?= lua5.5
TIMING ?= 1
export TIMING

# The timer needs Lua 5.5 with the bit and ffi modules that tam-moon installs.
# Without them, or with "make MAKE_TIMER=", the same stages run without
# progress lines, times, stall checks or the block on sudo and pkexec in tests.
ifneq ($(origin MAKE_TIMER),command line)
MAKE_TIMER  := $(LUA) $(CURDIR)/tools/make-timer.lua
ifneq ($(shell TAM_MAKE_STAGE_WAIT_FILE= $(MAKE_TIMER) wait true >/dev/null 2>&1 && echo yes),yes)
MAKE_TIMER  :=
ifeq ($(MAKELEVEL),0)
$(warning no timing, stall checks or root block: $(LUA) cannot load bit and ffi; install tam-moon)
endif
endif
endif
RUN_SESSION  = $(if $(MAKE_TIMER),$(MAKE_TIMER) session,sh -c 'shift; exec "$$@"' _)
RUN_STAGE    = $(if $(MAKE_TIMER),$(MAKE_TIMER) run,sh -c 'shift; exec "$$@"' _)
RUN_EACH     = $(if $(MAKE_TIMER),$(MAKE_TIMER) each,sh -c 'shift; for c; do sh -c "$$c" || exit 1; done' _)
# Build stages use every CPU, or share the jobs of an outer "make -j".
JOBS        ?= $(shell nproc)
PAR          = $(if $(findstring jobserver,$(MAKEFLAGS)),,-j$(JOBS))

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
OUT = $(B)

VERSION := $(shell tr -d '[:space:]' < VERSION)
CFLAGS ?= -O2 -g
override CFLAGS += -std=c17 -Wall -Wextra -Wpedantic -Wshadow -Wvla \
	-D_POSIX_C_SOURCE=200809L -DTK_VERSION='"$(VERSION)"' \
	-Iinclude -Isrc -I$(OUT) -I$(LIBTAM_INC) \
	-ffile-prefix-map=$(CURDIR)=. -MMD -MP

CORE_SRCS = src/json.c src/model.c src/catalog.c src/macros.c src/backend.c src/composer.c src/apps.c
CORE_OBJS = $(patsubst src/%.c,$(OUT)/%.o,$(CORE_SRCS))

TAM_MACRO ?= $(or $(abspath $(wildcard ../tam-twig/src/commands/tam-macro/build/tam-macro)),tam-macro)
ATOM_DIR ?= ../tam-atom
ATOM_BUILD ?= $(ATOM_DIR)/build
ATOM_PREFIX ?= $(HOME)/.local
ATOM_LIB ?= $(if $(wildcard $(ATOM_DIR)/build/libatom.a),$(ATOM_DIR)/build/libatom.a,$(if $(wildcard $(ATOM_PREFIX)/lib/libatom.a),$(ATOM_PREFIX)/lib/libatom.a,$(ATOM_DIR)/build/libatom.a))
ATOM_FROM_SIBLING := $(filter $(ATOM_DIR)/build/libatom.a,$(ATOM_LIB))
ATOM_INCLUDE ?= $(if $(ATOM_FROM_SIBLING),$(ATOM_DIR)/include,$(ATOM_PREFIX)/include)
ATOM_VERSION_H ?= $(if $(ATOM_FROM_SIBLING),$(ATOM_BUILD)/include/atom/version.h,$(ATOM_PREFIX)/include/atom/version.h)
ATOM_INC_FLAGS = -I$(ATOM_INCLUDE) $(if $(ATOM_FROM_SIBLING),-I$(ATOM_BUILD)/include)
UI_OBJS = $(OUT)/main.o $(OUT)/ui_atom.o
# Ta matches Compose sequences with libtam-keymap, and KB11 reads/writes
# keyboard actions with libtam-actions, both beside libtam.a.
LIBTAM_KEYMAP ?= $(dir $(LIBTAM))libtam-keymap.a
LIBTAM_ACTIONS ?= $(dir $(LIBTAM))libtam-actions.a
CORE_LIBS = $(LIBTAM_ACTIONS) $(LIBTAM_KEYMAP) $(LIBTAM)
# tam-keys reload is libtam-tui's signal.
LIBTAM_TUI ?= $(dir $(LIBTAM))libtam-tui.a
UI_LIBS = $(ATOM_LIB) $(LIBTAM_TUI) $(CORE_LIBS)
UI_DEPS = $(ATOM_LIB) $(LIBTAM_TUI) $(LIBTAM_ACTIONS) $(LIBTAM_KEYMAP)

TEST_NAMES = test_json test_model test_catalog test_macros test_backend test_composer test_apps
TEST_BINS = $(addprefix $(OUT)/tests/,$(TEST_NAMES))

.PHONY: all _all test _test sanitize _sanitize install _install uninstall _uninstall clean _clean ensure-atom

all:
	+@$(RUN_SESSION) "tam-keys: all" $(MAKE) --no-print-directory _all

_all:
	+@$(RUN_STAGE) "Build tam-keys" $(MAKE) $(PAR) --no-print-directory $(OUT)/tam-keys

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

# These two print the version.
$(OUT)/main.o $(OUT)/ui_atom.o: VERSION

$(OUT)/%.o: src/%.c Makefile
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c -o $@ $<

$(OUT)/tam-keys: $(CORE_OBJS) $(UI_OBJS) $(UI_DEPS) $(LIBTAM) Makefile | ensure-atom
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(CORE_OBJS) $(UI_OBJS) $(UI_LIBS) -lm

$(OUT)/tests/%: tests/%.c $(CORE_OBJS) $(LIBTAM_ACTIONS) $(LIBTAM_KEYMAP) $(LIBTAM)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $< $(CORE_OBJS) $(CORE_LIBS)

# Its stand-in that never answers would cost the full second.
$(OUT)/tests/test_apps: tests/test_apps.c src/apps.c $(CORE_OBJS) $(LIBTAM_ACTIONS) $(LIBTAM_KEYMAP) $(LIBTAM)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -DASK_TIMEOUT_MS=250 $(LDFLAGS) -o $@ tests/test_apps.c src/apps.c $(filter-out $(OUT)/apps.o,$(CORE_OBJS)) $(CORE_LIBS)

$(OUT)/tests/test_atom_workflows: tests/test_atom_workflows.c src/ui_atom.c $(CORE_OBJS) $(ATOM_LIB) $(LIBTAM_ACTIONS) $(LIBTAM_KEYMAP) $(ATOM_VERSION_H) $(LIBTAM) Makefile
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(ATOM_INC_FLAGS) $(LDFLAGS) \
		-o $@ $< $(CORE_OBJS) $(UI_LIBS) -lm

test:
	+@$(RUN_SESSION) "tam-keys: test" $(MAKE) --no-print-directory _test

_test:
	+@$(RUN_STAGE) "Build tam-keys and tests" $(MAKE) $(PAR) --no-print-directory $(OUT)/tam-keys $(TEST_BINS) $(OUT)/tests/test_atom_workflows
	@$(RUN_STAGE) "Workflow tests" sh tests/test_atom_workflows.sh "$(OUT)/tests/test_atom_workflows" "$(TAM_MACRO)"
	@$(RUN_EACH) "Unit tests" $(TEST_BINS)
	@$(RUN_STAGE) "Headless checks" sh tests/test_atom_headless.sh "$(OUT)/tam-keys"

SAN = $(B)/sanitize
sanitize:
	+@$(RUN_SESSION) "tam-keys: sanitize" $(MAKE) --no-print-directory _sanitize

_sanitize:
	+@$(RUN_STAGE) "Build sanitized tests" $(MAKE) $(PAR) --no-print-directory B=$(SAN) CFLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" LDFLAGS="-fsanitize=address,undefined" $(addprefix $(SAN)/tests/,$(TEST_NAMES))
	@$(RUN_EACH) "Sanitized unit tests" $(addprefix $(SAN)/tests/,$(TEST_NAMES))

install:
	+@$(RUN_SESSION) "tam-keys: install" $(MAKE) --no-print-directory _install

_install:
	+@$(RUN_STAGE) "Build tam-keys" $(MAKE) $(PAR) --no-print-directory $(OUT)/tam-keys
	@$(RUN_STAGE) "Install tam-keys" install -Dm755 $(OUT)/tam-keys $(DESTDIR)$(BINDIR)/tam-keys

uninstall:
	+@$(RUN_SESSION) "tam-keys: uninstall" $(MAKE) --no-print-directory _uninstall

_uninstall:
	@$(RUN_STAGE) "Uninstall tam-keys" rm -f $(DESTDIR)$(BINDIR)/tam-keys

clean:
	+@$(RUN_SESSION) "tam-keys: clean" $(MAKE) --no-print-directory _clean

_clean:
	@$(RUN_STAGE) "Remove build output" rm -rf build

-include $(CORE_OBJS:.o=.d) $(UI_OBJS:.o=.d)
