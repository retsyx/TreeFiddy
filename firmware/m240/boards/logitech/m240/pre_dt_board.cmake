# SPDX-License-Identifier: GPL-3.0-only
# power@40000000 / clock@40000000 / bprot@40000000 and acl / flash-controller overlap by design
list(APPEND EXTRA_DTC_FLAGS "-Wno-unique_unit_address_if_enabled")
