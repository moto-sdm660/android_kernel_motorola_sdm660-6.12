# SPDX-License-Identifier: GPL-2.0
# The msm-4.19 ASoC core (the 4.19 snd_soc_codec/DPCM API the audio techpack
# is written against), replacing the 6.12 one. Only the core is built here.
snd-soc-core-objs := soc-core.o soc-dapm.o soc-jack.o soc-utils.o
snd-soc-core-objs += soc-pcm.o soc-io.o soc-devres.o soc-ops.o
snd-soc-core-$(CONFIG_SND_SOC_COMPRESS) += soc-compress.o

obj-$(CONFIG_SND_SOC)	+= snd-soc-core.o
obj-$(CONFIG_SND_SOC)	+= codecs/

ccflags-y += -include linux/strlcpy_compat.h -Wno-error
