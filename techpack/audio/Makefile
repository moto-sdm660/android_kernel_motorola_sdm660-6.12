# SPDX-License-Identifier: GPL-2.0-only
#
# msm-4.19 audio techpack, built into the kernel for SDM660 as on
# msm-4.19 (with CONFIG_ARCH_SDM660 there): the techpack's own options come
# from config/sdm660auto.conf, not from Kconfig.

ifeq ($(CONFIG_SND_SOC_TECHPACK_SDM660), y)
include $(srctree)/techpack/audio/config/sdm660auto.conf
export $(shell sed 's/=.*//' $(srctree)/techpack/audio/config/sdm660auto.conf)

# Use USERINCLUDE when you must reference the UAPI directories only.
USERINCLUDE     += \
                -I$(srctree)/techpack/audio/include/uapi \
                -I$(srctree)/techpack/audio/include

# Use LINUXINCLUDE when you must reference the include/ directory.
# Needed to be compatible with the O= option
LINUXINCLUDE    += \
                -I$(srctree)/techpack/audio/include/uapi \
                -I$(srctree)/techpack/audio/include \
                -include $(srctree)/techpack/audio/config/sdm660autoconf.h

# msm-4.19 code: [0]/[1] trailing arrays used as variable length ones (q6lsm.h,
# cpe_cmi.h ...). The bounds sanitizer (UBSAN_TRAP) turns each into a fatal brk.
UBSAN_SANITIZE := n

subdir-ccflags-y += -include $(srctree)/techpack/audio/include/linux/audio_k612_compat.h -Wno-error

obj-y += soc/
obj-y += dsp/
obj-y += ipc/
obj-y += asoc/
endif
