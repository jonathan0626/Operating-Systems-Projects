#include <linux/atomic.h>
#include <linux/cdev.h>
#include <linux/cpu.h>
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/ktime.h>
#include <linux/math64.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/sched/signal.h>
#include <linux/slab.h>
#include <linux/sysinfo.h>
#include <linux/uaccess.h>
#include <linux/utsname.h>
#include <linux/version.h>

#include "kfetch_report.h"

static dev_t kfetch_devt;
static struct cdev kfetch_cdev;
static struct class *kfetch_class;
static atomic_t display_mask = ATOMIC_INIT(KFETCH_FULL_INFO);

/* dup() and fork() share one cursor. Independent opens own separate reports. */
struct kfetch_reader {
	struct mutex lock;
	loff_t cursor;
	int length;
	char output[KFETCH_OUTPUT_SIZE];
};

static unsigned int process_count(void)
{
	struct task_struct *task;
	unsigned int count = 0;

	rcu_read_lock();
	for_each_process(task)
		count++;
	rcu_read_unlock();
	return count;
}

static int capture_report(struct kfetch_reader *reader)
{
	const struct new_utsname *uts = utsname();
	struct kfetch_data data = {};
	__u32 mask = atomic_read(&display_mask);

	strscpy(data.hostname, uts->nodename, sizeof(data.hostname));
	if (mask & KFETCH_RELEASE)
		strscpy(data.release, uts->release, sizeof(data.release));
	if (mask & KFETCH_CPU_MODEL)
		strscpy(data.machine, uts->machine, sizeof(data.machine));
	if (mask & KFETCH_NUM_CPUS) {
		data.online = num_online_cpus();
		data.possible = num_possible_cpus();
	}
	if (mask & KFETCH_MEM) {
		struct sysinfo si;

		si_meminfo(&si);
		data.free_mb = ((u64)si.freeram * si.mem_unit) >> 20;
		data.total_mb = ((u64)si.totalram * si.mem_unit) >> 20;
	}
	if (mask & KFETCH_NUM_PROCS)
		data.processes = process_count();
	if (mask & KFETCH_UPTIME) {
		struct timespec64 up;

		ktime_get_boottime_ts64(&up);
		data.uptime_minutes = div_u64(up.tv_sec, 60);
	}
	return kfetch_format(reader->output, sizeof(reader->output), &data, mask);
}

static int kfetch_open(struct inode *inode, struct file *file)
{
	struct kfetch_reader *reader;

	if (file->f_mode & FMODE_READ) {
		reader = kzalloc(sizeof(*reader), GFP_KERNEL);
		if (!reader)
			return -ENOMEM;
		mutex_init(&reader->lock);
		file->private_data = reader;
	}
	return stream_open(inode, file);
}

static int kfetch_release(struct inode *inode, struct file *file)
{
	kfree(file->private_data);
	return 0;
}

static ssize_t kfetch_read(struct file *file, char __user *buf, size_t count,
			   loff_t *unused)
{
	struct kfetch_reader *reader = file->private_data;
	ssize_t ret;

	if (!count)
		return 0;
	if (mutex_lock_interruptible(&reader->lock))
		return -ERESTARTSYS;
	if (!reader->length) {
		ret = capture_report(reader);
		if (ret < 0)
			goto out;
		reader->length = ret;
	}
	ret = simple_read_from_buffer(buf, count, &reader->cursor,
				      reader->output, reader->length);
out:
	mutex_unlock(&reader->lock);
	return ret;
}

static ssize_t kfetch_write(struct file *file, const char __user *buf,
			    size_t count, loff_t *unused)
{
	__u32 mask;

	if (count != sizeof(mask))
		return -EINVAL;
	if (copy_from_user(&mask, buf, sizeof(mask)))
		return -EFAULT;
	if (!kfetch_valid_mask(mask))
		return -EINVAL;
	atomic_set(&display_mask, mask);
	return sizeof(mask);
}

static const struct file_operations kfetch_ops = {
	.owner = THIS_MODULE,
	.open = kfetch_open,
	.release = kfetch_release,
	.read = kfetch_read,
	.write = kfetch_write,
};

static int __init kfetch_init(void)
{
	struct device *device;
	int ret = alloc_chrdev_region(&kfetch_devt, 0, 1, KFETCH_NAME);

	if (ret)
		return ret;

	cdev_init(&kfetch_cdev, &kfetch_ops);
	kfetch_cdev.owner = THIS_MODULE;
	ret = cdev_add(&kfetch_cdev, kfetch_devt, 1);
	if (ret)
		goto unregister;

#if LINUX_VERSION_CODE < KERNEL_VERSION(6, 4, 0)
	kfetch_class = class_create(THIS_MODULE, KFETCH_NAME);
#else
	kfetch_class = class_create(KFETCH_NAME);
#endif
	if (IS_ERR(kfetch_class)) {
		ret = PTR_ERR(kfetch_class);
		goto del_cdev;
	}
	device = device_create(kfetch_class, NULL, kfetch_devt, NULL, KFETCH_NAME);
	if (IS_ERR(device)) {
		ret = PTR_ERR(device);
		goto destroy_class;
	}
	return 0;

destroy_class:
	class_destroy(kfetch_class);
del_cdev:
	cdev_del(&kfetch_cdev);
unregister:
	unregister_chrdev_region(kfetch_devt, 1);
	return ret;
}

static void __exit kfetch_exit(void)
{
	device_destroy(kfetch_class, kfetch_devt);
	class_destroy(kfetch_class);
	cdev_del(&kfetch_cdev);
	unregister_chrdev_region(kfetch_devt, 1);
}

module_init(kfetch_init);
module_exit(kfetch_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Jonathan");
MODULE_DESCRIPTION("Kfetch system reports with a per-open snapshot");
