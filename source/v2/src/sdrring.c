// SPDX-License-Identifier: GPL-2.0
/* The emulator's own /dev/sdrring, in place of the module of the same name that comes with Tinker V2 (which only fits the goggles' kernel).
 * It shows the pretend radio's signal buffers, read-only. Throwing away cache lines is not needed here, so that call only checks its numbers as the original does. */
#include <linux/miscdevice.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/fs.h>
#define PHYS 0xFAD76000UL
#define LEN 0xB5000UL
static int ring_mmap(struct file *f, struct vm_area_struct *v) {
	unsigned long n = v->vm_end - v->vm_start, o = v->vm_pgoff << PAGE_SHIFT;
	if (v->vm_flags & VM_WRITE) return -EPERM;
	if (o > LEN || n > LEN - o) return -EINVAL;
	vm_flags_clear(v, VM_MAYWRITE); v->vm_page_prot = pgprot_noncached(v->vm_page_prot);
	return remap_pfn_range(v, v->vm_start, (PHYS + o) >> PAGE_SHIFT, n, v->vm_page_prot);
}
static long ring_ioctl(struct file *f, unsigned int cmd, unsigned long off) {
	u32 n = (cmd & 0xffff) * 64, end = 0x5A780 + 0x5A000;
	if ((cmd & 0xffff0000u) != 0x53520000u) return -ENOTTY;
	return off < 0x780 || off > end || n > end - off ? -EINVAL : 0;
}
static const struct file_operations fops = { .owner = THIS_MODULE, .mmap = ring_mmap, .unlocked_ioctl = ring_ioctl, .compat_ioctl = ring_ioctl };
static struct miscdevice m = { .minor = MISC_DYNAMIC_MINOR, .name = "sdrring", .fops = &fops };
module_misc_device(m);
MODULE_LICENSE("GPL"); MODULE_DESCRIPTION("goggles emulator: signal buffers of the pretend radio");
