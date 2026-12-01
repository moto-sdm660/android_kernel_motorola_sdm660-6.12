# SPDX-License-Identifier: GPL-2.0-only
# msm-4.19 qseecom, built against the shim in shim/ (see qseecom_shim.h)
ccflags-y += -Wno-error -I$(src)/shim -include $(src)/shim/qseecom_shim.h
obj-$(CONFIG_QSEECOM) += qseecom.o
