// SPDX-License-Identifier: GPL-2.0
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/string.h>
#include <asm/setup.h>
#include "internal.h"

#ifdef CONFIG_PROC_CMDLINE_APPEND_ANDROID_FORCE_NORMAL_BOOT
/*
 * Old bootloaders of devices with the recovery in the boot image pass
 * skip_initramfs to boot Android and leave it out to boot the recovery.
 * The kernel always uses the initramfs now, so tell init instead.
 */
static char proc_command_line[COMMAND_LINE_SIZE];

static void __init proc_command_line_init(void)
{
	strscpy(proc_command_line, saved_command_line,
		sizeof(proc_command_line));
	if (strstr(saved_command_line, "skip_initramfs"))
		strlcat(proc_command_line, " androidboot.force_normal_boot=1",
			sizeof(proc_command_line));
}
#define cmdline_to_show proc_command_line
#define cmdline_to_show_len strlen(proc_command_line)
#else
static inline void proc_command_line_init(void) { }
#define cmdline_to_show saved_command_line
#define cmdline_to_show_len saved_command_line_len
#endif

static int cmdline_proc_show(struct seq_file *m, void *v)
{
	seq_puts(m, cmdline_to_show);
	seq_putc(m, '\n');
	return 0;
}

static int __init proc_cmdline_init(void)
{
	struct proc_dir_entry *pde;

	proc_command_line_init();
	pde = proc_create_single("cmdline", 0, NULL, cmdline_proc_show);
	pde_make_permanent(pde);
	pde->size = cmdline_to_show_len + 1;
	return 0;
}
fs_initcall(proc_cmdline_init);
