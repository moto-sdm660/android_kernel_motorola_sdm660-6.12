# SPDX-License-Identifier: GPL-2.0-only
# techpack code: strlcpy() is gone since 6.8, clang 23 is stricter
subdir-ccflags-y += -include linux/strlcpy_compat.h -Wno-error
obj-$(CONFIG_SPS) += sps/
obj-$(CONFIG_IPA) += ipa/
obj-$(CONFIG_QPNP_REVID) += qpnp-revid.o
