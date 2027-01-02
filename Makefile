# KERNUL — Pre-Alpha build
#
# Sources: kernel-internal structural and stub surfaces currently in scope
# through the completed roadmap phases implemented in the repository.
# See docs/ROADMAP.md.
#
# Architecture include path:
#   -Iarch/stub resolves <cpu_state.h> to arch/stub/cpu_state.h.
#   Replace with -Iarch/<target> when building for real hardware.
#   Source files never embed the literal target path.
#
# Test build: `make test` compiles and runs hosted test binaries where
# appropriate. Compile-contract checks are object-only and are not executed.
# The kernel object build uses -ffreestanding -nostdlib.

CC      = gcc
CFLAGS  = -std=c11 -Wall -Wextra -Wpedantic -Werror \
          -ffreestanding -nostdlib                   \
          -Iinclude                                  \
          -Iarch/stub                                \
          -DKERNUL_STUB_TARGET

TEST_CFLAGS = -std=c11 -Wall -Wextra -Werror \
              -Iinclude                        \
              -Iarch/stub                      \
              -DKERNUL_STUB_TARGET

# Real bootstrap executable: separate ELF tools/objects from the hosted stub target.
# Override KERNEL_CC/KERNEL_LD to select installed Clang/LLD versions.
KERNEL_CC ?= clang
KERNEL_LD ?= ld.lld
KERNEL_BUILD_DIR = build/kernel/x86_64
KERNEL_ELF = $(KERNEL_BUILD_DIR)/kernul.elf
KERNEL_LINKER_SCRIPT = arch/x86_64/kernel.ld
KERNEL_CFLAGS = --target=x86_64-unknown-none-elf \
                -std=c11 -Wall -Wextra -Wpedantic -Werror -O2 \
                -ffreestanding -fno-builtin -fno-stack-protector \
                -fno-pic -fno-pie -fno-unwind-tables \
                -fno-asynchronous-unwind-tables -mno-red-zone \
                -mgeneral-regs-only -mcmodel=kernel -Iinclude -Iarch/x86_64 \
                -Ithird_party/limine-protocol/include \
                -DKERNUL_X86_64_TARGET
KERNEL_LDFLAGS = -m elf_x86_64 -static --no-dynamic-linker \
                 --no-undefined --fatal-warnings -z max-page-size=0x1000
KERNEL_SRCS = arch/x86_64/kernel_paging.c arch/x86_64/kernel_hierarchy.c arch/x86_64/kernel_image.c arch/x86_64/page_table.c init/main.c init/boot.c mm/mm.c arch/x86_64/arch.c \
              arch/x86_64/boot.c arch/x86_64/boot_info.c arch/x86_64/boot_console.c
KERNEL_ASM_SRCS = arch/x86_64/entry.S
KERNEL_ASFLAGS = --target=x86_64-unknown-none-elf
KERNEL_OBJS = $(addprefix $(KERNEL_BUILD_DIR)/,$(KERNEL_SRCS:.c=.o) $(KERNEL_ASM_SRCS:.S=.o))

# Limine release binaries are fetched only when building the boot image.
LIMINE_VERSION = 12.9.3
LIMINE_SHA256 = 9f42fe9ea2e84d71056529969b1d5c24ba9a2287ffcc01bcce58b0ef8aa98b1d
LIMINE_ARCHIVE = build/deps/limine-$(LIMINE_VERSION)-binary.tar.gz
LIMINE_DIR = build/deps/limine-$(LIMINE_VERSION)
LIMINE_URL = https://github.com/limine-bootloader/limine/releases/download/v$(LIMINE_VERSION)/limine-binary.tar.gz
KERNEL_ISO = $(KERNEL_BUILD_DIR)/kernul.iso
KERNEL_ISO_ROOT = $(KERNEL_BUILD_DIR)/iso-root
XORRISO ?= xorriso
QEMU ?= qemu-system-x86_64
OVMF_CODE ?=
OVMF_VARS ?=

BOOTSTRAP_TEST_BIN = build/tests/test_kernel_bootstrap
BOOTSTRAP_TEST_SRCS = tests/test_kernel_bootstrap.c init/main.c init/boot.c
BOOTSTRAP_TEST_HEADERS = include/kernul/boot.h include/kernul/arch.h \
                         include/kernul/mm.h include/kernul/errors.h \
                         include/kernul/types.h include/kernul/compiler.h

BOOT_INFO_TEST_BIN = build/tests/test_x86_64_boot_info
BOOT_INFO_TEST_SRCS = tests/arch/x86_64/test_boot_info.c arch/x86_64/boot_info.c init/boot.c
BOOT_INFO_TEST_HEADERS = arch/x86_64/boot_info.h third_party/limine-protocol/include/limine.h \
                         include/kernul/boot.h include/kernul/mm.h include/kernul/errors.h \
                         include/kernul/types.h include/kernul/compiler.h

SRCS = arch/stub/arch.c              \
        core/assert.c                 \
        core/address_space.c          \
        core/controlling_terminal.c   \
        core/elf_loader.c             \
        core/fd_table.c               \
        core/init.c                   \
        core/interactive_scheduler_container.c \
        core/interactive_scheduler_state.c \
        core/interactive_admission.c  \
        core/interactive_activation.c \
        core/interactive_console.c    \
        core/interactive_dispatch.c   \
        core/interactive_selection.c  \
        core/interactive_selection_handoff_binding.c \
        core/interactive_execution_handoff.c \
        core/interactive_execution_transfer_operands_view.c \
        core/interactive_execution_transfer_initiation_gate.c \
        core/interactive_execution_outcome_record.c \
        core/interactive_execution_outcome_view.c \
        core/interactive_execution_outcome_aggregate.c \
        core/interactive_execution_failure_ack_gate.c \
        core/interactive_execution_failure_initiation_gate.c \
        core/interactive_execution_completion_ack_gate.c \
        core/interactive_execution_completion_initiation_gate.c \
        core/session_terminal_state.c \
        core/session_finalization.c \
        core/session_terminal_cause.c \
        core/session_ownership.c \
        core/session_reclamation.c \
        core/session_recovery_eligibility.c \
        core/session_recovery_eligibility_storage.c \
        core/session_recovery_authorization.c \
        core/session_recovery_authorization_storage.c \
        core/session_recovery_execution.c \
        core/session_recovery_execution_storage.c \
        core/session_recovery_outcome.c \
        core/session_recovery_outcome_storage.c \
        core/session_recovery_outcome_observe.c \
        core/session_retry_policy.c \
        core/session_retry_policy_storage.c \
        core/session_retry_authorization.c \
        core/session_retry_authorization_storage.c \
        core/session_retry_execution.c \
        core/session_retry_execution_result.c \
        core/session_retry_outcome.c \
        core/session_retry_outcome_observation.c \
        core/lifecycle_introspection.c \
        core/lifecycle_verification.c \
        core/lifecycle_provenance.c \
        core/lifecycle_assertion.c \
        core/lifecycle_freeze_enforcement.c \
        core/lifecycle_documentation.c \
        core/lifecycle_audit.c \
        core/lifecycle_export.c \
        core/lifecycle_extension.c \
        core/lifecycle_governance.c \
        core/lifecycle_governance_index.c \
        core/lifecycle_governance_provenance.c \
        core/lifecycle_governance_compatibility.c \
        core/lifecycle_governance_schema.c \
        core/lifecycle_governance_manifest.c \
        core/interactive_execution_target.c \
        core/interactive_execution.c  \
        core/interactive_switch_operands.c \
        core/interactive_runnable.c   \
        core/interactive_readiness.c  \
        core/pipe.c                   \
        core/process.c                \
        core/session.c                \
       core/signal.c                 \
       core/spinlock.c               \
       core/syscall_dispatch.c       \
       core/terminal.c               \
       core/vfs.c                    \
       init/boot.c                   \
       mm/mm.c                       \
       sched/idle.c                  \
       sched/sched.c

OBJS = $(SRCS:.c=.o)

GOVERNANCE_TEST_BIN = build/tests/test_governance_consistency
GOVERNANCE_TEST_SRCS = tests/governance/test_governance_consistency.c \
                       core/lifecycle_governance_index.c \
                       core/lifecycle_governance_provenance.c \
                       core/lifecycle_governance_compatibility.c \
                       core/lifecycle_governance_schema.c \
                       core/lifecycle_governance_manifest.c
GOVERNANCE_TEST_HEADERS = $(wildcard include/kernul/lifecycle*.h) \
                         include/kernul/types.h include/kernul/compiler.h

.PHONY: all kernel boot-image run test test-bootstrap test-boot-info test-governance clean test_sched_api.o test_cpu_state_api.o \
        test_init_contract_compile.o \
        test_interactive_scheduler_container_contract_compile.o \
        test_interactive_scheduler_state_contract_compile.o \
        test_interactive_admission_contract_compile.o \
        test_address_space_contract_compile.o \
        test_interactive_activation_contract_compile.o \
        test_interactive_console_contract_compile.o \
        test_interactive_dispatch_contract_compile.o \
        test_interactive_selection_contract_compile.o \
        test_interactive_selection_handoff_binding_contract_compile.o \
        test_interactive_execution_handoff_contract_compile.o \
        test_interactive_execution_transfer_operands_view_contract_compile.o \
        test_interactive_execution_transfer_initiation_gate_contract_compile.o \
        test_interactive_execution_outcome_record_contract_compile.o \
        test_interactive_execution_outcome_view_contract_compile.o \
        test_interactive_execution_outcome_aggregate_contract_compile.o \
        test_interactive_execution_failure_ack_gate_contract_compile.o \
        test_interactive_execution_failure_initiation_gate_contract_compile.o \
        test_interactive_execution_completion_ack_gate_contract_compile.o \
        test_interactive_execution_completion_initiation_gate_contract_compile.o \
        test_session_terminal_state_contract_compile.o \
        test_session_finalization_contract_compile.o \
        test_session_terminal_cause_contract_compile.o \
        test_session_ownership_contract_compile.o \
        test_session_reclamation_contract_compile.o \
        test_session_reclamation_include_ban.o \
        test_session_recovery_eligibility_contract_compile.o \
        test_session_recovery_eligibility_include_ban.o \
        test_session_recovery_authorization_contract_compile.o \
        test_session_recovery_authorization_include_ban.o \
        test_session_recovery_execution_contract_compile.o \
        test_session_recovery_execution_include_ban.o \
        test_session_recovery_execution_storage_include_ban.o \
        test_session_recovery_outcome_contract_compile.o \
        test_session_recovery_outcome_include_ban.o \
        test_session_recovery_outcome_storage_include_ban.o \
        test_session_recovery_outcome_observe_contract_compile.o \
        test_session_recovery_outcome_observe_include_ban.o \
        test_session_retry_policy_contract_compile.o \
        test_session_retry_policy_include_ban.o \
        test_session_retry_policy_storage_include_ban.o \
        test_session_retry_authorization_contract_compile.o \
        test_session_retry_authorization_include_ban.o \
        test_session_retry_authorization_storage_include_ban.o \
         test_session_retry_execution_contract_compile.o \
         test_session_retry_execution_include_ban.o \
         test_session_retry_execution_result_contract_compile.o \
         test_session_retry_execution_result_include_ban.o \
         test_session_retry_outcome_contract_compile.o \
         test_session_retry_outcome_include_ban.o \
         test_session_retry_outcome_observation_contract_compile.o \
         test_session_retry_outcome_observation_include_ban.o \
         test_lifecycle_introspection_contract_compile.o \
         test_lifecycle_introspection_include_ban.o \
         test_lifecycle_verification_contract_compile.o \
         test_lifecycle_verification_include_ban.o \
         test_lifecycle_provenance_contract_compile.o \
         test_lifecycle_provenance_include_ban.o \
         test_lifecycle_assertion_contract_compile.o \
         test_lifecycle_assertion_include_ban.o \
         test_lifecycle_freeze_enforcement_contract_compile.o \
         test_lifecycle_freeze_enforcement_include_ban.o \
         test_lifecycle_documentation_contract_compile.o \
         test_lifecycle_documentation_include_ban.o \
         test_lifecycle_audit_contract_compile.o \
         test_lifecycle_audit_include_ban.o \
         test_lifecycle_export_contract_compile.o \
         test_lifecycle_export_include_ban.o \
         test_lifecycle_extension_contract_compile.o \
         test_lifecycle_extension_include_ban.o \
         test_lifecycle_governance_contract_compile.o \
         test_lifecycle_governance_include_ban.o \
         test_lifecycle_governance_index_contract_compile.o \
         test_lifecycle_governance_index_include_ban.o \
         test_lifecycle_governance_provenance_contract_compile.o \
         test_lifecycle_governance_provenance_include_ban.o \
         test_lifecycle_governance_compatibility_contract_compile.o \
         test_lifecycle_governance_compatibility_include_ban.o \
         test_lifecycle_governance_schema_contract_compile.o \
         test_lifecycle_governance_schema_include_ban.o \
         test_lifecycle_governance_manifest_contract_compile.o \
         test_lifecycle_governance_manifest_include_ban.o \
         test_interactive_execution_target_contract_compile.o \
         test_interactive_execution_contract_compile.o \
        test_interactive_switch_operands_contract_compile.o \
        test_interactive_runnable_contract_compile.o \
        test_interactive_readiness_contract_compile.o \
        test_fd_table_contract_compile.o \
        test_signal_contract_compile.o \
        test_session_contract_compile.o \
        test_vfs_contract_compile.o \
        test_pipe_contract_compile.o \
        test_terminal_contract_compile.o \
        test_controlling_terminal_contract_compile.o \
        test_process_contract_compile.o \
        test_elf_loader_contract_compile.o \
        test_syscall_contract_compile.o

all: $(OBJS)
	@echo "KERNUL build: all objects compiled."

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

kernel: $(KERNEL_ELF)

# Check the real bootstrap sources without replacing normal C11 build products.
C_SAFETY_FLAGS = $(filter-out -std=%,$(KERNEL_CFLAGS)) -fsyntax-only \
                 -Werror=vla -Werror=alloca -Werror=conversion
.PHONY: check-c-safety
check-c-safety:
	$(KERNEL_CC) $(C_SAFETY_FLAGS) -std=c23 $(KERNEL_SRCS)
	$(KERNEL_CC) $(C_SAFETY_FLAGS) -std=c2y $(KERNEL_SRCS)

$(KERNEL_ELF): $(KERNEL_OBJS) $(KERNEL_LINKER_SCRIPT)
	$(KERNEL_LD) $(KERNEL_LDFLAGS) -T $(KERNEL_LINKER_SCRIPT) $(KERNEL_OBJS) -o $@

$(KERNEL_BUILD_DIR)/%.o: %.c Makefile
	@mkdir -p $(@D)
	$(KERNEL_CC) $(KERNEL_CFLAGS) -MMD -MP -c $< -o $@

$(KERNEL_BUILD_DIR)/%.o: %.S Makefile
	@mkdir -p $(@D)
	$(KERNEL_CC) $(KERNEL_ASFLAGS) -MMD -MP -c $< -o $@

# Build the wrapped probe and its debug symbols under a distinct object root.
.PHONY: pmm-acceptance-image test-pmm-halt
pmm-acceptance-image:
	$(MAKE) boot-image KERNEL_BUILD_DIR=build/pmm-acceptance \
	    KERNEL_SRCS="$(KERNEL_SRCS) tests/arch/x86_64/test_pmm_frames_guest.c" \
	    KERNEL_CFLAGS="$(KERNEL_CFLAGS) -g" \
	    KERNEL_LDFLAGS="$(KERNEL_LDFLAGS) --wrap=mm_phys_init --wrap=arch_kernel_paging_activate"

test-pmm-halt:
	@mkdir -p build/tests
	$(CC) $(TEST_CFLAGS) -DKERNUL_TEST_PMM_HALT tests/test_boot.c arch/stub/arch.c \
	    core/assert.c init/boot.c mm/mm.c -o build/tests/test_pmm_halt
	./build/tests/test_pmm_halt

boot-image: $(KERNEL_ISO)

run: $(KERNEL_ISO)
	@test -f "$(OVMF_CODE)" || { echo "Set OVMF_CODE to the UEFI code firmware file."; exit 1; }
	@test -f "$(OVMF_VARS)" || { echo "Set OVMF_VARS to its matching writable-variable template."; exit 1; }
	cp "$(OVMF_VARS)" $(KERNEL_BUILD_DIR)/uefi-vars.fd
	$(QEMU) -machine q35 -accel tcg -cpu qemu64 -m 256M -smp 1 -serial stdio \
	    -drive if=pflash,format=raw,readonly=on,file="$(OVMF_CODE)" \
	    -drive if=pflash,format=raw,file=$(KERNEL_BUILD_DIR)/uefi-vars.fd \
	    -cdrom $(KERNEL_ISO) -boot d -no-reboot -no-shutdown

$(KERNEL_ISO): $(KERNEL_ELF) arch/x86_64/limine.conf $(LIMINE_DIR)/.unpacked Makefile
	@mkdir -p $(KERNEL_ISO_ROOT)/boot/limine $(KERNEL_ISO_ROOT)/EFI/BOOT
	cp $(KERNEL_ELF) $(KERNEL_ISO_ROOT)/boot/kernul.elf
	cp arch/x86_64/limine.conf $(KERNEL_ISO_ROOT)/boot/limine/limine.conf
	cp $(LIMINE_DIR)/BOOTX64.EFI $(KERNEL_ISO_ROOT)/EFI/BOOT/BOOTX64.EFI
	cp $(LIMINE_DIR)/limine-uefi-cd.bin $(LIMINE_DIR)/LICENSE $(LIMINE_DIR)/3RDPARTY.md $(KERNEL_ISO_ROOT)/boot/limine/
	$(XORRISO) -as mkisofs -R -r -J -e boot/limine/limine-uefi-cd.bin \
	    -no-emul-boot -efi-boot-part --efi-boot-image --protective-msdos-label \
	    $(KERNEL_ISO_ROOT) -o $@

$(LIMINE_ARCHIVE):
	@mkdir -p $(@D)
	curl --fail --location --silent --show-error --max-time 60 --output $@.tmp $(LIMINE_URL)
	printf '%s  %s\n' '$(LIMINE_SHA256)' '$@.tmp' | shasum -a 256 -c -
	mv $@.tmp $@

$(LIMINE_DIR)/.unpacked: $(LIMINE_ARCHIVE)
	@mkdir -p $(@D)
	tar -xzf $< --strip-components=1 -C $(@D)
	touch $@

test-bootstrap: $(BOOTSTRAP_TEST_BIN)
	./$(BOOTSTRAP_TEST_BIN)
	@echo "test_kernel_bootstrap: passed."

$(BOOTSTRAP_TEST_BIN): $(BOOTSTRAP_TEST_SRCS) $(BOOTSTRAP_TEST_HEADERS) Makefile
	@mkdir -p $(@D)
	$(CC) $(TEST_CFLAGS) $(BOOTSTRAP_TEST_SRCS) -o $@

test-boot-info: $(BOOT_INFO_TEST_BIN)
	./$(BOOT_INFO_TEST_BIN)
	@echo "test_x86_64_boot_info: passed."

$(BOOT_INFO_TEST_BIN): $(BOOT_INFO_TEST_SRCS) $(BOOT_INFO_TEST_HEADERS) Makefile
	@mkdir -p $(@D)
	$(CC) $(TEST_CFLAGS) -Iarch/x86_64 -Ithird_party/limine-protocol/include $(BOOT_INFO_TEST_SRCS) -o $@

# Phase 46 consumes immutable metadata only; it has no session or scheduler linkage.
test-governance: $(GOVERNANCE_TEST_BIN)
	./$(GOVERNANCE_TEST_BIN)
	@echo "test_governance_consistency: passed."

$(GOVERNANCE_TEST_BIN): $(GOVERNANCE_TEST_SRCS) $(GOVERNANCE_TEST_HEADERS)
	@mkdir -p $(@D)
	$(CC) $(TEST_CFLAGS) $(GOVERNANCE_TEST_SRCS) -o $@

.PHONY: test-page-table
test-page-table:
	@mkdir -p build/tests
	$(CC) $(TEST_CFLAGS) -Iarch/x86_64 tests/arch/x86_64/test_page_table.c \
	    arch/x86_64/page_table.c -o build/tests/test_page_table
	./build/tests/test_page_table

.PHONY: test-kernel-image
test-kernel-image:
	@mkdir -p build/tests
	$(CC) $(TEST_CFLAGS) -Iarch/x86_64 tests/arch/x86_64/test_kernel_image.c \
	    arch/x86_64/kernel_image.c -o build/tests/test_kernel_image
	./build/tests/test_kernel_image

.PHONY: test-kernel-hierarchy
test-kernel-hierarchy:
	@mkdir -p build/tests
	$(CC) $(TEST_CFLAGS) -Iarch/x86_64 tests/arch/x86_64/test_kernel_hierarchy.c \
	    arch/x86_64/kernel_hierarchy.c arch/x86_64/page_table.c -o build/tests/test_kernel_hierarchy
	./build/tests/test_kernel_hierarchy

.PHONY: test-kernel-paging
test-kernel-paging:
	@mkdir -p build/tests
	$(CC) $(TEST_CFLAGS) -DKERNUL_TEST_PAGING -Iarch/x86_64 tests/arch/x86_64/test_kernel_paging.c \
	    arch/x86_64/kernel_paging.c arch/x86_64/kernel_hierarchy.c arch/x86_64/page_table.c \
	    -o build/tests/test_kernel_paging
	./build/tests/test_kernel_paging
	./build/tests/test_kernel_paging readback-failure

test: test-kernel-paging test-kernel-hierarchy test-kernel-image test-page-table test-bootstrap test-boot-info test-governance tests/test_boot tests/test_list tests/test_spinlock tests/test_thread \
      tests/test_runq tests/test_sched_api.o tests/test_sched \
       tests/test_cpu_state_api.o tests/test_idle \
       tests/init/test_init_contract_compile.o \
        tests/init/test_init_link \
           tests/console/test_interactive_scheduler_container_contract_compile.o \
           tests/console/test_interactive_scheduler_container_link \
           tests/address_space/test_address_space_contract_compile.o \
            tests/address_space/test_address_space_link \
            tests/console/test_interactive_scheduler_state_contract_compile.o \
           tests/console/test_interactive_scheduler_state_link \
           tests/console/test_interactive_admission_contract_compile.o \
           tests/console/test_interactive_admission_link \
           tests/console/test_interactive_activation_contract_compile.o \
            tests/console/test_interactive_activation_link \
             tests/console/test_interactive_console_contract_compile.o \
             tests/console/test_interactive_console_link \
               tests/console/test_interactive_dispatch_contract_compile.o \
               tests/console/test_interactive_dispatch_link \
                tests/console/test_interactive_selection_contract_compile.o \
                tests/console/test_interactive_selection_link \
                tests/console/test_interactive_selection_handoff_binding_contract_compile.o \
                 tests/console/test_interactive_selection_handoff_binding_link \
                 tests/console/test_interactive_execution_handoff_contract_compile.o \
                 tests/console/test_interactive_execution_handoff_link \
                 tests/console/test_interactive_execution_transfer_operands_view_contract_compile.o \
                 tests/console/test_interactive_execution_transfer_operands_view_link \
                   tests/console/test_interactive_execution_transfer_initiation_gate_contract_compile.o \
                   tests/console/test_interactive_execution_transfer_initiation_gate_link \
                    tests/console/test_interactive_execution_outcome_record_contract_compile.o \
                     tests/console/test_interactive_execution_outcome_record_link \
                     tests/console/test_interactive_execution_outcome_view_contract_compile.o \
                     tests/console/test_interactive_execution_outcome_view_link \
                      tests/console/test_interactive_execution_outcome_aggregate_contract_compile.o \
                      tests/console/test_interactive_execution_outcome_aggregate_link \
                       tests/console/test_interactive_execution_failure_ack_gate_contract_compile.o \
                       tests/console/test_interactive_execution_failure_ack_gate_link \
                       tests/console/test_interactive_execution_failure_initiation_gate_contract_compile.o \
                       tests/console/test_interactive_execution_failure_initiation_gate_link \
                       tests/console/test_interactive_execution_completion_ack_gate_contract_compile.o \
                       tests/console/test_interactive_execution_completion_ack_gate_link \
                        tests/console/test_interactive_execution_completion_initiation_gate_contract_compile.o \
                         tests/console/test_interactive_execution_completion_initiation_gate_link \
                         tests/console/test_session_terminal_state_contract_compile.o \
                         tests/console/test_session_terminal_state_link \
                         tests/console/test_session_finalization_contract_compile.o \
                         tests/console/test_session_finalization_link \
                         tests/console/test_session_terminal_cause_contract_compile.o \
                         tests/console/test_session_terminal_cause_link \
                          tests/console/test_session_ownership_contract_compile.o \
                          tests/console/test_session_ownership_link \
                          tests/console/test_session_reclamation_contract_compile.o \
                          tests/console/test_session_reclamation_include_ban.o \
                          tests/console/test_session_reclamation_link \
                           tests/console/test_session_recovery_eligibility_contract_compile.o \
                           tests/console/test_session_recovery_eligibility_include_ban.o \
                           tests/console/test_session_recovery_eligibility_link \
                           tests/console/test_session_recovery_authorization_contract_compile.o \
                           tests/console/test_session_recovery_authorization_include_ban.o \
                           tests/console/test_session_recovery_authorization_link \
                            tests/console/test_session_recovery_execution_contract_compile.o \
                            tests/console/test_session_recovery_execution_include_ban.o \
                            tests/console/test_session_recovery_execution_storage_include_ban.o \
                            tests/console/test_session_recovery_execution_link \
                             tests/console/test_session_recovery_outcome_contract_compile.o \
                             tests/console/test_session_recovery_outcome_include_ban.o \
                             tests/console/test_session_recovery_outcome_storage_include_ban.o \
                             tests/console/test_session_recovery_outcome_link \
                             tests/console/test_session_recovery_outcome_observe_contract_compile.o \
                             tests/console/test_session_recovery_outcome_observe_include_ban.o \
                             tests/console/test_session_recovery_outcome_observe_link \
                             tests/console/test_session_retry_policy_contract_compile.o \
                             tests/console/test_session_retry_policy_include_ban.o \
                             tests/console/test_session_retry_policy_storage_include_ban.o \
                             tests/console/test_session_retry_policy_link \
                             tests/console/test_session_retry_authorization_contract_compile.o \
                             tests/console/test_session_retry_authorization_include_ban.o \
                             tests/console/test_session_retry_authorization_storage_include_ban.o \
                              tests/console/test_session_retry_authorization_link \
                               tests/console/test_session_retry_execution_contract_compile.o \
                               tests/console/test_session_retry_execution_include_ban.o \
                               tests/console/test_session_retry_execution_link \
                               tests/console/test_session_retry_execution_result_contract_compile.o \
                               tests/console/test_session_retry_execution_result_include_ban.o \
                                tests/console/test_session_retry_execution_result_link \
                                tests/console/test_session_retry_outcome_contract_compile.o \
                                tests/console/test_session_retry_outcome_include_ban.o \
                                tests/console/test_session_retry_outcome_link \
                                 tests/console/test_session_retry_outcome_observation_contract_compile.o \
                                 tests/console/test_session_retry_outcome_observation_include_ban.o \
                                 tests/console/test_session_retry_outcome_observation_link \
                                 tests/console/test_lifecycle_introspection_contract_compile.o \
                                 tests/console/test_lifecycle_introspection_include_ban.o \
                                 tests/console/test_lifecycle_introspection_link \
                                 tests/console/test_lifecycle_verification_contract_compile.o \
                                 tests/console/test_lifecycle_verification_include_ban.o \
                                 tests/console/test_lifecycle_verification_link \
                                 tests/console/test_lifecycle_provenance_contract_compile.o \
                                 tests/console/test_lifecycle_provenance_include_ban.o \
                                  tests/console/test_lifecycle_provenance_link \
                                  tests/console/test_lifecycle_assertion_contract_compile.o \
                                  tests/console/test_lifecycle_assertion_include_ban.o \
                                  tests/console/test_lifecycle_assertion_link \
                                  tests/console/test_lifecycle_freeze_enforcement_contract_compile.o \
                                  tests/console/test_lifecycle_freeze_enforcement_include_ban.o \
                                  tests/console/test_lifecycle_freeze_enforcement_link \
                                   tests/console/test_lifecycle_documentation_contract_compile.o \
                                   tests/console/test_lifecycle_documentation_include_ban.o \
                                   tests/console/test_lifecycle_documentation_link \
                                   tests/console/test_lifecycle_audit_contract_compile.o \
                                   tests/console/test_lifecycle_audit_include_ban.o \
                                     tests/console/test_lifecycle_audit_link \
                                     tests/console/test_lifecycle_export_contract_compile.o \
                                     tests/console/test_lifecycle_export_include_ban.o \
                                    tests/console/test_lifecycle_export_link \
                                    tests/console/test_lifecycle_extension_contract_compile.o \
                                    tests/console/test_lifecycle_extension_include_ban.o \
                                    tests/console/test_lifecycle_extension_link \
                                    tests/console/test_lifecycle_governance_contract_compile.o \
                                    tests/console/test_lifecycle_governance_include_ban.o \
                                     tests/console/test_lifecycle_governance_link \
                                     tests/console/test_lifecycle_governance_index_contract_compile.o \
                                     tests/console/test_lifecycle_governance_index_include_ban.o \
                                     tests/console/test_lifecycle_governance_index_link \
                                     tests/console/test_lifecycle_governance_provenance_contract_compile.o \
                                     tests/console/test_lifecycle_governance_provenance_include_ban.o \
                                     tests/console/test_lifecycle_governance_provenance_link \
                                     tests/console/test_lifecycle_governance_compatibility_contract_compile.o \
                                     tests/console/test_lifecycle_governance_compatibility_include_ban.o \
                                      tests/console/test_lifecycle_governance_compatibility_link \
                                      tests/console/test_lifecycle_governance_schema_contract_compile.o \
                                      tests/console/test_lifecycle_governance_schema_include_ban.o \
                                      tests/console/test_lifecycle_governance_schema_link \
                                      tests/console/test_lifecycle_governance_manifest_contract_compile.o \
                                      tests/console/test_lifecycle_governance_manifest_include_ban.o \
                                      tests/console/test_lifecycle_governance_manifest_link \
                                      tests/console/test_interactive_execution_target_contract_compile.o \
                tests/console/test_interactive_execution_target_link \
              tests/console/test_interactive_execution_contract_compile.o \
             tests/console/test_interactive_execution_link \
             tests/console/test_interactive_switch_operands_contract_compile.o \
             tests/console/test_interactive_switch_operands_link \
             tests/console/test_interactive_runnable_contract_compile.o \
             tests/console/test_interactive_runnable_link \
             tests/console/test_interactive_readiness_contract_compile.o \
            tests/console/test_interactive_readiness_link \
         tests/fd/test_fd_table_contract_compile.o \
        tests/fd/test_fd_table_link \
       tests/signal/test_signal_contract_compile.o \
       tests/signal/test_signal_link \
	      tests/session/test_session_contract_compile.o \
	      tests/session/test_session_link \
	      tests/session/test_session_readiness_link \
	      tests/vfs/test_vfs_contract_compile.o \
      tests/vfs/test_vfs_link \
      tests/pipe/test_pipe_contract_compile.o \
      tests/pipe/test_pipe_link \
      tests/terminal/test_terminal_contract_compile.o \
      tests/terminal/test_terminal_link \
      tests/terminal/test_controlling_terminal_contract_compile.o \
      tests/terminal/test_controlling_terminal_link \
      tests/process/test_process_contract_compile.o \
      tests/process/test_process_link \
      tests/elf/test_elf_loader_contract_compile.o \
      tests/elf/test_elf_loader_link \
      tests/syscall/test_syscall_contract_compile.o \
      tests/syscall/test_sys_dispatch_link \
      tests/arch/x86_64/test_arch_syscall_enter_link \
      tests/arch/aarch64/test_arch_syscall_enter_link
	./tests/test_boot     && echo "test_boot:          passed." || { echo "test_boot:          FAILED."; exit 1; }
	./tests/test_list     && echo "test_list:          passed." || { echo "test_list:          FAILED."; exit 1; }
	./tests/test_spinlock && echo "test_spinlock:      passed." || { echo "test_spinlock:      FAILED."; exit 1; }
	./tests/test_thread   && echo "test_thread:        passed." || { echo "test_thread:        FAILED."; exit 1; }
	./tests/test_runq     && echo "test_runq:          passed." || { echo "test_runq:          FAILED."; exit 1; }
	@echo "test_sched_api:      compile-check passed."
	./tests/test_sched    && echo "test_sched:         passed." || { echo "test_sched:         FAILED."; exit 1; }
	@echo "test_cpu_state_api:  compile-check passed."
	./tests/test_idle     && echo "test_idle:          passed." || { echo "test_idle:          FAILED."; exit 1; }
	@echo "test_init_contract_compile: compile-check passed."
	./tests/init/test_init_link && echo "test_init_link:     passed." || { echo "test_init_link:     FAILED."; exit 1; }
	@echo "test_interactive_scheduler_container_contract_compile: compile-check passed."
	./tests/console/test_interactive_scheduler_container_link && echo "test_interactive_scheduler_container_link: passed." || { echo "test_interactive_scheduler_container_link: FAILED."; exit 1; }
	@echo "test_address_space_contract_compile: compile-check passed."
	./tests/address_space/test_address_space_link && echo "test_address_space_link: passed." || { echo "test_address_space_link: FAILED."; exit 1; }
	@echo "test_interactive_scheduler_state_contract_compile: compile-check passed."
	./tests/console/test_interactive_scheduler_state_link && echo "test_interactive_scheduler_state_link: passed." || { echo "test_interactive_scheduler_state_link: FAILED."; exit 1; }
	@echo "test_interactive_admission_contract_compile: compile-check passed."
	./tests/console/test_interactive_admission_link && echo "test_interactive_admission_link: passed." || { echo "test_interactive_admission_link: FAILED."; exit 1; }
	@echo "test_interactive_activation_contract_compile: compile-check passed."
	./tests/console/test_interactive_activation_link && echo "test_interactive_activation_link: passed." || { echo "test_interactive_activation_link: FAILED."; exit 1; }
	@echo "test_interactive_console_contract_compile: compile-check passed."
	./tests/console/test_interactive_console_link && echo "test_interactive_console_link: passed." || { echo "test_interactive_console_link: FAILED."; exit 1; }
	@echo "test_interactive_dispatch_contract_compile: compile-check passed."
	./tests/console/test_interactive_dispatch_link && echo "test_interactive_dispatch_link: passed." || { echo "test_interactive_dispatch_link: FAILED."; exit 1; }
	@echo "test_interactive_selection_contract_compile: compile-check passed."
	./tests/console/test_interactive_selection_link && echo "test_interactive_selection_link: passed." || { echo "test_interactive_selection_link: FAILED."; exit 1; }
	@echo "test_interactive_selection_handoff_binding_contract_compile: compile-check passed."
	./tests/console/test_interactive_selection_handoff_binding_link && echo "test_interactive_selection_handoff_binding_link: passed." || { echo "test_interactive_selection_handoff_binding_link: FAILED."; exit 1; }
	@echo "test_interactive_execution_handoff_contract_compile: compile-check passed."
	./tests/console/test_interactive_execution_handoff_link && echo "test_interactive_execution_handoff_link: passed." || { echo "test_interactive_execution_handoff_link: FAILED."; exit 1; }
	@echo "test_interactive_execution_transfer_operands_view_contract_compile: compile-check passed."
	./tests/console/test_interactive_execution_transfer_operands_view_link && echo "test_interactive_execution_transfer_operands_view_link: passed." || { echo "test_interactive_execution_transfer_operands_view_link: FAILED."; exit 1; }
	@echo "test_interactive_execution_transfer_initiation_gate_contract_compile: compile-check passed."
	./tests/console/test_interactive_execution_transfer_initiation_gate_link && echo "test_interactive_execution_transfer_initiation_gate_link: passed." || { echo "test_interactive_execution_transfer_initiation_gate_link: FAILED."; exit 1; }
	@echo "test_interactive_execution_outcome_record_contract_compile: compile-check passed."
	./tests/console/test_interactive_execution_outcome_record_link && echo "test_interactive_execution_outcome_record_link: passed." || { echo "test_interactive_execution_outcome_record_link: FAILED."; exit 1; }
	@echo "test_interactive_execution_outcome_view_contract_compile: compile-check passed."
	./tests/console/test_interactive_execution_outcome_view_link && echo "test_interactive_execution_outcome_view_link: passed." || { echo "test_interactive_execution_outcome_view_link: FAILED."; exit 1; }
	@echo "test_interactive_execution_outcome_aggregate_contract_compile: compile-check passed."
	./tests/console/test_interactive_execution_outcome_aggregate_link && echo "test_interactive_execution_outcome_aggregate_link: passed." || { echo "test_interactive_execution_outcome_aggregate_link: FAILED."; exit 1; }
	@echo "test_interactive_execution_failure_ack_gate_contract_compile: compile-check passed."
	./tests/console/test_interactive_execution_failure_ack_gate_link && echo "test_interactive_execution_failure_ack_gate_link: passed." || { echo "test_interactive_execution_failure_ack_gate_link: FAILED."; exit 1; }
	@echo "test_interactive_execution_failure_initiation_gate_contract_compile: compile-check passed."
	./tests/console/test_interactive_execution_failure_initiation_gate_link && echo "test_interactive_execution_failure_initiation_gate_link: passed." || { echo "test_interactive_execution_failure_initiation_gate_link: FAILED."; exit 1; }
	@echo "test_interactive_execution_completion_ack_gate_contract_compile: compile-check passed."
	./tests/console/test_interactive_execution_completion_ack_gate_link && echo "test_interactive_execution_completion_ack_gate_link: passed." || { echo "test_interactive_execution_completion_ack_gate_link: FAILED."; exit 1; }
	@echo "test_interactive_execution_completion_initiation_gate_contract_compile: compile-check passed."
	./tests/console/test_interactive_execution_completion_initiation_gate_link && echo "test_interactive_execution_completion_initiation_gate_link: passed." || { echo "test_interactive_execution_completion_initiation_gate_link: FAILED."; exit 1; }
	@echo "test_session_terminal_state_contract_compile: compile-check passed."
	./tests/console/test_session_terminal_state_link && echo "test_session_terminal_state_link: passed." || { echo "test_session_terminal_state_link: FAILED."; exit 1; }
	@echo "test_session_finalization_contract_compile: compile-check passed."
	./tests/console/test_session_finalization_link && echo "test_session_finalization_link: passed." || { echo "test_session_finalization_link: FAILED."; exit 1; }
	@echo "test_session_terminal_cause_contract_compile: compile-check passed."
	./tests/console/test_session_terminal_cause_link && echo "test_session_terminal_cause_link: passed." || { echo "test_session_terminal_cause_link: FAILED."; exit 1; }
	@echo "test_session_ownership_contract_compile: compile-check passed."
	./tests/console/test_session_ownership_link && echo "test_session_ownership_link: passed." || { echo "test_session_ownership_link: FAILED."; exit 1; }
	@echo "test_session_reclamation_contract_compile: compile-check passed."
	@echo "test_session_reclamation_include_ban: compile-check passed."
	./tests/console/test_session_reclamation_link && echo "test_session_reclamation_link: passed." || { echo "test_session_reclamation_link: FAILED."; exit 1; }
	@echo "test_session_recovery_eligibility_contract_compile: compile-check passed."
	@echo "test_session_recovery_eligibility_include_ban: compile-check passed."
	./tests/console/test_session_recovery_eligibility_link && echo "test_session_recovery_eligibility_link: passed." || { echo "test_session_recovery_eligibility_link: FAILED."; exit 1; }
	@echo "test_session_recovery_authorization_contract_compile: compile-check passed."
	@echo "test_session_recovery_authorization_include_ban: compile-check passed."
	./tests/console/test_session_recovery_authorization_link && echo "test_session_recovery_authorization_link: passed." || { echo "test_session_recovery_authorization_link: FAILED."; exit 1; }
	@echo "test_session_recovery_execution_contract_compile: compile-check passed."
	@echo "test_session_recovery_execution_include_ban: compile-check passed."
	@echo "test_session_recovery_execution_storage_include_ban: compile-check passed."
	./tests/console/test_session_recovery_execution_link && echo "test_session_recovery_execution_link: passed." || { echo "test_session_recovery_execution_link: FAILED."; exit 1; }
	@echo "test_session_recovery_outcome_contract_compile: compile-check passed."
	@echo "test_session_recovery_outcome_include_ban: compile-check passed."
	@echo "test_session_recovery_outcome_storage_include_ban: compile-check passed."
	./tests/console/test_session_recovery_outcome_link && echo "test_session_recovery_outcome_link: passed." || { echo "test_session_recovery_outcome_link: FAILED."; exit 1; }
	@echo "test_session_recovery_outcome_observe_contract_compile: compile-check passed."
	@echo "test_session_recovery_outcome_observe_include_ban: compile-check passed."
	./tests/console/test_session_recovery_outcome_observe_link && echo "test_session_recovery_outcome_observe_link: passed." || { echo "test_session_recovery_outcome_observe_link: FAILED."; exit 1; }
	@echo "test_session_retry_policy_contract_compile: compile-check passed."
	@echo "test_session_retry_policy_include_ban: compile-check passed."
	@echo "test_session_retry_policy_storage_include_ban: compile-check passed."
	./tests/console/test_session_retry_policy_link && echo "test_session_retry_policy_link: passed." || { echo "test_session_retry_policy_link: FAILED."; exit 1; }
	@echo "test_session_retry_authorization_contract_compile: compile-check passed."
	@echo "test_session_retry_authorization_include_ban: compile-check passed."
	@echo "test_session_retry_authorization_storage_include_ban: compile-check passed."
	./tests/console/test_session_retry_authorization_link && echo "test_session_retry_authorization_link: passed." || { echo "test_session_retry_authorization_link: FAILED."; exit 1; }
	@echo "test_session_retry_execution_contract_compile: compile-check passed."
	@echo "test_session_retry_execution_include_ban: compile-check passed."
	./tests/console/test_session_retry_execution_link && echo "test_session_retry_execution_link: passed." || { echo "test_session_retry_execution_link: FAILED."; exit 1; }
	@echo "test_session_retry_execution_result_contract_compile: compile-check passed."
	@echo "test_session_retry_execution_result_include_ban: compile-check passed."
	./tests/console/test_session_retry_execution_result_link && echo "test_session_retry_execution_result_link: passed." || { echo "test_session_retry_execution_result_link: FAILED."; exit 1; }
	@echo "test_session_retry_outcome_contract_compile: compile-check passed."
	@echo "test_session_retry_outcome_include_ban: compile-check passed."
	./tests/console/test_session_retry_outcome_link && echo "test_session_retry_outcome_link: passed." || { echo "test_session_retry_outcome_link: FAILED."; exit 1; }
	@echo "test_session_retry_outcome_observation_contract_compile: compile-check passed."
	@echo "test_session_retry_outcome_observation_include_ban: compile-check passed."
	./tests/console/test_session_retry_outcome_observation_link && echo "test_session_retry_outcome_observation_link: passed." || { echo "test_session_retry_outcome_observation_link: FAILED."; exit 1; }
	@echo "test_lifecycle_introspection_contract_compile: compile-check passed."
	@echo "test_lifecycle_introspection_include_ban: compile-check passed."
	./tests/console/test_lifecycle_introspection_link && echo "test_lifecycle_introspection_link: passed." || { echo "test_lifecycle_introspection_link: FAILED."; exit 1; }
	@echo "test_lifecycle_verification_contract_compile: compile-check passed."
	@echo "test_lifecycle_verification_include_ban: compile-check passed."
	./tests/console/test_lifecycle_verification_link && echo "test_lifecycle_verification_link: passed." || { echo "test_lifecycle_verification_link: FAILED."; exit 1; }
	@echo "test_lifecycle_provenance_contract_compile: compile-check passed."
	@echo "test_lifecycle_provenance_include_ban: compile-check passed."
	./tests/console/test_lifecycle_provenance_link && echo "test_lifecycle_provenance_link: passed." || { echo "test_lifecycle_provenance_link: FAILED."; exit 1; }
	@echo "test_lifecycle_assertion_contract_compile: compile-check passed."
	@echo "test_lifecycle_assertion_include_ban: compile-check passed."
	./tests/console/test_lifecycle_assertion_link && echo "test_lifecycle_assertion_link: passed." || { echo "test_lifecycle_assertion_link: FAILED."; exit 1; }
	@echo "test_lifecycle_freeze_enforcement_contract_compile: compile-check passed."
	@echo "test_lifecycle_freeze_enforcement_include_ban: compile-check passed."
	./tests/console/test_lifecycle_freeze_enforcement_link && echo "test_lifecycle_freeze_enforcement_link: passed." || { echo "test_lifecycle_freeze_enforcement_link: FAILED."; exit 1; }
	@echo "test_lifecycle_documentation_contract_compile: compile-check passed."
	@echo "test_lifecycle_documentation_include_ban: compile-check passed."
	./tests/console/test_lifecycle_documentation_link && echo "test_lifecycle_documentation_link: passed." || { echo "test_lifecycle_documentation_link: FAILED."; exit 1; }
	@echo "test_lifecycle_audit_contract_compile: compile-check passed."
	@echo "test_lifecycle_audit_include_ban: compile-check passed."
	./tests/console/test_lifecycle_audit_link && echo "test_lifecycle_audit_link: passed." || { echo "test_lifecycle_audit_link: FAILED."; exit 1; }
	@echo "test_lifecycle_export_contract_compile: compile-check passed."
	@echo "test_lifecycle_export_include_ban: compile-check passed."
	./tests/console/test_lifecycle_export_link && echo "test_lifecycle_export_link: passed." || { echo "test_lifecycle_export_link: FAILED."; exit 1; }
	@echo "test_lifecycle_extension_contract_compile: compile-check passed."
	@echo "test_lifecycle_extension_include_ban: compile-check passed."
	./tests/console/test_lifecycle_extension_link && echo "test_lifecycle_extension_link: passed." || { echo "test_lifecycle_extension_link: FAILED."; exit 1; }
	@echo "test_lifecycle_governance_contract_compile: compile-check passed."
	@echo "test_lifecycle_governance_include_ban: compile-check passed."
	./tests/console/test_lifecycle_governance_link && echo "test_lifecycle_governance_link: passed." || { echo "test_lifecycle_governance_link: FAILED."; exit 1; }
	@echo "test_lifecycle_governance_index_contract_compile: compile-check passed."
	@echo "test_lifecycle_governance_index_include_ban: compile-check passed."
	./tests/console/test_lifecycle_governance_index_link && echo "test_lifecycle_governance_index_link: passed." || { echo "test_lifecycle_governance_index_link: FAILED."; exit 1; }
	@echo "test_lifecycle_governance_provenance_contract_compile: compile-check passed."
	@echo "test_lifecycle_governance_provenance_include_ban: compile-check passed."
	./tests/console/test_lifecycle_governance_provenance_link && echo "test_lifecycle_governance_provenance_link: passed." || { echo "test_lifecycle_governance_provenance_link: FAILED."; exit 1; }
	@echo "test_lifecycle_governance_compatibility_contract_compile: compile-check passed."
	@echo "test_lifecycle_governance_compatibility_include_ban: compile-check passed."
	./tests/console/test_lifecycle_governance_compatibility_link && echo "test_lifecycle_governance_compatibility_link: passed." || { echo "test_lifecycle_governance_compatibility_link: FAILED."; exit 1; }
	@echo "test_lifecycle_governance_schema_contract_compile: compile-check passed."
	@echo "test_lifecycle_governance_schema_include_ban: compile-check passed."
	./tests/console/test_lifecycle_governance_schema_link && echo "test_lifecycle_governance_schema_link: passed." || { echo "test_lifecycle_governance_schema_link: FAILED."; exit 1; }
	@echo "test_lifecycle_governance_manifest_contract_compile: compile-check passed."
	@echo "test_lifecycle_governance_manifest_include_ban: compile-check passed."
	./tests/console/test_lifecycle_governance_manifest_link && echo "test_lifecycle_governance_manifest_link: passed." || { echo "test_lifecycle_governance_manifest_link: FAILED."; exit 1; }
	@echo "test_session_contract_compile: compile-check passed."
	./tests/session/test_session_link && echo "test_session_link:  passed." || { echo "test_session_link:  FAILED."; exit 1; }
	./tests/session/test_session_readiness_link && echo "test_session_readiness_link: passed." || { echo "test_session_readiness_link: FAILED."; exit 1; }
	@echo "test_interactive_execution_target_contract_compile: compile-check passed."
	./tests/console/test_interactive_execution_target_link && echo "test_interactive_execution_target_link: passed." || { echo "test_interactive_execution_target_link: FAILED."; exit 1; }
	@echo "test_interactive_execution_contract_compile: compile-check passed."
	./tests/console/test_interactive_execution_link && echo "test_interactive_execution_link: passed." || { echo "test_interactive_execution_link: FAILED."; exit 1; }
	@echo "test_interactive_switch_operands_contract_compile: compile-check passed."
	./tests/console/test_interactive_switch_operands_link && echo "test_interactive_switch_operands_link: passed." || { echo "test_interactive_switch_operands_link: FAILED."; exit 1; }
	@echo "test_interactive_runnable_contract_compile: compile-check passed."
	./tests/console/test_interactive_runnable_link && echo "test_interactive_runnable_link: passed." || { echo "test_interactive_runnable_link: FAILED."; exit 1; }
	@echo "test_interactive_readiness_contract_compile: compile-check passed."
	./tests/console/test_interactive_readiness_link && echo "test_interactive_readiness_link: passed." || { echo "test_interactive_readiness_link: FAILED."; exit 1; }
	@echo "test_fd_table_contract_compile: compile-check passed."
	./tests/fd/test_fd_table_link && echo "test_fd_table_link: passed." || { echo "test_fd_table_link: FAILED."; exit 1; }
	@echo "test_signal_contract_compile: compile-check passed."
	./tests/signal/test_signal_link && echo "test_signal_link:   passed." || { echo "test_signal_link:   FAILED."; exit 1; }
	@echo "test_session_contract_compile: compile-check passed."
	./tests/session/test_session_link && echo "test_session_link:  passed." || { echo "test_session_link:  FAILED."; exit 1; }
	@echo "test_vfs_contract_compile: compile-check passed."
	./tests/vfs/test_vfs_link && echo "test_vfs_link:      passed." || { echo "test_vfs_link:      FAILED."; exit 1; }
	@echo "test_pipe_contract_compile: compile-check passed."
	./tests/pipe/test_pipe_link && echo "test_pipe_link:     passed." || { echo "test_pipe_link:     FAILED."; exit 1; }
	@echo "test_terminal_contract_compile: compile-check passed."
	./tests/terminal/test_terminal_link && echo "test_terminal_link: passed." || { echo "test_terminal_link: FAILED."; exit 1; }
	@echo "test_controlling_terminal_contract_compile: compile-check passed."
	./tests/terminal/test_controlling_terminal_link && echo "test_controlling_terminal_link: passed." || { echo "test_controlling_terminal_link: FAILED."; exit 1; }
	@echo "test_process_contract_compile: compile-check passed."
	./tests/process/test_process_link && echo "test_process_link:  passed." || { echo "test_process_link:  FAILED."; exit 1; }
	@echo "test_elf_loader_contract_compile: compile-check passed."
	./tests/elf/test_elf_loader_link && echo "test_elf_loader_link: passed." || { echo "test_elf_loader_link: FAILED."; exit 1; }
	@echo "test_syscall_contract_compile: compile-check passed."
	./tests/syscall/test_sys_dispatch_link && echo "test_sys_dispatch_link: passed." || { echo "test_sys_dispatch_link: FAILED."; exit 1; }
	./tests/arch/x86_64/test_arch_syscall_enter_link && echo "test_arch_syscall_enter_link(x86_64): passed." || { echo "test_arch_syscall_enter_link(x86_64): FAILED."; exit 1; }
	./tests/arch/aarch64/test_arch_syscall_enter_link && echo "test_arch_syscall_enter_link(aarch64): passed." || { echo "test_arch_syscall_enter_link(aarch64): FAILED."; exit 1; }

tests/test_boot: tests/test_boot.c arch/stub/arch.c core/assert.c init/boot.c mm/mm.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/test_list: tests/test_list.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/test_spinlock: tests/test_spinlock.c core/spinlock.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/test_thread: tests/test_thread.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/test_runq: tests/test_runq.c core/spinlock.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/test_sched_api.o: tests/test_sched_api.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/test_sched: tests/test_sched.c sched/sched.c core/spinlock.c core/assert.c arch/stub/arch.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/test_cpu_state_api.o: tests/test_cpu_state_api.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/test_idle: tests/test_idle.c sched/idle.c sched/sched.c core/spinlock.c core/assert.c arch/stub/arch.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/init/test_init_contract_compile.o: tests/init/test_init_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/init/test_init_link: tests/init/test_init_link.c core/init.c \
                           core/process.c core/address_space.c \
                           core/elf_loader.c core/assert.c arch/stub/arch.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/address_space/test_address_space_contract_compile.o: tests/address_space/test_address_space_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/address_space/test_address_space_link: tests/address_space/test_address_space_link.c core/address_space.c core/assert.c arch/stub/arch.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_activation_contract_compile.o: tests/console/test_interactive_activation_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_scheduler_container_contract_compile.o: tests/console/test_interactive_scheduler_container_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_scheduler_container_link: tests/console/test_interactive_scheduler_container_link.c core/interactive_scheduler_container.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_scheduler_state_contract_compile.o: tests/console/test_interactive_scheduler_state_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_scheduler_state_link: tests/console/test_interactive_scheduler_state_link.c core/interactive_scheduler_state.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_admission_contract_compile.o: tests/console/test_interactive_admission_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_admission_link: tests/console/test_interactive_admission_link.c core/interactive_admission.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_activation_link: tests/console/test_interactive_activation_link.c core/interactive_activation.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_console_contract_compile.o: tests/console/test_interactive_console_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_console_link: tests/console/test_interactive_console_link.c core/interactive_console.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_dispatch_contract_compile.o: tests/console/test_interactive_dispatch_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_dispatch_link: tests/console/test_interactive_dispatch_link.c core/interactive_dispatch.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_selection_contract_compile.o: tests/console/test_interactive_selection_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_selection_link: tests/console/test_interactive_selection_link.c \
                                               core/interactive_selection.c \
                                               core/interactive_scheduler_state.c \
                                               core/interactive_scheduler_container.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_selection_handoff_binding_contract_compile.o: tests/console/test_interactive_selection_handoff_binding_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_selection_handoff_binding_link: tests/console/test_interactive_selection_handoff_binding_link.c \
                                                               core/interactive_selection_handoff_binding.c \
                                                               core/interactive_selection.c \
                                                               core/interactive_execution_handoff.c \
                                                               core/interactive_scheduler_state.c \
                                                               core/interactive_scheduler_container.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_execution_handoff_contract_compile.o: tests/console/test_interactive_execution_handoff_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_execution_handoff_link: tests/console/test_interactive_execution_handoff_link.c core/interactive_execution_handoff.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_execution_transfer_operands_view_contract_compile.o: tests/console/test_interactive_execution_transfer_operands_view_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_execution_transfer_operands_view_link: tests/console/test_interactive_execution_transfer_operands_view_link.c \
                                                                       core/interactive_execution_transfer_operands_view.c \
                                                                       core/interactive_execution_handoff.c \
                                                                       core/session.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_execution_transfer_initiation_gate_contract_compile.o: tests/console/test_interactive_execution_transfer_initiation_gate_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_execution_transfer_initiation_gate_link: tests/console/test_interactive_execution_transfer_initiation_gate_link.c \
                                                                           core/interactive_execution_transfer_initiation_gate.c \
                                                                           core/interactive_execution_failure_initiation_gate.c \
                                                                           core/interactive_execution_failure_ack_gate.c \
                                                                           core/interactive_execution_transfer_operands_view.c \
                                                                           core/interactive_execution_handoff.c \
                                                                           core/interactive_execution_outcome_view.c \
                                                                           core/interactive_execution.c \
                                                                           core/session.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_execution_outcome_record_contract_compile.o: tests/console/test_interactive_execution_outcome_record_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_execution_outcome_record_link: tests/console/test_interactive_execution_outcome_record_link.c \
                                                               core/interactive_execution_outcome_record.c \
                                                               core/interactive_execution.c \
                                                               core/session.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_execution_outcome_view_contract_compile.o: tests/console/test_interactive_execution_outcome_view_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_execution_outcome_view_link: tests/console/test_interactive_execution_outcome_view_link.c \
                                                              core/interactive_execution_outcome_view.c \
                                                              core/session.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_execution_outcome_aggregate_contract_compile.o: tests/console/test_interactive_execution_outcome_aggregate_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_execution_outcome_aggregate_link: tests/console/test_interactive_execution_outcome_aggregate_link.c \
                                                                  core/interactive_execution_outcome_aggregate.c \
                                                                  core/interactive_execution_outcome_view.c \
                                                                  core/session.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_execution_failure_ack_gate_contract_compile.o: tests/console/test_interactive_execution_failure_ack_gate_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_execution_failure_ack_gate_link: tests/console/test_interactive_execution_failure_ack_gate_link.c \
                                                                 core/interactive_execution_failure_ack_gate.c \
                                                                 core/interactive_execution_outcome_view.c \
                                                                 core/session.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_execution_failure_initiation_gate_contract_compile.o: tests/console/test_interactive_execution_failure_initiation_gate_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_execution_failure_initiation_gate_link: tests/console/test_interactive_execution_failure_initiation_gate_link.c \
                                                                        core/interactive_execution_failure_initiation_gate.c \
                                                                        core/interactive_execution_failure_ack_gate.c \
                                                                        core/interactive_execution_transfer_initiation_gate.c \
                                                                        core/interactive_execution_transfer_operands_view.c \
                                                                        core/interactive_execution_handoff.c \
                                                                        core/interactive_execution.c \
                                                                        core/interactive_execution_outcome_view.c \
                                                                        core/session.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_execution_completion_ack_gate_contract_compile.o: tests/console/test_interactive_execution_completion_ack_gate_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_execution_completion_ack_gate_link: tests/console/test_interactive_execution_completion_ack_gate_link.c \
                                                                    core/interactive_execution_completion_ack_gate.c \
                                                                    core/interactive_execution_outcome_view.c \
                                                                    core/session.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_execution_completion_initiation_gate_contract_compile.o: tests/console/test_interactive_execution_completion_initiation_gate_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_execution_completion_initiation_gate_link: tests/console/test_interactive_execution_completion_initiation_gate_link.c \
                                                                           core/interactive_execution_completion_initiation_gate.c \
                                                                           core/interactive_execution_completion_ack_gate.c \
                                                                           core/interactive_execution_transfer_initiation_gate.c \
                                                                           core/interactive_execution_failure_initiation_gate.c \
                                                                           core/interactive_execution_failure_ack_gate.c \
                                                                           core/interactive_execution_transfer_operands_view.c \
                                                                           core/interactive_execution_handoff.c \
                                                                           core/interactive_execution_outcome_view.c \
                                                                           core/interactive_execution.c \
                                                                           core/session.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_session_terminal_state_contract_compile.o: tests/console/test_session_terminal_state_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_terminal_state_link: tests/console/test_session_terminal_state_link.c \
                                                   core/session_terminal_state.c \
                                                   core/interactive_execution_failure_initiation_gate.c \
                                                   core/interactive_execution_failure_ack_gate.c \
                                                   core/interactive_execution_outcome_view.c \
                                                   core/session.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_session_finalization_contract_compile.o: tests/console/test_session_finalization_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_finalization_link: tests/console/test_session_finalization_link.c \
                                              core/session_finalization.c \
                                              core/session_terminal_state.c \
                                              core/interactive_execution_failure_initiation_gate.c \
                                              core/interactive_execution_failure_ack_gate.c \
                                              core/interactive_execution_outcome_view.c \
                                              core/session.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_session_terminal_cause_contract_compile.o: tests/console/test_session_terminal_cause_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_terminal_cause_link: tests/console/test_session_terminal_cause_link.c \
                                                 core/session_terminal_cause.c \
                                                 core/session_terminal_state.c \
                                                 core/interactive_execution_failure_initiation_gate.c \
                                                 core/interactive_execution_failure_ack_gate.c \
                                                 core/interactive_execution_completion_ack_gate.c \
                                                 core/interactive_execution_outcome_view.c \
                                                 core/session.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_session_ownership_contract_compile.o: tests/console/test_session_ownership_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_ownership_link: tests/console/test_session_ownership_link.c \
                                           core/session_ownership.c \
                                           core/session.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_session_reclamation_contract_compile.o: tests/console/test_session_reclamation_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_reclamation_include_ban.o: tests/console/test_session_reclamation_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_reclamation_link: tests/console/test_session_reclamation_link.c \
                                              core/session_reclamation.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_session_recovery_eligibility_contract_compile.o: tests/console/test_session_recovery_eligibility_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_recovery_eligibility_include_ban.o: tests/console/test_session_recovery_eligibility_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_recovery_eligibility_link: tests/console/test_session_recovery_eligibility_link.c \
                                                       core/session_recovery_eligibility.c \
                                                       core/session_recovery_eligibility_storage.c \
                                                       core/session.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_session_recovery_authorization_contract_compile.o: tests/console/test_session_recovery_authorization_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_recovery_authorization_include_ban.o: tests/console/test_session_recovery_authorization_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_recovery_authorization_link: tests/console/test_session_recovery_authorization_link.c \
                                                         core/session_recovery_authorization.c \
                                                         core/session_recovery_authorization_storage.c \
                                                         core/session.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_session_recovery_execution_contract_compile.o: tests/console/test_session_recovery_execution_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_recovery_execution_include_ban.o: tests/console/test_session_recovery_execution_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_recovery_execution_storage_include_ban.o: tests/console/test_session_recovery_execution_storage_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_recovery_execution_link: tests/console/test_session_recovery_execution_link.c \
                                                    core/session_recovery_execution.c \
                                                    core/session_recovery_execution_storage.c \
                                                    core/session.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_session_recovery_outcome_contract_compile.o: tests/console/test_session_recovery_outcome_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_recovery_outcome_include_ban.o: tests/console/test_session_recovery_outcome_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_recovery_outcome_storage_include_ban.o: tests/console/test_session_recovery_outcome_storage_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_recovery_outcome_link: tests/console/test_session_recovery_outcome_link.c \
                                                   core/session_recovery_outcome.c \
                                                   core/session_recovery_outcome_storage.c \
                                                   core/session_recovery_execution_storage.c \
                                                   core/session.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_session_recovery_outcome_observe_contract_compile.o: tests/console/test_session_recovery_outcome_observe_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_recovery_outcome_observe_include_ban.o: tests/console/test_session_recovery_outcome_observe_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_recovery_outcome_observe_link: tests/console/test_session_recovery_outcome_observe_link.c \
                                                           core/session_recovery_outcome_observe.c \
                                                           core/session_recovery_outcome_storage.c \
                                                           core/session_recovery_execution_storage.c \
                                                           core/session.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_session_retry_policy_contract_compile.o: tests/console/test_session_retry_policy_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_retry_policy_include_ban.o: tests/console/test_session_retry_policy_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_retry_policy_storage_include_ban.o: tests/console/test_session_retry_policy_storage_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_retry_policy_link: tests/console/test_session_retry_policy_link.c \
                                              core/session_retry_policy.c \
                                              core/session_retry_policy_storage.c \
                                              core/session.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_session_retry_authorization_contract_compile.o: tests/console/test_session_retry_authorization_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_retry_authorization_include_ban.o: tests/console/test_session_retry_authorization_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_retry_authorization_storage_include_ban.o: tests/console/test_session_retry_authorization_storage_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_retry_authorization_link: tests/console/test_session_retry_authorization_link.c \
                                                      core/session_retry_authorization.c \
                                                      core/session_retry_authorization_storage.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_session_retry_execution_contract_compile.o: tests/console/test_session_retry_execution_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_retry_execution_include_ban.o: tests/console/test_session_retry_execution_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_retry_execution_link: tests/console/test_session_retry_execution_link.c \
                                                 core/session_retry_execution.c \
                                                 core/session_retry_authorization_storage.c \
                                                 core/session_retry_execution_result.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_session_retry_execution_result_contract_compile.o: tests/console/test_session_retry_execution_result_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_retry_execution_result_include_ban.o: tests/console/test_session_retry_execution_result_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_retry_execution_result_link: tests/console/test_session_retry_execution_result_link.c \
                                                        core/session_retry_execution_result.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_session_retry_outcome_contract_compile.o: tests/console/test_session_retry_outcome_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_retry_outcome_include_ban.o: tests/console/test_session_retry_outcome_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_retry_outcome_link: tests/console/test_session_retry_outcome_link.c \
                                                core/session_retry_outcome.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_session_retry_outcome_observation_contract_compile.o: tests/console/test_session_retry_outcome_observation_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_retry_outcome_observation_include_ban.o: tests/console/test_session_retry_outcome_observation_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_session_retry_outcome_observation_link: tests/console/test_session_retry_outcome_observation_link.c \
                                                            core/session_retry_outcome_observation.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_lifecycle_introspection_contract_compile.o: tests/console/test_lifecycle_introspection_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_introspection_include_ban.o: tests/console/test_lifecycle_introspection_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_introspection_link: tests/console/test_lifecycle_introspection_link.c \
                                                 core/lifecycle_introspection.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_lifecycle_verification_contract_compile.o: tests/console/test_lifecycle_verification_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_verification_include_ban.o: tests/console/test_lifecycle_verification_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_verification_link: tests/console/test_lifecycle_verification_link.c \
                                                core/lifecycle_verification.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_lifecycle_provenance_contract_compile.o: tests/console/test_lifecycle_provenance_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_provenance_include_ban.o: tests/console/test_lifecycle_provenance_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_provenance_link: tests/console/test_lifecycle_provenance_link.c \
                                              core/lifecycle_provenance.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_lifecycle_assertion_contract_compile.o: tests/console/test_lifecycle_assertion_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_assertion_include_ban.o: tests/console/test_lifecycle_assertion_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_assertion_link: tests/console/test_lifecycle_assertion_link.c \
                                              core/lifecycle_assertion.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_lifecycle_freeze_enforcement_contract_compile.o: tests/console/test_lifecycle_freeze_enforcement_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_freeze_enforcement_include_ban.o: tests/console/test_lifecycle_freeze_enforcement_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_freeze_enforcement_link: tests/console/test_lifecycle_freeze_enforcement_link.c \
                                                       core/lifecycle_freeze_enforcement.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_lifecycle_documentation_contract_compile.o: tests/console/test_lifecycle_documentation_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_documentation_include_ban.o: tests/console/test_lifecycle_documentation_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_documentation_link: tests/console/test_lifecycle_documentation_link.c \
                                                  core/lifecycle_documentation.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_lifecycle_audit_contract_compile.o: tests/console/test_lifecycle_audit_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_audit_include_ban.o: tests/console/test_lifecycle_audit_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_audit_link: tests/console/test_lifecycle_audit_link.c \
                                          core/lifecycle_audit.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_lifecycle_export_contract_compile.o: tests/console/test_lifecycle_export_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_export_include_ban.o: tests/console/test_lifecycle_export_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_export_link: tests/console/test_lifecycle_export_link.c \
                                           core/lifecycle_export.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_lifecycle_extension_contract_compile.o: tests/console/test_lifecycle_extension_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_extension_include_ban.o: tests/console/test_lifecycle_extension_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_extension_link: tests/console/test_lifecycle_extension_link.c \
                                              core/lifecycle_extension.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_lifecycle_governance_contract_compile.o: tests/console/test_lifecycle_governance_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_governance_include_ban.o: tests/console/test_lifecycle_governance_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_governance_link: tests/console/test_lifecycle_governance_link.c \
                                               core/lifecycle_governance.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_lifecycle_governance_index_contract_compile.o: tests/console/test_lifecycle_governance_index_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_governance_index_include_ban.o: tests/console/test_lifecycle_governance_index_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_governance_index_link: tests/console/test_lifecycle_governance_index_link.c \
                                                     core/lifecycle_governance_index.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_lifecycle_governance_provenance_contract_compile.o: tests/console/test_lifecycle_governance_provenance_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_governance_provenance_include_ban.o: tests/console/test_lifecycle_governance_provenance_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_governance_provenance_link: tests/console/test_lifecycle_governance_provenance_link.c \
                                                          core/lifecycle_governance_provenance.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_lifecycle_governance_compatibility_contract_compile.o: tests/console/test_lifecycle_governance_compatibility_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_governance_compatibility_include_ban.o: tests/console/test_lifecycle_governance_compatibility_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_governance_compatibility_link: tests/console/test_lifecycle_governance_compatibility_link.c \
                                                            core/lifecycle_governance_compatibility.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_lifecycle_governance_schema_contract_compile.o: tests/console/test_lifecycle_governance_schema_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_governance_schema_include_ban.o: tests/console/test_lifecycle_governance_schema_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_governance_schema_link: tests/console/test_lifecycle_governance_schema_link.c \
                                                      core/lifecycle_governance_schema.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_lifecycle_governance_manifest_contract_compile.o: tests/console/test_lifecycle_governance_manifest_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_governance_manifest_include_ban.o: tests/console/test_lifecycle_governance_manifest_include_ban.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_lifecycle_governance_manifest_link: tests/console/test_lifecycle_governance_manifest_link.c \
                                                        core/lifecycle_governance_manifest.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_execution_target_contract_compile.o: tests/console/test_interactive_execution_target_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_execution_target_link: tests/console/test_interactive_execution_target_link.c core/interactive_execution_target.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_execution_contract_compile.o: tests/console/test_interactive_execution_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_execution_link: tests/console/test_interactive_execution_link.c core/interactive_execution.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_switch_operands_contract_compile.o: tests/console/test_interactive_switch_operands_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_switch_operands_link: tests/console/test_interactive_switch_operands_link.c core/interactive_switch_operands.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_runnable_contract_compile.o: tests/console/test_interactive_runnable_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_runnable_link: tests/console/test_interactive_runnable_link.c core/interactive_runnable.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/console/test_interactive_readiness_contract_compile.o: tests/console/test_interactive_readiness_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/console/test_interactive_readiness_link: tests/console/test_interactive_readiness_link.c core/interactive_readiness.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/fd/test_fd_table_contract_compile.o: tests/fd/test_fd_table_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/fd/test_fd_table_link: tests/fd/test_fd_table_link.c core/fd_table.c core/assert.c arch/stub/arch.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/signal/test_signal_contract_compile.o: tests/signal/test_signal_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/signal/test_signal_link: tests/signal/test_signal_link.c core/signal.c core/assert.c arch/stub/arch.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/session/test_session_contract_compile.o: tests/session/test_session_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/session/test_session_link: tests/session/test_session_link.c core/session.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/session/test_session_readiness_link: tests/session/test_session_readiness_link.c core/session.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/vfs/test_vfs_contract_compile.o: tests/vfs/test_vfs_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/vfs/test_vfs_link: tests/vfs/test_vfs_link.c core/vfs.c core/assert.c arch/stub/arch.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/pipe/test_pipe_contract_compile.o: tests/pipe/test_pipe_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/pipe/test_pipe_link: tests/pipe/test_pipe_link.c core/pipe.c core/assert.c arch/stub/arch.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/terminal/test_terminal_contract_compile.o: tests/terminal/test_terminal_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/terminal/test_terminal_link: tests/terminal/test_terminal_link.c core/terminal.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/terminal/test_controlling_terminal_contract_compile.o: tests/terminal/test_controlling_terminal_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/terminal/test_controlling_terminal_link: tests/terminal/test_controlling_terminal_link.c core/controlling_terminal.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/process/test_process_contract_compile.o: tests/process/test_process_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/process/test_process_link: tests/process/test_process_link.c core/process.c core/assert.c arch/stub/arch.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/elf/test_elf_loader_contract_compile.o: tests/elf/test_elf_loader_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/elf/test_elf_loader_link: tests/elf/test_elf_loader_link.c core/elf_loader.c core/assert.c arch/stub/arch.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/syscall/test_syscall_contract_compile.o: tests/syscall/test_syscall_contract_compile.c
	$(CC) $(TEST_CFLAGS) -c $< -o $@

tests/syscall/test_sys_dispatch_link: tests/syscall/test_sys_dispatch_link.c core/syscall_dispatch.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/arch/x86_64/test_arch_syscall_enter_link: tests/arch/x86_64/test_arch_syscall_enter_link.c \
                                                 arch/x86_64/arch_syscall_enter.c arch/stub/arch.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

tests/arch/aarch64/test_arch_syscall_enter_link: tests/arch/aarch64/test_arch_syscall_enter_link.c \
                                                  arch/aarch64/arch_syscall_enter.c arch/stub/arch.c
	$(CC) $(TEST_CFLAGS) $^ -o $@

# Compatibility aliases for CI callers that invoke short compile-check targets.
test_sched_api.o: tests/test_sched_api.o
test_cpu_state_api.o: tests/test_cpu_state_api.o
test_init_contract_compile.o: tests/init/test_init_contract_compile.o
test_interactive_scheduler_container_contract_compile.o: tests/console/test_interactive_scheduler_container_contract_compile.o
test_interactive_scheduler_state_contract_compile.o: tests/console/test_interactive_scheduler_state_contract_compile.o
test_interactive_admission_contract_compile.o: tests/console/test_interactive_admission_contract_compile.o
test_address_space_contract_compile.o: tests/address_space/test_address_space_contract_compile.o
test_interactive_activation_contract_compile.o: tests/console/test_interactive_activation_contract_compile.o
test_interactive_console_contract_compile.o: tests/console/test_interactive_console_contract_compile.o
test_interactive_dispatch_contract_compile.o: tests/console/test_interactive_dispatch_contract_compile.o
test_interactive_selection_contract_compile.o: tests/console/test_interactive_selection_contract_compile.o
test_interactive_selection_handoff_binding_contract_compile.o: tests/console/test_interactive_selection_handoff_binding_contract_compile.o
test_interactive_execution_transfer_operands_view_contract_compile.o: tests/console/test_interactive_execution_transfer_operands_view_contract_compile.o
test_interactive_execution_transfer_initiation_gate_contract_compile.o: tests/console/test_interactive_execution_transfer_initiation_gate_contract_compile.o
test_interactive_execution_outcome_record_contract_compile.o: tests/console/test_interactive_execution_outcome_record_contract_compile.o
test_interactive_execution_outcome_view_contract_compile.o: tests/console/test_interactive_execution_outcome_view_contract_compile.o
test_interactive_execution_outcome_aggregate_contract_compile.o: tests/console/test_interactive_execution_outcome_aggregate_contract_compile.o
test_interactive_execution_failure_ack_gate_contract_compile.o: tests/console/test_interactive_execution_failure_ack_gate_contract_compile.o
test_interactive_execution_failure_initiation_gate_contract_compile.o: tests/console/test_interactive_execution_failure_initiation_gate_contract_compile.o
test_interactive_execution_completion_ack_gate_contract_compile.o: tests/console/test_interactive_execution_completion_ack_gate_contract_compile.o
test_interactive_execution_completion_initiation_gate_contract_compile.o: tests/console/test_interactive_execution_completion_initiation_gate_contract_compile.o
test_session_terminal_state_contract_compile.o: tests/console/test_session_terminal_state_contract_compile.o
test_session_finalization_contract_compile.o: tests/console/test_session_finalization_contract_compile.o
test_session_terminal_cause_contract_compile.o: tests/console/test_session_terminal_cause_contract_compile.o
test_session_ownership_contract_compile.o: tests/console/test_session_ownership_contract_compile.o
test_session_reclamation_contract_compile.o: tests/console/test_session_reclamation_contract_compile.o
test_session_reclamation_include_ban.o: tests/console/test_session_reclamation_include_ban.o
test_session_recovery_eligibility_contract_compile.o: tests/console/test_session_recovery_eligibility_contract_compile.o
test_session_recovery_eligibility_include_ban.o: tests/console/test_session_recovery_eligibility_include_ban.o
test_session_recovery_authorization_contract_compile.o: tests/console/test_session_recovery_authorization_contract_compile.o
test_session_recovery_authorization_include_ban.o: tests/console/test_session_recovery_authorization_include_ban.o
test_session_recovery_execution_contract_compile.o: tests/console/test_session_recovery_execution_contract_compile.o
test_session_recovery_execution_include_ban.o: tests/console/test_session_recovery_execution_include_ban.o
test_session_recovery_execution_storage_include_ban.o: tests/console/test_session_recovery_execution_storage_include_ban.o
test_session_recovery_outcome_contract_compile.o: tests/console/test_session_recovery_outcome_contract_compile.o
test_session_recovery_outcome_include_ban.o: tests/console/test_session_recovery_outcome_include_ban.o
test_session_recovery_outcome_storage_include_ban.o: tests/console/test_session_recovery_outcome_storage_include_ban.o
test_session_recovery_outcome_observe_contract_compile.o: tests/console/test_session_recovery_outcome_observe_contract_compile.o
test_session_recovery_outcome_observe_include_ban.o: tests/console/test_session_recovery_outcome_observe_include_ban.o
test_session_retry_policy_contract_compile.o: tests/console/test_session_retry_policy_contract_compile.o
test_session_retry_policy_include_ban.o: tests/console/test_session_retry_policy_include_ban.o
test_session_retry_policy_storage_include_ban.o: tests/console/test_session_retry_policy_storage_include_ban.o
test_session_retry_authorization_contract_compile.o: tests/console/test_session_retry_authorization_contract_compile.o
test_session_retry_authorization_include_ban.o: tests/console/test_session_retry_authorization_include_ban.o
test_session_retry_authorization_storage_include_ban.o: tests/console/test_session_retry_authorization_storage_include_ban.o
test_session_retry_execution_contract_compile.o: tests/console/test_session_retry_execution_contract_compile.o
test_session_retry_execution_include_ban.o: tests/console/test_session_retry_execution_include_ban.o
test_session_retry_execution_result_contract_compile.o: tests/console/test_session_retry_execution_result_contract_compile.o
test_session_retry_execution_result_include_ban.o: tests/console/test_session_retry_execution_result_include_ban.o
test_session_retry_outcome_contract_compile.o: tests/console/test_session_retry_outcome_contract_compile.o
test_session_retry_outcome_include_ban.o: tests/console/test_session_retry_outcome_include_ban.o
test_session_retry_outcome_observation_contract_compile.o: tests/console/test_session_retry_outcome_observation_contract_compile.o
test_session_retry_outcome_observation_include_ban.o: tests/console/test_session_retry_outcome_observation_include_ban.o
test_lifecycle_introspection_contract_compile.o: tests/console/test_lifecycle_introspection_contract_compile.o
test_lifecycle_introspection_include_ban.o: tests/console/test_lifecycle_introspection_include_ban.o
test_lifecycle_verification_contract_compile.o: tests/console/test_lifecycle_verification_contract_compile.o
test_lifecycle_verification_include_ban.o: tests/console/test_lifecycle_verification_include_ban.o
test_lifecycle_provenance_contract_compile.o: tests/console/test_lifecycle_provenance_contract_compile.o
test_lifecycle_provenance_include_ban.o: tests/console/test_lifecycle_provenance_include_ban.o
test_lifecycle_assertion_contract_compile.o: tests/console/test_lifecycle_assertion_contract_compile.o
test_lifecycle_assertion_include_ban.o: tests/console/test_lifecycle_assertion_include_ban.o
test_lifecycle_freeze_enforcement_contract_compile.o: tests/console/test_lifecycle_freeze_enforcement_contract_compile.o
test_lifecycle_freeze_enforcement_include_ban.o: tests/console/test_lifecycle_freeze_enforcement_include_ban.o
test_lifecycle_documentation_contract_compile.o: tests/console/test_lifecycle_documentation_contract_compile.o
test_lifecycle_documentation_include_ban.o: tests/console/test_lifecycle_documentation_include_ban.o
test_lifecycle_audit_contract_compile.o: tests/console/test_lifecycle_audit_contract_compile.o
test_lifecycle_audit_include_ban.o: tests/console/test_lifecycle_audit_include_ban.o
test_lifecycle_export_contract_compile.o: tests/console/test_lifecycle_export_contract_compile.o
test_lifecycle_export_include_ban.o: tests/console/test_lifecycle_export_include_ban.o
test_lifecycle_extension_contract_compile.o: tests/console/test_lifecycle_extension_contract_compile.o
test_lifecycle_extension_include_ban.o: tests/console/test_lifecycle_extension_include_ban.o
test_lifecycle_governance_contract_compile.o: tests/console/test_lifecycle_governance_contract_compile.o
test_lifecycle_governance_include_ban.o: tests/console/test_lifecycle_governance_include_ban.o
test_lifecycle_governance_index_contract_compile.o: tests/console/test_lifecycle_governance_index_contract_compile.o
test_lifecycle_governance_index_include_ban.o: tests/console/test_lifecycle_governance_index_include_ban.o
test_lifecycle_governance_provenance_contract_compile.o: tests/console/test_lifecycle_governance_provenance_contract_compile.o
test_lifecycle_governance_provenance_include_ban.o: tests/console/test_lifecycle_governance_provenance_include_ban.o
test_lifecycle_governance_compatibility_contract_compile.o: tests/console/test_lifecycle_governance_compatibility_contract_compile.o
test_lifecycle_governance_compatibility_include_ban.o: tests/console/test_lifecycle_governance_compatibility_include_ban.o
test_lifecycle_governance_schema_contract_compile.o: tests/console/test_lifecycle_governance_schema_contract_compile.o
test_lifecycle_governance_schema_include_ban.o: tests/console/test_lifecycle_governance_schema_include_ban.o
test_lifecycle_governance_manifest_contract_compile.o: tests/console/test_lifecycle_governance_manifest_contract_compile.o
test_lifecycle_governance_manifest_include_ban.o: tests/console/test_lifecycle_governance_manifest_include_ban.o
test_interactive_execution_target_contract_compile.o: tests/console/test_interactive_execution_target_contract_compile.o
test_interactive_execution_contract_compile.o: tests/console/test_interactive_execution_contract_compile.o
test_interactive_switch_operands_contract_compile.o: tests/console/test_interactive_switch_operands_contract_compile.o
test_interactive_runnable_contract_compile.o: tests/console/test_interactive_runnable_contract_compile.o
test_interactive_readiness_contract_compile.o: tests/console/test_interactive_readiness_contract_compile.o
test_fd_table_contract_compile.o: tests/fd/test_fd_table_contract_compile.o
test_signal_contract_compile.o: tests/signal/test_signal_contract_compile.o
test_session_contract_compile.o: tests/session/test_session_contract_compile.o
test_vfs_contract_compile.o: tests/vfs/test_vfs_contract_compile.o
test_pipe_contract_compile.o: tests/pipe/test_pipe_contract_compile.o
test_terminal_contract_compile.o: tests/terminal/test_terminal_contract_compile.o
test_controlling_terminal_contract_compile.o: tests/terminal/test_controlling_terminal_contract_compile.o
test_process_contract_compile.o: tests/process/test_process_contract_compile.o
test_elf_loader_contract_compile.o: tests/elf/test_elf_loader_contract_compile.o
test_syscall_contract_compile.o: tests/syscall/test_syscall_contract_compile.o

clean:
	rm -rf $(KERNEL_ISO_ROOT)
	rm -f $(KERNEL_BUILD_DIR)/uefi-vars.fd $(KERNEL_ISO) $(KERNEL_ELF) $(KERNEL_OBJS) $(KERNEL_OBJS:.o=.d) $(BOOTSTRAP_TEST_BIN) $(BOOT_INFO_TEST_BIN) $(GOVERNANCE_TEST_BIN) $(OBJS) \
	      tests/test_boot tests/test_list tests/test_spinlock \
	      tests/test_thread tests/test_runq tests/test_sched_api.o \
	      tests/test_sched tests/test_cpu_state_api.o tests/test_idle \
	      tests/init/test_init_contract_compile.o \
	      tests/init/test_init_link \
	      tests/console/test_interactive_scheduler_container_contract_compile.o \
	      tests/console/test_interactive_scheduler_container_link \
	      tests/address_space/test_address_space_contract_compile.o \
	      tests/address_space/test_address_space_link \
	      tests/console/test_interactive_scheduler_state_contract_compile.o \
	      tests/console/test_interactive_scheduler_state_link \
	      tests/console/test_interactive_admission_contract_compile.o \
	      tests/console/test_interactive_admission_link \
	      tests/console/test_interactive_activation_contract_compile.o \
	      tests/console/test_interactive_activation_link \
	      tests/console/test_interactive_console_contract_compile.o \
	      tests/console/test_interactive_console_link \
	      tests/console/test_interactive_dispatch_contract_compile.o \
	      tests/console/test_interactive_dispatch_link \
	      tests/console/test_interactive_selection_contract_compile.o \
	      tests/console/test_interactive_selection_link \
	      tests/console/test_interactive_selection_handoff_binding_contract_compile.o \
	      tests/console/test_interactive_selection_handoff_binding_link \
	      tests/console/test_interactive_execution_handoff_contract_compile.o \
	      tests/console/test_interactive_execution_handoff_link \
	      tests/console/test_interactive_execution_transfer_operands_view_contract_compile.o \
	      tests/console/test_interactive_execution_transfer_operands_view_link \
	      tests/console/test_interactive_execution_transfer_initiation_gate_contract_compile.o \
	      tests/console/test_interactive_execution_transfer_initiation_gate_link \
	      tests/console/test_interactive_execution_outcome_record_contract_compile.o \
	      tests/console/test_interactive_execution_outcome_record_link \
	      tests/console/test_interactive_execution_outcome_view_contract_compile.o \
	      tests/console/test_interactive_execution_outcome_view_link \
	      tests/console/test_interactive_execution_outcome_aggregate_contract_compile.o \
	      tests/console/test_interactive_execution_outcome_aggregate_link \
	      tests/console/test_interactive_execution_failure_ack_gate_contract_compile.o \
	      tests/console/test_interactive_execution_failure_ack_gate_link \
	      tests/console/test_interactive_execution_failure_initiation_gate_contract_compile.o \
	      tests/console/test_interactive_execution_failure_initiation_gate_link \
	      tests/console/test_interactive_execution_completion_ack_gate_contract_compile.o \
	      tests/console/test_interactive_execution_completion_ack_gate_link \
	      tests/console/test_interactive_execution_completion_initiation_gate_contract_compile.o \
	      tests/console/test_interactive_execution_completion_initiation_gate_link \
	      tests/console/test_session_terminal_state_contract_compile.o \
	      tests/console/test_session_terminal_state_link \
	      tests/console/test_session_finalization_contract_compile.o \
	      tests/console/test_session_finalization_link \
	      tests/console/test_session_terminal_cause_contract_compile.o \
	      tests/console/test_session_terminal_cause_link \
	      tests/console/test_session_ownership_contract_compile.o \
	      tests/console/test_session_ownership_link \
	      tests/console/test_session_reclamation_contract_compile.o \
	      tests/console/test_session_reclamation_include_ban.o \
	      tests/console/test_session_reclamation_link \
	      tests/console/test_session_recovery_eligibility_contract_compile.o \
	      tests/console/test_session_recovery_eligibility_include_ban.o \
	      tests/console/test_session_recovery_eligibility_link \
	      tests/console/test_session_recovery_authorization_contract_compile.o \
	      tests/console/test_session_recovery_authorization_include_ban.o \
	      tests/console/test_session_recovery_authorization_link \
	      tests/console/test_session_recovery_execution_contract_compile.o \
	      tests/console/test_session_recovery_execution_include_ban.o \
	      tests/console/test_session_recovery_execution_storage_include_ban.o \
	      tests/console/test_session_recovery_execution_link \
	      tests/console/test_session_recovery_outcome_contract_compile.o \
	      tests/console/test_session_recovery_outcome_include_ban.o \
	      tests/console/test_session_recovery_outcome_storage_include_ban.o \
	      tests/console/test_session_recovery_outcome_link \
	      tests/console/test_session_recovery_outcome_observe_contract_compile.o \
	      tests/console/test_session_recovery_outcome_observe_include_ban.o \
	      tests/console/test_session_recovery_outcome_observe_link \
	      tests/console/test_session_retry_policy_contract_compile.o \
	      tests/console/test_session_retry_policy_include_ban.o \
	      tests/console/test_session_retry_policy_storage_include_ban.o \
	      tests/console/test_session_retry_policy_link \
	      tests/console/test_session_retry_authorization_contract_compile.o \
	      tests/console/test_session_retry_authorization_include_ban.o \
	      tests/console/test_session_retry_authorization_storage_include_ban.o \
	      tests/console/test_session_retry_authorization_link \
	      tests/console/test_session_retry_execution_contract_compile.o \
	      tests/console/test_session_retry_execution_include_ban.o \
	      tests/console/test_session_retry_execution_link \
	      tests/console/test_session_retry_execution_result_contract_compile.o \
	      tests/console/test_session_retry_execution_result_include_ban.o \
	      tests/console/test_session_retry_execution_result_link \
	      tests/console/test_session_retry_outcome_contract_compile.o \
	      tests/console/test_session_retry_outcome_include_ban.o \
	      tests/console/test_session_retry_outcome_link \
	      tests/console/test_session_retry_outcome_observation_contract_compile.o \
	      tests/console/test_session_retry_outcome_observation_include_ban.o \
	      tests/console/test_session_retry_outcome_observation_link \
	      tests/console/test_lifecycle_introspection_contract_compile.o \
	      tests/console/test_lifecycle_introspection_include_ban.o \
	      tests/console/test_lifecycle_introspection_link \
	      tests/console/test_lifecycle_verification_contract_compile.o \
	      tests/console/test_lifecycle_verification_include_ban.o \
	      tests/console/test_lifecycle_verification_link \
	      tests/console/test_lifecycle_provenance_contract_compile.o \
	      tests/console/test_lifecycle_provenance_include_ban.o \
	      tests/console/test_lifecycle_provenance_link \
	      tests/console/test_lifecycle_assertion_contract_compile.o \
	      tests/console/test_lifecycle_assertion_include_ban.o \
	      tests/console/test_lifecycle_assertion_link \
	      tests/console/test_lifecycle_freeze_enforcement_contract_compile.o \
	      tests/console/test_lifecycle_freeze_enforcement_include_ban.o \
	      tests/console/test_lifecycle_freeze_enforcement_link \
	      tests/console/test_lifecycle_documentation_contract_compile.o \
	      tests/console/test_lifecycle_documentation_include_ban.o \
	      tests/console/test_lifecycle_documentation_link \
	      tests/console/test_lifecycle_audit_contract_compile.o \
	      tests/console/test_lifecycle_audit_include_ban.o \
	      tests/console/test_lifecycle_audit_link \
	      tests/console/test_lifecycle_export_contract_compile.o \
	      tests/console/test_lifecycle_export_include_ban.o \
	      tests/console/test_lifecycle_export_link \
	      tests/console/test_lifecycle_extension_contract_compile.o \
	      tests/console/test_lifecycle_extension_include_ban.o \
	      tests/console/test_lifecycle_extension_link \
	      tests/console/test_lifecycle_governance_contract_compile.o \
	      tests/console/test_lifecycle_governance_include_ban.o \
	      tests/console/test_lifecycle_governance_link \
	      tests/console/test_lifecycle_governance_index_contract_compile.o \
	      tests/console/test_lifecycle_governance_index_include_ban.o \
	      tests/console/test_lifecycle_governance_index_link \
	      tests/console/test_lifecycle_governance_provenance_contract_compile.o \
	      tests/console/test_lifecycle_governance_provenance_include_ban.o \
	      tests/console/test_lifecycle_governance_provenance_link \
	      tests/console/test_lifecycle_governance_compatibility_contract_compile.o \
	      tests/console/test_lifecycle_governance_compatibility_include_ban.o \
	      tests/console/test_lifecycle_governance_compatibility_link \
	      tests/console/test_lifecycle_governance_schema_contract_compile.o \
	      tests/console/test_lifecycle_governance_schema_include_ban.o \
	      tests/console/test_lifecycle_governance_schema_link \
	      tests/console/test_lifecycle_governance_manifest_contract_compile.o \
	      tests/console/test_lifecycle_governance_manifest_include_ban.o \
	      tests/console/test_lifecycle_governance_manifest_link \
	      tests/console/test_interactive_execution_target_contract_compile.o \
	      tests/console/test_interactive_execution_target_link \
	      tests/console/test_interactive_execution_contract_compile.o \
	      tests/console/test_interactive_execution_link \
	      tests/console/test_interactive_switch_operands_contract_compile.o \
	      tests/console/test_interactive_switch_operands_link \
	      tests/console/test_interactive_runnable_contract_compile.o \
	      tests/console/test_interactive_runnable_link \
	      tests/console/test_interactive_readiness_contract_compile.o \
	      tests/console/test_interactive_readiness_link \
	      tests/fd/test_fd_table_contract_compile.o \
	      tests/fd/test_fd_table_link \
	      tests/signal/test_signal_contract_compile.o \
	      tests/signal/test_signal_link \
	      tests/session/test_session_contract_compile.o \
	      tests/session/test_session_link \
	      tests/session/test_session_readiness_link \
	      tests/vfs/test_vfs_contract_compile.o \
	      tests/vfs/test_vfs_link \
	      tests/pipe/test_pipe_contract_compile.o \
	      tests/pipe/test_pipe_link \
	      tests/terminal/test_terminal_contract_compile.o \
	      tests/terminal/test_terminal_link \
	      tests/terminal/test_controlling_terminal_contract_compile.o \
	      tests/terminal/test_controlling_terminal_link \
	      tests/process/test_process_contract_compile.o \
	      tests/process/test_process_link \
	      tests/elf/test_elf_loader_contract_compile.o \
	      tests/elf/test_elf_loader_link \
	      tests/syscall/test_syscall_contract_compile.o \
	      tests/syscall/test_sys_dispatch_link \
	      tests/arch/x86_64/test_arch_syscall_enter_link \
	      tests/arch/aarch64/test_arch_syscall_enter_link

# Track only headers consumed by the real bootstrap sources.
-include $(KERNEL_OBJS:.o=.d)
