# NLS solver build.
#
#   make              Linux             -> ./nls
#   mingw32-make      Windows (MinGW)   -> nls.exe
#
# Needs gcc and GNU binutils (ld, objcopy). Add -j for a parallel build.
#
# The executable holds two search cores that share the files in src/base:
# src/atsp (pure ATSP) and src/constrained (capacity, time windows, pickup
# and delivery). Both cores define the same function and variable names, so
# each one is linked into a single relocatable object whose only visible
# symbol is its entry point. src/nls.c reads the problem file and calls the
# matching entry point.

CC      = gcc
LD      = ld
OBJCOPY = objcopy
CFLAGS  = -O3

ifeq ($(OS),Windows_NT)
EXE := .exe
endif

# Directory helpers for both shells make may run under (sh or cmd.exe).
ifeq ($(shell echo $$0),$$0)
mkdir = if not exist "$(subst /,\,$(1))" mkdir "$(subst /,\,$(1))"
rmdir = if exist "$(subst /,\,$(1))" rmdir /S /Q "$(subst /,\,$(1))"
rmfile = if exist "$(subst /,\,$(1))" del /Q "$(subst /,\,$(1))"
else
mkdir = mkdir -p "$(1)"
rmdir = rm -rf "$(1)"
rmfile = rm -f "$(1)"
endif

BASE := $(wildcard src/base/*.c)

.PHONY: all clean
all: nls$(EXE)

# core_rules(<core directory>, <entry point>)
define core_rules
$(1)_OBJ := $$(patsubst %.c,build/$(1)/%.o,$$(notdir $$(BASE) $$(wildcard src/$(1)/*.c)))
$(1)_HDR := $$(wildcard src/$(1)/*.h src/base/*.h)

build/$(1)/LKHmain.o: ENTRY := -Dmain=$(2)

build/$(1)/%.o: src/base/%.c $$($(1)_HDR) | build/$(1)
	$$(CC) $$(CFLAGS) -Isrc/$(1) -Isrc/base $$(ENTRY) -c $$< -o $$@

build/$(1)/%.o: src/$(1)/%.c $$($(1)_HDR) | build/$(1)
	$$(CC) $$(CFLAGS) -Isrc/$(1) -Isrc/base -c $$< -o $$@

build/$(1).o: $$($(1)_OBJ)
	$$(LD) -r -d -o $$@ $$^
	$$(OBJCOPY) -w --keep-global-symbol="*$(2)" $$@

build/$(1):
	$$(call mkdir,build/$(1))
endef

$(eval $(call core_rules,atsp,NlsAtspMain))
$(eval $(call core_rules,constrained,NlsConstrainedMain))

build/nls.o: src/nls.c src/dispatch.h | build/atsp
	$(CC) $(CFLAGS) -c $< -o $@

nls$(EXE): build/nls.o build/atsp.o build/constrained.o
	$(CC) $(CFLAGS) -o $@ $^ -lm

clean:
	$(call rmdir,build)
	$(call rmfile,nls$(EXE))
