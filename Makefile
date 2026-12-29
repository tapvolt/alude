CC ?= cc
CFLAGS ?= -O2
WARN = -Wall -Wextra -Werror
NASM ?= $(or $(wildcard build/tools/nasm/*/bin/nasm),nasm)
AMIGA_CC ?= $(or $(wildcard build/tools/m68k-amigaos-gcc-16.2/bin/m68k-amigaos-gcc),m68k-amigaos-gcc)
AMIGA_FLAGS = -m68000 -msoft-float -mcrt=nix13 -Os -s
VAMOS ?= $(or $(wildcard build/vamos/bin/vamos),vamos)
CPU = src/cpu/interpreter.c src/guest_memory.c
CORE = src/dos/mapped.c src/dos/document.c src/dos/keyboard.c $(CPU) src/text_display.c src/dos/video.c src/dos/com.c src/dos/search.c src/dos/input.c src/dos/output.c src/dos/blocks.c
ALLOC_TEST_SRC = tests/host_alloc.c src/ram.c
RAM_HEADERS = include/ram.h include/host.h include/dos_layout.h
ALLOC_TEST_DEPS = $(ALLOC_TEST_SRC) $(RAM_HEADERS) Makefile
RAM_TEST_SRC = tests/ram.c src/ram.c
RAM_TEST_DEPS = $(RAM_TEST_SRC) $(RAM_HEADERS) Makefile
CONFIG_TEST_SRC = tests/ram_config.c src/ram_config.c src/ram.c
CONFIG_TEST_DEPS = $(CONFIG_TEST_SRC) include/ram_config.h $(RAM_HEADERS) Makefile
BLOCK_TEST_SRC = tests/dos_blocks.c src/dos/blocks.c src/guest_memory.c
BLOCK_TEST_DEPS = $(BLOCK_TEST_SRC) include/dos_blocks.h include/guest_memory.h Makefile
MEMORY_TEST_DEPS = tests/guest_memory.c src/guest_memory.c include/guest_memory.h Makefile
CPU_TEST_DEPS = tests/cpu.c tests/8088.inc $(CPU) include/cpu.h include/com.h include/dos_layout.h include/guest_memory.h Makefile
COM_TEST_DEPS = tests/com.c build/test-drive-search.inc build/test-version-run.inc $(CORE) $(HEADERS) Makefile
HEADERS = include/mapped.h include/document.h include/keyboard.h include/console.h include/text_display.h include/bios_video.h include/cpu.h include/com.h include/dos_layout.h include/host.h include/guest_memory.h include/dos_blocks.h src/dos/search.h
CLI_CORE = $(CORE) src/render.c src/font.c src/ram.c src/ram_config.c
CLI_HEADERS = $(HEADERS) include/presentation.h include/render.h include/ram.h include/ram_config.h
CLI = src/main.c $(CLI_CORE)
FIXTURES = HELLO RET COUNT ALPHABET SUM CALL FLAGS LOOP TRIM ARGS WRITE
HOST_FIXTURES = $(addprefix build/,$(addsuffix .COM,$(FIXTURES)))
AMIGA_FIXTURES = $(addprefix build/amiga/,$(addsuffix .COM,$(FIXTURES)))

.PHONY: all test amiga test-amiga test-kick13 verify-amiga-hunk deploy clean
all: build/alude $(HOST_FIXTURES)

build build/amiga:
	mkdir -p $@

build/alude: $(CLI) src/platform/screen_posix.c src/platform/dir_posix.c src/platform/posix.c $(CLI_HEADERS) Makefile | build
	$(CC) -std=c99 $(WARN) -pedantic $(CFLAGS) -Iinclude $(CLI) src/platform/screen_posix.c src/platform/dir_posix.c src/platform/posix.c -o $@

.PHONY: test-catalog-export
build/catalog-export: tools/catalog-export.c src/dos/search.c $(HEADERS) | build
	$(CC) -std=c99 $(WARN) -pedantic $(CFLAGS) -ffunction-sections -Wl,--gc-sections -Iinclude tools/catalog-export.c src/dos/search.c -o $@

test-catalog-export: build/catalog-export build/alude build/test-catalog.com
	sh tests/catalog-export.sh

build/HELLO.COM: tests/fixtures/hello.asm | build
	$(NASM) -f bin -o $@ $<
build/RET.COM: tests/fixtures/ret.asm | build
	$(NASM) -f bin -o $@ $<
build/COUNT.COM: tests/fixtures/count.asm | build
	$(NASM) -f bin -o $@ $<
build/ALPHABET.COM: tests/fixtures/alphabet.asm | build
	$(NASM) -f bin -o $@ $<
build/SUM.COM: tests/fixtures/sum.asm | build
	$(NASM) -f bin -o $@ $<
build/CALL.COM: tests/fixtures/call.asm | build
	$(NASM) -f bin -o $@ $<
build/FLAGS.COM: tests/fixtures/flags.asm | build
	$(NASM) -f bin -o $@ $<
build/LOOP.COM: tests/fixtures/loop.asm | build
	$(NASM) -f bin -o $@ $<
build/TRIM.COM: tests/fixtures/trim.asm | build
	$(NASM) -f bin -o $@ $<
build/ARGS.COM: tests/fixtures/args.asm | build
	$(NASM) -f bin -o $@ $<
build/WRITE.COM: tests/fixtures/write.asm | build
	$(NASM) -f bin -o $@ $<

build/test-ram: $(RAM_TEST_DEPS) | build
	$(CC) -std=c99 $(WARN) -pedantic $(CFLAGS) -Iinclude $(RAM_TEST_SRC) -o $@

build/test-ram-config: $(CONFIG_TEST_DEPS) | build
	$(CC) -std=c99 $(WARN) -pedantic $(CFLAGS) -Iinclude $(CONFIG_TEST_SRC) -o $@

build/test-memory: $(MEMORY_TEST_DEPS) | build
	$(CC) -std=c99 $(WARN) -pedantic $(CFLAGS) -Iinclude tests/guest_memory.c src/guest_memory.c -o $@

build/test-blocks: $(BLOCK_TEST_DEPS) | build
	$(CC) -std=c99 $(WARN) -pedantic $(CFLAGS) -Iinclude $(BLOCK_TEST_SRC) -o $@

build/test-com: $(COM_TEST_DEPS) | build
	$(CC) -std=c99 $(WARN) -pedantic $(CFLAGS) -Iinclude tests/com.c $(CORE) -o $@

build/test-cpu: $(CPU_TEST_DEPS) | build
	$(CC) -std=c99 $(WARN) -pedantic $(CFLAGS) -Iinclude tests/cpu.c $(CPU) -o $@

build/test-alloc: $(ALLOC_TEST_DEPS) src/platform/posix.c | build
	$(CC) -std=c99 $(WARN) -pedantic $(CFLAGS) -Iinclude -Dmalloc=record_alloc -Dfree=record_free \
		$(ALLOC_TEST_SRC) src/platform/posix.c -o $@

build/test-main.o: src/main.c $(CLI_HEADERS) Makefile | build
	$(CC) -std=c99 $(WARN) -pedantic $(CFLAGS) -Iinclude -DALUDE_AMIGA_BREAK -Dmain=alude_main -c $< -o $@

build/test-ownership: tests/ownership.c build/test-main.o src/platform/screen_posix.c src/platform/dir_posix.c $(CLI_CORE) $(CLI_HEADERS) Makefile | build
	$(CC) -std=c99 $(WARN) -pedantic $(CFLAGS) -Iinclude $< build/test-main.o src/platform/screen_posix.c src/platform/dir_posix.c $(CLI_CORE) -o $@

# Binary probes for tests only, not part of the Amiga deployment.
PROBES = build/drive_map.com build/drive_profile.com build/word_math.com build/video_info.com build/video_bda.com build/video_scroll.com build/keyboard_bytes.com build/video_transfer.com build/document_stage.com build/document_dup.com build/document_check.com build/interactive_file.com build/video_palette.com build/keyboard_check.com build/interactive_screen.com build/video_memory.com build/video_cursor.com build/video_hello.com build/test-grant.exe build/test-allocate.com build/test-ioctl.com build/test-ioctl-set.com build/test-error-query.com build/test-dbcs.com build/test-dbcs4.com build/test-dbcs4.exe build/test-date.com build/test-handles.com build/test-saved-input.com build/test-display.com build/test-psp.com build/test-write.com build/test-stdin.com build/test-seek-stdin.com build/test-copy.com \
	build/test-relocate.com build/test-xchg.com build/test-lods.com build/test-shr-byte.com build/test-sar-cl.com build/test-sar-one.com build/test-shl-one.com build/test-shr-one.com build/test-rotate-word.com build/test-rcl-word.com build/test-rcr-byte.com build/test-rol-byte.com build/test-xlat.com build/test-es-lodsb.com build/test-es-lodsw.com build/test-ds-load-al.com \
	build/test-ss-lodsb.com build/test-cs-lodsb.com build/test-ss-byte-load.com build/test-ss-load.com build/test-ss-store-byte.com build/test-stosb.com build/test-rep-stosb.com build/test-repne-scasb.com \
	build/test-stc.com build/test-lahf.com build/test-sahf.com build/test-cli-sti.com build/test-adc.com build/test-sbb-byte.com build/test-adc-byte-source.com build/test-adc-dest.com build/test-shift-cl.com build/test-not.com \
	build/test-neg.com build/test-neg-byte.com build/test-unpack.com build/test-segments.com build/test-cs-store.com \
	build/test-search.com build/test-dta.com build/test-dta.exe build/test-version.com build/test-drive.com build/test-media.com build/test-msg-query.com build/test-append-query.com build/test-ifs-check.com build/test-catalog.com build/test-manifest.com build/test-environment.com build/test-moffs.com \
	build/test-mov-imm-mem.com build/test-es-cmp.com build/test-es-dec.com build/test-es-inc.com build/test-word-mask.com build/test-ss-test.com build/test-es-test.com build/test-es-word-test.com build/test-es-shl.com build/test-cs-arithmetic.com build/test-cs-or-byte.com build/test-cs-byte-cmp.com build/test-cs-byte-load.com build/test-cs-word-cmp.com build/test-ds-call.com build/test-escape.com build/test-popf.com build/test-iret.com build/test-guest-int.com build/test-cs-call-word.com build/test-cs-push-word.com build/test-es-store-ax.com build/test-cs-store-ax.com build/test-cmpsb.com build/test-ss-cmp-iw.com build/test-ss-imm-cmp.com build/test-ss-direct-al.com build/test-ss-direct-ax.com build/test-es-reg-cmp.com build/test-ss-es.com build/test-ss-sub.com build/test-ss-cmp-source.com build/test-imul.com build/test-idiv.com build/test-ss-div-word.com build/test-cs-mul.com build/test-ss-push-cs.com build/test-ss-store-imm.com build/test-neg-memory.com build/test-ss-inc.com build/test-ss-dec.com build/test-ss-push-word.com build/test-ds-and.com build/test-ds-logic.com build/test-ds-jmp.com build/test-ds-load-word.com build/test-ds-store-word.com build/test-es-add-byte.com build/test-es-add-source.com build/test-es-adc.com build/test-es-imm-cmp.com build/test-es-word-cmp.com build/test-ds-stack.com \
	build/test-pop-mem.com build/test-jmp-indirect.com build/test-call-indirect.com build/test-es-far-call.com build/test-push-cs.com \
	build/test-retf.com build/test-push-rm.com build/test-dec-mem.com build/test-xchg-byte.com build/test-xchg-mem.com \
	build/test-bios-ticks.com build/test-resize.com build/test-vectors.com build/test-set-vectors.com \
	build/test-les.com build/test-ss-les.com build/test-lds.com build/test-mov-ss.com build/test-startup.com \
	build/test-startup-time.com build/test-startup-args.com build/test-startup-exit.com \
	build/test-startup-env.com build/test-startup-tail.com build/test-startup-quotes.com \
	build/test-startup-argv.com build/test-startup-env-copy.com build/test-startup-alloc.com \
	build/test-startup-version.com build/test-startup-name-boundary.com \
	build/test-startup-quoted-argv.com build/test-startup-separators.com \
	build/test-startup-quoted-tab.com build/test-startup-quote-transition.com \
	build/test-startup-single-word.com build/test-startup-quoted-limit.com \
	build/test-startup-quoted-second.com build/test-startup-quoted-middle.com \
	build/test-startup-quoted-pair.com
build/test-grant.exe: tests/fixtures/grant.asm | build
	$(NASM) -f bin -o $@ $<
build/test-allocate.com: tests/fixtures/allocate.asm | build
	$(NASM) -f bin -o $@ $<
build/test-saved-input.com: tests/fixtures/saved-input.asm | build
	$(NASM) -f bin -o $@ $<
build/test-handles.com: tests/fixtures/handles.asm | build
	$(NASM) -f bin -o $@ $<
build/test-error-query.com: tests/fixtures/test-error-query.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ioctl-set.com: tests/fixtures/test-ioctl-set.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ioctl.com: tests/fixtures/ioctl.asm | build
	$(NASM) -f bin -o $@ $<
build/test-dbcs4.com: tests/fixtures/dbcs4.asm | build
	$(NASM) -f bin -o $@ $<
build/test-dbcs4.exe: tests/fixtures/dbcs4.asm | build
	$(NASM) -DMZ -f bin -o $@ $<
build/test-dbcs.com: tests/fixtures/dbcs.asm | build
	$(NASM) -f bin -o $@ $<
build/test-date.com: tests/fixtures/date.asm | build
	$(NASM) -f bin -o $@ $<
build/test-display.com: tests/fixtures/display.asm | build
	$(NASM) -f bin -o $@ $<
build/test-psp.com: tests/fixtures/psp.asm | build
	$(NASM) -f bin -o $@ $<
build/test-write.com: tests/fixtures/test-write.asm | build
	$(NASM) -f bin -o $@ $<
build/test-stdin.com: tests/fixtures/test-stdin.asm | build
	$(NASM) -f bin -o $@ $<
build/test-seek-stdin.com: tests/fixtures/test-seek-stdin.asm | build
	$(NASM) -f bin -o $@ $<
build/test-copy.com: tests/fixtures/test-copy.asm | build
	$(NASM) -f bin -o $@ $<
build/test-relocate.com: tests/fixtures/test-relocate.asm | build
	$(NASM) -f bin -o $@ $<
build/test-xchg.com: tests/fixtures/test-xchg.asm | build
	$(NASM) -f bin -o $@ $<
build/test-rotate-word.com: tests/fixtures/test-rotate-word.asm | build
	$(NASM) -f bin -o $@ $<
build/test-rcl-word.com: tests/fixtures/test-rcl-word.asm | build
	$(NASM) -f bin -o $@ $<
build/test-rcr-byte.com: tests/fixtures/test-rcr-byte.asm | build
	$(NASM) -f bin -o $@ $<
build/test-rol-byte.com: tests/fixtures/test-rol-byte.asm | build
	$(NASM) -f bin -o $@ $<
build/test-sar-cl.com: tests/fixtures/test-sar-cl.asm | build
	$(NASM) -f bin -o $@ $<
build/test-sar-one.com: tests/fixtures/test-sar-one.asm | build
	$(NASM) -f bin -o $@ $<
build/test-shl-one.com: tests/fixtures/test-shl-one.asm | build
	$(NASM) -f bin -o $@ $<
build/test-shr-one.com: tests/fixtures/test-shr-one.asm | build
	$(NASM) -f bin -o $@ $<
build/test-shr-byte.com: tests/fixtures/test-shr-byte.asm | build
	$(NASM) -f bin -o $@ $<
build/test-xlat.com: tests/fixtures/test-xlat.asm | build
	$(NASM) -f bin -o $@ $<
build/test-lods.com: tests/fixtures/test-lods.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ds-load-al.com: tests/fixtures/test-ds-load-al.asm | build
	$(NASM) -f bin -o $@ $<
build/test-es-lodsw.com: tests/fixtures/test-es-lodsw.asm | build
	$(NASM) -f bin -o $@ $<
build/test-es-lodsb.com: tests/fixtures/test-es-lodsb.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ss-store-byte.com: tests/fixtures/test-ss-store-byte.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ss-byte-load.com: tests/fixtures/test-ss-byte-load.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ss-load.com: tests/fixtures/test-ss-load.asm | build
	$(NASM) -f bin -o $@ $<
build/test-cs-lodsb.com: tests/fixtures/test-cs-lodsb.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ss-lodsb.com: tests/fixtures/test-ss-lodsb.asm | build
	$(NASM) -f bin -o $@ $<
build/test-stosb.com: tests/fixtures/test-stosb.asm | build
	$(NASM) -f bin -o $@ $<
build/test-rep-stosb.com: tests/fixtures/test-rep-stosb.asm | build
	$(NASM) -f bin -o $@ $<
build/test-repne-scasb.com: tests/fixtures/test-repne-scasb.asm | build
	$(NASM) -f bin -o $@ $<
build/test-sahf.com: tests/fixtures/test-sahf.asm | build
	$(NASM) -f bin -o $@ $<
build/test-lahf.com: tests/fixtures/test-lahf.asm | build
	$(NASM) -f bin -o $@ $<
build/test-stc.com: tests/fixtures/test-stc.asm | build
	$(NASM) -f bin -o $@ $<
build/test-cli-sti.com: tests/fixtures/test-cli-sti.asm | build
	$(NASM) -f bin -o $@ $<
build/test-mov-ss.com: tests/fixtures/test-mov-ss.asm | build
	$(NASM) -f bin -o $@ $<
build/test-sbb-byte.com: tests/fixtures/test-sbb-byte.asm | build
	$(NASM) -f bin -o $@ $<
build/test-adc-byte-source.com: tests/fixtures/test-adc-byte-source.asm | build
	$(NASM) -f bin -o $@ $<
build/test-adc-dest.com: tests/fixtures/test-adc-dest.asm | build
	$(NASM) -f bin -o $@ $<
build/test-adc.com: tests/fixtures/test-adc.asm | build
	$(NASM) -f bin -o $@ $<
build/test-shift-cl.com: tests/fixtures/test-shift-cl.asm | build
	$(NASM) -f bin -o $@ $<
build/test-not.com: tests/fixtures/test-not.asm | build
	$(NASM) -f bin -o $@ $<
build/test-neg-byte.com: tests/fixtures/test-neg-byte.asm | build
	$(NASM) -f bin -o $@ $<
build/test-neg.com: tests/fixtures/test-neg.asm | build
	$(NASM) -f bin -o $@ $<
build/test-unpack.com: tests/fixtures/test-unpack.asm | build
	$(NASM) -f bin -o $@ $<
build/test-segments.com: tests/fixtures/test-segments.asm | build
	$(NASM) -f bin -o $@ $<
build/test-cs-store.com: tests/fixtures/test-cs-store.asm | build
	$(NASM) -f bin -o $@ $<
build/test-drive-search.com: tests/fixtures/test-drive-search.asm | build
	$(NASM) -f bin -o $@ $<
build/test-version-run.com: tests/fixtures/test-version-run.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ifs-check.com: tests/fixtures/test-ifs-check.asm | build
	$(NASM) -f bin -o $@ $<
build/test-append-query.com: tests/fixtures/test-append-query.asm | build
	$(NASM) -f bin -o $@ $<
build/test-msg-query.com: tests/fixtures/test-msg-query.asm | build
	$(NASM) -f bin -o $@ $<
build/test-drive-search.inc build/test-version-run.inc: build/%.inc: build/%.com
	od -An -v -tu1 $< | awk '{for(i=1;i<=NF;i++) printf "%s,", $$i; print ""}' > $@
build/test-search.com: tests/fixtures/test-search.asm | build
	$(NASM) -f bin -o $@ $<
build/test-dta.com: tests/fixtures/test-dta.asm | build
	$(NASM) -f bin -o $@ $<
build/test-dta.exe: tests/fixtures/test-dta.asm | build
	$(NASM) -DMZ_IMAGE -f bin -o $@ $<
build/test-version.com: tests/fixtures/test-version.asm | build
	$(NASM) -f bin -o $@ $<
build/test-media.com: tests/fixtures/test-media.asm | build
	$(NASM) -f bin -o $@ $<
build/test-manifest.com: tests/fixtures/test-manifest.asm | build
	$(NASM) -f bin -o $@ $<
build/test-catalog.com: tests/fixtures/test-catalog.asm | build
	$(NASM) -f bin -o $@ $<
build/test-drive.com: tests/fixtures/test-drive.asm | build
	$(NASM) -f bin -o $@ $<
build/test-environment.com: tests/fixtures/test-environment.asm | build
	$(NASM) -f bin -o $@ $<
build/test-moffs.com: tests/fixtures/test-moffs.asm | build
	$(NASM) -f bin -o $@ $<
build/test-mov-imm-mem.com: tests/fixtures/test-mov-imm-mem.asm | build
	$(NASM) -f bin -o $@ $<
build/test-es-shl.com: tests/fixtures/test-es-shl.asm | build
	$(NASM) -f bin -o $@ $<
build/test-word-mask.com: tests/fixtures/test-word-mask.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ss-test.com: tests/fixtures/test-ss-test.asm | build
	$(NASM) -f bin -o $@ $<
build/test-es-word-test.com: tests/fixtures/test-es-word-test.asm | build
	$(NASM) -f bin -o $@ $<
build/test-es-test.com: tests/fixtures/test-es-test.asm | build
	$(NASM) -f bin -o $@ $<
build/test-es-dec.com: tests/fixtures/test-es-dec.asm | build
	$(NASM) -f bin -o $@ $<
build/test-es-inc.com: tests/fixtures/test-es-inc.asm | build
	$(NASM) -f bin -o $@ $<
build/test-es-adc.com: tests/fixtures/test-es-adc.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ds-and.com: tests/fixtures/test-ds-and.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ds-logic.com: tests/fixtures/test-ds-logic.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ds-jmp.com: tests/fixtures/test-ds-jmp.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ds-load-word.com: tests/fixtures/test-ds-load-word.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ds-store-word.com: tests/fixtures/test-ds-store-word.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ss-store-imm.com: tests/fixtures/test-ss-store-imm.asm | build
	$(NASM) -f bin -o $@ $<
build/test-neg-memory.com: tests/fixtures/test-neg-memory.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ss-inc.com: tests/fixtures/test-ss-inc.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ss-dec.com: tests/fixtures/test-ss-dec.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ss-push-word.com: tests/fixtures/test-ss-push-word.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ss-push-cs.com: tests/fixtures/test-ss-push-cs.asm | build
	$(NASM) -f bin -o $@ $<
build/test-imul.com: tests/fixtures/test-imul.asm | build
	$(NASM) -f bin -o $@ $<
build/test-idiv.com: tests/fixtures/test-idiv.asm | build
	$(NASM) -f bin -o $@ $<
build/test-cs-mul.com: tests/fixtures/test-cs-mul.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ss-div-word.com: tests/fixtures/test-ss-div-word.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ss-es.com: tests/fixtures/test-ss-es.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ss-sub.com: tests/fixtures/test-ss-sub.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ss-cmp-source.com: tests/fixtures/test-ss-cmp-source.asm | build
	$(NASM) -f bin -o $@ $<
build/test-es-reg-cmp.com: tests/fixtures/test-es-reg-cmp.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ss-direct-al.com: tests/fixtures/test-ss-direct-al.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ss-direct-ax.com: tests/fixtures/test-ss-direct-ax.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ss-cmp-iw.com: tests/fixtures/test-ss-cmp-iw.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ss-imm-cmp.com: tests/fixtures/test-ss-imm-cmp.asm | build
	$(NASM) -f bin -o $@ $<
build/test-cmpsb.com: tests/fixtures/test-cmpsb.asm | build
	$(NASM) -f bin -o $@ $<
build/test-cs-store-ax.com: tests/fixtures/test-cs-store-ax.asm | build
	$(NASM) -f bin -o $@ $<
build/test-es-store-ax.com: tests/fixtures/test-es-store-ax.asm | build
	$(NASM) -f bin -o $@ $<
build/test-cs-push-word.com: tests/fixtures/test-cs-push-word.asm | build
	$(NASM) -f bin -o $@ $<
build/test-cs-call-word.com: tests/fixtures/test-cs-call-word.asm | build
	$(NASM) -f bin -o $@ $<
build/test-guest-int.com: tests/fixtures/test-guest-int.asm | build
	$(NASM) -f bin -o $@ $<
build/test-popf.com: tests/fixtures/test-popf.asm | build
	$(NASM) -f bin -o $@ $<
build/test-iret.com: tests/fixtures/test-iret.asm | build
	$(NASM) -f bin -o $@ $<
build/test-escape.com: tests/fixtures/test-escape.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ds-call.com: tests/fixtures/test-ds-call.asm | build
	$(NASM) -f bin -o $@ $<
build/test-cs-byte-load.com: tests/fixtures/test-cs-byte-load.asm | build
	$(NASM) -f bin -o $@ $<
build/test-cs-byte-cmp.com: tests/fixtures/test-cs-byte-cmp.asm | build
	$(NASM) -f bin -o $@ $<
build/test-cs-or-byte.com: tests/fixtures/test-cs-or-byte.asm | build
	$(NASM) -f bin -o $@ $<
build/test-cs-word-cmp.com: tests/fixtures/test-cs-word-cmp.asm | build
	$(NASM) -f bin -o $@ $<
build/test-cs-arithmetic.com: tests/fixtures/test-cs-arithmetic.asm | build
	$(NASM) -f bin -o $@ $<
build/test-es-add-byte.com: tests/fixtures/test-es-add-byte.asm | build
	$(NASM) -f bin -o $@ $<
build/test-es-add-source.com: tests/fixtures/test-es-add-source.asm | build
	$(NASM) -f bin -o $@ $<
build/test-es-imm-cmp.com: tests/fixtures/test-es-imm-cmp.asm | build
	$(NASM) -f bin -o $@ $<
build/test-es-word-cmp.com: tests/fixtures/test-es-word-cmp.asm | build
	$(NASM) -f bin -o $@ $<
build/test-es-cmp.com: tests/fixtures/test-es-cmp.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ds-stack.com: tests/fixtures/test-ds-stack.asm | build
	$(NASM) -f bin -o $@ $<
build/test-pop-mem.com: tests/fixtures/test-pop-mem.asm | build
	$(NASM) -f bin -o $@ $<
build/test-jmp-indirect.com: tests/fixtures/test-jmp-indirect.asm | build
	$(NASM) -f bin -o $@ $<
build/test-es-far-call.com: tests/fixtures/test-es-far-call.asm | build
	$(NASM) -f bin -o $@ $<
build/test-call-indirect.com: tests/fixtures/test-call-indirect.asm | build
	$(NASM) -f bin -o $@ $<
build/test-push-cs.com: tests/fixtures/test-push-cs.asm | build
	$(NASM) -f bin -o $@ $<
build/test-retf.com: tests/fixtures/test-retf.asm | build
	$(NASM) -f bin -o $@ $<
build/test-push-rm.com: tests/fixtures/test-push-rm.asm | build
	$(NASM) -f bin -o $@ $<
build/test-dec-mem.com: tests/fixtures/test-dec-mem.asm | build
	$(NASM) -f bin -o $@ $<
build/test-xchg-byte.com: tests/fixtures/test-xchg-byte.asm | build
	$(NASM) -f bin -o $@ $<
build/test-xchg-mem.com: tests/fixtures/test-xchg-mem.asm | build
	$(NASM) -f bin -o $@ $<
build/test-bios-ticks.com: tests/fixtures/test-bios-ticks.asm | build
	$(NASM) -f bin -o $@ $<
build/test-resize.com: tests/fixtures/test-resize.asm | build
	$(NASM) -f bin -o $@ $<
build/test-startup.com: tests/fixtures/test-startup.asm | build
	$(NASM) -f bin -o $@ $<
build/test-startup-time.com: tests/fixtures/test-startup-time.asm | build
	$(NASM) -f bin -o $@ $<
build/test-startup-args.com: tests/fixtures/test-startup-args.asm | build
	$(NASM) -f bin -o $@ $<
build/test-startup-exit.com: tests/fixtures/test-startup-exit.asm | build
	$(NASM) -f bin -o $@ $<
build/test-startup-env.com: tests/fixtures/test-startup-env.asm | build
	$(NASM) -f bin -o $@ $<
build/test-startup-tail.com: tests/fixtures/test-startup-tail.asm | build
	$(NASM) -f bin -o $@ $<
build/test-startup-quotes.com: tests/fixtures/test-startup-quotes.asm | build
	$(NASM) -f bin -o $@ $<
build/test-startup-argv.com: tests/fixtures/test-startup-argv.asm | build
	$(NASM) -f bin -o $@ $<
build/test-startup-env-copy.com: tests/fixtures/test-startup-env-copy.asm | build
	$(NASM) -f bin -o $@ $<
build/test-startup-alloc.com: tests/fixtures/test-startup-alloc.asm | build
	$(NASM) -f bin -o $@ $<
build/test-startup-version.com: tests/fixtures/test-startup-version.asm | build
	$(NASM) -f bin -o $@ $<
build/test-startup-name-boundary.com: tests/fixtures/test-startup-name-boundary.asm | build
	$(NASM) -f bin -o $@ $<
build/test-startup-quoted-argv.com: tests/fixtures/test-startup-quoted-argv.asm | build
	$(NASM) -f bin -o $@ $<
build/test-startup-separators.com: tests/fixtures/test-startup-separators.asm | build
	$(NASM) -f bin -o $@ $<
build/test-startup-quoted-tab.com: tests/fixtures/test-startup-quoted-tab.asm | build
	$(NASM) -f bin -o $@ $<
build/test-startup-quote-transition.com: tests/fixtures/test-startup-quote-transition.asm | build
	$(NASM) -f bin -o $@ $<
build/test-startup-single-word.com: tests/fixtures/test-startup-single-word.asm | build
	$(NASM) -f bin -o $@ $<
build/test-startup-quoted-limit.com: tests/fixtures/test-startup-quoted-limit.asm | build
	$(NASM) -f bin -o $@ $<
build/test-startup-quoted-second.com: tests/fixtures/test-startup-quoted-second.asm | build
	$(NASM) -f bin -o $@ $<
build/test-startup-quoted-middle.com: tests/fixtures/test-startup-quoted-middle.asm | build
	$(NASM) -f bin -o $@ $<
build/test-startup-quoted-pair.com: tests/fixtures/test-startup-quoted-pair.asm | build
	$(NASM) -f bin -o $@ $<
build/test-vectors.com: tests/fixtures/test-vectors.asm | build
	$(NASM) -f bin -o $@ $<
build/test-set-vectors.com: tests/fixtures/test-set-vectors.asm | build
	$(NASM) -f bin -o $@ $<
build/test-ss-les.com: tests/fixtures/test-ss-les.asm | build
	$(NASM) -f bin -o $@ $<
build/test-les.com: tests/fixtures/test-les.asm | build
	$(NASM) -f bin -o $@ $<
build/test-lds.com: tests/fixtures/test-lds.asm | build
	$(NASM) -f bin -o $@ $<

test: all build/test-keyboard build/test-render build/test-text build/test-memory build/test-blocks build/test-com build/test-cpu \
		build/test-alloc build/test-ownership build/test-ram build/test-ram-config $(PROBES)
	./build/test-alloc
	./build/test-ram
	./build/test-ram-config
	./build/test-text
	./build/test-render
	./build/test-keyboard
	./build/test-memory
	./build/test-blocks
	./build/test-com
	./build/test-cpu
	sh tests/cli.sh host
	sh tests/mapped.sh
	sh tests/input_display.sh

amiga: build/amiga/ALUDE $(AMIGA_FIXTURES)

build/amiga/ALUDE: $(RENDER) $(RENDER_H) src/platform/screen_amiga.c src/platform/dir_amiga.c $(CLI) src/platform/amiga.c $(CLI_HEADERS) Makefile | build/amiga
	$(AMIGA_CC) -std=gnu99 $(WARN) $(AMIGA_FLAGS) -Iinclude -DALUDE_AMIGA_BREAK $(CLI) src/platform/amiga.c src/platform/screen_amiga.c src/platform/dir_amiga.c -o $@

build/amiga/%.COM: build/%.COM | build/amiga
	cp $< $@

build/test-ram-68k: $(RAM_TEST_DEPS) | build
	$(AMIGA_CC) -std=gnu99 $(WARN) $(AMIGA_FLAGS) -Iinclude $(RAM_TEST_SRC) -o $@

build/test-ram-config-68k: $(CONFIG_TEST_DEPS) | build
	$(AMIGA_CC) -std=gnu99 $(WARN) $(AMIGA_FLAGS) -Iinclude $(CONFIG_TEST_SRC) -o $@

build/test-memory-68k: $(MEMORY_TEST_DEPS) | build
	$(AMIGA_CC) -std=gnu99 $(WARN) $(AMIGA_FLAGS) -Iinclude tests/guest_memory.c src/guest_memory.c -o $@

build/test-blocks-68k: $(BLOCK_TEST_DEPS) | build
	$(AMIGA_CC) -std=gnu99 $(WARN) $(AMIGA_FLAGS) -Iinclude $(BLOCK_TEST_SRC) -o $@

build/test-com-68k: $(COM_TEST_DEPS) | build
	$(AMIGA_CC) -std=gnu99 $(WARN) $(AMIGA_FLAGS) -Iinclude tests/com.c $(CORE) -o $@

build/test-cpu-68k: $(CPU_TEST_DEPS) | build
	$(AMIGA_CC) -std=gnu99 $(WARN) $(AMIGA_FLAGS) -Iinclude tests/cpu.c $(CPU) -o $@

# Use the NDK function prototypes instead of inline Exec calls for this test only.
build/test-alloc-68k: $(ALLOC_TEST_DEPS) src/platform/amiga.c | build
	$(AMIGA_CC) -std=gnu99 $(WARN) $(AMIGA_FLAGS) -Iinclude -D_NO_INLINE \
		-DAllocMem=record_alloc_mem -DFreeMem=record_free_mem -DAvailMem=record_avail_mem \
		$(ALLOC_TEST_SRC) src/platform/amiga.c -o $@

build/test-stdin-68k: tests/amiga_stdin.c src/platform/amiga.c $(RAM_HEADERS) Makefile | build
	$(AMIGA_CC) -std=gnu99 $(WARN) $(AMIGA_FLAGS) -Iinclude -D_NO_INLINE \
		-DSetSignal=record_signal -DInput=record_input -DRead=record_read \
		-DSeek=record_seek -DIsInteractive=record_interactive $< src/platform/amiga.c -o $@

test-amiga: amiga build/test-keyboard-68k build/test-render-68k build/test-text-68k build/test-memory-68k build/test-blocks-68k build/test-com-68k build/test-cpu-68k \
		build/test-alloc-68k build/test-stdin-68k build/test-ram-68k build/test-ram-config-68k $(PROBES)
	$(VAMOS) -S -C 68000 build/test-alloc-68k
	$(VAMOS) -S -C 68000 build/test-stdin-68k
	$(VAMOS) -S -C 68000 build/test-ram-68k
	$(VAMOS) -S -C 68000 build/test-ram-config-68k
	$(VAMOS) -S -C 68000 build/test-text-68k
	$(VAMOS) -S -C 68000 build/test-render-68k
	$(VAMOS) -S -C 68000 build/test-keyboard-68k
	$(VAMOS) -S -C 68000 build/test-memory-68k
	$(VAMOS) -S -C 68000 build/test-blocks-68k
	$(VAMOS) -S -C 68000 build/test-com-68k
	$(VAMOS) -S -C 68000 build/test-cpu-68k
	VAMOS="$(VAMOS)" sh tests/cli.sh amiga

test-kick13: amiga build/test-psp.com build/test-stdin.com build/test-catalog.com build/test-manifest.com
	sh tests/kick13.sh

verify-amiga-hunk: build/amiga/ALUDE
	@magic=$$(mktemp build/hunk.XXXXXX); trap 'rm -f "$$magic"' EXIT; \
	printf '\000\000\003\363' > "$$magic"; \
	dd if=build/amiga/ALUDE bs=4 count=1 2>/dev/null | cmp "$$magic" -

deploy: amiga verify-amiga-hunk
	mkdir -p amigahd
	cp build/amiga/ALUDE $(AMIGA_FIXTURES) amigahd/
	@printf 'Deployed Amiga Hunk and DOS fixtures to amigahd/:\n'; \
	printf '  %s\n' ALUDE $(FIXTURES:%=%.COM)

clean:
	rm -f build/alude build/test-memory build/test-memory-68k build/test-cpu build/test-cpu-68k \
		build/test-blocks build/test-blocks-68k build/test-com build/test-com-68k \
		build/test-alloc build/test-alloc-68k build/test-stdin-68k build/test-main.o build/test-ownership \
		build/test-ram build/test-ram-68k build/test-ram-config build/test-ram-config-68k \
		$(PROBES) $(HOST_FIXTURES) build/test-drive-search.com build/test-drive-search.inc build/test-version-run.com build/test-version-run.inc \
		build/amiga/ALUDE $(AMIGA_FIXTURES)

TEXT_TEST = tests/text.c src/text_display.c src/dos/video.c
build/test-text: $(TEXT_TEST) include/bios_video.h include/text_display.h include/cpu.h Makefile | build
	$(CC) -std=c99 $(WARN) -pedantic $(CFLAGS) -Iinclude $(TEXT_TEST) -o $@
build/test-text-68k: $(TEXT_TEST) include/bios_video.h include/text_display.h include/cpu.h Makefile | build
	$(AMIGA_CC) -std=gnu99 $(WARN) $(AMIGA_FLAGS) -Iinclude $(TEXT_TEST) -o $@

build/video_%.com: tests/dos/video_%.asm | build
	$(NASM) -f bin -o $@ $<

RENDER = src/render.c src/font.c
RENDER_H = include/render.h include/presentation.h include/text_display.h
build/test-render: tests/render.c $(RENDER) src/text_display.c $(RENDER_H) | build
	$(CC) -std=c99 $(WARN) -pedantic $(CFLAGS) -Iinclude tests/render.c $(RENDER) src/text_display.c -o $@
build/test-render-68k: tests/render.c $(RENDER) src/text_display.c $(RENDER_H) | build
	$(AMIGA_CC) -std=gnu99 $(WARN) $(AMIGA_FLAGS) -Iinclude tests/render.c $(RENDER) src/text_display.c -o $@

build/test-keyboard: tests/keyboard.c src/dos/keyboard.c include/keyboard.h include/cpu.h | build
	$(CC) -std=c99 $(WARN) -pedantic $(CFLAGS) -Iinclude tests/keyboard.c src/dos/keyboard.c -o $@
build/test-keyboard-68k: tests/keyboard.c src/dos/keyboard.c include/keyboard.h include/cpu.h | build
	$(AMIGA_CC) -std=gnu99 $(WARN) $(AMIGA_FLAGS) -Iinclude tests/keyboard.c src/dos/keyboard.c -o $@

build/drive_map.com build/drive_profile.com build/word_math.com build/keyboard_bytes.com build/document_stage.com build/document_dup.com build/document_check.com build/interactive_file.com build/keyboard_check.com build/interactive_screen.com: build/%.com: tests/dos/%.asm | build
	$(NASM) -f bin -o $@ $<

.PHONY: bench-text
build/bench-text: tests/bench_text.c $(RENDER) src/text_display.c $(CPU) $(HEADERS) $(RENDER_H) | build
	$(CC) -std=c99 $(WARN) -pedantic $(CFLAGS) -Iinclude tests/bench_text.c $(CPU) $(RENDER) src/text_display.c -o $@
bench-text: build/bench-text
	./build/bench-text
build/bench-text-68k: tests/bench_text.c $(RENDER) src/text_display.c $(CPU) $(HEADERS) $(RENDER_H) | build
	$(AMIGA_CC) -std=gnu99 $(WARN) $(AMIGA_FLAGS) -DALUDE_BENCH_68K -Iinclude tests/bench_text.c $(CPU) $(RENDER) src/text_display.c -o $@
