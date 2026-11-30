# SPDX-License-Identifier: GPL-2.0
snd-soc-madera-objs := madera.o
snd-soc-cs35l35-objs := cs35l35.o
snd-soc-cs47l35-objs := cs47l35.o
snd-soc-wm-adsp-objs := wm_adsp.o

obj-$(CONFIG_SND_SOC_MADERA)		+= snd-soc-madera.o
obj-$(CONFIG_SND_SOC_MADERA_SLIMBUS)	+= madera-slimbus.o
obj-$(CONFIG_SND_SOC_CS35L35)		+= snd-soc-cs35l35.o
obj-$(CONFIG_SND_SOC_CS47L35)		+= snd-soc-cs47l35.o
obj-$(CONFIG_SND_SOC_WM_ADSP)		+= snd-soc-wm-adsp.o

ccflags-y += -include linux/strlcpy_compat.h -Wno-error
