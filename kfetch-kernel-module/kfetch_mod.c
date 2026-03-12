#include <linux/module.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/uaccess.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/utsname.h>
#include <linux/ktime.h>
#include <linux/sysinfo.h>
#include <linux/mm.h>              /* only added: for si_meminfo */
#include <linux/sched/signal.h>
#include <linux/string.h>
#include <linux/uio.h>
#include <linux/cpu.h>
#include <linux/math64.h>

#define KFETCH_NUM_INFO 6
#define KFETCH_RELEASE   (1 << 0)
#define KFETCH_NUM_CPUS  (1 << 1)
#define KFETCH_CPU_MODEL (1 << 2)
#define KFETCH_MEM       (1 << 3)
#define KFETCH_UPTIME    (1 << 4)
#define KFETCH_NUM_PROCS (1 << 5)
#define KFETCH_FULL_INFO ((1 << KFETCH_NUM_INFO) - 1)

#define DEVICE_NAME "kfetch"
#define CLASS_NAME  "kfetch"

#define OUTBUF_SIZE 2048
#define LINE_MAX    160

static dev_t kfetch_devt;
static struct cdev kfetch_cdev;
static struct class *kfetch_class;

/* shared mask + lock (thread-safe for fork/concurrent access) */
static int kfetch_mask = KFETCH_FULL_INFO;
static DEFINE_MUTEX(kfetch_lock);

static unsigned int kfetch_count_processes(void)
{
	unsigned int cnt = 0;
	struct task_struct *p;

	rcu_read_lock();
	for_each_process(p)
		cnt++;
	rcu_read_unlock();

	return cnt;
}

static const char *kfetch_cpu_model_short(void)
{
    return utsname()->machine;   // typically "riscv64" in QEMU
}


static int kfetch_collect_lines(char lines[][LINE_MAX], const char *refs[], int mask)
{
	int n = 0;
	struct sysinfo si;
	struct timespec64 up;
	u64 free_mb, total_mb;
	unsigned int online, total, procs;

	si_meminfo(&si);
	ktime_get_boottime_ts64(&up);

	free_mb  = div_u64((u64)si.freeram  * si.mem_unit, 1024ULL * 1024ULL);
	total_mb = div_u64((u64)si.totalram * si.mem_unit, 1024ULL * 1024ULL);

	online = (unsigned int)num_online_cpus();
	total  = (unsigned int)num_possible_cpus();
	procs  = kfetch_count_processes();

	/* Required order: Kernel, CPU, CPUs, Mem, Procs, Uptime (only if enabled by mask) */
	if (mask & KFETCH_RELEASE) {
		scnprintf(lines[n], LINE_MAX, "Kernel: %s", utsname()->release);
		refs[n] = lines[n];
		n++;
	}
	if (mask & KFETCH_CPU_MODEL) {
		scnprintf(lines[n], LINE_MAX, "CPU: %s", kfetch_cpu_model_short());
		refs[n] = lines[n];
		n++;
	}
	if (mask & KFETCH_NUM_CPUS) {
		scnprintf(lines[n], LINE_MAX, "CPUs: %u / %u", online, total);
		refs[n] = lines[n];
		n++;
	}
	if (mask & KFETCH_MEM) {
		scnprintf(lines[n], LINE_MAX, "Mem: %llu / %llu MB",
		          (unsigned long long)free_mb,
		          (unsigned long long)total_mb);
		refs[n] = lines[n];
		n++;
	}
	if (mask & KFETCH_NUM_PROCS) {
		scnprintf(lines[n], LINE_MAX, "Procs: %u", procs);
		refs[n] = lines[n];
		n++;
	}
	if (mask & KFETCH_UPTIME) {
		scnprintf(lines[n], LINE_MAX, "Uptime: %llu mins",
		          (unsigned long long)(up.tv_sec / 60));
		refs[n] = lines[n];
		n++;
	}

	return n;
}

static void kfetch_build_output(char *out, size_t outsz, int mask)
{
	/* LOGO: keep EXACTLY the given one */
	static const char *logo[] = {
		"        .-.        ",
		"       (.. |       ",
		"       <>  |       ",
		"      / --- \\      ",
		"     ( |   | )     ",
		"    |\\_)__(_//|    ",
		"  <__)------(__>   ",
	};
	const int logo_lines = (int)(sizeof(logo) / sizeof(logo[0]));

	const char *hostname = utsname()->nodename;
	size_t hn = strnlen(hostname, __NEW_UTS_LEN);
	char sep[__NEW_UTS_LEN + 1];

	char lines[KFETCH_NUM_INFO][LINE_MAX];
	const char *refs[KFETCH_NUM_INFO];
	int ninfo;

	int i, logo_w = 0;
	int rows;
	size_t len = 0;

	memset(sep, '-', hn);
	sep[hn] = '\0';

	for (i = 0; i < logo_lines; i++) {
		int w = (int)strlen(logo[i]);
		if (w > logo_w)
			logo_w = w;
	}

	ninfo = kfetch_collect_lines(lines, refs, mask);

	/* Two mandatory header lines (hostname + separator), then info lines */
	rows = logo_lines;
	if (rows < (2 + ninfo))
		rows = 2 + ninfo;

	for (i = 0; i < rows && len + 2 < outsz; i++) {
		const char *left  = (i < logo_lines) ? logo[i] : "";
		const char *right = "";

		if (i == 0) {
			right = hostname; /* mandatory */
		} else if (i == 1) {
			right = sep;      /* mandatory */
		} else if ((i - 2) < ninfo) {
			right = refs[i - 2];
		}

		if (right[0] != '\0') {
			len += scnprintf(out + len, outsz - len, "%-*s %s\n", logo_w, left, right);
		} else if (left[0] != '\0') {
			len += scnprintf(out + len, outsz - len, "%s\n", left);
		}
	}
}

static int kfetch_open(struct inode *inode, struct file *filp) { return 0; }
static int kfetch_release(struct inode *inode, struct file *filp) { return 0; }

static ssize_t kfetch_read(struct file *filp, char __user *ubuf, size_t len, loff_t *ppos)
{
	char *out;
	int mask_snapshot;
	size_t out_len;
	ssize_t ret;

	out = kmalloc(OUTBUF_SIZE, GFP_KERNEL);
	if (!out)
		return -ENOMEM;

	/* thread-safe snapshot */
	mutex_lock(&kfetch_lock);
	mask_snapshot = kfetch_mask;
	mutex_unlock(&kfetch_lock);

	memset(out, 0, OUTBUF_SIZE);
	kfetch_build_output(out, OUTBUF_SIZE, mask_snapshot);
	out_len = strnlen(out, OUTBUF_SIZE);

	ret = simple_read_from_buffer(ubuf, len, ppos, out, out_len);
	kfree(out);
	return ret;
}

static ssize_t kfetch_write(struct file *filp, const char __user *ubuf, size_t len, loff_t *ppos)
{
	int new_mask;

	/* kfetch writes exactly one int */
	if (len != sizeof(int))
		return -EINVAL;

	if (copy_from_user(&new_mask, ubuf, sizeof(int)))
		return -EFAULT;

	if (new_mask < 0)
		return -EINVAL;

	/* disallow unknown bits */
	if (new_mask & ~KFETCH_FULL_INFO)
		return -EINVAL;

	mutex_lock(&kfetch_lock);
	kfetch_mask = new_mask;
	mutex_unlock(&kfetch_lock);

	return sizeof(int);
}

static const struct file_operations kfetch_ops = {
	.owner   = THIS_MODULE,
	.open    = kfetch_open,
	.release = kfetch_release,
	.read    = kfetch_read,
	.write   = kfetch_write,
	.llseek  = no_llseek,
};

static int __init kfetch_mod_init(void)
{
	int ret;

	ret = alloc_chrdev_region(&kfetch_devt, 0, 1, DEVICE_NAME);
	if (ret)
		return ret;

	cdev_init(&kfetch_cdev, &kfetch_ops);
	kfetch_cdev.owner = THIS_MODULE;

	ret = cdev_add(&kfetch_cdev, kfetch_devt, 1);
	if (ret)
		goto err_unreg;

	kfetch_class = class_create(CLASS_NAME);
	if (IS_ERR(kfetch_class)) {
		ret = PTR_ERR(kfetch_class);
		goto err_cdev;
	}

	if (IS_ERR(device_create(kfetch_class, NULL, kfetch_devt, NULL, DEVICE_NAME))) {
		ret = -EINVAL;
		goto err_class;
	}

	return 0;

err_class:
	class_destroy(kfetch_class);
err_cdev:
	cdev_del(&kfetch_cdev);
err_unreg:
	unregister_chrdev_region(kfetch_devt, 1);
	return ret;
}

static void __exit kfetch_mod_exit(void)
{
	device_destroy(kfetch_class, kfetch_devt);
	class_destroy(kfetch_class);
	cdev_del(&kfetch_cdev);
	unregister_chrdev_region(kfetch_devt, 1);
}

module_init(kfetch_mod_init);
module_exit(kfetch_mod_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Jonathan");
MODULE_DESCRIPTION("Linux kfetch kernel module");
