<!-- SPDX-License-Identifier: LicenseRef-MITNC-1.0 -->
# SELinux policy

`mi_pc_manager.te` / `mi_pc_manager.fc` build a small policy module that only
provides file contexts. It labels `/usr/lib/mi-pc-manager/modules/` (and its
contents) as `modules_object_t`.

Why this is needed:

- The adapter boot service runs as `unconfined_service_t`.
- Fedora's targeted policy allows that domain to load modules labeled
  `modules_object_t` (through `can_load_kernmodule`) while the
  `secure_mode_insmod` boolean is off.
- Files under `/usr/lib` default to `lib_t`, which
  `unconfined_service_t` is not allowed to load. The previous boot failure was
  an SELinux `module_load` denial on `lib_t`.

The policy deliberately does **not** add broad `module_load` allow rules.
Keeping the module files labeled as normal kernel modules is enough, and the
unconfined service can already read and write `file_type` objects. Existing
adapter modules are relabeled by `restorecon` in the RPM `%post` script; new
adapter imports inherit the directory label.
