# SPDX-License-Identifier: GPL-2.0-only

# The HFI packets of the firmware end in [1] arrays used as variable length
# ones (msm-4.19 code). Treat trailing arrays as flexible as 4.19 did, so that
# FORTIFY_SOURCE and the bounds sanitizer do not turn them into a fatal brk.
subdir-ccflags-y += -fstrict-flex-arrays=1
# msm-4.19 switch statements fall through without annotations
subdir-ccflags-y += -Wno-implicit-fallthrough
UBSAN_SANITIZE := n
obj-$(CONFIG_MSM_VIDC_3X_V4L2) := 	msm_v4l2_vidc.o \
				msm_vidc_common.o \
				msm_vidc.o \
				msm_vdec.o \
				msm_venc.o \
				msm_smem.o \
				msm_vidc_debug.o \
				msm_vidc_res_parse.o \
				venus_hfi.o \
				hfi_response_handler.o \
				hfi_packetization.o \
				vidc_hfi.o \
				venus_boot.o \
				msm_vidc_dcvs.o

obj-$(CONFIG_MSM_VIDC_3X_V4L2) += governors/

obj-$(CONFIG_MSM_VIDC_VMEM) += vmem/
